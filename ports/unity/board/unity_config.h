/* Unity configuration, shared by the board build and the Mac build so both print the same lines.
 * The rung of the size ladder comes from -D flags on the command line (build.sh); this file adds the
 * output hooks on the board and the integer widths on the Mac. */
#ifndef UNITY_CONFIG_H
#define UNITY_CONFIG_H

#ifdef FRL_SELFTEST
/* Unity's own self-tests print through their "spy" so they can hide the messages of failures they expect. They need
 * UNITY_OUTPUT_CHAR to be the plain name putcharSpy (self_assessment_utils.h tests for it) and count flushes. */
void putcharSpy(int c);
void flushSpy(void);
#define UNITY_OUTPUT_CHAR       putcharSpy
#define UNITY_OUTPUT_FLUSH      flushSpy
#endif

#ifdef FRL_BOARD
#include "board.h"
#ifndef FRL_SELFTEST
#define UNITY_OUTPUT_CHAR(c)    board_putc(c)
#endif
#define UNITY_OUTPUT_START()    board_start()
#define UNITY_OUTPUT_COMPLETE() board_done()
#ifdef UNITY_INCLUDE_EXEC_TIME
#define UNITY_CLOCK_MS()        (board_cycles() / 24000u)   /* the rung that adds per-test times */
#endif
#else
/* Mac: 64-bit pointers and long. Force the chip's 32-bit widths so values and pointer digits print the same. */
#define UNITY_INT_WIDTH     32
#define UNITY_LONG_WIDTH    32
#define UNITY_POINTER_WIDTH 32
#endif

#endif
