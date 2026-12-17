// liquid-dsp blocks on the LP-AM13E230 (Cortex-M33, 200 MHz). Console: UC4 (PA0 TX, PA1 RX), 2 Mbaud, text lines.
// Host to board: one byte.  'R' run every block once and print R, D, P and B lines;  'I' print the info line;  'S' print the stack mark;  'C' the cycle counter;
//  'M' (only in the diagnostic build, -DLD_LIBM_TIMING) cycles per call of sinf, cosf, logf, expf, powf, log10f and sqrtf (256 calls each, to explain where the blocks spend their time; not compared with the Mac).
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "device.h"
#include "ti_sdk_dl_config.h"
#include "ld_test.h"
#ifndef STACKB
#define STACKB 24576
#endif
#ifndef HEAPB
#define HEAPB 65536
#endif
#define UART UART_0_INST

uint32_t ld_cycles(void) { return DWT->CYCCNT; }
void ld_puts(const char* s)
{
    while (*s) { while (DL_UART_isTXFIFOFull(UART)) {} DL_UART_transmitData(UART, (uint8_t)*s++); }
}
static inline uint8_t rxb(void) { while (DL_UART_isRXFIFOEmpty(UART)) {} return (uint8_t)DL_UART_receiveData(UART); }

extern char __stack, __STACK_END;     // linker symbols: lowest and one past the highest stack address
#define PAINT 0xA5A5A5A5u
static void stack_paint(void)
{
    uint32_t* p = (uint32_t*)&__stack;
    for (; (uint32_t)p < __get_MSP() - 64; p++) *p = PAINT;
}
static uint32_t stack_hwm(void)
{
    uint32_t* p = (uint32_t*)&__stack;
    while (*p == PAINT && (uint32_t)p < (uint32_t)&__STACK_END) p++;
    return (uint32_t)&__STACK_END - (uint32_t)p;
}

int main(void)
{
    Device_Init();
    SYSCFG_DL_init();
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    stack_paint();
    for (;;) {
        uint8_t c = rxb();
        char b[96];
        if (c == 'R') ld_run_all();
        else if (c == 'I') {
            snprintf(b, sizeof b, "I clk=%u stack=%u heap=%u float=single\n", (unsigned)CPUCLK_FREQ_HZ, STACKB, HEAPB); ld_puts(b);
        } else if (c == 'S') {
            snprintf(b, sizeof b, "S stack_hwm=%u of %u\n", (unsigned)stack_hwm(), STACKB); ld_puts(b);
#ifdef LD_LIBM_TIMING
        } else if (c == 'M') {
            static volatile float sink; static float in[256];
            uint32_t k = 1u;
            for (int i = 0; i < 256; i++) { k = k * 1664525u + 1013904223u; in[i] = 0.01f + (float)(k >> 8) * (1.0f / 16777216.0f) * 3.0f; }
            uint32_t t; float a = 0;
            #define TIMEIT(NAME, EXPR) t = DWT->CYCCNT; for (int i = 0; i < 256; i++) { float x = in[i]; a += (EXPR); } sink = a; \
                snprintf(b, sizeof b, "M %s %u\n", NAME, (unsigned)((DWT->CYCCNT - t) / 256)); ld_puts(b);
            TIMEIT("sinf", sinf(x)) TIMEIT("cosf", cosf(x)) TIMEIT("logf", logf(x)) TIMEIT("expf", expf(x)) TIMEIT("powf", powf(x, 0.37f))
            TIMEIT("log10f", log10f(x)) TIMEIT("sqrtf", sqrtf(x)) TIMEIT("empty", x)
#endif
        } else if (c == 'C') {
            snprintf(b, sizeof b, "C %u\n", (unsigned)DWT->CYCCNT); ld_puts(b);
        }
        ld_puts("K\n");
    }
}
