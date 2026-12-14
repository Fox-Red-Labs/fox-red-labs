/* Host test of the libc gap fillers at the end of stm32_hal_extra.c (strnlen, strlcpy, strtok_r): the test file includes that block itself,
 * under other names so the host's own functions stay out of the way. Run it with test/libc_gap_host.sh. */
#include <stdio.h>
#include <string.h>
#include <stddef.h>
#undef strnlen
#undef strlcpy
#undef strtok_r
#define strnlen fr_strnlen
#define strlcpy fr_strlcpy
#define strtok_r fr_strtok_r
#include "libc_gap_block.inc"   /* written by libc_gap_host.sh from stm32_hal_extra.c */
static int bad;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); bad++; } } while (0)
int main(void) {
  CHECK(fr_strnlen("hello", 3) == 3); CHECK(fr_strnlen("hello", 5) == 5); CHECK(fr_strnlen("hello", 99) == 5); CHECK(fr_strnlen("", 4) == 0); CHECK(fr_strnlen("abc", 0) == 0);
  char b[8];
  memset(b, 'x', sizeof b); CHECK(fr_strlcpy(b, "hi", sizeof b) == 2 && strcmp(b, "hi") == 0);
  memset(b, 'x', sizeof b); CHECK(fr_strlcpy(b, "hello", 4) == 5 && strcmp(b, "hel") == 0);          /* cut, always terminated, returns the full length */
  memset(b, 'x', sizeof b); CHECK(fr_strlcpy(b, "hello", 0) == 5 && b[0] == 'x');                      /* size 0: nothing written */
  memset(b, 'x', sizeof b); CHECK(fr_strlcpy(b, "", 1) == 0 && b[0] == 0);
  char s[] = "  a,b,,c ;"; char *sp = 0; const char *t;
  t = fr_strtok_r(s, " ,;", &sp); CHECK(t && strcmp(t, "a") == 0);
  t = fr_strtok_r(0, " ,;", &sp); CHECK(t && strcmp(t, "b") == 0);
  t = fr_strtok_r(0, " ,;", &sp); CHECK(t && strcmp(t, "c") == 0);
  t = fr_strtok_r(0, " ,;", &sp); CHECK(t == 0);
  t = fr_strtok_r(0, " ,;", &sp); CHECK(t == 0);                                                       /* stays finished */
  char u[] = "one"; sp = 0;
  t = fr_strtok_r(u, ",", &sp); CHECK(t && strcmp(t, "one") == 0); CHECK(fr_strtok_r(0, ",", &sp) == 0);
  char e[] = ",,,"; sp = 0; CHECK(fr_strtok_r(e, ",", &sp) == 0);
  CHECK(fr_strtok_r(0, ",", &sp) == 0);
  printf(bad ? "libc_gap_host: %d FAIL\n" : "libc_gap_host: all PASS\n", bad);
  return bad != 0;
}
