/* One sketch that exercises every API in the README table and prints one line per check on Serial (115200).
   Wiring for the pin tests: J2 pin 11 (PB16) to J1 pin 8 (PA27); nothing else. Lines that start with PASS or FAIL
   are the result; "SKIP" means the wire was not present. */
#include <EEPROM.h>
#include <SPI.h>
#include <Wire.h>
#include <Servo.h>
#include <SoftwareSerial.h>
#include <sys/time.h>
#include <avr/pgmspace.h>
#include <ti/driverlib/driverlib.h>

#define PWM_PIN  PB(16)   /* J2 pin 11, TIMG7 CC1 */
#define SENSE_PIN PA(27)  /* J1 pin 8, also ADC0 channel 0 (A0) */
#define SWS_RX    PB(12)  /* SoftwareSerial checks with no wire: header pins 19 and 35 */
#define SWS_TX    PB(13)

static void report(const char *name, bool ok, const char *detail = "") {
  Serial.print(ok ? "PASS " : "FAIL ");
  Serial.print(name);
  Serial.print(" ");
  Serial.println(detail);
}

volatile uint32_t edges;
void onEdge() { edges++; }


/* ---------- core compatibility calls (added 2026-12-19; builds, not yet run on a board) ---------- */
static const char kFlash[] PROGMEM = "flash string";
static void compatChecks() {
  /* Serial.printf: short and long (the long one takes the malloc path) */
  int want = snprintf(0, 0, "INFO printf %d %s\n", 42, "ok");
  int got = Serial.printf("INFO printf %d %s\n", 42, "ok");
  report("Serial.printf returns the length", got == want, String(got).c_str());
  char longs[121]; memset(longs, 'x', 120); longs[120] = 0;
  got = Serial.printf("%s\n", longs);
  report("Serial.printf longer than 64 characters", got == 121, String(got).c_str());
  /* Wire.write(0): the int literal must pick the one-byte overload; it queues without touching the bus */
  Wire.begin();
  Wire.beginTransmission(0x08);
  size_t nw = Wire.write(0);
  size_t n2 = Wire.write(0x2A);
  report("Wire.write(0) queues one byte", nw == 1 && n2 == 1);
  /* strlcpy and strlcat: BSD results */
  char b[8];
  size_t r1 = strlcpy(b, "abcdefghij", sizeof b);
  size_t r2 = strlcat(b, "zz", sizeof b);
  report("strlcpy, strlcat truncate and return the length wanted", r1 == 10 && r2 == 9 && !strcmp(b, "abcdefg"), b);
  /* the time functions: settimeofday moves the clock, time() and gettimeofday follow, 100 ms of delay shows */
  struct timeval tv = { 1700000000, 0 };
  settimeofday(&tv, 0);
  uint32_t tm0 = micros();
  delay(100);
  struct timeval t1; gettimeofday(&t1, 0);
  long el_us = (long)(t1.tv_sec - 1700000000) * 1000000L + t1.tv_usec;
  report("gettimeofday after settimeofday and delay(100)", el_us >= 99500 && el_us <= 101500, (String(el_us) + " us, micros " + String((uint32_t)(micros() - tm0))).c_str());
  time_t tt = time(0);
  report("time() follows the clock", tt >= 1700000000 && tt <= 1700000001, String((long)tt).c_str());
  clock_t c0 = clock(); delay(10); clock_t c1 = clock();
  report("clock() counts microseconds", (long)(c1 - c0) > 9000 && (long)(c1 - c0) < 12000 && CLOCKS_PER_SEC == 1000000, String((long)(c1 - c0)).c_str());
  /* pin helpers */
  report("digitalPinToInterrupt and NOT_AN_INTERRUPT", digitalPinToInterrupt(A1) == A1 && digitalPinToInterrupt(NUM_DIGITAL_PINS) == NOT_AN_INTERRUPT);
  static_assert(sizeof(A1) == 1, "A1 is a one-byte constant, not a macro");
  /* pgmspace */
  char fb[16];
  strcpy_P(fb, kFlash);
  char vb[32];
  snprintf_P(vb, sizeof vb, PSTR("%d-%s"), 7, "x");
  report("pgmspace: PROGMEM, strcpy_P, pgm_read_byte, snprintf_P", !strcmp(fb, "flash string") && pgm_read_byte(&kFlash[0]) == 'f' && !strcmp(vb, "7-x"));
  /* portModeRegister: the output-enable bit follows pinMode */
  pinMode(LED_BUILTIN, OUTPUT);
  bool isOut = (*portModeRegister(digitalPinToPort(LED_BUILTIN)) & digitalPinToBitMask(LED_BUILTIN)) != 0;
  pinMode(LED_BUILTIN, INPUT);
  bool isIn = (*portModeRegister(digitalPinToPort(LED_BUILTIN)) & digitalPinToBitMask(LED_BUILTIN)) == 0;
  report("portModeRegister bit follows pinMode", isOut && isIn);
  /* Wire: begin(sda, scl) only for the port's own pins; requestFrom takes unsigned and int arguments; an absent device gives 0 bytes */
  unsigned ulen = 2; int ilen = 2;
  size_t rf1 = Wire.requestFrom(0x08, ulen), rf2 = Wire.requestFrom(0x08, ilen, true), rf3 = Wire.requestFrom((uint8_t)0x08, (size_t)2, (uint32_t)0x10, (uint8_t)1, true);
  report("Wire.requestFrom of an absent address returns 0 (unsigned, int and register-address forms)", rf1 == 0 && rf2 == 0 && rf3 == 0);
  report("Wire.begin(sda, scl) accepts the port's pins and refuses others", Wire.begin((int)SDA, (int)SCL) && !Wire.begin(PIN_WIRE_SDA + 1, PIN_WIRE_SCL + 1));
  /* attachInterrupt with a mode held in a byte */
  byte irqMode = CHANGE;
  attachInterrupt(digitalPinToInterrupt(LED_BUILTIN), onEdge, irqMode);
  detachInterrupt(digitalPinToInterrupt(LED_BUILTIN));
  /* string and delay glue */
  char tk[] = "a,b;;c";
  char *sv = 0;
  char *k1 = strtok_r(tk, ",;", &sv), *k2 = strtok_r(0, ",;", &sv), *k3 = strtok_r(0, ",;", &sv), *k4 = strtok_r(0, ",;", &sv);
  char sp[] = "x,,y";
  char *sq = sp;
  char *s1 = strsep(&sq, ","), *s2 = strsep(&sq, ","), *s3 = strsep(&sq, ",");
  report("strtok_r, strsep, strcasecmp", k1 && k2 && k3 && !k4 && !strcmp(k3, "c") && !strcmp(s1, "x") && !*s2 && !strcmp(s3, "y") && strcasecmp("AbC", "aBc") == 0);
  time_t gt = 86400L * 365;  // 1971-01-01 00:00:00 UTC
  struct tm gm1, gm2;
  report("gmtime_r, localtime_r", gmtime_r(&gt, &gm1) == &gm1 && gm1.tm_year == 71 && gm1.tm_mon == 0 && gm1.tm_mday == 1 && localtime_r(&gt, &gm2) == &gm2 && gm2.tm_year >= 70);
  uint32_t u0 = micros(); usleep(2000); uint32_t ud = micros() - u0;
  report("usleep(2000)", ud >= 1990 && ud < 2100, String(ud).c_str());
  report("SERIAL_PORT_MONITOR is Serial", &SERIAL_PORT_MONITOR == &Serial);
  /* SoftwareSerial on a free pin pair, no wire: sending one byte takes ten bit times */
  SoftwareSerial sw(SWS_RX, SWS_TX);
  sw.begin(9600);
  uint32_t s0 = micros(); sw.write(0x55); uint32_t sd = micros() - s0;
  report("SoftwareSerial 9600 baud: one byte takes 10 bit times", sd > 1030 && sd < 1060, (String(sd) + " us, 1042 expected").c_str());
  report("SoftwareSerial refuses 115200", ([&]{ SoftwareSerial x(SWS_RX, SWS_TX); x.begin(115200); return !x; })());
  sw.end();
}

