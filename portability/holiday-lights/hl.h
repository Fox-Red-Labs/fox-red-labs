/* SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026 Fox Red Labs. All rights reserved. BSD-3-Clause.
 *
 * Holiday light show engine. Plain C99, no board code, no heap, no floating point, no libc beyond <stdint.h> and
 * <stddef.h>. A board gives it a millisecond clock and a pixel count, calls hl_render() about 30 times a second,
 * and sends hl->px to its LED driver. Every mode is a pure function of (time, settings, pixel count): the same
 * inputs give the same frame, so the host build can check and draw it.
 *
 * Brightness: out = gamma(color) * min(bright, cap) / 100. `bright` is the user's setting; `cap` is the ceiling the
 * board's builder sets (default HL_DEFAULT_CAP = 50 percent, so 5 V rings stay inside a small supply). No pixel
 * channel ever exceeds 255 * cap / 100.
 * Current estimate: HL_MA_PER_PIXEL (60) mA for a pixel at full white, scaled by (r+g+b)/765.
 * Gamma table: python3 -c "print([round(255*(i/255)**2.4) for i in range(256)])", floored at 1 for nonzero input.
 */
#ifndef HL_H
#define HL_H

#include <stddef.h>
#include <stdint.h>

#ifndef HL_MAX_PIXELS
#define HL_MAX_PIXELS 256u        /* the board may lower or raise this at build time */
#endif
#ifndef HL_DEFAULT_COUNT
#define HL_DEFAULT_COUNT 50u
#endif
#ifndef HL_DEFAULT_CAP
#define HL_DEFAULT_CAP 50u        /* percent */
#endif
#define HL_MA_PER_PIXEL 60u

typedef struct { uint8_t r, g, b; } hl_rgb_t;

typedef enum {
    HL_WARM, HL_CANDY, HL_TWINKLE, HL_SNOW, HL_CHASE, HL_RAINBOW, HL_BREATHE, HL_CANDLE, HL_COUNTDOWN, HL_PARTY, HL_COLORS, HL_GREENWHITE, HL_BLUEWHITE, HL_UNICORN, HL_FLASH, HL_STRIPES, HL_FADE, HL_POLICE,
    HL_COMET, HL_REDGREEN, HL_GLOW, HL_STARLIGHT, HL_EMBERS, HL_SHIMMER, HL_NORTHSTAR,
    HL_MODE_N
} hl_mode_t;

/* Wire order of the three color bytes: what the pixel chip expects first. WS2812B is GRB, many 12 V WS2811 strings RGB. */
typedef enum { HL_ORDER_GRB, HL_ORDER_RGB, HL_ORDER_BRG, HL_ORDER_RBG, HL_ORDER_GBR, HL_ORDER_BGR } hl_order_t;

/* Settings. A mode reads these and nothing else (plus the time it is given). */
typedef struct {
    uint16_t count;               /* pixels in use, 1 to HL_MAX_PIXELS */
    uint8_t mode;                 /* hl_mode_t */
    uint8_t bright;               /* 0 to 100 percent */
    uint8_t cap;                  /* 0 to 100 percent, the ceiling on bright */
    uint8_t has_color;            /* 1 when `color` is set */
    hl_rgb_t color;               /* base color of warm, twinkle, breathe and candle */
    uint16_t speed;               /* percent, 10 to 400; 100 is normal */
    uint8_t npal;                 /* colors in `pal`, 1 to 4 (0 = the default red and green) */
    hl_rgb_t pal[4];              /* palette of flash, stripes and fade, set with `pal` */
    uint32_t seed;                /* random seed of twinkle, snow and party */
    uint8_t order;                /* hl_order_t, used by the driver */
    uint8_t on;                   /* 0 = lights off (keeps the other settings), 1 = on */
    uint8_t has_date;             /* 1 when the date is known (countdown) */
    uint8_t sched_on;             /* schedule wrapper enabled */
    uint16_t sched_start;         /* minutes after midnight the lights come on */
    uint16_t sched_end;           /* minutes after midnight they go off */
} hl_cfg_t;

