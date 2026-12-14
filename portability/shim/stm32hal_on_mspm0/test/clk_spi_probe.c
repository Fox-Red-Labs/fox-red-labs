/* Probe: SPI loopback bit rate against the divider the layer programs, at 32 MHz and after ST's 64 MHz set-up. Prints SCR, bytes and time per prescaler. */
#include <stdio.h>
#include "ti_msp_dl_config.h"
static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static void say(const char *s) { HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }
static void spi(const char *tag) {
  static const uint32_t pre[] = { SPI_BAUDRATEPRESCALER_2, SPI_BAUDRATEPRESCALER_16, SPI_BAUDRATEPRESCALER_64, SPI_BAUDRATEPRESCALER_256 };
  static uint8_t tx[200], rx[200]; char b[160];
  for (unsigned i = 0; i < 4; i++) {
    static SPI_HandleTypeDef hs; hs = (SPI_HandleTypeDef){ .Instance = SPI1, .Init = { SPI_MODE_MASTER, 0, 8, 0, 0, 0, pre[i], 0 } };
    HAL_SPI_Init(&hs);
    uint32_t scr = DL_SPI_getBitRateSerialClockDivider(UC3);
    uint32_t s1 = DL_SPI_getBitRateSerialClockDivider(UC3); DL_SPI_disable(UC3); DL_SPI_setBitRateSerialClockDivider(UC3, 15); uint32_t s2 = DL_SPI_getBitRateSerialClockDivider(UC3); DL_SPI_enable(UC3); uint32_t s3 = DL_SPI_getBitRateSerialClockDivider(UC3); (void)s1; uint32_t s4 = 0; for (int k = 1; k <= 40 && s4 != 15; k++) { DL_SPI_setBitRateSerialClockDivider(UC3, 15); delay_cycles(200u * k); s4 = DL_SPI_getBitRateSerialClockDivider(UC3); } DL_SPI_disable(UC3); DL_SPI_setBitRateSerialClockDivider(UC3, 15); delay_cycles(20000); s4 = s4 * 1000u + DL_SPI_getBitRateSerialClockDivider(UC3); DL_SPI_enable(UC3); uint32_t a = HAL_GetTick();
    for (int k = 0; k < 20; k++) HAL_SPI_TransmitReceive(&hs, tx, rx, 200, 1000);
    uint32_t ms = HAL_GetTick() - a;
    snprintf(b, sizeof b, "SPIP %s prescaler %u scr %u (layer says %u; ulp %u b_pclk1 %u policy %u): 4000 bytes in %u ms\r\n", tag, (unsigned)pre[i], (unsigned)scr, (unsigned)fr_clk_spi_scr(pre[i]), (unsigned)fr_clk.ulp, (unsigned)fr_clk.b_pclk1, (unsigned)fr_clk.policy, (unsigned)ms); snprintf(b, sizeof b, "SPIQ after init %u; disabled+set 15 reads %u; enabled %u; set 15 while enabled reads %u\r\n", (unsigned)s1, (unsigned)s2, (unsigned)s3, (unsigned)s4); say(b); say(b);
  }
}
int main(void) {
  SYSCFG_DL_init(); HAL_Init(); HAL_UART_Init(&huart);
  for (;;) {
    spi("32MHz");
    RCC_OscInitTypeDef o = {0}; RCC_ClkInitTypeDef c = {0};
    o.OscillatorType = RCC_OSCILLATORTYPE_HSI; o.HSIState = RCC_HSI_ON; o.HSIDiv = RCC_HSI_DIV1; o.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
    o.PLL.PLLState = RCC_PLL_ON; o.PLL.PLLSource = RCC_PLLSOURCE_HSI; o.PLL.PLLM = RCC_PLLM_DIV1; o.PLL.PLLN = 8; o.PLL.PLLP = RCC_PLLP_DIV2; o.PLL.PLLR = RCC_PLLR_DIV2;
    HAL_RCC_OscConfig(&o);
    c.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1; c.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK; c.AHBCLKDivider = RCC_SYSCLK_DIV1; c.APB1CLKDivider = RCC_HCLK_DIV1;
    HAL_RCC_ClockConfig(&c, FLASH_LATENCY_2);
    spi("64MHz");
    o.PLL.PLLState = RCC_PLL_OFF; HAL_RCC_OscConfig(&o); c.SYSCLKSource = RCC_SYSCLKSOURCE_HSI; HAL_RCC_ClockConfig(&c, 0);
    spi("16MHz");
    HAL_Delay(2000);
  }
}
