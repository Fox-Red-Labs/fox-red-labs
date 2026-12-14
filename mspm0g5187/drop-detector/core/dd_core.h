/* Drop detector core logic: no hardware, host-testable. Free-fall time plus impact; either sensor wakes. */
#ifndef DD_CORE_H
#define DD_CORE_H
#include <stdint.h>
#include <stddef.h>
#include "dd_config.h"

typedef struct { uint16_t height_x10; uint8_t setting_ver; } dd_params_t;   /* stored parameters */

typedef struct {
    uint16_t event_id, drop_count, freefall_ms, peak_g, checkin_ctr;
    uint8_t flags, confidence, batt_code, setting_ver;
} dd_event_t;

/* What survives a reset (dd_store.h): trigger parameters, event id, drop count, check-in counter, LED latch. */
typedef struct { dd_params_t p; uint16_t event_id, drop_count, checkin_ctr; uint8_t latched; } dd_saved_t;

typedef enum { DD_STANDBY = 0, DD_ARMED, DD_REPORT } dd_state_t;

typedef struct {
    dd_params_t p;
    dd_state_t state;
    uint32_t ff_start_ms, report_start_ms;
    uint16_t event_id, drop_count, checkin_ctr, batt_mv;
    int have_pending; dd_event_t pending;       /* a second event inside the report window */
    dd_event_t q[DD_OUTQ_DEPTH]; uint8_t q_head, q_n;   /* FIFO of unprinted events: a held event is never overwritten */
    uint32_t lost_events;                       /* events dropped because the FIFO was full (ids show the gap) */
    int led_latched, params_dirty, persist_needed;   /* persist_needed: counters or latch changed, write before printing */
    int rep_armed; uint32_t rep_ff_start_ms;   /* free fall seen inside the report window */
    uint32_t stat_ignored_arms;
} dd_ctx_t;

uint32_t dd_min_freefall_ms(uint16_t height_x10);             /* the decision threshold for a stored height */
uint32_t dd_fall_time_ms(uint16_t height_x10);                /* sqrt(2h/g) */
void dd_init(dd_ctx_t *c, const dd_params_t *p);
/* Boot with what the journal held (s == 0 if nothing). Ids continue after the stored counter, so an id is never reused
 * across resets; the check-in counter jumps by DD_CHECKIN_PERSIST_EVERY (it is stored every Nth check-in only).
 * power_loss: reset was not a user reset (brown-out, power-up, unknown): the stored LED latch is relit; a user reset clears it. */
void dd_restore(dd_ctx_t *c, const dd_saved_t *s, int power_loss);
int dd_take_saved(dd_ctx_t *c, dd_saved_t *s);                /* 1 if the persistent state changed: store it BEFORE the line is printed */
void dd_on_freefall(dd_ctx_t *c, uint32_t t_ms);              /* ADXL366 free-fall interrupt: arm */
void dd_on_impact(dd_ctx_t *c, uint32_t t_ms, uint16_t peak_g);   /* ADXL371 impact interrupt, with or without a free fall first */
void dd_poll(dd_ctx_t *c, uint32_t t_ms);                     /* timeouts; call from the main loop or a timer */
int dd_checkin(dd_ctx_t *c);                                  /* queue a check-in-only record; -1 (nothing changed) if the FIFO is full */
int dd_events_waiting(const dd_ctx_t *c);                     /* unprinted events in the FIFO */
void dd_set_batt_mv(dd_ctx_t *c, uint16_t mv);                /* VIN_B under load */
int dd_take_event(dd_ctx_t *c, dd_event_t *e);                /* 1 if a record was waiting */
size_t dd_format_fd(const dd_event_t *e, uint16_t n, char *buf, size_t cap);   /* "$FD,...*HH\n" */
/* One command line (no newline). Writes a reply line into out. Returns 1 if parameters changed and must be saved. */
int dd_command(dd_ctx_t *c, const char *line, char *out, size_t cap);
#endif
