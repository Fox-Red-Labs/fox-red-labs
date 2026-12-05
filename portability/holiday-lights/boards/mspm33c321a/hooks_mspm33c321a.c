/* SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026 Fox Red Labs. All rights reserved. BSD-3-Clause.
 *
 * The eight functions TI's CC1407P host driver needs from a board (portability/cc1407p-host/hal_bare.h), for the
 * LP-MSPM33C321A in DriverLib. Same logic as mspm0g5187/radio/hooks_mspm0g5187.c, which ran 21,658 packets; the
 * difference is the timer: SysTick belongs to the 16 kHz audio sample tick here, so the radio's one-shot ready timer is
 * TIMG8_0 (RTIMER in lightbox.syscfg, 312.5 kHz count, so 3.2 microseconds a tick).
 * Pins from lightbox.syscfg: UC2 SPI (PB18 SCLK, PB17 PICO, PB19 POCI), chip select PA29, RESET_N PA28, SPI_INT PA26
 * (build.sh --radio-stacked: RESET_N PB3, SPI_INT PA25; the port and pin names come from the generated header).
 * SPI transfers are polled; the completion is handed to the driver from PendSV, so the driver sees it from an
 * interrupt context. Not run on this chip: see README.md "Not run on hardware".
 * Interrupt priorities (set in main_lightbox.c): SysTick (audio) 0, radio timer and SPI_INT 2, PendSV 3.
 */
#include "ti_msp_dl_config.h"
#include "hal_bare.h"

/* The pin tool names one port for the group when both lines are on it, and one port per pin when they are not
 * (build.sh --radio-stacked puts reset on port B). */
#ifndef RADIO_CS_PORT
#define RADIO_CS_PORT RADIO_PORT
#endif
#ifndef RADIO_RST_PORT
#define RADIO_RST_PORT RADIO_PORT
#endif

#define US_CYCLES (CPUCLK_FREQ / 1000000u)
#define RTIMER_HZ 312500u           /* 80 MHz bus clock, prescale 255 (lightbox.syscfg) */

/* The last 16 SPI transfers, for reading over the probe when the radio misbehaves: length, first 12 bytes out and in. */
struct lb_spi_rec { uint16_t len; uint16_t seq; uint8_t tx[12]; uint8_t rx[12]; };
volatile struct lb_spi_rec lb_spi_log[16];
volatile uint32_t lb_spi_n;

void hb_spi_start(const uint8_t *tx, uint8_t *rx, uint16_t len)
{
    volatile struct lb_spi_rec *r = &lb_spi_log[lb_spi_n & 15u];
    r->len = len; r->seq = (uint16_t)lb_spi_n; lb_spi_n++;
    for (uint16_t i = 0; i < len; i++) {
        while (DL_SPI_isTXFIFOFull(SPI_0_INST)) { }
        uint8_t o = tx ? tx[i] : 0u;
        DL_SPI_transmitData8(SPI_0_INST, o);
        while (DL_SPI_isRXFIFOEmpty(SPI_0_INST)) { }
        uint8_t b = DL_SPI_receiveData8(SPI_0_INST);
        if (rx) { rx[i] = b; }
        if (i < 12u) { r->tx[i] = o; r->rx[i] = b; }
    }
    while (DL_SPI_isBusy(SPI_0_INST)) { }
    SCB->ICSR = SCB_ICSR_PENDSVSET_Msk;
}
void PendSV_Handler(void) { hb_spi_done(); }

void hb_cs(bool asserted)
{
    if (asserted) { DL_GPIO_clearPins(RADIO_CS_PORT, RADIO_CS_PIN); } else { DL_GPIO_setPins(RADIO_CS_PORT, RADIO_CS_PIN); }
}
/* POCI is read as a plain input while it is in SPI mode: low means the radio is ready after chip select */
bool hb_poci_high(void) { return (DL_GPIO_readPins(GPIO_SPI_0_POCI_PORT, GPIO_SPI_0_POCI_PIN) & GPIO_SPI_0_POCI_PIN) != 0u; }
void hb_reset(bool asserted)
{
    if (asserted) { DL_GPIO_clearPins(RADIO_RST_PORT, RADIO_RST_PIN); } else { DL_GPIO_setPins(RADIO_RST_PORT, RADIO_RST_PIN); }
}
void hb_int_enable(bool on)
{
    if (on) {
        DL_GPIO_clearInterruptStatus(RADIO_INT_PORT, RADIO_INT_IRQ_PIN);
        DL_GPIO_enableInterrupt(RADIO_INT_PORT, RADIO_INT_IRQ_PIN);
        NVIC_EnableIRQ(RADIO_INT_INT_IRQN);
    } else {
        DL_GPIO_disableInterrupt(RADIO_INT_PORT, RADIO_INT_IRQ_PIN);
    }
}
void RADIO_INT_INT_IRQHandler(void)
{
    if (DL_GPIO_getEnabledInterruptStatus(RADIO_INT_PORT, RADIO_INT_IRQ_PIN) & RADIO_INT_IRQ_PIN) {
        DL_GPIO_clearInterruptStatus(RADIO_INT_PORT, RADIO_INT_IRQ_PIN);
        hb_int_isr();
    }
}
void hb_delay_us(uint32_t us) { delay_cycles(us * US_CYCLES); }

void hb_timer_oneshot_us(uint32_t us)
{
    uint32_t ticks = (uint32_t)(((uint64_t)us * RTIMER_HZ + 999999u) / 1000000u);
    if (ticks < 2u) { ticks = 2u; }
    DL_TimerG_stopCounter(RTIMER_INST);
    DL_TimerG_clearInterruptStatus(RTIMER_INST, DL_TIMER_INTERRUPT_ZERO_EVENT);
    DL_TimerG_setLoadValue(RTIMER_INST, ticks - 1u);
    NVIC_EnableIRQ(RTIMER_INST_INT_IRQN);
    DL_TimerG_startCounter(RTIMER_INST);
}
void hb_timer_stop(void) { DL_TimerG_stopCounter(RTIMER_INST); }
void RTIMER_INST_IRQHandler(void)
{
    if (DL_TimerG_getPendingInterrupt(RTIMER_INST) == DL_TIMER_IIDX_ZERO) {
        DL_TimerG_stopCounter(RTIMER_INST);   /* one shot */
        hb_timer_isr();
    }
}
