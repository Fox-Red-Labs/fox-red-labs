/* Current logic: the same entry points main.c calls (dd_next_event, dd_checkin_service). */
static dd_hold_t hold;
static int pump(dd_ctx_t *k, uint32_t now, dd_event_t *e) { return dd_next_event(&F, k, &hold, now, e); }
static int do_checkin(dd_ctx_t *k, uint32_t now) { int m; return dd_checkin_service(&F, k, &hold, now, &m); }
#define ADAPTER_RESET() memset(&hold, 0, sizeof hold)
#define EVENTS_WAITING(k) dd_events_waiting(k)
