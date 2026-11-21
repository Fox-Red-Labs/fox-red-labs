/* Drives afiskon/stm32-ssd1306 (unchanged, MIT) on the LP-MSPM0G3507 through the STM32 HAL shim.
 * This file is what a user writes for the library: it owns hi2c1, as the library's README says, and calls its API.
 * Console on the backchannel UART: one line per step, and the shim's I2C status after the screen update. */
#include <stdio.h>
#include "ti_msp_dl_config.h"
#include "ssd1306.h"
#include "ssd1306_fonts.h"

I2C_HandleTypeDef hi2c1 = { .Instance = I2C1, .Init = { 400000, 0, 0, I2C_ADDRESSINGMODE_7BIT } };
static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static char line[96];
static void say(const char *s) { HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }

int main(void) {
  SYSCFG_DL_init();
  HAL_Init();
  HAL_UART_Init(&huart);
  HAL_I2C_Init(&hi2c1);
  say("\r\nBOOT ssd1306 on mspm0 via stm32 hal shim\r\n");
  uint32_t t0 = HAL_GetTick();
  HAL_StatusTypeDef probe = HAL_I2C_IsDeviceReady(&hi2c1, SSD1306_I2C_ADDR, 2, 20);
  snprintf(line, sizeof line, "PROBE 0x%02X %s (i2c error %u)\r\n", SSD1306_I2C_ADDR >> 1, probe == HAL_OK ? "ACK" : "NACK", (unsigned)HAL_I2C_GetError(&hi2c1)); say(line);
  ssd1306_Init();
  ssd1306_Fill(Black);
  ssd1306_SetCursor(2, 0);  ssd1306_WriteString("Fox Red Labs", Font_11x18, White);
  ssd1306_SetCursor(2, 22); ssd1306_WriteString("STM32 HAL on MSPM0", Font_7x10, White);
  ssd1306_Line(0, 40, 127, 40, White);
  ssd1306_DrawRectangle(0, 44, 127, 63, White);
  ssd1306_SetCursor(6, 48); ssd1306_WriteString("shim, no edits", Font_7x10, White);
  ssd1306_UpdateScreen();
  snprintf(line, sizeof line, "DRAWN init+update in %u ms, last i2c error %u\r\n", (unsigned)(HAL_GetTick() - t0), (unsigned)HAL_I2C_GetError(&hi2c1)); say(line);
  uint32_t n = 0;
  for (;;) {  /* a moving dot, so a person can see the screen is live */
    ssd1306_DrawPixel((n * 3) % 128, 41 + (n / 43) % 2, (n & 1) ? White : Black);
    if (!(++n % 20)) ssd1306_UpdateScreen();
    HAL_Delay(5);
    if (n == 1000) { snprintf(line, sizeof line, "LIVE %u frames, last i2c error %u\r\n", (unsigned)(n / 20), (unsigned)HAL_I2C_GetError(&hi2c1)); say(line); }
  }
}
