/* SPI on TI Drivers SPI (SPILPF3DMA): ST's SPI1 to SPI4 are TI Drivers instance 0 (the LaunchPad kit's BoosterPack SPI pins).
 * Always opened in callback mode: the blocking forms wait for the driver's callback, the _IT and _DMA forms return at once (the driver moves the
 * data with DMA either way) and the callback runs from its interrupt. Bit rate is the core clock over ST's prescaler, limited to 1 kHz..12 MHz.
 * -DFR_SPI_INTERNAL_LOOPBACK sets the SPI block's loopback bit (SPI.CTL1.LBM) so a transfer needs no wire. */
#ifdef FR_SPI_INTERNAL_LOOPBACK
extern const SPI_Config SPI_config[];
#include <ti/drivers/spi/SPILPF3DMA.h>
#include DeviceFamily_constructPath(inc/hw_spi.h)
#include DeviceFamily_constructPath(inc/hw_types.h)
#endif
static SPI_Handle g_spi[1];
static SPI_HandleTypeDef *g_spi_h[1];
static volatile uint8_t spi_done, spi_busy;
static volatile int spi_failed;
static SPI_Transaction spi_tr;
__weak void HAL_SPI_MspInit(SPI_HandleTypeDef *h) { (void)h; }
__weak void HAL_SPI_MspDeInit(SPI_HandleTypeDef *h) { (void)h; }
__weak void HAL_SPI_TxCpltCallback(SPI_HandleTypeDef *h) { (void)h; }
__weak void HAL_SPI_RxCpltCallback(SPI_HandleTypeDef *h) { (void)h; }
__weak void HAL_SPI_TxRxCpltCallback(SPI_HandleTypeDef *h) { (void)h; }
__weak void HAL_SPI_TxHalfCpltCallback(SPI_HandleTypeDef *h) { (void)h; }
__weak void HAL_SPI_ErrorCallback(SPI_HandleTypeDef *h) { (void)h; }
void HAL_SPI_IRQHandler(SPI_HandleTypeDef *h) { (void)h; }
static const uint8_t ti_spi_idx[] = { FR_TI_SPI_LIST };
static void spi_cb(SPI_Handle sh, SPI_Transaction *t) {
  (void)sh; SPI_HandleTypeDef *h = g_spi_h[0];
  spi_failed = t->status != SPI_TRANSFER_COMPLETED; spi_busy = 0; spi_done = 1;
  if (!h) return;
  h->State = HAL_SPI_STATE_READY; h->TxXferCount = h->RxXferCount = 0;
  if (h->ErrorCode == 0xFFu) return;                                  /* a blocking call is waiting: no callback */
  if (spi_failed) { h->ErrorCode = 1u; HAL_SPI_ErrorCallback(h); }
  else if (h->pTxBuffPtr && h->pRxBuffPtr) HAL_SPI_TxRxCpltCallback(h);
  else if (h->pRxBuffPtr) HAL_SPI_RxCpltCallback(h);
  else HAL_SPI_TxCpltCallback(h);
}
HAL_StatusTypeDef HAL_SPI_Init(SPI_HandleTypeDef *h) {
  if (!FR_N_SPI) return HAL_ERROR;
  HAL_SPI_MspInit(h); SPI_init();
  if (g_spi[0]) { SPI_close(g_spi[0]); g_spi[0] = NULL; }
  spi_busy = 0;                                                        /* closing cancelled any transfer: its busy flag must not outlive it */
  SPI_Params p; SPI_Params_init(&p);
  p.transferMode = SPI_MODE_CALLBACK; p.transferCallbackFxn = spi_cb;
  p.mode = h->Init.Mode == SPI_MODE_MASTER ? SPI_CONTROLLER : SPI_PERIPHERAL;
  uint32_t div = h->Init.BaudRatePrescaler ? h->Init.BaudRatePrescaler : 8u, br = FR_CPUCLK_HZ / div;
  p.bitRate = br > 12000000u ? 12000000u : br < 1000u ? 1000u : br;
  p.dataSize = h->Init.DataSize == SPI_DATASIZE_16BIT ? 16u : 8u;
  p.frameFormat = (h->Init.CLKPolarity ? 2u : 0u) + (h->Init.CLKPhase ? 1u : 0u);
  g_spi[0] = SPI_open(ti_spi_idx[0], &p);
  if (!g_spi[0]) return HAL_ERROR;
#ifdef FR_SPI_INTERNAL_LOOPBACK
  HWREG(((SPILPF3DMA_HWAttrs const *)SPI_config[ti_spi_idx[0]].hwAttrs)->baseAddr + SPI_O_CTL1) |= SPI_CTL1_LBM;
#endif
  g_spi_h[0] = h; h->State = HAL_SPI_STATE_READY; h->ErrorCode = 0; return HAL_OK;
}
HAL_StatusTypeDef HAL_SPI_DeInit(SPI_HandleTypeDef *h) { if (g_spi[0]) { SPI_close(g_spi[0]); g_spi[0] = NULL; } spi_busy = 0; g_spi_h[0] = NULL; h->State = 0; HAL_SPI_MspDeInit(h); return HAL_OK; }
static HAL_StatusTypeDef spi_xfer(SPI_HandleTypeDef *h, uint8_t *tx, uint8_t *rx, uint16_t n, int blocking, uint32_t timeout) {
  if (!g_spi[0]) return HAL_ERROR;
  if (!n || (!tx && !rx)) return HAL_ERROR;
  if (!fr_claim(&spi_busy)) return HAL_BUSY;                          /* taken atomically: the one transaction record spi_tr is not shared by two tasks */
  uint32_t t0 = HAL_GetTick();
  size_t cnt = h->Init.DataSize == SPI_DATASIZE_16BIT ? (size_t)n / 2u : (size_t)n;     /* ST counts frames for 16 bit, bytes here */
  if (h->Init.DataSize != SPI_DATASIZE_16BIT) cnt = n;
  h->pTxBuffPtr = tx; h->pRxBuffPtr = rx; h->TxXferSize = h->RxXferSize = n; h->TxXferCount = h->RxXferCount = n; h->State = HAL_SPI_STATE_BUSY;
  h->ErrorCode = blocking ? 0xFFu : 0u;
  spi_tr.count = n; spi_tr.txBuf = tx; spi_tr.rxBuf = rx; spi_tr.arg = h;
  spi_done = 0; spi_failed = 0;
  if (!SPI_transfer(g_spi[0], &spi_tr)) { spi_busy = 0; h->State = HAL_SPI_STATE_READY; h->ErrorCode = 0; return HAL_ERROR; }
  if (!blocking) return HAL_OK;
  while (!spi_done) { if (timeout != HAL_MAX_DELAY && (uint32_t)(HAL_GetTick() - t0) > timeout) { SPI_transferCancel(g_spi[0]); spi_busy = 0; h->State = HAL_SPI_STATE_READY; h->ErrorCode = 0; return HAL_TIMEOUT; } fr_yield(); }
  h->ErrorCode = 0; (void)cnt;
  return spi_failed ? HAL_ERROR : HAL_OK;
}
HAL_StatusTypeDef HAL_SPI_Transmit(SPI_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t to) { return spi_xfer(h, d, NULL, n, 1, to); }
HAL_StatusTypeDef HAL_SPI_Receive(SPI_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t to) { return spi_xfer(h, NULL, d, n, 1, to); }
HAL_StatusTypeDef HAL_SPI_TransmitReceive(SPI_HandleTypeDef *h, uint8_t *tx, uint8_t *rx, uint16_t n, uint32_t to) { return spi_xfer(h, tx, rx, n, 1, to); }
HAL_StatusTypeDef HAL_SPI_Transmit_IT(SPI_HandleTypeDef *h, uint8_t *d, uint16_t n) { return spi_xfer(h, d, NULL, n, 0, 0); }
HAL_StatusTypeDef HAL_SPI_Receive_IT(SPI_HandleTypeDef *h, uint8_t *d, uint16_t n) { return spi_xfer(h, NULL, d, n, 0, 0); }
HAL_StatusTypeDef HAL_SPI_TransmitReceive_IT(SPI_HandleTypeDef *h, uint8_t *tx, uint8_t *rx, uint16_t n) { return spi_xfer(h, tx, rx, n, 0, 0); }
HAL_StatusTypeDef HAL_SPI_Transmit_DMA(SPI_HandleTypeDef *h, uint8_t *d, uint16_t n) { return spi_xfer(h, d, NULL, n, 0, 0); }
HAL_StatusTypeDef HAL_SPI_Receive_DMA(SPI_HandleTypeDef *h, uint8_t *d, uint16_t n) { return spi_xfer(h, NULL, d, n, 0, 0); }
HAL_StatusTypeDef HAL_SPI_TransmitReceive_DMA(SPI_HandleTypeDef *h, uint8_t *tx, uint8_t *rx, uint16_t n) { return spi_xfer(h, tx, rx, n, 0, 0); }
HAL_StatusTypeDef HAL_SPI_Abort(SPI_HandleTypeDef *h) { if (g_spi[0]) SPI_transferCancel(g_spi[0]); spi_busy = 0; h->State = HAL_SPI_STATE_READY; return HAL_OK; }
HAL_StatusTypeDef HAL_SPI_DMAStop(SPI_HandleTypeDef *h) { return HAL_SPI_Abort(h); }
HAL_StatusTypeDef HAL_SPI_DMAPause(SPI_HandleTypeDef *h) { (void)h; return HAL_OK; }
HAL_StatusTypeDef HAL_SPI_DMAResume(SPI_HandleTypeDef *h) { (void)h; return HAL_OK; }
