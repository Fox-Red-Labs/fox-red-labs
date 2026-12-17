// SPDX-License-Identifier: GPL-3.0-only
// ESPHome UARTComponent on TI's UART2 driver (SimpleLink Low Power F3 SDK). The instance, its pins and its ring buffers
// are declared in SysConfig by periph.py/uart_ti.py (CONFIG_FRL_UART2_BUS_n); this class opens the instance whose
// pins match tx_pin and rx_pin and polls it in NONBLOCKING mode. See uart_f3.cpp.
#pragma once

#include <vector>
#include "esphome/core/component.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#include "esphome/components/uart/uart_component.h"

namespace esphome::uart {

class TiUartComponent final : public UARTComponent, public Component {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::BUS; }

  void write_array(const uint8_t *data, size_t len) override;
  bool peek_byte(uint8_t *data) override;
  bool read_array(uint8_t *data, size_t len) override;
  size_t available() override;
  UARTFlushResult flush() override;

  /// Called by the driver's event callback, in interrupt context: counts and flags only.
  void on_driver_event(uint32_t event, uint32_t data);

  uint32_t get_overruns() const { return this->overruns_; }
  uint32_t get_framing_errors() const { return this->framing_; }
  uint32_t get_parity_errors() const { return this->parity_err_; }
  uint32_t get_breaks() const { return this->breaks_; }
  uint32_t get_tx_dropped() const { return this->tx_dropped_; }
  uint32_t get_tx_errors() const { return this->tx_errors_; }
  bool is_tx_busy() const { return this->tx_busy_; }

 protected:
  void check_logger_conflict() override {}
  void *handle_{nullptr};
  bool has_peek_{false};
  uint8_t peek_{0};
  // written in the driver's interrupt, read in loop(); 32-bit aligned reads and writes are atomic on these cores
  volatile uint32_t overruns_{0};
  volatile uint32_t framing_{0};
  volatile uint32_t parity_err_{0};
  volatile uint32_t breaks_{0};
  volatile bool tx_busy_{false};
  uint32_t tx_dropped_{0};
  uint32_t tx_errors_{0};  // UART2_write calls that failed with no byte queued, or with a status other than EAGAIN
  uint32_t reported_{0};
  uint32_t last_report_ms_{0};
};

}  // namespace esphome::uart