/* Serial2 and Serial3 through the UART block's own loopback bit: no wire; the pins PB17/PB18 and PB12/PB13 are driven */
static bool uartLoopback(UartSerial &s, UART_Regs *u, long baud, uint16_t cfg) {
  s.begin(baud, cfg);
  DL_UART_Main_disable(u); DL_UART_Main_enableLoopbackMode(u); DL_UART_Main_enable(u);
  const char msg[] = "Fox\x7f\xa5";
  for (size_t i = 0; i < sizeof msg - 1; i++) s.write((uint8_t)msg[i]);
  s.flush(); delay(5);
  bool ok = s.available() == (int)sizeof msg - 1;
  for (size_t i = 0; i < sizeof msg - 1 && ok; i++) ok = s.read() == (uint8_t)msg[i];
  DL_UART_Main_disable(u); DL_UART_Main_disableLoopbackMode(u);
  s.end();
  return ok;
}
static void serialChecks() {
  report("Serial2 (UART2, PB17 and PB18) loopback 115200 8N1", uartLoopback(Serial2, UART2, 115200, SERIAL_8N1));
  report("Serial3 (UART3, PB12 and PB13) loopback 9600 8E1", uartLoopback(Serial3, UART3, 9600, SERIAL_8E1));
  report("Serial1 (UART1, PA8 and PA9) loopback 57600 8N1", uartLoopback(Serial1, UART1, 57600, SERIAL_8N1));
}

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
  compatChecks();
  serialChecks();
  /* wired: SoftwareSerial loopback and tone through the jumper */
  if (wired) {
    pinMode(SENSE_PIN, INPUT);
    SoftwareSerial lp(SENSE_PIN, PWM_PIN);
    const long rates[] = {9600, 19200, 38400};
    for (long r : rates) {
      lp.begin(r);
      bool ok = true;
      const uint8_t pat[] = {0x00, 0xFF, 0x55, 0xAA, 'F', 'o', 'x'};
      uint32_t m0 = millis();
      for (uint8_t b : pat) { lp.write(b); delayMicroseconds(200); }
      delay(5);
      ok = lp.available() == (int)sizeof pat;
      for (size_t i = 0; i < sizeof pat && ok; i++) ok = lp.read() == pat[i];
      uint32_t ms = millis() - m0;
      report(("SoftwareSerial loopback through the jumper at " + String(r)).c_str(), ok, (String(ms) + " ms, millis kept running").c_str());
    }
    lp.end();
    edges = 0;
    attachInterrupt(SENSE_PIN, onEdge, RISING);
    tone(PWM_PIN, 1000, 200);
    delay(150);
    uint32_t te = edges;
    delay(250);
    uint32_t after = edges;
    detachInterrupt(SENSE_PIN);
    report("tone 1000 Hz for 200 ms", te > 120 && te < 180 && after <= te + 60, (String(te) + " edges in 150 ms, " + String(after) + " in total").c_str());
  }
  Serial.println("ApiCheck done");
}
void loop() {}
