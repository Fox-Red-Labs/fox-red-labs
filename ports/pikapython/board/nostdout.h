/* Force-included when PikaPlatform.c is built for the bytecode image: the file only passes stdout to pika_platform_fflush, which the board
 * layer defines and ignores, so a null stdout keeps the C library's stdio table (240 bytes of RAM) out of the image. */
#include <stdio.h>
#undef stdout
#define stdout ((FILE *)0)
