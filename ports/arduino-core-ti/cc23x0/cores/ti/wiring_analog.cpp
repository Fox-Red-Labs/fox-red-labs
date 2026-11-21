/* analogRead on TI's ADC driver (12 bit, VDDS reference) and analogWrite on TI's PWM driver (LGPT timers).
   The F3 PWM driver gives one output pin per timer and the pin is fixed in the SysConfig output, so analogWrite has
   four PWM pins (see variant.h); any other pin gets the AVR fallback (high above half scale). */
#include "Arduino.h"
extern "C" {
#include <ti/drivers/ADC.h>
#include <ti/drivers/PWM.h>
}
#include "ti_drivers_config.h"

void core_pwm_release(uint32_t pin);
extern "C" void core_bad_pin(uint32_t pin);

static int read_bits = 10, write_bits = 8;
static uint32_t pwm_hz = 490;
void analogReadResolution(int bits) { read_bits = bits < 1 ? 1 : bits > 12 ? 12 : bits; }
void analogWriteResolution(int bits) { write_bits = bits < 1 ? 1 : bits > 16 ? 16 : bits; }
void analogReference(uint8_t) {}   /* VDDS only */

/* ---------- ADC ---------- */
static int adc_index(uint32_t pin)
{
  switch (pin) { case A0: return CONFIG_ADC_0; case A1: return CONFIG_ADC_1; case A2: return CONFIG_ADC_2; case A3: return CONFIG_ADC_3; case A4: return CONFIG_ADC_4; }
  return -1;
}
static bool adc_ready = false;
int analogRead(pin_size_t pin)
{
  int idx = adc_index(pin);
  if (idx < 0) core_bad_pin(pin);
  if (!adc_ready) { ADC_init(); adc_ready = true; }
  ADC_Params p;
  ADC_Params_init(&p);
  ADC_Handle h = ADC_open((uint_least8_t)idx, &p);
  if (!h) return 0;
  uint16_t raw = 0;
  ADC_convert(h, &raw);
  ADC_close(h);
  int v = raw > 4095 ? 4095 : raw;
  return read_bits >= 12 ? v << (read_bits - 12) : v >> (12 - read_bits);
}

/* ---------- PWM ---------- */
static const uint8_t pwm_pin[4] = { 14, 15, 11, 21 };   /* CONFIG_PWM_0 to CONFIG_PWM_3 */
static PWM_Handle pwm_h[4];
static uint32_t pwm_open_hz[4];
static int pwm_slot(uint32_t pin) { for (int i = 0; i < 4; i++) if (pwm_pin[i] == pin) return i; return -1; }
static bool pwm_ready = false;

static bool pwm_open(int s, bool us_units, uint32_t period, uint32_t duty)
{
  if (!pwm_ready) { PWM_init(); pwm_ready = true; }
  PWM_Params p;
  PWM_Params_init(&p);
  p.idleLevel = PWM_IDLE_LOW;
  p.periodUnits = us_units ? PWM_PERIOD_US : PWM_PERIOD_HZ;
  p.periodValue = period;
  p.dutyUnits = us_units ? PWM_DUTY_US : PWM_DUTY_FRACTION;
  p.dutyValue = duty;
  pwm_h[s] = PWM_open((uint_least8_t)s, &p);
  if (!pwm_h[s]) return false;
  PWM_start(pwm_h[s]);
  return true;
}
void core_pwm_release(uint32_t pin)
{
  int s = pwm_slot(pin);
  if (s < 0 || !pwm_h[s]) return;
  PWM_stop(pwm_h[s]);
  PWM_close(pwm_h[s]);
  pwm_h[s] = 0;
}
void core_pwm_stop(uint32_t pin) { core_pwm_release(pin); }
bool core_pwm_pulse_us(uint32_t pin, uint32_t period_us, uint32_t high_us)
{
  int s = pwm_slot(pin);
  if (s < 0) return false;
  if (!pwm_h[s]) return pwm_open(s, true, period_us, high_us);
  return PWM_setDutyAndPeriod(pwm_h[s], high_us, period_us) == PWM_STATUS_SUCCESS || true;
}
void analogWriteFrequency(uint32_t hz)
{
  pwm_hz = hz < 46 ? 46 : hz > 100000 ? 100000 : hz;   /* 46 Hz: the 16-bit timers at prescaler 16 cannot count a longer period */
}
void analogWrite(pin_size_t pin, int value)
{
  if (pin >= NUM_DIGITAL_PINS) core_bad_pin(pin);
  uint32_t maxv = (1UL << write_bits) - 1, v = value < 0 ? 0 : (uint32_t)value > maxv ? maxv : (uint32_t)value;
  int s = pwm_slot(pin);
  if (s < 0) {   /* no timer output on this pin: the AVR rule, high above half scale */
    pinMode(pin, OUTPUT);
    digitalWrite(pin, value >= (1 << (write_bits - 1)) ? HIGH : LOW);
    return;
  }
  uint32_t duty = (uint32_t)(((uint64_t)v * PWM_DUTY_FRACTION_MAX) / maxv);
  if (pwm_h[s] && pwm_open_hz[s] != pwm_hz) core_pwm_release(pin);
  if (!pwm_h[s]) { pwm_open_hz[s] = pwm_hz; pwm_open(s, false, pwm_hz, duty); }
  else PWM_setDuty(pwm_h[s], duty);
}
