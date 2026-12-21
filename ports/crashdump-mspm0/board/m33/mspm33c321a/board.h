/* SPDX-License-Identifier: BSD-3-Clause */
/* LP-MSPM33C321A: 160 MHz, UC12 on PA10 and PA11, 115200 baud. Ran on the board 2026-12-19; a load from BOARD_BAD_ADDRESS gives a precise bus fault there. */
#ifndef BOARD_H
#define BOARD_H
#include <stdint.h>
#include "ti_msp_dl_config.h"
extern char __stack_low[];
extern struct crashdump_state_s crashdump_state;
#define BOARD_RAM_LOW     0x30000000u
#define BOARD_RAM_HIGH    0x3003FC00u
#define BOARD_STACK_LOW   ((uint32_t) (uintptr_t) __stack_low)
#define BOARD_BAD_ADDRESS 0x60000000u
static inline void board_init(void) { SYSCFG_DL_init(); }
static inline uint32_t board_reset_cause(void) { return (uint32_t) DL_SYSCTL_getResetCause(); }
static void board_putc(char c) { while (DL_UART_isTXFIFOFull(UART_0_INST)) { } DL_UART_transmitData(UART_0_INST, (uint8_t) c); }
static inline int board_getc(void) { return DL_UART_isRXFIFOEmpty(UART_0_INST) ? -1 : (int) (uint8_t) DL_UART_receiveData(UART_0_INST); }
static inline void board_flush(void) { while (!DL_UART_isTXFIFOEmpty(UART_0_INST) || DL_UART_isBusy(UART_0_INST)) { } }
#endif
