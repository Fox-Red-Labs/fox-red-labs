// SPDX-License-Identifier: GPL-3.0-only
// ESPHome `uart:` on TI's UART2 driver (SimpleLink Low Power F3 SDK 9.21). The instance is declared in SysConfig by
// uart_ti.py (CONFIG_FRL_UART2_BUS_n, ring buffer sizes, pins); frl_periph.h lists them as FRL_UART_BUSES, keyed by the
// DIO numbers of tx_pin and rx_pin.
//
// Mode: UART2_Mode_NONBLOCKING for reads and writes. The driver moves bytes between the 8-byte hardware FIFO and its
// ring buffers by DMA; read() copies out of the RX ring, write() copies into the TX ring. Errors arrive in the
// driver's event callback (interrupt context): this class only counts them there and reports them from loop().
#include "esphome/core/defines.h"
#if defined(FRL_TI_F3) && __has_include("esphome/components/uart/uart_component.h")  // only when the YAML has uart:
#include "esphome/components/uart/uart_component_ti.h"
#include "esphome/core/helpers.h"

extern "C" {
#include <ti/drivers/UART2.h>
#include "ti_drivers_config.h"
#include "frl_periph.h"
}

#if FRL_UART_BUS_COUNT > 0

namespace esphome::uart {

static const char *const TAG = "uart.ti";

namespace {

struct BusEntry {
  int tx;
  int rx;
  uint_least8_t index;
};
const BusEntry BUSES[] = FRL_UART_BUSES;

const BusEntry *find_bus(int tx, int rx) {
  for (const auto &b : BUSES) {
    if (b.tx == tx && b.rx == rx)
      return &b;
  }
  return nullptr;
}

// Driver event callback: may run in interrupt context.
void driver_event(UART2_Handle, uint32_t event, uint32_t data, void *arg) {
  static_cast<TiUartComponent *>(arg)->on_driver_event(event, data);
}

uint32_t frame_bits(const UARTComponent *u) {
  return 1 + u->get_data_bits() + u->get_stop_bits() + (u->get_parity() != UART_CONFIG_PARITY_NONE ? 1 : 0);
}

}  // namespace

void TiUartComponent::on_driver_event(uint32_t event, uint32_t data) {
  if (event & UART2_EVENT_OVERRUN)
    this->overruns_ = data;  // the driver passes its running total
  if (event & UART2_EVENT_FRAMING)
    this->framing_ = this->framing_ + 1;
  if (event & UART2_EVENT_PARITY)
    this->parity_err_ = this->parity_err_ + 1;
  if (event & UART2_EVENT_BREAK)
    this->breaks_ = this->breaks_ + 1;
  if (event & UART2_EVENT_TX_BEGIN)
    this->tx_busy_ = true;
  if (event & UART2_EVENT_TX_FINISHED)
    this->tx_busy_ = false;
}

void TiUartComponent::setup() {
  int tx = this->tx_pin_ != nullptr ? this->tx_pin_->get_pin() : -1;
  int rx = this->rx_pin_ != nullptr ? this->rx_pin_->get_pin() : -1;
  const BusEntry *bus = find_bus(tx, rx);
  if (bus == nullptr) {
    ESP_LOGE(TAG, "No UART2 instance was generated for tx DIO%d, rx DIO%d", tx, rx);
    this->mark_failed();
    return;
  }
  UART2_Params params;
  UART2_Params_init(&params);
  params.readMode = UART2_Mode_NONBLOCKING;
  params.writeMode = UART2_Mode_NONBLOCKING;
  params.baudRate = this->baud_rate_;
  switch (this->data_bits_) {
    case 5: params.dataLength = UART2_DataLen_5; break;
    case 6: params.dataLength = UART2_DataLen_6; break;
    case 7: params.dataLength = UART2_DataLen_7; break;
    default: params.dataLength = UART2_DataLen_8; break;
  }
  params.stopBits = this->stop_bits_ == 2 ? UART2_StopBits_2 : UART2_StopBits_1;
  switch (this->parity_) {
    case UART_CONFIG_PARITY_EVEN: params.parityType = UART2_Parity_EVEN; break;
    case UART_CONFIG_PARITY_ODD: params.parityType = UART2_Parity_ODD; break;
    default: params.parityType = UART2_Parity_NONE; break;
  }
  params.eventCallback = driver_event;
  params.eventMask = UART2_EVENT_OVERRUN | UART2_EVENT_BREAK | UART2_EVENT_PARITY | UART2_EVENT_FRAMING |
                     UART2_EVENT_TX_BEGIN | UART2_EVENT_TX_FINISHED;
  params.userArg = this;
  this->handle_ = UART2_open(bus->index, &params);
  if (this->handle_ == nullptr) {
    ESP_LOGE(TAG, "UART2_open failed for tx DIO%d, rx DIO%d", tx, rx);
    this->mark_failed();
    return;
  }
  if (rx >= 0)  // from here the receiver runs and TI's driver blocks standby (setup, not the first read)
    UART2_rxEnable(static_cast<UART2_Handle>(this->handle_));
}

void TiUartComponent::dump_config() {
  ESP_LOGCONFIG(TAG,
                "UART Bus (TI UART2):\n"
                "  TX DIO: %d\n"
                "  RX DIO: %d\n"
                "  Baud Rate: %" PRIu32 " baud\n"
                "  Data Bits: %u\n"
                "  Parity: %s\n"
                "  Stop bits: %u",
                this->tx_pin_ != nullptr ? this->tx_pin_->get_pin() : -1,
                this->rx_pin_ != nullptr ? this->rx_pin_->get_pin() : -1, this->baud_rate_, this->data_bits_,
                LOG_STR_ARG(parity_to_str(this->parity_)), this->stop_bits_);
  ESP_LOGCONFIG(TAG, "  RX ring (SysConfig): %zu bytes requested", this->rx_buffer_size_);
}

void TiUartComponent::loop() {
  if (this->handle_ == nullptr)
    return;
  uint32_t total = this->overruns_ + this->framing_ + this->parity_err_ + this->breaks_;
  if (total == this->reported_)
    return;
  uint32_t now = millis();
  if (now - this->last_report_ms_ < 1000)
    return;
  this->last_report_ms_ = now;
  this->reported_ = total;
  ESP_LOGW(TAG, "Receive errors so far: overrun %" PRIu32 ", framing %" PRIu32 ", parity %" PRIu32 ", break %" PRIu32,
           this->overruns_, this->framing_, this->parity_err_, this->breaks_);
}

void TiUartComponent::write_array(const uint8_t *data, size_t len) {
  if (this->handle_ == nullptr || this->tx_pin_ == nullptr || len == 0)
    return;
  UART2_Handle h = static_cast<UART2_Handle>(this->handle_);
  // Time to send everything at the line rate, plus 50 ms; a slower drain than that means the line is stuck.
  uint32_t budget = static_cast<uint32_t>((static_cast<uint64_t>(len) * frame_bits(this) * 1000ULL) / this->baud_rate_) + 50;
  uint32_t start = millis();
  size_t done = 0;
  const bool was_busy = this->tx_busy_;
  this->tx_busy_ = true;  // set before the write: TX_FINISHED can arrive before UART2_write returns
  while (done < len) {
    size_t n = 0;
    int_fast16_t status = UART2_write(h, data + done, len - done, &n);
    done += n;
    if (done >= len)
      break;
    // EAGAIN with 0 bytes is TI's answer to a full TX ring: wait and retry. Any other failure will not clear by waiting.
    if (status != UART2_STATUS_SUCCESS && status != UART2_STATUS_EAGAIN) {
      this->tx_errors_++;
      this->tx_dropped_ += len - done;
      ESP_LOGW(TAG, "UART2_write failed (status %d): %zu of %zu bytes dropped", static_cast<int>(status), len - done, len);
      len = done;
      break;
    }
    if (millis() - start > budget) {
      this->tx_dropped_ += len - done;
      ESP_LOGW(TAG, "TX stalled: %zu of %zu bytes dropped", len - done, len);
      len = done;
      break;
    }
    if (n == 0)
      delay(1);
  }
  // nothing was queued, so no TX_FINISHED will come: do not leave flush() waiting for one
  if (done == 0 && !was_busy)
    this->tx_busy_ = false;
#ifdef USE_UART_DEBUGGER
  for (size_t i = 0; i < len; i++)
    this->debug_callback_.call(UART_DIRECTION_TX, data[i]);
#endif
}

bool TiUartComponent::peek_byte(uint8_t *data) {
  if (this->handle_ == nullptr || this->rx_pin_ == nullptr)
    return false;
  if (!this->has_peek_) {
    if (!this->check_read_timeout_())
      return false;
    size_t n = 0;
    UART2_read(static_cast<UART2_Handle>(this->handle_), &this->peek_, 1, &n);  // stops and restarts the RX DMA (README: untested risk)
    if (n != 1)
      return false;
    this->has_peek_ = true;
  }
  *data = this->peek_;
  return true;
}

bool TiUartComponent::read_array(uint8_t *data, size_t len) {
  if (this->handle_ == nullptr || this->rx_pin_ == nullptr || len == 0)
    return false;
  if (!this->check_read_timeout_(len))
    return false;
  size_t got = 0;
  if (this->has_peek_) {
    data[0] = this->peek_;
    this->has_peek_ = false;
    got = 1;
  }
  UART2_Handle h = static_cast<UART2_Handle>(this->handle_);
  // available() counted the ring when it returned, and the ring only grows, so a few passes are enough
  for (int pass = 0; pass < 4 && got < len; pass++) {
    size_t n = 0;
    UART2_read(h, data + got, len - got, &n);
    got += n;
  }
#ifdef USE_UART_DEBUGGER
  for (size_t i = 0; i < got; i++)
    this->debug_callback_.call(UART_DIRECTION_RX, data[i]);
#endif
  return got == len;
}

size_t TiUartComponent::available() {
  if (this->handle_ == nullptr || this->rx_pin_ == nullptr)
    return 0;
  return UART2_getRxCount(static_cast<UART2_Handle>(this->handle_)) + (this->has_peek_ ? 1 : 0);
}

UARTFlushResult TiUartComponent::flush() {
  if (this->handle_ == nullptr || this->tx_pin_ == nullptr)
    return UARTFlushResult::UART_FLUSH_RESULT_FAILED;
  // at most the TX ring (128 bytes) and the 8-byte FIFO are in flight
  uint32_t budget = (136ULL * frame_bits(this) * 1000ULL) / this->baud_rate_ + 20;
  uint32_t start = millis();
  while (this->tx_busy_) {
    if (millis() - start > budget)
      return UARTFlushResult::UART_FLUSH_RESULT_TIMEOUT;
    delay(1);
  }
  return UARTFlushResult::UART_FLUSH_RESULT_SUCCESS;
}

}  // namespace esphome::uart

#endif  // FRL_UART_BUS_COUNT > 0
#endif  // FRL_TI_F3
