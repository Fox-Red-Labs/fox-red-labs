/* VARIANT of f2800137_rtt.cmd for the switch measurement (build.sh LCMD=): the switch path runs from RAM instead of flash.
 * Link file for RT-Thread on the F2800137 (36 kB RAM = 18,432 words, 256 kB flash).
 * Flash: code, constants, RT-Thread's init-function tables and the shell's command table.
 * RAM: RAMLS0+RAMLS1 joined (16,376 words) hold .bss, .data and the kernel heap array; RAMM1 holds the boot stack (used until the scheduler starts). */
MEMORY
{
   BEGIN            : origin = 0x00080000, length = 0x00000002
   RAMM0            : origin = 0x00000128, length = 0x000002D8
   RAMM1            : origin = 0x00000400, length = 0x000003F8
   RAMLS01          : origin = 0x00008000, length = 0x00003FF8
   RESET            : origin = 0x003FFFC0, length = 0x00000002
   FLASH_LOW        : origin = 0x080002, length = 0x1FFE
   FLASH_MAIN       : origin = 0x082000, length = 0x1E000
}
SECTIONS
{
   codestart        : > BEGIN
   .text            : > FLASH_MAIN, ALIGN(8)
   .cinit           : > FLASH_LOW, ALIGN(8)
   .switch          : > FLASH_MAIN, ALIGN(8)
   .reset           : > RESET, TYPE = DSECT
   .stack           : > RAMM1
   .init_array      : > FLASH_LOW, ALIGN(8)
   .const           : > FLASH_MAIN, ALIGN(8)
   .bss             : > RAMLS01
   .bss:output      : > RAMLS01
   .data            : > RAMLS01
   .sysmem          : > RAMM0
   .bss:cio         : > RAMLS01
   FSymTab          : > FLASH_MAIN, ALIGN(4), LOAD_START(__fsymtab_start), LOAD_END(__fsymtab_end)
   /* RT-Thread runs its init functions by walking from one marker to the next, so the .rti_fn.* sections must sit in this exact order, back to back. */
   GROUP : > FLASH_MAIN, ALIGN(2)
   {
      .rti_fn.0 : {}
      .rti_fn.0.end : {}
      .rti_fn.1 : {}
      .rti_fn.1.end : {}
      .rti_fn.2 : {}
      .rti_fn.3 : {}
      .rti_fn.4 : {}
      .rti_fn.5 : {}
      .rti_fn.6 : {}
      .rti_fn.6.end : {}
   }
   .TI.ramfunc      : LOAD = FLASH_MAIN, RUN = RAMLS01, LOAD_START(RamfuncsLoadStart), LOAD_SIZE(RamfuncsLoadSize), LOAD_END(RamfuncsLoadEnd), RUN_START(RamfuncsRunStart), RUN_SIZE(RamfuncsRunSize), RUN_END(RamfuncsRunEnd), ALIGN(8)
   {
      *(.TI.ramfunc)
      *(.TI.ramfunc:*)
      /* the switch path: yield, scheduler, interrupt masking, context switch and the interrupt that runs it, and the compiler's prolog and epilog helpers */
      *k_scheduler_up.obj(.text:*)
      *k_scheduler_comm.obj(.text:*)
      *k_cpu_up.obj(.text:*)
      *k_thread.obj(.text:rt_thread_yield)
      *k_thread.obj(.text:rt_thread_self)
      *k_irq.obj(.text:rt_interrupt_get_nest)
      *k_kservice.obj(.text:__rt_ffs)
      *context.obj(.text)
      *app.obj(.text:yield_entry)
      rts2800_fpu32_eabi.lib<prolog28.asm.obj>(.text)
      rts2800_fpu32_eabi.lib<epilog28.asm.obj>(.text)
   }
}
