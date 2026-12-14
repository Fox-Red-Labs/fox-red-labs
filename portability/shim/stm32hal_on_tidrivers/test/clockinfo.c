/* Prints the tick facts the layer's documentation quotes: the ClockP tick period, the tick counts before and after a 100 ms HAL_Delay, and the CPU clock the DPL reports. */
#include <stdio.h>
static UART_HandleTypeDef huart = { .Instance = USART2, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
int main(void) {
  HAL_Init(); HAL_UART_Init(&huart);
  for (int i = 0; i < 6; i++) {
    uint32_t t0 = ClockP_getSystemTicks(); uint64_t t64 = ClockP_getSystemTicks64(); HAL_Delay(100); uint32_t t1 = ClockP_getSystemTicks();
    ClockP_FreqHz f; ClockP_getCpuFreq(&f);
    char b[160]; int n = snprintf(b, sizeof b, "CLOCKINFO period_us=%lu ticks32_before=%lu ticks64_before=%lu delta_after_100ms=%lu cpu_hz=%lu HAL_GetTick=%lu\r\n",
      (unsigned long)ClockP_getSystemTickPeriod(), (unsigned long)t0, (unsigned long)t64, (unsigned long)(t1 - t0), (unsigned long)f.lo, (unsigned long)HAL_GetTick());
    HAL_UART_Transmit(&huart, (uint8_t *)b, (uint16_t)n, 1000);
  }
  for (;;) HAL_Delay(1000);
}
