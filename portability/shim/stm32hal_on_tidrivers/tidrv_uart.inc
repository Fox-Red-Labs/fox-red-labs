/* UART on TI Drivers UART2, always opened in callback mode.
 * Blocking, interrupt and DMA forms of ST's calls all start one UART2 transfer; the blocking forms wait for its callback with ST's timeout,
 * the _IT and _DMA forms return at once and the callback runs HAL_UART_TxCpltCallback or HAL_UART_RxCpltCallback from the driver's interrupt.
 * (The UART2 driver moves the data with its DMA channel on its own: _DMA is _IT here, and says so in README.md.)
 * The receiver is on only while a receive call is pending (an enabled UART2 receiver holds the Power driver's standby constraint, so the chip would never sleep);
 * bytes that arrive with no receive pending are lost, as ST's overrun does. -DFR_UART_KEEP_RX keeps it on.
 * ST's USART1, USART2 and LPUART1 are TI Drivers UART2 instance 0, the XDS110 backchannel; USART3 and up are instance 1 and 2 when SysConfig has them. */

#define UARTS 3
static const uint8_t ti_uart_idx[] = { FR_TI_UART2_LIST };
static UART_HandleTypeDef *g_uart_h[UARTS];
static UART2_Handle g_uart2[UARTS];
static volatile uint8_t uart_txdone[UARTS], uart_rxdone[UARTS], uart_txbusy[UARTS], uart_rxbusy[UARTS];
static volatile int_fast16_t uart_txst[UARTS], uart_rxst[UARTS];      /* the driver status of the last finished transfer: a blocking call returns HAL_ERROR unless it is success */
/* A wait in a context that cannot sleep (an interrupt, the timer task) is capped: HAL_MAX_DELAY there would spin for ever if the completion needs that task. */
static uint32_t uart_cap(uint32_t timeout) { return timeout == HAL_MAX_DELAY && !can_sleep() ? 2000u : timeout; }

/* Console output from a context that may not wait (an interrupt, or the FreeRTOS timer task that runs time-base callbacks): copy into a ring and let the UART2 write
   callback drain it. A blocking transmit from the timer task never completed (the driver's completion needs that task), so printf in an ST timer callback hung. */
