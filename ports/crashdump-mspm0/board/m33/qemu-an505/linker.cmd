/* SPDX-License-Identifier: BSD-3-Clause */
--stack_size=1024
--heap_size=0
MEMORY { CODE (RX): origin = 0x10000000, length = 0x10000
         CRASHRAM (RW): origin = 0x38000000, length = 0x400      /* below the stack on purpose: the handler must lift the stack limit to use it */
         SRAM (RWX): origin = 0x38000400, length = 0xFC00 }
SECTIONS {
  .intvecs : > 0x10000000
  .text : > CODE   .const : > CODE   .rodata : > CODE   .cinit : > CODE   .init_array : > CODE
  .TI.noinit : type = NOINIT > CRASHRAM
  .data : > SRAM   .bss : > SRAM
  .stack : > SRAM (HIGH), START(__stack_low), END(__stack_last)
}
__stack_top = __stack_low + 1024;
