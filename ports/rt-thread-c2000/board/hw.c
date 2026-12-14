/*
 * Hardware layer for RT-Thread on the LAUNCHXL-F2800137 (TMS320F2800137, C28x, 120 MHz).
 *   SCI-A on GPIO28 (RX) and GPIO29 (TX) at 115200: the onboard XDS110 carries it to the Mac as a serial port.
 *   CPU Timer 2 at RT_TICK_PER_SECOND (INT14, outside the PIE) is the kernel tick.
 *   CPU Timer 1 runs free over 32 bits and is read for cycle counts.
 *   The RTOS software interrupt (INT16) runs RT-Thread's context switch (rtosint_handler, libcpu/ti-dsp/c28x/context.s).
 */
#include <string.h>
#include "driverlib.h"
#include "device.h"
#include "hw.h"

#ifndef TICK_HZ
#define TICK_HZ 1000UL
#endif
#define RXQ 64u

extern void rt_interrupt_enter(void);
extern void rt_interrupt_leave(void);
extern void rt_tick_increase(void);
extern void rtosint_handler(void);
extern uint16_t RamfuncsLoadStart, RamfuncsLoadSize, RamfuncsRunStart;

void (*hw_rx_notify)(void);
static volatile uint16_t rxq[RXQ];
static volatile uint16_t rx_head, rx_tail, rx_over;

static __interrupt void tick_isr(void)
{
    rt_interrupt_enter();
    rt_tick_increase();
    rt_interrupt_leave();
}

static __interrupt void scia_rx_isr(void)
{
    rt_interrupt_enter();
    while (SCI_getRxFIFOStatus(SCIA_BASE) != SCI_FIFO_RX0)
    {
        uint16_t c = SCI_readCharNonBlocking(SCIA_BASE) & 0xFF;
        uint16_t n = (rx_head + 1u) % RXQ;
        if (n != rx_tail) { rxq[rx_head] = c; rx_head = n; } else { rx_over++; }
    }
    if (SCI_getRxStatus(SCIA_BASE) & SCI_RXSTATUS_ERROR) SCI_performSoftwareReset(SCIA_BASE);
    SCI_clearInterruptStatus(SCIA_BASE, SCI_INT_RXFF);
    Interrupt_clearACKGroup(INTERRUPT_ACK_GROUP9);
    if (hw_rx_notify) hw_rx_notify();
    rt_interrupt_leave();
}

unsigned long hw_sysclk(void) { return DEVICE_SYSCLK_FREQ; }
unsigned long hw_cycles(void) { return 0xFFFFFFFFUL - CPUTimer_getTimerCount(CPUTIMER1_BASE); }
unsigned int hw_rx_overruns(void) { return rx_over; }
void hw_led(int on) { GPIO_writePin(20, on ? 1 : 0); }

void hw_putc(int c)
{
    while (SCI_getTxFIFOStatus(SCIA_BASE) == SCI_FIFO_TX16) {}
    SCI_writeCharNonBlocking(SCIA_BASE, (uint16_t)c);
}

int hw_getc(void)
{
    int c = -1;
    if (rx_tail != rx_head) { c = (int)rxq[rx_tail]; rx_tail = (rx_tail + 1u) % RXQ; }
    return c;
}

void hw_init(void)
{
    /* flash build: .TI.ramfunc (Flash_initModule and friends) must be in RAM before Device_init calls it */
    memcpy(&RamfuncsRunStart, &RamfuncsLoadStart, (size_t)&RamfuncsLoadSize);
    Device_init();
    Device_initGPIO();
    GPIO_setPinConfig(GPIO_28_SCIA_RX);
    GPIO_setPinConfig(GPIO_29_SCIA_TX);
    GPIO_setDirectionMode(28, GPIO_DIR_MODE_IN);
    GPIO_setDirectionMode(29, GPIO_DIR_MODE_OUT);
    GPIO_setDirectionMode(20, GPIO_DIR_MODE_OUT);
    SCI_performSoftwareReset(SCIA_BASE);
    SCI_setConfig(SCIA_BASE, DEVICE_LSPCLK_FREQ, 115200, (SCI_CONFIG_WLEN_8 | SCI_CONFIG_STOP_ONE | SCI_CONFIG_PAR_NONE));
    SCI_enableFIFO(SCIA_BASE);
    SCI_setFIFOInterruptLevel(SCIA_BASE, SCI_FIFO_TX0, SCI_FIFO_RX1);
    SCI_resetRxFIFO(SCIA_BASE);
    SCI_resetTxFIFO(SCIA_BASE);
    SCI_clearInterruptStatus(SCIA_BASE, SCI_INT_RXFF);
    SCI_enableInterrupt(SCIA_BASE, SCI_INT_RXFF);
    SCI_enableModule(SCIA_BASE);
    SCI_resetChannels(SCIA_BASE);

    DINT;
    Interrupt_initModule();
    Interrupt_initVectorTable();
    Interrupt_register(INT_SCIA_RX, &scia_rx_isr);
    Interrupt_register(INT_TIMER2, &tick_isr);
    Interrupt_register(INT_RTOS, &rtosint_handler);
    Interrupt_enable(INT_SCIA_RX);
    Interrupt_enable(INT_TIMER2);
    Interrupt_enable(INT_RTOS);

    /* CPU timer 1: free-running 32-bit cycle counter */
    CPUTimer_stopTimer(CPUTIMER1_BASE);
    CPUTimer_setPeriod(CPUTIMER1_BASE, 0xFFFFFFFFUL);
    CPUTimer_setPreScaler(CPUTIMER1_BASE, 0);
    CPUTimer_reloadTimerCounter(CPUTIMER1_BASE);
    CPUTimer_setEmulationMode(CPUTIMER1_BASE, CPUTIMER_EMULATIONMODE_RUNFREE);
    CPUTimer_startTimer(CPUTIMER1_BASE);

    /* CPU timer 2: kernel tick */
    CPUTimer_stopTimer(CPUTIMER2_BASE);
    CPUTimer_setPeriod(CPUTIMER2_BASE, DEVICE_SYSCLK_FREQ / TICK_HZ);
    CPUTimer_setPreScaler(CPUTIMER2_BASE, 0);
    CPUTimer_reloadTimerCounter(CPUTIMER2_BASE);
    CPUTimer_setEmulationMode(CPUTIMER2_BASE, CPUTIMER_EMULATIONMODE_RUNFREE);
    CPUTimer_enableInterrupt(CPUTIMER2_BASE);
    CPUTimer_startTimer(CPUTIMER2_BASE);
    /* interrupts stay masked (INTM=1): the scheduler enables them when the first thread starts */
}

#ifdef FRL_ST0TEST
/* ST0 test only (st0test/): CPU timer 0 interrupt at hz, handler in assembly. Not built into the shipped image. */
void hw_timer0_start(unsigned long hz, void (*isr)(void))
{
    Interrupt_register(INT_TIMER0, isr);
    Interrupt_enable(INT_TIMER0);
    CPUTimer_stopTimer(CPUTIMER0_BASE);
    CPUTimer_setPeriod(CPUTIMER0_BASE, DEVICE_SYSCLK_FREQ / hz);
    CPUTimer_setPreScaler(CPUTIMER0_BASE, 0);
    CPUTimer_reloadTimerCounter(CPUTIMER0_BASE);
    CPUTimer_setEmulationMode(CPUTIMER0_BASE, CPUTIMER_EMULATIONMODE_RUNFREE);
    CPUTimer_enableInterrupt(CPUTIMER0_BASE);
    CPUTimer_startTimer(CPUTIMER0_BASE);
}
#endif
