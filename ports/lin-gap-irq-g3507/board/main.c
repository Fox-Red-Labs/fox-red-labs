// LIN compare-match interrupt on an idle line, LP-MSPM0G3507 (libxr issue 366: about 600 UART interrupts a second).
// UART0 is set up the way the issue describes: LINCTL = counter enabled | clear on falling edge of RXD | compare match, LINC0 = 6598, the LINC0 match interrupt on.
// RXD is held idle by the UART's internal loopback (no wire, PA11 is not used while a window runs). In the traffic phases the transmitted bytes also appear on the PA10 pin (the console shows them as U).
// cnt= is the LIN counter read at the window start and 30 ms in: it wraps every 1.6 ms, so it is a liveness check, not a rate.
// Each window runs 5 s on SysTick, counts UART0 interrupts by cause, then prints one line. Forever, the five phases in order:
//   A counter-off   LINCTL = 0                                         (control)
//   B idle          the issue's setup, the handler only clears the flag
//   C traffic       same, one byte every 100 ms through the loopback
//   D fix-idle      the handler masks the match interrupt; an RX interrupt unmasks it
//   E fix-traffic   fix, one byte every 100 ms
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "ti_msp_dl_config.h"

#define LINC0_VALUE 6598u
#define WINDOW_TICKS 500u            // 10 ms ticks: 5 s
static volatile uint32_t ticks, n_irq, n_match, n_rx, n_other, fix;

void SysTick_Handler(void) { ticks++; }

void UART0_IRQHandler(void) {
    uint32_t mis = UART0->CPU_INT.MIS;
    n_irq++;
    UART0->CPU_INT.ICLR = mis;
    if (mis & UART_CPU_INT_MIS_LINC0_MASK) {
        n_match++;
        if (fix) UART0->CPU_INT.IMASK &= ~UART_CPU_INT_IMASK_LINC0_MASK;      // fix: one match per burst
    }
    if (mis & UART_CPU_INT_MIS_RXINT_MASK) {
        n_rx++;
        while (!DL_UART_isRXFIFOEmpty(UART0)) (void) DL_UART_receiveData(UART0);
        if (fix) UART0->CPU_INT.IMASK |= UART_CPU_INT_IMASK_LINC0_MASK;        // fix: re-arm on received data
    }
    if (mis & ~(UART_CPU_INT_MIS_LINC0_MASK | UART_CPU_INT_MIS_RXINT_MASK)) n_other++;
}

static void put(const char *s) { while (*s) DL_UART_Main_transmitDataBlocking(UART_0_INST, (uint8_t) *s++); }
static void idle_tx(void) { while (DL_UART_Main_isBusy(UART_0_INST)) { } }

static void window(const char *name, uint32_t linctl, int match_irq, int traffic, int fixmode) {
    char b[160];
    idle_tx();
    UART0->LINCTL = 0; UART0->LINC0 = LINC0_VALUE;
    while (!DL_UART_isRXFIFOEmpty(UART0)) (void) DL_UART_receiveData(UART0);
    UART0->CPU_INT.IMASK = UART_CPU_INT_IMASK_RXINT_MASK | (match_irq ? UART_CPU_INT_IMASK_LINC0_MASK : 0);
    UART0->CPU_INT.ICLR = 0xFFFFFFFFu;
    n_irq = n_match = n_rx = n_other = 0; fix = (uint32_t) fixmode;
    DL_UART_enableLoopbackMode(UART_0_INST);
    UART0->LINCTL = linctl;
    uint32_t cnt0 = UART0->LINCNT, t0 = ticks, sent = 0;
    uint32_t cnt1 = cnt0;
    while (ticks - t0 < WINDOW_TICKS) {
        if (traffic && ((ticks - t0) % 10u) == 0u && sent < (ticks - t0) / 10u + 1u) { DL_UART_Main_transmitData(UART_0_INST, 0x55); sent++; }
        if (ticks - t0 == 3u) cnt1 = UART0->LINCNT;
    }
    uint32_t i = n_irq, m = n_match, r = n_rx, o = n_other, dt = ticks - t0;
    UART0->LINCTL = 0;
    UART0->CPU_INT.IMASK = 0;
    idle_tx();
    DL_UART_disableLoopbackMode(UART_0_INST);
    snprintf(b, sizeof b, "WINDOW %s ticks=%lu irq=%lu match=%lu rx=%lu other=%lu sent=%lu cnt=%lu,%lu\r\n", name, (unsigned long) dt, (unsigned long) i,
             (unsigned long) m, (unsigned long) r, (unsigned long) o, (unsigned long) sent, (unsigned long) cnt0, (unsigned long) cnt1);
    put(b);
}

int main(void) {
    char b[128];
    SYSCFG_DL_init();
    SysTick_Config(CPUCLK_FREQ / 100u);
    NVIC_ClearPendingIRQ(UART0_INT_IRQn); NVIC_EnableIRQ(UART0_INT_IRQn);
    DL_UART_setRXFIFOThreshold(UART0, DL_UART_RX_FIFO_LEVEL_ONE_ENTRY);
    snprintf(b, sizeof b, "\r\nLIN-PROBE cpuclk=%lu uartclk_note=ULPCLK LINC0=%u\r\n", (unsigned long) CPUCLK_FREQ, (unsigned) LINC0_VALUE); put(b);
    for (uint32_t round = 1;; round++) {
        snprintf(b, sizeof b, "ROUND %lu\r\n", (unsigned long) round); put(b);
        window("A-counter-off", 0, 0, 0, 0);
        window("B-idle", 0x43, 1, 0, 0);
        window("C-traffic", 0x43, 1, 1, 0);
        window("D-fix-idle", 0x43, 1, 0, 1);
        window("E-fix-traffic", 0x43, 1, 1, 1);
        put("ENDROUND\r\n");
    }
}
