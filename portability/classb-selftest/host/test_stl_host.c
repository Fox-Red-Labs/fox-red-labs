/* Host proof of the portable self-test code: the March C- against a memory with injected faults, the CRC against an independent Python
 * reference, the clock judge, the watchdog state machine with a fake port, the stack guard and the flow counter.
 * The CPU register test is Arm assembly: it is not run here (it runs on a board). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "stl.h"
static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL "); } else printf("ok   "); printf(__VA_ARGS__); printf("\n"); } while (0)

/* ---- a memory with a fault in it ---- */
enum { F_NONE, F_SA0, F_SA1, F_TF_UP, F_TF_DOWN, F_CFID, F_ALIAS };
#define NW 64
static uint32_t mem[NW]; static int ftype, fa, fb, fbit, fval;     /* fa: the faulty (or aggressor) cell, fb: the victim, fbit: bit, fval: forced value */
static uint32_t rd(uint32_t i) {
  uint32_t v = mem[i];
  if (ftype == F_SA0 && i == (uint32_t)fa) v &= ~(1u << fbit);
  if (ftype == F_SA1 && i == (uint32_t)fa) v |= (1u << fbit);
  if (ftype == F_ALIAS && i == (uint32_t)fb) v = mem[fa];
  return v;
}
static void wr(uint32_t i, uint32_t v) {
  if (ftype == F_TF_UP && i == (uint32_t)fa && !(mem[i] & (1u << fbit)) && (v & (1u << fbit))) v &= ~(1u << fbit);       /* cannot rise */
  if (ftype == F_TF_DOWN && i == (uint32_t)fa && (mem[i] & (1u << fbit)) && !(v & (1u << fbit))) v |= (1u << fbit);      /* cannot fall */
  uint32_t old = mem[i]; mem[i] = v;
  if (ftype == F_CFID && i == (uint32_t)fa) {                                /* a rising edge on the aggressor bit forces the victim bit */
    int rise = !(old & (1u << fbit)) && (v & (1u << fbit)); if (rise) { if (fval) mem[fb] |= (1u << fbit); else mem[fb] &= ~(1u << fbit); }
  }
  if (ftype == F_ALIAS && i == (uint32_t)fb) mem[fa] = v;                    /* two addresses reach one cell */
}
#define MARCH_RD(i) rd(i)
#define MARCH_WR(i, v) wr(i, v)
#include "stl_march.inc"
static int detects(int t, int a, int b, int bit, int val) { ftype = t; fa = a; fb = b; fbit = bit; fval = val; memset(mem, 0xA5, sizeof mem); return !march_c_range(NW); }

/* ---- the fake port for the watchdog and clock ---- */
static int p_wdt_cause, p_armed;
int stl_port_reset_was_wdt(void) { return p_wdt_cause; }
void stl_port_wdg_arm_short(void) { p_armed++; }
void stl_port_wdg_disarm_or_feed(void) { }
uint32_t stl_port_clock_hz(void) { return 32000000u; }

