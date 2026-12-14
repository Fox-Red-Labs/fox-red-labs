/* DLMS/COSEM meter on an LP-MSPM0 board. Written against ST's HAL names; the stm32hal_on_mspm0 layer answers them.
 * The board's console UART (the LaunchPad USB serial port) is the HDLC link: 9600 8N1, nothing else is printed on it.
 * Wires: none. A Mac runs host/test_dlms.py --serial <port> against it. */
#include <stdio.h>
#include "ti_msp_dl_config.h"
#ifdef __MSPM0G5187__
#include "boards/mspm0g5187/fr_pincm.h"
#endif
#include "meter_app.h"

#ifndef METER_STORE_BASE
#define METER_STORE_BASE 0x0001F000u        /* the last 4 kB of a 128 kB part; build_mspm0.sh checks that the image ends below it */
#endif
static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 9600, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static RTC_HandleTypeDef hrtc;

int main(void) {
  SYSCFG_DL_init();
  HAL_Init();
  if (HAL_UART_Init(&huart) != HAL_OK) for (;;) { }
  HAL_RTC_Init(&hrtc);
  /* the RTC has no battery here: start from a fixed date, a client sets the real time with the clock object */
  { RTC_DateTypeDef d = { 2, 12, 8, 26 }; RTC_TimeTypeDef t = { 12, 0, 0, 0, 0, 0, 0, 0 };
    HAL_RTC_SetDate(&hrtc, &d, RTC_FORMAT_BIN); HAL_RTC_SetTime(&hrtc, &t, RTC_FORMAT_BIN); }
  if (meter_init(&huart, &hrtc, METER_STORE_BASE) != 0) for (;;) { }
  meter_set_sim_power_w(3600);
  for (;;) meter_poll();
}
