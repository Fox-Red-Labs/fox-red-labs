/* Shim: cl2000 has no <sys/errno.h>; its <errno.h> lacks some codes RT-Thread's kerrno.h names (added below, newlib values). */
#ifndef FRL_SYS_ERRNO_H
#define FRL_SYS_ERRNO_H
#include <errno.h>
#ifndef ENODATA
#define ENODATA 61
#endif
#endif
