/* Serial3: UART3. Its own file so the object and its interrupt handler are linked only into sketches that use it; the
   chip's default handler stands in otherwise. */
#include "Arduino.h"
#include "pins.h"
UartSerial Serial3(3);
extern "C" void UART3_IRQHandler(void)
{
  Serial3._isr();
  DL_UART_Main_clearInterruptStatus(UART3, DL_UART_MAIN_INTERRUPT_RX | DL_UART_MAIN_INTERRUPT_OVERRUN_ERROR |
      DL_UART_MAIN_INTERRUPT_BREAK_ERROR | DL_UART_MAIN_INTERRUPT_FRAMING_ERROR | DL_UART_MAIN_INTERRUPT_PARITY_ERROR |
      DL_UART_MAIN_INTERRUPT_NOISE_ERROR);
}
