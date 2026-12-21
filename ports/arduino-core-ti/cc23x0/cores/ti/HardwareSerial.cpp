#include "Arduino.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
extern "C" {
#include <ti/drivers/UART2.h>
#include <ti/devices/DeviceFamily.h>
#include DeviceFamily_constructPath(driverlib/uart.h)
#include DeviceFamily_constructPath(inc/hw_memmap.h)
}
#include "ti_drivers_config.h"
UartSerial Serial;
static UART2_Handle uart;
static unsigned long uart_baud = 115200;
static void on_read(UART2_Handle, void *, size_t, void *, int_fast16_t) {}   /* callback mode needs one; data is taken from the ring */

void UartSerial::begin(unsigned long baud) { begin(baud, SERIAL_8N1); }
void UartSerial::begin(unsigned long baud, uint16_t config)
{
  if (uart) { UART2_close(uart); uart = 0; }
  UART2_Params p;
  UART2_Params_init(&p);
  p.readMode = UART2_Mode_CALLBACK;
  p.readCallback = on_read;
  p.writeMode = UART2_Mode_BLOCKING;
  p.baudRate = baud;
  uart_baud = baud;
  switch (config & SERIAL_PARITY_MASK) {
  case SERIAL_PARITY_EVEN:  p.parityType = UART2_Parity_EVEN; break;
  case SERIAL_PARITY_ODD:   p.parityType = UART2_Parity_ODD; break;
  case SERIAL_PARITY_MARK:  p.parityType = UART2_Parity_ONE; break;
  case SERIAL_PARITY_SPACE: p.parityType = UART2_Parity_ZERO; break;
  default:                  p.parityType = UART2_Parity_NONE; break;
  }
  switch (config & SERIAL_DATA_MASK) {
  case SERIAL_DATA_7: p.dataLength = UART2_DataLen_7; break;
  default:            p.dataLength = UART2_DataLen_8; break;
  }
  p.stopBits = (config & SERIAL_STOP_BIT_MASK) == SERIAL_STOP_BIT_2 ? UART2_StopBits_2 : UART2_StopBits_1;
  uart = UART2_open(CONFIG_UART2_0, &p);
  peeked_ = -1;
}
void UartSerial::end() { if (uart) { flush(); UART2_close(uart); uart = 0; } }
int UartSerial::available(void) { return uart ? (int)UART2_getRxCount(uart) + (peeked_ >= 0) : 0; }
int UartSerial::peek(void)
{
  if (peeked_ < 0 && uart && UART2_getRxCount(uart) > 0) { uint8_t c; size_t n = 0; UART2_read(uart, &c, 1, &n); if (n) peeked_ = c; }
  return peeked_;
}
int UartSerial::read(void)
{
  if (peeked_ >= 0) { int c = peeked_; peeked_ = -1; return c; }
  if (!uart || UART2_getRxCount(uart) == 0) return -1;
  uint8_t c; size_t n = 0;
  UART2_read(uart, &c, 1, &n);
  return n ? c : -1;
}
void UartSerial::flush(void)
{
  if (!uart) return;
  delayMicroseconds(12000000UL / uart_baud);   /* the last ring byte and the shift register: about 12 bit times */
  uint32_t t0 = micros();
  while (UARTBusy(UART0_BASE) && (uint32_t)(micros() - t0) < 500000UL) ;
}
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
size_t UartSerial::write(uint8_t c) { return write(&c, 1); }
size_t UartSerial::write(const uint8_t *buf, size_t len)
{
  if (!uart) return 0;
  size_t done = 0;
  while (done < len) {
    size_t n = 0;
    if (UART2_write(uart, buf + done, len - done, &n) < 0) break;
    done += n;
  }
  return done;
}
