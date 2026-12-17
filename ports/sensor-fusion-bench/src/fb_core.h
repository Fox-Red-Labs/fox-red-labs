/* Sensor-fusion cost per update: the portable part. SPDX-License-Identifier: BSD-3-Clause
 *
 * fb_run() feeds rows of the recorded table to Fusion's update call and leaves the result in a struct. It does no I/O,
 * reads no clock and uses no writable global, so the same object code runs on a board, on the Mac and in an
 * instruction emulator. */
#ifndef FB_CORE_H
#define FB_CORE_H

#include <stdint.h>

#define FB_MODE_9AXIS 0u /* FusionAhrsUpdate: gyroscope, accelerometer, magnetometer */
#define FB_MODE_6AXIS 1u /* FusionAhrsUpdateNoMagnetometer */
#define FB_MODE_EMPTY 2u /* the same loop and row reads, no update: the cost to subtract */
#define FB_SUM 4u        /* add to a mode: fold every quaternion into the checksum (not for timed passes) */

typedef struct {
    uint32_t updates;  /* update calls made */
    uint32_t checksum; /* FB_SUM: FNV-1a over the four 32-bit quaternion words after every update, else 0 */
    uint32_t q[4];     /* bits of the last quaternion: w, x, y, z */
    uint32_t sink;     /* FB_MODE_EMPTY: xor of the row words read, so the reads are not removed */
} fb_result_t;

/* rows: how many table rows to feed (the table repeats when rows is larger than it). trace: when not null, receives
 * four words per update (the quaternion bits). */
void fb_run(uint32_t mode, uint32_t rows, fb_result_t *result, uint32_t *trace);

uint32_t fb_table_rows(void);
uint32_t fb_state_bytes(void); /* sizeof(FusionAhrs) in the target's addressable units */

#endif
