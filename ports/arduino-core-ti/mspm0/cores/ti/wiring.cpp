/* GPIO, time, GPIO interrupts and start-up for the Arduino core on the LP-MSPM0G3507.
   Everything is set at run time with DriverLib calls; no SysConfig output is needed. */
#include "Arduino.h"
#include "pins.h"
#include "core_spin.h"
#include <stdlib.h>
#include "pin_tables.h"

volatile uint32_t core_bad_pin_number;
extern "C" void core_bad_pin(uint32_t pin) { core_bad_pin_number = pin; for (;;) __asm volatile("bkpt #0"); }
volatile const char *core_unsupported_what;
extern "C" void core_unsupported(const char *what) { core_unsupported_what = what; for (;;) __asm volatile("bkpt #1"); }

uint32_t pin_iomux(uint32_t pin)
{
  uint8_t n = 0;
  if (pin < 32) n = pincm_a[pin];
  else if (pin < 64) n = pincm_b[pin - 32];
  if (n == 0) core_bad_pin(pin);
  return n - 1;
}

static GPTIMER_Regs *const pwm_timer[6] = { 0, TIMG8, TIMG7, TIMG6, TIMG0, TIMG12 };
bool pin_pwm(uint32_t pin, PwmPin *o)
{
  if (pin >= 64) return false;
  const uint8_t *e = pin < 32 ? (const uint8_t *)&pwm_a[pin] : (const uint8_t *)&pwm_b[pin - 32];
  if (!e[0]) return false;
  o->timer = pwm_timer[e[0]]; o->cc = e[1]; o->pf = e[2];
  return true;
}
static const int8_t adc_ch[64] = {   /* ADC0 channel by pin: PA0..PA31 then PB0..PB31 (A0..A7 = PA27 PA26 PA25 PA24 PB25 PB24 PB20 PA22) */
  -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, 7, -1, 3, 2, 1, 0, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, 6, -1, -1, -1, 5, 4, -1, -1, -1, -1, -1, -1 };
int pin_adc_channel(uint32_t pin) { return pin < 64 ? adc_ch[pin] : -1; }

/* ---------- time: SysTick, 1 ms ---------- */
static volatile uint32_t ms_ticks;
#define SYSTICK_LOAD (F_CPU / 1000 - 1)
extern "C" void SysTick_Handler(void) { ms_ticks++; }
unsigned long millis(void) { return ms_ticks; }
unsigned long micros(void)
{
  uint32_t primask = __get_PRIMASK();
  __disable_irq();
  uint32_t ms = ms_ticks;
  uint32_t v = SysTick->VAL;
  if (SCB->ICSR & SCB_ICSR_PENDSTSET_Msk) { ms++; v = SysTick->VAL; }
  if (!primask) __enable_irq();
  return ms * 1000UL + (SYSTICK_LOAD - v) / (F_CPU / 1000000UL);
}
/* ---------- busy-wait clock for bit-banging with interrupts held off (SoftwareSerial) ----------
   SysTick counts down 32,000 cycles per millisecond and its exception cannot run while interrupts are masked, and
   the exception stays pending once however many milliseconds go by. The spin clock watches the down-counter wrap while
   the caller polls it, so it knows how many milliseconds went by, and core_spin_end() adds the ones the exception will not. */
extern "C" void core_spin_begin(core_spin_t *s)
{
  s->prev = SysTick->VAL;
  s->total = 0;
  s->wraps = 0;
  s->pending_at_entry = (SCB->ICSR & SCB_ICSR_PENDSTSET_Msk) ? 1 : 0;
}
extern "C" uint32_t core_spin_cycles(core_spin_t *s)
{
  uint32_t v = SysTick->VAL;
  if (v <= s->prev) s->total += s->prev - v;
  else { s->total += s->prev + (SYSTICK_LOAD + 1) - v; s->wraps++; }
  s->prev = v;
  return s->total;
}
extern "C" void core_spin_end(core_spin_t *s)
{
  core_spin_cycles(s);
  uint32_t elapsed = s->wraps + s->pending_at_entry;          /* milliseconds that ended while interrupts were off */
  uint32_t delivered = elapsed ? 1 : 0;                        /* the pending exception runs once */
  ms_ticks += elapsed - delivered;
}
void delayMicroseconds(unsigned int us) { if (us) delay_cycles((uint32_t)us * (F_CPU / 1000000UL)); }
void delay(unsigned long ms)
{
  uint32_t start = micros();
  while (ms > 0) {
    yield();
    while (ms > 0 && (micros() - start) >= 1000) { ms--; start += 1000; }
  }
}
extern "C" void yield(void) __attribute__((weak));
extern "C" void yield(void) {}

