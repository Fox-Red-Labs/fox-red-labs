/* Bootloader helpers for ST-style code on MSPM0 (included by stm32_hal_mspm0.h).
   fr_jump_to_app: ST's custom-bootloader pattern, "check the application's first two vector words, set VTOR and the stack pointer, call the reset handler".
   fr_jump_to_bsl: ST's "jump to system memory" habit (AN2606, the ROM bootloader at 0x1FFF0000) on TI's ROM bootloader (BSL): the chip resets into the BSL. */
#ifndef FR_HAL_BOOT_H
#define FR_HAL_BOOT_H
#include <stdint.h>
/* Returns 0 only when the image at addr is not valid (initial stack pointer outside SRAM, reset vector outside flash or not a Thumb address); it does not return otherwise. */
int fr_app_valid(uint32_t addr);
void fr_jump_to_app(uint32_t addr);
/* The SDK's software-invoke sequence (bsl_software_invoke_app_demo_uart): clear SRAM, then reset with level BOOTLOADERENTRY. Run on the G3519 and G3507, and on the
   L2228 and G5187 with the same code in tools/bsl/bench/app_bsl_jump.c (3 of 3 each, 2026-12-12). */
#if defined(__MSPM0G3519__) || defined(__MSPM0G3507__) || defined(__MSPM0L2228__) || defined(__MSPM0G5187__)
void fr_jump_to_bsl(void) __attribute__((noreturn));
#define FR_HAS_BSL_JUMP 1
#endif
#endif
