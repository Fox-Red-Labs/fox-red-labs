/* Unity configuration for the Mac build of the same suites (build_mac.sh). The Mac has 64-bit pointers and a 64-bit long, so
 * the 32-bit widths of the chip are forced, and Unity's output is comparable line for line. */
#ifndef UNITY_CONFIG_H
#define UNITY_CONFIG_H
#define UNITY_INT_WIDTH     32
#define UNITY_LONG_WIDTH    32
#define UNITY_POINTER_WIDTH 32
#define UNITY_SUPPORT_64
#define UNITY_INCLUDE_DOUBLE
#define UNITY_INCLUDE_PRINT_FORMATTED
#endif
