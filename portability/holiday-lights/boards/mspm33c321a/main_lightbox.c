/* SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026 Fox Red Labs. All rights reserved. BSD-3-Clause.
 *
 * Holiday light box on the LP-MSPM33C321A (README.md, PINS.md). One chip does everything:
 *   - the light engine (portability/holiday-lights/hl.c) drives 100 WS2811 pixels, RGB order, from SPI UC13_0 (PB22, J7 pin 67);
 *   - the Jack-o'-Lantern Jukebox synth and recorded tracks (portability/boosterpacks/audio/halloween) play on the stacked
 *     BOOSTXL-AUDIO, with a light show on the pixels that follows the music;
 *   - a BP-CC1407P-9-FE radio on jumper wires carries the link of link/PROTOCOL.md: status every 10 s, events three times,
 *     signed commands accepted;
 *   - a radar board or a PIR sensor holds the approach input high while someone is near (PC10, J5 pin 43; PC16, J2 pin 11 in the stacked build): an approach starts a song or its light show.
 * Power-on state: mode colors, 100 pixels, order rgb, greet on.
 * Console (UC12, PA10 TX and PA11 RX, 115200): the engine's text commands plus `song <n>`, `show <n>`, `stop`, `greet on|off`.
 * Buttons: S2 (PC17) steps the mode, S1 (PA18) plays the next song. Idle level of each is read at boot.
 * The 16 kHz sample tick is SysTick (priority 0); the radio's SPI_INT and ready timer run at priority 2, its SPI completion
 * at priority 3, so the audio never waits for the radio.
 */
#include <stdint.h>
#include <string.h>
#include "ti_msp_dl_config.h"
#include "hl.h"
#include "hl_ws2812.h"
#include "hl_link.h"
#include "lightbox_logic.h"
#include "lightbox_radio.h"
#include "lightbox_key.h"        /* written by build.sh: lb_link_key[16] and LB_KEY_IS_TEST */
#include "ba_dac8311.h"
#include "ba_show.h"
#include "ba_lights.h"

#ifndef SAMPLE_RATE
#define SAMPLE_RATE 16000u
#endif
#ifndef LB_PIXELS
#define LB_PIXELS 100u
#endif
#define GAP_MS 6000u
#define HL_FRAME_MS 33u
#define LIGHTS_STEP_MS 10u          /* ba_lights_frame() runs at BA_LIGHTS_FPS = 100 a second */
#define STATUS_EVERY_MS 10000u
#define SHOW_GAIN 2u                /* the ring's colors top out at 64 of 255; the string gets twice that */

/* ---------- time ---------- */
static volatile uint32_t g_ms, tick16;
uint32_t lb_millis(void) { return g_ms; }

/* ---------- audio ---------- */
enum { A_OFF = 0, A_SOUND = 1, A_SILENT = 2 };
static volatile uint8_t audio;
static ba_show_t show;
static ba_lights_t lights;
static volatile uint8_t vol = 16;
static uint32_t seed;
static uint8_t last_song;           /* the track playing or last played */
/* LB_NO_AUDIO (build.sh --no-audio): no BOOSTXL-AUDIO is fitted. Every song runs as its light show only, and the
 * pack's four lines (PB29, PB31, PB8, PB28 on header 1) are not in the pin setup at all, so header 1 is free. */
#ifndef LB_NO_AUDIO
#define LB_NO_AUDIO 0
#endif

