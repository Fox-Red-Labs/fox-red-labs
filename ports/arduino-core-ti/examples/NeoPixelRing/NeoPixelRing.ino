/* Adafruit_NeoPixel, unchanged, 8-LED WS2812 ring on PB8 (J2 pin 15), 5V on J3 pin 21, GND on J2 pin 20: the wiring of the
   holiday-lights ring. The core supplies show() (neopixel.cpp). Waveform timing is measured by SysTick only; no scope, no ring run yet. */
#include <Adafruit_NeoPixel.h>
Adafruit_NeoPixel ring(8, PB(8), NEO_GRB + NEO_KHZ800);
void setup() {
  ring.begin();
  ring.setBrightness(20);
}
void loop() {
  for (int i = 0; i < 8; i++) {
    ring.clear();
    ring.setPixelColor(i, ring.Color(255, 0, 0));
    ring.show();
    delay(100);
  }
}
