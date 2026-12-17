// SPDX-License-Identifier: GPL-3.0-only
// Host test of TiUartComponent (components/cc27xx/shim/uart_f3.cpp) against a fake UART2 driver and ESPHome's real
// uart_component.h / uart_component.cpp. It tests this class's logic (peek and read order, partial writes against a
// full TX ring, stall budget, flush, error counting). It does not test TI's driver or any hardware.
#include <cstdarg>
#include <cstdlib>
#include <cstring>
#include <string>
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome {
uint32_t g_now_ms = 0;
std::function<void()> g_wait_hook;
std::vector<std::string> g_log;
void test_log(const char *level, const char *tag, const char *fmt, ...) {
  char buf[512];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  g_log.push_back(std::string(level) + " " + tag + ": " + buf);
}
}  // namespace esphome

// ---- the fake driver --------------------------------------------------------------------------------------------
#include <ti/drivers/UART2.h>
extern "C" {
struct FakeUart2 g_fake;
static struct UART2_Config_ { int dummy; } the_handle;
static void fire(uint32_t ev, uint32_t data) {
  if (g_fake.params.eventCallback && (g_fake.params.eventMask & ev))
    g_fake.params.eventCallback(&the_handle, ev, data, g_fake.params.userArg);
}
void fake_reset(size_t rx_ring, size_t tx_ring) {
  memset(&g_fake, 0, sizeof g_fake);
  g_fake.rx_ring_size = rx_ring;
  g_fake.tx_ring_size = tx_ring;
}
void UART2_Params_init(UART2_Params *p) {
  memset(p, 0, sizeof *p);
  p->readMode = UART2_Mode_BLOCKING; p->writeMode = UART2_Mode_BLOCKING;
  p->baudRate = 115200; p->dataLength = UART2_DataLen_8;
}
UART2_Handle UART2_open(uint_least8_t, UART2_Params *p) { g_fake.params = *p; g_fake.opened = 1; return &the_handle; }
void UART2_rxEnable(UART2_Handle) { g_fake.rx_enabled = 1; }
size_t UART2_getRxCount(UART2_Handle) { g_fake.dma_cycles++; return g_fake.rx_count; }
int_fast16_t UART2_read(UART2_Handle, void *buf, size_t size, size_t *got) {
  g_fake.dma_cycles++;
  size_t n = size < g_fake.rx_count ? size : g_fake.rx_count;  /* NONBLOCKING: min(size, ring count) */
  memcpy(buf, g_fake.rx, n);
  memmove(g_fake.rx, g_fake.rx + n, g_fake.rx_count - n);
  g_fake.rx_count -= n;
  if (got) *got = n;
  return UART2_STATUS_SUCCESS;
}
int_fast16_t UART2_write(UART2_Handle, const void *buf, size_t size, size_t *done) {
  g_fake.write_calls++;
  size_t room = g_fake.tx_ring_size - g_fake.tx_count;
  size_t n = size < room ? size : room;  /* NONBLOCKING: as much as the TX ring takes */
  if (g_fake.write_limit && n > g_fake.write_limit) n = g_fake.write_limit;
  if (g_fake.write_status && n > 0 && g_fake.write_limit == 0) n = 0;  /* a forced failure with no limit queues nothing */
  if (n && !g_fake.tx_active) { g_fake.tx_active = 1; fire(UART2_EVENT_TX_BEGIN, 0); }
  memcpy(g_fake.tx_ring + g_fake.tx_count, buf, n);
  g_fake.tx_count += n;
  if (done) *done = n;
  if (g_fake.write_status) return g_fake.write_status;
  return n == 0 && size > 0 ? UART2_STATUS_EAGAIN : UART2_STATUS_SUCCESS;  /* TI: EAGAIN when the ring had no room (UART2.c 758) */
}
void fake_wire_in(const void *bytes, size_t n) {
  const unsigned char *b = static_cast<const unsigned char *>(bytes);
  for (size_t i = 0; i < n; i++) {
    if (g_fake.rx_count < g_fake.rx_ring_size) { g_fake.rx[g_fake.rx_count++] = b[i]; }
    else { g_fake.overrun_total++; fire(UART2_EVENT_OVERRUN, g_fake.overrun_total); }
  }
}
void fake_wire_error(uint32_t ev) { fire(ev, 0); }
void fake_tx_drain(size_t n) {
  size_t k = n < g_fake.tx_count ? n : g_fake.tx_count;
  memcpy(g_fake.wire + g_fake.wire_count, g_fake.tx_ring, k);
  g_fake.wire_count += k;
  memmove(g_fake.tx_ring, g_fake.tx_ring + k, g_fake.tx_count - k);
  g_fake.tx_count -= k;
  if (g_fake.tx_active && g_fake.tx_count == 0) { g_fake.tx_active = 0; fire(UART2_EVENT_TX_FINISHED, 0); }
}
}

