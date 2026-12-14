/* ADC on TI Drivers ADC, plus the Temperature driver.
 * ST channel n (ADC_CHANNEL_0 to 7) is the (n+1)th ADC instance of the SysConfig file (instance 0 is the internal battery channel, VDDS/3).
 * ADC_CHANNEL_VBAT is that battery channel, ADC_CHANNEL_TEMPSENSOR is the Temperature driver scaled to ST's F4 transfer function (0.76 V at 25 C,
 * 2.5 mV per degree, 3.3 V full scale), ADC_CHANNEL_VREFINT is 1.2 V in counts of VDDS (VDDS taken from the battery channel). Other channels return HAL_ERROR.
 * Conversions run in the calling context: Start_IT and Start_DMA finish their conversions before they return and then call the callbacks. */
#include <ti/drivers/Temperature.h>
static const uint8_t ti_adc_idx[] = { FR_TI_ADC_LIST };
static uint8_t adc_ch[3][8];
static uint32_t adc_last[3]; static uint8_t adc_bits[3] = { 12, 12, 12 };
/* The driver converts at 12 bits; a program that asked for 10 or 8 gets the value shifted down to that width, as ST's converter gives. 6 bits and anything else is refused. */
static unsigned adc_res_bits(uint32_t res) { return res == 0u || res == ADC_RESOLUTION_12B ? 12u : res == ADC_RESOLUTION_10B ? 10u : res == ADC_RESOLUTION_8B ? 8u : 0u; }
static int adc_slot(ADC_HandleTypeDef *h) { return (int)(h->Instance - fr_adc_inst) % 3; }
__weak void HAL_ADC_MspInit(ADC_HandleTypeDef *h) { (void)h; }
__weak void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *h) { (void)h; }
__weak void HAL_ADC_ConvHalfCpltCallback(ADC_HandleTypeDef *h) { (void)h; }
__weak void HAL_ADC_ErrorCallback(ADC_HandleTypeDef *h) { (void)h; }
void HAL_ADC_IRQHandler(ADC_HandleTypeDef *h) { (void)h; }
HAL_StatusTypeDef HAL_ADC_Init(ADC_HandleTypeDef *h) {
  unsigned bits = adc_res_bits(h->Init.Resolution); if (!bits) return HAL_ERROR;
  ADC_init(); Temperature_init(); adc_bits[adc_slot(h)] = (uint8_t)bits;
  HAL_ADC_MspInit(h); h->State = 1; h->ErrorCode = 0; h->fr_n = 0; h->fr_next = 0; return HAL_OK;
}
HAL_StatusTypeDef HAL_ADC_DeInit(ADC_HandleTypeDef *h) { h->State = 0; return HAL_OK; }
/* An open ADC handle holds the Power driver's "disallow standby" constraint, so every conversion opens, converts and closes. */
static int adc_conv(unsigned k, uint16_t *raw, uint32_t *uv) {
  if (k >= FR_N_ADC) return 0;
  ADC_Params p; ADC_Params_init(&p); ADC_Handle a = ADC_open(ti_adc_idx[k], &p); if (!a) return 0;
  int ok = ADC_convert(a, raw) == ADC_STATUS_SUCCESS; if (ok && uv) *uv = ADC_convertToMicroVolts(a, *raw);
  ADC_close(a); return ok;
}
HAL_StatusTypeDef HAL_ADC_ConfigChannel(ADC_HandleTypeDef *h, ADC_ChannelConfTypeDef *c) {
  int s = adc_slot(h);
  uint32_t ch = c->Channel, rank = c->Rank;
  if (!(ch <= 7u && (ch + 1u) < FR_N_ADC) && ch != ADC_CHANNEL_VBAT && ch != ADC_CHANNEL_TEMPSENSOR && ch != ADC_CHANNEL_VREFINT) return HAL_ERROR;
  if (rank == ADC_RANK_NONE) return HAL_OK;
  unsigned r = rank >= 1u && rank <= 8u ? rank - 1u : 0u;
  if (rank == ADC_RANK_CHANNEL_NUMBER) r = h->fr_n;
  if (r > 7u) return HAL_ERROR;
  adc_ch[s][r] = (uint8_t)ch; if (r + 1u > h->fr_n) h->fr_n = (uint8_t)(r + 1u);
  return HAL_OK;
}
static int adc_read(unsigned ch, uint32_t *out) {
  uint16_t raw = 0;
  if (ch <= 7u) { if (!adc_conv(ch + 1u, &raw, NULL)) return 0; *out = raw & 0xFFFu; return 1; }
  if (ch == ADC_CHANNEL_VBAT || ch == ADC_CHANNEL_VREFINT) {
    uint32_t uv = 0; if (!adc_conv(0, &raw, &uv)) return 0;
    if (ch == ADC_CHANNEL_VBAT) { *out = raw & 0xFFFu; return 1; }
    uint32_t vdds_uv = uv * 3u;                       /* VDDS = 3 * battery channel */
    *out = vdds_uv ? (uint32_t)((uint64_t)1200000u * 4095u / vdds_uv) : 0u; return 1;
  }
  if (ch == ADC_CHANNEL_TEMPSENSOR) {
    int32_t t_c = Temperature_getTemperature();
    int32_t uv = 760000 + (t_c - 25) * 2500;
    *out = (uint32_t)((int64_t)uv * 4095 / 3300000); return 1;
  }
  return 0;
}
HAL_StatusTypeDef HAL_ADC_Start(ADC_HandleTypeDef *h) { h->fr_next = 0; h->State = 2; return h->fr_n ? HAL_OK : HAL_ERROR; }
HAL_StatusTypeDef HAL_ADC_PollForConversion(ADC_HandleTypeDef *h, uint32_t timeout) {
  (void)timeout; int s = adc_slot(h);
  if (!h->fr_n) return HAL_ERROR;
  uint32_t v; if (!adc_read(adc_ch[s][h->fr_next], &v)) { h->ErrorCode = 1; return HAL_ERROR; }
  adc_last[s] = v >> (12u - adc_bits[s]); h->fr_next = (uint8_t)((h->fr_next + 1u) % h->fr_n);
  return HAL_OK;
}
uint32_t HAL_ADC_GetValue(ADC_HandleTypeDef *h) { return adc_last[adc_slot(h)]; }
HAL_StatusTypeDef HAL_ADC_Stop(ADC_HandleTypeDef *h) { h->State = 1; return HAL_OK; }
HAL_StatusTypeDef HAL_ADC_Start_IT(ADC_HandleTypeDef *h) {
  if (HAL_ADC_Start(h) != HAL_OK) return HAL_ERROR;
  if (HAL_ADC_PollForConversion(h, 0) != HAL_OK) { HAL_ADC_ErrorCallback(h); return HAL_ERROR; }
  HAL_ADC_ConvCpltCallback(h); return HAL_OK;
}
HAL_StatusTypeDef HAL_ADC_Stop_IT(ADC_HandleTypeDef *h) { return HAL_ADC_Stop(h); }
HAL_StatusTypeDef HAL_ADC_Start_DMA(ADC_HandleTypeDef *h, uint32_t *buf, uint32_t n) {
  if (HAL_ADC_Start(h) != HAL_OK || !n) return HAL_ERROR;
  for (uint32_t i = 0; i < n; i++) { if (HAL_ADC_PollForConversion(h, 0) != HAL_OK) { HAL_ADC_ErrorCallback(h); return HAL_ERROR; } buf[i] = adc_last[adc_slot(h)]; if (i + 1u == n / 2u) HAL_ADC_ConvHalfCpltCallback(h); }
  HAL_ADC_ConvCpltCallback(h); return HAL_OK;
}
HAL_StatusTypeDef HAL_ADC_Stop_DMA(ADC_HandleTypeDef *h) { return HAL_ADC_Stop(h); }
int fr_temp_c(void) { Temperature_init(); return (int)Temperature_getTemperature(); }
/* The battery monitor's temperature register as it is, before TI's correction (real = 1.0435 * raw - 6.72): quarter degrees C, so 70 is 17.5 C. fr_temp_c() is that value
   corrected; the two are one measurement, not two (the chip has no other temperature sensor). */
#include DeviceFamily_constructPath(inc/hw_pmud.h)
#include DeviceFamily_constructPath(inc/hw_types.h)
int fr_temp_raw_q(void) {
  Temperature_init();
  int32_t code = (int32_t)((HWREG(PMUD_BASE + PMUD_O_TEMP) & (PMUD_TEMP_INT_M | PMUD_TEMP_FRAC_M)) >> PMUD_TEMP_FRAC_S);
  if (code & (1 << (PMUD_TEMP_INT_W + PMUD_TEMP_FRAC_W - 1))) code |= ~((1 << (PMUD_TEMP_INT_W + PMUD_TEMP_FRAC_W)) - 1);
  return (int)code;
}
