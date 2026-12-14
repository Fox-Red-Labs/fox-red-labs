/* LP-MSPM0L2228 board layer for the Berry port: UART console, a 1 ms SysTick, stack high-water mark, two LEDs and the six-digit LCD
   (the same layer as the mojozork port's, with a number writer and the LEDs added).
   The LCD segment map and digit table are from TI's lcd_write_memory example (MSPM0 SDK 2.11.00.07), BSD 3-clause, (c) Texas Instruments. */
#include "ti_msp_dl_config.h"
#include "board.h"

static volatile uint32_t gMs;
void SysTick_Handler(void) { gMs++; }

#ifndef ZB_STACK_BYTES
#define ZB_STACK_BYTES 3072
#endif
#define STACK_TOP 0x20208000u
#define PAINT 0xA5A5A5A5u

void board_stack_paint(void)
{
    uint32_t sp; __asm volatile("mov %0, sp" : "=r"(sp));
    for (volatile uint32_t *p = (volatile uint32_t *) (STACK_TOP - ZB_STACK_BYTES); (uint32_t) p < sp - 64; p++) *p = PAINT;
}
uint32_t board_stack_free(void)
{
    uint32_t n = 0;
    for (volatile uint32_t *p = (volatile uint32_t *) (STACK_TOP - ZB_STACK_BYTES); p < (volatile uint32_t *) STACK_TOP && *p == PAINT; p++) n += 4;
    return n;
}

uint64_t board_ticks(void)
{
    uint32_t m1, m2, v;
    do { m1 = gMs; v = SysTick->VAL; m2 = gMs; } while (m1 != m2);
    return (uint64_t) m1 * 32000u + (31999u - v);
}

void board_putc(uint8_t c) { DL_UART_Main_transmitDataBlocking(UART_0_INST, c); }
/* Receive ring: the interrupt moves bytes from the 4-entry UART FIFO into 256 bytes of RAM, so a pasted line is not lost while
   the console echoes (each echoed byte blocks for one byte time). */
#define RXN 256
static volatile uint8_t gRx[RXN]; static volatile uint16_t gRxH, gRxT;
void UART0_IRQHandler(void)
{
    while (!DL_UART_Main_isRXFIFOEmpty(UART_0_INST)) {
        uint8_t c = DL_UART_Main_receiveData(UART_0_INST);
        uint16_t n = (uint16_t) ((gRxH + 1) % RXN);
        if (n != gRxT) { gRx[gRxH] = c; gRxH = n; }
    }
}
int board_getc(void)
{
    if (gRxH == gRxT) return -1;
    uint8_t c = gRx[gRxT]; gRxT = (uint16_t) ((gRxT + 1) % RXN);
    return c;
}

/* ---- LCD: six 4-segment-line positions, as in TI's example ---- */
static const uint8_t kLcdPins[6][4] = {
    {58, 57, 56, 55}, {36, 37, 38, 18}, {19, 20, 23, 39}, {40, 41, 54, 53}, {52, 51, 50, 49}, {48, 47, 46, 45}};
static const uint8_t kDigit[11][4] = {   /* index 10 is blank */
    {0x07, 0x09, 0x08, 0x0A}, {0x00, 0x00, 0x00, 0x0A}, {0x03, 0x0A, 0x00, 0x0C}, {0x01, 0x0A, 0x00, 0x0E}, {0x04, 0x02, 0x00, 0x0E},
    {0x05, 0x0A, 0x01, 0x00}, {0x07, 0x0A, 0x00, 0x06}, {0x00, 0x08, 0x00, 0x0A}, {0x07, 0x0A, 0x00, 0x0E}, {0x05, 0x0A, 0x00, 0x0E},
    {0x00, 0x00, 0x00, 0x00}};

static void lcd_put(unsigned pos, unsigned digit)   /* digit 0..9, 10 = blank */
{
    for (unsigned k = 0; k < 4; k++) {
        unsigned pin = kLcdPins[pos][k], idx = pin / 2;
        uint8_t mem = (uint8_t) DL_LCD_getMemory(LCD, idx);
        mem = (pin % 2) ? (uint8_t) ((mem & 0x0F) | (kDigit[digit][k] << 4)) : (uint8_t) ((mem & 0xF0) | kDigit[digit][k]);
        DL_LCD_writeMemory(LCD, idx, mem);
    }
}

