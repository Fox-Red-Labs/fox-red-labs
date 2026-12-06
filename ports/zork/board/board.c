/* LP-MSPM0L2228 board layer for the mojozork port: UART console, a 1 ms SysTick, stack high-water mark and the six-digit LCD.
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
int board_getc(void) { return DL_UART_Main_isRXFIFOEmpty(UART_0_INST) ? -1 : (int) DL_UART_Main_receiveData(UART_0_INST); }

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

void board_lcd_show(unsigned score, unsigned moves)
{
    unsigned v[2] = {score % 1000, moves % 1000};
    for (unsigned f = 0; f < 2; f++) {
        lcd_put(f * 3 + 0, v[f] >= 100 ? v[f] / 100 : 10);
        lcd_put(f * 3 + 1, v[f] >= 10 ? (v[f] / 10) % 10 : 10);
        lcd_put(f * 3 + 2, v[f] % 10);
    }
}

void board_init(void)
{
    SYSCFG_DL_init();
    SysTick->LOAD = 32000 - 1; SysTick->VAL = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_TICKINT_Msk | SysTick_CTRL_ENABLE_Msk;
    board_lcd_show(0, 0);
}
