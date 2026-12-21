/* C library pieces that Arduino libraries call and TI's libc does not provide, plus the flash-string helpers that
   ArduinoCore-API's <avr/pgmspace.h> leaves out. All written for this core (core_libc.cpp); none is copied from another
   core's source. <time.h> is not included here, as on AVR, because it declares clock() and a sketch may own a variable
   of that name (LiquidCrystal I2C's CustomChars does); gmtime_r and localtime_r come with <time.h> (the core's time.h). The names and meanings match what ArduinoCore-AVR, arduino-pico and the ESP cores offer:
     strlcpy, strlcat       BSD size-bounded copy and append, return the length they tried to make
     strtok_r, strsep       POSIX re-entrant tokenizers
     usleep, sleep          <unistd.h>: the delay calls, on delay() and delayMicroseconds()
     gettimeofday, settimeofday, time, clock
                            wall-clock time kept as an offset from micros(); it starts at 0 (1970-01-01) at power-on
                            and is only as right as the last settimeofday() call. There is no battery-backed clock.
                            time() is TI's inline over __time64(), which TI's libc leaves to the system; clock() counts
                            microseconds since start-up (CLOCKS_PER_SEC is 1,000,000).
     vsnprintf_P, snprintf_P, printf_P ... and FPSTR   flash is ordinary memory on this chip, so these are the plain calls */
#ifndef CORE_LIBC_H
#define CORE_LIBC_H
#include <stddef.h>
#include <stdarg.h>
#include <stdio.h>
#include <sys/_timeval.h>
#ifdef __cplusplus
extern "C" {
#endif
size_t strlcpy(char *dst, const char *src, size_t size);
size_t strlcat(char *dst, const char *src, size_t size);
/* in TI's libc, declared only in <strings.h>, which does not compile as C++ (its index() and rindex() fail with libc++); AVR and
   newlib cores reach them through <string.h> */
int strcasecmp(const char *a, const char *b);
int strncasecmp(const char *a, const char *b, size_t n);
char *strtok_r(char *s, const char *delim, char **save);

char *strsep(char **stringp, const char *delim);
int usleep(unsigned long us);
unsigned int sleep(unsigned int seconds);
struct timezone { int tz_minuteswest; int tz_dsttime; };   /* accepted and ignored: this is how every libc treats it */
int gettimeofday(struct timeval *tv, void *tz);
int settimeofday(const struct timeval *tv, const struct timezone *tz);
#ifdef __cplusplus
}
#endif
#ifndef vsnprintf_P
#define vsnprintf_P(s, n, f, ap) vsnprintf((s), (n), (f), (ap))
#endif
#ifndef vsprintf_P
#define vsprintf_P(s, f, ap) vsprintf((s), (f), (ap))
#endif
#ifndef printf_P
#define printf_P(...) printf(__VA_ARGS__)
#endif
#ifndef FPSTR
#define FPSTR(p) (reinterpret_cast<const __FlashStringHelper *>(p))
#endif
#endif
