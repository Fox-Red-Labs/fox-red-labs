// The package's Servo on pin number 14 (a PWM pin on the CC2340R5, any pin on the MSPM0).
#include <Servo.h>
Servo s;
void setup() { s.attach(14); }
void loop() { s.write(90); delay(500); s.writeMicroseconds(1500); delay(500); }
