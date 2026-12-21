// Counts power-ups in EEPROM address 0 and prints the count on Serial.
#include <EEPROM.h>

void setup() {
  Serial.begin(115200);
  uint8_t boots = EEPROM.read(0) + 1;
  EEPROM.write(0, boots);
  Serial.print("power-ups: ");
  Serial.println(boots);
}

void loop() {}