// ---- the code under test ----------------------------------------------------------------------------------------
#define FRL_TI_F3 1
#include "../components/cc27xx/shim/uart_f3.cpp"
namespace esphome::uart {
const LogString *parity_to_str(UARTParityOptions) { return reinterpret_cast<const LogString *>("NONE"); }
}

using namespace esphome;
using namespace esphome::uart;

static int checks = 0, failures = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; printf("FAIL line %d: %s\n", __LINE__, #cond); } } while (0)

static InternalGPIOPin tx_pin(21), rx_pin(22), other_pin(9);

static void make(TiUartComponent &u, size_t rx_ring = 64, size_t tx_ring = 32) {
  fake_reset(rx_ring, tx_ring);
  g_now_ms = 1000; g_wait_hook = nullptr; g_log.clear();
  u.set_tx_pin(&tx_pin); u.set_rx_pin(&rx_pin);
  u.set_baud_rate(115200); u.set_data_bits(8); u.set_stop_bits(1); u.set_parity(UART_CONFIG_PARITY_NONE);
  u.set_rx_buffer_size(rx_ring);
  u.setup();
}

static void t_setup() {
  TiUartComponent u; make(u);
  CHECK(!u.failed_);
  CHECK(g_fake.opened && g_fake.rx_enabled);
  CHECK(g_fake.params.readMode == UART2_Mode_NONBLOCKING && g_fake.params.writeMode == UART2_Mode_NONBLOCKING);
  CHECK(g_fake.params.baudRate == 115200 && g_fake.params.dataLength == UART2_DataLen_8 && g_fake.params.stopBits == UART2_StopBits_1);
  CHECK(g_fake.params.parityType == UART2_Parity_NONE);
  TiUartComponent v; fake_reset(64, 32);
  v.set_tx_pin(&other_pin); v.set_rx_pin(&rx_pin); v.set_baud_rate(9600); v.setup();  // no instance has these pins
  CHECK(v.failed_ && !g_fake.opened);
  TiUartComponent w; fake_reset(64, 32);
  w.set_tx_pin(&tx_pin); w.set_rx_pin(&rx_pin); w.set_baud_rate(9600); w.set_data_bits(7); w.set_stop_bits(2); w.set_parity(UART_CONFIG_PARITY_ODD); w.setup();
  CHECK(g_fake.params.dataLength == UART2_DataLen_7 && g_fake.params.stopBits == UART2_StopBits_2 && g_fake.params.parityType == UART2_Parity_ODD);
}

static void t_read_peek() {
  TiUartComponent u; make(u);
  uint8_t in[10]; for (int i = 0; i < 10; i++) in[i] = 0xA0 + i;
  fake_wire_in(in, 10);
  CHECK(u.available() == 10);
  uint8_t b = 0; CHECK(u.peek_byte(&b) && b == 0xA0);
  CHECK(u.available() == 10);  // the peeked byte is still counted
  CHECK(u.peek_byte(&b) && b == 0xA0);
  uint8_t one = 0; CHECK(u.read_byte(&one) && one == 0xA0);
  CHECK(u.available() == 9);
  uint8_t out[9]; CHECK(u.read_array(out, 9));
  for (int i = 0; i < 9; i++) CHECK(out[i] == 0xA1 + i);
  CHECK(u.available() == 0);
  // peek, then a read of all: the peeked byte comes first and nothing is lost
  fake_wire_in(in, 4);
  CHECK(u.peek_byte(&b));
  uint8_t out4[4]; CHECK(u.read_array(out4, 4));
  CHECK(out4[0] == 0xA0 && out4[1] == 0xA1 && out4[2] == 0xA2 && out4[3] == 0xA3);
}

static void t_read_timeout() {
  TiUartComponent u; make(u);
  uint8_t in[3] = {1, 2, 3}; fake_wire_in(in, 3);
  uint8_t out[8];
  uint32_t t0 = g_now_ms;
  CHECK(!u.read_array(out, 8));  // 5 bytes short: ESPHome's check_read_timeout_ waits 100 ms and gives up
  CHECK(g_now_ms - t0 >= 100 && g_now_ms - t0 < 200);
  CHECK(u.available() == 3);  // nothing was consumed by the failed read
  uint8_t more[5] = {4, 5, 6, 7, 8};
  g_wait_hook = [&] { static bool done = false; if (!done) { fake_wire_in(more, 5); done = true; } };
  CHECK(u.read_array(out, 8));  // the rest arrives while it waits
  CHECK(out[0] == 1 && out[7] == 8);
}

static void t_overrun_and_errors() {
  TiUartComponent u; make(u, 16, 32);
  uint8_t in[20]; memset(in, 0x55, 20);
  fake_wire_in(in, 20);  // ring holds 16: 4 are lost
  CHECK(u.get_overruns() == 4 && u.available() == 16);
  fake_wire_error(UART2_EVENT_FRAMING); fake_wire_error(UART2_EVENT_FRAMING);
  fake_wire_error(UART2_EVENT_PARITY); fake_wire_error(UART2_EVENT_BREAK);
  CHECK(u.get_framing_errors() == 2 && u.get_parity_errors() == 1 && u.get_breaks() == 1);
  g_log.clear();
  u.loop();  // first report, after 1000 ms of fake time have passed since power-up (last_report_ms_ = 0)
  CHECK(g_log.size() == 1 && g_log[0].find("overrun 4, framing 2, parity 1, break 1") != std::string::npos);
  u.loop(); u.loop();
  CHECK(g_log.size() == 1);  // nothing new: no repeat
  fake_wire_error(UART2_EVENT_FRAMING);
  u.loop();
  CHECK(g_log.size() == 1);  // changed, but less than 1 s since the last report
  g_now_ms += 1001; u.loop();
  CHECK(g_log.size() == 2 && g_log[1].find("framing 3") != std::string::npos);
  // data already in the ring is still readable after errors
  uint8_t out[16]; CHECK(u.read_array(out, 16));
}

static void t_write_chunked() {
  TiUartComponent u; make(u, 64, 32);  // TX ring of 32 bytes
  uint8_t msg[300]; for (int i = 0; i < 300; i++) msg[i] = (uint8_t) (i * 7);
  g_wait_hook = [&] { fake_tx_drain(16); };  // the UART sends 16 bytes per millisecond of waiting
  u.write_array(msg, 300);
  fake_tx_drain(100000);
  CHECK(g_fake.wire_count == 300 && memcmp(g_fake.wire, msg, 300) == 0);
  CHECK(u.get_tx_dropped() == 0);
}

static void t_write_stall() {
  TiUartComponent u; make(u, 64, 32);
  uint8_t msg[100]; memset(msg, 1, 100);
  uint32_t t0 = g_now_ms;
  u.write_array(msg, 100);  // nothing drains the TX ring
  uint32_t took = g_now_ms - t0;
  CHECK(u.get_tx_dropped() == 68);
  // budget = 100 bytes * 10 bits / 115200 baud = 8 ms, plus 50 ms
  CHECK(took >= 58 && took <= 62);
  CHECK(g_fake.tx_count == 32);
  bool warned = false; for (auto &l : g_log) if (l.find("TX stalled: 68 of 100") != std::string::npos) warned = true;
  CHECK(warned);
}

static void t_flush() {
  TiUartComponent u; make(u, 64, 32);
  CHECK(u.flush() == UARTFlushResult::UART_FLUSH_RESULT_SUCCESS);  // nothing sent
  uint8_t msg[20]; memset(msg, 2, 20);
  u.write_array(msg, 20);
  g_wait_hook = [&] { fake_tx_drain(8); };
  CHECK(u.flush() == UARTFlushResult::UART_FLUSH_RESULT_SUCCESS);
  CHECK(g_fake.wire_count == 20);
  u.write_array(msg, 20);
  g_wait_hook = nullptr;  // the line is stuck
  uint32_t t0 = g_now_ms;
  CHECK(u.flush() == UARTFlushResult::UART_FLUSH_RESULT_TIMEOUT);
  CHECK(g_now_ms - t0 >= 13 && g_now_ms - t0 <= 40);  // 136 bytes * 10 bits / 115200 = 11.8 ms, +20 ms
}

static bool logged(const char *needle) {
  for (auto &l : g_log) if (l.find(needle) != std::string::npos) return true;
  return false;
}

// A write that fails with no byte queued must not leave flush() waiting for a TX_FINISHED that never comes
static void t_write_fails() {
  TiUartComponent u; make(u, 64, 32);
  uint8_t msg[10]; memset(msg, 3, 10);
  g_fake.write_status = UART2_STATUS_ENOTOPEN;  // nothing queued
  uint32_t t0 = g_now_ms;
  u.write_array(msg, 10);
  CHECK(g_fake.write_calls == 1);  // a hard failure is not retried until the stall budget runs out
  CHECK(g_now_ms - t0 < 5);
  CHECK(u.get_tx_errors() == 1 && u.get_tx_dropped() == 10);
  CHECK(logged("UART2_write failed (status -15): 10 of 10 bytes dropped"));
  CHECK(!u.is_tx_busy());
  CHECK(u.flush() == UARTFlushResult::UART_FLUSH_RESULT_SUCCESS);  // before the fix this timed out
  // a later good write still works
  g_fake.write_status = 0;
  u.write_array(msg, 10);
  fake_tx_drain(100);
  CHECK(g_fake.wire_count == 10 && u.flush() == UARTFlushResult::UART_FLUSH_RESULT_SUCCESS);
  // a failure while an earlier write is still in flight keeps the flag: that write's TX_FINISHED is still coming
  u.write_array(msg, 5);
  CHECK(u.is_tx_busy());
  g_fake.write_status = UART2_STATUS_EINUSE;
  u.write_array(msg, 5);
  CHECK(u.is_tx_busy() && u.get_tx_errors() == 2);
  fake_tx_drain(100);
  CHECK(u.flush() == UARTFlushResult::UART_FLUSH_RESULT_SUCCESS);
}

// The driver accepts 5 bytes per call (a short write) and then fails: the 5 are sent, the rest are counted as dropped
static void t_short_write() {
  TiUartComponent u; make(u, 64, 32);
  uint8_t msg[12]; for (int i = 0; i < 12; i++) msg[i] = (uint8_t) (0x40 + i);
  g_fake.write_limit = 5;  // success, 5 bytes per call
  u.write_array(msg, 12);
  fake_tx_drain(100);
  CHECK(g_fake.wire_count == 12 && memcmp(g_fake.wire, msg, 12) == 0);
  CHECK(g_fake.write_calls == 3 && u.get_tx_errors() == 0 && u.get_tx_dropped() == 0);
  fake_reset(64, 32); g_log.clear();
  u.setup();
  g_fake.write_limit = 5; g_fake.write_status = UART2_STATUS_EINUSE;  // 5 queued, then an error
  u.write_array(msg, 12);
  CHECK(g_fake.tx_count == 5 && u.get_tx_errors() == 1 && u.get_tx_dropped() == 7);
  CHECK(u.is_tx_busy());  // 5 bytes are in the ring, so a TX_FINISHED is coming
  fake_tx_drain(100);
  CHECK(g_fake.wire_count == 5 && !u.is_tx_busy() && u.flush() == UARTFlushResult::UART_FLUSH_RESULT_SUCCESS);
}

// peek on a closed or send-only bus returns false and does not call the driver
static void t_peek_guard() {
  TiUartComponent u; fake_reset(64, 32);
  u.set_tx_pin(&other_pin); u.set_rx_pin(&rx_pin); u.set_baud_rate(9600); u.setup();  // no instance: handle_ stays null
  uint8_t b = 0xEE;
  CHECK(u.failed_ && !u.peek_byte(&b) && b == 0xEE);
  CHECK(g_fake.dma_cycles == 0);
  TiUartComponent v; fake_reset(64, 32);
  v.set_tx_pin(&tx_pin); v.set_baud_rate(9600);  // send-only: no rx_pin
  CHECK(!v.peek_byte(&b) && g_fake.dma_cycles == 0);
}

// Counts how many stop-and-restart cycles of the RX DMA the calls cost in TI's driver. Counting only: the fake does
// not model the FIFO, so this shows nothing about whether a byte is lost.
static void t_dma_cycles() {
  TiUartComponent u; make(u);
  uint8_t in[16]; memset(in, 7, 16); fake_wire_in(in, 16);
  g_fake.dma_cycles = 0;
  u.available();
  CHECK(g_fake.dma_cycles == 1);
  uint8_t out[16];
  g_fake.dma_cycles = 0;
  CHECK(u.read_array(out, 16));  // check_read_timeout_ calls available() once, then one UART2_read takes all 16
  CHECK(g_fake.dma_cycles == 2);
  fake_wire_in(in, 4);
  g_fake.dma_cycles = 0;
  uint8_t b; CHECK(u.peek_byte(&b));
  CHECK(g_fake.dma_cycles == 2);
}

static void t_one_direction() {
  TiUartComponent u; fake_reset(64, 32); g_log.clear();
  u.set_tx_pin(&tx_pin); u.set_baud_rate(115200); u.set_data_bits(8); u.set_stop_bits(1);
  // frl_periph.h in this test lists only the {21, 22} bus, so a TX-only bus is not found: setup fails cleanly
  u.setup();
  CHECK(u.failed_);
  CHECK(u.available() == 0);
  uint8_t b; CHECK(!u.read_array(&b, 1));
  u.write_array(&b, 1);  // no crash
}

#define RUN(f) do { setvbuf(stdout, nullptr, _IONBF, 0); printf("%s\n", #f); f(); } while (0)
int main() {
  RUN(t_setup); RUN(t_read_peek); RUN(t_read_timeout); RUN(t_overrun_and_errors); RUN(t_write_chunked); RUN(t_write_stall); RUN(t_flush); RUN(t_write_fails); RUN(t_short_write); RUN(t_peek_guard); RUN(t_dma_cycles); RUN(t_one_direction);
  printf("%d checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
