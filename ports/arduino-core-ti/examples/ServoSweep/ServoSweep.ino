/* Arduino's stock Sweep example, unchanged but for the pin: one SG90 servo, signal on PB1 (J4 pin 39),
   red wire to 5 V (J3 pin 21), brown wire to ground (J3 pin 22). */
#include <Servo.h>
Servo myservo;
int pos = 0;
void setup() {
  myservo.attach(PB(1));
}
void loop() {
  for (pos = 0; pos <= 180; pos += 1) {
    myservo.write(pos);
    delay(15);
  }
  for (pos = 180; pos >= 0; pos -= 1) {
    myservo.write(pos);
    delay(15);
  }
}
