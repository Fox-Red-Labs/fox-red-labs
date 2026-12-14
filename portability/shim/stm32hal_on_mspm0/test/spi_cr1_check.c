/* Check: three things an ST project does without a HAL call for it.
   C1 to C5  the SD-card speed change, MODIFY_REG(hspi.Instance->CR1, SPI_BAUDRATEPRESCALER_256, SPI_BAUDRATEPRESCALER_n): the SPI clock divider must hold
             what HAL_SPI_Init would set for that prescaler, and a byte must still go round (build with -DFR_SPI_INTERNAL_LOOPBACK, no wire).
   C6        MODIFY_REG on an ordinary register-like variable still masks and sets.
   C7 to C9  timegm (TI's C library has none): one day is 86,400, and gmtime gives back the date that went in.
   C10       printf reaches the program's own _write.
   Each line is "CR1 Cn <name> PASS|FAIL <numbers>"; "CR1 DONE pass=<n> fail=<n>" ends a round. Expectation: port/EXPECTATION-spi-cr1-2026-12-09.txt */
#include <stdio.h>
#include <time.h>
#include "ti_msp_dl_config.h"
static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static SPI_HandleTypeDef hspi1;
static unsigned n_write, pass, fail;
int _write(int file, char *ptr, int len) { (void)file; n_write++; HAL_UART_Transmit(&huart, (uint8_t *)ptr, (uint16_t)len, 1000); return len; }
static void say(const char *s) { HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }
static void rep(int n, const char *name, int ok, unsigned a, unsigned b) {
  char l[120]; snprintf(l, sizeof l, "CR1 C%d %s %s %u %u\r\n", n, name, ok ? "PASS" : "FAIL", a, b); say(l); if (ok) pass++; else fail++;
}
#ifdef __MSPM0G5187__
#define SCR_NOW() DL_SPI_getBitRateSerialClockDivider(UC3)
#else
#define SCR_NOW() DL_SPI_getBitRateSerialClockDivider((SPI_Regs *)SPI1)
#endif
/* the two lines as FatFs SD-card drivers write them */
#define SD_SPI_HANDLE hspi1
#define FCLK_SLOW() { MODIFY_REG(SD_SPI_HANDLE.Instance->CR1, SPI_BAUDRATEPRESCALER_256, SPI_BAUDRATEPRESCALER_128); }
#define FCLK_FAST() { MODIFY_REG(SD_SPI_HANDLE.Instance->CR1, SPI_BAUDRATEPRESCALER_256, SPI_BAUDRATEPRESCALER_8); }
static int loop_byte(uint8_t v) { uint8_t rx = 0; return HAL_SPI_TransmitReceive(&hspi1, &v, &rx, 1, 100) == HAL_OK && rx == v; }

int main(void) {
  SYSCFG_DL_init(); HAL_Init(); HAL_UART_Init(&huart);
  for (;;) {
    pass = fail = 0;
    hspi1 = (SPI_HandleTypeDef){ .Instance = SPI1, .Init = { SPI_MODE_MASTER, 0, 8, 0, 0, 0, SPI_BAUDRATEPRESCALER_256, 0 } };
    HAL_SPI_Init(&hspi1);
    unsigned s256 = SCR_NOW();
    rep(1, "init_256", s256 == fr_clk_spi_scr(256), s256, (unsigned)fr_clk_spi_scr(256));
    FCLK_FAST();
    unsigned s8 = SCR_NOW();
    rep(2, "fast_8", s8 == fr_clk_spi_scr(8) && s8 != s256, s8, (unsigned)fr_clk_spi_scr(8));
    rep(3, "byte_after_fast", loop_byte(0xA5), 0, 0);
    FCLK_SLOW();
    unsigned s128 = SCR_NOW();
    rep(4, "slow_128", s128 == fr_clk_spi_scr(128) && s128 != s8, s128, (unsigned)fr_clk_spi_scr(128));
    rep(5, "byte_after_slow", loop_byte(0x3C) && hspi1.Init.BaudRatePrescaler == SPI_BAUDRATEPRESCALER_128, (unsigned)hspi1.Init.BaudRatePrescaler, 0);
    static volatile uint32_t reg = 0xF0F0u;
    MODIFY_REG(reg, 0x00F0u, 0x0005u);
    rep(6, "modify_reg_plain", reg == 0xF005u, (unsigned)reg, 0xF005u);
    struct tm a = { .tm_year = 126, .tm_mon = 11, .tm_mday = 9, .tm_hour = 12, .tm_min = 34, .tm_sec = 56 }, b = a;
    b.tm_mday = 10;
    time_t ta = timegm(&a), tb = timegm(&b);
    rep(7, "timegm_one_day", (unsigned)(tb - ta) == 86400u, (unsigned)(tb - ta), 86400u);
    struct tm *g = gmtime(&ta);
    rep(8, "timegm_round_trip", g && g->tm_year == 126 && g->tm_mon == 11 && g->tm_mday == 9 && g->tm_hour == 12 && g->tm_min == 34 && g->tm_sec == 56, g ? (unsigned)g->tm_mday : 0, g ? (unsigned)g->tm_hour : 0);
    struct tm l = { .tm_year = 100, .tm_mon = 1, .tm_mday = 29 }, m = { .tm_year = 100, .tm_mon = 2, .tm_mday = 1 };      /* 2000 is a leap year */
    rep(9, "timegm_leap_day", (unsigned)(timegm(&m) - timegm(&l)) == 86400u, (unsigned)(timegm(&m) - timegm(&l)), 86400u);
    unsigned w0 = n_write;
    printf("CR1 via printf and _write\r\n");
    rep(10, "printf_reaches_write", n_write > w0, n_write - w0, 0);
    char l2[64]; snprintf(l2, sizeof l2, "CR1 DONE pass=%u fail=%u\r\n", pass, fail); say(l2);
    HAL_Delay(3000);
  }
}
