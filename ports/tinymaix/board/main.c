/* TinyMaix MNIST on the LP-MSPM0L1306. Serial link, 921,600 baud, UART0 on PA8/PA9, no malloc, no interrupts.
 * Request:  'I' + 784 bytes (a 28x28 image, one byte per pixel, 0..255)   'S' -> stack high-water mark   'P' -> ping
 * Reply to 'I': 45 bytes = class (0..9), CPU cycles of tm_run() as a 32-bit little-endian count, then the ten output floats
 *               (32-bit little-endian bit patterns, the model's softmax output after dequantising).
 * Reply to 'S' and 'P': the same 45 bytes with class 0 / 'K', the stack peak (or the load result) in the cycle field, floats zero.
 * The image is received straight into the model's main buffer and converted to int8 in place (TMPP_UINT2INT), as upstream
 * documents ("int8: cvt in place"), so no second 784-byte image buffer exists. Build flags: -DSTACK_BYTES=n. */
#include <stdint.h>
#include <string.h>
#include "ti_msp_dl_config.h"
#include "tinymaix.h"
#include "mnist_valid_q.h"      /* upstream's int8 model: mdl_data[], MDL_BUF_LEN; made by build.sh (8-byte aligned copy) */

#ifndef STACK_BYTES
#define STACK_BYTES 1024
#endif
#define NPIX (28*28)

extern uint32_t __STACK_END;

static uint8_t mbuf[MDL_BUF_LEN] __attribute__((aligned(8)));   /* the model's main buffer: input at offset 0, middle results, output */
static tm_mdl_t mdl;

static inline void cyc_start(void) { SysTick->LOAD = 0xFFFFFF; SysTick->VAL = 0; SysTick->CTRL = 5; }
static inline uint32_t cyc_now(void) { return (0xFFFFFFu - SysTick->VAL) & 0xFFFFFFu; }
#define CYC_SINCE(t0) ((cyc_now() - (t0)) & 0xFFFFFFu)

static uint8_t rx_byte(void)
{
    while (DL_UART_Main_isRXFIFOEmpty(UART_0_INST)) {}
    return DL_UART_Main_receiveData(UART_0_INST);
}
static void tx_byte(uint8_t b) { DL_UART_Main_transmitDataBlocking(UART_0_INST, b); }
static void tx32(uint32_t v) { for (int i = 0; i < 4; i++) { tx_byte((uint8_t)v); v >>= 8; } }
static void reply(uint8_t cls, uint32_t cyc, const float *f)
{
    tx_byte(cls); tx32(cyc);
    for (int i = 0; i < 10; i++) { uint32_t b = 0; if (f) memcpy(&b, &f[i], 4); tx32(b); }
}

static uint32_t stack_peak(void)
{
    const uint8_t *lo = (const uint8_t *)((uintptr_t)&__STACK_END - STACK_BYTES), *p = lo;
    while (p < (const uint8_t *)&__STACK_END && *p == 0xA5) p++;
    return (uint32_t)((const uint8_t *)&__STACK_END - p);
}

int main(void)
{
    { uint8_t *lo = (uint8_t *)((uintptr_t)&__STACK_END - STACK_BYTES); uint8_t *sp = (uint8_t *)__get_MSP() - 64;
      while (lo < sp) *lo++ = 0xA5; }
    SYSCFG_DL_init();
    cyc_start();
    DL_GPIO_setPins(GPIO_LED_PORT, GPIO_LED_PIN_PIN);      /* LED1 off (active low) */

    tm_mat_t in = {3, 28, 28, 1, {NULL}};
    tm_mat_t outs[1];
    tm_err_t res = tm_load(&mdl, mdl_data, mbuf, NULL, &in);   /* static buffer: no tm_malloc */
    for (;;) {
        uint8_t c = rx_byte();
        if (c == 'P') { reply('K', res, 0); continue; }
        if (c == 'S') { reply(0, stack_peak(), 0); continue; }
        if (c != 'I') continue;
        for (int i = 0; i < NPIX; i++) mbuf[i] = rx_byte();
        if (res != TM_OK) { reply(255, 0, 0); continue; }
        tm_mat_t pix = {3, 28, 28, 1, {(mtype_t *)mbuf}};
        tm_preprocess(&mdl, TMPP_UINT2INT, &pix, &in);          /* in place: pix.data == in.data */
        uint32_t t0 = cyc_now();
        tm_err_t r = tm_run(&mdl, &in, outs);
        uint32_t cyc = CYC_SINCE(t0);
        if (r != TM_OK) { reply(254, r, 0); continue; }
        const float *o = outs[0].dataf;
        int best = -1; float maxp = 0;                          /* the same loop as upstream's parse_output() */
        for (int i = 0; i < 10; i++) if (o[i] > maxp) { best = i; maxp = o[i]; }
        reply((uint8_t)best, cyc, o);
    }
}
