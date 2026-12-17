/* MCUboot as a plain first image on the LP-MSPM33C321A: runs from 0x10000000, checks the two slots, swaps if asked, jumps.
 * Console: back-channel UART (UC12, PA10 TX) at 115200. Prints one status line per boot. */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "bootutil/bootutil.h"
#include "bootutil/image.h"
#include "ti_msp_dl_config.h"
#include "layout.h"

volatile bool dmaDone = false;
volatile bool digestReady = false;

__attribute__((interrupt)) void SHAW_IRQHandler(void)
{
    NVIC_ClearPendingIRQ(SHAW_INT_IRQn);
    if (DL_SHAW_getOutputReadyInterruptStatus(SHAW_INST)) {
        DL_SHAW_clearOutputReadyInterrupt(SHAW_INST);
        digestReady = true;
    }
}

__attribute__((interrupt)) void DMA0_IRQHandler(void)
{
    NVIC_ClearPendingIRQ(DMA0_INT_IRQn);
    if (DL_DMA_getRawInterruptStatus(DMA0, DL_DMA_INTERRUPT_CHANNEL0)) {
        DL_DMA_clearInterruptStatus(DMA0, DMA0_CH0_CHAN_ID);
        dmaDone = true;
    }
}

void bl_puts(const char *s)
{
    while (*s) {
        while (DL_UART_isTXFIFOFull(UART_0_INST)) {}
        DL_UART_transmitData(UART_0_INST, (uint8_t) *s++);
    }
}
static void bl_dec(uint32_t v)
{
    char b[11]; int i = 10; b[i] = 0;
    do { b[--i] = (char) ('0' + v % 10); v /= 10; } while (v);
    bl_puts(&b[i]);
}
static void bl_hex(uint32_t v)
{
    char b[9]; for (int i = 7; i >= 0; i--) { b[i] = "0123456789abcdef"[v & 15]; v >>= 4; } b[8] = 0; bl_puts(b);
}

void bl_fail(const char *why)
{
    DL_GPIO_clearPins(GPIO_LEDS_PORT, GPIO_LEDS_LED_GREEN_PIN);
    DL_GPIO_setPins(GPIO_LEDS_PORT, GPIO_LEDS_LED_RED_PIN);
    bl_puts("BL FAIL "); bl_puts(why); bl_puts("\r\n");
    for (;;) { __WFI(); }
}

int main(void)
{
    struct boot_rsp rsp;
    SYSCFG_DL_init();
    DL_GPIO_clearPins(GPIO_LEDS_PORT, GPIO_LEDS_LED_GREEN_PIN | GPIO_LEDS_LED_RED_PIN);
    /* cycle counter for the boot time */
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    bl_puts("\r\nBL start " BL_HASH_NAME "\r\n");
    uint32_t t0 = DWT->CYCCNT;
    int rc = boot_go(&rsp);
    uint32_t cycles = DWT->CYCCNT - t0;
    if (rc != 0 || rsp.br_hdr->ih_magic != IMAGE_MAGIC) { bl_puts("cycles="); bl_dec(cycles); bl_puts("\r\n"); bl_fail("no bootable image"); }

    bl_puts("BL boot slot=0x"); bl_hex(rsp.br_image_off);
    bl_puts(" ver="); bl_dec(rsp.br_hdr->ih_ver.iv_major); bl_puts("."); bl_dec(rsp.br_hdr->ih_ver.iv_minor);
    bl_puts("."); bl_dec(rsp.br_hdr->ih_ver.iv_revision); bl_puts("+"); bl_dec(rsp.br_hdr->ih_ver.iv_build_num);
    bl_puts(" boot_go_cycles="); bl_dec(cycles); bl_puts(" hash=" BL_HASH_NAME "\r\n");
    while (!DL_UART_isTXFIFOEmpty(UART_0_INST) || DL_UART_isBusy(UART_0_INST)) {}

    /* hand over: the image's vector table follows its header */
    uint32_t vt = rsp.br_image_off + rsp.br_hdr->ih_hdr_size;
    __disable_irq();
    NVIC_DisableIRQ(SHAW_INT_IRQn); NVIC_DisableIRQ(DMA0_INT_IRQn);
    SCB->VTOR = vt;
    __set_MSP(((uint32_t *) vt)[0]);
    ((void (*)(void)) ((uint32_t *) vt)[1])();
    for (;;) {}
}
