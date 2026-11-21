/* Adafruit's SHARP Memory Display library, unchanged, on the BOOSTXL-SHARP128 BoosterPack stacked on the
   LP-MSPM0G3507 (SPI1: SCK PB9, MOSI PB8). The BoosterPack's own pins: LCD power PA25 (J1 pin 2), DISP PA26
   (J1 pin 5), chip select PB24 (J1 pin 6, active high). Pull the LaunchPad jumpers J9, J17 and J18 first. */
#include <Adafruit_GFX.h>
#include <Adafruit_SharpMem.h>

#define LCD_POWER PA(25)
#define LCD_DISP  PA(26)
#define LCD_CS    PB(24)
#define BLACK 0
#define WHITE 1

Adafruit_SharpMem display(&SPI, LCD_CS, 128, 128, 1000000);   // the panel allows at most 1.1 MHz

void setup() {
  Serial.begin(115200);
  pinMode(LCD_POWER, OUTPUT);
  digitalWrite(LCD_POWER, HIGH);
  pinMode(LCD_DISP, OUTPUT);
  digitalWrite(LCD_DISP, HIGH);
  delay(50);
  if (!display.begin()) {
    Serial.println("display.begin failed");
    while (1) {}
  }
  display.clearDisplay();
  display.setRotation(0);
  display.setTextSize(2);
  display.setTextColor(BLACK);
  display.setCursor(8, 8);
  display.println("FOX RED");
  display.setTextSize(1);
  display.setCursor(8, 32);
  display.println("Arduino on MSPM0");
  display.drawRect(4, 4, 120, 120, BLACK);
  for (int i = 0; i < 8; i++) {
    display.fillRect(8 + i * 14, 60 + (i & 1) * 14, 12, 12, BLACK);
  }
  display.drawCircle(64, 104, 12, BLACK);
  display.refresh();
  Serial.println("drawn");
}

int n = 0;
void loop() {
  display.fillRect(8, 44, 112, 10, WHITE);
  display.setCursor(8, 44);
  display.print("count ");
  display.print(n++);
  display.refresh();
  delay(1000);
}
