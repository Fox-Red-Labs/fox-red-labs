/* LP-MSPM0G5187 baseline: serial console, simulated sensor events, the core state machine, parameter journal. */
#include <string.h>
#include "dd_hal.h"
#include "dd_core.h"
#include "dd_store.h"
#include "dd_pins.h"

static dd_ctx_t ctx;
static dd_hold_t hold;
static uint16_t out_n;
/* Simulated sensor: SIM FALL <ms> <g> raises the free-fall interrupt now and the impact interrupt <ms> later. */
static int sim_wait; static uint32_t sim_t; static uint16_t sim_g;

static void puts_(const char *s) { dd_hal_uart_write(s, (uint32_t)strlen(s)); }
static void pu_(char *b, uint32_t v) { char t[11]; int n = 0; do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v); while (n) *b++ = t[--n]; *b = 0; }
static uint32_t atou(const char *s, const char **end) { uint32_t v = 0; while (*s >= '0' && *s <= '9') v = v * 10 + (uint32_t)(*s++ - '0'); *end = s; return v; }

static void handle(char *line) {
    char rep[64]; const char *e;
    if (strncmp(line, "SIM FALL ", 9) == 0) {
        uint32_t ms = atou(line + 9, &e); while (*e == ' ') e++; sim_g = (uint16_t)atou(e, &e);
        dd_on_freefall(&ctx, dd_hal_ms());
        sim_t = dd_hal_ms() + ms; sim_wait = 1; puts_("OK SIM FALL\n");
    } else if (strncmp(line, "SIM HIT ", 8) == 0) {
        dd_on_impact(&ctx, dd_hal_ms(), (uint16_t)atou(line + 8, &e));
        puts_("OK SIM HIT\n");
    } else if (strcmp(line, "CHECKIN") == 0) {
        int m;                                                          /* retries a held event first (maintain, rewrite); BUSY only while it is still held */
        if (dd_checkin_service(&dd_hal_flash, &ctx, &hold, dd_hal_ms(), &m) < 0) { puts_("ERR BUSY\n"); return; }
        puts_("OK CHECKIN\n");
        if (m < 0) puts_("ERR MAINTAIN\n");
        if (ctx.params_dirty && dd_store_save_params(&dd_hal_flash, &ctx.p) == 0) { ctx.params_dirty = 0; puts_("OK SAVED (retry)\n"); }
        dd_persist(&dd_hal_flash, &ctx);
    } else if (strcmp(line, "GET STATE") == 0) {
        char b[96] = "OK STATE ID "; char *p = b + strlen(b); pu_(p, ctx.event_id); strcat(b, " DROPS "); pu_(b + strlen(b), ctx.drop_count);
        strcat(b, " CI "); pu_(b + strlen(b), ctx.checkin_ctr); strcat(b, " LED "); pu_(b + strlen(b), (uint32_t)ctx.led_latched);
        strcat(b, " LOST "); pu_(b + strlen(b), ctx.lost_events); strcat(b, " CAUSE "); pu_(b + strlen(b), dd_hal_reset_cause()); strcat(b, "\n"); puts_(b);
    } else if (strncmp(line, "SIM JOURNAL ", 12) == 0) {     /* bench: n journal writes with the current state, to run the real rollover */
        uint32_t n = atou(line + 12, &e), bad = 0; dd_saved_t s = { ctx.p, ctx.event_id, ctx.drop_count, ctx.checkin_ctr, (uint8_t)ctx.led_latched };
        while (n--) if (dd_store_save_event(&dd_hal_flash, &s) < 0) bad++;
        char b[40] = "OK JOURNAL FAILED "; pu_(b + strlen(b), bad); strcat(b, "\n"); puts_(b);
    } else if (strncmp(line, "SIM CUT ", 8) == 0) {         /* bench: fill the active sector, then cut power before the k-th word of the next write (the rollover) */
        uint32_t k = atou(line + 8, &e); dd_saved_t s = { ctx.p, ctx.event_id, ctx.drop_count, ctx.checkin_ctr, (uint8_t)ctx.led_latched };
        int fw, bad = 0; while ((fw = dd_store_free_words(&dd_hal_flash)) > 0 && !bad) bad = dd_store_save_event(&dd_hal_flash, &s) < 0;
        if (bad || fw < 0) { puts_("ERR CUT FILL\n"); return; }
        puts_("OK CUT ARMED\n"); dd_hal_arm_cut((int)k); dd_store_save_event(&dd_hal_flash, &s); puts_("ERR CUT NOT REACHED\n");
    } else if (strcmp(line, "MAINT") == 0) {
        int m = dd_store_maintain(&dd_hal_flash); puts_(m == 0 ? "OK MAINT 0\n" : m == 1 ? "OK MAINT DEFERRED\n" : "ERR MAINT\n");
    } else if (strcmp(line, "RESET BOOT") == 0) { puts_("OK RESET\n"); dd_hal_reset_boot();
    } else if (strcmp(line, "GET LED") == 0) { puts_(ctx.led_latched ? "OK LED 1\n" : "OK LED 0\n");
    } else if (strcmp(line, "GET BOARD") == 0) { puts_("OK BOARD " DD_BOARD_NAME "\n");
    } else {
        if (dd_command(&ctx, line, rep, sizeof rep)) {
            int r = dd_store_save_params(&dd_hal_flash, &ctx.p);
            if (r == 0) ctx.params_dirty = 0;
            puts_(rep); puts_(r == 0 ? "OK SAVED\n" : "ERR SAVE\n");
        } else puts_(rep);
    }
}

int main(void) {
    char line[48]; unsigned n = 0; dd_params_t p = { DD_HEIGHT_DEFAULT_X10, 0 }; dd_saved_t sv;
    memset(&sv, 0, sizeof sv);
    dd_hal_init();
    int loaded = dd_store_load(&dd_hal_flash, &sv);
    int mt = dd_store_maintain(&dd_hal_flash);                          /* format a blank chip, erase a retired sector (cell is good at boot) */
    dd_init(&ctx, &p);
    dd_restore(&ctx, loaded ? &sv : 0, dd_hal_reset_is_power_loss());
    dd_persist(&dd_hal_flash, &ctx);
    puts_("BOOT dd-baseline fw 3 board " DD_BOARD_NAME " (LaunchPad, simulated sensor) params "); puts_(loaded ? "loaded" : "default");
    puts_(mt == 0 ? " maint ok" : mt == 1 ? " maint deferred" : " maint ERR");
    { char b[32] = " cause "; pu_(b + strlen(b), dd_hal_reset_cause()); strcat(b, "\n"); puts_(b); }
    for (;;) {
        uint32_t now = dd_hal_ms();
        if (sim_wait && (int32_t)(now - sim_t) >= 0) { sim_wait = 0; dd_on_impact(&ctx, now, sim_g); }
        dd_poll(&ctx, now);
        dd_event_t ev; char buf[160];
        /* an event line goes out only after its record is stored (a printed id is a stored id); after DD_PERSIST_GIVEUP_MS of failing
         * flash it goes out anyway with flag bit 6 set (dd_next_event, host tested) */
        while (dd_next_event(&dd_hal_flash, &ctx, &hold, now, &ev)) { size_t k = dd_format_fd(&ev, ++out_n, buf, sizeof buf); dd_hal_uart_write(buf, (uint32_t)k);
        }
        dd_hal_led(ctx.led_latched);
        int c = dd_hal_uart_read();
        if (c < 0) continue;
        if (c == '\r' || c == '\n') { if (n) { line[n] = 0; handle(line); n = 0; } }
        else if (n < sizeof line - 1) line[n++] = (char)c;
    }
}
