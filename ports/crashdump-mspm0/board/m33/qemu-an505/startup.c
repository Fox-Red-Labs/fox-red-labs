/* SPDX-License-Identifier: BSD-3-Clause */
#include <stdint.h>
extern char __stack_top[]; extern void _c_int00(void);
extern void HardFault_Handler(void), NMI_Handler(void);
static void hang(void) { for (;;) { } }
__attribute__((used, section(".intvecs"))) static void (*const vectors[16])(void) = {
    (void (*)(void)) __stack_top, _c_int00, NMI_Handler, HardFault_Handler, hang, hang, hang, hang, 0, 0, 0, hang, hang, 0, hang, hang};
