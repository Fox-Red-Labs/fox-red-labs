// U8g2 with a 128x64 SSD1306 on hardware I2C (the library's own examples need a constructor chosen by hand).
#include <U8g2lib.h>
#include <Wire.h>
U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, U8X8_PIN_NONE);
void setup() { u8g2.begin(); }
void loop() {
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_ncenB08_tr);
  u8g2.drawStr(0, 12, "hello fox red");
  u8g2.drawFrame(0, 20, 60, 30);
  u8g2.sendBuffer();
  delay(1000);
}
