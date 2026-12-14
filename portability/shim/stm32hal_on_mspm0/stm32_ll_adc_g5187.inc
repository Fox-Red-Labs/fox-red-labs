/* LL ADC on the LP-MSPM0G5187: the calls ST's Examples_LL/ADC single-conversion examples use (prototypes in stm32_ll_mspm0.h). Included at the end of
   stm32_hal_adc_g5187.inc. They drive the same ADC code as the HAL calls, through one handle (ll_h). Flags that this ADC has no counterpart for are kept as state
   that the calls set and clear as ST's text expects: ADRDY (ready after Enable), CCRDY (a channel or sampling-time write is done at once), calibration (none to do:
   never on going). */
#ifdef FR_TRACE_ADC     /* an LL program has no console of its own: the trace opens the console UART at LL_ADC_Init and prints each result read */
#include <stdio.h>
static UART_HandleTypeDef ll_con = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
#endif
#ifdef FR_PB_SCRIPT_LL    /* an LL program does not run the HAL tick that scripts the button: a 1 kHz timer (TIM6) counts milliseconds for fr_pb_script_tick instead */
void fr_pb_script_tick(uint32_t t);
static TIM_HandleTypeDef ll_tick = { .Instance = TIM6, .Init = { 31, 0, 999, 0, 0, 0 } };
static volatile uint32_t ll_ms;
void fr_ll_tick_cb(TIM_HandleTypeDef *h) { if (h == &ll_tick) fr_pb_script_tick(++ll_ms); }    /* called by the weak HAL_TIM_PeriodElapsedCallback below */
#endif
static ADC_HandleTypeDef ll_h = { .Instance = ADC1 };
static struct { uint8_t cfg, aden, adrdy, ccrdy, started; uint32_t dma, smp; } ll;

