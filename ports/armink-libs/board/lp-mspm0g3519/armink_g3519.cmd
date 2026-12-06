/* Linker script for the armink libraries on the LP-MSPM0G3519: a copy of TI's mspm0g3519.cmd (SDK 2.11.00.07) with a 3 kB stack, the letter-shell command section,
 * a section the start-up code leaves alone (.noinit) and the four symbols CmBacktrace reads. */
-uinterruptVectors
--stack_size=3072

/*
 * Note: SRAM on this device is continuous memory but partitioned in the 
 * linker into two separate sections. This is to account for the upper 64kB
 * of SRAM being wiped out upon the device entering any low-power mode 
 * stronger than SLEEP. Thus, it is up to the end-user to enable SRAM_BANK1 for
 * applications where the memory is considered lost outside of RUN and SLEEP Modes.
 */

MEMORY
{
    FLASH           (RX)  : origin = 0x00000000, length = 0x00080000
    SRAM_BANK0      (RWX) : origin = 0x20200000, length = 0x00010000
    SRAM_BANK1      (RWX) : origin = 0x20210000, length = 0x00010000
    BCR_CONFIG      (R)   : origin = 0x41C00000, length = 0x000000FF
    BSL_CONFIG      (R)   : origin = 0x41C00100, length = 0x00000080
    DATA            (R)   : origin = 0x41D00000, length = 0x00004000

}

SECTIONS
{
    .intvecs:   > 0x00000000
    .text   : palign(8) {} > FLASH
    /* letter-shell keeps its command table in this section; the two symbols are what shell.c reads (GNU branch). */
    shellCommand    : { . = align(4); _shell_command_start = .; *(shellCommand) _shell_command_end = .; } > FLASH
    .const  : palign(8) {} > FLASH
    .cinit  : palign(8) {} > FLASH
    .pinit  : palign(8) {} > FLASH
    .rodata : palign(8) {} > FLASH
    .ARM.exidx    : palign(8) {} > FLASH
    .init_array   : palign(8) {} > FLASH
    .binit        : palign(8) {} > FLASH
    .TI.ramfunc   : load = FLASH, palign(8), run=SRAM_BANK0, table(BINIT)

    .vtable :   > SRAM_BANK0
    .args   :   > SRAM_BANK0
    .data   :   > SRAM_BANK0
    .bss    :   > SRAM_BANK0
    .sysmem :   > SRAM_BANK0
    .TrimTable :  > SRAM_BANK0
    .noinit :   > SRAM_BANK0, type = NOINIT
    .stack  :   > SRAM_BANK0 (HIGH)

    .BCRConfig  : {} > BCR_CONFIG
    .BSLConfig  : {} > BSL_CONFIG
    .DataBank   : {} > DATA
}

/* CmBacktrace reads these four symbols (GNU branch of cmb_def.h): the whole main stack and the code range. */
_sstack = __STACK_END - __STACK_SIZE;
_estack = __STACK_END;
_stext  = 0x0;
_etext  = 0x80000;
