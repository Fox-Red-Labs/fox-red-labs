/* FastLED on the LP-MSPM0G3507: runs one of the four stock examples (Blink, ColorPalette, Cylon, DemoReel100) for
   500 shows on a frame clock and, when the run is over, prints one line per show:
     F <n> <crc of the CRGB buffer> <crc of the packed wire bytes> <crc of the SPI stream read back> <wire bytes>
   plus the whole SPI stream (hex) for seven chosen shows. The Mac harness (host/harness.cpp) runs the same effect
   code on FastLED's stub platform and prints the same lines. Nothing is wired: the output pin is PB8 (J2 pin 15),
   left open.
   Protocol: after reset the board prints "READY", waits for one character (1 Blink, 2 ColorPalette, 3 Cylon,
   4 DemoReel100) and prints "DONE <name> <shows> <ms>" at the end. */
/* Build flag this sketch needs, the same on the Mac harness: -DUSE_GET_MILLISECOND_TIMER=1 (the frame clock below).
   FastLED switches temporal dithering off for the first 25 shows and again whenever its own measured frame rate is under
   100 a second; this sketch keeps its output off the serial port during the run so the board stays above 100. */
#include <FastLED.h>
#include <SPI.h>
#include <ti/driverlib/driverlib.h>
#include "neopixel_encode.h"
#define HARNESS_PIN 40                       /* PB8, J2 pin 15 */
#include "harness_common.h"

fl::u32 get_millisecond_timer() { return g_now_ms; }

/* The packed frame, handed over by the controller (fl_mspm0_tap is a weak hook in the FastLED platform). */
static uint8_t g_wire[192]; static uint32_t g_wire_n = 0;
extern "C" void fl_mspm0_tap(const uint8_t *w, uint32_t n) { if (n > sizeof g_wire) n = sizeof g_wire; memcpy(g_wire, w, n); g_wire_n = n; }

static uint8_t g_spi[192 * 3];

/* Send the WS2812 bit stream (3 SPI bits per LED bit, neopixel_encode.h) through SPI1 with its internal loopback
   and keep what comes back: the bytes the peripheral actually shifted out. */
static void spi_capture(const uint8_t *wire, uint32_t n)
{
  for (uint32_t i = 0; i < n; i++) {
    uint32_t w = neo_encode_byte(wire[i]);
    g_spi[3 * i] = (uint8_t)(w >> 16); g_spi[3 * i + 1] = (uint8_t)(w >> 8); g_spi[3 * i + 2] = (uint8_t)w;
  }
  SPI.begin();
  DL_SPI_disable(SPI1); DL_SPI_enableLoopbackMode(SPI1); DL_SPI_enable(SPI1);
  SPI.beginTransaction(SPISettings(2300000, MSBFIRST, SPI_MODE0));
  SPI.transfer(g_spi, 3 * n);
  SPI.endTransaction();
  DL_SPI_disable(SPI1); DL_SPI_disableLoopbackMode(SPI1); DL_SPI_enable(SPI1);
  SPI.end();
  pinMode(HARNESS_PIN, OUTPUT);              /* PB8 goes back to the GPIO the controller drives */
}

/* Per show: three CRCs and the length, kept in RAM so no serial printing slows the frames (FastLED turns temporal
   dithering off for as long as its own frame-rate measurement is under 100 a second). Printed after the run. */
struct Rec { uint32_t cl, cw, cs; uint16_t n; };
static Rec g_rec[FRAMES];
static uint8_t g_sample[7][192 * 3]; static uint16_t g_sample_n[7];

static void hshow_impl()
{
  if (g_done) return;
  CLEDController &c = strip();
  uint32_t cl = crc32_bytes((const uint8_t *)c.leds(), (size_t)c.size() * 3);
  FastLED.show();
  spi_capture(g_wire, g_wire_n);
  g_rec[g_frame] = Rec{cl, crc32_bytes(g_wire, g_wire_n), crc32_bytes(g_spi, 3 * g_wire_n), (uint16_t)g_wire_n};
  for (int k = 0; k < 7; k++) if (SAMPLE_FRAMES[k] == g_frame) { memcpy(g_sample[k], g_spi, 3 * g_wire_n); g_sample_n[k] = 3 * g_wire_n; }
  if (++g_frame >= FRAMES) g_done = true;
}
#define HSHOW() hshow_impl()

#include "effects_gen.h"

static void run(const char *name, void (*setup_fn)(), void (*loop_fn)())
{
  uint32_t t0 = millis();
  warmup();
  g_now_ms = 0; g_frame = 0; g_done = false;
  setup_fn();
  while (!g_done) loop_fn();
  uint32_t ms = millis() - t0;
  char line[96]; static const char hx[] = "0123456789abcdef";
  for (uint32_t i = 0; i < FRAMES; i++) {
    snprintf(line, sizeof line, "F %lu %08lx %08lx %08lx %u\n", (unsigned long)i, (unsigned long)g_rec[i].cl, (unsigned long)g_rec[i].cw, (unsigned long)g_rec[i].cs, g_rec[i].n);
    Serial.print(line);
  }
  for (int k = 0; k < 7; k++) {
    Serial.print("H "); Serial.print((unsigned long)SAMPLE_FRAMES[k]); Serial.print(" ");
    for (uint32_t i = 0; i < g_sample_n[k]; i++) { Serial.write(hx[g_sample[k][i] >> 4]); Serial.write(hx[g_sample[k][i] & 15]); }
    Serial.print("\n");
  }
  Serial.print("DONE "); Serial.print(name); Serial.print(" "); Serial.print((unsigned long)g_frame);
  Serial.print(" "); Serial.print((unsigned long)ms); Serial.print("\n");
}
void setup()
{
  Serial.begin(115200);
  delay(300);
  Serial.print("READY\n");
}

void loop()
{
  if (!Serial.available()) return;
  int ch = Serial.read();
  switch (ch) {
    case '1': run("Blink", ex_Blink::setup, ex_Blink::loop); break;
    case '2': run("ColorPalette", ex_ColorPalette::setup, ex_ColorPalette::loop); break;
    case '3': run("Cylon", ex_Cylon::setup, ex_Cylon::loop); break;
    case '4': run("DemoReel100", ex_DemoReel100::setup, ex_DemoReel100::loop); break;
    default: break;
  }
  Serial.print("READY\n");
}
