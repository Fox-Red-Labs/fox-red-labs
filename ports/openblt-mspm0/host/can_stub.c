/* LibOpenBLT's CAN driver needs SocketCAN, which macOS does not have. This stub gives it a CAN interface that is never used (UART and USB transports only). */
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "candriver.h"
tCanInterface const * SocketCanGetInterface(void) { return NULL; }
