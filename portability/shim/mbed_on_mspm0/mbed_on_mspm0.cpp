/* The Mbed API subset in mbed.h, answered with MSPM0 DriverLib on the LP-MSPM0G3507. Shared core: ../mspm0_core (clock, GPIO, UART0).
 * Time: SysTick at 1 ms plus its down-counter gives microseconds. Ticker and Timeout: one TIMA0 one-shot compare at 1 MHz.
 * PWM: TIMG8, 7, 6, 0, 12 through the Arduino core's pin table. ADC: ADC0, 12 bit, VDD reference. */
#include <stdint.h>
#include "mbed.h"
extern "C" {
#include "fr_core.h"
}
#include "ti_msp_dl_config.h"
#include "pin_tables.h"   /* the Arduino core's generated IOMUX and timer-output tables (variants/lp_mspm0g3507) */

namespace mbed {

static inline GPIO_Regs *port_of(int p) { return p < 32 ? GPIOA : GPIOB; }
static inline int bit_of(int p) { return p & 31; }
static inline bool real(int p) { return p >= 0 && p < 64 && fr_pincm(port_of(p), bit_of(p)) >= 0; }

/* ---------- time ---------- */
static volatile uint32_t g_ms;
extern "C" void SysTick_Handler(void) { g_ms++; }
uint32_t mbed_micros32(void) {
  uint32_t pm = __get_PRIMASK(); __disable_irq();
  uint32_t ms = g_ms, v = SysTick->VAL;
  if (SCB->ICSR & SCB_ICSR_PENDSTSET_Msk) { ms++; v = SysTick->VAL; }
  __set_PRIMASK(pm);
  return ms * 1000u + (SysTick->LOAD - v) / (FR_CPUCLK_HZ / 1000000u);
}
us_timestamp_t mbed_micros64(void) {
  static uint32_t hi, last;     /* extends the 32-bit microsecond count; correct while read at least once an hour */
  uint32_t pm = __get_PRIMASK(); __disable_irq();
  uint32_t now = mbed_micros32(); if (now < last) hi++; last = now;
  uint64_t r = ((uint64_t)hi << 32) | now;
  __set_PRIMASK(pm);
  return r;
}
void mbed_sleep_us(uint32_t us) {
  uint32_t t0 = mbed_micros32();
  while ((uint32_t)(mbed_micros32() - t0) < us) { if (us - (uint32_t)(mbed_micros32() - t0) > 2000u) __WFI(); }
}
void ThisThread::sleep_for(uint32_t ms) { mbed_sleep_us(ms * 1000u); }

/* ---------- Ticker and Timeout queue on TIMA0 ---------- */
static mbed_event *g_head;
static bool g_tim_ready;
static void sched_arm(void) {
  if (!g_head) { DL_Timer_stopCounter(TIMA0); return; }
  int32_t d = (int32_t)(g_head->due - mbed_micros32());
  if (d < 2) d = 2;
  if (d > 60000) d = 60000;
  DL_Timer_stopCounter(TIMA0);
  DL_Timer_clearInterruptStatus(TIMA0, DL_TIMER_INTERRUPT_ZERO_EVENT);
  DL_Timer_setLoadValue(TIMA0, (uint32_t)d - 1u);
  DL_Timer_startCounter(TIMA0);
}
static void sched_init(void) {
  if (g_tim_ready) return;
  static const DL_Timer_ClockConfig clk = { DL_TIMER_CLOCK_BUSCLK, DL_TIMER_CLOCK_DIVIDE_1, 31 };   /* 32 MHz / 32 = 1 MHz */
  DL_Timer_TimerConfig cfg = {}; cfg.timerMode = DL_TIMER_TIMER_MODE_ONE_SHOT; cfg.period = 1000; cfg.startTimer = DL_TIMER_STOP;
  DL_Timer_reset(TIMA0); DL_Timer_enablePower(TIMA0); delay_cycles(32);
  DL_Timer_setClockConfig(TIMA0, (DL_Timer_ClockConfig *)&clk);
  DL_Timer_initTimerMode(TIMA0, &cfg);
  DL_Timer_enableInterrupt(TIMA0, DL_TIMER_INTERRUPT_ZERO_EVENT);
  DL_Timer_enableClock(TIMA0);
  NVIC_EnableIRQ(TIMA0_INT_IRQn);
  g_tim_ready = true;
}
static void q_insert(mbed_event *e) {
  mbed_event **pp = &g_head;
  while (*pp && (int32_t)((*pp)->due - e->due) <= 0) pp = &(*pp)->next;
  e->next = *pp; *pp = e; e->queued = true;
}
void mbed_event_add(mbed_event *e, uint32_t delay_us) {
  mbed_hw_init(); sched_init();
  uint32_t pm = __get_PRIMASK(); __disable_irq();
  e->due = mbed_micros32() + (delay_us ? delay_us : 1u);
  q_insert(e); sched_arm();
  __set_PRIMASK(pm);
}
void mbed_event_remove(mbed_event *e) {
  if (!e->queued) return;
  uint32_t pm = __get_PRIMASK(); __disable_irq();
  for (mbed_event **pp = &g_head; *pp; pp = &(*pp)->next) if (*pp == e) { *pp = e->next; break; }
  e->queued = false; if (g_tim_ready) sched_arm();
  __set_PRIMASK(pm);
}
extern "C" void TIMA0_IRQHandler(void) {
  DL_Timer_clearInterruptStatus(TIMA0, DL_TIMER_INTERRUPT_ZERO_EVENT);
  while (g_head && (int32_t)(mbed_micros32() - g_head->due) >= 0) {
    mbed_event *e = g_head; g_head = e->next; e->queued = false;
    if (e->period) { e->due += e->period; if ((int32_t)(mbed_micros32() - e->due) > (int32_t)e->period) e->due = mbed_micros32() + e->period; q_insert(e); }
    e->cb();
  }
  sched_arm();
}

/* ---------- start-up ---------- */
void mbed_hw_init(void) { fr_core_init(); }

/* ---------- digital pins ---------- */
static void pin_in(int p, PinMode m) { if (real(p)) fr_gpio_in(port_of(p), bit_of(p), m == PullUp ? 1 : m == PullDown ? 2 : 0); }
static void pin_out(int p, int v) { if (real(p)) fr_gpio_out(port_of(p), bit_of(p), v); }
static int pin_read(int p) { return real(p) ? (DL_GPIO_readPins(port_of(p), 1u << bit_of(p)) ? 1 : 0) : 0; }
static void pin_set(int p, int v) { if (!real(p)) return; if (v) DL_GPIO_setPins(port_of(p), 1u << bit_of(p)); else DL_GPIO_clearPins(port_of(p), 1u << bit_of(p)); }
/* S2 (PB21) goes to ground and has no pull-up on the board: the layer's default mode for it is PullUp */
static PinMode default_mode(int p) { return p == PB_21 ? PullUp : PullNone; }

DigitalOut::DigitalOut(PinName pin, int value) : _p(real(pin) ? pin : NC), _v(value ? 1 : 0) { mbed_hw_init(); pin_out(_p, _v); }
void DigitalOut::write(int v) { _v = v ? 1 : 0; pin_set(_p, _v); }
int DigitalOut::read() { return _p == NC ? 0 : (int)((port_of(_p)->DOUT31_0 >> bit_of(_p)) & 1u); }   /* the output latch, as on the classic targets */

DigitalIn::DigitalIn(PinName pin) : _p(real(pin) ? pin : NC) { mbed_hw_init(); pin_in(_p, default_mode(_p)); }
DigitalIn::DigitalIn(PinName pin, PinMode m) : _p(real(pin) ? pin : NC) { mbed_hw_init(); pin_in(_p, m); }
int DigitalIn::read() { return pin_read(_p); }
void DigitalIn::mode(PinMode m) { pin_in(_p, m); }

DigitalInOut::DigitalInOut(PinName pin) : _p(real(pin) ? pin : NC), _v(0), _m(PullNone) { mbed_hw_init(); pin_in(_p, _m); }
DigitalInOut::DigitalInOut(PinName pin, PinDirection d, PinMode m, int v) : _p(real(pin) ? pin : NC), _v(v ? 1 : 0), _m(m) {
  mbed_hw_init(); if (d == PIN_OUTPUT) pin_out(_p, _v); else pin_in(_p, _m);
}
void DigitalInOut::write(int v) { _v = v ? 1 : 0; pin_set(_p, _v); }
int DigitalInOut::read() { return pin_read(_p); }
void DigitalInOut::output() { pin_out(_p, _v); }
void DigitalInOut::input() { pin_in(_p, _m); }
void DigitalInOut::mode(PinMode m) { _m = m; if (_p != NC && !(port_of(_p)->DOE31_0 & (1u << bit_of(_p)))) pin_in(_p, _m); }

BusOut::BusOut(PinName p0, PinName p1, PinName p2, PinName p3, PinName p4, PinName p5, PinName p6, PinName p7,
               PinName p8, PinName p9, PinName p10, PinName p11, PinName p12, PinName p13, PinName p14, PinName p15) : _n(0) {
  mbed_hw_init();
  PinName a[16] = { p0, p1, p2, p3, p4, p5, p6, p7, p8, p9, p10, p11, p12, p13, p14, p15 };
  for (int i = 0; i < 16; i++) { _p[i] = a[i]; if (a[i] != NC) { _n = i + 1; pin_out(a[i], 0); } }
}
void BusOut::write(int value) { for (int i = 0; i < _n; i++) if (_p[i] != NC) pin_set(_p[i], (value >> i) & 1); }
int BusOut::read() { int v = 0; for (int i = 0; i < _n; i++) if (_p[i] != NC) v |= pin_read(_p[i]) << i; return v; }

/* ---------- InterruptIn: GPIOA and GPIOB share GROUP1 ---------- */
static InterruptIn *g_irq[64];
InterruptIn::InterruptIn(PinName pin) : _p(real(pin) ? pin : NC) { mbed_hw_init(); pin_in(_p, default_mode(_p)); }
InterruptIn::InterruptIn(PinName pin, PinMode m) : _p(real(pin) ? pin : NC) { mbed_hw_init(); pin_in(_p, m); }
InterruptIn::~InterruptIn() { disable_irq(); if (_p != NC) g_irq[_p] = 0; }
int InterruptIn::read() { return pin_read(_p); }
void InterruptIn::mode(PinMode m) { pin_in(_p, m); }
void InterruptIn::arm() {
  if (_p == NC) return;
  g_irq[_p] = this;
  int edge = (_rise ? 1 : 0) | (_fall ? 2 : 0);
  GPIO_Regs *g = port_of(_p); int b = bit_of(_p);
  volatile uint32_t *pol = b < 16 ? &g->POLARITY15_0 : &g->POLARITY31_16; int sh = (b & 15) * 2;
  *pol = (*pol & ~(3u << sh)) | ((uint32_t)edge << sh);
  DL_GPIO_clearInterruptStatus(g, 1u << b);
  if (edge) { DL_GPIO_enableInterrupt(g, 1u << b); NVIC_EnableIRQ(GPIOA_INT_IRQn); } else DL_GPIO_disableInterrupt(g, 1u << b);
}
void InterruptIn::enable_irq() { if (_p != NC) { DL_GPIO_clearInterruptStatus(port_of(_p), 1u << bit_of(_p)); DL_GPIO_enableInterrupt(port_of(_p), 1u << bit_of(_p)); } }
void InterruptIn::disable_irq() { if (_p != NC) DL_GPIO_disableInterrupt(port_of(_p), 1u << bit_of(_p)); }
extern "C" void GROUP1_IRQHandler(void) {
  for (int pi = 0; pi < 2; pi++) {
    GPIO_Regs *g = pi ? GPIOB : GPIOA;
    uint32_t st = DL_GPIO_getEnabledInterruptStatus(g, 0xFFFFFFFFu);
    if (!st) continue;
    DL_GPIO_clearInterruptStatus(g, st);
    for (int b = 0; b < 32; b++) if (st & (1u << b)) {
      InterruptIn *x = g_irq[pi * 32 + b];
      if (!x) continue;
      if (pin_read(pi * 32 + b)) { if (x->_rise_cb()) x->_rise_cb()(); } else if (x->_fall_cb()) x->_fall_cb()();
    }
  }
}

/* ---------- AnalogIn: ADC0, 12 bit ---------- */
static const int8_t adc_ch[64] = {
  -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, 7, -1, 3, 2, 1, 0, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, 6, -1, -1, -1, 5, 4, -1, -1, -1, -1, -1, -1 };
static bool adc_ready;
AnalogIn::AnalogIn(PinName pin, float vref) : _p((int)pin >= 0 && (int)pin < 64 && adc_ch[(int)pin] >= 0 ? pin : NC), _vref(vref) { mbed_hw_init(); }
uint16_t AnalogIn::read_u16() {
  if (_p == NC) return 0;
  if (!adc_ready) {
    static const DL_ADC12_ClockConfig clk = { DL_ADC12_CLOCK_ULPCLK, DL_ADC12_CLOCK_FREQ_RANGE_24_TO_32, DL_ADC12_CLOCK_DIVIDE_8 };
    DL_ADC12_reset(ADC0); DL_ADC12_enablePower(ADC0); delay_cycles(32);
    DL_ADC12_setClockConfig(ADC0, (DL_ADC12_ClockConfig *)&clk);
    DL_ADC12_setPowerDownMode(ADC0, DL_ADC12_POWER_DOWN_MODE_MANUAL);
    DL_ADC12_setSampleTime0(ADC0, 500);
    adc_ready = true;
  }
  DL_GPIO_initPeripheralAnalogFunction(fr_pincm(port_of(_p), bit_of(_p)));
  DL_ADC12_disableConversions(ADC0);
  DL_ADC12_configConversionMem(ADC0, DL_ADC12_MEM_IDX_0, (uint32_t)adc_ch[_p], DL_ADC12_REFERENCE_VOLTAGE_VDDA,
      DL_ADC12_SAMPLE_TIMER_SOURCE_SCOMP0, DL_ADC12_AVERAGING_MODE_DISABLED, DL_ADC12_BURN_OUT_SOURCE_DISABLED,
      DL_ADC12_TRIGGER_MODE_AUTO_NEXT, DL_ADC12_WINDOWS_COMP_MODE_DISABLED);
  DL_ADC12_clearInterruptStatus(ADC0, DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED);
  DL_ADC12_enableConversions(ADC0);
  DL_ADC12_startConversion(ADC0);
  while (!DL_ADC12_getRawInterruptStatus(ADC0, DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED)) { }
  uint32_t v = DL_ADC12_getMemResult(ADC0, DL_ADC12_MEM_IDX_0);
  DL_ADC12_stopConversion(ADC0);
  return (uint16_t)((v << 4) | (v >> 8));
}

/* ---------- PwmOut: edge-aligned PWM, one period per timer (pins on the same timer share it) ---------- */
struct MbedPwmPin { GPTIMER_Regs *timer; uint8_t cc, pf; };
static bool pwm_lookup(int pin, MbedPwmPin *o) {
  GPTIMER_Regs *const tm[6] = { 0, TIMG8, TIMG7, TIMG6, TIMG0, TIMG12 };
  if (pin < 0 || pin >= 64) return false;
  const uint8_t *e = pin < 32 ? (const uint8_t *)&pwm_a[pin] : (const uint8_t *)&pwm_b[pin - 32];
  if (!e[0]) return false;
  o->timer = tm[e[0]]; o->cc = e[1]; o->pf = e[2]; return true;
}
static struct { uint32_t per_us, ticks; } g_pt[6];   /* per-timer slot: configured period and its tick count */
static int slot_of(GPTIMER_Regs *t) { return t == TIMG8 ? 1 : t == TIMG7 ? 2 : t == TIMG6 ? 3 : t == TIMG0 ? 4 : 5; }
static uint32_t pwm_start(GPTIMER_Regs *t, uint32_t per_us) {
  /* 32 MHz bus clock, divide 1 or 8, prescale 1..256: the finest tick that still fits a 16-bit period */
  uint32_t div = 1, ps = 1;
  for (int pass = 0; pass < 2; pass++) {
    div = pass ? 8 : 1;
    ps = (uint32_t)(((uint64_t)per_us * (FR_CPUCLK_HZ / 1000000u)) / (div * 65535ull)) + 1;
    if (ps <= 256) break;
  }
  if (ps > 256) ps = 256;
  DL_Timer_ClockConfig clk = { DL_TIMER_CLOCK_BUSCLK, div == 8 ? DL_TIMER_CLOCK_DIVIDE_8 : DL_TIMER_CLOCK_DIVIDE_1, (uint8_t)(ps - 1) };
  uint32_t f = FR_CPUCLK_HZ / (div * ps);
  uint32_t ticks = (uint32_t)(((uint64_t)per_us * f) / 1000000ull);
  if (ticks < 2) ticks = 2;
  if (ticks > 65535) ticks = 65535;
  DL_Timer_PWMConfig cfg = {}; cfg.period = ticks - 1; cfg.pwmMode = DL_TIMER_PWM_MODE_EDGE_ALIGN_UP; cfg.isTimerWithFourCC = false; cfg.startTimer = DL_TIMER_STOP;
  DL_Timer_reset(t); DL_Timer_enablePower(t); delay_cycles(32);
  DL_Timer_setClockConfig(t, &clk);
  DL_Timer_initPWMMode(t, &cfg);
  DL_Timer_enableClock(t);
  return ticks;
}
PwmOut::PwmOut(PinName pin) : _p(pin), _per_us(20000), _pw_us(0) { mbed_hw_init(); apply(); }
void PwmOut::apply() {
  MbedPwmPin p;
  if (!pwm_lookup(_p, &p)) { if (real(_p)) { pin_out(_p, 0); pin_set(_p, _pw_us * 2 >= _per_us); } return; }   /* no timer output: high above half scale */
  int s = slot_of(p.timer);
  if (g_pt[s].per_us != _per_us) { g_pt[s].ticks = pwm_start(p.timer, _per_us); g_pt[s].per_us = _per_us; }
  uint32_t per = g_pt[s].ticks, pw = _pw_us > _per_us ? _per_us : _pw_us;
  uint32_t duty = (uint32_t)(((uint64_t)pw * per) / _per_us);
  DL_Timer_setCaptureCompareOutCtl(p.timer, DL_TIMER_CC_OCTL_INIT_VAL_LOW, DL_TIMER_CC_OCTL_INV_OUT_DISABLED, DL_TIMER_CC_OCTL_SRC_FUNCVAL, (DL_TIMER_CC_INDEX)p.cc);
  DL_Timer_setCaptCompUpdateMethod(p.timer, DL_TIMER_CC_UPDATE_METHOD_IMMEDIATE, (DL_TIMER_CC_INDEX)p.cc);
  /* initPWMMode sets the output high at zero and low at the compare match (CCACT reads 0x401): high time = compare value */
  DL_Timer_setCaptureCompareValue(p.timer, pw >= _per_us ? per + 1u : duty, (DL_TIMER_CC_INDEX)p.cc);
  DL_Timer_setCCPDirection(p.timer, DL_Timer_getCCPDirection(p.timer) | (1UL << p.cc));
  DL_GPIO_initPeripheralOutputFunction(fr_pincm(port_of(_p), bit_of(_p)), p.pf);
  DL_GPIO_enableOutput(port_of(_p), 1u << bit_of(_p));
  DL_Timer_startCounter(p.timer);
}
void PwmOut::period_us(int us) { uint32_t old = _per_us; _per_us = us < 2 ? 2u : (uint32_t)us; _pw_us = (uint32_t)(((uint64_t)_pw_us * _per_us) / old); apply(); }   /* keeps the duty fraction */
void PwmOut::pulsewidth_us(int us) { _pw_us = us < 0 ? 0u : (uint32_t)us; apply(); }
void PwmOut::write(float v) { if (v < 0) v = 0; if (v > 1) v = 1; _pw_us = (uint32_t)(v * (float)_per_us); apply(); }
float PwmOut::read() { return (float)_pw_us / (float)_per_us; }

/* ---------- serial on UART0 ---------- */
static uint8_t g_rx[256]; static volatile uint16_t g_rh, g_rt;
static Callback<void()> g_rx_cb;
static fr_uart_cfg_t g_cfg = { 9600, 0, 0, 0, 0 };
bool g_uart_ready;
void uart_start(void) {
  mbed_hw_init();
  fr_uart0_init(&g_cfg);
  DL_UART_Main_enableInterrupt(UART0, DL_UART_MAIN_INTERRUPT_RX);
  NVIC_EnableIRQ(UART0_INT_IRQn);
  g_uart_ready = true;
  setvbuf(stdout, NULL, _IONBF, 0);
}
extern "C" void UART0_IRQHandler(void) {
  uint8_t b;
  while (fr_uart0_get(&b)) { uint16_t n = (g_rh + 1) & 255; if (n != g_rt) { g_rx[g_rh] = b; g_rh = n; } }
  DL_UART_Main_clearInterruptStatus(UART0, 0xFFFFFFFFu);
  if (g_rx_cb) g_rx_cb();
}
static int rx_get(uint8_t *b) { if (g_rt == g_rh) return 0; *b = g_rx[g_rt]; g_rt = (g_rt + 1) & 255; return 1; }
SerialBase::SerialBase(PinName, PinName, int baud_rate) : _blocking(true) { g_cfg.baud = (uint32_t)baud_rate; uart_start(); }
void SerialBase::baud(int rate) { g_cfg.baud = (uint32_t)rate; uart_start(); }
void SerialBase::format(int bits, Parity parity, int stop) {
  g_cfg.bits7 = bits == 7; g_cfg.parity = parity == Even ? 1 : parity == Odd ? 2 : 0; g_cfg.two_stop = stop == 2; uart_start();
}
int SerialBase::readable() { return g_rt != g_rh; }
void SerialBase::attach(Callback<void()> cb, IrqType type) { if (type == RxIrq) g_rx_cb = cb; }
int SerialBase::read(void *buf, size_t len) {
  uint8_t *p = (uint8_t *)buf; size_t n = 0;
  if (_blocking) while (g_rt == g_rh) __WFI();
  while (n < len && rx_get(p + n)) n++;
  return n ? (int)n : (_blocking ? 0 : -11);   /* -11: nothing yet, like EAGAIN */
}
int SerialBase::write(const void *buf, size_t len) { if (!g_uart_ready) uart_start(); const uint8_t *p = (const uint8_t *)buf; for (size_t i = 0; i < len; i++) fr_uart0_put(p[i]); return (int)len; }
int RawSerial::putc(int c) { uint8_t b = (uint8_t)c; write(&b, 1); return c; }
int RawSerial::getc() { uint8_t b; while (!rx_get(&b)) __WFI(); return b; }
int RawSerial::puts(const char *s) { return write(s, strlen(s)); }
int RawSerial::printf(const char *fmt, ...) {
  char buf[256]; va_list ap; va_start(ap, fmt); int n = vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
  if (n > (int)sizeof buf - 1) n = sizeof buf - 1;
  if (n > 0) write(buf, (size_t)n);
  return n;
}

}  /* namespace mbed */

/* printf, puts and putchar go to the same port (UART0 at 9600 baud unless a serial object changed it) */
extern "C" int write(int fd, const char *buf, unsigned n) {
  (void)fd;
  if (!mbed::g_uart_ready) mbed::uart_start();
  for (unsigned i = 0; i < n; i++) fr_uart0_put((uint8_t)buf[i]);
  return (int)n;
}