#ifndef LB_STACKED
#define LB_STACKED 0
#endif
#if LB_STACKED      /* build.sh --radio-stacked: the radio pack sits on J5 to J8, the two field wires are on header 1 */
#define LB_PIXEL_PIN "PB8 (J2 pin 15)"
#define LB_APPROACH_PIN "PC16 (J2 pin 11)"
#define LB_RADIO_HOW "plugged onto J5 to J8"
#else
#define LB_PIXEL_PIN "PB22 (J7 pin 67)"
#define LB_APPROACH_PIN "PC10 (J5 pin 43)"
#define LB_RADIO_HOW "on jumpers to J5 and J6"
#endif
#if LB_NO_AUDIO
static void amp(int on) { (void)on; }
#define DACW(w) ((void)0)
#else
static void h_sync(int l) { if (l) DL_GPIO_setPins(DAC_PORT, DAC_SYNC_PIN); else DL_GPIO_clearPins(DAC_PORT, DAC_SYNC_PIN); }
static void h_sclk(int l) { if (l) DL_GPIO_setPins(DAC_PORT, DAC_SCLK_PIN); else DL_GPIO_clearPins(DAC_PORT, DAC_SCLK_PIN); }
static void h_din(int l)  { if (l) DL_GPIO_setPins(DAC_PORT, DAC_DIN_PIN);  else DL_GPIO_clearPins(DAC_PORT, DAC_DIN_PIN); }
static const ba_hal_t hal = { h_sync, h_sclk, h_din };
/* amplifier line (BoosterPack pin 13): low plays, high shuts the amplifier down (halloween main: mode 1 / 2) */
static void amp(int on)
{
    if (on) DL_GPIO_clearPins(DAC_PORT, DAC_AMP_PIN); else DL_GPIO_setPins(DAC_PORT, DAC_AMP_PIN);
    DL_GPIO_enableOutput(DAC_PORT, DAC_AMP_PIN);
}
#define DACW(w) ba_dac_write16(&hal, (w))
#endif

void SysTick_Handler(void)
{
    tick16++;
    if ((tick16 & 15u) == 0u) g_ms++;                 /* 16 kHz / 16 = 1 kHz */
    uint8_t a = audio;
    if (a == A_SOUND) {
        int16_t s = ba_show_next(&show);
        DACW(ba_dac_word(ba_dac_code_from_s16(s, vol), BA_DAC_PD_NORMAL));
    } else if (a == A_SILENT) {
        (void)ba_show_next(&show);                    /* events only: the lights follow, the speaker stays quiet */
    }
}

static unsigned song_count(void)
{
    unsigned t = (unsigned)ba_setlist_n + ba_tracks_n;
    return t > BA_SHOW_MAX_SONGS ? BA_SHOW_MAX_SONGS : t;
}

static void audio_stop(void)
{
    audio = A_OFF;
#if !LB_NO_AUDIO
    DACW(ba_dac_word(BA_DAC_MIDSCALE, BA_DAC_PD_NORMAL));
    amp(0);
#endif
}

/* start track n (0 to song_count-1: the synth songs, then the recordings); with_sound 0 runs only its light show */
static int audio_play(unsigned n, int with_sound)
{
    if (n >= song_count()) return -1;
    audio = A_OFF;
    ba_show_init(&show, ba_setlist, ba_setlist_n, SAMPLE_RATE, GAP_MS, seed + g_ms);
    show.first = (uint8_t)n;                                           /* the pass opens with this song */
    ba_show_add_tracks(&show, ba_tracks, ba_tracks_n, 0);
    last_song = (uint8_t)n;
    ba_lights_init(&lights, seed ^ 0xA5A5A5A5u);
#if LB_NO_AUDIO
    with_sound = 0;
#endif
    if (with_sound) {
        DACW(ba_dac_word(BA_DAC_MIDSCALE, BA_DAC_PD_NORMAL));
        amp(1);
        audio = A_SOUND;
    } else {
        audio = A_SILENT;
    }
    return 0;
}

/* ---------- pixels ---------- */
static hl_t eng;
static uint8_t frame[HL_WS_FRAME_BYTES(HL_MAX_PIXELS)];
static hl_rgb_t showpx[HL_MAX_PIXELS];

static void send_frame(unsigned n)
{
    /* The radio's interrupts (priority 2 and 3) wait until the frame is out: one landing mid-frame stalls the polled
     * feed past the WS2811's 50 us latch gap, the string takes a half frame and flashes (seen every 10 s, one status
     * send, 2026-11-29). Priority 0 (the audio tick) still runs. The radio's lines stay pending and are served after. */
    uint32_t bp = __get_BASEPRI();
    __set_BASEPRI(1u << (8u - __NVIC_PRIO_BITS));
    unsigned bytes = HL_WS_FRAME_BYTES(n);
    for (unsigned i = 0; i < bytes; i++) {
        while (DL_SPI_isTXFIFOFull(LED_SPI_INST)) { }
        DL_SPI_transmitData8(LED_SPI_INST, frame[i]);
    }
    while (DL_SPI_isBusy(LED_SPI_INST)) { }   /* the two zero tail bytes leave the line low: the reset gap follows */
    __set_BASEPRI(bp);
}

