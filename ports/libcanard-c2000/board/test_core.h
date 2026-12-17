/* libcanard checks shared by the Mac build and the LAUNCHXL-F2800137 image.
 * The checks drive libcanard through a frame link supplied by the platform:
 *   Mac:   host/host_main.c keeps one frame in a variable (the link is software).
 *   Board: board/main.c sends each frame through the DCAN classic CAN controller in internal loopback and reads it back from a receive mailbox.
 * Frames are classic CAN, extended 29-bit identifiers, 0 to 8 data octets; one octet per unsigned char (16 bits wide on the C28x). */
#ifndef TEST_CORE_H
#define TEST_CORE_H
#include <stdint.h>

void plat_putc(int c);                                   /* console, one character */
int  link_tx(uint32_t id, const unsigned char* d, unsigned len); /* 1: frame taken; 0: busy (the previous frame has not come back yet) */
int  link_rx(uint32_t* id, unsigned char* d, unsigned* len);     /* 1: a frame was read back from the link */
void link_wait(void);                                    /* wait until every frame sent has come back (board: bounded wait) */
unsigned long link_sent(void);                           /* frames given to the link */
unsigned long link_rcvd(void);                           /* frames read back from the link */
unsigned long link_lost(void);                           /* frames that never came back */
extern unsigned long (*plat_cycles)(void);               /* free-running 120 MHz counter, or NULL on the Mac */
extern void (*plat_info)(void);                          /* prints the platform's INFO lines, or NULL */

int test_main(void);                                     /* runs every check; returns the number that failed */
#endif
