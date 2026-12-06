/* FastLED.show() speed on the LP-MSPM0G3507: 500 shows each of 8, 24 and 100 pixels, back to back, the pixel buffer a
   fixed rainbow, brightness 255, no correction. Prints "B fastled <pixels> <microseconds per show> <shows per second>".
   Same measurement in neopixel_bench.ino for Adafruit_NeoPixel on the same output (PB8, J2 pin 15, nothing wired). */
#include <FastLED.h>
#define PIN 40
CRGB leds[100];
static void measure(int n)
{
  static CLEDController *ctl[3]; static int used = 0;
  for (int i = 0; i < 3; i++) if (ctl[i]) ctl[i]->setLeds(nullptr, 0);   /* retire the earlier strip */
  ctl[used++] = &FastLED.addLeds<WS2812B, PIN, GRB>(leds, n);
  fill_rainbow(leds, n, 0, 7);
  FastLED.show(); FastLED.show();                                         /* warm up, and past the wait after the first */
  Serial.print("S "); Serial.print(n); Serial.print("\n");
  uint32_t t0 = micros();
  for (int i = 0; i < 500; i++) FastLED.show();
  uint32_t dt = micros() - t0;
  Serial.print("E "); Serial.print(n); Serial.print("\n");
  Serial.print("B fastled "); Serial.print(n); Serial.print(" "); Serial.print((unsigned long)(dt / 500));
  Serial.print(" "); Serial.print((unsigned long)(500000000UL / (dt / 1000UL) / 1000UL)); Serial.print("\n");
}
void setup()
{
  Serial.begin(115200); delay(300);
  FastLED.setBrightness(255);
}
void loop()
{
  static bool done = false;
  if (done) return;
  delay(1500);
  Serial.print("BENCH-START\n");
  measure(8); measure(24); measure(100);
  Serial.print("BENCH-DONE\n");
  done = true;
}
