/* strlcpy, strlcat, gettimeofday, settimeofday, time and clock for the Arduino core: see core_libc.h. Written for this core. */
#include "Arduino.h"
#include <string.h>
#include <time.h>

extern "C" size_t strlcpy(char *dst, const char *src, size_t size)
{
  size_t n = strlen(src);
  if (size) {
    size_t c = n < size - 1 ? n : size - 1;
    memcpy(dst, src, c);
    dst[c] = 0;
  }
  return n;
}
extern "C" size_t strlcat(char *dst, const char *src, size_t size)
{
  size_t d = strnlen(dst, size);                 /* length of dst, or size if it has no terminator */
  size_t n = strlen(src);
  if (d == size) return size + n;                /* dst is not a string within size bytes: append nothing */
  size_t c = n < size - d - 1 ? n : size - d - 1;
  memcpy(dst + d, src, c);
  dst[d + c] = 0;
  return d + n;
}

extern "C" char *strtok_r(char *s, const char *delim, char **save)
{
  if (!s) s = *save;
  if (!s) return 0;
  s += strspn(s, delim);                 /* skip leading delimiters */
  if (!*s) { *save = 0; return 0; }
  char *end = s + strcspn(s, delim);
  if (*end) { *end = 0; *save = end + 1; } else *save = 0;
  return s;
}
extern "C" char *strsep(char **stringp, const char *delim)
{
  char *s = *stringp;
  if (!s) return 0;
  char *end = s + strcspn(s, delim);
  if (*end) { *end = 0; *stringp = end + 1; } else *stringp = 0;
  return s;
}
extern "C" int usleep(unsigned long us) { delay(us / 1000); delayMicroseconds((unsigned int)(us % 1000)); return 0; }
extern "C" unsigned int sleep(unsigned int seconds) { delay(seconds * 1000UL); return 0; }

/* Wall clock: seconds and microseconds at micros() == 0, moved by settimeofday(). micros() wraps every 71.6 minutes, so
   the wraps are counted each time the clock is read; a sketch has to read it at least that often. */
static int64_t epoch_us_at_zero = 0;             /* wall-clock microseconds minus the extended micros() count */
static uint32_t last_micros = 0;
static uint64_t micros_hi = 0;                   /* wrap count << 32 */
static int64_t now_us(void)
{
  uint32_t primask;
  __asm volatile("mrs %0, primask\n cpsid i" : "=r"(primask) :: "memory");
  uint32_t m = (uint32_t)micros();
  if (m < last_micros) micros_hi += 1ULL << 32;
  last_micros = m;
  int64_t t = (int64_t)(micros_hi + m) + epoch_us_at_zero;
  if (!primask) __asm volatile("cpsie i" ::: "memory");
  return t;
}
extern "C" int gettimeofday(struct timeval *tv, void *)
{
  if (!tv) return 0;
  int64_t t = now_us();
  tv->tv_sec = (time_t)(t / 1000000);
  tv->tv_usec = (suseconds_t)(t % 1000000);
  return 0;
}
extern "C" int settimeofday(const struct timeval *tv, const struct timezone *)
{
  if (!tv) return 0;
  int64_t want = (int64_t)tv->tv_sec * 1000000 + tv->tv_usec;
  int64_t cur = now_us();
  epoch_us_at_zero += want - cur;
  return 0;
}
/* TI's <time.h> turns time() into __time64() (the build defines __TI_TIME_USES_64) and leaves __time64, __time32 and
   clock() to the system; with nothing behind them a call to time() fails at link time. */
extern "C" __time64_t __time64(__time64_t *t)
{
  __time64_t s = (__time64_t)(now_us() / 1000000);
  if (t) *t = s;
  return s;
}
extern "C" __time32_t __time32(__time32_t *t)
{
  __time32_t s = (__time32_t)(now_us() / 1000000);
  if (t) *t = s;
  return s;
}
/* clock(): microseconds since start-up, CLOCKS_PER_SEC = 1,000,000 (a 32-bit count, so it wraps every 71.6 minutes) */
extern "C" const int __aeabi_CLOCKS_PER_SEC = 1000000;
extern "C" clock_t clock(void) { return (clock_t)micros(); }

extern "C" struct tm *gmtime_r(const time_t *t, struct tm *out)
{
    struct tm *p = gmtime(t);
    if (!p || !out) return nullptr;
    *out = *p;
    return out;
}

extern "C" struct tm *localtime_r(const time_t *t, struct tm *out)
{
    struct tm *p = localtime(t);
    if (!p || !out) return nullptr;
    *out = *p;
    return out;
}
