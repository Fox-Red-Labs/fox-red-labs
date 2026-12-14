/* Bootloader helpers: see stm32_hal_boot.h. */
#include "stm32_hal_mspm0.h"
#include <stddef.h>

/* FR_SRAM_BASE, FR_SRAM_END, FR_FLASH_PHYS_BASE and FR_FLASH_CHIP_END are the physical memories of the target (stm32_hal_mspm0.h). */
int fr_app_valid(uint32_t addr) {
  if ((addr & 0x7Fu) != 0u || addr < FR_FLASH_PHYS_BASE || addr > FR_FLASH_CHIP_END - 8u) return 0;   /* the vector table itself must be readable flash, and VTOR-aligned, before any word is read */
  uint32_t sp = *(volatile uint32_t *)addr, pc = *(volatile uint32_t *)(addr + 4u);
  return sp >= FR_SRAM_BASE + 0x100u && sp <= FR_SRAM_END && (sp & 3u) == 0u && (pc & 1u) && pc > addr && pc < FR_FLASH_CHIP_END;
}

void fr_jump_to_app(uint32_t addr) {
  if (!fr_app_valid(addr)) return;
  uint32_t sp = *(volatile uint32_t *)addr, pc = *(volatile uint32_t *)(addr + 4u);
  __disable_irq();
  SysTick->CTRL = 0;                                   /* the application starts its own tick */
  NVIC->ICER[0] = 0xFFFFFFFFu; NVIC->ICPR[0] = 0xFFFFFFFFu;
  SCB->VTOR = addr;                                    /* the application's interrupt vectors */
  __DSB(); __ISB();
  __set_MSP(sp);
  __enable_irq();                                      /* PRIMASK survives the jump: left set, the application's SysTick and every other interrupt would never run (measured: tick frozen at 0) */
  ((void (*)(void))pc)();
  for (;;) { }
}

#ifdef FR_HAS_BSL_JUMP
/* Reset into TI's ROM bootloader. The bootcode looks at the reset level: BOOTLOADERENTRY makes it start the BSL (when the device's boot configuration has the BSL enabled).
   SDK 2.11.00.07's software-invoke example for this board first clears SRAM, because the ROM bootloader expects it empty (its errata item BSL_ERR_01); the clear runs
   without a stack, so the whole function is assembly. The size comes from the factory SRAMFLASH register (SRAM_SZ, kB); the ECC copy of SRAM at 0x20300000 is cleared too. */
#define FR_RESETLEVEL_ADDR (SYSCTL_BASE + SYSCTL_SOCLOCK_OFS + offsetof(SYSCTL_SOCLOCK_Regs, RESETLEVEL))
#define FR_RESETCMD_ADDR   (SYSCTL_BASE + SYSCTL_SOCLOCK_OFS + offsetof(SYSCTL_SOCLOCK_Regs, RESETCMD))
__attribute__((naked, noreturn)) void fr_jump_to_bsl(void) {
  __asm volatile(
    "cpsid i\n"
    "ldr r4, =0x41C40018\n"
    "ldr r4, [r4]\n"
    "ldr r1, =0x03FF0000\n"
    "ands r4, r1\n"
    "lsrs r4, r4, #6\n"
    "movs r3, #0\n"
    "ldr r1, =0x20300000\n"
    "adds r2, r4, r1\n"
    "1: str r3, [r1]\n"
    "adds r1, r1, #4\n"
    "cmp r1, r2\n"
    "blo 1b\n"
    "ldr r1, =0x20200000\n"
    "adds r2, r4, r1\n"
    "2: str r3, [r1]\n"
    "adds r1, r1, #4\n"
    "cmp r1, r2\n"
    "blo 2b\n"
    "ldr r0, =%c0\n"
    "ldr r1, =%c1\n"
    "str r1, [r0]\n"
    "ldr r0, =%c2\n"
    "ldr r1, =%c3\n"
    "str r1, [r0]\n"
    "3: b 3b\n"
    :: "i"(FR_RESETLEVEL_ADDR), "i"(SYSCTL_RESETLEVEL_LEVEL_BOOTLOADERENTRY), "i"(FR_RESETCMD_ADDR),
       "i"(SYSCTL_RESETCMD_KEY_VALUE | SYSCTL_RESETCMD_GO_TRUE));
}
#endif
