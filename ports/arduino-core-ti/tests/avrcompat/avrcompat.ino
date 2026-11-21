// Calls and headers that AVR-era Arduino libraries use. Each line is something a popular library does.
#include <avr/pgmspace.h>
#include <avr/interrupt.h>
#include <avr/io.h>
#include <util/delay.h>
#include <util/atomic.h>
#include <avr/eeprom.h>
#include <Wire.h>
#include <SPI.h>
#include <EEPROM.h>
const char msg[] PROGMEM = "hello";
const uint16_t tab[] PROGMEM = {1, 2, 3};
volatile int hits;
void isr() { hits++; }
void setup() {
  Serial.begin(115200);
  Serial.println(F("flash string"));
  Serial.println(pgm_read_byte(&msg[1]));
  Serial.println(pgm_read_word(&tab[2]));
  char buf[8]; strcpy_P(buf, msg); Serial.println(buf);
  Serial.println(strlen_P(msg));
  char b2[16]; snprintf_P(b2, sizeof b2, PSTR("%d"), 42); Serial.println(b2);
  attachInterrupt(digitalPinToInterrupt(PA(18)), isr, RISING);
  detachInterrupt(digitalPinToInterrupt(PA(18)));
  tone(PA(7), 440); tone(PA(7), 880, 100); noTone(PA(7));
  unsigned long w = pulseIn(PA(9), HIGH, 1000); (void)w;
  unsigned long w2 = pulseInLong(PA(9), HIGH, 1000); (void)w2;
  shiftOut(PA(8), PA(9), MSBFIRST, 0xA5);
  (void)shiftIn(PA(8), PA(9), LSBFIRST);
  analogWriteResolution(10); analogWrite(PA(12), 512);
  analogReference(DEFAULT);
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { hits = 0; }
  cli(); sei();
  _delay_ms(1); _delay_us(10);
  eeprom_write_byte((uint8_t *)0, 1); (void)eeprom_read_byte((uint8_t *)0);
  Serial.println(random(10)); randomSeed(analogRead(A0));
  Serial.println(map(5, 0, 10, 0, 100)); Serial.println(constrain(5, 0, 3));
  Serial.println(sq(3)); Serial.println(bit(3)); Serial.println(lowByte(0x1234)); Serial.println(word(1, 2));
  Serial.println(bitRead(5, 0)); uint8_t x = 0; bitSet(x, 3); bitClear(x, 3); bitWrite(x, 1, 1);
  Serial.println(digitalPinToPort(PA(3))); Serial.println((int)portOutputRegister(0) != 0);
  Serial.println(F_CPU); Serial.println(clockCyclesPerMicrosecond());
  Serial.println(PI); Serial.println(radians(180)); Serial.println(degrees(PI));
  Serial.println(((__FlashStringHelper *)msg) == 0);
  Serial.println(String(3.14159, 3)); Serial.println(String(255, HEX));
  Serial.println(HIGH); Serial.println(INPUT_PULLUP); Serial.println(SS);
  Serial.println(NUM_DIGITAL_PINS); Serial.println(analogInputToDigitalPin(0));
  Serial.println(boolean(true)); Serial.println(word(3)); byte bb = 3; (void)bb;
  Serial.println(isDigit('3')); Serial.println(isAlpha('a'));
  Serial.println(dtostrf(1.5, 4, 1, b2));
  Serial.println(itoa(5, b2, 10)); Serial.println(ltoa(5L, b2, 10)); Serial.println(utoa(5u, b2, 10));
  yield();
}
void loop() {}
