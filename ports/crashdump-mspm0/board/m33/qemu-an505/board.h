/* SPDX-License-Identifier: BSD-3-Clause */
/* QEMU machine mps2-an505 (Cortex-M33 with FPU), secure state, program in SSRAM1, data in SSRAM2. */
#ifndef BOARD_H
#define BOARD_H
#include <stdint.h>
extern char __stack_low[], __stack_top[];
extern struct crashdump_state_s crashdump_state;
#define BOARD_RAM_LOW     0x38000000u
#define BOARD_RAM_HIGH    0x38010000u
#define BOARD_STACK_LOW   ((uint32_t) (uintptr_t) __stack_low)
#define BOARD_BAD_ADDRESS 0x60000000u
#define UART(o) (*(volatile uint32_t *) (0x50200000u + (o)))      /* CMSDK UART0, secure alias */
static inline void board_init(void) { UART(0x10) = 16; UART(8) = 3; *(volatile uint32_t *) 0xE000ED88u |= 0xFu << 20; __asm volatile("dsb\nisb"); }
static inline uint32_t board_reset_cause(void) { return 0; }
static void board_putc(char c) { while (UART(4) & 1u) { } UART(0) = (uint32_t) c; }
static inline int board_getc(void) { return (UART(4) & 2u) ? (int) (UART(0) & 0xFFu) : -1; }
static inline void board_flush(void) { while (UART(4) & 1u) { } }
#endif
