/* libcanard checks shared by the Mac build and the LP-AM13E230 image.
 * The checks drive libcanard through a frame link supplied by the platform:
 *   Mac:   host/host_main.c keeps one frame in a variable (the link is software).
 *   Board: board/main.c sends each frame through the chip's CAN FD block (MCAN0) in internal loopback and reads it back from the receive FIFO.
 * Frames carry 29-bit identifiers and 0 to 64 data octets; one octet per unsigned char. fd = 1 sends CAN FD format with bit-rate switching. */
#ifndef TEST_CORE_H
#define TEST_CORE_H
#include <stdint.h>

void plat_putc(int c);                                   /* console, one character */
int  link_tx(uint32_t id, const unsigned char* d, unsigned len, int fd); /* 1: frame taken; 0: busy (the previous frame has not come back yet) */
int  link_rx(uint32_t* id, unsigned char* d, unsigned* len, unsigned* dlc, int* fdf, int* brs);  /* 1: a frame was read back from the link */
void link_wait(void);                                    /* wait until every frame sent has come back (board: bounded wait) */
unsigned long link_sent(void);                           /* frames given to the link */
unsigned long link_rcvd(void);                           /* frames read back from the link */
unsigned long link_lost(void);                           /* frames that never came back */
extern unsigned long (*plat_cycles)(void);               /* free-running counter of 24 bits (CPU clock), or NULL on the Mac */
extern void (*plat_info)(void);                          /* prints the platform's INFO lines, or NULL */

int test_main(void);                                     /* runs every check; returns the number that failed */
#endif
