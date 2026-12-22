/* Board layer for Unity on the LP-MSPM0C1104. Plain C, no RTOS.
 *
 *  - UART0 at 921,600 baud carries Unity's output one byte at a time (blocking).
 *  - The chip has no working SysTick, so TIMG8 (clock: BUSCLK, 24 MHz, undivided, 16 bit) counts CPU cycles; an
 *    interrupt on each wrap keeps the high half. board_cycles() reads both without tearing.
 *  - The stack is painted with 0xA5 at start, so board_stack_peak() can report the deepest use.
 *  - The run waits for the host's byte 'g', prints its measurements on lines that start "#FRL" (the host script
 *    drops them before comparing with the Mac), then resets the chip so the next run starts the same way.
 */
#include <stdint.h>
#include "ti_msp_dl_config.h"
#include "board.h"

#ifndef STACK_BYTES
#error "STACK_BYTES must be passed by build.sh (it must equal the linker's --stack_size)"
#endif

extern uint32_t __STACK_END;                       /* linker: top of the stack */

static volatile uint32_t cyc_hi;                   /* wraps of TIMG8, in the interrupt handler */
static uint32_t cyc_t0, out_cycles;
#ifndef FRL_NO_NOTES
static const char hexd[] = "0123456789ABCDEF";
#endif

void TIMG8_IRQHandler(void)
{
    if (DL_TimerG_getPendingInterrupt(TIMG8) == DL_TIMER_IIDX_ZERO) cyc_hi++;
}

uint32_t board_cycles(void)
{
    uint32_t hi, lo;
    __disable_irq();
    hi = cyc_hi;
    lo = TIMG8->COUNTERREGS.CTR & 0xFFFFu;
    /* the counter has wrapped but the interrupt has not run yet */
    if (DL_TimerG_getRawInterruptStatus(TIMG8, DL_TIMERG_INTERRUPT_ZERO_EVENT) && lo < 0x8000u) hi++;
    __enable_irq();
    return (hi << 16) | lo;
}

static void timer_init(void)
{
    DL_TimerG_ClockConfig ccfg = {.clockSel = DL_TIMER_CLOCK_BUSCLK, .divideRatio = DL_TIMER_CLOCK_DIVIDE_1, .prescale = 0};
    DL_TimerG_TimerConfig tcfg = {.period = 0xFFFF, .timerMode = DL_TIMER_TIMER_MODE_PERIODIC_UP, .startTimer = DL_TIMER_STOP};
    DL_TimerG_reset(TIMG8);
    DL_TimerG_enablePower(TIMG8);
    delay_cycles(32);
    DL_TimerG_setClockConfig(TIMG8, &ccfg);
    DL_TimerG_initTimerMode(TIMG8, &tcfg);
    DL_TimerG_enableInterrupt(TIMG8, DL_TIMERG_INTERRUPT_ZERO_EVENT);
    NVIC_EnableIRQ(TIMG8_INT_IRQn);
    DL_TimerG_startCounter(TIMG8);
}

void board_putc(int c)
{
    uint32_t t = board_cycles();
    DL_UART_Main_transmitDataBlocking(UART_0_INST, (uint8_t) c);
    out_cycles += board_cycles() - t;
}

static void put_raw(const char *s) { while (*s) board_putc((unsigned char) *s++); }

#ifndef FRL_NO_NOTES
static void put_dec(uint32_t v)
{
    char b[11]; int n = 0;
    do { b[n++] = (char) ('0' + v % 10u); v /= 10u; } while (v);
    while (n) board_putc(b[--n]);
}

void board_note(const char *key, uint32_t value)
{
    put_raw("#FRL "); put_raw(key); board_putc('='); put_dec(value); board_putc('\n');
}
#else
void board_note(const char *key, uint32_t value) { (void) key; (void) value; }
#endif

#ifdef FRL_SELFTEST
int putchar(int c) { board_putc(c); return c; }     /* Unity's self-tests print through the C library's putchar */
#endif

uint32_t board_stack_size(void) { return STACK_BYTES; }

#ifdef FRL_GUARD
/* LP-MSPM0G3507 only: the linker puts GUARD_BYTES of RAM directly below the STACK_BYTES stack (linker symbol __GUARD_LO is its
 * start). Both are painted before main, so a stack that outgrows STACK_BYTES lands in the guard, not in live data. */
extern uint8_t __GUARD_LO;
int _system_pre_init(void)
{
    uint8_t *lo = &__GUARD_LO, *sp = (uint8_t *) __get_MSP() - 64;
    while (lo < sp) *lo++ = 0xA5;
    return 1;
}
uint32_t board_stack_peak(void)
{
    const uint8_t *end = (const uint8_t *) &__STACK_END, *p = &__GUARD_LO;
    while (p < end && *p == 0xA5) p++;
    return (uint32_t) (end - p);
}
uint32_t board_guard_changed(void)
{
    const uint8_t *p = &__GUARD_LO, *e = p + GUARD_BYTES; uint32_t n = 0;
    while (p < e) { if (*p++ != 0xA5) n++; }
    return n;
}
#else
uint32_t board_stack_peak(void)
{
    const uint8_t *end = (const uint8_t *) &__STACK_END, *p = end - STACK_BYTES;
    while (p < end && *p == 0xA5) p++;
    return (uint32_t) (end - p);
}
#endif

void board_led(int on)
{
    if (on) DL_GPIO_setPins(GPIO_LED_PORT, GPIO_LED_PIN_PIN); else DL_GPIO_clearPins(GPIO_LED_PORT, GPIO_LED_PIN_PIN);
}
int board_led_read(void) { return DL_GPIO_readPins(GPIO_LED_PORT, GPIO_LED_PIN_PIN) != 0; }

void board_start(void)
{
#ifndef FRL_GUARD
    /* paint the stack below the current frame (64 bytes of margin) */
    { uint8_t *lo = (uint8_t *) &__STACK_END - STACK_BYTES, *sp = (uint8_t *) __get_MSP() - 64;
      while (lo < sp) *lo++ = 0xA5; }
#endif
    SYSCFG_DL_init();
    IOMUX->SECCFG.PINCM[GPIO_LED_PIN_IOMUX] |= IOMUX_PINCM_INENA_ENABLE;   /* a pin that is driven must also have its input stage on to be read back */
    timer_init();
#ifndef FRL_NO_NOTES
    put_raw("#FRL READY\n");
#endif
    while (DL_UART_Main_isRXFIFOEmpty(UART_0_INST) || DL_UART_Main_receiveData(UART_0_INST) != 'g') {}
    out_cycles = 0;
    cyc_t0 = board_cycles();
}

void board_done(void)
{
#ifndef FRL_NO_NOTES
    uint32_t total = board_cycles() - cyc_t0, out = out_cycles;
    board_note("cycles_total", total);
    board_note("cycles_output", out);
    board_note("stack_peak", board_stack_peak());
    board_note("stack_size", STACK_BYTES);
#ifdef FRL_GUARD
    board_note("guard_size", GUARD_BYTES);
    board_note("guard_changed", board_guard_changed());
#endif
    put_raw("#FRL END\n");
    (void) hexd;
#endif
    while (DL_UART_Main_isBusy(UART_0_INST)) {}
    NVIC_SystemReset();
    for (;;) {}
}
