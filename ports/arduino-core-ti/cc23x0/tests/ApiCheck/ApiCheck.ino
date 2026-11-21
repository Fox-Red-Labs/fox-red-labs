/* One sketch that exercises every API in the CC23x0 core's table and prints one line per check on Serial (115200).
   Needs no wire for: time, GPIO write/read-back, PWM duty (read back on the PWM pin itself), Servo pulse, SPI (the chip's
   internal loopback), I2C scan (no device needed), EEPROM and ADC (floating-pin read only).
   One jumper for the rest: header pin 18 (DIO11) to header pin 27 (DIO5, A0). With it: digitalRead, attachInterrupt,
   analogWrite frequency and analogRead of a PWM average. Lines that start with PASS or FAIL are the result; SKIP means the
   jumper was not present. */
#include <EEPROM.h>
#include <SPI.h>
#include <Wire.h>
#include <Servo.h>
#include <ti/devices/DeviceFamily.h>
#include DeviceFamily_constructPath(inc/hw_types.h)
#include DeviceFamily_constructPath(inc/hw_memmap.h)
#include DeviceFamily_constructPath(inc/hw_spi.h)

#define PWM_PIN   DIO(11)   /* header pin 18, LGPT0 channel 0 */
#define SENSE_PIN A0        /* header pin 27, DIO5, ADC channel 2 */

static void report(const char *name, bool ok, const char *detail = "") {
  Serial.print(ok ? "PASS " : "FAIL ");
  Serial.print(name);
  Serial.print(" ");
  Serial.println(detail);
}

volatile uint32_t edges;
void onEdge() { edges++; }

