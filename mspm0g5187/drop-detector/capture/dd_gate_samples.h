/* Sample-level front end of the drop gate, for a slow 3-axis accelerometer stream (the EDUMKII KXTC9-2050 at 100 Hz). Integer math, no hardware, host-testable.
 * It does in software what the two ADXL parts do in hardware, then calls the unchanged core (dd_core.c: dd_on_freefall, dd_on_impact, dd_poll):
 *   free fall   every axis inside +-DDG_FF_MG for DDG_FF_SAMPLES samples in a row, then dd_on_freefall at the third sample (the ADXL366 inactivity interrupt:
 *               threshold on each axis, TIME_INACT = 3 samples = 30 ms at 100 Hz).
 *   impact      STAND-IN for the ADXL371 12 g threshold: any axis beyond DDG_IMPACT_MG. The KXTC9 is +-2 g and saturates, so this only marks the hit; the peak is a floor.
 * Zero-g offsets come from the first DDG_CAL_N samples (1 s at 100 Hz) with the stack lying flat, LCD up: X and Y read 0 g, Z reads +1 g. */
#ifndef DD_GATE_SAMPLES_H
#define DD_GATE_SAMPLES_H
#include <stdint.h>
#include "dd_core.h"
#define DDG_RATE_HZ 100u
#define DDG_FF_MG 400
#define DDG_FF_SAMPLES 3u
#define DDG_IMPACT_MG 1800
#define DDG_CAL_N 100u
#define DDG_HOLDOFF_MS 200u         /* after an impact: ignore further impact samples (the same pulse spans several samples) */
#define DDG_MAX_EV 16
typedef struct { uint32_t t_ms; uint8_t cls; uint16_t freefall_ms, peak_g, event_id, drop_count; uint8_t confidence; } ddg_ev_t;
typedef struct {
    dd_ctx_t core; int32_t sum[3], off[3]; uint32_t n, last_impact_ms; uint8_t ff_run, cal_done;
    int32_t rest_mean[3]; uint32_t rest_mag_mg;
    ddg_ev_t ev[DDG_MAX_EV]; uint8_t n_ev;
} ddg_t;
void ddg_init(ddg_t *g, uint16_t height_x10);
/* One sample in mg with the nominal zero-g (2048 counts = 0 g), at t_ms. Returns the number of new events stored in g->ev (the gate also keeps the core's queue empty). Limits: an event held in the core's report window is delivered, and time-stamped, when the window ends (the impact itself was earlier); a record must end 2 s after the last drop. */
int ddg_sample(ddg_t *g, uint32_t t_ms, int32_t x, int32_t y, int32_t z);
#endif
