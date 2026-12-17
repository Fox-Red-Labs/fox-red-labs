/* Link file for littlefs on the F2800137 (36 kB RAM = 18,432 words, 256 kB flash).
 * Flash: code, constants, initialised-data images. RAM (RAMLS0+RAMLS1, 16,376 words): RAMLS_A holds .bss, .data and the stack;
 * RAMLS_B holds the RAM block device (.diskbuf). They are two areas with a gap, so the ELF has two RAM segments:
 * tools/preflight_image.py reads C28x ELF segment sizes (bytes) as words, and one RAM segment above 16 kB is refused although it fits. */
MEMORY
{
   BEGIN            : origin = 0x00080000, length = 0x00000002
   RAMM0            : origin = 0x00000128, length = 0x000002D8
   RAMM1            : origin = 0x00000400, length = 0x000003F8
   RAMLS_B          : origin = 0x00008000, length = 0x00001F00
   RAMLS_A          : origin = 0x00009F00, length = 0x000020F8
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
   .diskbuf         : > RAMLS_B
   .stack           : > RAMLS_A
   .init_array      : > FLASH_LOW, ALIGN(8)
   .const           : > FLASH_MAIN, ALIGN(8)
   .bss             : > RAMLS_A
   .bss:output      : > RAMLS_A
   .data            : > RAMLS_A
   .sysmem          : > RAMM0
   .bss:cio         : > RAMLS_A
   .TI.ramfunc      : LOAD = FLASH_MAIN, RUN = RAMLS_A, LOAD_START(RamfuncsLoadStart), LOAD_SIZE(RamfuncsLoadSize), LOAD_END(RamfuncsLoadEnd), RUN_START(RamfuncsRunStart), RUN_SIZE(RamfuncsRunSize), RUN_END(RamfuncsRunEnd), ALIGN(8)
}
