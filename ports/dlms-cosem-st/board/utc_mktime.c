/* __mktime64() (what TI libc's mktime() calls) as UTC. The stack converts clock values through mktime(); TI's libc applies its default time zone (US Central, with the daylight flag the stack sets),
   which moved every clock write by 5 hours on the LP-MSPM0G5187. A meter keeps UTC, so this strong definition replaces the library's. */
#include <time.h>
#include <stdint.h>
static int64_t dfc(int64_t y, unsigned m, unsigned d) {      /* days since 1970-01-01 of a civil date (Howard Hinnant's algorithm) */
  y -= m <= 2; int64_t era = (y >= 0 ? y : y - 399) / 400; unsigned yoe = (unsigned)(y - era * 400);
  unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1; unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (int64_t)doe - 719468;
}
static void cfd(int64_t z, int *y, unsigned *m, unsigned *d) {
  z += 719468; int64_t era = (z >= 0 ? z : z - 146096) / 146097; unsigned doe = (unsigned)(z - era * 146097);
  unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365; int64_t yy = (int64_t)yoe + era * 400;
  unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100); unsigned mp = (5 * doy + 2) / 153;
  *d = doy - (153 * mp + 2) / 5 + 1; *m = mp < 10 ? mp + 3 : mp - 9; *y = (int)(yy + (*m <= 2));
}
__time64_t __mktime64(struct tm *t) {
  int64_t y = (int64_t)t->tm_year + 1900 + (t->tm_mon >= 0 ? t->tm_mon / 12 : -((11 - t->tm_mon) / 12)); int mon = t->tm_mon % 12; if (mon < 0) mon += 12;
  int64_t days = dfc(y, (unsigned)mon + 1u, 1u) + (t->tm_mday - 1);
  int64_t s = days * 86400 + (int64_t)t->tm_hour * 3600 + (int64_t)t->tm_min * 60 + t->tm_sec;
  days = s >= 0 ? s / 86400 : -((86399 - s) / 86400); int64_t rem = s - days * 86400;
  int yy; unsigned m, d; cfd(days, &yy, &m, &d);
  t->tm_year = yy - 1900; t->tm_mon = (int)m - 1; t->tm_mday = (int)d; t->tm_hour = (int)(rem / 3600); t->tm_min = (int)(rem % 3600 / 60); t->tm_sec = (int)(rem % 60);
  t->tm_wday = (int)(((days % 7) + 11) % 7); t->tm_yday = (int)(days - dfc(yy, 1u, 1u)); t->tm_isdst = 0;
  return (__time64_t)s;
}
