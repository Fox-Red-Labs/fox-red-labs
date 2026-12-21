/* Serial2: UART2. Its own file so the object and its interrupt handler are linked only into sketches that use it; the
   chip's default handler stands in otherwise. */
#include "Arduino.h"
#include "pins.h"
UartSerial Serial2(2);
extern "C" void UART2_IRQHandler(void)
{
  Serial2._isr();
  DL_UART_Main_clearInterruptStatus(UART2, DL_UART_MAIN_INTERRUPT_RX | DL_UART_MAIN_INTERRUPT_OVERRUN_ERROR |
      DL_UART_MAIN_INTERRUPT_BREAK_ERROR | DL_UART_MAIN_INTERRUPT_FRAMING_ERROR | DL_UART_MAIN_INTERRUPT_PARITY_ERROR |
      DL_UART_MAIN_INTERRUPT_NOISE_ERROR);
}