static char con_ring[512]; static volatile uint16_t con_h, con_t; static volatile uint8_t con_busy; static char con_chunk[64];
static void con_kick(void) {
  uintptr_t k = HwiP_disable();
  if (!con_busy && !uart_txbusy[0] && g_uart2[0] && con_h != con_t) {
    unsigned n = 0; while (con_h != con_t && n < sizeof con_chunk) { con_chunk[n++] = con_ring[con_t]; con_t = (uint16_t)((con_t + 1u) % sizeof con_ring); }
    con_busy = 1; size_t w = 0;
    if (UART2_write(g_uart2[0], con_chunk, n, &w) != UART2_STATUS_SUCCESS) con_busy = 0;
  }
  HwiP_restore(k);
}
static void con_push(const char *p, unsigned n) {
  uintptr_t k = HwiP_disable();                      /* the ring's head moves only inside a critical section, as its tail does in con_kick */
  for (unsigned i = 0; i < n; i++) { uint16_t nh = (uint16_t)((con_h + 1u) % sizeof con_ring); if (nh == con_t) break; con_ring[con_h] = p[i]; con_h = nh; }      /* a full ring drops the rest */
  HwiP_restore(k);
  con_kick();
}
static int uart_slot(const UART_HandleTypeDef *h) {
  unsigned n = h->Instance ? h->Instance->n : 1u;
  unsigned s = n <= 2u ? 0u : n - 2u;
  return s < FR_N_UART2 && s < UARTS ? (int)s : -1;
}
static void uart_wcb(UART2_Handle u, void *buf, size_t n, void *arg, int_fast16_t st) {
  (void)u; (void)buf; (void)n;
  int s = (int)(uintptr_t)arg; UART_HandleTypeDef *h = g_uart_h[s];
  if (s == 0 && con_busy) { con_busy = 0; con_kick(); return; }
  uart_txst[s] = st; uart_txbusy[s] = 0; uart_txdone[s] = 1;
  if (s == 0) con_kick();                                              /* console text queued while this transfer ran */
  if (!h) return;
  h->TxXferCount = 0; h->gState = HAL_UART_STATE_READY;
  if (st != UART2_STATUS_SUCCESS) { h->ErrorCode |= 1u; HAL_UART_ErrorCallback(h); }
  else if (h->fr_dma_tx != 2u) HAL_UART_TxCpltCallback(h);       /* fr_dma_tx 2: a blocking call is waiting, no callback */
}
static void uart_rx_off(int s) {
#ifndef FR_UART_KEEP_RX
  if (g_uart2[s] && !uart_rxbusy[s]) UART2_rxDisable(g_uart2[s]);
#else
  (void)s;
#endif
}
static void uart_rcb(UART2_Handle u, void *buf, size_t n, void *arg, int_fast16_t st) {
  (void)u; (void)buf;
  int s = (int)(uintptr_t)arg; UART_HandleTypeDef *h = g_uart_h[s];
  uart_rxst[s] = st; uart_rxbusy[s] = 0; uart_rxdone[s] = 1;
  if (!h) return;
  h->RxXferCount = (uint16_t)(h->RxXferSize - n); h->RxState = HAL_UART_STATE_READY;
  if (st != UART2_STATUS_SUCCESS && st != UART2_STATUS_ECANCELLED) { h->ErrorCode |= 2u; HAL_UART_ErrorCallback(h); }
  else if (st == UART2_STATUS_SUCCESS && h->fr_dma_rx != 2u) HAL_UART_RxCpltCallback(h);
  uart_rx_off(s);
}
__weak void HAL_UART_MspInit(UART_HandleTypeDef *h) { (void)h; }
__weak void HAL_UART_MspDeInit(UART_HandleTypeDef *h) { (void)h; }
__weak void HAL_UART_TxCpltCallback(UART_HandleTypeDef *h) { (void)h; }
__weak void HAL_UART_RxCpltCallback(UART_HandleTypeDef *h) { (void)h; }
__weak void HAL_UART_ErrorCallback(UART_HandleTypeDef *h) { (void)h; }
__weak void HAL_UART_TxHalfCpltCallback(UART_HandleTypeDef *h) { (void)h; }
__weak void HAL_UART_RxHalfCpltCallback(UART_HandleTypeDef *h) { (void)h; }
__weak void HAL_UART_AbortCpltCallback(UART_HandleTypeDef *h) { (void)h; }
__weak void HAL_UART_AbortTransmitCpltCallback(UART_HandleTypeDef *h) { (void)h; }
__weak void HAL_UART_AbortReceiveCpltCallback(UART_HandleTypeDef *h) { (void)h; }
__weak void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *h, uint16_t n) { (void)h; (void)n; }

