/* Fox Red Labs: R5FSS0-0 host for the PRU edge-capture bench (am243x/pru-edgecap).
 * PRU0 of ICSSG0 (gen.asm) drives pulses of known width on R30 bit 16 (pad PRG0_PRU0_GPO16); RTU_PRU0 (cap.asm) reads R31 bit 16 and logs
 * every edge with a cycle stamp into shared RAM. The host loads both, then checks the logged widths and periods against the generator's
 * cycle model and prints FRL_EC lines. Control run first with the pad's GPI feedback off (GPM_BIDI = 0), then the real runs with it on. */
#include <stdio.h>
#include <string.h>
#include <kernel/dpl/DebugP.h>
#include <kernel/dpl/ClockP.h>
#include <kernel/dpl/CycleCounterP.h>
#include <drivers/pruicss.h>
#include <drivers/pinmux.h>
#include "ti_drivers_config.h"
#include "ti_drivers_open_close.h"
#include "ti_board_open_close.h"
#include <gen_bin.h>
#include <cap_bin.h>

#define SH        ((volatile uint32_t *)0x30010000u)
#define EV        ((volatile uint32_t *)0x30018000u)
#define NEV       4096u
#define KICK0     (*(volatile uint32_t *)0x43005008u)
#define KICK1     (*(volatile uint32_t *)0x4300500Cu)
#define ICSSG0_C0 (*(volatile uint32_t *)0x43004100u)
#define ICSSG0_C1 (*(volatile uint32_t *)0x43004104u)
#define GAP       500u
#define NROWS     10u
static const uint32_t rown[NROWS] = {1, 2, 3, 4, 9, 24, 49, 99, 499, 4999};
#define REPS      100u

static PRUICSS_Handle gPru;

static void pad_cfg(uint32_t v)
{
    Pinmux_PerCfg_t c[2] = {{PIN_PRG0_PRU0_GPO16, v}, {PINMUX_END, 0}};
    Pinmux_config(c, PINMUX_DOMAIN_ID_MAIN);
}
static void bidi(uint32_t on)
{
    KICK0 = 0x68EF3490u; KICK1 = 0xD172BC5Au;
    if (on) { ICSSG0_C0 |= (1u << 16); ICSSG0_C1 |= (1u << 16); }
    else    { ICSSG0_C0 &= ~(1u << 16); ICSSG0_C1 &= ~(1u << 16); }
}

/* returns number of events; fills stats */
static uint32_t one_run(const char *tag, uint32_t reps, uint32_t *r5f_us)
{
    PRUICSS_disableCore(gPru, PRUICSS_PRU0);
    PRUICSS_disableCore(gPru, PRUICSS_RTU_PRU0);
    memset((void *)(uintptr_t)SH, 0, 0x200);
    for (uint32_t i = 0; i < NEV * 2; i++) EV[i] = 0;
    SH[1] = NROWS; SH[3] = GAP;
    for (uint32_t i = 0; i < NROWS; i++) { SH[0x10 / 4 + 2 * i] = rown[i]; SH[0x10 / 4 + 2 * i + 1] = reps; }
    PRUICSS_loadFirmware(gPru, PRUICSS_PRU0, GenFirmware_0, sizeof(GenFirmware_0));
    PRUICSS_loadFirmware(gPru, PRUICSS_RTU_PRU0, CapFirmware_0, sizeof(CapFirmware_0));
    PRUICSS_enableCore(gPru, PRUICSS_RTU_PRU0);
    for (int i = 0; i < 100 && SH[0x100 / 4] != 0x52554E21u; i++) ClockP_usleep(100);
    PRUICSS_enableCore(gPru, PRUICSS_PRU0);
    uint32_t c0 = CycleCounterP_getCount32();
    SH[0] = 1;
    uint32_t spins = 0;
    while (SH[2] != 0x600D600Du && spins < 20000u) { spins++; ClockP_usleep(10); }
    uint32_t c1 = CycleCounterP_getCount32();
    ClockP_usleep(2000);
    PRUICSS_disableCore(gPru, PRUICSS_RTU_PRU0);
    *r5f_us = (c1 - c0) / 800u;
    uint32_t n = 0;
    while (n < NEV && (EV[2 * n] != 0 || EV[2 * n + 1] != 0)) n++;
    if (0) DebugP_log("FRL_EC pc gen=%08x ctl=%08x rtu=%08x ctl=%08x\r\n", (unsigned)*(volatile uint32_t*)0x30022004u,(unsigned)*(volatile uint32_t*)0x30022000u,(unsigned)*(volatile uint32_t*)0x30023004u,(unsigned)*(volatile uint32_t*)0x30023000u);
    DebugP_log("FRL_EC %s gen_done=%u events=%u r5f_us=%u\r\n", tag, (SH[2] == 0x600D600Du), n, *r5f_us);
    return n;
}

