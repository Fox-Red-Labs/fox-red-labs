/* DSP bench, RAM build. LS0 (8,192 words, 4,096-word aligned) holds the two 2,048-float FFT
   buffers; everything else in LS1 and M0/M1. */
MEMORY
{
   BEGIN     : origin = 0x00000000, length = 0x00000002
   RAMM0     : origin = 0x00000128, length = 0x000002D8
   RAMM1     : origin = 0x00000400, length = 0x000003F8
   RAMLS0    : origin = 0x00008000, length = 0x00002000
   RAMLS1    : origin = 0x0000A000, length = 0x00001FF8
   RESET     : origin = 0x003FFFC0, length = 0x00000002
}
SECTIONS
{
   codestart    : > BEGIN
   fftbuf_a     : > RAMLS0, ALIGN(4096)
   fftbuf_b     : > RAMLS0
   .TI.ramfunc  : > RAMM0
   .text        : >> RAMLS1 | RAMM0 | RAMM1
   .cinit       : > RAMM1
   .switch      : > RAMM1
   .reset       : > RESET, TYPE = DSECT
   .stack       : > RAMM1
   .bss         : >> RAMLS1 | RAMM0 | RAMM1
   .init_array  : > RAMM1
   .const       : >> RAMLS1 | RAMM0 | RAMM1
   .data        : >> RAMLS1 | RAMM1
   .sysmem      : > RAMLS1
}
