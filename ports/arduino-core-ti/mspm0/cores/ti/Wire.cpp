#include "Wire.h"
#include "pins.h"
TwoWire Wire;
#define I I2C1

void TwoWire::begin()
{
  static const DL_I2C_ClockConfig clk = { DL_I2C_CLOCK_BUSCLK, DL_I2C_CLOCK_DIVIDE_1 };
  DL_I2C_reset(I);
  DL_I2C_enablePower(I);
  delay_cycles(32);
  DL_GPIO_initPeripheralInputFunctionFeatures(pin_iomux(PIN_WIRE_SDA), IOMUX_PINCM16_PF_I2C1_SDA, DL_GPIO_INVERSION_DISABLE,
      DL_GPIO_RESISTOR_PULL_UP, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);
  DL_GPIO_initPeripheralInputFunctionFeatures(pin_iomux(PIN_WIRE_SCL), IOMUX_PINCM15_PF_I2C1_SCL, DL_GPIO_INVERSION_DISABLE,
      DL_GPIO_RESISTOR_PULL_UP, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);
  DL_GPIO_enableHiZ(pin_iomux(PIN_WIRE_SDA));
  DL_GPIO_enableHiZ(pin_iomux(PIN_WIRE_SCL));
  DL_I2C_setClockConfig(I, (DL_I2C_ClockConfig *)&clk);
  DL_I2C_disableAnalogGlitchFilter(I);
  DL_I2C_resetControllerTransfer(I);
  DL_I2C_setTimerPeriod(I, tpr_);
  DL_I2C_setControllerTXFIFOThreshold(I, DL_I2C_TX_FIFO_LEVEL_EMPTY);
  DL_I2C_setControllerRXFIFOThreshold(I, DL_I2C_RX_FIFO_LEVEL_BYTES_1);
  DL_I2C_enableControllerClockStretching(I);
  DL_I2C_enableController(I);
  begun_ = true;
}
void TwoWire::end() { DL_I2C_disableController(I); begun_ = false; }
void TwoWire::setClock(uint32_t hz)
{
  tpr_ = hz ? (F_CPU / (10UL * hz)) - 1 : 31;   /* SCL = BUSCLK / (10 * (TPR + 1)) */
  if (tpr_ > 127) tpr_ = 127;
  if (begun_) { DL_I2C_disableController(I); DL_I2C_setTimerPeriod(I, tpr_); DL_I2C_enableController(I); }
}
void TwoWire::beginTransmission(uint8_t address) { addr_ = address; txLen_ = 0; overflow_ = false; }
size_t TwoWire::write(uint8_t b) { if (txLen_ >= BUFFER_LENGTH) { overflow_ = true; return 0; } tx_[txLen_++] = b; return 1; }
size_t TwoWire::write(const uint8_t *d, size_t n) { size_t k = 0; while (k < n && write(d[k])) k++; return k; }

static bool idle_wait(void)   /* true when the transfer ended without an error */
{
  uint32_t t0 = micros();
  while (!(DL_I2C_getControllerStatus(I) & DL_I2C_CONTROLLER_STATUS_IDLE)) if (micros() - t0 > 25000) return false;
  return !(DL_I2C_getControllerStatus(I) & DL_I2C_CONTROLLER_STATUS_ERROR);
}
uint8_t TwoWire::endTransmission(bool stop)
{
  if (!begun_) begin();
  if (overflow_) return 1;
  DL_I2C_flushControllerTXFIFO(I);
  DL_I2C_startControllerTransferAdvanced(I, addr_, DL_I2C_CONTROLLER_DIRECTION_TX, txLen_, DL_I2C_CONTROLLER_START_ENABLE,
      stop ? DL_I2C_CONTROLLER_STOP_ENABLE : DL_I2C_CONTROLLER_STOP_DISABLE, DL_I2C_CONTROLLER_ACK_DISABLE);   /* ACK off: the bit stays set, and the next read would acknowledge its last byte (the target can then hold SDA low) */
  uint8_t i = 0;
  uint32_t t0 = micros();
  while (i < txLen_) {
    if (DL_I2C_getControllerStatus(I) & DL_I2C_CONTROLLER_STATUS_ERROR) break;
    if (!DL_I2C_isControllerTXFIFOFull(I)) DL_I2C_fillControllerTXFIFO(I, &tx_[i++], 1);
    if (micros() - t0 > 25000) break;
  }
  bool ok = idle_wait();
  if (ok) return 0;
  DL_I2C_flushControllerTXFIFO(I);
  return i == 0 ? 2 : 3;   /* 2 = address not acknowledged, 3 = data not acknowledged */
}
size_t TwoWire::requestFrom(uint8_t address, size_t len, bool stop)
{
  if (!begun_) begin();
  if (len > BUFFER_LENGTH) len = BUFFER_LENGTH;
  rxLen_ = rxPos_ = 0;
  if (!len) return 0;
  DL_I2C_flushControllerRXFIFO(I);
  DL_I2C_startControllerTransferAdvanced(I, address, DL_I2C_CONTROLLER_DIRECTION_RX, len, DL_I2C_CONTROLLER_START_ENABLE,
      stop ? DL_I2C_CONTROLLER_STOP_ENABLE : DL_I2C_CONTROLLER_STOP_DISABLE, DL_I2C_CONTROLLER_ACK_DISABLE);   /* ACK off: the bit stays set, and the next read would acknowledge its last byte (the target can then hold SDA low) */
  uint32_t t0 = micros();
  while (rxLen_ < len) {
    if (!DL_I2C_isControllerRXFIFOEmpty(I)) rx_[rxLen_++] = DL_I2C_receiveControllerData(I);
    else if ((DL_I2C_getControllerStatus(I) & DL_I2C_CONTROLLER_STATUS_ERROR) || micros() - t0 > 25000) break;
  }
  idle_wait();
  return rxLen_;
}

/* requestFrom with an internal (register) address: up to three address bytes, most significant first, written without a
   stop, then the read starts with a repeated start (the behaviour of ArduinoCore-AVR and -SAMD). */
size_t TwoWire::requestFrom(uint8_t address, size_t len, uint32_t iaddress, uint8_t isize, bool stop)
{
  if (isize > 0) {
    if (isize > 3) isize = 3;
    beginTransmission(address);
    while (isize-- > 0) write((uint8_t)(iaddress >> (isize * 8)));
    if (endTransmission(false) != 0) { rxLen_ = rxPos_ = 0; return 0; }
  }
  return requestFrom(address, len, stop);
}
