/* STM32 HAL ADC on the MSPM33C321A: the chip's ADC block (ADC_LITE) is not the ADC12 of the MSPM0 G-series, so no HAL ADC call is mapped. Every call that
   needs it returns HAL_ERROR (HAL_ADC_PollForConversion returns HAL_TIMEOUT, GetValue 0); the callbacks and Msp functions are ST's empty ones.
   Included by stm32_hal_mspm0.c only for __MSPM33C321A__. The same file is what the coverage harness builds for that chip. */
__weak void HAL_ADC_MspInit(ADC_HandleTypeDef *h) { (void)h; }
__weak void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *h) { (void)h; }
__weak void HAL_ADC_ConvHalfCpltCallback(ADC_HandleTypeDef *h) { (void)h; }
__weak void HAL_ADC_ErrorCallback(ADC_HandleTypeDef *h) { (void)h; }
void HAL_ADC_IRQHandler(ADC_HandleTypeDef *h) { (void)h; }
HAL_StatusTypeDef HAL_ADC_Init(ADC_HandleTypeDef *h) { (void)h; return HAL_ERROR; }
HAL_StatusTypeDef HAL_ADC_DeInit(ADC_HandleTypeDef *h) { (void)h; return HAL_ERROR; }
HAL_StatusTypeDef HAL_ADC_ConfigChannel(ADC_HandleTypeDef *h, ADC_ChannelConfTypeDef *c) { (void)h; (void)c; return HAL_ERROR; }
HAL_StatusTypeDef HAL_ADC_Start(ADC_HandleTypeDef *h) { (void)h; return HAL_ERROR; }
HAL_StatusTypeDef HAL_ADC_PollForConversion(ADC_HandleTypeDef *h, uint32_t to) { (void)h; (void)to; return HAL_TIMEOUT; }
uint32_t HAL_ADC_GetValue(ADC_HandleTypeDef *h) { (void)h; return 0; }
HAL_StatusTypeDef HAL_ADC_Stop(ADC_HandleTypeDef *h) { (void)h; return HAL_ERROR; }
HAL_StatusTypeDef HAL_ADC_Start_IT(ADC_HandleTypeDef *h) { (void)h; return HAL_ERROR; }
HAL_StatusTypeDef HAL_ADC_Stop_IT(ADC_HandleTypeDef *h) { (void)h; return HAL_ERROR; }
HAL_StatusTypeDef HAL_ADC_Start_DMA(ADC_HandleTypeDef *h, uint32_t *buf, uint32_t n) { (void)h; (void)buf; (void)n; return HAL_ERROR; }
HAL_StatusTypeDef HAL_ADC_Stop_DMA(ADC_HandleTypeDef *h) { (void)h; return HAL_ERROR; }
void fr_adc_dma_done(void) { }
