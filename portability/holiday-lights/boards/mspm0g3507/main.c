/* SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026 Fox Red Labs. All rights reserved. BSD-3-Clause.
 *
 * Holiday lights on the LP-MSPM0G3507, bare-metal DriverLib. The engine (../../hl.c) makes a frame about 30 times a
 * second; SPI1 sends it as a WS2812 / WS2811 waveform on PB8 (J2 pin 15). S2 steps the mode. The UART command line
 * (115200 8N1 on the backchannel serial port) takes the engine's text commands: `mode candy`, `bright 40`,
 * `color ff8000`, `count 50`, `status`, `help`, plus the board's `spi <4-8>` (pixel bit rate).
 */
#include <stdint.h>
#include "ti_msp_dl_config.h"
#include "hl.h"
#include "hl_ws2812.h"

#ifndef HL_BOARD_COUNT
#define HL_BOARD_COUNT 8u            /* first light: the 8-LED ring; `count 50` for a string */
#endif
#ifndef HL_BOARD_ORDER
#define HL_BOARD_ORDER "grb"         /* WS2812B is GRB; many 12 V WS2811 strings are RGB (build.sh --order) */
#endif
#ifndef HL_BOARD_MODE
#define HL_BOARD_MODE "warm"        /* the mode at power-on (build.sh --mode) */
#endif
#define FRAME_MS 33u
#define SPI_DIVIDER 5u               /* 32 MHz / (2 * (5 + 1)) = 2.667 MHz: 1 SPI bit 0.375 us */
/* A 0 is 0.375 us high and a 1 is 0.75 us, inside the WS2811 fast-mode window (T0H 0.25, T1H 0.6, each plus or
 * minus 0.15 us) and the WS2812B window. `spi 6` = 2.286 MHz (0.4375 and 0.875 us). The SPI runs with SPH = 1
 * (holiday.syscfg) so bytes go out back to back; with SPH = 0 a 1.5-bit gap follows every byte and the pixels
 * read wrong colors. */
#define LINE_MAX 64u

static volatile uint32_t g_ms;
void SysTick_Handler(void) { g_ms++; }

/* Serial input arrives in an interrupt and waits in a ring: the main loop is busy for a few milliseconds at a time
 * (drawing a frame, sending it), and the UART holds one byte, so a polled port drops characters. */
#define RX_RING 128u
static volatile uint8_t rx_ring[RX_RING];
static volatile unsigned rx_head, rx_tail;
void UART_0_INST_IRQHandler(void)
{
    if (DL_UART_Main_getPendingInterrupt(UART_0_INST) == DL_UART_MAIN_IIDX_RX) {
        uint8_t c = DL_UART_Main_receiveData(UART_0_INST);
        unsigned next = (rx_head + 1u) % RX_RING;
        if (next != rx_tail) { rx_ring[rx_head] = c; rx_head = next; }   /* full: the byte is dropped */
    }
}
static int rx_get(uint8_t *c)
{
    if (rx_tail == rx_head) return 0;
    *c = rx_ring[rx_tail]; rx_tail = (rx_tail + 1u) % RX_RING;
    return 1;
}

static hl_t show;
static uint8_t frame[HL_WS_FRAME_BYTES(HL_MAX_PIXELS)];

static void uart_puts(const char *s)
{
    while (*s) DL_UART_Main_transmitDataBlocking(UART_0_INST, (uint8_t) *s++);
}

static void send_frame(unsigned n)
{
    unsigned bytes = HL_WS_FRAME_BYTES(n);
    for (unsigned i = 0; i < bytes; i++) {
        while (DL_SPI_isTXFIFOFull(LED_SPI_INST)) { }
        DL_SPI_transmitData8(LED_SPI_INST, frame[i]);
    }
    while (DL_SPI_isBusy(LED_SPI_INST)) { }   /* the two zero tail bytes leave the line low: the reset gap follows */
}

static unsigned spi_div = SPI_DIVIDER;

static void run_line(const char *line)
{
    char reply[160];
    /* Board command: `spi <4-8>` sets the SPI divider (the pixel bit rate); `spi` alone reports it. */
    if (line[0] == 's' && line[1] == 'p' && line[2] == 'i' && (line[3] == 0 || line[3] == ' ')) {
        const char *a = line + 3;
        while (*a == ' ') a++;
        if (*a >= '4' && *a <= '8' && a[1] == 0) {
            spi_div = (unsigned) (*a - '0');
            while (DL_SPI_isBusy(LED_SPI_INST)) { }
            DL_SPI_setBitRateSerialClockDivider(LED_SPI_INST, spi_div);
        } else if (*a) {
            uart_puts("err: spi 4 to 8\r\n");
            return;
        }
        char msg[] = "spi divider 0\r\n";
        msg[12] = (char) ('0' + spi_div);
        uart_puts(msg);
        return;
    }
    hl_command(&show, line, reply, sizeof reply);
    uart_puts(reply);
}

int main(void)
{
    SYSCFG_DL_init();
    DL_SPI_setBitRateSerialClockDivider(LED_SPI_INST, SPI_DIVIDER);
    SysTick->LOAD = CPUCLK_FREQ / 1000u - 1u;
    SysTick->VAL = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_TICKINT_Msk | SysTick_CTRL_ENABLE_Msk;

    DL_UART_Main_enableInterrupt(UART_0_INST, DL_UART_MAIN_INTERRUPT_RX);
    NVIC_ClearPendingIRQ(UART_0_INST_INT_IRQN);
    NVIC_EnableIRQ(UART_0_INST_INT_IRQN);

    hl_init(&show, HL_BOARD_COUNT);
    {
        char reply[48];
        hl_command(&show, "order " HL_BOARD_ORDER, reply, sizeof reply);
        hl_command(&show, "mode " HL_BOARD_MODE, reply, sizeof reply);
    }
    uart_puts("holiday-lights mspm0g3507, PB8 SPI1 data, S2 next mode, help for commands\r\n");
    run_line("status");

    char line[LINE_MAX];
    unsigned len = 0;
    uint32_t last_frame = g_ms - FRAME_MS, btn_since = 0;
    int btn_down = 0;
    for (;;) {
        uint8_t c;
        while (rx_get(&c)) {
            if (c == '\n' || c == '\r') {
                if (len) { line[len] = 0; len = 0; run_line(line); }
            } else if (len < LINE_MAX - 1u) line[len++] = (char) c;
        }
        uint32_t now = g_ms;
        int down = DL_GPIO_readPins(GPIO_BTN_PORT, GPIO_BTN_BTN_PIN) == 0;   /* S2 pulls the pin low */
        if (down != btn_down && (uint32_t) (now - btn_since) > 30u) {
            btn_since = now; btn_down = down;
            if (down) run_line("next");
        }
        if ((uint32_t) (now - last_frame) >= FRAME_MS) {
            last_frame = now;
            hl_render(&show, now);
            hl_ws2812_encode(show.px, show.cfg.count, show.cfg.order, frame);
            send_frame(show.cfg.count);
        }
    }
}
