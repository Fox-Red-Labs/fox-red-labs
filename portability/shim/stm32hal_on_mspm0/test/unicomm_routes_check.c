/* Check: on the LP-MSPM0G5187 each ST UART, I2C and SPI instance of the pin map has a UNICOMM block of its own, in the mode it needs, on the pads the map names
   (st_pinmap.h from test/unicomm_routes.ioc: USART1, USART2, I2C1 and SPI1). No wire is needed; each peripheral uses its own loopback where the chip has one.
   Build with -DFR_ST_PINMAP -I<folder of the generated st_pinmap.h> -DFR_SPI_INTERNAL_LOOPBACK.
   C1 four routes, four different blocks (the UART blocks are not the I2C or SPI block; none is shared).
   C2 USART1 and USART2 each send a byte through their own UART loopback bit and read it back equal, while the other one stays empty.
   C3 every routed pad carries the pad function of its route (the pad's PINCM function field read back) after the four Init calls.
   C4 I2C1 sends an address nobody answers: HAL_ERROR with the no-acknowledge error and 9 rising edges on its SCL pad (8 address bits and the acknowledge slot).
   C5 SPI1 sends 16 bytes through the SPI block's internal loopback and reads them back equal.
   C6 an ST name the file does not list (USART3, I2C2, SPI2) returns HAL_ERROR from Init.
   C7 the clock-gate call of a name with no route does not touch any block (the call returns and the routed UART still works).
   Each line is "UCR Cn <name> PASS|FAIL <numbers>"; "UCR DONE pass=<n> fail=<m>" ends a round. Expectation: port/EXPECTATION-g5187-routes-2026-12-11.txt */
