/* DSP bench, FLASH build: bench_flash.cmd with LS0 kept for the two FFT buffers.
   code, constants and init tables in main flash bank 0 (0x80000), data and a large stack in
   RAM. Device_init() (built with --define=_FLASH) copies .TI.ramfunc to RAM and runs
   Flash_initModule() with DEVICE_FLASH_WAITSTATES (2 at 120 MHz), prefetch and cache on.
   Nothing is placed outside main flash and RAM: no DCSM, OTP or boot-config addresses. */
MEMORY
{
   BEGIN     : origin = 0x00080000, length = 0x00000002
   RAMM0     : origin = 0x00000128, length = 0x000002D8
   RAMM1     : origin = 0x00000400, length = 0x000003F8
   RAMLS0    : origin = 0x00008000, length = 0x00002000
   RAMLS1    : origin = 0x0000A000, length = 0x00001FF8
   RESET     : origin = 0x003FFFC0, length = 0x00000002
   FLASH_BOOT  : origin = 0x080002, length = 0x1FFE      /* sectors 0-7 */
   FLASH_MAIN  : origin = 0x082000, length = 0x1DFF0     /* sectors 8-127, minus TI's 16-word errata reserve */
}
SECTIONS
{
   codestart    : > BEGIN
   .text        : >> FLASH_MAIN, ALIGN(8)
   .cinit       : > FLASH_BOOT, ALIGN(8)
   .switch      : > FLASH_BOOT, ALIGN(8)
   .init_array  : > FLASH_BOOT, ALIGN(8)
   .const       : >> FLASH_MAIN, ALIGN(8)
   .reset       : > RESET, TYPE = DSECT
   .stack       : > RAMM1
   fftbuf_a     : > RAMLS0, ALIGN(4096)
   fftbuf_b     : > RAMLS0
   .bss         : >> RAMLS1 | RAMM1
   .bss:output  : > RAMLS1
   .data        : >> RAMLS1
   .sysmem      : > RAMLS1
   .bss:cio     : > RAMLS1
   .TI.ramfunc  : LOAD = FLASH_BOOT, RUN = RAMM0,
                  LOAD_START(RamfuncsLoadStart), LOAD_SIZE(RamfuncsLoadSize), LOAD_END(RamfuncsLoadEnd),
                  RUN_START(RamfuncsRunStart), RUN_SIZE(RamfuncsRunSize), RUN_END(RamfuncsRunEnd), ALIGN(8)
}
