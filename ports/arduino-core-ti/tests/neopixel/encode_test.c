/* Host test: the core's NeoPixel byte encoder against portability/holiday-lights/hl_ws2812.c on random frames.
   Run: tests/neopixel/run_host_test.sh */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "neopixel_encode.h"
#include "hl_ws2812.h"
int main(void)
{
  srand(12345);
  unsigned frames = 0, bad = 0;
  for (int f = 0; f < 2000; f++) {
    unsigned n = 1 + (unsigned)(rand() % 64);
    hl_rgb_t px[64]; uint8_t raw[192];
    for (unsigned i = 0; i < n; i++) { px[i].r = raw[3*i] = (uint8_t)rand(); px[i].g = raw[3*i+1] = (uint8_t)rand(); px[i].b = raw[3*i+2] = (uint8_t)rand(); }
    uint8_t want[64 * 9 + 2], got[64 * 9 + 2];
    hl_ws2812_encode(px, n, 1 /* RGB: bytes pass through in order */, want);
    unsigned o = 0;
    for (unsigned i = 0; i < 3 * n; i++) { uint32_t w = neo_encode_byte(raw[i]); got[o++] = (uint8_t)(w >> 16); got[o++] = (uint8_t)(w >> 8); got[o++] = (uint8_t)w; }
    got[o++] = 0; got[o++] = 0;
    frames++;
    if (o != HL_WS_FRAME_BYTES(n) || memcmp(want, got, o)) bad++;
  }
  printf("frames %u, mismatches %u\n", frames, bad);
  return bad != 0;
}
