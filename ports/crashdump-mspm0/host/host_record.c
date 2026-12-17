/* SPDX-License-Identifier: BSD-3-Clause */
/* Host test helper: builds records with the kit's own crashdump_build() and prints them as the firmware would, so the Python decoder
 * is tested against the C code's layout and CRC. Build: cc -DCRASHDUMP_HOST_TEST -I../crashdump host_record.c
 *   host_record frame      one record with a full frame and stack words
 *   host_record noframe    a record whose frame was unreadable (stack gone)
 *   host_record lifecycle  init -> not pending; build into the state; init again -> pending; read; clear -> not pending (prints PASS/FAIL lines)
 *   host_record damaged    the same record with one bit flipped (the decoder must report a bad CRC) */
#include <stdio.h>
#include <string.h>
#include "crashdump.c"   /* the file itself, so the test can see crashdump_state */

static void put(char c) { putchar(c); }

int main(int argc, char **argv)
{
    uint32_t rec[CRASHDUMP_RECORD_WORDS], stack[CRASHDUMP_STACK_WORDS], r4[8] = {4, 5, 6, 7, 8, 9, 10, 11};
    const uint32_t frame[8] = {0x10, 0x11, 0x12, 0x13, 0x1C, 0x000001A5u, 0x00000000u, 0x41000000u};
    struct crashdump_in in;
    for (uint32_t i = 0; i < CRASHDUMP_STACK_WORDS; i++) stack[i] = 0xA0000000u + i;
    memset(&in, 0, sizeof in);
    in.kind = CD_KIND_HARDFAULT; in.msp = 0x20207900u; in.psp = 0; in.exc_return = 0xFFFFFFF9u; in.cycles = 1234;
    in.frame = frame; in.r4_r11 = r4; in.stack = stack; in.nstack = CRASHDUMP_STACK_WORDS; in.fault_sp = 0x20207920u;
    const char *m = argc > 1 ? argv[1] : "frame";
    if (!strcmp(m, "noframe")) {
        in.frame = 0; in.stack = 0; in.nstack = 0; in.flags_extra = CD_F_SP_OUTSIDE; in.fault_sp = 0x201FFFF0u;
        crashdump_build(rec, &in, 0xC0DE0001u, 0x1D);
    } else if (!strcmp(m, "lifecycle")) {
        int ok = 1;
        crashdump_init(0x20200000u, 0x20208000u, 0x20207980u, 0xC0DE0001u, 0x1D);
        printf("%s never-written: not pending\n", crashdump_pending() ? "FAIL" : "PASS"); ok &= !crashdump_pending();
        crashdump_build(crashdump_state.rec, &in, 0xC0DE0001u, 0x1D);
        crashdump_init(0x20200000u, 0x20208000u, 0x20207980u, 0xC0DE0002u, 0x1D);
        uint32_t n = 0; const uint32_t *r = crashdump_read(&n);
        printf("%s after a record: pending, %u words\n", (crashdump_pending() && r && n == CRASHDUMP_RECORD_WORDS) ? "PASS" : "FAIL", n);
        ok &= crashdump_pending() && r && n == CRASHDUMP_RECORD_WORDS;
        crashdump_clear();
        printf("%s after clear: not pending, read returns NULL\n", (!crashdump_pending() && !crashdump_read(&n)) ? "PASS" : "FAIL");
        ok &= !crashdump_pending() && !crashdump_read(&n);
        crashdump_build(crashdump_state.rec, &in, 1, 1); crashdump_state.rec[CD_W_R3] ^= 1;   /* damage one bit */
        crashdump_init(0x20200000u, 0x20208000u, 0, 1, 1);
        printf("%s one flipped bit: record dropped\n", crashdump_pending() ? "FAIL" : "PASS"); ok &= !crashdump_pending();
        return ok ? 0 : 1;
    } else if (!strcmp(m, "bounds")) {      /* bounds unknown until init */
        int ok = 1;
        memset(&crashdump_state, 0xA5, sizeof crashdump_state);                       /* a cold start: garbage in .noinit */
        printf("%s garbage block: bounds not ok, no address is inside RAM\n", (!crashdump_bounds_ok() && !crashdump_in_ram(0x20000100u, 4)) ? "PASS" : "FAIL");
        ok &= !crashdump_bounds_ok() && !crashdump_in_ram(0x20000100u, 4);
        memset(&crashdump_state, 0, sizeof crashdump_state);                          /* a zeroed block: also not ok */
        printf("%s zeroed block: bounds not ok\n", crashdump_bounds_ok() ? "FAIL" : "PASS"); ok &= !crashdump_bounds_ok();
        crashdump_init(0x20000000u, 0x20001000u, 0x20000C00u, 1, 0x1D);
        printf("%s after init: bounds ok, inside and outside answered\n", (crashdump_bounds_ok() && crashdump_in_ram(0x20000100u, 32) && !crashdump_in_ram(0x20000FF0u, 32) && !crashdump_in_ram(0x1FFFFFF0u, 4)) ? "PASS" : "FAIL");
        ok &= crashdump_bounds_ok() && crashdump_in_ram(0x20000100u, 32) && !crashdump_in_ram(0x20000FF0u, 32) && !crashdump_in_ram(0x1FFFFFF0u, 4);
        crashdump_state.ram_hi ^= 4;                                                  /* one bound damaged: not ok again */
        printf("%s one damaged bound: bounds not ok\n", crashdump_bounds_ok() ? "FAIL" : "PASS"); ok &= !crashdump_bounds_ok();
        return ok ? 0 : 1;
    } else if (!strcmp(m, "keepfirst")) {   /* the first record is kept, later faults are counted */
        int ok = 1; uint32_t n;
        crashdump_init(0x20000000u, 0x20001000u, 0, 1, 0x1D);
        in.msp = 0x111; ok &= crashdump_store(&in, 1, 0x1D) == 1;
        in.msp = 0x222; ok &= crashdump_store(&in, 1, 0x1D) == 0;
        in.msp = 0x333; ok &= crashdump_store(&in, 1, 0x1D) == 0;
        printf("%s first kept: msp 0x%x, dropped %u\n", (crashdump_state.rec[CD_W_MSP] == 0x111 && crashdump_dropped() == 2) ? "PASS" : "FAIL", crashdump_state.rec[CD_W_MSP], crashdump_dropped());
        ok &= crashdump_state.rec[CD_W_MSP] == 0x111 && crashdump_dropped() == 2;
        crashdump_init(0x20000000u, 0x20001000u, 0, 2, 0x1D);   /* the next boot: record valid, the count survives the reset */
        printf("%s next boot: record pending, dropped still %u, CRC good\n", (crashdump_pending() && crashdump_dropped() == 2 && crashdump_read(&n)) ? "PASS" : "FAIL", crashdump_dropped());
        ok &= crashdump_pending() && crashdump_dropped() == 2;
        crashdump_clear();
        in.msp = 0x444; ok &= crashdump_store(&in, 1, 0x1D) == 1;
        printf("%s after clear: a new fault is stored, dropped %u\n", (crashdump_state.rec[CD_W_MSP] == 0x444 && crashdump_dropped() == 0) ? "PASS" : "FAIL", crashdump_dropped());
        ok &= crashdump_state.rec[CD_W_MSP] == 0x444 && crashdump_dropped() == 0;
        return ok ? 0 : 1;
    } else {
        crashdump_build(rec, &in, 0xC0DE0001u, 0x1D);
        if (!strcmp(m, "damaged")) rec[CD_W_R2] ^= 0x100;
    }
    crashdump_to_hex(put, rec, CRASHDUMP_RECORD_WORDS);
    putchar('\n');
    return 0;
}