static void analyse(const char *tag, uint32_t n, uint32_t reps, uint32_t r5f_us)
{
    uint32_t idx = 0, bad = 0, ok_rows = 0;
    for (uint32_t r = 0; r < NROWS; r++) {
        uint32_t wmin = 0xFFFFFFFFu, wmax = 0, pmin = 0xFFFFFFFFu, pmax = 0, prev_rise = 0, pc = 0, np = 0;
        uint64_t wsum = 0, psum = 0;
        for (uint32_t k = 0; k < reps; k++) {
            if (idx + 1 >= n) { bad++; break; }
            uint32_t ts_r = EV[2 * idx], lv_r = EV[2 * idx + 1], ts_f = EV[2 * (idx + 1)], lv_f = EV[2 * (idx + 1) + 1];
            if (lv_r != 1 || lv_f != 0) { bad++; idx++; k--; continue; }
            uint32_t w = ts_f - ts_r;
            wsum += w; if (w < wmin) wmin = w; if (w > wmax) wmax = w; np++;
            if (pc) { uint32_t p = ts_r - prev_rise; psum += p; if (p < pmin) pmin = p; if (p > pmax) pmax = p; }
            pc++; prev_rise = ts_r; idx += 2;
        }
        uint32_t expw = 2 * rown[r] + 2, expp = 2 * rown[r] + 2 * GAP + 6;
        DebugP_log("FRL_EC %s row n=%u pulses=%u width_cyc exp=%u min=%u mean_x100=%u max=%u | period_cyc exp=%u min=%u mean_x100=%u max=%u\r\n",
            tag, (unsigned)rown[r], (unsigned)np, (unsigned)expw, (unsigned)wmin, (unsigned)(np ? wsum * 100 / np : 0), (unsigned)wmax,
            (unsigned)expp, (unsigned)pmin, (unsigned)(np > 1 ? psum * 100 / (np - 1) : 0), (unsigned)pmax);
        if (np == reps) ok_rows++;
    }
    uint32_t lastts = n ? EV[2 * (n - 1)] : 0;
    DebugP_log("FRL_EC %s summary events=%u rows_complete=%u/%u skipped=%u last_ts_cyc=%u r5f_us=%u\r\n", tag, (unsigned)n, (unsigned)ok_rows, (unsigned)NROWS, (unsigned)bad, (unsigned)lastts, (unsigned)r5f_us);
}

void pru_io_empty_example_main(void *args)
{
    Drivers_open();
    int status = Board_driversOpen();
    DebugP_assert(SystemP_SUCCESS == status);
    gPru = PRUICSS_open(CONFIG_PRU_ICSS0);
    PRUICSS_initMemory(gPru, PRUICSS_DATARAM(PRUICSS_PRU0));
    PRUICSS_initMemory(gPru, PRUICSS_SHARED_RAM);
    uint32_t us;
    DebugP_log("FRL_EC START\r\n");
    uint32_t n;
    bidi(0);
    DebugP_log("FRL_EC ctrl0=%08x ctrl1=%08x after clearing bit 16\r\n", (unsigned)ICSSG0_C0, (unsigned)ICSSG0_C1);
    pad_cfg(PIN_MODE(7) | PIN_INPUT_ENABLE | PIN_PULL_DISABLE);   /* pad is GPIO mode: PRU0 does not drive it */
    n = one_run("ctl_pad_gpio_mode", REPS, &us);
    pad_cfg(PIN_MODE(0) | PIN_PULL_DISABLE);                       /* GPO mode, pad input buffer off */
    n = one_run("ctl_gpo_input_off", REPS, &us);
    pad_cfg(PIN_MODE(0) | PIN_INPUT_ENABLE | PIN_PULL_DISABLE);  /* GPO mode, input on, BIDI 0 */
    n = one_run("ctl_gpo_input_on_bidi0", REPS, &us);
    bidi(1);
    DebugP_log("FRL_EC ctrl0=%08x ctrl1=%08x after setting bit 16\r\n", (unsigned)ICSSG0_C0, (unsigned)ICSSG0_C1);
    pad_cfg(PIN_MODE(0) | PIN_PULL_DISABLE);
    n = one_run("ctl_gpo_input_off_bidi1", REPS, &us);
    pad_cfg(PIN_MODE(0) | PIN_INPUT_ENABLE | PIN_PULL_DISABLE);
    for (int run = 1; run <= 3; run++) {
        char tag[16]; snprintf(tag, sizeof tag, "run%d", run);
        n = one_run(tag, REPS, &us);
        analyse(tag, n, REPS, us);
    }
    DebugP_log("FRL_EC END\r\n");
    while (1) ClockP_usleep(1000);
}