/* percent of 4000 samples that read high on a pin a timer drives */
static int duty_percent(int pin) {
  int high = 0;
  for (int i = 0; i < 4000; i++) { high += digitalRead(pin); delayMicroseconds(37); }
  return high * 100 / 4000;
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("ApiCheck start");

  /* time */
  uint32_t t0 = micros(); delay(100); uint32_t dt = micros() - t0;
  report("delay(100)", dt > 99000 && dt < 101500, String(dt).c_str());
  t0 = micros(); delayMicroseconds(500); dt = micros() - t0;
  report("delayMicroseconds(500)", dt >= 495 && dt <= 530, String(dt).c_str());
  uint32_t m0 = millis(); delay(50); uint32_t md = millis() - m0;
  report("millis over delay(50)", md >= 49 && md <= 52, String(md).c_str());

  /* digital, no wire: an output pin reads back what it drives (the pad's input buffer sees the output) */
  pinMode(LED_RED, OUTPUT);
  digitalWrite(LED_RED, HIGH); delay(1);
  bool hi = digitalRead(LED_RED) == HIGH;
  digitalWrite(LED_RED, LOW); delay(1);
  bool lo = digitalRead(LED_RED) == LOW;
  report("digitalWrite/digitalRead read-back on DIO14", hi && lo);
  pinMode(LED_RED, INPUT_PULLUP); delay(1);
  bool pu = digitalRead(LED_RED) == HIGH;
  pinMode(LED_RED, INPUT_PULLDOWN); delay(1);
  bool pd = digitalRead(LED_RED) == LOW;
  report("INPUT_PULLUP and INPUT_PULLDOWN on DIO14", pu && pd);
  pinMode(LED_RED, OUTPUT); digitalWrite(LED_RED, LOW);

  /* PWM, no wire: the timer pin is read back through its own input buffer */
  const int pins[4] = { 14, 15, 11, 21 };
  for (int k = 0; k < 4; k++) {
    int pin = pins[k];
    analogWrite(pin, 64);
    int p64 = duty_percent(pin);
    analogWrite(pin, 192);
    int p192 = duty_percent(pin);
    analogWrite(pin, 0);
    int p0 = duty_percent(pin);
    analogWrite(pin, 255);
    int p255 = duty_percent(pin);
    String d = "DIO" + String(pin) + ": " + String(p0) + " " + String(p64) + " " + String(p192) + " " + String(p255) + " percent high at 0, 64, 192, 255";
    report("analogWrite duty", abs(p64 - 25) <= 6 && abs(p192 - 75) <= 6 && p0 <= 2 && p255 >= 98, d.c_str());
    pinMode(pin, OUTPUT); digitalWrite(pin, LOW);
  }

  /* Servo, no wire: measure our own pulse on DIO15 (green LED, the Servo output) */
  Servo s;
  uint8_t idx = s.attach(LED_GREEN);
  s.write(90);
  delay(60);
  uint32_t best = 0;
  for (int rep = 0; rep < 400000 && best == 0; rep++) {
    if (digitalRead(LED_GREEN) == HIGH) {
      uint32_t a0 = micros();
      while (digitalRead(LED_GREEN) == HIGH) {}
      best = micros() - a0;
    }
  }
  report("Servo 90 degrees pulse", idx != INVALID_SERVO && best > 1400 && best < 1560, (String(best) + " us, 1472 expected").c_str());
  s.detach();

  /* SPI: the chip's own internal loopback (MOSI looped to MISO inside SPI0), 1 MHz mode 0, MSB first */
  SPI.begin();
  SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
  HWREG(SPI0_BASE + SPI_O_CTL1) |= SPI_CTL1_LBM;
  bool spi_ok = true;
  for (int i = 0; i < 64; i++) { uint8_t v = (uint8_t)(i * 7 + 3); if (SPI.transfer(v) != v) spi_ok = false; }
  uint8_t blk[16]; for (int i = 0; i < 16; i++) blk[i] = 0xF0 ^ i;
  uint8_t ref[16]; memcpy(ref, blk, 16);
  SPI.transfer(blk, 16);
  if (memcmp(blk, ref, 16)) spi_ok = false;
  if (SPI.transfer16(0xA55A) != 0xA55A) spi_ok = false;
  SPI.endTransaction();
  HWREG(SPI0_BASE + SPI_O_CTL1) &= ~SPI_CTL1_LBM;
  report("SPI transfer, transfer16, buffer (internal loopback)", spi_ok);

  /* Wire: scan 0x08 to 0x77; nothing needs to be connected, the call must return */
  Wire.begin();
  Wire.setClock(100000);
  String found = "";
  uint32_t w0 = micros();
  for (uint8_t addr = 8; addr < 120; addr++) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) found += "0x" + String(addr, HEX) + " ";
  }
  uint32_t wt = micros() - w0;
  report("Wire scan returns", wt < 3000000UL, (String(wt) + " us").c_str());
  Serial.print("INFO I2C devices: "); Serial.println(found.length() ? found : String("none"));

  /* EEPROM: boot counter survives a reset */
  uint32_t boots;
  EEPROM.get(0, boots);
  if (boots == 0xFFFFFFFF) boots = 0;
  boots++;
  uint32_t t1 = micros();
  EEPROM.put(0, boots);
  uint32_t ew = micros() - t1;
  uint32_t back; EEPROM.get(0, back);
  report("EEPROM put/get", back == boots, ("boot count " + String(boots) + ", write " + String(ew) + " us").c_str());
  EEPROM.update(10, 0x5A);
  report("EEPROM update/read", EEPROM.read(10) == 0x5A);

  /* ADC, no wire: a floating pin gives some value; the call must return and stay in range */
  analogReadResolution(12);
  int fl = analogRead(A1);
  report("analogRead returns (floating pin A1)", fl >= 0 && fl <= 4095, String(fl).c_str());

  /* the jumper: DIO11 to DIO5 */
  pinMode(PWM_PIN, OUTPUT);
  pinMode(SENSE_PIN, INPUT);
  digitalWrite(PWM_PIN, HIGH); delay(2);
  bool whi = digitalRead(SENSE_PIN) == HIGH;
  digitalWrite(PWM_PIN, LOW); delay(2);
  bool wlo = digitalRead(SENSE_PIN) == LOW;
  bool wired = whi && wlo;
  report("digitalWrite/digitalRead through the jumper", wired);
  if (!wired) {
    Serial.println("SKIP interrupt, PWM frequency and analogRead checks: jumper header pin 18 (DIO11) to header pin 27 (DIO5) not present");
  } else {
    edges = 0;
    attachInterrupt(SENSE_PIN, onEdge, RISING);
    analogWrite(PWM_PIN, 128);
    delay(1000);
    detachInterrupt(SENSE_PIN);
    uint32_t n = edges;
    report("attachInterrupt+analogWrite freq", n > 470 && n < 510, (String(n) + " edges in 1 s, 490 Hz expected").c_str());
    edges = 0; delay(100);
    report("detachInterrupt", edges == 0);
    pinMode(SENSE_PIN, INPUT);
    analogWrite(PWM_PIN, 255); delay(5);
    int vhi = analogRead(A0);
    analogWrite(PWM_PIN, 0); delay(5);
    int vlo = analogRead(A0);
    analogWrite(PWM_PIN, 128);
    long sum = 0;
    for (int i = 0; i < 200; i++) { sum += analogRead(A0); delayMicroseconds(130); }
    int vmid = sum / 200;
    report("analogRead rails", vhi > 3800 && vlo < 200, (String(vlo) + " and " + String(vhi) + " of 4095").c_str());
    report("analogRead half duty mean", vmid > 1600 && vmid < 2500, (String(vmid) + " of 4095").c_str());
  }
  Serial.println("ApiCheck done");
}
void loop() {}
