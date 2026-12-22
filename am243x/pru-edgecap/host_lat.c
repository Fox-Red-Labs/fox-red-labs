/* Latency variant (host_lat.c) of the host for the PRU edge-capture bench (am243x/pru-edgecap).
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
#include <gen_bin.h>   /* lat.asm built as GenFirmware */
#include <cap_bin.h>

#define SH        ((volatile uint32_t *)0x30010000u)
#define EV        ((volatile uint32_t *)0x30018000u)
#define NEV       4096u
#define KICK0     (*(volatile uint32_t *)0x43005008u)
#define KICK1     (*(volatile uint32_t *)0x4300500Cu)
#define ICSSG0_C0 (*(volatile uint32_t *)0x43004100u)
#define ICSSG0_C1 (*(volatile uint32_t *)0x43004104u)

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

#define CMD   (SH[0x40 / 4])
#define N     100u
#define TMO   800000u   /* 1 ms of R5F cycles */

static void stats(const char *what, uint32_t *v, uint32_t n)
{
    uint32_t mn = 0xFFFFFFFFu, mx = 0; uint64_t sum = 0;
    for (uint32_t i = 0; i < n; i++) { sum += v[i]; if (v[i] < mn) mn = v[i]; if (v[i] > mx) mx = v[i]; }
    DebugP_log("FRL_LAT %s n=%u min_ns=%u mean_ns=%u max_ns=%u (r5f cycles min=%u mean=%u max=%u)\r\n", what, (unsigned)n,
        (unsigned)(mn * 10 / 8), (unsigned)(n ? sum * 10 / 8 / n : 0), (unsigned)(mx * 10 / 8), (unsigned)mn, (unsigned)(n ? sum / n : 0), (unsigned)mx);
}

static void one_load(const char *tag)
{
    static uint32_t rise[N], fall[N];
    PRUICSS_disableCore(gPru, PRUICSS_PRU0);
    PRUICSS_disableCore(gPru, PRUICSS_RTU_PRU0);
    memset((void *)(uintptr_t)SH, 0, 0x200);
    for (uint32_t i = 0; i < NEV * 2; i++) EV[i] = 0;
    PRUICSS_loadFirmware(gPru, PRUICSS_PRU0, GenFirmware_0, sizeof(GenFirmware_0));
    PRUICSS_loadFirmware(gPru, PRUICSS_RTU_PRU0, CapFirmware_0, sizeof(CapFirmware_0));
    PRUICSS_enableCore(gPru, PRUICSS_RTU_PRU0);
    for (int i = 0; i < 100 && SH[0x100 / 4] != 0x52554E21u; i++) ClockP_usleep(100);
    PRUICSS_enableCore(gPru, PRUICSS_PRU0);
    ClockP_usleep(1000);
    /* baseline: one R5F read of a shared RAM word, and one write */
    uint32_t b0 = CycleCounterP_getCount32(); uint32_t sink = 0;
    for (uint32_t i = 0; i < 1000; i++) sink += SH[0x80 / 4];
    uint32_t b1 = CycleCounterP_getCount32();
    for (uint32_t i = 0; i < 1000; i++) SH[0x84 / 4] = i;
    uint32_t b2 = CycleCounterP_getCount32();
    DebugP_log("FRL_LAT %s shared-RAM read %u ns, write %u ns (R5F, per access, sink=%u)\r\n", tag, (unsigned)((b1 - b0) * 10 / 8 / 1000), (unsigned)((b2 - b1) * 10 / 8 / 1000), (unsigned)sink);
    uint32_t idx = 0, miss = 0;
    for (uint32_t k = 0; k < N; k++) {
        for (int ph = 0; ph < 2; ph++) {
            uint32_t t0 = CycleCounterP_getCount32();
            CMD = ph ? 2u : 1u;
            uint32_t t1 = t0, got = 0;
            while ((t1 - t0) < TMO) { t1 = CycleCounterP_getCount32(); if (EV[2 * idx] != 0) { got = 1; break; } }
            if (!got) { miss++; continue; }
            if (ph) fall[k] = t1 - t0; else rise[k] = t1 - t0;
            idx++;
            ClockP_usleep(20);
        }
    }
    DebugP_log("FRL_LAT %s events=%u missed=%u\r\n", tag, (unsigned)idx, (unsigned)miss);
    stats("rise round trip", rise, N); stats("fall round trip", fall, N);
    PRUICSS_disableCore(gPru, PRUICSS_RTU_PRU0);
}

void pru_io_empty_example_main(void *args)
{
    Drivers_open();
    int status = Board_driversOpen();
    DebugP_assert(SystemP_SUCCESS == status);
    gPru = PRUICSS_open(CONFIG_PRU_ICSS0);
    PRUICSS_initMemory(gPru, PRUICSS_DATARAM(PRUICSS_PRU0));
    PRUICSS_initMemory(gPru, PRUICSS_SHARED_RAM);
    DebugP_log("FRL_LAT START\r\n");
    bidi(1);
    pad_cfg(PIN_MODE(0) | PIN_INPUT_ENABLE | PIN_PULL_DISABLE);
    for (int run = 1; run <= 3; run++) { char tag[16]; snprintf(tag, sizeof tag, "run%d", run); one_load(tag); }
    DebugP_log("FRL_LAT END\r\n");
    while (1) ClockP_usleep(1000);
}
