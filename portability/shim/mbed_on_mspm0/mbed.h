/* Mbed 2 / Mbed OS 5 and 6 bare-metal API subset on the LP-MSPM0G3507, answered with MSPM0 DriverLib (see README.md).
 * Include this instead of Arm's mbed.h; a classic lab program then builds with no change. Pin names are at the end of the file.
 * Not covered: RTOS threads, mutexes, queues, event queues, networking, SPI, I2C, CAN, file systems, deep sleep, watchdog. */
#ifndef MBED_ON_MSPM0_H
#define MBED_ON_MSPM0_H
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <chrono>
#include <type_traits>

/* The API level this header answers, so programs that print a version still compile. It is not an Mbed OS release. */
#define MBED_MAJOR_VERSION 6
#define MBED_MINOR_VERSION 17
#define MBED_PATCH_VERSION 0
#define MBED_ON_MSPM0 1

typedef uint64_t us_timestamp_t;

namespace mbed {

/* ---------- pin names: 32 * port + bit, PA0 = 0, PB0 = 32 ---------- */
}
typedef enum {
  PA_0 = 0, PA_1, PA_2, PA_3, PA_4, PA_5, PA_6, PA_7, PA_8, PA_9, PA_10, PA_11, PA_12, PA_13, PA_14, PA_15,
  PA_16, PA_17, PA_18, PA_19, PA_20, PA_21, PA_22, PA_23, PA_24, PA_25, PA_26, PA_27, PA_28, PA_29, PA_30, PA_31,
  PB_0 = 32, PB_1, PB_2, PB_3, PB_4, PB_5, PB_6, PB_7, PB_8, PB_9, PB_10, PB_11, PB_12, PB_13, PB_14, PB_15,
  PB_16, PB_17, PB_18, PB_19, PB_20, PB_21, PB_22, PB_23, PB_24, PB_25, PB_26, PB_27,
  /* on-board parts */
  LED1 = PA_0, LED2 = PB_26, LED3 = PB_27, LED4 = PB_22,
  LED_RED = PB_26, LED_GREEN = PB_27, LED_BLUE = PB_22,
  BUTTON1 = PB_21, USER_BUTTON = PB_21, SW2 = PB_21, SW3 = PA_18,
  USBTX = PA_10, USBRX = PA_11, CONSOLE_TX = PA_10, CONSOLE_RX = PA_11,
  /* a small BoosterPack header map, see README.md */
  A0 = PA_27, A1 = PA_26, A2 = PA_25, A3 = PA_24, A4 = PB_25, A5 = PB_24,
  D0 = PA_9, D1 = PA_8, D2 = PB_0, D3 = PB_7, D4 = PB_8, D5 = PB_16, D6 = PB_17, D7 = PB_12,
  D8 = PB_4, D9 = PB_1, D10 = PB_13, D11 = PB_20, D12 = PB_9, D13 = PB_6, D14 = PB_3, D15 = PB_2,
  p5 = PB_8, p6 = PB_7, p7 = PB_9, p8 = PB_6, p9 = PA_8, p10 = PA_9, p11 = PB_0, p12 = PB_1, p13 = PB_4, p14 = PB_13,
  p15 = PA_27, p16 = PA_26, p17 = PA_25, p18 = PA_24, p19 = PB_25, p20 = PB_24,
  p21 = PB_16, p22 = PB_7, p23 = PB_6, p27 = PB_2, p28 = PB_3, p30 = PB_20,
  PTB18 = PB_26, PTB19 = PB_27, PTD1 = PB_22,
  SDA = PB_3, SCL = PB_2, SPI_MOSI = PB_8, SPI_MISO = PB_7, SPI_SCK = PB_9,
  NC = -1
} PinName;

