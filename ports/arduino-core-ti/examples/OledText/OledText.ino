/* Adafruit_SSD1306, unchanged, on the ELEGOO 0.96 inch SSD1306 OLED (I2C address 0x3C) through Wire on I2C1:
   SCL PB2 (J1 pin 9), SDA PB3 (J1 pin 10), 3V3 (J1 pin 1), ground (J2 pin 20). */
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

Adafruit_SSD1306 display(128, 64, &Wire, -1);

int n = 0;

void setup() {
  Serial.begin(115200);
  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("SSD1306 did not answer at 0x3C");
    while (1) {}
  }
  Serial.println("SSD1306 answered");
  display.clearDisplay();
  display.setTextSize(2);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  display.println("FOX RED");
  display.setTextSize(1);
  display.println("Arduino on MSPM0");
  display.drawRect(0, 32, 128, 32, SSD1306_WHITE);
  display.display();
}

void loop() {
  display.fillRect(4, 36, 120, 24, SSD1306_BLACK);
  display.setCursor(8, 44);
  display.print("count ");
  display.print(n++);
  display.display();
  delay(500);
}
