#include "Servo.h"

Servo::Servo() { pin_ = -1; us_ = DEFAULT_PULSE_WIDTH; on_ = false; min = 0; max = 0; }
uint8_t Servo::attach(int pin) { return attach(pin, MIN_PULSE_WIDTH, MAX_PULSE_WIDTH); }
uint8_t Servo::attach(int pin, int mn, int mx)
{
  min = (MIN_PULSE_WIDTH - mn) / 4;
  max = (MAX_PULSE_WIDTH - mx) / 4;
  if (!core_pwm_pulse_us(pin, REFRESH_INTERVAL, DEFAULT_PULSE_WIDTH)) return INVALID_SERVO;
  pin_ = pin; us_ = DEFAULT_PULSE_WIDTH; on_ = true;
  return 0;
}
void Servo::detach()
{
  if (!on_) return;
  core_pwm_stop(pin_);
  on_ = false;
}
void Servo::write(int value)
{
  if (value < MIN_PULSE_WIDTH) {
    value = constrain(value, 0, 180);
    value = map(value, 0, 180, MIN_PULSE_WIDTH + min * 4, MAX_PULSE_WIDTH - max * 4);
  }
  writeMicroseconds(value);
}
void Servo::writeMicroseconds(int value)
{
  if (!on_) return;
  value = constrain(value, MIN_PULSE_WIDTH + min * 4, MAX_PULSE_WIDTH - max * 4);
  us_ = value;
  core_pwm_pulse_us(pin_, REFRESH_INTERVAL, value);
}
int Servo::read() { return map(readMicroseconds() + 1, MIN_PULSE_WIDTH + min * 4, MAX_PULSE_WIDTH - max * 4, 0, 180); }
int Servo::readMicroseconds() { return on_ ? us_ : 0; }
bool Servo::attached() { return on_; }
