/* Servo pulses from one timer: TIMA1 runs at 1 MHz as a one-shot that is re-armed from its own interrupt.
   Each 20 ms frame is cut into eight 2.5 ms slots; the servo in a slot goes high at the start of its slot and
   low when its pulse ends, so pulses never overlap and any pin works. */
#include "Servo.h"
#include <ti/driverlib/driverlib.h>
#include <ti/devices/msp/msp.h>
#define T TIMA1
static struct S { int8_t pin; uint16_t us; bool on; } servos[MAX_SERVOS];
static uint8_t slot = 0;
static bool pulse_phase = false;   /* false: next event raises the pin of this slot; true: next event lowers it */
static bool timer_running = false;
#define SLOT_US (REFRESH_INTERVAL / MAX_SERVOS)

/* TIMA1 free-runs down from 65535 at 1 MHz (period 65.5 ms). CC0 is a compare: an interrupt fires when the counter
   reaches the compare value, and the next compare value is the last one minus the next interval, so latency in the
   handler never adds to a pulse. */
static uint16_t cc;
static void next_event(uint32_t us)
{
  cc = (uint16_t)(cc - us);
  DL_Timer_setCaptureCompareValue(T, cc, DL_TIMER_CC_0_INDEX);
}

extern "C" void TIMA1_IRQHandler(void)
{
  DL_Timer_clearInterruptStatus(T, DL_TIMER_INTERRUPT_CC0_DN_EVENT);
  S &s = servos[slot];
  if (!pulse_phase) {
    if (s.on && s.pin >= 0) {
      DL_GPIO_setPins(s.pin < 32 ? GPIOA : GPIOB, 1UL << (s.pin & 31));
      pulse_phase = true;
      next_event(s.us);
      return;
    }
    slot = (slot + 1) % MAX_SERVOS;   /* empty slot: wait it out */
    next_event(SLOT_US);
    return;
  }
  DL_GPIO_clearPins(s.pin < 32 ? GPIOA : GPIOB, 1UL << (s.pin & 31));
  pulse_phase = false;
  uint16_t spent = s.us;
  slot = (slot + 1) % MAX_SERVOS;
  next_event(SLOT_US > spent ? SLOT_US - spent : 1);
}

static void timer_start(void)
{
  static const DL_Timer_ClockConfig clk = { DL_TIMER_CLOCK_BUSCLK, DL_TIMER_CLOCK_DIVIDE_1, 31 };   /* 1 MHz */
  DL_Timer_TimerConfig cfg = {};
  cfg.period = 65535;
  cfg.timerMode = DL_TIMER_TIMER_MODE_PERIODIC;
  cfg.startTimer = DL_TIMER_STOP;
  DL_Timer_reset(T);
  DL_Timer_enablePower(T);
  delay_cycles(32);
  DL_Timer_setClockConfig(T, (DL_Timer_ClockConfig *)&clk);
  DL_Timer_initTimerMode(T, &cfg);
  DL_Timer_setCaptureCompareCtl(T, DL_TIMER_CC_MODE_COMPARE, 0, DL_TIMER_CC_0_INDEX);
  slot = 0;
  pulse_phase = false;
  cc = 65535;
  next_event(1000);
  DL_Timer_clearInterruptStatus(T, DL_TIMER_INTERRUPT_CC0_DN_EVENT);
  DL_Timer_enableInterrupt(T, DL_TIMER_INTERRUPT_CC0_DN_EVENT);
  DL_Timer_enableClock(T);
  NVIC_EnableIRQ(TIMA1_INT_IRQn);
  DL_Timer_startCounter(T);
  timer_running = true;
}

Servo::Servo() { index = INVALID_SERVO; min = 0; max = 0; }
uint8_t Servo::attach(int pin) { return attach(pin, MIN_PULSE_WIDTH, MAX_PULSE_WIDTH); }
uint8_t Servo::attach(int pin, int mn, int mx)
{
  if (index == INVALID_SERVO) {
    for (uint8_t i = 0; i < MAX_SERVOS; i++) if (!servos[i].on) { index = i; break; }
    if (index == INVALID_SERVO) return INVALID_SERVO;
  }
  pinMode(pin, OUTPUT);
  digitalWrite(pin, LOW);
  min = (MIN_PULSE_WIDTH - mn) / 4;
  max = (MAX_PULSE_WIDTH - mx) / 4;
  servos[index].pin = pin;
  servos[index].us = DEFAULT_PULSE_WIDTH;
  servos[index].on = true;
  if (!timer_running) timer_start();
  return index;
}
void Servo::detach()
{
  if (index == INVALID_SERVO) return;
  servos[index].on = false;
  digitalWrite(servos[index].pin, LOW);
  index = INVALID_SERVO;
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
  if (index == INVALID_SERVO) return;
  value = constrain(value, MIN_PULSE_WIDTH + min * 4, MAX_PULSE_WIDTH - max * 4);
  servos[index].us = value;
}
int Servo::read() { return map(readMicroseconds() + 1, MIN_PULSE_WIDTH + min * 4, MAX_PULSE_WIDTH - max * 4, 0, 180); }
int Servo::readMicroseconds() { return index == INVALID_SERVO ? 0 : servos[index].us; }
bool Servo::attached() { return index != INVALID_SERVO && servos[index].on; }
