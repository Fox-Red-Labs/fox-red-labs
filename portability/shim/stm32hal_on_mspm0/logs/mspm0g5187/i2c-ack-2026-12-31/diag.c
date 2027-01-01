#include <stdio.h>
#include "ti_msp_dl_config.h"
#include "boards/mspm0g5187/fr_pincm.h"
static UART_HandleTypeDef hu = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static I2C_HandleTypeDef hi = { .Instance = I2C1, .Init = { 100000, 0, 0, I2C_ADDRESSINGMODE_7BIT } };
static char b[200];
#define P(...) do { int l = snprintf(b, sizeof b, __VA_ARGS__); HAL_UART_Transmit(&hu, (uint8_t *)b, (uint16_t)l, 1000); } while (0)
#define SDA (1u<<8)
#define SCL (1u<<9)
static unsigned lv(void) { uint32_t v = GPIOA->DIN31_0; return ((v & SDA) ? 2u : 0) | ((v & SCL) ? 1u : 0); }
static void recover(void) {
  DL_GPIO_initDigitalInputFeatures(IOMUX_PINCM19, DL_GPIO_INVERSION_DISABLE, DL_GPIO_RESISTOR_PULL_UP, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);
  DL_GPIO_initDigitalInputFeatures(IOMUX_PINCM20, DL_GPIO_INVERSION_DISABLE, DL_GPIO_RESISTOR_PULL_UP, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);
  DL_GPIO_clearPins(GPIOA, SDA | SCL); DL_GPIO_disableOutput(GPIOA, SDA | SCL); HAL_Delay(1);
  unsigned a = lv();
  for (int i = 0; i < 9; i++) { DL_GPIO_enableOutput(GPIOA, SCL); delay_cycles(1600); DL_GPIO_disableOutput(GPIOA, SCL); delay_cycles(1600); }
  DL_GPIO_enableOutput(GPIOA, SDA); delay_cycles(1600); DL_GPIO_disableOutput(GPIOA, SDA); delay_cycles(1600);
  P("  recover: SDA/SCL before %u%u after %u%u\r\n", a >> 1, a & 1, lv() >> 1, lv() & 1);
  HAL_I2C_Init(&hi); HAL_Delay(1);
}
static void st(const char *n, int s, const uint8_t *d) { unsigned l = lv(); P("  %-28s status %d err %u data %02X%02X SDA/SCL %u%u SR %08x\r\n", n, s, (unsigned)HAL_I2C_GetError(&hi), d[0], d[1], l >> 1, l & 1, (unsigned)DL_I2CC_getStatus(UC1)); }
static void rdy(uint16_t a) { uint8_t z[2] = {0}; st(a == 0x40 ? "ready 0x40" : a == 0x44 ? "ready 0x44" : "ready 0x3C", HAL_I2C_IsDeviceReady(&hi, a << 1, 1, 50), z); }
static void mem(uint16_t a, uint8_t r) { uint8_t d[2] = {0}; char n[30]; snprintf(n, sizeof n, "mem_read %02X:%02X", a, r); int s = HAL_I2C_Mem_Read(&hi, a << 1, r, 1, d, 2, 100); st(n, s, d); }
static void two(uint16_t a, uint8_t r) { uint8_t d[2] = {0}; char n[30]; int s = HAL_I2C_Master_Transmit(&hi, a << 1, &r, 1, 100); snprintf(n, sizeof n, "tx(STOP) %02X:%02X", a, r); st(n, s, d); s = HAL_I2C_Master_Receive(&hi, a << 1, d, 2, 100); st("  rx", s, d); }
static void opt(int on) { HAL_GPIO_WritePin(GPIOA, GPIO_PIN_15, on ? GPIO_PIN_SET : GPIO_PIN_RESET); }
int main(void) {
  SYSCFG_DL_init(); HAL_Init(); HAL_UART_Init(&hu); HAL_Delay(200);
  GPIO_InitTypeDef g = { GPIO_PIN_22, GPIO_MODE_OUTPUT_PP, GPIO_NOPULL, GPIO_SPEED_FREQ_LOW, 0 };
  HAL_GPIO_Init(GPIOB, &g); HAL_GPIO_WritePin(GPIOB, GPIO_PIN_22, GPIO_PIN_RESET);
  g.Pin = GPIO_PIN_15; HAL_GPIO_Init(GPIOA, &g); opt(1); HAL_Delay(300);
  P("\r\nDIAG start\r\n"); recover();
  P("A mem_read only, sensors up 300 ms\r\n"); mem(0x40, 0xFE); mem(0x44, 0x7E); mem(0x44, 0x7F); recover();
  P("B separate transmit and receive\r\n"); two(0x44, 0x7E); two(0x44, 0x7F); recover();
  P("C address-only ready 0x44, then mem_read\r\n"); rdy(0x44); mem(0x44, 0x7E); mem(0x44, 0x7E); recover();
  P("D ready 0x40, 0x44, 0x3C, then HDC and OPT reads (self-test order)\r\n"); rdy(0x40); rdy(0x44); rdy(0x3C); mem(0x40, 0xFC); mem(0x40, 0xFE); mem(0x44, 0x7E); mem(0x44, 0x7F); recover();
  P("E ready 0x40 then HDC read\r\n"); rdy(0x40); mem(0x40, 0xFE); recover();
  static const int ms[] = { 5, 20, 50, 200 };
  for (int i = 0; i < 4; i++) { P("F power cycle, wait %d ms, mem_read only\r\n", ms[i]); opt(0); HAL_Delay(200); opt(1); HAL_Delay(ms[i]); mem(0x44, 0x7E); mem(0x44, 0x7F); recover(); }
  P("DIAG done\r\n"); for (;;) { }
}