HAL_StatusTypeDef HAL_UART_Init(UART_HandleTypeDef *h) {
  int s = uart_slot(h); if (s < 0) return HAL_ERROR;
  if (h->gState == 0u || h->gState == HAL_UART_STATE_READY) { if (!g_uart2[s]) HAL_UART_MspInit(h); }
  if (g_uart2[s]) { UART2_close(g_uart2[s]); g_uart2[s] = NULL; }
  uart_txbusy[s] = uart_rxbusy[s] = 0; if (s == 0) con_busy = 0;       /* closing cancelled any transfer: its busy flag must not outlive it */
  UART2_Params p; UART2_Params_init(&p);
  p.readMode = UART2_Mode_CALLBACK; p.writeMode = UART2_Mode_CALLBACK; p.readCallback = uart_rcb; p.writeCallback = uart_wcb;
  p.userArg = (void *)(uintptr_t)s; p.readReturnMode = UART2_ReadReturnMode_FULL;
  p.baudRate = h->Init.BaudRate ? h->Init.BaudRate : 115200u;
  p.dataLength = h->Init.WordLength == UART_WORDLENGTH_7B ? UART2_DataLen_7 : UART2_DataLen_8;
  p.stopBits = h->Init.StopBits == UART_STOPBITS_2 ? UART2_StopBits_2 : UART2_StopBits_1;
  p.parityType = h->Init.Parity == UART_PARITY_ODD ? UART2_Parity_ODD : h->Init.Parity == UART_PARITY_EVEN ? UART2_Parity_EVEN : UART2_Parity_NONE;
  g_uart2[s] = UART2_open(ti_uart_idx[s], &p);
  if (!g_uart2[s]) return HAL_ERROR;
  g_uart_h[s] = h; h->ErrorCode = 0; h->gState = HAL_UART_STATE_READY; h->RxState = HAL_UART_STATE_READY;
  return HAL_OK;
}
/* Closes the UART2 instance of this handle (the shared HAL_UART_DeInit only aborts): an open UART2 may hold the Power driver's standby constraint. */
void fr_uart_close(UART_HandleTypeDef *h) { int s = uart_slot(h); if (s >= 0 && g_uart2[s]) { UART2_close(g_uart2[s]); g_uart2[s] = NULL; h->gState = 0; uart_txbusy[s] = uart_rxbusy[s] = 0; if (s == 0) con_busy = 0; } }
/* ST's HAL_UART_DeInit: abort, MspDeInit, and the UART2 instance is closed (the shared one in stm32_hal_extra.c only aborts and is renamed by tidrv_shared_extra.c). */
HAL_StatusTypeDef HAL_UART_DeInit(UART_HandleTypeDef *h) {
  int s = uart_slot(h); if (s < 0) return HAL_ERROR;
  if (g_uart2[s]) HAL_UART_Abort(h);
  fr_uart_close(h); g_uart_h[s] = NULL; h->RxState = 0; HAL_UART_MspDeInit(h); return HAL_OK;
}
static int uart_wait(volatile uint8_t *flag, uint32_t t0, uint32_t timeout) {
  while (!*flag) {
    if (timeout != HAL_MAX_DELAY && (uint32_t)(HAL_GetTick() - t0) > timeout) return 0;
    fr_yield();
  }
  return 1;
}
static HAL_StatusTypeDef uart_tx(UART_HandleTypeDef *h, const uint8_t *d, uint16_t n, int blocking, uint32_t timeout) {
  int s = uart_slot(h); if (s < 0 || !g_uart2[s]) return HAL_ERROR;
  if (!n || !d) return HAL_ERROR;
  if (!fr_claim(&uart_txbusy[s])) return HAL_BUSY;                    /* one transmit at a time, taken atomically: two tasks cannot both pass */
  timeout = uart_cap(timeout);
  uint32_t t0 = HAL_GetTick();
  while (s == 0 && con_busy) {                                         /* a console chunk is on the wire: wait for it, but only as long as the caller allows */
    if (timeout != HAL_MAX_DELAY && (uint32_t)(HAL_GetTick() - t0) > timeout) { uart_txbusy[s] = 0; return HAL_TIMEOUT; }
    fr_yield();
  }
  h->pTxBuffPtr = d; h->TxXferSize = n; h->TxXferCount = n; h->gState = HAL_UART_STATE_BUSY_TX; h->fr_dma_tx = blocking ? 2u : 0u;
  uart_txdone[s] = 0; uart_txst[s] = UART2_STATUS_SUCCESS;
  size_t w = 0;
  int_fast16_t r = UART2_write(g_uart2[s], d, n, &w);
  if (r != UART2_STATUS_SUCCESS) { uart_txbusy[s] = 0; h->gState = HAL_UART_STATE_READY; return HAL_ERROR; }
  if (!blocking) return HAL_OK;
  if (!uart_wait(&uart_txdone[s], t0, timeout)) { UART2_writeCancel(g_uart2[s]); uart_txbusy[s] = 0; h->gState = HAL_UART_STATE_READY; h->fr_dma_tx = 0; return HAL_TIMEOUT; }
  h->fr_dma_tx = 0; return uart_txst[s] == UART2_STATUS_SUCCESS ? HAL_OK : HAL_ERROR;
}
static HAL_StatusTypeDef uart_rx(UART_HandleTypeDef *h, uint8_t *d, uint16_t n, int blocking, uint32_t timeout) {
  int s = uart_slot(h); if (s < 0 || !g_uart2[s]) return HAL_ERROR;
  if (!n || !d) return HAL_ERROR;
  if (!fr_claim(&uart_rxbusy[s])) return HAL_BUSY;
  timeout = uart_cap(timeout);
  uint32_t t0 = HAL_GetTick();
  h->pRxBuffPtr = d; h->RxXferSize = n; h->RxXferCount = 0; h->RxState = HAL_UART_STATE_BUSY_RX; h->fr_dma_rx = blocking ? 2u : 0u;
  uart_rxdone[s] = 0; uart_rxst[s] = UART2_STATUS_SUCCESS;
  size_t r0 = 0;
  UART2_rxEnable(g_uart2[s]);
  int_fast16_t r = UART2_read(g_uart2[s], d, n, &r0);
  if (r != UART2_STATUS_SUCCESS) { uart_rxbusy[s] = 0; uart_rx_off(s); h->RxState = HAL_UART_STATE_READY; return HAL_ERROR; }
  if (!blocking) return HAL_OK;
  if (!uart_wait(&uart_rxdone[s], t0, timeout)) { UART2_readCancel(g_uart2[s]); uart_rxbusy[s] = 0; uart_rx_off(s); h->RxState = HAL_UART_STATE_READY; h->fr_dma_rx = 0; return HAL_TIMEOUT; }
  h->fr_dma_rx = 0; uart_rx_off(s); return uart_rxst[s] == UART2_STATUS_SUCCESS ? HAL_OK : HAL_ERROR;
}
HAL_StatusTypeDef HAL_UART_Transmit(UART_HandleTypeDef *h, const uint8_t *d, uint16_t n, uint32_t timeout) { return uart_tx(h, d, n, 1, timeout); }
HAL_StatusTypeDef HAL_UART_Receive(UART_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t timeout) { return uart_rx(h, d, n, 1, timeout); }
HAL_StatusTypeDef HAL_UART_Transmit_IT(UART_HandleTypeDef *h, const uint8_t *d, uint16_t n) { return uart_tx(h, d, n, 0, 0); }
HAL_StatusTypeDef HAL_UART_Receive_IT(UART_HandleTypeDef *h, uint8_t *d, uint16_t n) { return uart_rx(h, d, n, 0, 0); }
HAL_StatusTypeDef HAL_UART_Transmit_DMA(UART_HandleTypeDef *h, const uint8_t *d, uint16_t n) { return uart_tx(h, d, n, 0, 0); }
HAL_StatusTypeDef HAL_UART_Receive_DMA(UART_HandleTypeDef *h, uint8_t *d, uint16_t n) { return uart_rx(h, d, n, 0, 0); }
HAL_StatusTypeDef HAL_UART_Abort(UART_HandleTypeDef *h) {
  int s = uart_slot(h); if (s < 0 || !g_uart2[s]) return HAL_ERROR;
  UART2_writeCancel(g_uart2[s]); UART2_readCancel(g_uart2[s]);
  uart_txbusy[s] = uart_rxbusy[s] = 0; uart_rx_off(s); h->gState = HAL_UART_STATE_READY; h->RxState = HAL_UART_STATE_READY; return HAL_OK;
}

