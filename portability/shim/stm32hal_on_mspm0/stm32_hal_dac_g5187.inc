/* HAL_DAC_* on the LP-MSPM0G5187 (included by stm32_hal_extra.c under __MSPM0G5187__).
   The chip has no DAC12 block, but the comparator COMP0 carries an 8-bit DAC whose output can be connected to a pin: PA11, J4 pin 33 (SysConfig's device data,
   COMP0.DAC_OUT, mux mode 0; DriverLib's DL_COMP_enableDACOutputToPin, device macro COMP_SYS_DACOUT_EN). That is what ST's DAC calls drive here, in static
   mode from VDDA: 256 steps over 0 V to VDDA, so ST's 12-bit and 8-bit values are cut to 8 bits (a 12-bit value is divided by 16). The channel is ST's DAC channel 1;
   ST's output-buffer, sample-and-hold and trimming fields are accepted and ignored; a hardware trigger other than none is refused (HAL_ERROR); the DMA, wave
   and dual-channel forms stay as they were (HAL_ERROR). The comparator itself is left unused. */
#include "boards/mspm0g5187/fr_pincm.h"
#define FR_DAC_PINCM (FR_PINCM_A[11] - 1u)             /* PA11 */
static uint32_t dac_code;                              /* the 8-bit code last written */
__weak void HAL_DAC_MspInit(DAC_HandleTypeDef *h) { (void)h; }
HAL_StatusTypeDef HAL_DAC_Init(DAC_HandleTypeDef *h) {
  DL_COMP_reset(COMP0); DL_COMP_enablePower(COMP0); delay_cycles(FR_PWREN_CYCLES);
  HAL_DAC_MspInit(h); h->State = 1; dac_code = 0; return HAL_OK;
}
HAL_StatusTypeDef HAL_DAC_DeInit(DAC_HandleTypeDef *h) { (void)h; DL_COMP_disableDACOutputToPin(COMP0); DL_COMP_disable(COMP0); return HAL_OK; }
HAL_StatusTypeDef HAL_DAC_ConfigChannel(DAC_HandleTypeDef *h, DAC_ChannelConfTypeDef *c, uint32_t ch) {
  (void)h;
  if (ch != DAC_CHANNEL_1) return HAL_ERROR;           /* one output (DAC1_CHANNEL_1 is the same value) */
  if (c->DAC_Trigger != DAC_TRIGGER_NONE) return HAL_ERROR;
  DL_COMP_RefVoltageConfig rc = { .mode = DL_COMP_REF_MODE_STATIC, .source = DL_COMP_REF_SOURCE_VDDA_DAC, .terminalSelect = DL_COMP_REF_TERMINAL_SELECT_POS,
    .controlSelect = DL_COMP_DAC_CONTROL_SW, .inputSelect = DL_COMP_DAC_INPUT_DACCODE0 };
  DL_COMP_refVoltageInit(COMP0, &rc);
  DL_COMP_setDACCode0(COMP0, dac_code);
  return HAL_OK;
}
HAL_StatusTypeDef HAL_DAC_Start(DAC_HandleTypeDef *h, uint32_t ch) {
  (void)h; if (ch != DAC_CHANNEL_1) return HAL_ERROR;
  DL_GPIO_initPeripheralAnalogFunction(FR_DAC_PINCM);
  DL_COMP_setDACCode0(COMP0, dac_code); DL_COMP_enableDACOutputToPin(COMP0); DL_COMP_enable(COMP0); return HAL_OK;
}
HAL_StatusTypeDef HAL_DAC_Stop(DAC_HandleTypeDef *h, uint32_t ch) { (void)h; (void)ch; DL_COMP_disableDACOutputToPin(COMP0); DL_COMP_disable(COMP0); return HAL_OK; }
HAL_StatusTypeDef HAL_DAC_SetValue(DAC_HandleTypeDef *h, uint32_t ch, uint32_t align, uint32_t data) {
  (void)h; if (ch != DAC_CHANNEL_1) return HAL_ERROR;
  uint32_t v = align == DAC_ALIGN_8B_R ? (data & 0xFFu) : align == DAC_ALIGN_12B_L ? ((data >> 8) & 0xFFu) : ((data >> 4) > 255u ? 255u : (data >> 4));
  dac_code = v; DL_COMP_setDACCode0(COMP0, v); return HAL_OK;
}
uint32_t HAL_DAC_GetValue(DAC_HandleTypeDef *h, uint32_t ch) { (void)h; (void)ch; return DL_COMP_getDACCode0(COMP0) << 4; }   /* the 8-bit code as a 12-bit value */
