/* LVGL v9 on the LP-MSPM0G3519 into a RAM framebuffer. No display: the flush callback copies each
 * strip LVGL renders into a 240 x 135 RGB565 frame in RAM; the CRC-32 of the whole frame goes out of
 * UART0 (PA10 TX, 115200 8N1, the probe's USB serial port) once a second. */
#include <string.h>
#include <stdio.h>
#include "ti_msp_dl_config.h"
#include "lvgl.h"
#include "scene.h"
#include "crc32.h"

#ifndef DRAW_ROWS
#define DRAW_ROWS 20
#endif

size_t strnlen(const char *s, size_t max) { size_t n = 0; while (n < max && s[n]) n++; return n; }

static volatile uint32_t ms_ticks;
void SysTick_Handler(void) { ms_ticks++; }

static uint32_t now_ms(void) { return ms_ticks; }
/* Microseconds since SysTick started: whole milliseconds plus the down-counter of the current one. */
static uint32_t now_us(void)
{
    uint32_t m, v;
    do { m = ms_ticks; v = SysTick->VAL; } while (m != ms_ticks);
    return m * 1000u + (SysTick->LOAD - v) / (CPUCLK_FREQ / 1000000u);
}

static void put(const char *s) { while (*s) DL_UART_Main_transmitDataBlocking(DBG_UART_INST, (uint8_t)*s++); }

static uint8_t fb[FB_W * FB_H * 2] __attribute__((aligned(4)));
static uint8_t draw_buf[FB_W * DRAW_ROWS * 2] __attribute__((aligned(4)));
static uint32_t flush_calls;

static void flush_cb(lv_display_t *d, const lv_area_t *a, uint8_t *px)
{
    int32_t w = a->x2 - a->x1 + 1;
    for (int32_t y = a->y1; y <= a->y2; y++) {
        memcpy(&fb[((uint32_t)y * FB_W + (uint32_t)a->x1) * 2u], px, (size_t)w * 2u);
        px += w * 2;
    }
    flush_calls++;
    lv_display_flush_ready(d);
}

int main(void)
{
    SYSCFG_DL_init();
    SysTick->LOAD = CPUCLK_FREQ / 1000 - 1; SysTick->VAL = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_TICKINT_Msk | SysTick_CTRL_ENABLE_Msk;

    uint32_t t0 = now_us();
    lv_init();
    lv_tick_set_cb(now_ms);
    lv_display_t *d = lv_display_create(FB_W, FB_H);
    lv_display_set_color_format(d, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(d, draw_buf, NULL, sizeof(draw_buf), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(d, flush_cb);
    scene_build();
    lv_refr_now(NULL);                      /* first complete frame */
    uint32_t first_us = now_us() - t0;

    char line[200];
    for (uint32_t n = 0;; n++) {
        uint32_t end = now_ms() + 1000;
        while ((int32_t)(now_ms() - end) < 0) lv_timer_handler();   /* LVGL's own timers run off the SysTick tick */
        memset(fb, 0, sizeof fb);
        flush_calls = 0;
        lv_obj_invalidate(lv_screen_active());
        uint32_t r0 = now_us();
        lv_refr_now(NULL);                  /* one full-frame render, all strips */
        uint32_t render_us = now_us() - r0;
        uint32_t c0 = now_us();
        uint32_t crc = crc32_buf(fb, sizeof fb);
        uint32_t crc_us = now_us() - c0;
        uint32_t fl = flush_calls;
        uint32_t b0 = now_us();                  /* ten more full renders: a long span the Mac can time with its own clock */
        for (int i = 0; i < 10; i++) { lv_obj_invalidate(lv_screen_active()); lv_refr_now(NULL); }
        uint32_t batch_us = now_us() - b0;
        snprintf(line, sizeof line, "LVGLRAM n=%lu crc=%08lX bytes=%u first_us=%lu render_us=%lu flush=%lu crc_us=%lu batch10_us=%lu\r\n",
                 (unsigned long)n, (unsigned long)crc, (unsigned)sizeof fb, (unsigned long)first_us,
                 (unsigned long)render_us, (unsigned long)fl, (unsigned long)crc_us, (unsigned long)batch_us);
        put(line);
    }
}
