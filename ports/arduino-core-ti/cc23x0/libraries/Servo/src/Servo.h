#ifndef SERVO_H
#define SERVO_H
#include <Arduino.h>
#define Servo_VERSION 2
#define MIN_PULSE_WIDTH 544
#define MAX_PULSE_WIDTH 2400
#define DEFAULT_PULSE_WIDTH 1500
#define REFRESH_INTERVAL 20000
#define MAX_SERVOS 4
#define INVALID_SERVO 255

/* Pulses come from a hardware timer through the PWM driver, so attach() works on DIO14, DIO15, DIO11 and DIO21 only
   and returns INVALID_SERVO on any other pin. */
class Servo {
public:
  Servo();
  uint8_t attach(int pin);
  uint8_t attach(int pin, int min, int max);
  void detach();
  void write(int value);                 /* 0 to 180 degrees; above 544 it is taken as microseconds */
  void writeMicroseconds(int value);
  int read();
  int readMicroseconds();
  bool attached();
private:
  int pin_;
  int us_;
  bool on_;
  int8_t min, max;                       /* in units of 4 us below and above MIN and MAX_PULSE_WIDTH */
};
#endif
