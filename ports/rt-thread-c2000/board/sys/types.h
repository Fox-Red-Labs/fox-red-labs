/* Shim: cl2000 has no <sys/types.h>. RT-Thread's rttypes.h wants ssize_t. */
#ifndef FRL_SYS_TYPES_H
#define FRL_SYS_TYPES_H
#include <stddef.h>
typedef long ssize_t;
#endif
