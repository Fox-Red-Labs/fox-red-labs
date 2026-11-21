/* Probe 6: step through arming UART RX DMA after an interrupt run; read the DMA count after each step. */
#include <stdio.h>
#include "ti_msp_dl_config.h"
static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static char line[200];
static volatile uint32_t txd, rxd;
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *h) { txd++; (void)h; }
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *h) { rxd++; (void)h; }
static void out(const char *s) { HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }
int main(void) {
  SYSCFG_DL_init(); HAL_Init(); HAL_UART_Init(&huart);
  out("\r\nBOOT dmarx probe 6\r\n");
  uint8_t r[8], a[8] = "ABCDEFG";
  uint32_t s[8]; uint8_t b[8];
  DL_UART_Main_enableLoopbackMode(UART0);
  HAL_UART_Receive_IT(&huart, r, 8); HAL_UART_Transmit_IT(&huart, a, 8);
  uint32_t t = HAL_GetTick(); while (HAL_GetTick() - t < 50) { }
  memset(r, 0xAA, 8);
  uint32_t trig_ris = UART0->DMA_TRIG_RX.RIS, trig_im = UART0->DMA_TRIG_RX.IMASK, ris = UART0->CPU_INT.RIS;
  /* the steps of dma_start for channel 1 */
  DL_DMA_Config c = { .trigger = DMA_UART0_RX_TRIG, .triggerType = DL_DMA_TRIGGER_TYPE_EXTERNAL, .transferMode = DL_DMA_SINGLE_TRANSFER_MODE,
    .extendedMode = DL_DMA_NORMAL_MODE, .srcWidth = DL_DMA_WIDTH_BYTE, .destWidth = DL_DMA_WIDTH_BYTE, .srcIncrement = DL_DMA_ADDR_UNCHANGED, .destIncrement = DL_DMA_ADDR_INCREMENT };
  DL_DMA_initChannel(DMA, 1, &c);
  DL_DMA_setSrcAddr(DMA, 1, (uint32_t)&UART0->RXDATA); DL_DMA_setDestAddr(DMA, 1, (uint32_t)r); DL_DMA_setTransferSize(DMA, 1, 8);
  s[0] = DL_DMA_getTransferSize(DMA, 1); b[0] = r[0];
  DL_DMA_enableChannel(DMA, 1);
  s[1] = DL_DMA_getTransferSize(DMA, 1); b[1] = r[0];
  UART0->DMA_TRIG_RX.ICLR = 0xFFFFFFFFu;
  uint32_t trig_ris2 = UART0->DMA_TRIG_RX.RIS;
  DL_UART_Main_enableDMAReceiveEvent(UART0, DL_UART_DMA_INTERRUPT_RX);
  s[2] = DL_DMA_getTransferSize(DMA, 1); b[2] = r[0];
  uint32_t polls = 0; while (DL_DMA_getTransferSize(DMA, 1) == 8 && polls < 2000000) polls++;
  s[3] = DL_DMA_getTransferSize(DMA, 1); b[3] = r[0];
  uint32_t rxthr = (UART0->IFLS >> 4) & 7, ctl0 = UART0->CTL0;
  DL_UART_Main_disableLoopbackMode(UART0);
  snprintf(line, sizeof line, "polls_until_stray=%u before: trigRIS=%x trigIMASK=%x cpuRIS=%x IFLS.rx=%u | left after init+addr %u, after chan enable %u, after ICLR+evt %u, +5ms %u | trigRIS after ICLR %x | buf0 %02x\r\n",
    (unsigned)polls, (unsigned)trig_ris, (unsigned)trig_im, (unsigned)ris, (unsigned)rxthr, (unsigned)s[0], (unsigned)s[1], (unsigned)s[2], (unsigned)s[3], (unsigned)trig_ris2, b[3]); out(line);
  out("DONE\r\n"); for (;;) { }
}
