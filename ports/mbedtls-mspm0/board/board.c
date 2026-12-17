/* LP-MSPM0L2228 board layer for the JPEGDEC port: UART0 console (PA10 TX, PA11 RX), a 1 ms SysTick with a 32 MHz tick read,
   a receive ring, a stack high-water mark and a hard-fault report. Same layer as the Kilo port's. */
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

uint32_t board_ticks(void)
{
    uint32_t m1, m2, v;
    do { m1 = gMs; v = SysTick->VAL; m2 = gMs; } while (m1 != m2);
    return m1 * 32000u + (31999u - v);
}

uint64_t board_ticks64(void)
{
    uint32_t m1, m2, v;
    do { m1 = gMs; v = SysTick->VAL; m2 = gMs; } while (m1 != m2);
    return (uint64_t) m1 * 32000u + (31999u - v);
}

void board_putc(uint8_t c) { DL_UART_Main_transmitDataBlocking(UART_0_INST, c); }
void board_tx_flush(void) { while (!DL_UART_Main_isTXFIFOEmpty(UART_0_INST) || DL_UART_Main_isBusy(UART_0_INST)) { } }

/* Receive ring: the interrupt moves bytes from the 4-entry UART FIFO into 256 bytes of RAM, so bytes are not lost while a screen is being sent. */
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
uint32_t board_millis(void) { return gMs; }
void board_reset(void) { board_tx_flush(); NVIC_SystemReset(); }

void board_init(void)
{
    SYSCFG_DL_init();
    SysTick->LOAD = 32000 - 1; SysTick->VAL = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_TICKINT_Msk | SysTick_CTRL_ENABLE_Msk;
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
    for (;;) { }
}
__attribute__((naked)) void HardFault_Handler(void)
{
    __asm volatile("mov r0, sp\n ldr r1, =HardFault_Handler_C\n bx r1\n");
}
