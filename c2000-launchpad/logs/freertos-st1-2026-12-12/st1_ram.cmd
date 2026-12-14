/* RAM link file for the ST1 test on the F2800137: everything in RAM, nothing in flash. portasm.obj's code sits in its own section so the test knows its address range. */
MEMORY
{
   BEGIN            : origin = 0x00000000, length = 0x00000002
   RAMM0            : origin = 0x00000128, length = 0x000002D8
   RAMM1            : origin = 0x00000400, length = 0x000003F8
   RAMLS01          : origin = 0x00008000, length = 0x00003FF8
   RESET            : origin = 0x003FFFC0, length = 0x00000002
}
SECTIONS
{
   codestart        : > BEGIN
   .portasm         : { portasm.obj(.text) } > RAMLS01, RUN_START(portasm_start), RUN_END(portasm_end)
   .text            : > RAMLS01
   .TI.ramfunc      : > RAMLS01
   .cinit           : > RAMLS01
   .switch          : > RAMLS01
   .reset           : > RESET, TYPE = DSECT
   .stack           : > RAMM1
   .init_array      : > RAMM0
   .const           : > RAMLS01
   .bss             : > RAMLS01
   .bss:output      : > RAMLS01
   .data            : > RAMLS01
   .sysmem          : > RAMM0
   .bss:cio         : > RAMM0
}
