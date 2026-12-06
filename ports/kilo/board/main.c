/* Kilo on the LP-MSPM0L2228: starts the editor on the one RAM file, "notes.txt". When Kilo exits (Ctrl-Q) the heap is emptied and it starts
   again, so a person at a terminal can quit and come back to the saved file. */
#include <stdint.h>
#include <string.h>
#include "board.h"
#include "frl_heap.h"
#include "kilo_port.h"

int main(void)
{
    static char *argv[] = { "kilo", "notes.txt", 0 };
    board_init();
    board_stack_paint();
    setjmp(gRestart);
    frl_heap_reset();
    kilo_mark_start();
    gLoadTruncated = 0;
    kilo_main(2, argv);
    for (;;) { }
}
