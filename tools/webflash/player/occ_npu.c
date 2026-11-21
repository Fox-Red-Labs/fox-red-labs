/*
 * Count the people in a room on the chip's TinyEngine NPU: the NPU twin of occ.c. Same four lab models (UCI Room
 * Occupancy Estimation data), compiled by TI's MCU NNC for the LP-MSPM0G5187's NPU (mspm0g3507/mcu-bench/edgeai/
 * uci-room-occupancy/<model>/nnc_g5187_npu/), and the same mailbox, so the browser bench's room-occupancy panel
 * drives both unchanged: struct oc below is word for word the one in occ.c. The model is chosen at build time (M,
 * for example occ_cnn_2k). At start the chip runs its 20 held-out test windows and leaves in oc how many give the
 * reference class (same_ref), how many equal the true head count (right) and the fastest and slowest run in CPU
 * cycles. Then the page writes a window number to oc.idx and bumps oc.seq_in; the chip runs that window and sets
 * pred, logits, cycles and seq_out. LED2 red flashes once per answer (parameter 0 of frl_params.h).
 * Differences from occ.c: the answer comes from the NPU (inference ends when the NPU's interrupt sets
 * tvmgen_default_finished); the reference is the expected class only, because the NPU returns float scores, which
 * are kept in logits[] times 1000. The timing covers tvmgen_default_run to tvmgen_default_finished, float input
 * included, the boundary of the lab's measured NPU rows. Built by tools/webflash/build_occ.py --npu on TI's
 * hello_world_ai_npu example (its SysConfig: default 32 MHz clock, NPU library on), the same clock as the CPU images.
 */
#include "ti_msp_dl_config.h"
#include "board_leds.h"
#include "frl_params.h"
#include "model/tvmgen_default.h"
#include <stdint.h>
#define STR2(x) #x
#define STR(x) STR2(x)
#define CAT2(a, b) a##b
#define CAT(a, b) CAT2(a, b)
#include "test_vectors.h"

#define CYCLES_PER_MS (CPUCLK_FREQ / 1000)
#define N_TEST 20u

volatile struct {
    uint32_t magic;       /* 0x0CC00002 once the 20 test windows are done and the chip waits for a window number */
    uint32_t cpuclk_hz;
    uint32_t n_test;
    uint32_t same_ref;    /* windows whose class is the reference class */
    uint32_t right;       /* windows whose class is the true head count */
    uint32_t cyc_min;     /* fastest and slowest of the 20 runs, CPU cycles */
    uint32_t cyc_max;
    uint32_t seq_in;      /* the page writes idx, then sets seq_in to a new value */
    uint32_t seq_out;     /* equals seq_in once pred, logits and cycles belong to that window */
    uint32_t idx;
    uint32_t pred;
    uint32_t cycles;
    int32_t logits[4];    /* the four scores times 1000 */
} oc;

static float in[128];
static float out[4];

static uint32_t timed(uint32_t v, int32_t *lg, uint32_t *cycles)
{
    for (uint32_t k = 0; k < 128u; k++) in[k] = CAT(M, _test_x)[v][k];
    struct tvmgen_default_inputs ti = { (void *) in };
    struct tvmgen_default_outputs to = { (void *) out };
    SysTick->LOAD = 0xFFFFFFu;            /* 24 bits: 16.7 M cycles, far above the slowest model's run (161 ms at 32 MHz is 5.2 M) */
    SysTick->VAL = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;
    uint32_t a = SysTick->VAL;
    tvmgen_default_run(&ti, &to);
    while (!tvmgen_default_finished) { }
    uint32_t b = SysTick->VAL;
    *cycles = (a - b) & 0xFFFFFFu;
    uint32_t c = 0;
    for (uint32_t k = 0; k < 4u; k++) {
        lg[k] = (int32_t) (out[k] * 1000.0f);
        if (out[k] > out[c]) c = k;
    }
    return c;
}

static void led(uint32_t on)
{
    if (on == PL_ACTIVE_HIGH) {
        DL_GPIO_setPins(PL_R_PORT, PL_R_PIN);
    } else {
        DL_GPIO_clearPins(PL_R_PORT, PL_R_PIN);
    }
}

int main(void)
{
    SYSCFG_DL_init();
    led(0);
    DL_NPU_reset(NPU);
    DL_NPU_enablePower(NPU);
    while (!(DL_SYSCTL_getStatus() & DL_SYSCTL_STATUS_NPU_READY)) { }
    DL_NPU_clearInterruptStatus(NPU, DL_NPU_INTERRUPT_DONE);
    DL_NPU_enableInterrupt(NPU, DL_NPU_INTERRUPT_DONE);
    NVIC_EnableIRQ(NPU_INT_IRQn);
    oc.cpuclk_hz = CPUCLK_FREQ;
    oc.n_test = N_TEST;
    uint32_t same = 0, right = 0, lo = 0xFFFFFFFFu, hi = 0, c;
    int32_t lg[4];
    for (uint32_t v = 0; v < N_TEST; v++) {
        uint32_t k = timed(v, lg, &c);
        same += (k == CAT(M, _test_expected_class)[v]);
        right += (k == CAT(M, _test_label)[v]);
        if (c < lo) lo = c;
        if (c > hi) hi = c;
    }
    oc.same_ref = same; oc.right = right; oc.cyc_min = lo; oc.cyc_max = hi;
    oc.seq_out = oc.seq_in;
    oc.magic = 0x0CC00002u;
    while (1) {
        if (oc.seq_in != oc.seq_out) {
            uint32_t seq = oc.seq_in, v = oc.idx;
            if (v >= N_TEST) v = N_TEST - 1u;
            oc.pred = timed(v, lg, &c);
            for (int i = 0; i < 4; i++) oc.logits[i] = lg[i];
            oc.cycles = c;
            oc.seq_out = seq;
            if (frl_get(0)) led(1);
            delay_cycles(frl_get(0) * CYCLES_PER_MS);
            led(0);
        }
    }
}