static unsigned sat(unsigned v) { return v > 255u ? 255u : v; }

/* ---------- console ---------- */
static void puts_(const char *s) { while (*s) DL_UART_Main_transmitDataBlocking(UART_0_INST, (uint8_t)*s++); }
static void putu(uint32_t v) { char b[11]; int i = 10; b[i] = 0; do { b[--i] = (char)('0' + v % 10u); v /= 10u; } while (v); puts_(b + i); }

/* ---------- link ---------- */
static hl_link_state_t link_st;
static uint16_t seq;
static lb_t lb;
static uint32_t next_status_ms;
static uint8_t status_now;

static void send_status(void)
{
    hl_link_status_t s; uint8_t p[HL_LINK_STATUS_LEN];
    memset(&s, 0, sizeof s);
    s.seq = seq++; s.nonce = link_st.nonce; s.last_ctr = link_st.last_ctr;
    s.flags = (uint8_t)((eng.cfg.on && eng.lit ? HL_LINK_F_ON : 0u) | (audio != A_OFF ? HL_LINK_F_PLAYING : 0u)
                        | (lb.near ? HL_LINK_F_NEAR : 0u) | (eng.cfg.has_color ? HL_LINK_F_COLOR : 0u) | (lb.greet ? HL_LINK_F_GREET : 0u));
    s.mode = eng.cfg.mode; s.bright = eng.cfg.bright;
    if (eng.cfg.has_color) { s.r = eng.cfg.color.r; s.g = eng.cfg.color.g; s.b = eng.cfg.color.b; }
    s.song = last_song; s.lux = 0xFFFFu; s.last_result = link_st.last_result;
    uint32_t min = g_ms / 60000u; s.uptime_min = (uint16_t)(min > 65535u ? 65535u : min);
    hl_link_pack_status(p, &s);
    lbr_send(p, HL_LINK_STATUS_LEN, 0);
}

static void send_event(uint8_t code, uint8_t arg)
{
    hl_link_event_t e; uint8_t p[HL_LINK_EVENT_LEN];
    e.seq = seq++; e.nonce = link_st.nonce; e.event = code; e.arg = arg; e.lux = 0xFFFFu;
    hl_link_pack_event(p, &e);
    lbr_send(p, HL_LINK_EVENT_LEN, 0); lbr_send(p, HL_LINK_EVENT_LEN, 150); lbr_send(p, HL_LINK_EVENT_LEN, 300);   /* three times, 150 ms apart */
    puts_("EVENT "); putu(code); puts_(" "); putu(arg); puts_("\r\n");
}

/* ---------- walk-up look (builds without the Audio pack) ----------
 * An approach with the lights on switches to candy cane at once, saves the look it replaced and puts it back after
 * GREET_MS. Any command that arrives meanwhile cancels the restore (a person, or the hub, has chosen something else).
 * The approach still goes home as the near event over the radio. */
#define GREET_MS 60000u
static uint8_t in_approach, greet_active;
static uint32_t greet_until;
static hl_cfg_t greet_saved;
static void greet_start(void)
{
    if (!eng.cfg.on) return;
    if (!greet_active) greet_saved = eng.cfg;
    eng.cfg.mode = HL_CANDY; eng.cfg.has_color = 0; eng.cfg.speed = 100;
    greet_active = 1; greet_until = g_ms + GREET_MS; status_now = 1;
}
static void greet_tick(void)
{
    if (greet_active && (int32_t)(g_ms - greet_until) >= 0) {
        greet_active = 0;
        eng.cfg.mode = greet_saved.mode; eng.cfg.has_color = greet_saved.has_color; eng.cfg.color = greet_saved.color;
        eng.cfg.speed = greet_saved.speed; eng.cfg.npal = greet_saved.npal;
        for (unsigned k = 0; k < 4u; k++) eng.cfg.pal[k] = greet_saved.pal[k];
        status_now = 1;
    }
}