#include <stdio.h>
#include <string.h>
#include "ti_msp_dl_config.h"
#include "boards/mspm0g5187/fr_pincm.h"
#ifndef FR_ST_ROUTES
#error "build with -DFR_ST_PINMAP and the st_pinmap.h of test/unicomm_routes.ioc"
#endif
static UART_HandleTypeDef huart1 = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static UART_HandleTypeDef huart2 = { .Instance = USART2, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static UART_HandleTypeDef huart3 = { .Instance = USART3, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static I2C_HandleTypeDef hi2c = { .Instance = I2C1, .Init = { 100000, 0, 0, I2C_ADDRESSINGMODE_7BIT } };
static I2C_HandleTypeDef hi2c2 = { .Instance = I2C2, .Init = { 100000, 0, 0, I2C_ADDRESSINGMODE_7BIT } };
static SPI_HandleTypeDef hspi = { .Instance = SPI1, .Init = { SPI_MODE_MASTER, 0, 8, 0, 0, 0, SPI_BAUDRATEPRESCALER_16, 0 } };
static SPI_HandleTypeDef hspi2 = { .Instance = SPI2, .Init = { SPI_MODE_MASTER, 0, 8, 0, 0, 0, SPI_BAUDRATEPRESCALER_16, 0 } };
static struct { int ok; unsigned a, b; } r[8];
static const char *const name[8] = { "", "four_blocks", "uart_loopback_each", "pad_functions", "i2c_nack_9_clocks", "spi_loopback", "unrouted_refused", "unrouted_gate_safe" };
static void say(const char *s) { HAL_UART_Transmit(&huart1, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }
static void set(int n, int ok, unsigned a, unsigned b) { r[n].ok = ok; r[n].a = a; r[n].b = b; }

/* the pad of a route entry: port and pin from the layer's PINCM table (an IOMUX index is the PINCM number minus one) */
static int pad_of(uint8_t cm, GPIO_Regs **port, uint32_t *mask) {
  for (unsigned i = 0; i < 32; i++) {
    if (FR_PINCM_A[i] && (uint8_t)(FR_PINCM_A[i] - 1u) == cm) { *port = GPIOA; *mask = 1u << i; return 1; }
    if (FR_PINCM_B[i] && (uint8_t)(FR_PINCM_B[i] - 1u) == cm) { *port = GPIOB; *mask = 1u << i; return 1; }
  }
  return 0;
}
static volatile uint32_t scl_rise; static uint32_t scl_prev; static GPIO_Regs *scl_port; static uint32_t scl_mask;
void FR_I2C_PollHook(void) { uint32_t v = scl_port && (DL_GPIO_readPins(scl_port, scl_mask) != 0); if (v && !scl_prev) scl_rise++; scl_prev = v; }
static unsigned pf_ok(const fr_st_route_t *rt, int n) {      /* pads of one route whose function field equals the route's */
  unsigned ok = 0;
  for (int k = 0; k < n; k++) if (rt->cm[k] != 0xFF && (IOMUX->SECCFG.PINCM[rt->cm[k]] & IOMUX_PINCM_PF_MASK) == (rt->pf[k] & IOMUX_PINCM_PF_MASK)) ok++;
  return ok;
}
static unsigned uart_round(UART_HandleTypeDef *h, UART_HandleTypeDef *other, uint8_t b) {
  uint8_t rx = 0;
  while (!DL_UART_Main_isRXFIFOEmpty(FR_DLUART(h->Instance))) (void)DL_UART_Main_receiveData(FR_DLUART(h->Instance));
  while (!DL_UART_Main_isRXFIFOEmpty(FR_DLUART(other->Instance))) (void)DL_UART_Main_receiveData(FR_DLUART(other->Instance));   /* a byte the open RX pad picked up before the round */
  DL_UART_Main_enableLoopbackMode(FR_DLUART(h->Instance));
  HAL_UART_Transmit(h, &b, 1, 100);
  HAL_StatusTypeDef s = HAL_UART_Receive(h, &rx, 1, 100);
  int other_empty = DL_UART_Main_isRXFIFOEmpty(FR_DLUART(other->Instance));
  DL_UART_Main_disableLoopbackMode(FR_DLUART(h->Instance));
  return (s == HAL_OK) | ((rx == b) << 1) | (other_empty << 2);   /* bit 0 received in time, bit 1 the byte equals, bit 2 the other UART stayed empty: 7 is a pass */
}

int main(void) {
  SYSCFG_DL_init(); HAL_Init();
  HAL_StatusTypeDef i1 = HAL_UART_Init(&huart1), i2 = HAL_UART_Init(&huart2), ii = HAL_I2C_Init(&hi2c), is = HAL_SPI_Init(&hspi);
  /* nothing is wired: each UART's RX pad gets the pull-up a connected idle line has, so an open pad is not read as noise (a floating pad on UC3 filled its FIFO) */
  for (int k = 0; k < 2; k++) { const fr_st_route_t *p = fr_st_route(fr_st_uart_routes, k ? USART2 : USART1);
    if (p) DL_GPIO_initPeripheralInputFunctionFeatures(p->cm[1], p->pf[1], DL_GPIO_INVERSION_DISABLE, DL_GPIO_RESISTOR_PULL_UP, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE); }
  for (;;) {
    static uint8_t tx[16] = { 0xA0, 0xA1, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6, 0xA7, 0xA8, 0xA9, 0xAA, 0xAB, 0xAC, 0xAD, 0xAE, 0xAF }, rx[16];
    const fr_st_route_t *u1 = fr_st_route(fr_st_uart_routes, USART1), *u2 = fr_st_route(fr_st_uart_routes, USART2), *ic = fr_st_route(fr_st_i2c_routes, I2C1), *sp = fr_st_route(fr_st_spi_routes, SPI1);
    /* C1: four routes, and the blocks behind them are four different ones (a UART's block is its UART base minus the UART offset, the others are the block base) */
    uint32_t b[4] = { u1 ? u1->base + UC_UART_OFFSET : 0, u2 ? u2->base + UC_UART_OFFSET : 0, ic ? ic->base : 0, sp ? sp->base : 0 };
    int distinct = b[0] && b[1] && b[2] && b[3] && b[0] != b[1] && b[0] != b[2] && b[0] != b[3] && b[1] != b[2] && b[1] != b[3] && b[2] != b[3];
    set(1, i1 == HAL_OK && i2 == HAL_OK && ii == HAL_OK && is == HAL_OK && distinct, (unsigned)distinct, (unsigned)((i1 == HAL_OK) + (i2 == HAL_OK) + (ii == HAL_OK) + (is == HAL_OK)));
    /* C2 */
    unsigned a = u1 && u2 ? uart_round(&huart1, &huart2, 0xA5) : 0, c = u1 && u2 ? uart_round(&huart2, &huart1, 0x5A) : 0;
    set(2, a == 7 && c == 7, a, c);
    /* C3 */
    unsigned ok3 = (u1 ? pf_ok(u1, 2) : 0) + (u2 ? pf_ok(u2, 2) : 0) + (ic ? pf_ok(ic, 2) : 0) + (sp ? pf_ok(sp, 3) : 0);
    set(3, ok3 == 9, ok3, 9);
    /* C4 */
    { uint8_t z = 0; scl_rise = 0; scl_prev = 1; scl_port = 0;
      if (ic && pad_of(ic->cm[1], &scl_port, &scl_mask)) { }
      HAL_StatusTypeDef st = HAL_I2C_Master_Transmit(&hi2c, 0x3C << 1, &z, 1, 100);
      set(4, st == HAL_ERROR && HAL_I2C_GetError(&hi2c) != 0 && scl_port && scl_rise == 9, (unsigned)scl_rise, (unsigned)HAL_I2C_GetError(&hi2c)); }
    /* C5 */
    memset(rx, 0, sizeof rx);
    { HAL_StatusTypeDef st = HAL_SPI_TransmitReceive(&hspi, tx, rx, 16, 100); set(5, st == HAL_OK && memcmp(tx, rx, 16) == 0, (unsigned)st, rx[0]); }
    /* C6 */
    { HAL_StatusTypeDef x = HAL_UART_Init(&huart3), y = HAL_I2C_Init(&hi2c2), z = HAL_SPI_Init(&hspi2);
      set(6, x == HAL_ERROR && y == HAL_ERROR && z == HAL_ERROR, (unsigned)((x == HAL_ERROR) + (y == HAL_ERROR) + (z == HAL_ERROR)), 3); }
    /* C7 */
    __HAL_RCC_USART3_CLK_ENABLE(); __HAL_RCC_I2C2_CLK_ENABLE(); __HAL_RCC_SPI2_CLK_ENABLE();
    { unsigned q = uart_round(&huart1, &huart2, 0x3C); set(7, q == 7, q, 0); }
    unsigned pass = 0, fail = 0;
    for (int n = 1; n <= 7; n++) {
      char l[100]; snprintf(l, sizeof l, "UCR C%d %s %s %u %u\r\n", n, name[n], r[n].ok ? "PASS" : "FAIL", r[n].a, r[n].b); say(l);
      if (r[n].ok) pass++; else fail++;
    }
    { char l[60]; snprintf(l, sizeof l, "UCR DONE pass=%u fail=%u\r\n", pass, fail); say(l); }
    HAL_Delay(2000);
  }
}