int board_lcd_number(long v)
{
    if (v < 0 || v > 999999) return -1;
    char d[6]; unsigned long x = (unsigned long) v;
    for (int k = 5; k >= 0; k--) { d[k] = (char) (x % 10); x /= 10; }
    int lead = 1;                                   /* leading zeros are blank, the last digit is always shown */
    for (unsigned k = 0; k < 6; k++) {
        if (lead && d[k] == 0 && k < 5) lcd_put(k, 10); else { lead = 0; lcd_put(k, (unsigned) d[k]); }
    }
    return 0;
}

static const uint32_t kLedMask[2] = {GPIO_LEDS_LED_RED_PIN, GPIO_LEDS_LED_GREEN_PIN};
void board_led_set(unsigned n, int on)
{
    if (n < 1 || n > 2) return;
    if (on) DL_GPIO_setPins(GPIO_LEDS_PORT, kLedMask[n - 1]); else DL_GPIO_clearPins(GPIO_LEDS_PORT, kLedMask[n - 1]);
}
int board_led_pin(unsigned n)
{
    if (n < 1 || n > 2) return -1;
    return DL_GPIO_readPins(GPIO_LEDS_PORT, kLedMask[n - 1]) ? 1 : 0;
}
int board_led_latch(unsigned n)
{
    if (n < 1 || n > 2) return -1;
    return (GPIO_LEDS_PORT->DOUT31_0 & kLedMask[n - 1]) ? 1 : 0;
}
int board_getc_wait(void) { int c; while ((c = board_getc()) < 0) { } return c; }
uint32_t board_millis(void) { return gMs; }

void board_init(void)
{
    SYSCFG_DL_init();
    SysTick->LOAD = 32000 - 1; SysTick->VAL = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_TICKINT_Msk | SysTick_CTRL_ENABLE_Msk;
    DL_GPIO_clearPins(GPIO_LEDS_PORT, GPIO_LEDS_LED_RED_PIN | GPIO_LEDS_LED_GREEN_PIN);
    IOMUX->SECCFG.PINCM[GPIO_LEDS_LED_RED_IOMUX] |= IOMUX_PINCM_INENA_ENABLE;       /* input stage on, so the pin can be read back */
    IOMUX->SECCFG.PINCM[GPIO_LEDS_LED_GREEN_IOMUX] |= IOMUX_PINCM_INENA_ENABLE;
    board_lcd_number(0);
    DL_UART_Main_setRXFIFOThreshold(UART_0_INST, DL_UART_RX_FIFO_LEVEL_ONE_ENTRY);
    DL_UART_Main_enableInterrupt(UART_0_INST, DL_UART_MAIN_INTERRUPT_RX | DL_UART_MAIN_INTERRUPT_RX_TIMEOUT_ERROR);
    NVIC_EnableIRQ(UART_0_INST_INT_IRQN);
}

/* A hard fault prints the stacked program counter and link register on the UART and stops, so a crash names its place in the map file. */
static void hexw(const char *tag, uint32_t v)
{
    const char *h = "0123456789abcdef";
    while (*tag) board_putc((uint8_t) *tag++);
    for (int s = 28; s >= 0; s -= 4) board_putc((uint8_t) h[(v >> s) & 15]);
}
void HardFault_Handler_C(uint32_t *sp)
{
    hexw("\r\nHARDFAULT pc=", sp[6]); hexw(" lr=", sp[5]); hexw(" sp=", (uint32_t) sp); hexw(" r0=", sp[0]); hexw(" r1=", sp[1]); board_putc('\r'); board_putc('\n');
    hexw("r2=", sp[2]); hexw(" r3=", sp[3]); hexw(" r12=", sp[4]); hexw(" psr=", sp[7]);
    hexw(" stack_lo=", STACK_TOP - ZB_STACK_BYTES); hexw(" stack_top=", STACK_TOP); hexw(" painted_free=", board_stack_free()); board_putc('\r'); board_putc('\n');
    for (;;) { }
}
__attribute__((naked)) void HardFault_Handler(void)
{
    __asm volatile("mov r0, sp\n ldr r1, =HardFault_Handler_C\n bx r1\n");
}
