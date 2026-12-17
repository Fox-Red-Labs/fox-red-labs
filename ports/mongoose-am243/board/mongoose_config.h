// Mongoose settings for the LP-AM243 (R5F core 0, FreeRTOS, the SDK's lwIP BSD sockets).
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <ctype.h>
#include <time.h>
#include <errno.h>
#include <limits.h>

#define MG_ARCH MG_ARCH_CUSTOM
#define MG_ENABLE_LWIP 1          // lwIP sockets (LWIP_SOCKET is 1 in the SDK's lwipopts.h under FreeRTOS)
#define MG_ENABLE_FREERTOS 1      // tick count for mg_millis(), heap through pvPortMalloc
#define MG_ENABLE_CUSTOM_RANDOM 1 // mg_random() is in frl_app.c (TRNG-free: PMU cycle counter mixed with the tick)
#define MG_ENABLE_LOG 0
#define MG_ENABLE_DIRLIST 0
#define MG_ENABLE_POSIX_FS 0
#define MG_ENABLE_FILE 0
#define MG_TLS MG_TLS_NONE
#define MG_IO_SIZE 1460
#define MG_DATA_SIZE 32
