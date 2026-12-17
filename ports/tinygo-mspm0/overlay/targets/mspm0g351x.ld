
MEMORY
{
    /* 512 kB of flash at 0x0. The first 0x0 to 0x200 bytes are the vector table and boot configuration is elsewhere (NONMAIN). */
    FLASH_TEXT (rx) : ORIGIN = 0x00000000, LENGTH = 0x00080000
    /* Two 64 kB SRAM banks, contiguous from 0x20200000 */
    RAM (xrw)       : ORIGIN = 0x20200000, LENGTH = 0x00020000
}

_stack_size = 4K;

INCLUDE "targets/arm.ld"
