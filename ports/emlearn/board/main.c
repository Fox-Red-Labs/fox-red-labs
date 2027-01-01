/* emlearn on a small Cortex-M (measured on the LP-MSPM0L1306): a random forest (inline C, float features) and a small MLP (emlearn's net runtime), both for
 * scikit-learn's 8x8 digits. Serial link, 921,600 baud, UART0 on PA8/PA9, no malloc, no interrupts.
 * Request:  'R' + 64 bytes (feature values 0..16)  -> forest      'M' + 64 bytes -> MLP (features multiplied by 1/16 first)
 *           'S' -> stack high-water mark           'P' -> ping
 * Reply, always 5 bytes: class (or 'K' for ping), then a 32-bit little-endian count: CPU cycles of the predict call
 * (SysTick, features already converted to float), or the stack peak in bytes for 'S', or the CPU clock in Hz for 'P'.
 * Build flags: -DSTACK_BYTES=n, -DNO_RF, -DNO_MLP. */
#include <stdint.h>
#include <string.h>
#include <board.h>                         /* board/<board>/board.h */
#ifndef NO_RF
#include "rf_model.h"
#endif
#ifndef NO_MLP
#include "mlp_model.h"
#endif

#ifndef STACK_BYTES
#define STACK_BYTES 1024
#endif
#define NF 64

static float feat[NF];
static uint8_t rxb[NF];

static void reply(uint8_t a, uint32_t v)
{
    board_putc(a);
    for (int i = 0; i < 4; i++) { board_putc((uint8_t)v); v >>= 8; }
}

static uint32_t stack_peak(void)             /* bytes of stack ever used, by the paint left untouched */
{
    const uint8_t *lo = (const uint8_t *)((uintptr_t)BOARD_STACK_TOP - STACK_BYTES), *p = lo;
    while (p < (const uint8_t *)BOARD_STACK_TOP && *p == 0xA5) p++;
    return (uint32_t)((const uint8_t *)BOARD_STACK_TOP - p);
}

int main(void)
{
    /* paint the stack below the current frame so stack_peak() can find the deepest use */
    { uint8_t *lo = (uint8_t *)((uintptr_t)BOARD_STACK_TOP - STACK_BYTES); uint8_t *sp = board_sp() - 64;
      while (lo < sp) *lo++ = 0xA5; }
    board_init();

    for (;;) {
        uint8_t c = board_getc();
        if (c == 'P') { reply('K', BOARD_CPU_HZ); continue; }   /* the host turns cycles into time with this */
        if (c == 'S') { reply(0, stack_peak()); continue; }
        if (c != 'R' && c != 'M') continue;                /* ignore stray bytes */
        for (int i = 0; i < NF; i++) rxb[i] = board_getc();
        int cls; uint32_t t0, cyc;
        cls = 255; cyc = 0; t0 = 0;
#ifndef NO_RF
        if (c == 'R') {
            for (int i = 0; i < NF; i++) feat[i] = (float)rxb[i];
            t0 = board_cyc_now(); cls = rf_model_predict(feat, NF); cyc = board_cyc_since(t0);
        }
#endif
#ifndef NO_MLP
        if (c == 'M') {
            for (int i = 0; i < NF; i++) feat[i] = (float)rxb[i] * (1.0f / 16.0f);   /* exact: a power of two */
            t0 = board_cyc_now(); cls = mlp_model_predict(feat, NF); cyc = board_cyc_since(t0);
        }
#endif
        (void)t0;
        reply((uint8_t)cls, cyc);
    }
}
