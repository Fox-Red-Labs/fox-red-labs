/* FatFs on an SD card over the layer's SPI1 (PB9 SCLK, PB8 PICO, PB7 POCI, chip select PB6): mount, write a file, read it back, list.
 * Needs a card in an SPI breakout and four wires; builds only until a board run is recorded.
 *   "FATFS SD T<n> <name> PASS|FAIL <detail>"   and   "FATFS SD DONE PASS|FAIL passed=<n> of 5"                                                          */
#include <stdio.h>
#include <string.h>
#include "ti_msp_dl_config.h"
#include "stm32_hal_mspm0.h"
#include "ff_gen_drv.h"
#include "sd_spi_diskio.h"

static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static SPI_HandleTypeDef hspi = { .Instance = SPI1, .Init = { SPI_MODE_MASTER, 0, 8, 0, 0, 0, SPI_BAUDRATEPRESCALER_4, 0 } };
static void out(const char *s) { HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }
static char line[140]; static int passed;
#define REPORT(n, name, ok, ...) do { int l = snprintf(line, sizeof line, "FATFS SD T%d %s %s ", n, name, (ok) ? "PASS" : "FAIL"); \
  l += snprintf(line + l, sizeof line - l, __VA_ARGS__); snprintf(line + l, sizeof line - l, "\r\n"); out(line); passed += (ok) ? 1 : 0; } while (0)

static FATFS fs; static FIL f; static char path[4]; static uint8_t wbuf[2048], rbuf[2048];
int main(void) {
  SYSCFG_DL_init(); HAL_Init(); HAL_UART_Init(&huart); HAL_SPI_Init(&hspi);
  out("\r\nBOOT fatfs_sd_test\r\n");
  fr_sd_spi.hspi = &hspi; fr_sd_spi.cs_port = GPIOB; fr_sd_spi.cs_pin = GPIO_PIN_6; fr_sd_spi.fast_prescaler = SPI_BAUDRATEPRESCALER_4;
  GPIO_InitTypeDef g = { .Pin = GPIO_PIN_6, .Mode = GPIO_MODE_OUTPUT_PP, .Pull = GPIO_NOPULL, .Speed = GPIO_SPEED_FREQ_VERY_HIGH }; HAL_GPIO_Init(GPIOB, &g);
  UINT n = 0; FRESULT r;
  for (UINT i = 0; i < sizeof wbuf; i++) wbuf[i] = (uint8_t)(i * 13u + 5u);
  REPORT(1, "link_driver", FATFS_LinkDriver(&SD_SPI_Driver, path) == 0, "path=%s", path);
  r = f_mount(&fs, path, 1); REPORT(2, "mount", r == FR_OK, "fr=%d (13 means no FAT volume: format the card)", (int)r);
  if (r == FR_OK) {
    r = f_open(&f, "0:/FRTEST.BIN", FA_CREATE_ALWAYS | FA_WRITE); if (r == FR_OK) { r = f_write(&f, wbuf, sizeof wbuf, &n); f_close(&f); }
    REPORT(3, "write", r == FR_OK && n == sizeof wbuf, "fr=%d wrote=%u", (int)r, (unsigned)n);
    memset(rbuf, 0, sizeof rbuf); n = 0;
    r = f_open(&f, "0:/FRTEST.BIN", FA_READ); if (r == FR_OK) { r = f_read(&f, rbuf, sizeof rbuf, &n); f_close(&f); }
    REPORT(4, "read_back", r == FR_OK && n == sizeof rbuf && memcmp(rbuf, wbuf, sizeof wbuf) == 0, "fr=%d read=%u", (int)r, (unsigned)n);
    DIR d; FILINFO fi; int found = 0; r = f_opendir(&d, path);
    while (r == FR_OK && f_readdir(&d, &fi) == FR_OK && fi.fname[0]) if (strcmp(fi.fname, "FRTEST.BIN") == 0) found = 1;
    REPORT(5, "list", found, "found=%d", found);
    f_unlink("0:/FRTEST.BIN");
  }
  snprintf(line, sizeof line, "FATFS SD DONE %s passed=%d of 5\r\n", passed == 5 ? "PASS" : "FAIL", passed); out(line);
  for (;;) { }
}