/* ---- printf: TI's C library reaches the console through fputc and fputs. ST code retargets with __io_putchar or fputc; both end here.
   A program's own fputc wins (weak). With no retarget, the console is the first open UART. ---- */
#include <stdio.h>
extern int __io_putchar(int ch) __attribute__((weak));
static void console_put(const char *p, unsigned n) {
  if (!can_sleep()) { con_push(p, n); return; }
  if (__io_putchar) { for (unsigned i = 0; i < n; i++) __io_putchar((unsigned char)p[i]); }
  else if (g_uart_h[0]) HAL_UART_Transmit(g_uart_h[0], (const uint8_t *)p, (uint16_t)n, 1000);
}
/* printf, puts and putchar write through the C library's stream and its write(): send fd 1 and 2 to the console, and make stdout unbuffered so no heap is needed (the FreeRTOS heap is not the C library's). */
__weak int write(int fd, const char *buf, unsigned n) { if (fd == 1 || fd == 2) console_put(buf, n); return (int)n; }
void fr_stdio_init(void) { setvbuf(stdout, NULL, _IONBF, 0); }
__weak int fputc(int c, FILE *f) { (void)f; char ch = (char)c; console_put(&ch, 1); return c; }
__weak int fputs(const char *s, FILE *f) { (void)f; console_put(s, (unsigned)strlen(s)); return 0; }

#ifdef FR_TRACE_GPIO
/* -DFR_TRACE_GPIO: every HAL_GPIO_WritePin and HAL_GPIO_TogglePin prints a line with the pin's level read back from the pad and the tick, on the console UART. */
void fr_gtrace(const char *op, GPIO_TypeDef *port, uint32_t pin) {
  static UART_HandleTypeDef th = { .Instance = USART2, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
  if (!g_uart2[0]) HAL_UART_Init(&th);
  unsigned b = (unsigned)__builtin_ctz(pin); char s[64];
  int n = snprintf(s, sizeof s, "%s P%c%u read=%d t=%lu\r\n", op, 'A' + (int)(port ? port->n : 0), b, (int)HAL_GPIO_ReadPin(port, pin), (unsigned long)HAL_GetTick());
  console_put(s, (unsigned)n);
}
#endif
