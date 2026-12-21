#include "Arduino.h"
#include "pins.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
UartSerial Serial(0);
UartSerial Serial1(1);
/* Per UART: registers, interrupt, pins and the IOMUX function code each pin needs (IOMUX_PINCMx_PF_UARTn_TX/RX from mspm0g350x.h) */
static UART_Regs *const uart_regs[4] = { UART0, UART1, UART2, UART3 };
static const IRQn_Type uart_irq[4] = { UART0_INT_IRQn, UART1_INT_IRQn, UART2_INT_IRQn, UART3_INT_IRQn };
static const uint8_t uart_tx_pin[4] = { PIN_SERIAL_TX, PIN_SERIAL1_TX, PIN_SERIAL2_TX, PIN_SERIAL3_TX };
static const uint8_t uart_rx_pin[4] = { PIN_SERIAL_RX, PIN_SERIAL1_RX, PIN_SERIAL2_RX, PIN_SERIAL3_RX };
static const uint32_t uart_tx_pf[4] = { IOMUX_PINCM21_PF_UART0_TX, IOMUX_PINCM19_PF_UART1_TX, IOMUX_PINCM43_PF_UART2_TX, IOMUX_PINCM29_PF_UART3_TX };
static const uint32_t uart_rx_pf[4] = { IOMUX_PINCM22_PF_UART0_RX, IOMUX_PINCM20_PF_UART1_RX, IOMUX_PINCM44_PF_UART2_RX, IOMUX_PINCM30_PF_UART3_RX };
#define U (uart_regs[n])

void UartSerial::begin(unsigned long baud) { begin(baud, SERIAL_8N1); }
void UartSerial::begin(unsigned long baud, uint16_t config)
{
  static const DL_UART_Main_ClockConfig clk = { DL_UART_MAIN_CLOCK_BUSCLK, DL_UART_MAIN_CLOCK_DIVIDE_RATIO_1 };
  DL_UART_Main_Config cfg;
  switch (config & SERIAL_PARITY_MASK) {
  case SERIAL_PARITY_EVEN:  cfg.parity = DL_UART_MAIN_PARITY_EVEN; break;
  case SERIAL_PARITY_ODD:   cfg.parity = DL_UART_MAIN_PARITY_ODD; break;
  case SERIAL_PARITY_MARK:  cfg.parity = DL_UART_MAIN_PARITY_STICK_ONE; break;
  case SERIAL_PARITY_SPACE: cfg.parity = DL_UART_MAIN_PARITY_STICK_ZERO; break;
  default:                  cfg.parity = DL_UART_MAIN_PARITY_NONE; break;
  }
  switch (config & SERIAL_DATA_MASK) {
  case SERIAL_DATA_5: cfg.wordLength = DL_UART_MAIN_WORD_LENGTH_5_BITS; break;
  case SERIAL_DATA_6: cfg.wordLength = DL_UART_MAIN_WORD_LENGTH_6_BITS; break;
  case SERIAL_DATA_7: cfg.wordLength = DL_UART_MAIN_WORD_LENGTH_7_BITS; break;
  default:            cfg.wordLength = DL_UART_MAIN_WORD_LENGTH_8_BITS; break;
  }
  cfg.stopBits = (config & SERIAL_STOP_BIT_MASK) == SERIAL_STOP_BIT_2 ? DL_UART_MAIN_STOP_BITS_TWO : DL_UART_MAIN_STOP_BITS_ONE;
  cfg.mode = DL_UART_MAIN_MODE_NORMAL;
  cfg.direction = DL_UART_MAIN_DIRECTION_TX_RX;
  cfg.flowControl = DL_UART_MAIN_FLOW_CONTROL_NONE;
  head = tail = 0;
  DL_UART_Main_reset(U);
  DL_UART_Main_enablePower(U);
  delay_cycles(32);
  DL_GPIO_initPeripheralOutputFunction(pin_iomux(uart_tx_pin[n]), uart_tx_pf[n]);
  DL_GPIO_initPeripheralInputFunction(pin_iomux(uart_rx_pin[n]), uart_rx_pf[n]);
  DL_UART_Main_setClockConfig(U, (DL_UART_Main_ClockConfig *)&clk);
  DL_UART_Main_init(U, &cfg);
  DL_UART_Main_configBaudRate(U, F_CPU, baud);
  DL_UART_Main_enableInterrupt(U, DL_UART_MAIN_INTERRUPT_RX);
  DL_UART_Main_enable(U);
  NVIC_EnableIRQ(uart_irq[n]);
}
void UartSerial::end() { NVIC_DisableIRQ(uart_irq[n]); flush(); DL_UART_Main_disable(U); }
void UartSerial::_isr(void)
{
  while (!DL_UART_Main_isRXFIFOEmpty(U)) {
    uint8_t c = DL_UART_Main_receiveData(U);
    uint16_t next = (head + 1) % RXSIZE;
    if (next != tail) { buf[head] = c; head = next; }
  }
}
/* the receive interrupt handlers of UART2 and UART3 are in HardwareSerial2.cpp and HardwareSerial3.cpp, with their objects */
#define UART_ERRS (DL_UART_MAIN_INTERRUPT_RX | DL_UART_MAIN_INTERRUPT_OVERRUN_ERROR | \
      DL_UART_MAIN_INTERRUPT_BREAK_ERROR | DL_UART_MAIN_INTERRUPT_FRAMING_ERROR | \
      DL_UART_MAIN_INTERRUPT_PARITY_ERROR | DL_UART_MAIN_INTERRUPT_NOISE_ERROR)
extern "C" void UART0_IRQHandler(void) { Serial._isr();  DL_UART_Main_clearInterruptStatus(UART0, UART_ERRS); }
extern "C" void UART1_IRQHandler(void) { Serial1._isr(); DL_UART_Main_clearInterruptStatus(UART1, UART_ERRS); }
int UartSerial::available(void) { return (RXSIZE + head - tail) % RXSIZE; }
int UartSerial::peek(void) { return head == tail ? -1 : buf[tail]; }
int UartSerial::read(void)
{
  if (head == tail) return -1;
  uint8_t c = buf[tail];
  tail = (tail + 1) % RXSIZE;
  return c;
}
void UartSerial::flush(void) { while (DL_UART_Main_isBusy(U)) ; }
int UartSerial::printf(const char *format, ...)
{
  char buf[64];
  va_list ap;
  va_start(ap, format);
  int len = vsnprintf(buf, sizeof buf, format, ap);
  va_end(ap);
  if (len < 0) return len;
  if ((size_t)len < sizeof buf) return (int)write((const uint8_t *)buf, len);
  char *big = (char *)malloc((size_t)len + 1);
  if (!big) return -1;
  va_start(ap, format);
  vsnprintf(big, (size_t)len + 1, format, ap);
  va_end(ap);
  int sent = (int)write((const uint8_t *)big, len);
  free(big);
  return sent;
}
size_t UartSerial::write(uint8_t c) { DL_UART_Main_transmitDataBlocking(U, c); return 1; }