typedef struct {
    hl_cfg_t cfg;
    hl_rgb_t px[HL_MAX_PIXELS];   /* the frame: what the LED driver sends, already capped and gamma-corrected */
    uint32_t phase_ms;            /* animation time, advances by elapsed * speed / 100 */
    uint32_t last_ms;
    uint8_t started;
    uint8_t has_clock;            /* the wall clock was set */
    uint32_t day_ms;              /* milliseconds since midnight on the wall clock */
    int32_t day;                  /* days since 1970-01-01 */
    uint32_t frame_ma;            /* current estimate of the last frame, milliamps */
    uint8_t lit;                  /* 1 when the schedule lets the lights be on */
#ifndef HL_NO_EXT
    uint8_t ext[HL_MAX_PIXELS * 3u]; /* pixel bytes pushed by a network source (DDP from xLights), RGB */
    uint32_t ext_ms;              /* when they last arrived */
    uint8_t ext_live;             /* 1 while they are showing instead of a mode */
#endif
} hl_t;

#define HL_EXT_HOLD_MS 2000u      /* a pushed frame stays up this long after the last packet */

/* Settings only: modes are pure functions of these. Fills out[0..count-1] with the unscaled color of each pixel
 * (before gamma, brightness and cap). `t_ms` is animation time. `days_left` is used by countdown only.
 * Exposed for the host tests and the preview. */
void hl_mode_frame(const hl_cfg_t *cfg, uint32_t t_ms, int32_t days_left, hl_rgb_t *out);

/* Brightness, gamma and cap applied to one unscaled frame: the same step hl_render ends with. */
void hl_finish(const hl_cfg_t *cfg, const hl_rgb_t *in, hl_rgb_t *out);

void hl_init(hl_t *h, unsigned count);
/* Call about 30 times a second. now_ms is the board's free-running millisecond clock (it may wrap). */
void hl_render(hl_t *h, uint32_t now_ms);

#ifndef HL_NO_EXT
/* Network pixel source: write `len` RGB bytes at byte `offset` of the pixel data (DDP's offset). While packets keep
 * arriving the pushed pixels replace the mode; HL_EXT_HOLD_MS after the last one the mode comes back. The cap, gamma
 * and on/off still apply. Bytes past the string's end are dropped. */
void hl_ext_write(hl_t *h, uint32_t offset, const uint8_t *data, uint32_t len, uint32_t now_ms);
#endif

/* Wall clock: minutes after midnight and a date. Needed by countdown (date) and the schedule (time). */
void hl_set_time(hl_t *h, unsigned hour, unsigned minute);
int hl_set_date(hl_t *h, int year, int month, int day);   /* 0 on success, -1 on an impossible date */

/* Days from the given day number to the next December 25 (0 on December 25 itself). */
int32_t hl_days_until_xmas(int32_t day);
int32_t hl_days_from_civil(int y, int m, int d);          /* days since 1970-01-01 */

/* Milliamps the last frame draws at 60 mA per full-white pixel. */
uint32_t hl_current_ma(const hl_t *h);
uint32_t hl_frame_current_ma(const hl_rgb_t *px, unsigned count);

/* One text line from any transport (button, UART, BLE, Wi-Fi). Commands:
 *   mode <name|number>   warm candy twinkle snow chase rainbow breathe candle countdown party colors (or 0 to 10)
 *   next | prev          step the mode (the button sends `next`)
 *   bright <0-100>       brightness percent, never above the cap
 *   cap <0-100>          the ceiling
 *   color <rrggbb|off>   base color for warm, twinkle, breathe, candle
 *   count <1-N>          pixels in the string
 *   speed <10-400>       animation speed percent
 *   seed <number>
 *   order <grb|rgb|brg|rbg|gbr|bgr>
 *   date <yyyy-mm-dd> | time <hh:mm>
 *   sched <hh:mm> <hh:mm> | sched off
 *   on | off             lights on or off (settings kept)
 *   status | modes | help
 * Writes a short reply (always ends with a newline) into reply[cap]. Returns 0 when the line was understood, -1
 * when not. */
int hl_command(hl_t *h, const char *line, char *reply, size_t cap);

const char *hl_mode_name(unsigned mode);

#endif
