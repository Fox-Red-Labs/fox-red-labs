/* Probe 2 (G5187): which write to the SPI divider sticks once the PLL runs. Prints the block's registers after each step. */
#include <stdio.h>
#include "ti_msp_dl_config.h"
static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static void say(const char *s) { HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }
#define P(tag) do { static char b[200]; UNICOMMSPI_Regs *r = UC3->spi; snprintf(b, sizeof b, "SP2 %-22s CLKSEL %02x CLKDIV %x CLKCTL %x CTL1 %x STAT %x PWREN %x MCLKCFG %x CLKSTATUS %x\r\n", tag, (unsigned)r->CLKSEL, (unsigned)r->CLKDIV, (unsigned)r->CLKCTL, (unsigned)r->CTL1, (unsigned)r->STAT, (unsigned)UC3->inst->GPRCM.PWREN, (unsigned)SYSCTL->SOCLOCK.MCLKCFG, (unsigned)SYSCTL->SOCLOCK.CLKSTATUS); say(b); } while (0)
static void tryw(const char *tag) {
  static const unsigned dly[] = { 16, 32, 64, 128, 256, 1000 };
  for (unsigned i = 0; i < 6; i++) {
    UNICOMMSPI_Regs *r;
    DL_SPI_reset(UC3); DL_SPI_enablePower(UC3); delay_cycles(dly[i]); { static char q[80]; snprintf(q, sizeof q, "SP2   IPMODE after power+delay %x\r\n", (unsigned)UC3->inst->IPMODE); say(q); } DL_UNICOMM_setIPMode(UC3, DL_UNICOMM_SPI); r = UC3->spi;
    static DL_SPI_ClockConfig cc = { .clockSel = DL_SPI_CLOCK_BUSCLK, .divideRatio = DL_SPI_CLOCK_DIVIDE_RATIO_1 };
    DL_SPI_setClockConfig(UC3, &cc); r->CLKCTL = 15;
    { static char b[120]; snprintf(b, sizeof b, "SP2 %s delay %u cycles after reset+power: CLKSEL %02x CLKCTL %x\r\n", tag, dly[i], (unsigned)r->CLKSEL, (unsigned)r->CLKCTL); say(b); }
  }
}
int main(void) {
  SYSCFG_DL_init(); HAL_Init(); HAL_UART_Init(&huart);
  for (;;) {
    static SPI_HandleTypeDef hs; hs = (SPI_HandleTypeDef){ .Instance = SPI1, .Init = { SPI_MODE_MASTER, 0, 8, 0, 0, 0, SPI_BAUDRATEPRESCALER_64, 0 } };
    HAL_SPI_Init(&hs); P("32MHz after init"); tryw("32MHz");
    RCC_OscInitTypeDef o = {0}; RCC_ClkInitTypeDef c = {0};
    o.OscillatorType = RCC_OSCILLATORTYPE_HSI; o.HSIState = RCC_HSI_ON; o.HSIDiv = RCC_HSI_DIV1; o.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
    o.PLL.PLLState = RCC_PLL_ON; o.PLL.PLLSource = RCC_PLLSOURCE_HSI; o.PLL.PLLM = RCC_PLLM_DIV1; o.PLL.PLLN = 8; o.PLL.PLLP = RCC_PLLP_DIV2; o.PLL.PLLR = RCC_PLLR_DIV2;
    HAL_RCC_OscConfig(&o);
    c.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1; c.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK; c.AHBCLKDivider = RCC_SYSCLK_DIV1; c.APB1CLKDivider = RCC_HCLK_DIV1;
    HAL_RCC_ClockConfig(&c, FLASH_LATENCY_2);
    P("64MHz after switch"); tryw("64MHz");
    HAL_SPI_Init(&hs); P("64MHz re-init");
    o.PLL.PLLState = RCC_PLL_OFF; HAL_RCC_OscConfig(&o); c.SYSCLKSource = RCC_SYSCLKSOURCE_HSI; HAL_RCC_ClockConfig(&c, 0);
    P("16MHz after switch"); HAL_Delay(2000);
  }
}
