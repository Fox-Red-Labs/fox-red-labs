/* One sketch that exercises every API in the README table and prints one line per check on Serial (115200).
   Wiring for the pin tests: J2 pin 11 (PB16) to J1 pin 8 (PA27); nothing else. Lines that start with PASS or FAIL
   are the result; "SKIP" means the wire was not present. */
#include <EEPROM.h>
#include <SPI.h>
#include <Wire.h>
#include <Servo.h>
#include <ti/driverlib/driverlib.h>

#define PWM_PIN  PB(16)   /* J2 pin 11, TIMG7 CC1 */
#define SENSE_PIN PA(27)  /* J1 pin 8, also ADC0 channel 0 (A0) */

static void report(const char *name, bool ok, const char *detail = "") {
  Serial.print(ok ? "PASS " : "FAIL ");
  Serial.print(name);
  Serial.print(" ");
  Serial.println(detail);
}

volatile uint32_t edges;
void onEdge() { edges++; }

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("ApiCheck start");

  /* time */
  uint32_t t0 = micros(); delay(100); uint32_t dt = micros() - t0;
  report("delay(100)", dt > 99000 && dt < 101500, String(dt).c_str());
  uint32_t m0 = millis(); delayMicroseconds(1000); uint32_t d1 = micros() - t0;
  (void)m0; (void)d1;
  t0 = micros(); delayMicroseconds(500); dt = micros() - t0;
  report("delayMicroseconds(500)", dt >= 495 && dt <= 530, String(dt).c_str());

  /* digital: PWM_PIN drives SENSE_PIN through the jumper */
  pinMode(PWM_PIN, OUTPUT);
  pinMode(SENSE_PIN, INPUT);
  digitalWrite(PWM_PIN, HIGH); delay(2);
  bool hi = digitalRead(SENSE_PIN) == HIGH;
  digitalWrite(PWM_PIN, LOW); delay(2);
  bool lo = digitalRead(SENSE_PIN) == LOW;
  bool wired = hi && lo;
  report("digitalWrite/digitalRead through the jumper", wired);
  if (!wired) Serial.println("SKIP interrupt, PWM and analogRead checks: jumper PB16 to PA27 not present");

  if (wired) {
  /* interrupt: count rising edges of the PWM output */
  edges = 0;
  attachInterrupt(SENSE_PIN, onEdge, RISING);
  analogWrite(PWM_PIN, 128);
  delay(1000);
  detachInterrupt(SENSE_PIN);
  uint32_t n = edges;
  report("attachInterrupt+analogWrite freq", n > 470 && n < 510, (String(n) + " edges in 1 s, 490 Hz expected").c_str());
  edges = 0; delay(100);
  report("detachInterrupt", edges == 0);

  /* PWM duty seen by digitalRead */
  const int duties[] = {0, 64, 128, 192, 255};
  for (int d : duties) {
    analogWrite(PWM_PIN, d);
    int high = 0;
    for (int i = 0; i < 2000; i++) { high += digitalRead(SENSE_PIN); delayMicroseconds(97); }
    int pct = high * 100 / 2000;
    int want = d * 100 / 255;
    report(("analogWrite duty " + String(d)).c_str(), abs(pct - want) <= 6, (String(pct) + " percent high, " + String(want) + " wanted").c_str());
  }

  /* analogRead: 0 and 255 are the rails, 128 averages to half scale */
  analogReadResolution(12);
  analogWrite(PWM_PIN, 255); delay(5);
  int vhi = analogRead(A0);
  analogWrite(PWM_PIN, 0); delay(5);
  int vlo = analogRead(A0);
  analogWrite(PWM_PIN, 128);
  long sum = 0;
  for (int i = 0; i < 200; i++) { sum += analogRead(A0); delayMicroseconds(130); }
  int vmid = sum / 200;
  report("analogRead rails", vhi > 3900 && vlo < 150, (String(vlo) + " and " + String(vhi) + " of 4095").c_str());
  report("analogRead half duty mean", vmid > 1700 && vmid < 2400, (String(vmid) + " of 4095").c_str());

  }

  /* SPI: the chip's own internal loopback (MOSI looped to MISO inside SPI1), 1 MHz mode 0, MSB first */
  SPI.begin();
  DL_SPI_disable(SPI1);
  DL_SPI_enableLoopbackMode(SPI1);
  DL_SPI_enable(SPI1);
  SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
  bool spi_ok = true;
  for (int i = 0; i < 64; i++) { uint8_t v = (uint8_t)(i * 7 + 3); if (SPI.transfer(v) != v) spi_ok = false; }
  uint8_t blk[16]; for (int i = 0; i < 16; i++) blk[i] = 0xF0 ^ i;
  uint8_t ref[16]; memcpy(ref, blk, 16);
  SPI.transfer(blk, 16);
  if (memcmp(blk, ref, 16)) spi_ok = false;
  if (SPI.transfer16(0xA55A) != 0xA55A) spi_ok = false;
  SPI.endTransaction();
  DL_SPI_disable(SPI1);
  DL_SPI_disableLoopbackMode(SPI1);
  DL_SPI_enable(SPI1);
  report("SPI transfer, transfer16, buffer (internal loopback)", spi_ok);

  /* Wire: scan 0x08 to 0x77 */
  Wire.begin();
  Wire.setClock(100000);
  String found = "";
  for (uint8_t addr = 8; addr < 120; addr++) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) found += "0x" + String(addr, HEX) + " ";
  }
  Serial.print("INFO I2C devices: "); Serial.println(found.length() ? found : String("none"));

  /* EEPROM: boot counter survives a reset */
  uint32_t boots;
  EEPROM.get(0, boots);
  if (boots == 0xFFFFFFFF) boots = 0;
  boots++;
  uint32_t t1 = micros();
  EEPROM.put(0, boots);
  uint32_t wt = micros() - t1;
  uint32_t back; EEPROM.get(0, back);
  report("EEPROM put/get", back == boots, ("boot count " + String(boots) + ", write " + String(wt) + " us").c_str());
  EEPROM.update(10, 0x5A);
  report("EEPROM update/read", EEPROM.read(10) == 0x5A);

  /* Servo: measure our own output pulse on PB1 */
  Servo s;
  s.attach(PB(1));
  s.write(90);
  delay(60);
  uint32_t best = 0;
  for (int rep = 0; rep < 200000 && best == 0; rep++) {
    if (digitalRead(PB(1)) == HIGH) {
      uint32_t a0 = micros();
      while (digitalRead(PB(1)) == HIGH) {}
      best = micros() - a0;
    }
  }
  report("Servo 90 degrees pulse", best > 1400 && best < 1560, (String(best) + " us, 1472 expected").c_str());
  Serial.println("ApiCheck done");
}
void loop() {}
