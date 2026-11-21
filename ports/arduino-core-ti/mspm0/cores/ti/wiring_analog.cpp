/* analogRead on ADC0 (12 bit, VDD reference) and analogWrite on the general-purpose timers (edge-aligned PWM).
   Pin to channel and pin to timer output come from the generated tables in the variant folder. */
#include "Arduino.h"
#include "pins.h"

static int read_bits = 10, write_bits = 8;
static uint32_t pwm_hz = 490;
void analogReadResolution(int bits) { read_bits = bits < 1 ? 1 : bits > 12 ? 12 : bits; }
void analogWriteResolution(int bits) { write_bits = bits < 1 ? 1 : bits > 16 ? 16 : bits; }
void analogReference(uint8_t) {}   /* VDD only */

/* ---------- ADC ---------- */
static bool adc_ready = false;
static void adc_init(void)
{
  static const DL_ADC12_ClockConfig clk = { DL_ADC12_CLOCK_ULPCLK, DL_ADC12_CLOCK_FREQ_RANGE_24_TO_32, DL_ADC12_CLOCK_DIVIDE_8 };
  DL_ADC12_reset(ADC0);
  DL_ADC12_enablePower(ADC0);
  delay_cycles(32);
  DL_ADC12_setClockConfig(ADC0, (DL_ADC12_ClockConfig *)&clk);
  DL_ADC12_setPowerDownMode(ADC0, DL_ADC12_POWER_DOWN_MODE_MANUAL);
  DL_ADC12_setSampleTime0(ADC0, 500);   /* 125 us at the 4 MHz ADC clock */
  adc_ready = true;
}

int analogRead(pin_size_t pin)
{
  int ch;
  if (pin < 8) {   /* analogRead(0..7) means channel n, like an Uno's analogRead(0) */
    static const uint8_t ch_pin[8] = { A0, A1, A2, A3, A4, A5, A6, A7 };
    pin = ch_pin[pin];
  }
  ch = pin_adc_channel(pin);
  if (ch < 0) core_bad_pin(pin);
  if (!adc_ready) adc_init();
  DL_GPIO_initPeripheralAnalogFunction(pin_iomux(pin));
  DL_ADC12_disableConversions(ADC0);
  DL_ADC12_configConversionMem(ADC0, DL_ADC12_MEM_IDX_0, (uint32_t)ch, DL_ADC12_REFERENCE_VOLTAGE_VDDA,
      DL_ADC12_SAMPLE_TIMER_SOURCE_SCOMP0, DL_ADC12_AVERAGING_MODE_DISABLED, DL_ADC12_BURN_OUT_SOURCE_DISABLED,
      DL_ADC12_TRIGGER_MODE_AUTO_NEXT, DL_ADC12_WINDOWS_COMP_MODE_DISABLED);
  DL_ADC12_clearInterruptStatus(ADC0, DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED);
  DL_ADC12_enableConversions(ADC0);
  DL_ADC12_startConversion(ADC0);
  while (!DL_ADC12_getRawInterruptStatus(ADC0, DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED)) ;
  int v = DL_ADC12_getMemResult(ADC0, DL_ADC12_MEM_IDX_0);
  DL_ADC12_stopConversion(ADC0);
  return read_bits >= 12 ? v << (read_bits - 12) : v >> (12 - read_bits);
}

/* ---------- PWM ---------- */
static uint32_t period_ticks(void) { return 1000000UL / pwm_hz; }   /* timer ticks at 1 MHz */
static uint8_t timer_started[6];
static int timer_slot(GPTIMER_Regs *t)
{
  if (t == TIMG8) return 1; if (t == TIMG7) return 2; if (t == TIMG6) return 3;
  if (t == TIMG0) return 4; return 5;
}
static void pwm_timer_start(GPTIMER_Regs *t)
{
  static const DL_Timer_ClockConfig clk = { DL_TIMER_CLOCK_BUSCLK, DL_TIMER_CLOCK_DIVIDE_1, 31 };   /* 32 MHz / 32 */
  DL_Timer_PWMConfig cfg = {};
  cfg.period = period_ticks() - 1;
  cfg.pwmMode = DL_TIMER_PWM_MODE_EDGE_ALIGN_UP;
  cfg.isTimerWithFourCC = false;
  cfg.startTimer = DL_TIMER_STOP;
  DL_Timer_reset(t);
  DL_Timer_enablePower(t);
  delay_cycles(32);
  DL_Timer_setClockConfig(t, (DL_Timer_ClockConfig *)&clk);
  DL_Timer_initPWMMode(t, &cfg);
  DL_Timer_enableClock(t);
}
void analogWriteFrequency(uint32_t hz)
{
  pwm_hz = hz < 16 ? 16 : hz > 100000 ? 100000 : hz;
  for (int i = 1; i < 6; i++) timer_started[i] = 0;   /* timers restart with the new period on the next analogWrite */
}
void analogWrite(pin_size_t pin, int value)
{
  PwmPin p;
  if (!pin_pwm(pin, &p)) {   /* no timer output on this pin: the AVR rule, high above half scale */
    pinMode(pin, OUTPUT);
    digitalWrite(pin, value >= (1 << (write_bits - 1)) ? HIGH : LOW);
    return;
  }
  int slot = timer_slot(p.timer);
  uint32_t maxv = (1UL << write_bits) - 1, v = value < 0 ? 0 : (uint32_t)value > maxv ? maxv : (uint32_t)value;
  uint32_t per = period_ticks();
  uint32_t duty = (uint32_t)(((uint64_t)v * per) / maxv);   /* ticks of high time */
  if (!timer_started[slot]) { pwm_timer_start(p.timer); timer_started[slot] = 1; }
  DL_Timer_setCaptureCompareOutCtl(p.timer, DL_TIMER_CC_OCTL_INIT_VAL_LOW, DL_TIMER_CC_OCTL_INV_OUT_DISABLED,
      DL_TIMER_CC_OCTL_SRC_FUNCVAL, (DL_TIMER_CC_INDEX)p.cc);
  DL_Timer_setCaptCompUpdateMethod(p.timer, DL_TIMER_CC_UPDATE_METHOD_IMMEDIATE, (DL_TIMER_CC_INDEX)p.cc);
  DL_Timer_setCaptureCompareValue(p.timer, per - duty, (DL_TIMER_CC_INDEX)p.cc);
  DL_Timer_setCCPDirection(p.timer, DL_Timer_getCCPDirection(p.timer) | (1UL << p.cc));
  DL_GPIO_initPeripheralOutputFunction(pin_iomux(pin), p.pf);
  DL_GPIO_enableOutput(pin_port(pin), pin_mask(pin));
  DL_Timer_startCounter(p.timer);
}
