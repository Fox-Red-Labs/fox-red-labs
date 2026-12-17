/* Mac stand-ins for the board hooks: the same end line, output on stdout. */
#include <stdio.h>
#include "board.h"
void board_init(void) {}
void board_putc(int c) { putchar(c); }
void board_flush(void) { fflush(stdout); }
void board_end(int failures) { (void)failures; printf("#FRL END\n"); }
