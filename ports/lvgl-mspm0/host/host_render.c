/* The same scene, the same lv_conf.h and the same strip height as the board, rendered by LVGL built for the Mac.
 * Prints "HOST crc=XXXXXXXX bytes=N" and optionally writes the raw frame. */
#include <stdio.h>
#include <string.h>
#include "lvgl.h"
#include "scene.h"
#include "crc32.h"

#ifndef DRAW_ROWS
#define DRAW_ROWS 20
#endif
static uint8_t fb[FB_W * FB_H * 2];
static uint8_t draw_buf[FB_W * DRAW_ROWS * 2] __attribute__((aligned(4)));
static uint32_t ms;
static uint32_t tick(void) { return ms; }
static void flush_cb(lv_display_t *d, const lv_area_t *a, uint8_t *px)
{
    int32_t w = a->x2 - a->x1 + 1;
    for (int32_t y = a->y1; y <= a->y2; y++) {
        memcpy(&fb[((uint32_t)y * FB_W + (uint32_t)a->x1) * 2u], px, (size_t)w * 2u);
        px += w * 2;
    }
    lv_display_flush_ready(d);
}
int main(int argc, char **argv)
{
    lv_init();
    lv_tick_set_cb(tick);
    lv_display_t *d = lv_display_create(FB_W, FB_H);
    lv_display_set_color_format(d, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(d, draw_buf, NULL, sizeof(draw_buf), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(d, flush_cb);
    scene_build();
    lv_refr_now(NULL);
    for (int i = 0; i < 50; i++) { ms += 20; lv_timer_handler(); }   /* a second of LVGL time: nothing may change */
    memset(fb, 0, sizeof fb);
    lv_obj_invalidate(lv_screen_active());
    lv_refr_now(NULL);
    printf("HOST crc=%08X bytes=%u\n", crc32_buf(fb, sizeof fb), (unsigned)sizeof fb);
    if (argc > 1) { FILE *f = fopen(argv[1], "wb"); fwrite(fb, 1, sizeof fb, f); fclose(f); }
    return 0;
}