/* Programs test for a pin name with #ifdef, so every board name is also a macro that expands to itself */
#define LED1 LED1
#define LED2 LED2
#define LED3 LED3
#define LED4 LED4
#define LED_RED LED_RED
#define LED_GREEN LED_GREEN
#define LED_BLUE LED_BLUE
#define BUTTON1 BUTTON1
#define USER_BUTTON USER_BUTTON
#define SW2 SW2
#define SW3 SW3
#define USBTX USBTX
#define USBRX USBRX
#define CONSOLE_TX CONSOLE_TX
#define CONSOLE_RX CONSOLE_RX
#define A0 A0
#define A1 A1
#define A2 A2
#define A3 A3
#define A4 A4
#define A5 A5
#define D0 D0
#define D1 D1
#define D2 D2
#define D3 D3
#define D4 D4
#define D5 D5
#define D6 D6
#define D7 D7
#define D8 D8
#define D9 D9
#define D10 D10
#define D11 D11
#define D12 D12
#define D13 D13
#define D14 D14
#define D15 D15
#define PTB18 PTB18
#define PTB19 PTB19
#define PTD1 PTD1

typedef enum { PIN_INPUT, PIN_OUTPUT } PinDirection;
typedef enum { PullNone = 0, PullUp = 1, PullDown = 2, PullDefault = PullNone } PinMode;

