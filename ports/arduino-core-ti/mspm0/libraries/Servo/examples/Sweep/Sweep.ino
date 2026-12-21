// Sweeps a hobby servo from 0 to 180 degrees and back. Signal wire on SERVO_PIN; power the servo from its own 5 V supply.
#include <Servo.h>

const int SERVO_PIN = 2;
Servo servo;

void setup() {
  servo.attach(SERVO_PIN);
}

void loop() {
  for (int angle = 0; angle <= 180; angle += 5) {
    servo.write(angle);
    delay(30);
  }
  for (int angle = 180; angle >= 0; angle -= 5) {
    servo.write(angle);
    delay(30);
  }
}
