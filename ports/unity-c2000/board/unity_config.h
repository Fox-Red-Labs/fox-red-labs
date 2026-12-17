/* Unity v2.7.0 configuration for the LAUNCHXL-F2800137: TMS320F2800137 (C28x), cl2000 25.11.1.LTS, --abi=eabi, -ml (large memory model).
 * Build with -DUNITY_INCLUDE_CONFIG_H and this folder on the include path. Copy this file with board/board.h and board/board.c,
 * and apply patches/unity-c28x.patch to Unity's source (the 8-bit assertions need it).
 *
 * Every number is printed by board/report.c at the start of a run (the "#SIZE" lines of logs/run1-suite_check.txt):
 *   CHAR_BIT 16; sizeof counts 16-bit chars: int 1, long 2, long long 4, float 2, double 4, void * 2.
 */
#ifndef UNITY_CONFIG_H
#define UNITY_CONFIG_H

#include "board.h"
#define UNITY_OUTPUT_CHAR(c)    board_putc(c)      /* SCI-A, 115200 baud */
#define UNITY_OUTPUT_FLUSH()    board_flush()

/* int is 16 bits (UINT_MAX 0xFFFF), long 32 bits (ULONG_MAX 0xFFFFFFFF). Unity's own guess agrees; set anyway so a
 * change of compiler options cannot change what Unity assumes. */
#define UNITY_INT_WIDTH         16
#define UNITY_LONG_WIDTH        32
/* a data pointer is 32 bits wide (sizeof 2 chars); flash addresses print above 16 bits (0x86xxx). With 16 here, two
 * pointers that differ only above bit 15 compare equal (logs/rung-ptr-width-16-suite_check.txt). */
#define UNITY_POINTER_WIDTH     32
/* long long is 64 bits (sizeof 4 chars). Unity does not turn 64-bit support on by itself when long is 32 bits. */
#define UNITY_SUPPORT_64
/* double is 64 bits under --abi=eabi (sizeof 4 chars, DBL_MANT_DIG 53), so Unity's default double type is right; it would be
 * wrong under --abi=coffabi (see README). float is 32 bits and is on by default. */
#define UNITY_INCLUDE_DOUBLE
/* TEST_PRINTF; prints long arguments right (test_PASS_printf_long_and_char). */
#define UNITY_INCLUDE_PRINT_FORMATTED

#endif
