/* The Mac build of board/test_core.c: the same checks with the stock nanopb source, output to stdout. */
#include <stdio.h>
#include "test_core.h"
unsigned long (*plat_cycles)(void) = 0;
void plat_putc(int c) { putchar(c); }
int main(void) { test_main(); return 0; }
