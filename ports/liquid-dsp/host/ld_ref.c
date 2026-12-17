// Mac reference: the same ld_test.c, cycles read as 0, lines to stdout.
#include <stdio.h>
#include "ld_test.h"
uint32_t ld_cycles(void) { return 0; }
void ld_puts(const char* s) { fputs(s, stdout); }
int main(void) { ld_run_all(); return 0; }