/* ---------- logic glue ---------- */
static unsigned op_count(void *c) { (void)c; return song_count(); }
static int op_play(void *c, unsigned n, int snd)
{
    (void)c;
#if LB_NO_AUDIO
    if (in_approach) { greet_start(); return -1; }   /* no speaker: the walk-up look instead of a song's light show */
#endif
    int r = audio_play(n, snd); if (r == 0) status_now = 1; return r;
}
static void op_stop(void *c) { (void)c; audio_stop(); status_now = 1; }
static int op_engine(void *c, const char *line, char *reply, size_t cap) { (void)c; return hl_command(&eng, line, reply, cap); }
static void op_event(void *c, uint8_t e, uint8_t a) { (void)c; send_event(e, a); status_now = 1; }
static const lb_ops_t ops = { op_count, op_play, op_stop, op_engine, op_event };

static void on_rx(const uint8_t *p, unsigned n, int8_t rssi)
{
    hl_link_acc_t a = lb_link_packet(&lb, &ops, 0, &link_st, lb_link_key, p, n);
    if (a == HL_LINK_ACC_OK) greet_active = 0;           /* a command chose the look: no restore over it */
    puts_("RX "); putu(n); puts_(" bytes rssi "); putu((uint32_t)(int32_t)(-rssi)); puts_(" -> accept "); putu((uint32_t)a); puts_("\r\n");
    if (a == HL_LINK_ACC_OK || a == HL_LINK_ACC_BAD_TEXT || a == HL_LINK_ACC_BAD_TAG || a == HL_LINK_ACC_OLD_CTR) status_now = 1;
}

static void console_line(const char *line)
{
    char reply[160];
    greet_active = 0;
    lb_command(&lb, &ops, 0, line, reply, sizeof reply);
    puts_(reply);
}

static uint32_t mix(uint32_t h, uint32_t v) { return (h ^ v) * 16777619u; }

