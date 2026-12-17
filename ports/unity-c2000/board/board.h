/* Board layer for Unity on the LAUNCHXL-F2800137. Only plain types cross this header. */
#ifndef BOARD_H
#define BOARD_H
void board_init(void);          /* 120 MHz clock, SCI-A 115200 8N1 on GPIO28/29 */
void board_putc(int c);         /* one character to SCI-A, waits for FIFO space */
void board_flush(void);         /* waits until the last character has left the shift register */
void board_report(void);        /* prints the "#SIZE" lines (board/report.c; shared with the Mac build) */
void board_end(int failures);   /* prints "#FRL END", then idles */
#endif
