/* I2C on TI Drivers I2C, controller mode: ST's I2C1 to I2C4 are TI Drivers instance 0 (SDA and SCL as SysConfig set them).
 * Transfers are blocking inside the driver and use I2C_transferTimeout with ST's timeout in ClockP ticks (HAL_MAX_DELAY waits for ever, as ST's does; a call
 * with timeout 0 gets one tick). The _IT and _DMA forms are not asynchronous here: they run to completion in the call (bounded at 1 s) and then call the callback. A transfer to an address nobody acknowledges returns HAL_ERROR with HAL_I2C_ERROR_AF (4) in ErrorCode, as ST's does. */
static I2C_Handle g_i2c[1];
static const uint8_t ti_i2c_idx[] = { FR_TI_I2C_LIST };
__weak void HAL_I2C_MspInit(I2C_HandleTypeDef *h) { (void)h; }
__weak void HAL_I2C_MspDeInit(I2C_HandleTypeDef *h) { (void)h; }
__weak void HAL_I2C_MasterTxCpltCallback(I2C_HandleTypeDef *h) { (void)h; }
__weak void HAL_I2C_MasterRxCpltCallback(I2C_HandleTypeDef *h) { (void)h; }
__weak void HAL_I2C_MemTxCpltCallback(I2C_HandleTypeDef *h) { (void)h; }
__weak void HAL_I2C_MemRxCpltCallback(I2C_HandleTypeDef *h) { (void)h; }
__weak void HAL_I2C_ErrorCallback(I2C_HandleTypeDef *h) { (void)h; }
void HAL_I2C_EV_IRQHandler(I2C_HandleTypeDef *h) { (void)h; }
void HAL_I2C_ER_IRQHandler(I2C_HandleTypeDef *h) { (void)h; }
HAL_StatusTypeDef HAL_I2C_Init(I2C_HandleTypeDef *h) {
  if (!FR_N_I2C) return HAL_ERROR;
  HAL_I2C_MspInit(h); I2C_init();
  if (g_i2c[0]) { I2C_close(g_i2c[0]); g_i2c[0] = NULL; }
  I2C_Params p; I2C_Params_init(&p);
  p.transferMode = I2C_MODE_BLOCKING;
  uint32_t hz = h->Init.ClockSpeed;                                          /* F4 style; G0's Timing register value is not a speed: 400 kHz then */
  p.bitRate = hz == 0 || hz > 1000000u ? I2C_400kHz : hz > 400000u ? I2C_1000kHz : hz > 100000u ? I2C_400kHz : I2C_100kHz;
  g_i2c[0] = I2C_open(ti_i2c_idx[0], &p);
  if (!g_i2c[0]) return HAL_ERROR;
  h->State = HAL_I2C_STATE_READY; h->ErrorCode = 0; return HAL_OK;
}
HAL_StatusTypeDef HAL_I2C_DeInit(I2C_HandleTypeDef *h) { if (g_i2c[0]) { I2C_close(g_i2c[0]); g_i2c[0] = NULL; } h->State = 0; HAL_I2C_MspDeInit(h); return HAL_OK; }
static uint32_t i2c_ticks(uint32_t ms) { uint64_t t = ((uint64_t)ms * 1000u + ClockP_getSystemTickPeriod() - 1u) / ClockP_getSystemTickPeriod(); return t ? (t > 0xFFFFFFFEu ? 0xFFFFFFFEu : (uint32_t)t) : 1u; }
static HAL_StatusTypeDef i2c_run(I2C_HandleTypeDef *h, uint16_t a8, const uint8_t *w, size_t nw, uint8_t *r, size_t nr, uint32_t to) {
  if (!nw && !nr) return HAL_ERROR;                                   /* the driver forbids a transaction with neither a write nor a read */
  if (!g_i2c[0]) return HAL_ERROR;
  I2C_Transaction t; memset(&t, 0, sizeof t);
  t.targetAddress = (uint16_t)(a8 >> 1); t.writeBuf = (void *)w; t.writeCount = nw; t.readBuf = r; t.readCount = nr;
  h->State = HAL_I2C_STATE_BUSY; h->ErrorCode = 0;
  /* I2C_transfer returns bool (true is success); I2C_transferTimeout returns a status (I2C_STATUS_SUCCESS is 0, every error nonzero). Treating it as bool made a NACK look like success (self-test T9, i2c-timeout-status-bug logs). */
  bool ok = to == HAL_MAX_DELAY ? I2C_transfer(g_i2c[0], &t) : I2C_transferTimeout(g_i2c[0], &t, i2c_ticks(to)) == I2C_STATUS_SUCCESS;
  h->State = HAL_I2C_STATE_READY;
  if (ok) return HAL_OK;
  h->ErrorCode = t.status == I2C_STATUS_ADDR_NACK ? 4u : t.status == I2C_STATUS_TIMEOUT ? HAL_I2C_ERROR_TIMEOUT : 1u;
  return HAL_ERROR;
}
HAL_StatusTypeDef HAL_I2C_Master_Transmit(I2C_HandleTypeDef *h, uint16_t a, uint8_t *d, uint16_t n, uint32_t to) { return i2c_run(h, a, d, n, NULL, 0, to); }
HAL_StatusTypeDef HAL_I2C_Master_Receive(I2C_HandleTypeDef *h, uint16_t a, uint8_t *d, uint16_t n, uint32_t to) { return i2c_run(h, a, NULL, 0, d, n, to); }
static uint16_t mem_addr(uint8_t *b, uint16_t mem, uint16_t sz) { if (sz == I2C_MEMADD_SIZE_16BIT) { b[0] = (uint8_t)(mem >> 8); b[1] = (uint8_t)mem; return 2; } b[0] = (uint8_t)mem; return 1; }
HAL_StatusTypeDef HAL_I2C_Mem_Write(I2C_HandleTypeDef *h, uint16_t a, uint16_t mem, uint16_t sz, uint8_t *d, uint16_t n, uint32_t to) {
  uint8_t buf[2 + 256];                                               /* per call: another task's write cannot overwrite it while the transfer runs */
  if (n > 256u || (n && !d)) return HAL_ERROR;
  uint16_t k = mem_addr(buf, mem, sz); if (n) memcpy(buf + k, d, n);
  return i2c_run(h, a, buf, (size_t)k + n, NULL, 0, to);
}
HAL_StatusTypeDef HAL_I2C_Mem_Read(I2C_HandleTypeDef *h, uint16_t a, uint16_t mem, uint16_t sz, uint8_t *d, uint16_t n, uint32_t to) {
  uint8_t buf[2]; uint16_t k = mem_addr(buf, mem, sz);
  return i2c_run(h, a, buf, k, d, n, to);
}
/* The driver has no address-only probe (a transaction with no write and no read is refused), so a device is probed with a one byte read, as i2cdetect does.
 * A device whose read position moves on a read (a FIFO, a register pointer) sees one read. */
