/* Shared by the board sketch and the Mac harness: the frame clock, the CRC, and the table that runs the four stock
   examples (effects_gen.h, made from the upstream .ino files by gen_effects.py). Both builds define
   USE_GET_MILLISECOND_TIMER so FastLED's time-based effects (beatsin, EVERY_N, seconds16) read g_now_ms. */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

static uint32_t g_now_ms = 0;               /* the harness clock, moved only by HDELAY */
static uint32_t g_frame = 0;                /* shows counted so far */
static bool g_done = false;
#define FRAMES 500

struct Hnull { template <class T> void begin(T) {} template <class T> void print(T) {} template <class T> void println(T) {} } hnull;
#define HDELAY(x) (g_now_ms += (uint32_t)(x))
#define HMILLIS() (g_now_ms)

static uint32_t crc32_bytes(const uint8_t *p, size_t n)   /* zlib CRC-32, bitwise */
{
  uint32_t c = 0xFFFFFFFFu;
  for (size_t i = 0; i < n; i++) { c ^= p[i]; for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u))); }
  return ~c;
}
static const uint32_t SAMPLE_FRAMES[] = {0, 1, 2, 3, 100, 250, 499};
static bool is_sample(uint32_t f) { for (uint32_t s : SAMPLE_FRAMES) if (s == f) return true; return false; }

/* FastLED's frame-rate check (countFPS) decides whether temporal dithering stays on: it compares shows against wall-clock
   time, and its first measurement is against the time since boot (the Mac process is milliseconds old, the board
   seconds). Both builds therefore run 60 shows of a disabled one-pixel strip first, so every later window is a real
   measurement of the rate the effect itself runs at. The example's strip is the last one added. */
static CRGB g_warm[1];
static void warmup()
{
  CLEDController &w = FastLED.addLeds<WS2812, HARNESS_PIN, GRB>(g_warm, 1);
  for (int i = 0; i < 60; i++) FastLED.show();
  w.setEnabled(false);
}
static CLEDController &strip() { return FastLED[FastLED.count() - 1]; }
