/* <sys/time.h>: TI's libc has <sys/_timeval.h> but no <sys/time.h>. struct timeval, struct timezone, gettimeofday and
   settimeofday (core_libc.cpp, a clock kept from micros()) and the BSD timer macros. */
#ifndef CORE_SYS_TIME_H
#define CORE_SYS_TIME_H
#include <time.h>
#include <sys/_timeval.h>
#include "core_libc.h"
#define timerclear(tvp)   ((tvp)->tv_sec = (tvp)->tv_usec = 0)
#define timerisset(tvp)   ((tvp)->tv_sec || (tvp)->tv_usec)
#define timercmp(a, b, CMP) (((a)->tv_sec == (b)->tv_sec) ? ((a)->tv_usec CMP (b)->tv_usec) : ((a)->tv_sec CMP (b)->tv_sec))
#define timeradd(a, b, res) do { (res)->tv_sec = (a)->tv_sec + (b)->tv_sec; (res)->tv_usec = (a)->tv_usec + (b)->tv_usec; \
    if ((res)->tv_usec >= 1000000) { (res)->tv_sec++; (res)->tv_usec -= 1000000; } } while (0)
#define timersub(a, b, res) do { (res)->tv_sec = (a)->tv_sec - (b)->tv_sec; (res)->tv_usec = (a)->tv_usec - (b)->tv_usec; \
    if ((res)->tv_usec < 0) { (res)->tv_sec--; (res)->tv_usec += 1000000; } } while (0)
#endif