namespace mbed {

/* ---------- Callback ---------- */
template <typename F> class Callback;
template <typename R, typename... A> class Callback<R(A...)> {
  typedef R (*call_t)(const void *, A...);
  call_t _call;
  alignas(void *) unsigned char _s[3 * sizeof(void *)];
  template <typename F> static R invoke(const void *s, A... a) { return (*(F *)const_cast<void *>(s))(a...); }
  template <typename T> struct Mem { T *o; R (T::*m)(A...); };
  template <typename T> static R invoke_mem(const void *s, A... a) { const Mem<T> *x = (const Mem<T> *)s; return (x->o->*x->m)(a...); }
public:
  Callback() : _call(nullptr) { }
  Callback(std::nullptr_t) : _call(nullptr) { }
  template <typename F, typename = typename std::enable_if<!std::is_same<typename std::decay<F>::type, Callback>::value>::type>
  Callback(F f) { static_assert(sizeof(F) <= sizeof(_s), "functor too large"); memcpy(_s, &f, sizeof(F)); _call = &invoke<F>; }
  template <typename T> Callback(T *obj, R (T::*m)(A...)) {
    Mem<T> x = { obj, m }; static_assert(sizeof(x) <= sizeof(_s), "member pointer too large"); memcpy(_s, &x, sizeof(x)); _call = &invoke_mem<T>;
  }
  R operator()(A... a) const { return _call(_s, a...); }
  explicit operator bool() const { return _call != nullptr; }
};
template <typename R, typename... A> Callback<R(A...)> callback(R (*f)(A...)) { return Callback<R(A...)>(f); }
template <typename T, typename R, typename... A> Callback<R(A...)> callback(T *o, R (T::*m)(A...)) { return Callback<R(A...)>(o, m); }

/* ---------- time ---------- */
uint32_t mbed_micros32(void);
us_timestamp_t mbed_micros64(void);
void mbed_sleep_us(uint32_t us);
namespace ThisThread {
  void sleep_for(uint32_t ms);
  inline void sleep_for(std::chrono::duration<uint32_t, std::milli> d) { sleep_for((uint32_t)d.count()); }
  inline void yield() { }
}
inline void thread_sleep_for(uint32_t ms) { ThisThread::sleep_for(ms); }
inline void wait_us(int us) { if (us > 0) mbed_sleep_us((uint32_t)us); }
inline void wait_ms(int ms) { if (ms > 0) mbed_sleep_us((uint32_t)ms * 1000u); }
inline void wait(float s) { if (s > 0) mbed_sleep_us((uint32_t)(s * 1000000.0f)); }

/* ---------- digital pins ---------- */
void mbed_hw_init(void);
class DigitalOut {
  PinName _p; int _v;
public:
  DigitalOut(PinName pin, int value = 0);
  void write(int v);
  int read();
  int is_connected() const { return _p != NC; }
  DigitalOut &operator=(int v) { write(v); return *this; }
  DigitalOut &operator=(DigitalOut &o) { write(o.read()); return *this; }
  operator int() { return read(); }
};
class DigitalIn {
  PinName _p;
public:
  DigitalIn(PinName pin);
  DigitalIn(PinName pin, PinMode mode);
  int read();
  void mode(PinMode m);
  int is_connected() const { return _p != NC; }
  operator int() { return read(); }
};
class DigitalInOut {
  PinName _p; int _v; PinMode _m;
public:
  DigitalInOut(PinName pin);
  DigitalInOut(PinName pin, PinDirection direction, PinMode mode, int value);
  void write(int v);
  int read();
  void output();
  void input();
  void mode(PinMode m);
  int is_connected() const { return _p != NC; }
  DigitalInOut &operator=(int v) { write(v); return *this; }
  operator int() { return read(); }
};
class BusOut {
  PinName _p[16]; int _n;
public:
  BusOut(PinName p0, PinName p1 = NC, PinName p2 = NC, PinName p3 = NC, PinName p4 = NC, PinName p5 = NC, PinName p6 = NC, PinName p7 = NC,
         PinName p8 = NC, PinName p9 = NC, PinName p10 = NC, PinName p11 = NC, PinName p12 = NC, PinName p13 = NC, PinName p14 = NC, PinName p15 = NC);
  void write(int value);
  int read();
  BusOut &operator=(int v) { write(v); return *this; }
  operator int() { return read(); }
};
class InterruptIn {
  PinName _p; Callback<void()> _rise, _fall;
  void arm();
public:
  InterruptIn(PinName pin);
  InterruptIn(PinName pin, PinMode mode);
  ~InterruptIn();
  int read();
  void mode(PinMode m);
  void rise(Callback<void()> cb) { _rise = cb; arm(); }
  void fall(Callback<void()> cb) { _fall = cb; arm(); }
  template <typename T, typename M> void rise(T *o, M m) { rise(Callback<void()>(o, m)); }
  template <typename T, typename M> void fall(T *o, M m) { fall(Callback<void()>(o, m)); }
  void enable_irq();
  void disable_irq();
  operator int() { return read(); }
  Callback<void()> &_rise_cb() { return _rise; }
  Callback<void()> &_fall_cb() { return _fall; }
};

/* ---------- analog and PWM ---------- */
class AnalogIn {
  PinName _p; float _vref;
public:
  AnalogIn(PinName pin, float vref = 3.3f);
  uint16_t read_u16();
  float read() { return (float)read_u16() / 65535.0f; }
  float read_voltage() { return read() * _vref; }
  operator float() { return read(); }
};
class PwmOut {
  PinName _p; uint32_t _per_us, _pw_us;
  void apply();
public:
  PwmOut(PinName pin);
  void write(float value);
  float read();
  void period(float seconds) { period_us((int)(seconds * 1000000.0f)); }
  void period_ms(int ms) { period_us(ms * 1000); }
  void period_us(int us);
  void pulsewidth(float seconds) { pulsewidth_us((int)(seconds * 1000000.0f)); }
  void pulsewidth_ms(int ms) { pulsewidth_us(ms * 1000); }
  void pulsewidth_us(int us);
  PwmOut &operator=(float v) { write(v); return *this; }
  PwmOut &operator=(PwmOut &o) { write(o.read()); return *this; }
  operator float() { return read(); }
};

/* ---------- Timer, Ticker, Timeout ---------- */
class Timer {
  us_timestamp_t _start, _acc; bool _on;
public:
  Timer() : _start(0), _acc(0), _on(false) { }
  void start() { if (!_on) { _start = mbed_micros64(); _on = true; } }
  void stop() { if (_on) { _acc += mbed_micros64() - _start; _on = false; } }
  void reset() { _acc = 0; _start = mbed_micros64(); }
  std::chrono::microseconds elapsed_time() { return std::chrono::microseconds((long long)(_acc + (_on ? mbed_micros64() - _start : 0))); }
  int read_us() { return (int)elapsed_time().count(); }
  int read_ms() { return (int)(elapsed_time().count() / 1000); }
  float read() { return (float)elapsed_time().count() / 1000000.0f; }
  operator float() { return read(); }
};
struct mbed_event { mbed_event *next; uint32_t due, period; Callback<void()> cb; bool queued; };
void mbed_event_add(mbed_event *e, uint32_t delay_us);
void mbed_event_remove(mbed_event *e);
class Ticker {
  mbed_event _e;
public:
  Ticker() { _e.queued = false; }
  ~Ticker() { detach(); }
  void attach_us(Callback<void()> cb, us_timestamp_t us) { detach(); _e.cb = cb; _e.period = (uint32_t)us; mbed_event_add(&_e, (uint32_t)us); }
  void attach(Callback<void()> cb, std::chrono::microseconds t) { attach_us(cb, (us_timestamp_t)t.count()); }
  void attach(Callback<void()> cb, float seconds) { attach_us(cb, (us_timestamp_t)(seconds * 1000000.0f)); }
  template <typename T, typename M> void attach(T *o, M m, float seconds) { attach(Callback<void()>(o, m), seconds); }
  void detach() { mbed_event_remove(&_e); }
};
class Timeout {
  mbed_event _e;
public:
  Timeout() { _e.queued = false; }
  ~Timeout() { detach(); }
  void attach_us(Callback<void()> cb, us_timestamp_t us) { detach(); _e.cb = cb; _e.period = 0; mbed_event_add(&_e, (uint32_t)us); }
  void attach(Callback<void()> cb, std::chrono::microseconds t) { attach_us(cb, (us_timestamp_t)t.count()); }
  void attach(Callback<void()> cb, float seconds) { attach_us(cb, (us_timestamp_t)(seconds * 1000000.0f)); }
  template <typename T, typename M> void attach(T *o, M m, float seconds) { attach(Callback<void()>(o, m), seconds); }
  void detach() { mbed_event_remove(&_e); }
};

/* ---------- serial: every class drives UART0 (PA10 TX, PA11 RX, the probe's backchannel) ---------- */
class SerialBase {
public:
  enum Parity { None = 0, Odd, Even, Forced1, Forced0 };
  enum IrqType { RxIrq = 0, TxIrq };
  void baud(int rate);
  void format(int bits = 8, Parity parity = None, int stop_bits = 1);
  void set_baud(int rate) { baud(rate); }
  void set_format(int bits = 8, Parity parity = None, int stop_bits = 1) { format(bits, parity, stop_bits); }
  int readable();
  int writable() { return 1; }
  void attach(Callback<void()> cb, IrqType type = RxIrq);
  template <typename T, typename M> void attach(T *o, M m, IrqType type = RxIrq) { attach(Callback<void()>(o, m), type); }
  void set_blocking(bool b) { _blocking = b; }
  void enable_input(bool) { }
  void enable_output(bool) { }
  int read(void *buf, size_t len);
  int write(const void *buf, size_t len);
protected:
  SerialBase(PinName tx, PinName rx, int baud_rate);
  bool _blocking;
};
class UnbufferedSerial : public SerialBase {
public:
  UnbufferedSerial(PinName tx, PinName rx, int baud_rate = 9600) : SerialBase(tx, rx, baud_rate) { _blocking = false; }
};
class BufferedSerial : public SerialBase {
public:
  BufferedSerial(PinName tx, PinName rx, int baud_rate = 9600) : SerialBase(tx, rx, baud_rate) { _blocking = true; }
};
class RawSerial : public SerialBase {
public:
  RawSerial(PinName tx, PinName rx, int baud_rate = 9600) : SerialBase(tx, rx, baud_rate) { _blocking = true; }
  RawSerial(PinName tx, PinName rx, const char *, int baud_rate = 9600) : SerialBase(tx, rx, baud_rate) { _blocking = true; }
  int putc(int c);
  int getc();
  int puts(const char *s);
  int printf(const char *fmt, ...) __attribute__((format(printf, 2, 3)));
};
class Serial : public RawSerial {
public:
  Serial(PinName tx, PinName rx, int baud_rate = 9600) : RawSerial(tx, rx, baud_rate) { }
  Serial(PinName tx, PinName rx, const char *name, int baud_rate = 9600) : RawSerial(tx, rx, name, baud_rate) { }
};

}  /* namespace mbed */
using namespace mbed;
using namespace std::chrono_literals;
#endif
