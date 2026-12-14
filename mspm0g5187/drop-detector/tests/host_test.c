/* Host test of the core and the parameter journal. Prints $FD lines for the Python parser to check. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../core/dd_core.h"
#include "../core/dd_store.h"
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
/* Flash model with power cuts: the cut-th program call (counted from the last arm) and all after it fail; the cut word is
 * torn (only its first half is written). Erase on a cut leaves the sector half-erased (first half blank). */
#define JB DD_JOURNAL_BYTES
static uint8_t flash[JB]; static int cut = -1, progs, erases; static uint16_t mv = 3000; static int power_dead;
static void rd(uint32_t o, void *d, uint32_t n) { memcpy(d, flash + o, n); }
static int er(uint32_t sec) { if (power_dead || (cut >= 0 && progs >= cut)) { power_dead = 1; memset(flash + sec * DD_SECTOR_BYTES, 0xFF, DD_SECTOR_BYTES / 2); return -1; }
    memset(flash + sec * DD_SECTOR_BYTES, 0xFF, DD_SECTOR_BYTES); erases++; return 0; }
static int pr(uint32_t o, const uint32_t w[2]) {
    if (power_dead) return -1;
    if (cut >= 0 && progs++ >= cut) { power_dead = 1; memcpy(flash + o, w, 4); return -1; }     /* torn word */
    if (cut < 0) progs++;
    for (int i = 0; i < 8; i++) if (flash[o + i] != 0xFF) return -9;                              /* a word is written once */
    memcpy(flash + o, w, 8); return 0; }
