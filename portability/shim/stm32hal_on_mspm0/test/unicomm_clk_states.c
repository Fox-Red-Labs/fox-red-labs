/* The UART, I2C and SPI of the LP-MSPM0G5187 keep their bit rates in three clock states. No wire is needed: SPI1 uses the block's internal
   loopback, I2C1 sends an address nobody answers, and the UART check is the console line itself, read by the host at 115200.
   Build with the board's selftest.syscfg and -DFR_SPI_INTERNAL_LOOPBACK.
     A  the boot clock after TI's SysConfig set-up: MCLK on SYSOSC at 32 MHz, divider field at 1.
     S  MCLK on SYSOSC with MCLKCFG.UDIV at its reset value (divide by 2) and the layer's clock read again: the state a program is in
        when it never runs TI's clock set-up (ST's UART_Printf). The divider does not act there (TRM SLAU846G, section 2.3.2.3).
     B  after ST's clock set-up from STM32CubeF4 UART_Printf: the PLL at 80 MHz, ULPCLK 40 MHz.
   Each state opens the three peripherals again and prints
     "UCS <state> mclk=<Hz> ulp=<Hz> udiv=<field> spi_ms=<t> spi_clk_hz=<est> spi=<PASS|FAIL> i2c_ms=<t> i2c=<PASS|FAIL>"
   spi_clk_hz is the SPI block's clock worked back from the measured time, (bits / time) * 2 * (SCR + 1); PASS when it is 0.70 to 1.10 of
   MCLK (the per-byte software gap makes it read low; the wrong clock would read 0.4 or 1.7). The I2C time for 400 address probes at
   100 kHz passes within 25 % of state A's (the wrong clock would halve or double it). "UCS DONE pass=<n> fail=<m>" ends the round.
   Expectation: logs/mspm0g5187/unicomm-clk-states-2026-12-12/EXPECTATION.txt */
#include <stdio.h>
#include <string.h>
#include "ti_msp_dl_config.h"
void fr_clk_init(void);
static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static I2C_HandleTypeDef hi2c = { .Instance = I2C1, .Init = { 100000, 0, 0, I2C_ADDRESSINGMODE_7BIT } };
static SPI_HandleTypeDef hspi = { .Instance = SPI1, .Init = { SPI_MODE_MASTER, 0, 8, 0, 0, 0, SPI_BAUDRATEPRESCALER_256, 0 } };
#define SPI_BYTES 4000u
#define I2C_PROBES 400u
static uint32_t i2c_a, n_pass, n_fail;
static void state(char name) {
  static uint8_t tx[100], rx[100];
  HAL_UART_Init(&huart);
  HAL_StatusTypeDef is = HAL_SPI_Init(&hspi), ii = HAL_I2C_Init(&hi2c);
  uint32_t scr = fr_clk_spi_scr(hspi.Init.BaudRatePrescaler);
  for (unsigned k = 0; k < sizeof tx; k++) tx[k] = (uint8_t)(k * 7u + 1u);
  uint32_t bad = 0, t0 = HAL_GetTick();
  for (unsigned n = 0; n < SPI_BYTES / sizeof tx; n++) { if (HAL_SPI_TransmitReceive(&hspi, tx, rx, sizeof tx, 1000) != HAL_OK || memcmp(tx, rx, sizeof tx)) bad++; }
  uint32_t spi_ms = HAL_GetTick() - t0;
  uint32_t nack = 0; uint8_t z = 0; t0 = HAL_GetTick();
  for (unsigned n = 0; n < I2C_PROBES; n++) { if (HAL_I2C_Master_Transmit(&hi2c, 0x3C << 1, &z, 1, 100) == HAL_ERROR) nack++; }
  uint32_t i2c_ms = HAL_GetTick() - t0;
  uint32_t est = spi_ms ? (uint32_t)(((uint64_t)SPI_BYTES * 8u * 1000u / spi_ms) * 2u * (scr + 1u)) : 0;
  if (name == 'A') i2c_a = i2c_ms;
  int spi_ok = is == HAL_OK && !bad && est >= fr_clk.mclk / 100u * 70u && est <= fr_clk.mclk / 100u * 110u;
  int i2c_ok = ii == HAL_OK && nack == I2C_PROBES && i2c_a && i2c_ms * 4u >= i2c_a * 3u && i2c_ms * 4u <= i2c_a * 5u;
  if (spi_ok) n_pass++; else n_fail++;
  if (i2c_ok) n_pass++; else n_fail++;
  printf("UCS %c mclk=%lu ulp=%lu udiv=%lu spi_ms=%lu spi_clk_hz=%lu spi=%s i2c_ms=%lu i2c=%s\r\n", name, (unsigned long)fr_clk.mclk, (unsigned long)fr_clk.ulp,
         (unsigned long)((SYSCTL->SOCLOCK.MCLKCFG & SYSCTL_MCLKCFG_UDIV_MASK) >> SYSCTL_MCLKCFG_UDIV_OFS), (unsigned long)spi_ms, (unsigned long)est, spi_ok ? "PASS" : "FAIL",
         (unsigned long)i2c_ms, i2c_ok ? "PASS" : "FAIL");
}
static void st_clock_setup(void) {      /* the calls of SystemClock_Config in STM32CubeF4's UART_Printf for the NUCLEO-F411RE */
  RCC_OscInitTypeDef o = {0}; RCC_ClkInitTypeDef c = {0};
  o.OscillatorType = RCC_OSCILLATORTYPE_HSI; o.HSIState = RCC_HSI_ON; o.HSICalibrationValue = 0x10;
  o.PLL.PLLState = RCC_PLL_ON; o.PLL.PLLSource = RCC_PLLSOURCE_HSI; o.PLL.PLLM = 16; o.PLL.PLLN = 400; o.PLL.PLLP = RCC_PLLP_DIV4; o.PLL.PLLQ = 7;
  HAL_RCC_OscConfig(&o);
  c.ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
  c.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK; c.AHBCLKDivider = RCC_SYSCLK_DIV1; c.APB1CLKDivider = RCC_HCLK_DIV2; c.APB2CLKDivider = RCC_HCLK_DIV1;
  HAL_RCC_ClockConfig(&c, FLASH_LATENCY_3);
}
int main(void) {
  SYSCFG_DL_init(); HAL_Init(); HAL_UART_Init(&huart);
  printf("\r\nBOOT unicomm-clk-states\r\n");
  state('A');
  DL_SYSCTL_setULPCLKDivider(DL_SYSCTL_ULPCLK_DIV_2); fr_clk_init();
  state('S');
  st_clock_setup();
  state('B');
  printf("UCS DONE pass=%lu fail=%lu\r\n", (unsigned long)n_pass, (unsigned long)n_fail);
  for (;;) { HAL_Delay(1000); }
}
