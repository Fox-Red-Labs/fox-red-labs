/* Bootloader link map: the first 16 kB of bank 0, RAM_S without the last 256 bytes (the hand-over words). No NONMAIN section: nothing here can write it. */
-uinterruptVectors
--stack_size=0x800
--heap_size=0x0
MEMORY
{
    BLFLASH  : ORIGIN = 0x00000000 , LENGTH = 0x4000
    RAM_C    : ORIGIN = 0x00C18000 , LENGTH = 0x8000
    RAM_S    : ORIGIN = 0x20000000 , LENGTH = 0x17F00
}
SECTIONS
{
    .intvecs : > 0, RUN_START(__INT_VECS_START)
    .text    : > BLFLASH, palign(8)
    .cinit   : > BLFLASH, palign(8)
    .rodata  : > BLFLASH, palign(8)
    .binit   : > BLFLASH, palign(8)
    .TI.ramfunc : load = BLFLASH, palign(8), run = RAM_C, table(BINIT)
    .data    : > RAM_S
    .bss     : > RAM_S
    .sysmem  : > RAM_S
    .stack   : > RAM_S
    .vtable  : > RAM_S
}
