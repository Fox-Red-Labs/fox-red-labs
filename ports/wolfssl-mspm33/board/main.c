/* wolfCrypt on the LP-MSPM33C321A: runs wolfCrypt's own test (wolfcrypt_test) and benchmark (benchmark_test) after every reset
   and prints their output on the UART console (UC12, PA10, 115200 8N1), then "FRL DONE". */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "ti_msp_dl_config.h"
#include <wolfssl/wolfcrypt/settings.h>
#include <wolfssl/wolfcrypt/types.h>
#include <wolfssl/wolfcrypt/random.h>
#include <wolfssl/version.h>
#include <wolfcrypt/test/test.h>
#include <wolfcrypt/benchmark/benchmark.h>

/* TRNG clock divider as SysConfig sets it for the CPU clock (the TRNG clock must be 9.5 to 25 MHz) */
#ifndef TRNG_CLOCK_DIV
#define TRNG_CLOCK_DIV (FRL_CPU_HZ > 40000000u ? DL_TRNG_CLOCK_DIVIDE_8 : DL_TRNG_CLOCK_DIVIDE_2)
#endif
#ifndef FRL_CPU_HZ
#define FRL_CPU_HZ CPUCLK_FREQ
#endif

/* C library output: printf reaches write() */
int write(int fd, const char *buf, unsigned int n)
{
    (void)fd;
    for (unsigned i = 0; i < n; i++) {
        if (buf[i] == '\n') { while (DL_UART_isBusy(UART_0_INST) || DL_UART_isTXFIFOFull(UART_0_INST)) ; DL_UART_Main_transmitData(UART_0_INST, '\r'); }
        while (DL_UART_isTXFIFOFull(UART_0_INST)) ;
        DL_UART_Main_transmitData(UART_0_INST, (uint8_t)buf[i]);
    }
    return (int)n;
}

/* Seconds as a double from the DWT cycle counter (32 bits), extended to 64 bits by adding the difference at each call.
   Every caller calls at least once in 26 s (160 MHz), so the counter never wraps unseen. */
double current_time(int reset)
{
    static uint32_t last; static uint64_t acc, total;
    uint32_t c = DWT->CYCCNT;
    acc += (uint32_t)(c - last); total += (uint32_t)(c - last); last = c;
    if (reset) {
        /* a section of the benchmark starts here (the timer is not running yet): stamp the device time so the host can fit a line through
           the host arrival times of the stamps, which checks the CPU clock against the Mac's over the whole run */
        printf("FRL T %u\n", (unsigned)(total * 1000u / FRL_CPU_HZ));
        c = DWT->CYCCNT; total += (uint32_t)(c - last); last = c; acc = 0;
    }
    return (double)acc / (double)FRL_CPU_HZ;
}

/* Seed: words from the TRNG. The generator is started again for every seed request: power off and on, the divider, the NORM_FUNC command,
   the decimation rate, then the first word is read and dropped (the first word after a start has a fixed pattern, mspm33c321a/FAQ.md).
   Each word is read after clearing the capture-ready flag (a flag left set returns a window sharing 26 of 32 bits with the last word).
   Without the restart, a generator left idle after SysConfig started it gave no window for seconds (the first request worked, a later one
   timed out). A failed health test, or no word in about 1 s, is an error and wolfSSL reports the seed as failed. */
volatile uint32_t frl_trng_words, frl_trng_starts;
static int trng_word(uint32_t *w)
{
    DL_TRNG_clearInterruptStatus(TRNG, DL_TRNG_INTERRUPT_CAPTURE_RDY_EVENT);
    for (uint32_t t = 0; !DL_TRNG_isCaptureReady(TRNG); t++) if (t > 8000000u) return -1;
    if (DL_TRNG_isHealthTestFail(TRNG)) return -2;
    *w = DL_TRNG_getCapture(TRNG); frl_trng_words++;
    return 0;
}
static int trng_start(void)
{
    uint32_t w;
    DL_TRNG_reset(TRNG); DL_TRNG_enablePower(TRNG); delay_cycles(64);
    DL_TRNG_setClockDivider(TRNG, TRNG_CLOCK_DIV);
    DL_TRNG_sendCommand(TRNG, DL_TRNG_CMD_NORM_FUNC);
    uint32_t t; for (t = 0; t < 8000000u && !DL_TRNG_isCommandDone(TRNG); t++) ;
    if (t == 8000000u) return -3;
    DL_TRNG_clearInterruptStatus(TRNG, DL_TRNG_INTERRUPT_CMD_DONE_EVENT);
    DL_TRNG_setDecimationRate(TRNG, DL_TRNG_DECIMATION_RATE_4);
    frl_trng_starts++;
    return trng_word(&w);
}
int frl_trng_seed(unsigned char *out, unsigned int sz)
{
    int rc = trng_start();
    for (unsigned i = 0; rc == 0 && i < sz; i += 4) {
        uint32_t w; rc = trng_word(&w);
        for (unsigned k = 0; rc == 0 && k < 4 && i + k < sz; k++) out[i + k] = (unsigned char)(w >> (8 * k));
    }
    if (rc) printf("FRL SEED error %d after %u words\n", rc, (unsigned)frl_trng_words);
    return rc;
}

