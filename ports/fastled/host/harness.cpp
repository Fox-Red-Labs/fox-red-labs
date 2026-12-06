// The same four stock FastLED examples as the board sketch (effects_gen.h), built for the Mac on FastLED's own
// stub platform, printing the same lines. The wire bytes come from mspm0_pack.h (the packing code the board's
// controller uses); the SPI stream is the core's encoder (neopixel_encode.h) on those bytes.
//   harness <1|2|3|4>
#include "FastLED.h"
#include "platforms/arm/mspm0/mspm0_pack.h"
#include "../../arduino-core-ti/mspm0/cores/ti/neopixel_encode.h"
#define HARNESS_PIN 3
#include "../test/fastled_proof/harness_common.h"
#include <vector>

fl::u32 get_millisecond_timer() { return g_now_ms; }

unsigned char g_host_wire[300]; unsigned g_host_wire_n = 0;   /* filled by the shadow stub controller (build_host.sh) */

static void hshow_impl()
{
  if (g_done) return;
  CLEDController &c = strip();
  uint32_t cl = crc32_bytes((const uint8_t *)c.leds(), (size_t)c.size() * 3);
  g_host_wire_n = 0;
  FastLED.show();
  uint8_t *wire = g_host_wire; uint32_t n = g_host_wire_n;
  uint8_t spi[900];
  for (uint32_t i = 0; i < n; i++) {
    uint32_t w = neo_encode_byte(wire[i]);
    spi[3 * i] = (uint8_t)(w >> 16); spi[3 * i + 1] = (uint8_t)(w >> 8); spi[3 * i + 2] = (uint8_t)w;
  }
  printf("F %lu %08x %08x %08x %lu\n", (unsigned long)g_frame, cl, crc32_bytes(wire, n), crc32_bytes(spi, 3 * n), (unsigned long)n);
  if (is_sample(g_frame)) {
    printf("H %lu ", (unsigned long)g_frame);
    for (uint32_t i = 0; i < 3 * n; i++) printf("%02x", spi[i]);
    printf("\n");
  }
  if (++g_frame >= FRAMES) g_done = true;
}
#define HSHOW() hshow_impl()

#include "../test/fastled_proof/effects_gen.h"

static void run(const char *name, void (*setup_fn)(), void (*loop_fn)())
{
  warmup();
  g_now_ms = 0; g_frame = 0; g_done = false;
  setup_fn();
  while (!g_done) loop_fn();
  printf("DONE %s %lu 0\n", name, (unsigned long)g_frame);
}

int main(int argc, char **argv)
{
  int ch = argc > 1 ? argv[1][0] : '1';
  switch (ch) {
    case '1': run("Blink", ex_Blink::setup, ex_Blink::loop); break;
    case '2': run("ColorPalette", ex_ColorPalette::setup, ex_ColorPalette::loop); break;
    case '3': run("Cylon", ex_Cylon::setup, ex_Cylon::loop); break;
    case '4': run("DemoReel100", ex_DemoReel100::setup, ex_DemoReel100::loop); break;
    default: return 2;
  }
  return 0;
}
