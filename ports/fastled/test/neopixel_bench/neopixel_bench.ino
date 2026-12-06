/* Adafruit_NeoPixel show() speed on the LP-MSPM0G3507 (the core's own output, cores/ti/neopixel.cpp): 500 shows each of
   8, 24 and 100 pixels, back to back. The board clock (micros) loses SysTick ticks while a show runs with interrupts off, so it cannot be trusted
   for long shows; the host times the S and E lines instead (run_bench.py). Prints "B neopixel <pixels> <microseconds per show> <shows per second>". */
#include <Adafruit_NeoPixel.h>
#define PIN 40
static void measure(int n)
{
  Adafruit_NeoPixel strip(n, PIN, NEO_GRB + NEO_KHZ800);
  strip.begin();
  for (int i = 0; i < n; i++) strip.setPixelColor(i, strip.ColorHSV((uint32_t)i * 65536UL / n, 255, 255));
  strip.show(); strip.show();
  Serial.print("S "); Serial.print(n); Serial.print("\n");
  uint32_t t0 = micros();
  for (int i = 0; i < 500; i++) strip.show();
  uint32_t dt = micros() - t0;
  Serial.print("E "); Serial.print(n); Serial.print("\n");
  Serial.print("B neopixel "); Serial.print(n); Serial.print(" "); Serial.print((unsigned long)(dt / 500));
  Serial.print(" "); Serial.print((unsigned long)(500000000UL / (dt / 1000UL) / 1000UL)); Serial.print("\n");
}
void setup() { Serial.begin(115200); delay(300); }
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
