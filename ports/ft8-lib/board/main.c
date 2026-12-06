// FT8 on the LP-AM13E230 (Cortex-M33, 200 MHz): the host sends audio samples over the UART, the board runs the library's
// monitor (STFT waterfall), candidate search and LDPC decode, and returns the messages and the cycle counts.
// Frame (host to board): A5 cmd len_lo len_hi payload ck_lo ck_hi   (ck = 16-bit sum of cmd, len bytes and payload)
// Reply: 5A status len_lo len_hi payload ck_lo ck_hi
//   'I' info (ft8r_info_t as 10 x int32, waterfall bytes, fmin, fmax, core clock Hz)
//   'S' slot begin   'B' one block of int16 samples -> u32 cycles of the monitor step   'F' candidate search -> u32 count, u32 cycles
//   'D' decode -> u32 count, u32 cycles, then per message: f32 freq, f32 time, i16 score, text and NUL
//   'E' encode text -> 79 tone bytes, u32 cycles   'C' cycle counter
#include <stdint.h>
#include <string.h>
#include "device.h"
#include "ti_sdk_dl_config.h"
#include "ft8_run.h"
#ifndef FT8R_RATE
#define FT8R_RATE 4000
#endif

#define UART UART_0_INST

static inline void txb(uint8_t c) { while (DL_UART_isTXFIFOFull(UART)) {} DL_UART_transmitData(UART, c); }
static inline uint8_t rxb(void) { while (DL_UART_isRXFIFOEmpty(UART)) {} return (uint8_t)DL_UART_receiveData(UART); }
static void put32(uint8_t* p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }

static uint8_t body[1500] __attribute__((aligned(4)));      // request payload and reply payload (one at a time)

static void reply(uint8_t status, const uint8_t* p, uint16_t n)
{
    uint16_t ck = status + (n & 0xff) + (n >> 8);
    txb(0x5A); txb(status); txb(n & 0xff); txb(n >> 8);
    for (uint16_t i = 0; i < n; i++) { txb(p[i]); ck += p[i]; }
    txb(ck & 0xff); txb(ck >> 8);
    while (DL_UART_isBusy(UART)) {}
}

int main(void)
{
    Device_Init();
    SYSCFG_DL_init();
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

    bool ready = ft8r_init();
    ft8r_slot_begin();
    ft8r_info_t in; ft8r_info(&in);

    for (;;) {
        while (rxb() != 0xA5) {}
        uint8_t cmd = rxb(); uint16_t n = rxb(); n |= (uint16_t)rxb() << 8;
        uint16_t ck = cmd + (n & 0xff) + (n >> 8);
        for (uint16_t i = 0; i < n; i++) { uint8_t b = rxb(); ck += b; if (i < sizeof body) body[i] = b; }
        uint16_t rk = rxb(); rk |= (uint16_t)rxb() << 8;
        if (rk != ck || n > sizeof body) { reply(1, 0, 0); continue; }
        uint8_t* r = body; uint16_t m = 0;      // the request payload is read before the reply overwrites it
        if (cmd == 'I') {
            put32(r + 0, ready);
            put32(r + 4, in.rate); put32(r + 8, in.block_size); put32(r + 12, in.subblock_size); put32(r + 16, in.nfft);
            put32(r + 20, in.min_bin); put32(r + 24, in.max_bin); put32(r + 28, in.num_bins); put32(r + 32, in.max_blocks);
            put32(r + 36, in.time_osr); put32(r + 40, in.freq_osr); put32(r + 44, in.waterfall_bytes);
            put32(r + 48, (uint32_t)in.fmin); put32(r + 52, (uint32_t)in.fmax); put32(r + 56, CPUCLK_FREQ_HZ);
            reply(0, r, 60);
        } else if (cmd == 'C') {
            put32(r, DWT->CYCCNT); reply(0, r, 4);
        } else if (cmd == 'S') {
            ft8r_slot_begin(); reply(0, 0, 0);
        } else if (cmd == 'B') {
            if (!ready || n != (uint16_t)(2 * in.block_size)) { reply(3, 0, 0); continue; }
            uint32_t t0 = DWT->CYCCNT;
            ft8r_block((const int16_t*)body);
            put32(r, DWT->CYCCNT - t0); reply(0, r, 4);
        } else if (cmd == 'F') {
            uint32_t t0 = DWT->CYCCNT;
            int c = ft8r_find();
            uint32_t dt = DWT->CYCCNT - t0;
            put32(r, c); put32(r + 4, dt); reply(0, r, 8);
        } else if (cmd == 'D') {
            uint32_t t0 = DWT->CYCCNT;
            int c = ft8r_decode();
            uint32_t dt = DWT->CYCCNT - t0;
            put32(r, c); put32(r + 4, dt); m = 8;
            for (int i = 0; i < c && m + 12 + FT8R_TEXT_LEN <= sizeof body; i++) {
                const ft8r_result_t* q = ft8r_result(i);
                memcpy(r + m, &q->freq_hz, 4); memcpy(r + m + 4, &q->time_s, 4);
                r[m + 8] = q->score; r[m + 9] = q->score >> 8; m += 10;
                size_t L = strlen(q->text) + 1; memcpy(r + m, q->text, L); m += L;
            }
            reply(0, r, m);
        } else if (cmd == 'E') {
            if (n == 0 || n >= 64) { reply(3, 0, 0); continue; }
            char text[64]; memcpy(text, body, n); text[n] = 0;
            uint8_t tones[79];
            uint32_t t0 = DWT->CYCCNT;
            bool ok = ft8r_encode(text, tones);
            uint32_t dt = DWT->CYCCNT - t0;
            if (!ok) { reply(4, 0, 0); continue; }
            memcpy(r, tones, 79); put32(r + 79, dt); reply(0, r, 83);
        } else reply(5, 0, 0);
    }
}
