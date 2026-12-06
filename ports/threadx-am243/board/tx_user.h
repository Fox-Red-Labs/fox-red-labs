/* ThreadX build options for the LP-AM243 port (included through TX_INCLUDE_USER_DEFINE_FILE). */
#ifndef TX_USER_H
#define TX_USER_H

/* 1 ms tick (ThreadX's default is 10 ms) so that the sample's 2-tick and 10-tick sleeps are 2 ms and 10 ms. */
#define TX_TIMER_TICKS_PER_SECOND   1000UL

/* ThreadX's own stack checking: fills each stack at create and tracks the highest point reached. */
#define TX_ENABLE_STACK_CHECKING

#endif