ErrorStatus LL_ADC_Init(void *ADCx, void *init) {
  LL_ADC_InitTypeDef *s = (LL_ADC_InitTypeDef *)init;
  ll_h.Instance = (ADC_TypeDef *)ADCx; ll_h.Init.Resolution = s->Resolution;
  ll.aden = 0; ll.adrdy = 0; ll.started = 0;
#ifdef FR_TRACE_ADC
  if (!ll_con.gState) HAL_UART_Init(&ll_con);
#endif
#ifdef FR_PB_SCRIPT_LL
  if (!ll_tick.State) { HAL_TIM_Base_Init(&ll_tick); HAL_TIM_Base_Start_IT(&ll_tick); }
#endif
  return HAL_ADC_Init(&ll_h) == HAL_OK ? SUCCESS : ERROR;      /* 6 bits is refused; the 2 ms the ADC needs after power-up is spent here */
}
ErrorStatus LL_ADC_REG_Init(void *ADCx, void *init) {
  LL_ADC_REG_InitTypeDef *s = (LL_ADC_REG_InitTypeDef *)init; (void)ADCx;
  ll_h.Init.ContinuousConvMode = (s->ContinuousMode == LL_ADC_REG_CONV_CONTINUOUS) ? ENABLE : DISABLE;
  ll.dma = s->DMATransfer; ll_h.Init.DMAContinuousRequests = (s->DMATransfer == LL_ADC_REG_DMA_TRANSFER_UNLIMITED) ? ENABLE : DISABLE;
  if (s->TriggerSource == LL_ADC_REG_TRIG_EXT_TIM2_TRGO) {
    ll_h.Init.ExternalTrigConv = ADC_EXTERNALTRIG_T2_TRGO;
    if (ll_h.Init.ExternalTrigConvEdge != ADC_EXTERNALTRIGCONVEDGE_FALLING && ll_h.Init.ExternalTrigConvEdge != ADC_EXTERNALTRIGCONVEDGE_RISINGFALLING) ll_h.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_RISING;
  } else if (s->TriggerSource == LL_ADC_REG_TRIG_SOFTWARE) { ll_h.Init.ExternalTrigConv = ADC_SOFTWARE_START; ll_h.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE; }
  else return ERROR;                                            /* a trigger the chip cannot route */
  a_trig = a_trig_timer(&ll_h);
  return SUCCESS;
}
void LL_ADC_REG_SetTriggerEdge(void *ADCx, uint32_t edge) {
  (void)ADCx;
  ll_h.Init.ExternalTrigConvEdge = edge == LL_ADC_REG_TRIG_EXT_FALLING ? ADC_EXTERNALTRIGCONVEDGE_FALLING : edge == LL_ADC_REG_TRIG_EXT_RISINGFALLING ? ADC_EXTERNALTRIGCONVEDGE_RISINGFALLING : ADC_EXTERNALTRIGCONVEDGE_RISING;
  a_trig = a_trig_timer(&ll_h);
}
void LL_ADC_REG_SetSequencerConfigurable(void *ADCx, uint32_t cfg) { (void)ADCx; ll.cfg = (uint8_t)cfg; ll.ccrdy = 1; }
uint32_t LL_ADC_IsActiveFlag_CCRDY(const void *ADCx) { (void)ADCx; return ll.ccrdy; }
void LL_ADC_ClearFlag_CCRDY(void *ADCx) { (void)ADCx; ll.ccrdy = 0; }
void LL_ADC_SetOverSamplingScope(void *ADCx, uint32_t scope) { (void)ADCx; (void)scope; }       /* no oversampling stage in front of this ADC's result: accepted */
void LL_ADC_SetTriggerFrequencyMode(void *ADCx, uint32_t mode) { (void)ADCx; (void)mode; }
void LL_ADC_SetSamplingTimeCommonChannels(void *ADCx, uint32_t which, uint32_t time) { (void)ADCx; (void)which; if (time < 0x4000u) ll.smp = time; }   /* ST's names are not clock counts here: the default, as HAL_ADC_ConfigChannel */
void LL_ADC_SetChannelSamplingTime(void *ADCx, uint32_t channel, uint32_t time) { (void)ADCx; (void)channel; (void)time; ll.ccrdy = 1; }
void LL_ADC_DisableIT_EOC(void *ADCx) { (void)ADCx; DL_ADC12_disableInterrupt(ADC0, (uint32_t)(DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED << (ll_h.fr_n ? ll_h.fr_n - 1u : 0u))); }
void LL_ADC_DisableIT_EOS(void *ADCx) { LL_ADC_DisableIT_EOC(ADCx); }                             /* the end of the sequence is the last memory's flag, the same as EOC */
void LL_ADC_EnableIT_EOC(void *ADCx) { (void)ADCx; g_adc = &ll_h; DL_ADC12_enableInterrupt(ADC0, (uint32_t)(DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED << (ll_h.fr_n ? ll_h.fr_n - 1u : 0u))); NVIC_EnableIRQ(ADC0_INT_IRQn); }
void LL_ADC_EnableIT_OVR(void *ADCx) { (void)ADCx; DL_ADC12_enableInterrupt(ADC0, DL_ADC12_INTERRUPT_OVERFLOW); NVIC_EnableIRQ(ADC0_INT_IRQn); }
void LL_ADC_DisableIT_OVR(void *ADCx) { (void)ADCx; DL_ADC12_disableInterrupt(ADC0, DL_ADC12_INTERRUPT_OVERFLOW); }
void LL_ADC_EnableInternalRegulator(void *ADCx) { (void)ADCx; }                                   /* no regulator to switch on: Init powers the ADC */
void LL_ADC_REG_SetSequencerRanks(void *ADCx, uint32_t rank, uint32_t channel) {
  (void)ADCx; ADC_ChannelConfTypeDef c = { channel, rank, ll.smp }; g_adc = &ll_h;
  (void)HAL_ADC_ConfigChannel(&ll_h, &c); ll.ccrdy = 1;                                           /* a channel with no input (VREFINT) is refused and stays unconfigured */
}
uint32_t LL_ADC_REG_GetDMATransfer(const void *ADCx) { (void)ADCx; return ll.dma; }
void LL_ADC_REG_SetDMATransfer(void *ADCx, uint32_t mode) { (void)ADCx; ll.dma = mode; }
void LL_ADC_StartCalibration(void *ADCx) { (void)ADCx; }                                           /* this ADC has no calibration step */
uint32_t LL_ADC_IsCalibrationOnGoing(const void *ADCx) { (void)ADCx; return 0; }
void LL_ADC_Enable(void *ADCx) { (void)ADCx; DL_ADC12_enableConversions(ADC0); ll.aden = 1; ll.adrdy = 1; }
uint32_t LL_ADC_IsEnabled(const void *ADCx) { (void)ADCx; return ll.aden; }
uint32_t LL_ADC_IsActiveFlag_ADRDY(const void *ADCx) { (void)ADCx; return ll.adrdy; }
void LL_ADC_ClearFlag_ADRDY(void *ADCx) { (void)ADCx; ll.adrdy = 0; }
uint32_t LL_ADC_IsDisableOngoing(const void *ADCx) { (void)ADCx; return 0; }
uint32_t LL_ADC_REG_IsConversionOngoing(const void *ADCx) { (void)ADCx; return ll.started && !DL_ADC12_getRawInterruptStatus(ADC0, FR_ADC_LAST_FLAG(&ll_h)); }
void LL_ADC_REG_StartConversion(void *ADCx) { (void)ADCx; g_adc = &ll_h; ll.started = 1; HAL_ADC_Start(&ll_h); }
uint32_t LL_ADC_IsActiveFlag_EOC(const void *ADCx) { (void)ADCx; return DL_ADC12_getRawInterruptStatus(ADC0, FR_ADC_LAST_FLAG(&ll_h)) ? 1u : 0u; }
void LL_ADC_ClearFlag_EOC(void *ADCx) { (void)ADCx; DL_ADC12_clearInterruptStatus(ADC0, FR_ADC_LAST_FLAG(&ll_h)); ll.started = 0; }
uint16_t LL_ADC_REG_ReadConversionData12(const void *ADCx) {
  (void)ADCx; uint16_t v = DL_ADC12_getMemResult(ADC0, DL_ADC12_MEM_IDX_0);
#ifdef FR_TRACE_ADC
  { char b[48]; snprintf(b, sizeof b, "LL ADC value=%u\r\n", (unsigned)v); printf(b); }
#endif
  return v;
}
uint32_t LL_ADC_DMA_GetRegAddr(const void *ADCx, uint32_t reg) { (void)ADCx; (void)reg; return DL_ADC12_getMemResultAddress(ADC0, DL_ADC12_MEM_IDX_0); }
