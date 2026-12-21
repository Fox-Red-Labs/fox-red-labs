/* <time.h>: TI's header plus gmtime_r and localtime_r, which TI's libc lacks (core_libc.cpp). Arduino.h does not include this,
   so a sketch may have its own variable called clock. */
#ifndef CORE_TIME_H
#define CORE_TIME_H
#include_next <time.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Re-entrant calendar conversion. The libc has only the static-buffer forms; these copy the result into the caller's struct.
   There is no time zone database, so local time is the libc's localtime (UTC unless the sketch sets a zone itself). */
struct tm *gmtime_r(const time_t *t, struct tm *out);
struct tm *localtime_r(const time_t *t, struct tm *out);
#ifdef __cplusplus
}
#endif
#endif