/* ---------- GPIO ---------- */
void pinMode(pin_size_t pin, PinMode mode)
{
  uint32_t idx = pin_iomux(pin);
  GPIO_Regs *port = pin_port(pin);
  uint32_t mask = pin_mask(pin);
  switch (mode) {
  case INPUT:
  case INPUT_PULLUP:
  case INPUT_PULLDOWN:
    DL_GPIO_initDigitalInputFeatures(idx, DL_GPIO_INVERSION_DISABLE,
        mode == INPUT_PULLUP ? DL_GPIO_RESISTOR_PULL_UP :
        mode == INPUT_PULLDOWN ? DL_GPIO_RESISTOR_PULL_DOWN : DL_GPIO_RESISTOR_NONE,
        DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);
    DL_GPIO_disableOutput(port, mask);
    break;
  case OUTPUT:
    DL_GPIO_initDigitalOutput(idx);
    IOMUX->SECCFG.PINCM[idx] |= IOMUX_PINCM_INENA_ENABLE;   /* digitalRead of an output pin returns the pin level, as on an Uno */
    DL_GPIO_enableOutput(port, mask);
    break;
  case OUTPUT_OPENDRAIN:
    DL_GPIO_initDigitalOutput(idx);
    DL_GPIO_enableHiZ(idx);
    IOMUX->SECCFG.PINCM[idx] |= IOMUX_PINCM_INENA_ENABLE;
    DL_GPIO_enableOutput(port, mask);
    break;
  }
}
void digitalWrite(pin_size_t pin, PinStatus status)
{
  if (pin >= NUM_DIGITAL_PINS) core_bad_pin(pin);
  if (status == LOW) DL_GPIO_clearPins(pin_port(pin), pin_mask(pin));
  else DL_GPIO_setPins(pin_port(pin), pin_mask(pin));
}
PinStatus digitalRead(pin_size_t pin)
{
  if (pin >= NUM_DIGITAL_PINS) core_bad_pin(pin);
  return DL_GPIO_readPins(pin_port(pin), pin_mask(pin)) ? HIGH : LOW;
}
extern "C" volatile uint32_t *core_port_out(uint8_t port) { return &(port ? GPIOB : GPIOA)->DOUT31_0; }
extern "C" volatile uint32_t *core_port_in(uint8_t port)  { return &(port ? GPIOB : GPIOA)->DIN31_0; }
extern "C" volatile uint32_t *core_port_dir(uint8_t port) { return &(port ? GPIOB : GPIOA)->DOE31_0; }

/* ---------- GPIO interrupts (RISING, FALLING, CHANGE) ---------- */
static struct { voidFuncPtrParam fn; void *arg; } isr_tab[64];
static void plain_call(void *f) { ((voidFuncPtr)f)(); }
void attachInterruptParam(pin_size_t pin, voidFuncPtrParam cb, PinStatus mode, void *param)
{
  if (pin >= NUM_DIGITAL_PINS) core_bad_pin(pin);
  if (mode != RISING && mode != FALLING && mode != CHANGE) core_unsupported("attachInterrupt LOW/HIGH");
  GPIO_Regs *port = pin_port(pin);
  uint32_t bit = pin & 31, mask = 1UL << bit;
  uint32_t pol = mode == RISING ? 1 : mode == FALLING ? 2 : 3;
  volatile uint32_t *reg = bit < 16 ? &port->POLARITY15_0 : &port->POLARITY31_16;
  uint32_t sh = (bit & 15) * 2;
  DL_GPIO_disableInterrupt(port, mask);
  isr_tab[pin].fn = cb; isr_tab[pin].arg = param;
  *reg = (*reg & ~(3UL << sh)) | (pol << sh);
  DL_GPIO_clearInterruptStatus(port, mask);
  DL_GPIO_enableInterrupt(port, mask);
  NVIC_EnableIRQ(GPIOA_INT_IRQn);   /* GPIOA and GPIOB share group 1 on this chip */
}
void attachInterrupt(pin_size_t pin, voidFuncPtr cb, PinStatus mode)
{
  attachInterruptParam(pin, plain_call, mode, (void *)cb);
}
void detachInterrupt(pin_size_t pin)
{
  if (pin >= NUM_DIGITAL_PINS) return;
  DL_GPIO_disableInterrupt(pin_port(pin), pin_mask(pin));
  isr_tab[pin].fn = 0;
}
extern "C" void GROUP1_IRQHandler(void)
{
  for (int p = 0; p < 2; p++) {
    GPIO_Regs *port = p ? GPIOB : GPIOA;
    uint32_t st = DL_GPIO_getEnabledInterruptStatus(port, 0xFFFFFFFFUL);
    DL_GPIO_clearInterruptStatus(port, st);
    while (st) {
      uint32_t b = 31 - __builtin_clz(st);
      st &= ~(1UL << b);
      uint32_t pin = p * 32 + b;
      if (isr_tab[pin].fn) isr_tab[pin].fn(isr_tab[pin].arg);
    }
  }
}

/* ---------- random ---------- */
long random(long howbig) { return howbig == 0 ? 0 : rand() % howbig; }
long random(long howsmall, long howbig)
{
  if (howsmall >= howbig) return howsmall;
  return random(howbig - howsmall) + howsmall;
}
void randomSeed(unsigned long seed) { if (seed != 0) srand(seed); }

/* ---------- start-up ---------- */
extern "C" void initVariant(void) __attribute__((weak));
extern "C" void initVariant(void) {}

void init(void)
{
  /* Reset state is SYSOSC at 32 MHz driving MCLK; nothing to change. */
  DL_GPIO_reset(GPIOA);
  DL_GPIO_reset(GPIOB);
  DL_GPIO_enablePower(GPIOA);
  DL_GPIO_enablePower(GPIOB);
  delay_cycles(16);
  SysTick->LOAD = SYSTICK_LOAD;
  SysTick->VAL = 0;
  SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_TICKINT_Msk | SysTick_CTRL_ENABLE_Msk;
}
extern "C" const uint8_t core_analog_pin[NUM_ANALOG_INPUTS] = { A0, A1, A2, A3, A4, A5, A6, A7 };
