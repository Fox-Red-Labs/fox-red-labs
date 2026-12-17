// UART support on the TI MSPM0G3507 (XDS110 back-channel: UART0 on PA10/PA11)
//
// Copyright (C) 2026  Fox Red Labs
//
// This file may be distributed under the terms of the GNU GPLv3 license.

#include "autoconf.h" // CONFIG_SERIAL_BAUD
#include "board/armcm_boot.h" // armcm_enable_irq
#include "board/irq.h" // irq_save
#include "board/serial_irq.h" // serial_rx_byte
#include "internal.h" // UART0
#include "sched.h" // DECL_INIT

#define GPIO_Tx GPIO('A', 10)
#define GPIO_Rx GPIO('A', 11)
#define UARTx UART0
#define UARTx_IRQn UART0_INT_IRQn

#define RXINT UART_CPU_INT_IMASK_RXINT_SET
#define TXINT UART_CPU_INT_IMASK_TXINT_SET

// Write tx bytes to the serial port
static void
kick_tx(void)
{
    for (;;) {
        if (UARTx->STAT & UART_STAT_TXFF_MASK) {
            // Output fifo full - enable tx irq
            UARTx->CPU_INT.IMASK |= TXINT;
            break;
        }
        uint8_t data;
        int ret = serial_get_tx_byte(&data);
        if (ret) {
            // No more data to send - disable tx irq
            UARTx->CPU_INT.IMASK &= ~TXINT;
            break;
        }
        UARTx->TXDATA = data;
    }
}

void __visible
UARTx_IRQHandler(void)
{
    uint32_t mis = UARTx->CPU_INT.MIS;
    if (mis & RXINT) {
        while (!(UARTx->STAT & UART_STAT_RXFE_MASK))
            serial_rx_byte(UARTx->RXDATA & 0xff);
        UARTx->CPU_INT.ICLR = RXINT;
    }
    if (mis & TXINT) {
        UARTx->CPU_INT.ICLR = TXINT;
        kick_tx();
    }
    // Any other flag (framing, overrun, ...) is cleared and ignored: the
    // host sees a crc error and retransmits
    UARTx->CPU_INT.ICLR = mis & ~(RXINT | TXINT);
}

void
serial_enable_tx_irq(void)
{
    if (!(UARTx->STAT & UART_STAT_TXFF_MASK)) {
        irqstatus_t flag = irq_save();
        kick_tx();
        irq_restore(flag);
    }
}

void
serial_init(void)
{
    // Power up the uart and the pads' gpio ports
    gpio_pin_to_regs(GPIO_Tx);
    mspm0_power_up(&UARTx->GPRCM.PWREN, &UARTx->GPRCM.RSTCTL);
    gpio_peripheral(GPIO_Tx, 2, 0);
    gpio_peripheral(GPIO_Rx, 2, 1);

    // BUSCLK, no divider, 16x oversampling.  The divisor has 6 fraction bits.
    UARTx->CLKSEL = UART_CLKSEL_BUSCLK_SEL_ENABLE;
    UARTx->CLKDIV = UART_CLKDIV_RATIO_DIV_BY_1;
    uint32_t div = DIV_ROUND_CLOSEST(CONFIG_CLOCK_FREQ * 4, CONFIG_SERIAL_BAUD);
    UARTx->CTL0 &= ~UART_CTL0_ENABLE_MASK;
    UARTx->CTL0 = ((UARTx->CTL0 & ~UART_CTL0_HSE_MASK) | UART_CTL0_TXE_ENABLE
                   | UART_CTL0_RXE_ENABLE | UART_CTL0_FEN_ENABLE);
    UARTx->IBRD = div >> 6;
    UARTx->FBRD = div & 0x3f;
    UARTx->LCRH = UART_LCRH_WLEN_DATABIT8;
    UARTx->IFLS = UART_IFLS_RXIFLSEL_LVL_1 | UART_IFLS_TXIFLSEL_LVL_1_2;

    // Enable receive irq
    UARTx->CPU_INT.ICLR = 0xffffffffU;
    UARTx->CPU_INT.IMASK = RXINT;
    armcm_enable_irq(UARTx_IRQHandler, UARTx_IRQn, 0);
    UARTx->CTL0 |= UART_CTL0_ENABLE_ENABLE;
}
DECL_INIT(serial_init);
