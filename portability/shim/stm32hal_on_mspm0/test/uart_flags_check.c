/* Check: the UART status flags an ST program reads without a HAL call, __HAL_UART_GET_FLAG and __HAL_UART_CLEAR_OREFLAG.
   The UART's own loopback bit feeds its transmitter into its receiver, so there is no wire and the host sends nothing. Results are kept while the
   loopback bit is set and printed after it is cleared.
   C1 flags after init, C2 idle transmitter, C3 and C4 one byte round, C5 overrun seen, C6 the overrun guard as an application writes it,
   C7 a receive after the overrun, C8 a flag the layer does not carry reads as 0.
   Each line is "UFLAG Cn <name> PASS|FAIL <numbers>"; "UFLAG DONE pass=<n> fail=<n>" ends a round. Expectation: port/EXPECTATION-uart-flags-2026-12-11.txt */
#include <stdio.h>
#include <string.h>
#include "ti_msp_dl_config.h"
static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static struct { int ok; unsigned a, b; } r[9];
static const char *const name[9] = { "", "after_init", "idle_txe_tc", "rxne_after_byte", "byte_equal_rxne_clear", "overrun_seen", "guard_clears", "receive_after_overrun", "other_flag_zero" };
static void say(const char *s) { HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }
static void set(int n, int ok, unsigned a, unsigned b) { r[n].ok = ok; r[n].a = a; r[n].b = b; }
#define F(x) ((unsigned)(__HAL_UART_GET_FLAG(&huart, (x)) != 0))
static void drain(void) { uint8_t d; while (F(UART_FLAG_RXNE)) HAL_UART_Receive(&huart, &d, 1, 2); }
/* the two lines as the application writes them */
static void overrun_guard(UART_HandleTypeDef *h) {
  if (__HAL_UART_GET_FLAG(h, UART_FLAG_ORE)) {
    __HAL_UART_CLEAR_OREFLAG(h);
  }
}

int main(void) {
  SYSCFG_DL_init(); HAL_Init(); HAL_UART_Init(&huart);
  for (;;) {
    static const uint8_t flood[16] = "0123456789abcdef";
    uint8_t tx = 0xA5, rx = 0; HAL_StatusTypeDef st;
    HAL_Delay(20); drain(); overrun_guard(&huart);
    set(1, F(UART_FLAG_ORE) == 0 && F(UART_FLAG_RXNE) == 0, F(UART_FLAG_ORE), F(UART_FLAG_RXNE));
    set(2, F(UART_FLAG_TXE) == 1 && F(UART_FLAG_TC) == 1, F(UART_FLAG_TXE), F(UART_FLAG_TC));
    DL_UART_Main_enableLoopbackMode(FR_DLUART(huart.Instance));
    HAL_UART_Transmit(&huart, &tx, 1, 100); HAL_Delay(2);
    set(3, F(UART_FLAG_RXNE) == 1, F(UART_FLAG_RXNE), F(UART_FLAG_ORE));
    st = HAL_UART_Receive(&huart, &rx, 1, 100);
    set(4, st == HAL_OK && rx == tx && F(UART_FLAG_RXNE) == 0, rx, F(UART_FLAG_RXNE));
    HAL_UART_Transmit(&huart, flood, sizeof flood, 100); HAL_Delay(2);
    set(5, F(UART_FLAG_ORE) == 1, F(UART_FLAG_ORE), F(UART_FLAG_RXNE));
    overrun_guard(&huart);
    set(6, F(UART_FLAG_ORE) == 0, F(UART_FLAG_ORE), 0);
    drain(); tx = 0x3C; rx = 0;
    HAL_UART_Transmit(&huart, &tx, 1, 100);
    st = HAL_UART_Receive(&huart, &rx, 1, 100);
    set(7, st == HAL_OK && rx == tx, rx, (unsigned)st);
    set(8, F(UART_FLAG_IDLE) == 0, F(UART_FLAG_IDLE), 0);
    DL_UART_Main_disableLoopbackMode(FR_DLUART(huart.Instance));
    HAL_Delay(5); drain(); overrun_guard(&huart);
    unsigned pass = 0, fail = 0;
    for (int n = 1; n <= 8; n++) {
      char l[100]; snprintf(l, sizeof l, "UFLAG C%d %s %s %u %u\r\n", n, name[n], r[n].ok ? "PASS" : "FAIL", r[n].a, r[n].b); say(l);
      if (r[n].ok) pass++; else fail++;
    }
    { char l[60]; snprintf(l, sizeof l, "UFLAG DONE pass=%u fail=%u\r\n", pass, fail); say(l); }
    HAL_Delay(2000);
  }
}
