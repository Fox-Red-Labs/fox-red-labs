/* Times Adafruit_NeoPixel::show() on this core with SysTick, no LEDs needed.
   20 and 10 pixels = 60 and 30 bytes = 480 LED bits. Expected: 3 slots x 14 cycles = 42 cycles per LED bit, 20,160 cycles for
   the frame (630 us), on PB8 and PB4 (same timed-GPIO path). */
#include <Adafruit_NeoPixel.h>
#include <ti/devices/msp/msp.h>   /* SysTick */
Adafruit_NeoPixel spiPath(20, PB(8), NEO_GRB + NEO_KHZ800), spiPath2(10, PB(8), NEO_GRB + NEO_KHZ800);
Adafruit_NeoPixel gpioPath(20, PB(4), NEO_GRB + NEO_KHZ800), gpioPath2(10, PB(4), NEO_GRB + NEO_KHZ800);
static uint32_t timeShow(Adafruit_NeoPixel &s)
{
  s.show();                                   /* first call: let canShow() settle */
  delay(2);
  uint32_t best = 0xFFFFFFFF;
  for (int k = 0; k < 7; k++) {
    delay(2);
    uint32_t a = SysTick->VAL;
    s.show();
    uint32_t b = SysTick->VAL;
    uint32_t d = (a - b) & 0xFFFFFF;          /* SysTick counts down; frame is under one 1 ms period */
    if (d < 32000 && d < best) best = d;
  }
  return best;
}
void setup()
{
  Serial.begin(115200);
  spiPath.begin(); gpioPath.begin(); spiPath2.begin(); gpioPath2.begin();
  for (int i = 0; i < 20; i++) { spiPath.setPixelColor(i, 0x55AA33); gpioPath.setPixelColor(i, 0x55AA33); }
  delay(500);
}
void loop()
{
  uint32_t a = timeShow(spiPath), b = timeShow(gpioPath), c = timeShow(spiPath2), d = timeShow(gpioPath2);
  Serial.print("20px gpio_PB8 "); Serial.print(a);
  Serial.print(" gpio_PB4 "); Serial.print(b);
  Serial.print(" | 10px gpio_PB8 "); Serial.print(c);
  Serial.print(" gpio_PB4 "); Serial.print(d);
  Serial.println(" cycles; expected 20px 20160, 10px 10080 (gpio); PB8 and PB4 take the same path");
  delay(1000);
}