int main(void) {
  int n, miss;
  /* March C-: no fault, then every fault class */
  ftype = F_NONE; memset(mem, 0xA5, sizeof mem); CHECK(march_c_range(NW) == 1, "March C- passes a good memory of %d words", NW);
  miss = 0; n = 0; for (int a = 0; a < NW; a++) for (int b = 0; b < 32; b++) { n++; if (!detects(F_SA0, a, 0, b, 0)) miss++; }
  CHECK(miss == 0, "stuck-at-0 found in %d of %d cells", n - miss, n);
  miss = 0; n = 0; for (int a = 0; a < NW; a++) for (int b = 0; b < 32; b++) { n++; if (!detects(F_SA1, a, 0, b, 0)) miss++; }
  CHECK(miss == 0, "stuck-at-1 found in %d of %d cells", n - miss, n);
  miss = 0; n = 0; for (int a = 0; a < NW; a++) for (int b = 0; b < 32; b++) { n++; if (!detects(F_TF_UP, a, 0, b, 0)) miss++; }
  CHECK(miss == 0, "transition fault, cannot rise, found in %d of %d cells", n - miss, n);
  miss = 0; n = 0; for (int a = 0; a < NW; a++) for (int b = 0; b < 32; b++) { n++; if (!detects(F_TF_DOWN, a, 0, b, 0)) miss++; }
  CHECK(miss == 0, "transition fault, cannot fall, found in %d of %d cells", n - miss, n);
  miss = 0; n = 0; for (int a = 0; a < NW; a++) for (int b = 0; b < NW; b++) { if (a == b) continue; n++; if (!detects(F_ALIAS, a, b, 0, 0)) miss++; }
  CHECK(miss == 0, "address fault (two addresses, one cell) found in %d of %d pairs", n - miss, n);
  miss = 0; n = 0; for (int a = 0; a < NW; a++) for (int b = 0; b < NW; b++) { if (a == b) continue; for (int v = 0; v < 2; v++) { n++; if (!detects(F_CFID, a, b, (a * 7 + b * 3) % 32, v)) miss++; } }
  CHECK(miss == 0, "idempotent coupling fault (rising edge on one cell forces another) found in %d of %d cases", n - miss, n);

  /* transparent test on real memory */
  { uint32_t buf[40], ref[40], cur = 0; for (int i = 0; i < 40; i++) ref[i] = buf[i] = 0x9E3779B9u * (uint32_t)(i + 1);
    int ok = 1; for (int k = 0; k < 7; k++) if (stl_ram_march_c_transparent(buf, 40, 16, &cur) != STL_PASS) ok = 0;
    CHECK(ok && memcmp(buf, ref, sizeof buf) == 0, "transparent March C- keeps 40 live words intact over 7 calls of 16 (3 calls cover them, then it wraps); cursor %u", (unsigned)cur);
    uint32_t big[256]; for (int i = 0; i < 256; i++) big[i] = (uint32_t)i * 2654435761u;
    CHECK(stl_ram_march_c_full(big, 256) == STL_PASS, "full March C- on 256 real host words passes"); }

  /* CRC against the Python reference (host/crc_ref.py) */
  { uint32_t z[16] = { 0 }, o[16], r[64], l[256], x = 12345; for (int i = 0; i < 16; i++) o[i] = 0xFFFFFFFFu; for (int i = 0; i < 64; i++) r[i] = (uint32_t)i;
    for (int i = 0; i < 256; i++) { x = x * 1664525u + 1013904223u; l[i] = x; }
    CHECK(stl_crc32_update(0xFFFFFFFFu, z, 16) == 0x93394E51u, "CRC of 16 zero words = 0x93394E51 (reference)");
    CHECK(stl_crc32_update(0xFFFFFFFFu, o, 16) == 0xA21E790Fu, "CRC of 16 all-ones words = 0xA21E790F (reference)");
    CHECK(stl_crc32_update(0xFFFFFFFFu, r, 64) == 0x1594B472u, "CRC of the ramp 0..63 = 0x1594B472 (reference)");
    uint32_t ref = stl_crc32_update(0xFFFFFFFFu, l, 256); CHECK(ref == 0x8416CEEEu, "CRC of 256 LCG words = 0x8416CEEE (reference)");
    stl_crc_run_t run; stl_status_t s; stl_crc_run_init(&run, l, l + 256); int steps = 0; while ((s = stl_crc_run_step(&run, 37, ref)) == STL_RUNNING) steps++;
    CHECK(s == STL_PASS && steps == 6, "run-time CRC in slices of 37 words gives the same value (%d slices) and PASS", steps + 1);
    int found = 0; for (int w = 0; w < 256; w++) for (int b = 0; b < 32; b++) { l[w] ^= 1u << b; if (stl_crc32_update(0xFFFFFFFFu, l, 256) != ref) found++; l[w] ^= 1u << b; }
    CHECK(found == 256 * 32, "every one of %d single-bit flips in 1 kB changes the CRC (%d found)", 256 * 32, found);
    l[100] ^= 0x10; stl_crc_run_init(&run, l, l + 256); while ((s = stl_crc_run_step(&run, 64, ref)) == STL_RUNNING) { }
    CHECK(s == STL_FAIL, "run-time CRC reports FAIL after one bit flips"); }

  /* clock */
  CHECK(stl_clock_judge(32000000u, 32000000u, 100000) == STL_PASS && stl_clock_judge(33500000u, 32000000u, 100000) == STL_PASS && stl_clock_judge(30500000u, 32000000u, 100000) == STL_PASS, "clock judge: 0, +4.7 and -4.7 percent pass at 10 percent");
  CHECK(stl_clock_judge(35300000u, 32000000u, 100000) == STL_FAIL && stl_clock_judge(28700000u, 32000000u, 100000) == STL_FAIL && stl_clock_judge(0, 32000000u, 100000) == STL_FAIL, "clock judge: +10.3, -10.3 percent and a stopped clock fail");
  CHECK(stl_clock_judge(32032000u, 32000000u, 1000) == STL_PASS && stl_clock_judge(32033000u, 32000000u, 1000) == STL_FAIL, "clock judge: edge of a 1000 ppm window is exact");

  /* watchdog */
  { stl_wdg_marker_t m; memset(&m, 0xEE, sizeof m); p_armed = 0; p_wdt_cause = 0;
    stl_status_t s = stl_wdg_selftest(&m);   /* first boot: arms, loops, comes back FAIL only because the fake never resets */
    CHECK(p_armed == 1 && s == STL_FAIL, "watchdog test, first boot: arms it once (here the fake does not reset, so it reports FAIL)");
    m.magic = 0x57444754u; m.magic_inv = ~0x57444754u; p_wdt_cause = 1;
    CHECK(stl_wdg_selftest(&m) == STL_PASS && m.magic == 0, "watchdog test, second boot with a watchdog reset cause: PASS and the marker cleared");
    m.magic = 0x57444754u; m.magic_inv = ~0x57444754u; p_wdt_cause = 0;
    CHECK(stl_wdg_selftest(&m) == STL_FAIL, "watchdog test, second boot with another reset cause: FAIL");
    m.magic = 0x57444754u; m.magic_inv = 0; p_armed = 0; p_wdt_cause = 1; stl_wdg_selftest(&m);
    CHECK(p_armed == 1, "a damaged marker (magic without its inverse) counts as a first boot"); }

  /* stack guard and flow */
  { uint32_t st[16]; stl_stack_paint(st, 16); int a = stl_stack_check(st, 16) == STL_PASS; st[15] = 1; int b = stl_stack_check(st, 16) == STL_FAIL;
    CHECK(a && b, "stack guard: painted area passes, one changed word fails"); }
  { stl_flow_reset(); for (uint32_t i = 1; i <= 9; i++) stl_flow_step(i); int ok = stl_flow_ok(45);
    stl_flow_reset(); for (uint32_t i = 1; i <= 9; i++) if (i != 5) stl_flow_step(i); int skipped = !stl_flow_ok(45);
    stl_flow_reset(); for (uint32_t i = 1; i <= 9; i++) { stl_flow_step(i); if (i == 3) stl_flow_step(3); } int twice = !stl_flow_ok(45);
    stl_flow_reset(); for (uint32_t i = 1; i <= 9; i++) stl_flow_step(i); stl_flow ^= 0x100; int corrupt = !stl_flow_ok(45);
    CHECK(ok && skipped && twice && corrupt, "flow counter: complete pass ok; a skipped step, a repeated step and a flipped bit in the counter are caught"); }
  printf("STL HOST CHECK: %s (%d checks passed, %d failed)\n", fails ? "FAIL" : "PASS", checks - fails, fails);
  return fails != 0;
}