static uint16_t bm(void) { return mv; }
static const dd_flash_t F = { rd, er, pr, bm };
#include "new_main_logic.inc"
static void arm(int c) { cut = c; progs = 0; power_dead = 0; }
static void power_up(void) { cut = -1; power_dead = 0; }
static dd_saved_t S(uint16_t id, uint16_t drops, uint16_t ci, uint8_t latched, uint16_t h, uint8_t ver) { dd_saved_t s; s.p.height_x10 = h; s.p.setting_ver = ver; s.event_id = id; s.drop_count = drops; s.checkin_ctr = ci; s.latched = latched; return s; }
int main(void) {
    dd_ctx_t c; dd_params_t p = { 100, 0 }; dd_event_t e; char buf[200], rep[100];
    CHECK(dd_fall_time_ms(80) >= 203 && dd_fall_time_ms(80) <= 204);
    CHECK(dd_fall_time_ms(120) >= 249 && dd_fall_time_ms(120) <= 250);
    dd_init(&c, &p);
    /* drop from 10 in: fall time 227 ms */
    dd_on_freefall(&c, 1000); dd_on_impact(&c, 1000 + dd_fall_time_ms(100), 150); dd_poll(&c, 1300);
    CHECK(dd_take_event(&c, &e)); CHECK(((e.flags >> 4) & 3) == DD_CLASS_DROP && e.drop_count == 1 && c.led_latched);
    dd_format_fd(&e, 1, buf, sizeof buf); fputs(buf, stdout);
    /* second impact in the window is held, then reported */
    dd_on_impact(&c, 1500, 30); CHECK(!dd_take_event(&c, &e) && c.have_pending);
    dd_poll(&c, 3300); CHECK(dd_take_event(&c, &e)); CHECK(((e.flags >> 4) & 3) == DD_CLASS_HIT);
    dd_format_fd(&e, 2, buf, sizeof buf); fputs(buf, stdout);
    dd_poll(&c, 6000); CHECK(c.state == DD_STANDBY && c.led_latched);       /* LED stays latched */
    /* a second DROP during the report window keeps its free fall */
    dd_on_impact(&c, 30000, 100); dd_take_event(&c, &e);                       /* opens a report window */
    dd_on_freefall(&c, 30100); dd_on_impact(&c, 30100 + 227, 120);
    CHECK(c.have_pending && ((c.pending.flags >> 4) & 3) == DD_CLASS_DROP && c.pending.freefall_ms == 227);
    dd_poll(&c, 32300); dd_take_event(&c, &e); dd_poll(&c, 36000);
    /* set-down: 64 ms free fall is below the gate */
    dd_on_freefall(&c, 7000); dd_on_impact(&c, 7064, 20); CHECK(dd_take_event(&c, &e));
    CHECK(((e.flags >> 4) & 3) == DD_CLASS_HIT && e.drop_count == 2);
    dd_poll(&c, 10000);
    /* impact alone (no free fall seen): hit with free fall 0 */
    dd_on_impact(&c, 11000, 250); CHECK(dd_take_event(&c, &e)); CHECK(e.freefall_ms == 0 && (e.flags & 1) && e.peak_g == 250);
    dd_poll(&c, 14000);
    /* a drop from higher than the stored height still counts; waiting timeout 1.2 s only bounds the wait */
    dd_on_freefall(&c, 15000); dd_on_impact(&c, 15400, 90); CHECK(dd_take_event(&c, &e) && ((e.flags >> 4) & 3) == DD_CLASS_DROP);
    dd_poll(&c, 18000);
    /* missing impact: back to standby after the timeout */
    dd_on_freefall(&c, 20000); dd_poll(&c, 20000 + DD_FF_WAIT_TIMEOUT_MS + 1); CHECK(c.state == DD_STANDBY);
    /* check-in */
    dd_checkin(&c); CHECK(dd_take_event(&c, &e) && (e.flags & 8) && e.checkin_ctr == 1);
    dd_format_fd(&e, 3, buf, sizeof buf); fputs(buf, stdout);
    /* commands */
    CHECK(dd_command(&c, "SET HEIGHT 9.5", rep, sizeof rep) == 1 && c.p.height_x10 == 95 && c.p.setting_ver == 1); fputs(rep, stdout);
    CHECK(dd_command(&c, "SET HEIGHT 13", rep, sizeof rep) == 0 && c.p.height_x10 == 95);
    CHECK(dd_command(&c, "SET HEIGHT 7.9", rep, sizeof rep) == 0); CHECK(dd_command(&c, "SET HEIGHT abc", rep, sizeof rep) == 0);
    CHECK(dd_command(&c, "SET HEIGHT 12", rep, sizeof rep) == 1 && c.p.height_x10 == 120);
    CHECK(dd_command(&c, "GET HEIGHT", rep, sizeof rep) == 0 && strstr(rep, "HEIGHT_IN 12.0")); fputs(rep, stdout);
    /* ---- journal (two sectors, one word per record) ---- */
    memset(flash, 0xFF, sizeof flash); power_up(); dd_saved_t q = S(0, 0, 0, 0, 0, 0);
    CHECK(!dd_store_load(&F, &q)); CHECK(dd_store_maintain(&F) == 0 && erases == 0);        /* blank chip: format, no erase */
    p.height_x10 = 90; p.setting_ver = 1; CHECK(dd_store_save_params(&F, &p) == 0);
    dd_saved_t e1 = S(5, 2, 8, 1, 90, 1); CHECK(dd_store_save_event(&F, &e1) == 0);
    CHECK(dd_store_load(&F, &q) && q.p.height_x10 == 90 && q.event_id == 5 && q.drop_count == 2 && q.checkin_ctr == 8 && q.latched == 1);
    /* a torn word is skipped, the previous record wins; a flipped bit fails the CRC */
    p.height_x10 = 110; p.setting_ver = 2; arm(0); CHECK(dd_store_save_params(&F, &p) < 0); power_up();
    CHECK(dd_store_load(&F, &q) && q.p.height_x10 == 90);
    { uint8_t sv[JB]; memcpy(sv, flash, sizeof sv); flash[16] ^= 1;                              /* word 2 = the E record */
      dd_saved_t t; memset(&t, 0, sizeof t); CHECK(dd_store_load(&F, &t)); CHECK(t.event_id == 0 && t.p.height_x10 == 90); memcpy(flash, sv, sizeof sv); }
    /* ROLLOVER IS WORD-ONLY AND SURVIVES A CUT AT EVERY STEP (P1 a). Fill the active sector, then cut during the rollover. */
    for (int cutp = 0; cutp <= 3; cutp++) {
        memset(flash, 0xFF, sizeof flash); power_up(); erases = 0;
        CHECK(dd_store_maintain(&F) == 0);
        p.height_x10 = 95; p.setting_ver = 3; CHECK(dd_store_save_params(&F, &p) == 0);
        dd_saved_t last = S(7, 3, 16, 1, 95, 3); CHECK(dd_store_save_event(&F, &last) == 0);      /* latched flag set */
        for (unsigned i = 0; i < DD_SECTOR_WORDS - 1 - 2 - 1; i++) { dd_saved_t f2 = last; f2.checkin_ctr = (uint16_t)(16 + i); f2.event_id = last.event_id; CHECK(dd_store_save_event(&F, &f2) == 0); }
        CHECK(dd_store_save_event(&F, &last) == 0);                                              /* last record fits: sector now full */
        int e0 = erases; dd_saved_t nxt = S(8, 3, 20, 1, 95, 3); arm(cutp);
        int r = dd_store_save_event(&F, &nxt); power_up();
        CHECK(erases == e0);                                                                     /* no erase during an event */
        CHECK(dd_store_load(&F, &q)); CHECK(q.latched == 1); CHECK(q.event_id == (r == 0 ? 8 : 7)); CHECK(q.p.height_x10 == 95 && q.drop_count == 3);
        if (r < 0) { CHECK(dd_store_save_event(&F, &nxt) == DD_ST_NO_SPARE); CHECK(dd_store_maintain(&F) == 0 && erases == e0 + 1);    /* half-written spare: erased by maintain */
                     CHECK(dd_store_save_event(&F, &nxt) == 0); CHECK(dd_store_load(&F, &q) && q.event_id == 8 && q.latched == 1); }
    }
    /* rollover completed: old sector retired, erased only by maintain, and only with a good cell */
    /* rollover done, old sector retired; the weak cell never erases; no spare yet: the write is refused, the state is kept */
    { memset(flash, 0xFF, sizeof flash); power_up(); erases = 0; mv = 2300; CHECK(dd_store_maintain(&F) == 0);
      dd_saved_t s2 = S(1, 1, 8, 1, 100, 1); int rc = 0, ok_id = 0;
      for (int i = 0; i < 400 && rc == 0; i++) { s2.event_id = (uint16_t)(1 + i); rc = dd_store_save_event(&F, &s2); if (rc == 0) ok_id = s2.event_id; }
      CHECK(rc == DD_ST_NO_SPARE); CHECK(erases == 0); CHECK(ok_id > 127);                       /* one rollover happened, the second was refused */
      CHECK(dd_store_load(&F, &q) && q.event_id == ok_id && q.latched == 1);                     /* nothing lost */
      CHECK(dd_store_maintain(&F) == 1 && erases == 0);                                          /* still weak: deferred */
      mv = 3000; CHECK(dd_store_maintain(&F) == 0 && erases == 1); s2.event_id = (uint16_t)(ok_id + 1); CHECK(dd_store_save_event(&F, &s2) == 0);
      CHECK(dd_store_load(&F, &q) && q.event_id == ok_id + 1); }
    /* an invalid or out-of-range battery reading fails closed, erase is never called */
    { memset(flash, 0xFF, sizeof flash); power_up(); erases = 0; mv = 2300; CHECK(dd_store_maintain(&F) == 0);
      dd_saved_t s2 = S(1, 1, 8, 1, 100, 1); int rc = 0;
      for (int i = 0; i < 400 && rc == 0; i++) { s2.event_id = (uint16_t)(1 + i); rc = dd_store_save_event(&F, &s2); }
      CHECK(rc == DD_ST_NO_SPARE);                                                               /* a retired sector waits for an erase */
      const uint16_t bad_mv[] = { DD_VINB_INVALID_MV, (uint16_t)(DD_VINB_MAX_VALID_MV + 1u), 9000u };
      for (unsigned b = 0; b < 3; b++) { mv = bad_mv[b]; CHECK(dd_store_maintain(&F) == 1 && erases == 0); }
      mv = 3000; CHECK(dd_store_maintain(&F) == 0 && erases == 1); }
    /* ---- event ids never repeat across resets (P1 b): 60 resets, rollovers inside, ids strictly rising ---- */
    { memset(flash, 0xFF, sizeof flash); power_up(); erases = 0; mv = 3000; dd_ctx_t k; dd_params_t pp = { 100, 0 }; int last_id = 0, bad = 0, checkin_last = 0, ci_bad = 0;
      for (int boot = 0; boot < 60; boot++) {
          dd_saved_t st; int have = dd_store_load(&F, &st); CHECK(dd_store_maintain(&F) >= 0);
          dd_init(&k, &pp); dd_restore(&k, have ? &st : 0, boot % 2);                                  /* alternate power loss and user reset */
          if (dd_take_saved(&k, &st)) CHECK(dd_store_save_event(&F, &st) == 0);
          for (int n = 0; n < 5; n++) {
              dd_on_freefall(&k, 1000); dd_on_impact(&k, 1000 + 227, 100);
              dd_saved_t sv; if (dd_take_saved(&k, &sv)) CHECK(dd_store_save_event(&F, &sv) == 0);     /* stored before the line is printed */
              dd_event_t ev; CHECK(dd_take_event(&k, &ev)); if ((int)ev.event_id <= last_id) bad++; last_id = ev.event_id;
              dd_poll(&k, 1000 + 227 + 3000);
              dd_checkin(&k); if (dd_take_saved(&k, &sv)) CHECK(dd_store_save_event(&F, &sv) == 0);
              CHECK(dd_take_event(&k, &ev)); if ((int)ev.checkin_ctr <= checkin_last) ci_bad++; checkin_last = ev.checkin_ctr;
          }
      }
      CHECK(bad == 0); CHECK(ci_bad == 0); CHECK(last_id == 300); CHECK(erases >= 1); }
    /* a failed save keeps no snapshot: the retry writes the NEWEST state; the failure is reported */
    { memset(flash, 0xFF, sizeof flash); power_up(); erases = 0; mv = 2300; dd_store_maintain(&F); dd_ctx_t k; dd_params_t pp = { 100, 0 }; dd_init(&k, &pp);
      int fails_seen = 0, ev_id = 0;
      for (int i = 0; i < 300; i++) { dd_on_impact(&k, 1000u + 3000u * (unsigned)i, 60); dd_event_t ev; dd_take_event(&k, &ev); dd_poll(&k, 1000u + 3000u * (unsigned)i + 2500u);
          ev_id = ev.event_id; if (dd_persist(&F, &k) < 0) { fails_seen++; CHECK(k.persist_needed == 1); break; } }
      CHECK(fails_seen == 1);                                                                   /* the status is returned, not dropped */
      dd_on_impact(&k, 900000, 60); { dd_event_t ev; dd_take_event(&k, &ev); ev_id = ev.event_id; }   /* a newer event while the write is still failing */
      mv = 3000; CHECK(dd_store_maintain(&F) == 0); CHECK(dd_persist(&F, &k) == 0);
      CHECK(dd_store_load(&F, &q) && q.event_id == ev_id && ev_id == k.event_id); }          /* newest id stored, not the older snapshot */
    /* LED latch: power loss relights, a user reset clears and records the clear */
    { dd_ctx_t k; dd_params_t pp = { 100, 0 }; dd_saved_t st = S(9, 4, 16, 1, 100, 0), o2;
      dd_init(&k, &pp); dd_restore(&k, &st, 1); CHECK(k.led_latched == 1 && k.event_id == 9 && k.drop_count == 4);
      dd_init(&k, &pp); dd_restore(&k, &st, 0); CHECK(k.led_latched == 0 && k.event_id == 9); CHECK(dd_take_saved(&k, &o2) && o2.latched == 0 && o2.checkin_ctr == 16 + DD_CHECKIN_PERSIST_EVERY); }
    /* ---- Weak cell and a journal with no erased spare: the record cannot be stored until maintain can erase ---- */
    for (int scen = 0; scen < 3; scen++) {
        memset(flash, 0xFF, sizeof flash); power_up(); erases = 0; mv = 2300; CHECK(dd_store_maintain(&F) == 0);
        { dd_saved_t s2 = S(1, 1, 8, 1, 100, 1); int rc = 0, ok_id = 0; for (int i = 0; i < 400 && rc == 0; i++) { s2.event_id = (uint16_t)(1 + i); rc = dd_store_save_event(&F, &s2); if (rc == 0) ok_id = s2.event_id; }
          CHECK(rc == DD_ST_NO_SPARE); dd_ctx_t k; dd_params_t pp = { 100, 0 }; dd_init(&k, &pp); k.event_id = (uint16_t)ok_id; k.persist_needed = 0;
          dd_event_t ev; ADAPTER_RESET();
          dd_on_impact(&k, 1000, 100);                                                   /* event A: the record cannot be stored */
          CHECK(!pump(&k, 1000, &ev) && !pump(&k, 1100, &ev) && EVENTS_WAITING(&k) == 1);
          if (scen == 0) {
              /* (P1 persistence) recovery: the cell recovers, nothing else happens but time passes; the held event must come out by itself */
              dd_on_impact(&k, 1500, 100);                                               /* event B inside the report window: pending */
              dd_poll(&k, 3100);                                                         /* window ends: B is queued (P1 overwrite: must not replace A) */
              CHECK(!pump(&k, 3200, &ev));
              mv = 3000;
              int got = 0, ids[3] = { 0, 0, 0 }; for (uint32_t t = 3300; t <= 6000 && got < 3; t += 100) { dd_poll(&k, t); while (pump(&k, t, &ev) && got < 3) ids[got++] = ev.event_id; }
              CHECK(got == 2 && ids[0] == ok_id + 1 && ids[1] == ok_id + 2);              /* both events, in order, no overwrite */
              CHECK(dd_store_load(&F, &q) && q.event_id == ok_id + 2);
          } else if (scen == 1) {
              /* check-in while held: BUSY only while the retry fails; once the cell recovers CHECKIN itself runs maintain and the persist retry */
              CHECK(do_checkin(&k, 1200) < 0);
              mv = 3000; CHECK(do_checkin(&k, 1300) == 0);                               /* old code: BUSY forever (maintain sits behind the BUSY return) */
              CHECK(pump(&k, 1300, &ev) && ev.event_id == ok_id + 1 && !(ev.flags & 64));
          } else {
#ifndef OLD_MAIN
              /* permanent failure: the retry is rate limited, after DD_PERSIST_GIVEUP_MS the line goes out flagged "not persisted", the id is kept for the retry */
              int e0 = erases; for (uint32_t t = 1100; t < 1000 + DD_PERSIST_GIVEUP_MS; t += 100) CHECK(pump(&k, t, &ev) == 0);
              CHECK(erases == e0);
              CHECK(pump(&k, 1000 + DD_PERSIST_GIVEUP_MS, &ev) == 2 && (ev.flags & DD_FLAG_NOT_PERSISTED) && ev.event_id == ok_id + 1);
              for (int i = 0; i < 6; i++) { dd_on_impact(&k, 20000u + 3000u * (unsigned)i, 100); }      /* more events than the FIFO holds while flash keeps failing */
              CHECK(EVENTS_WAITING(&k) <= (int)DD_OUTQ_DEPTH);
              mv = 3000; { int n = 0, r; for (uint32_t t = 50000; t < 56000; t += 250) { dd_poll(&k, t); while ((r = pump(&k, t, &ev))) { n++; (void)r; } }
                           CHECK(n >= 1 && !k.persist_needed && dd_store_load(&F, &q) && q.event_id == k.event_id); } /* recovery: the record is stored later, from the newest state */
#endif
          } } }
#ifndef OLD_MAIN
    /* overflow: a full FIFO counts the loss, never overwrites */
    { dd_ctx_t k; dd_params_t pp = { 100, 0 }; dd_event_t ev; dd_init(&k, &pp);
      for (unsigned i = 0; i < DD_OUTQ_DEPTH + 2; i++) { dd_on_impact(&k, 1000u + 3000u * i, 100); dd_poll(&k, 1000u + 3000u * i + 2500u); }
      CHECK(k.lost_events == 2 && dd_events_waiting(&k) == (int)DD_OUTQ_DEPTH && dd_take_event(&k, &ev) && ev.event_id == 1); }
#endif
    /* free fall inside the report window: the window ends mid fall, the impact still finds its fall (drop, 227 ms); a lost impact times out */
    { dd_ctx_t k; dd_params_t pp = { 100, 0 }; dd_event_t ev; dd_init(&k, &pp); dd_on_impact(&k, 1000, 50); dd_take_event(&k, &ev);
      dd_on_freefall(&k, 2900); dd_poll(&k, 3000); dd_on_impact(&k, 2900 + 227, 120);
      CHECK(dd_take_event(&k, &ev) && ((ev.flags >> 4) & 3) == DD_CLASS_DROP && ev.freefall_ms == 227);
      dd_poll(&k, 9000); dd_on_impact(&k, 10000, 50); dd_take_event(&k, &ev); dd_on_freefall(&k, 10100); dd_poll(&k, 10100 + DD_FF_WAIT_TIMEOUT_MS + 1); CHECK(!k.rep_armed); }
    printf("%s\n", fails ? "HOST FAIL" : "HOST OK"); return fails != 0;
}