/* 256 words from the seed path, checked the way the STM32 layer's K13 check does: ones in 8192 bits, equal neighbours, repeats, words that are the previous word shifted */
static void trng_check(void)
{
    static uint32_t w[256]; unsigned ones = 0, adj = 0, dup = 0, shifted = 0; int rc = frl_trng_seed((unsigned char *)w, sizeof w);
    for (int i = 0; i < 256; i++) { ones += (unsigned)__builtin_popcount(w[i]); if (i && w[i] == w[i-1]) adj++; for (int j = 0; j < i; j++) if (w[j] == w[i]) { dup++; break; } }
    for (int i = 1; i < 256; i++) for (unsigned sh = 1; sh <= 16u; sh++) if ((w[i] >> sh) == (w[i-1] & (0xFFFFFFFFu >> sh))) { shifted++; break; }
    printf("FRL TRNG rc %d words 256 ones %u of 8192 equal_neighbours %u repeats %u shifted %u %s\n", rc, ones, adj, dup, shifted,
           (rc == 0 && ones > 3600u && ones < 4600u && adj == 0 && dup == 0 && shifted == 0) ? "OK" : "BAD");
}

/* High-water marks: the heap (.sysmem) and the stack are painted with a pattern at the start of main and scanned after the tests.
   The heap is C library malloc space, so the mark includes fragmentation: it is the highest address malloc handed out. */
extern uint32_t _sys_memory[];
#define PAINT 0xA5C3A5C3u
extern char __stack[];
static uint32_t *heap_lo, *heap_hi, *stack_lo, *stack_hi;
static void paint(void)
{
    heap_lo = (uint32_t *)((char *)_sys_memory + 16); heap_hi = (uint32_t *)((char *)_sys_memory + FRL_HEAP_BYTES);
    stack_lo = (uint32_t *)__stack; stack_hi = (uint32_t *)((char *)__builtin_frame_address(0) - 128);
    for (uint32_t *p = heap_lo; p < heap_hi; p++) *p = PAINT;
    for (uint32_t *p = stack_lo; p < stack_hi; p++) *p = PAINT;
}
static void report_marks(void)
{
    uint32_t *p = heap_hi; while (p > heap_lo && p[-1] == PAINT) p--;
    unsigned heap_used = (unsigned)((char *)p - (char *)heap_lo) + 16;
    uint32_t *q = stack_lo; while (q < stack_hi && *q == PAINT) q++;
    unsigned stack_used = (unsigned)((char *)stack_hi - (char *)q) + 128 + 8;
    printf("FRL MEM heap_high_water %u of %u stack_high_water %u of %u\n", heap_used, (unsigned)FRL_HEAP_BYTES, stack_used, (unsigned)FRL_STACK_BYTES);
}

int main(void)
{
    SYSCFG_DL_init();
    paint();
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk; DWT->CYCCNT = 0; DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    DL_GPIO_setPins(GPIO_LEDS_PORT, GPIO_LEDS_USER_LED_1_PIN);
    printf("FRL BOOT wolfcrypt %s cpu_hz %u\n", LIBWOLFSSL_VERSION_STRING, (unsigned)FRL_CPU_HZ);
    trng_check();
    printf("FRL TEST START\n");
    int r = (int)wolfcrypt_test(NULL);
    printf("FRL TEST END %d\n", r);
    printf("FRL BENCH START\n");
    int b = benchmark_test(NULL);
    printf("FRL BENCH END %d\n", b);
    report_marks();
#ifdef FRL_SOAK_S
    /* clock check: stamp the device time every 5 s for FRL_SOAK_S seconds with no other work, so the host sees a span over 300 s */
    for (int i = 0; i < FRL_SOAK_S / 5; i++) { double t0 = current_time(0); while (current_time(0) - t0 < 5.0) ; (void)current_time(1); }
#endif
    printf("FRL DONE\n");
    DL_GPIO_clearPins(GPIO_LEDS_PORT, GPIO_LEDS_USER_LED_1_PIN);
    for (;;) __WFI();
}