HAL_StatusTypeDef HAL_I2C_IsDeviceReady(I2C_HandleTypeDef *h, uint16_t a, uint32_t trials, uint32_t to) {
  uint8_t z = 0; if (!trials) return HAL_ERROR;
  for (uint32_t i = 0; i < trials; i++) if (i2c_run(h, a, NULL, 0, &z, 1, to) == HAL_OK) return HAL_OK;
  return HAL_ERROR;
}
/* the _IT and _DMA forms finish inside the call, bounded at 1 s */
#define I2C_IT_FORM(name, call, cb) HAL_StatusTypeDef name { HAL_StatusTypeDef s = call; if (s == HAL_OK) cb(h); else HAL_I2C_ErrorCallback(h); return s; }
I2C_IT_FORM(HAL_I2C_Master_Transmit_IT(I2C_HandleTypeDef *h, uint16_t a, uint8_t *d, uint16_t n), HAL_I2C_Master_Transmit(h, a, d, n, 1000u), HAL_I2C_MasterTxCpltCallback)
I2C_IT_FORM(HAL_I2C_Master_Receive_IT(I2C_HandleTypeDef *h, uint16_t a, uint8_t *d, uint16_t n), HAL_I2C_Master_Receive(h, a, d, n, 1000u), HAL_I2C_MasterRxCpltCallback)
I2C_IT_FORM(HAL_I2C_Master_Transmit_DMA(I2C_HandleTypeDef *h, uint16_t a, uint8_t *d, uint16_t n), HAL_I2C_Master_Transmit(h, a, d, n, 1000u), HAL_I2C_MasterTxCpltCallback)
I2C_IT_FORM(HAL_I2C_Master_Receive_DMA(I2C_HandleTypeDef *h, uint16_t a, uint8_t *d, uint16_t n), HAL_I2C_Master_Receive(h, a, d, n, 1000u), HAL_I2C_MasterRxCpltCallback)
I2C_IT_FORM(HAL_I2C_Mem_Write_IT(I2C_HandleTypeDef *h, uint16_t a, uint16_t m, uint16_t z, uint8_t *d, uint16_t n), HAL_I2C_Mem_Write(h, a, m, z, d, n, 1000u), HAL_I2C_MemTxCpltCallback)
I2C_IT_FORM(HAL_I2C_Mem_Read_IT(I2C_HandleTypeDef *h, uint16_t a, uint16_t m, uint16_t z, uint8_t *d, uint16_t n), HAL_I2C_Mem_Read(h, a, m, z, d, n, 1000u), HAL_I2C_MemRxCpltCallback)
I2C_IT_FORM(HAL_I2C_Mem_Write_DMA(I2C_HandleTypeDef *h, uint16_t a, uint16_t m, uint16_t z, uint8_t *d, uint16_t n), HAL_I2C_Mem_Write(h, a, m, z, d, n, 1000u), HAL_I2C_MemTxCpltCallback)
I2C_IT_FORM(HAL_I2C_Mem_Read_DMA(I2C_HandleTypeDef *h, uint16_t a, uint16_t m, uint16_t z, uint8_t *d, uint16_t n), HAL_I2C_Mem_Read(h, a, m, z, d, n, 1000u), HAL_I2C_MemRxCpltCallback)
