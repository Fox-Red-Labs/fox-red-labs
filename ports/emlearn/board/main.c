/* emlearn on the LP-MSPM0L1306: a random forest (inline C, float features) and a small MLP (emlearn's net runtime), both for
 * scikit-learn's 8x8 digits. Serial link, 921,600 baud, UART0 on PA8/PA9, no malloc, no interrupts.
 * Request:  'R' + 64 bytes (feature values 0..16)  -> forest      'M' + 64 bytes -> MLP (features multiplied by 1/16 first)
 *           'S' -> stack high-water mark           'P' -> ping
 * Reply, always 5 bytes: class (or 'K' for ping), then a 32-bit little-endian count: CPU cycles of the predict call
 * (SysTick, features already converted to float), or the stack peak in bytes for 'S', or the cycle counter's wrap guard for 'P'.
 * Build flags: -DSTACK_BYTES=n, -DNO_RF, -DNO_MLP. */
#include <stdint.h>
#include <string.h>
#include "ti_msp_dl_config.h"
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

extern uint32_t __STACK_END;                 /* linker: top of the stack */

static float feat[NF];
static uint8_t rxb[NF];

static inline void cyc_start(void) { SysTick->LOAD = 0xFFFFFF; SysTick->VAL = 0; SysTick->CTRL = 5; }
static inline uint32_t cyc_now(void) { return (0xFFFFFFu - SysTick->VAL) & 0xFFFFFFu; }
#define CYC_SINCE(t0) ((cyc_now() - (t0)) & 0xFFFFFFu)   /* the 24-bit counter wraps every 0.52 s */

static uint8_t rx_byte(void)
{
    while (DL_UART_Main_isRXFIFOEmpty(UART_0_INST)) {}
    return DL_UART_Main_receiveData(UART_0_INST);
}
static void tx_byte(uint8_t b) { DL_UART_Main_transmitDataBlocking(UART_0_INST, b); }
static void reply(uint8_t a, uint32_t v)
{
    tx_byte(a);
    for (int i = 0; i < 4; i++) { tx_byte((uint8_t)v); v >>= 8; }
}

static uint32_t stack_peak(void)             /* bytes of stack ever used, by the paint left untouched */
{
    const uint8_t *lo = (const uint8_t *)((uintptr_t)&__STACK_END - STACK_BYTES), *p = lo;
    while (p < (const uint8_t *)&__STACK_END && *p == 0xA5) p++;
    return (uint32_t)((const uint8_t *)&__STACK_END - p);
}

int main(void)
{
    /* paint the stack below the current frame so stack_peak() can find the deepest use */
    { uint8_t *lo = (uint8_t *)((uintptr_t)&__STACK_END - STACK_BYTES); uint8_t *sp = (uint8_t *)__get_MSP() - 64;
      while (lo < sp) *lo++ = 0xA5; }
    SYSCFG_DL_init();
    cyc_start();
    DL_GPIO_setPins(GPIO_LED_PORT, GPIO_LED_PIN_PIN);      /* LED1 off (active low) */

    for (;;) {
        uint8_t c = rx_byte();
        if (c == 'P') { reply('K', 0); continue; }
        if (c == 'S') { reply(0, stack_peak()); continue; }
        if (c != 'R' && c != 'M') continue;                /* ignore stray bytes */
        for (int i = 0; i < NF; i++) rxb[i] = rx_byte();
        int cls; uint32_t t0, cyc;
        cls = 255; cyc = 0; t0 = 0;
#ifndef NO_RF
        if (c == 'R') {
            for (int i = 0; i < NF; i++) feat[i] = (float)rxb[i];
            t0 = cyc_now(); cls = rf_model_predict(feat, NF); cyc = CYC_SINCE(t0);
        }
#endif
#ifndef NO_MLP
        if (c == 'M') {
            for (int i = 0; i < NF; i++) feat[i] = (float)rxb[i] * (1.0f / 16.0f);   /* exact: a power of two */
            t0 = cyc_now(); cls = mlp_model_predict(feat, NF); cyc = CYC_SINCE(t0);
        }
#endif
        (void)t0;
        reply((uint8_t)cls, cyc);
    }
}