int main(void)
{
    SYSCFG_DL_init();
    NVIC_SetPriority(SysTick_IRQn, 0);
    NVIC_SetPriority(RADIO_INT_INT_IRQN, 2);
    NVIC_SetPriority(RTIMER_INST_INT_IRQN, 2);
    NVIC_SetPriority(PendSV_IRQn, 3);
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk; DWT->CYCCNT = 0; DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    delay_cycles(CPUCLK_FREQ / 100u);               /* let the button lines settle before the idle levels are read */
    uint32_t a_idle = DL_GPIO_readPins(BTN_A_PORT, BTN_A_PIN), b_idle = DL_GPIO_readPins(BTN_B_PORT, BTN_B_PIN);
    amp(0);
    audio_stop();

    /* the engine: colors, 100 pixels, RGB order (a 12 V WS2811 string) */
    hl_init(&eng, LB_PIXELS);
    { char r[48]; hl_command(&eng, "order rgb", r, sizeof r); hl_command(&eng, "mode colors", r, sizeof r); }
    lb_init(&lb);                                   /* greet on */

    puts_("\r\nholiday light box, LP-MSPM33C321A: "); putu(LB_PIXELS); puts_(" pixels rgb on " LB_PIXEL_PIN ", radio " LB_RADIO_HOW ", approach input on " LB_APPROACH_PIN " (high = near)\r\n");
    puts_("tracks "); putu(song_count()); puts_(" (0 to "); putu(song_count() - 1u); puts_("); commands: song n, show n, stop, greet on|off, and the engine's (help)\r\n");
#if LB_KEY_IS_TEST
    puts_("WARNING: TEST LINK KEY 00..0f in this image. Anyone can command the box. Build with HL_LINK_KEY_FILE for a real key.\r\n");
#endif

    uint32_t t_before = DWT->CYCCNT;
    int rs = lbr_init(on_rx);
    puts_("radio: "); puts_(rs == LBR_UP ? "up" : rs == LBR_ABSENT ? "absent (the box runs without it)" : "FAILED (retries every 30 s)"); puts_("\r\n");
    uint32_t h = 2166136261u;
    h = mix(h, t_before); h = mix(h, DWT->CYCCNT); h = mix(h, SysTick->VAL); h = mix(h, g_ms);
    seed = h ^ 0x9E3779B9u;
    hl_link_init(&link_st, h ? h : 1u);             /* a nonce that differs at each power-on; it is not secret */
    next_status_ms = g_ms + 2000u;

    uint32_t next_hl = g_ms, next_lights = g_ms, btn_a_t = 0, btn_b_t = 0;
    int btn_a = 0, btn_b = 0;
    char line[64]; unsigned len = 0;
    for (;;) {
        uint32_t now = g_ms;

        /* console */
        uint8_t c;
        while (DL_UART_Main_receiveDataCheck(UART_0_INST, &c)) {
            if (c == '\n' || c == '\r') { if (len) { line[len] = 0; len = 0; console_line(line); } }
            else if (len < sizeof line - 1u) line[len++] = (char)c;
        }
        /* approach input: a level, high while someone is near; it must hold 60 ms to count */
        {
            static uint8_t ap_seen, ap_state; static uint32_t ap_since;
            uint8_t lvl = DL_GPIO_readPins(APPROACH_PORT, APPROACH_IN_PIN) != 0;
            if (lvl != ap_seen) { ap_seen = lvl; ap_since = g_ms; }
            else if (lvl != ap_state && (uint32_t)(g_ms - ap_since) >= 60u) {
                ap_state = lvl;
                const char *ln = lvl ? "A 1\n" : "A 0\n";
                in_approach = 1;
                for (const char *p = ln; *p; p++)
                    if (lb_radar_byte(&lb, &ops, 0, (uint8_t)*p)) { puts_("APPROACH "); puts_(lb.near ? "near\r\n" : "gone\r\n"); }
                in_approach = 0;
            }
        }
        greet_tick();
        /* buttons: idle level read at boot, the other level is a press */
        {
            int a = DL_GPIO_readPins(BTN_A_PORT, BTN_A_PIN) != a_idle, b = DL_GPIO_readPins(BTN_B_PORT, BTN_B_PIN) != b_idle;
            if (a != btn_a && (uint32_t)(now - btn_a_t) > 30u) {
                btn_a_t = now; btn_a = a;
                if (a) { console_line("next"); send_event(HL_LINK_E_BUTTON, eng.cfg.mode); status_now = 1; }
            }
            if (b != btn_b && (uint32_t)(now - btn_b_t) > 30u) {
                btn_b_t = now; btn_b = b;
                if (b) { char cmd[12] = "song 0"; unsigned n = (unsigned)last_song + 1u; if (n >= song_count()) n = 0; cmd[5] = (char)('0' + n % 10u);
                         if (n >= 10u) { cmd[5] = (char)('0' + n / 10u); cmd[6] = (char)('0' + n % 10u); cmd[7] = 0; }
                         console_line(cmd); }
            }
        }
        /* a song that has reached its end */
        if (audio == A_SOUND || audio == A_SILENT) {
            if (show.ev.in_gap) { audio_stop(); lb_song_ended(&lb, &ops, 0, last_song); }
        }
        /* lights */
        if (audio != A_OFF && (int32_t)(now - next_lights) >= 0) {
            next_lights += LIGHTS_STEP_MS;
            ba_lights_frame(&lights, &show.ev);
        }
        if ((int32_t)(now - next_hl) >= 0) {
            next_hl = now + HL_FRAME_MS;
            const hl_rgb_t *px;
            if (audio != A_OFF) {
                for (unsigned i = 0; i < eng.cfg.count; i++) {
                    const uint8_t *r = lights.rgb[i % BA_RING_N];
                    showpx[i].r = (uint8_t)sat(r[0] * SHOW_GAIN); showpx[i].g = (uint8_t)sat(r[1] * SHOW_GAIN); showpx[i].b = (uint8_t)sat(r[2] * SHOW_GAIN);
                }
                px = showpx;
            } else {
                hl_render(&eng, now);
                px = eng.px;
            }
            hl_ws2812_encode(px, eng.cfg.count, eng.cfg.order, frame);
            send_frame(eng.cfg.count);
        }
        /* radio */
        if (status_now || (int32_t)(now - next_status_ms) >= 0) {
            status_now = 0; next_status_ms = now + STATUS_EVERY_MS;
            send_status();
        }
        lbr_poll();
    }
}
