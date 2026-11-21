/* itoa, ltoa, utoa, ultoa: the ArduinoCore-API asks the core for these (TI's libc has none). */
#include <stdlib.h>
static char *u_conv(unsigned long v, char *s, int radix, bool neg)
{
  char tmp[34]; int i = 0;
  if (radix < 2 || radix > 36) radix = 10;
  do { int d = v % radix; tmp[i++] = d < 10 ? '0' + d : 'a' + d - 10; v /= radix; } while (v);
  int j = 0;
  if (neg) s[j++] = '-';
  while (i) s[j++] = tmp[--i];
  s[j] = 0;
  return s;
}
extern "C" char *ltoa(long v, char *s, int radix) { return (v < 0 && radix == 10) ? u_conv(-(unsigned long)v, s, radix, true) : u_conv((unsigned long)v, s, radix, false); }
extern "C" char *itoa(int v, char *s, int radix) { return ltoa(v, s, radix); }
extern "C" char *ultoa(unsigned long v, char *s, int radix) { return u_conv(v, s, radix, false); }
extern "C" char *utoa(unsigned v, char *s, int radix) { return u_conv(v, s, radix, false); }
