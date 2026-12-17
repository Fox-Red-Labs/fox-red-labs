// Platform hooks and the entry point shared by the chip image and the Mac reference.
#ifndef LD_TEST_H
#define LD_TEST_H
#include <stdint.h>
uint32_t ld_cycles(void);          // chip: the core's cycle counter; Mac: 0
void ld_puts(const char* s);       // chip: UART; Mac: stdout
void ld_run_all(void);             // runs every block once and prints the R, D, P and B lines
#endif
