/* STM32 HAL ADC on the LP-MSPM0G5187 (included by stm32_hal_mspm0.c under __MSPM0G5187__; the LP-MSPM0G3507 keeps the shorter ADC code in that file).
   What this adds to the polled and interrupt forms:
   - the analog watchdog: HAL_ADC_AnalogWDGConfig on the ADC's window comparator, and HAL_ADC_LevelOutOfWindowCallback from its interrupt;
   - a timer trigger: ExternalTrigConv set to a timer's TRGO or OCxREF with an edge other than NONE makes the timer's event start the sequence, once per event (which event: stm32_hal_adc_trig.inc);
   - a real DMA form: HAL_ADC_Start_DMA moves each result of a one-rank sequence into the caller's buffer through a DMA channel, in two blocks (so ST's
     half-transfer and transfer-complete callbacks fire as ST's do), normal or circular as the linked DMA handle says;
   - continuous conversion (ContinuousConvMode ENABLE: the sequence repeats) and the resolution in Init.Resolution (12, 10 or 8 bits; 6 bits is refused).
   Off the beaten path: a DMA form for a sequence of more than one rank is not there (it keeps the old behaviour: one pass copied by the interrupt). */

/* ST channel -> chip ADC channel, GPIO port (0 A, 1 B) and pin: the chip inputs that reach LaunchPad header pins, in order. Chip channels and pins from
   SysConfig's solver and TI's ADC examples; header pins from the board's header table. Chip channels 0 (PA20, SWCLK) and 1 are not offered. */
static const struct { uint8_t ch, port, pin; } adc_map[12] = { {2,0,25}, {4,1,25}, {5,1,24}, {7,0,22}, {9,1,19}, {10,1,18}, {11,1,17}, {14,0,16}, {15,0,15}, {16,0,14}, {17,0,13}, {18,0,12} };
static ADC_HandleTypeDef *g_adc;
__weak void HAL_ADC_MspInit(ADC_HandleTypeDef *h) { (void)h; }
__weak void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *h) { (void)h; }
__weak void HAL_ADC_ConvHalfCpltCallback(ADC_HandleTypeDef *h) { (void)h; }
__weak void HAL_ADC_ErrorCallback(ADC_HandleTypeDef *h) { (void)h; }
void HAL_ADC_LevelOutOfWindowCallback(ADC_HandleTypeDef *h);
__weak void HAL_ADC_LevelOutOfWindowCallback(ADC_HandleTypeDef *h) { (void)h; }
void HAL_ADC_IRQHandler(ADC_HandleTypeDef *h) { (void)h; }

#define FR_ADC_DMACH 4u           /* DMA channel of the ADC result transfer (0 and 1 are the console's, 2 is memory to memory) */
#define FR_ADC_WIN_FLAGS ((uint32_t)(DL_ADC12_INTERRUPT_WINDOW_COMP_HIGH | DL_ADC12_INTERRUPT_WINDOW_COMP_LOW))
#define FR_ADC_MEM_FLAGS ((uint32_t)DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED * 0xFFFu)

static struct { uint8_t on, single, it; uint32_t stch, hi, lo; } a_awd;   /* the watchdog setting, kept until a channel is configured to carry it */
static uint8_t a_memst[16];                                               /* ST channel of each conversion memory */
static fr_adct_t a_td;                                                    /* the decoded trigger of the handle last initialised (stm32_hal_adc_trig.inc) */
static TIM_TypeDef *a_trig;                                               /* the trigger timer of the sequence, 0 for a software start */
static uint8_t a_dact, a_dbusy, a_dword, a_circ, a_phase;                 /* the DMA form: selected (until Stop_DMA), still moving data, word buffer, circular, which half is being filled */
static uint8_t *a_dbuf; static uint32_t a_dn, a_dhalf;

static uint32_t a_bits(const ADC_HandleTypeDef *h) { return h->Init.Resolution == ADC_RESOLUTION_10B ? 10u : h->Init.Resolution == ADC_RESOLUTION_8B ? 8u : 12u; }
/* the timer an ST external trigger name stands for (stm32_hal_adc_trig.inc decodes the name and the edge); (void *)1 for a trigger the chip cannot route, 0 for a software start
   (a handle that names no trigger edge, or a rising, falling or both edge with ADC_SOFTWARE_START, is a software start) */
static TIM_TypeDef *a_trig_timer(const ADC_HandleTypeDef *h) { int r = fr_adct_decode(h, &a_td); return r > 0 ? a_td.t : r < 0 ? (TIM_TypeDef *)1 : (TIM_TypeDef *)0; }
/* HAL_TIMEx_MasterConfigSynchronization is in stm32_hal_timex.inc: it records the timer's choice, and a_arm routes the event when the ADC is armed */

static uint32_t a_win_mode(uint32_t idx) {
  if (!a_awd.on) return DL_ADC12_WINDOWS_COMP_MODE_DISABLED;
  return (!a_awd.single || a_memst[idx] == a_awd.stch) ? DL_ADC12_WINDOWS_COMP_MODE_ENABLED : DL_ADC12_WINDOWS_COMP_MODE_DISABLED;
}
static void a_apply_win(ADC_HandleTypeDef *h) {
  for (uint32_t i = 0; i < h->fr_n; i++) {
    uint32_t m = h->Instance->ULLMEM.MEMCTL[i] & ~(uint32_t)ADC12_MEMCTL_WINCOMP_MASK;
    h->Instance->ULLMEM.MEMCTL[i] = m | a_win_mode(i);
  }
}

HAL_StatusTypeDef HAL_ADC_Init(ADC_HandleTypeDef *h) {
  if (!h) return HAL_ERROR;
  if (h->Init.Resolution == ADC_RESOLUTION_6B) return HAL_ERROR;            /* 8, 10 and 12 bits only */
  if (a_trig_timer(h) == (TIM_TypeDef *)1) return HAL_ERROR;                 /* an external trigger that is not a timer update event */
  DL_ADC12_reset(h->Instance); DL_ADC12_enablePower(h->Instance); delay_cycles(FR_PWREN_CYCLES);
  static const DL_ADC12_ClockConfig cc = { .clockSel = DL_ADC12_CLOCK_ULPCLK, .freqRange = DL_ADC12_CLOCK_FREQ_RANGE_24_TO_32, .divideRatio = DL_ADC12_CLOCK_DIVIDE_8 };
  DL_ADC12_setClockConfig(h->Instance, &cc);
  delay_cycles(FR_CPUCLK_HZ / 500u);                       /* the ADC needs about 2 ms after power-up before its first conversion completes (a first conversion read 0 or never finished without it) */
  HAL_ADC_MspInit(h);
  a_awd.on = 0; a_trig = a_trig_timer(h); a_dact = 0; a_dbusy = 0;
  h->fr_n = 0; h->fr_next = 0; h->State = 1; g_adc = h;
  return HAL_OK;
}
HAL_StatusTypeDef HAL_ADC_DeInit(ADC_HandleTypeDef *h) {
  DL_DMA_disableChannel(DMA, FR_ADC_DMACH); a_dact = 0; a_dbusy = 0;
  DL_ADC12_disableConversions(h->Instance); DL_ADC12_disablePower(h->Instance); return HAL_OK;
}
HAL_StatusTypeDef HAL_ADC_ConfigChannel(ADC_HandleTypeDef *h, ADC_ChannelConfTypeDef *c) {
  uint32_t chan;
  if (c->Rank == ADC_RANK_NONE) return HAL_OK;
  if (c->Channel == ADC_CHANNEL_TEMPSENSOR) chan = FR_ADC_TEMP_CH;
  else if (c->Channel > 11) return HAL_ERROR;                 /* no input (ADC_CHANNEL_VREFINT, VBAT and the rest) */
  else {
    uint32_t pincm = (adc_map[c->Channel].port ? FR_PINCM_B[adc_map[c->Channel].pin] : FR_PINCM_A[adc_map[c->Channel].pin]) - 1u;
    chan = adc_map[c->Channel].ch; DL_GPIO_initPeripheralAnalogFunction(pincm);
#if defined(FR_ADC_BENCH_PULL_UP) || defined(FR_ADC_BENCH_PULL_DOWN)   /* bench option: the pad's internal pull holds the input at a rail, for a program that needs a signal and no source is wired (the chip has no DAC) */
    DL_GPIO_initDigitalInputFeatures(pincm, DL_GPIO_INVERSION_DISABLE,
#ifdef FR_ADC_BENCH_PULL_UP
      DL_GPIO_RESISTOR_PULL_UP,
#else
      DL_GPIO_RESISTOR_PULL_DOWN,
#endif
      DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);
#endif
  }
  uint32_t idx = h->fr_n;                                   /* rank order is the order of the calls: ST's Rank numbers count 1.. in the same order */
  if (c->Rank >= 1 && c->Rank <= 16) idx = c->Rank - 1;
  if (idx > 11) return HAL_ERROR;                           /* the chip has 12 conversion memories */
  a_memst[idx] = (uint8_t)c->Channel;
  DL_ADC12_disableConversions(h->Instance);
  DL_ADC12_configConversionMem(h->Instance, (DL_ADC12_MEM_IDX)idx, chan, FR_ADC_REF,
      DL_ADC12_SAMPLE_TIMER_SOURCE_SCOMP0, DL_ADC12_AVERAGING_MODE_DISABLED, DL_ADC12_BURN_OUT_SOURCE_DISABLED,
      DL_ADC12_TRIGGER_MODE_AUTO_NEXT, (uint32_t)a_win_mode(idx));
  DL_ADC12_setPowerDownMode(h->Instance, DL_ADC12_POWER_DOWN_MODE_MANUAL);
  uint32_t st = c->SamplingTime ? c->SamplingTime : ADC_SAMPLETIME_DEFAULT;
  if (st >= 0x4000u) st = ADC_SAMPLETIME_DEFAULT;           /* ST's names (ADC_SAMPLINGTIME_COMMON_1 and the cycle counts) are not a count of this ADC's clocks: the default */
  if (chan == FR_ADC_TEMP_CH && c->Channel == ADC_CHANNEL_TEMPSENSOR && st < 1600u) st = 1600u;   /* the sensor needs about 50 us */
  DL_ADC12_setSampleTime0(h->Instance, st);
  if (idx + 1u > h->fr_n) h->fr_n = (uint8_t)(idx + 1u);
  /* a sequence of n memories runs MEM0..MEM(n-1) on one trigger; one memory is a single conversion. Continuous mode repeats it; a timer event starts it once per event. */
  DL_ADC12_SAMP_CONV_RES res = a_bits(h) == 10u ? DL_ADC12_SAMP_CONV_RES_10_BIT : a_bits(h) == 8u ? DL_ADC12_SAMP_CONV_RES_8_BIT : DL_ADC12_SAMP_CONV_RES_12_BIT;
  DL_ADC12_initSeqSample(h->Instance, (h->Init.ContinuousConvMode == ENABLE && !a_trig) ? DL_ADC12_REPEAT_MODE_ENABLED : DL_ADC12_REPEAT_MODE_DISABLED,
      DL_ADC12_SAMPLING_SOURCE_AUTO, a_trig ? DL_ADC12_TRIG_SRC_EVENT : DL_ADC12_TRIG_SRC_SOFTWARE,
      DL_ADC12_SEQ_START_ADDR_00, ((uint32_t)(h->fr_n - 1u) << ADC12_CTL2_ENDADD_OFS), res, DL_ADC12_SAMP_CONV_DATA_FORMAT_UNSIGNED);
  DL_ADC12_enableConversions(h->Instance);
  return HAL_OK;
}

/* the analog watchdog: ST's thresholds are in the ADC's configured resolution, as the chip's window comparator compares them (right-aligned results) */
HAL_StatusTypeDef HAL_ADC_AnalogWDGConfig(ADC_HandleTypeDef *h, ADC_AnalogWDGConfTypeDef *c) {
  if (c->WatchdogMode == ADC_ANALOGWATCHDOG_NONE) {
    a_awd.on = 0; DL_ADC12_disableConversions(h->Instance); a_apply_win(h); DL_ADC12_enableConversions(h->Instance);
    DL_ADC12_disableInterrupt(h->Instance, FR_ADC_WIN_FLAGS); return HAL_OK;
  }
  if (c->WatchdogNumber != ADC_ANALOGWATCHDOG_1) return HAL_ERROR;           /* the chip has one window comparator */
  if (c->WatchdogMode != ADC_ANALOGWATCHDOG_SINGLE_REG && c->WatchdogMode != ADC_ANALOGWATCHDOG_ALL_REG) return HAL_ERROR;   /* no injected group */
  uint32_t full = (1u << a_bits(h)) - 1u;
  if (c->HighThreshold > full || c->LowThreshold > full) return HAL_ERROR;  /* out of range for the resolution */
  if (c->WatchdogMode == ADC_ANALOGWATCHDOG_SINGLE_REG && c->Channel != ADC_CHANNEL_TEMPSENSOR && c->Channel > 11) return HAL_ERROR;
  a_awd.single = (c->WatchdogMode == ADC_ANALOGWATCHDOG_SINGLE_REG); a_awd.stch = c->Channel; a_awd.hi = c->HighThreshold; a_awd.lo = c->LowThreshold;
  a_awd.it = (c->ITMode == ENABLE); a_awd.on = 1;
  DL_ADC12_disableConversions(h->Instance);
  DL_ADC12_configWinCompHighThld(h->Instance, (uint16_t)c->HighThreshold);
  DL_ADC12_configWinCompLowThld(h->Instance, (uint16_t)c->LowThreshold);
  a_apply_win(h);
  DL_ADC12_clearInterruptStatus(h->Instance, FR_ADC_WIN_FLAGS);
  if (a_awd.it) { DL_ADC12_enableInterrupt(h->Instance, FR_ADC_WIN_FLAGS); NVIC_EnableIRQ(ADC0_INT_IRQn); }
  else DL_ADC12_disableInterrupt(h->Instance, FR_ADC_WIN_FLAGS);
  g_adc = h;
  DL_ADC12_enableConversions(h->Instance);
  return HAL_OK;
}

/* route the trigger timer's event to the ADC (the event the timer's own TRGO choice stands for, stm32_hal_adc_trig.inc), then enable and start; HAL_ERROR when the choice has no chip event */
static HAL_StatusTypeDef a_arm(ADC_HandleTypeDef *h) {
  if (a_trig) {
    HAL_StatusTypeDef s = fr_adct_arm(h, &a_td);
    if (s != HAL_OK) return s;
    /* a finished event-started sequence clears the enable bit, so the next event would find the ADC disabled: the end-of-sequence interrupt sets it again */
    DL_ADC12_enableInterrupt(h->Instance, (uint32_t)(DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED << (h->fr_n ? h->fr_n - 1u : 0u)));
    NVIC_EnableIRQ(ADC0_INT_IRQn);
  }
  DL_ADC12_enableConversions(h->Instance);              /* a finished single sequence clears the enable bit: set it again for every start */
  if (!a_trig) DL_ADC12_startConversion(h->Instance);   /* a timer-triggered sequence starts on the timer's event */
  return HAL_OK;
}
/* the busy flag lags the start by a few cycles, so a poll that reads it at once can return before the result is there: wait for the last memory's flag */
#define FR_ADC_LAST_FLAG(h) ((uint32_t)DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED << ((h)->fr_n ? (h)->fr_n - 1u : 0u))
HAL_StatusTypeDef HAL_ADC_Start(ADC_HandleTypeDef *h) { h->fr_next = 0; DL_ADC12_clearInterruptStatus(h->Instance, 0xFFFFFFFFu); return a_arm(h); }
HAL_StatusTypeDef HAL_ADC_PollForConversion(ADC_HandleTypeDef *h, uint32_t to) {
  uint32_t t0 = uwTick;
  while (!DL_ADC12_getRawInterruptStatus(h->Instance, FR_ADC_LAST_FLAG(h))) if (timed_out(t0, to)) return HAL_TIMEOUT;
  return HAL_OK;
}
uint32_t HAL_ADC_GetValue(ADC_HandleTypeDef *h) {
  uint32_t v = DL_ADC12_getMemResult(h->Instance, (DL_ADC12_MEM_IDX)h->fr_next);
#ifdef FR_TRACE_ADC
  { char b[48]; snprintf(b, sizeof b, "ADC value=%u rank=%u\r\n", (unsigned)v, (unsigned)h->fr_next + 1u); printf(b); }   /* the console's printf drops numbers: snprintf first */
#endif
  if (++h->fr_next >= h->fr_n) h->fr_next = 0;
  return v;
}
HAL_StatusTypeDef HAL_ADC_Stop(ADC_HandleTypeDef *h) {
  if (a_trig) { fr_adct_disarm(h, &a_td); DL_ADC12_stopConversion(h->Instance); DL_ADC12_disableConversions(h->Instance); return HAL_OK; }   /* a stopped timer-started ADC takes no more events */
  DL_ADC12_stopConversion(h->Instance); DL_ADC12_enableConversions(h->Instance); return HAL_OK; }
HAL_StatusTypeDef HAL_ADC_Start_IT(ADC_HandleTypeDef *h) {
  h->fr_next = 0; g_adc = h; a_dact = 0;
  DL_ADC12_clearInterruptStatus(h->Instance, 0xFFFFFFFFu);
  DL_ADC12_enableInterrupt(h->Instance, (uint32_t)(DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED << (h->fr_n ? h->fr_n - 1u : 0u)));
  if (a_awd.on && a_awd.it) DL_ADC12_enableInterrupt(h->Instance, FR_ADC_WIN_FLAGS);
  NVIC_EnableIRQ(ADC0_INT_IRQn);
  return a_arm(h);
}
HAL_StatusTypeDef HAL_ADC_Stop_IT(ADC_HandleTypeDef *h) { DL_ADC12_disableInterrupt(h->Instance, ~FR_ADC_WIN_FLAGS); return HAL_ADC_Stop(h); }   /* the watchdog's interrupt stays as AnalogWDGConfig set it, as in ST */

/* DMA form. One rank: each result goes to the buffer through the DMA channel (halfword, or word when the linked DMA handle says word), in two blocks, the first
   half and the rest, so ConvHalfCplt fires after the first half and ConvCplt after the last; a circular handle starts over at once. */
static void a_dma_arm(uint32_t phase) {
  uint32_t w = a_dword ? 4u : 2u, off = phase ? a_dhalf : 0u, cnt = phase ? a_dn - a_dhalf : (a_dhalf ? a_dhalf : a_dn);
  DL_DMA_setDestAddr(DMA, FR_ADC_DMACH, (uint32_t)(a_dbuf + off * w));
  DL_DMA_setSrcAddr(DMA, FR_ADC_DMACH, DL_ADC12_getMemResultAddress(ADC0, DL_ADC12_MEM_IDX_0));
  DL_DMA_setTransferSize(DMA, FR_ADC_DMACH, cnt);
  DL_DMA_enableChannel(DMA, FR_ADC_DMACH);
  DL_ADC12_enableDMA(ADC0);                              /* the ADC clears this when a DMA transfer finishes: set again for every block */
}
void fr_adc_dma_done(void) {                              /* from DMA_IRQHandler, channel FR_ADC_DMACH */
  ADC_HandleTypeDef *h = g_adc;
  if (!a_dbusy || !h) return;
  if (a_phase == 0 && a_dhalf) { a_phase = 1; a_dma_arm(1); HAL_ADC_ConvHalfCpltCallback(h); }
  else {
    a_phase = 0;
    if (a_circ) a_dma_arm(0); else { a_dbusy = 0; DL_DMA_disableInterrupt(DMA, 1u << FR_ADC_DMACH); }
    HAL_ADC_ConvCpltCallback(h);
  }
}
/* one pass per Start_DMA for a sequence of more than one rank: the interrupt copies the results when the last memory is loaded, then calls ConvCplt */
HAL_StatusTypeDef HAL_ADC_Start_DMA(ADC_HandleTypeDef *h, uint32_t *buf, uint32_t n) {
  if (!buf || !n) return HAL_ERROR;
  if (h->fr_n != 1u) { if (n > h->fr_n) return HAL_ERROR; /* one pass gives one result per rank */ h->fr_dst = (uint16_t *)buf; h->fr_dst_n = n; return HAL_ADC_Start_IT(h); }
  g_adc = h;
  a_dbuf = (uint8_t *)buf; a_dn = n; a_dhalf = n >> 1; a_phase = 0;
  a_dword = h->DMA_Handle && h->DMA_Handle->Init.MemDataAlignment == DMA_MDATAALIGN_WORD;
  a_circ = h->DMA_Handle ? (h->DMA_Handle->Init.Mode == DMA_CIRCULAR) : (h->Init.DMAContinuousRequests == ENABLE);
  DL_ADC12_clearInterruptStatus(h->Instance, 0xFFFFFFFFu);
  DL_DMA_Config dc = { .trigger = DMA_ADC0_EVT_GEN_BD_TRIG, .triggerType = DL_DMA_TRIGGER_TYPE_EXTERNAL, .transferMode = DL_DMA_SINGLE_TRANSFER_MODE,
    .extendedMode = DL_DMA_NORMAL_MODE, .srcWidth = a_dword ? DL_DMA_WIDTH_WORD : DL_DMA_WIDTH_HALF_WORD, .destWidth = a_dword ? DL_DMA_WIDTH_WORD : DL_DMA_WIDTH_HALF_WORD,
    .srcIncrement = DL_DMA_ADDR_UNCHANGED, .destIncrement = DL_DMA_ADDR_INCREMENT };
  DL_DMA_initChannel(DMA, FR_ADC_DMACH, &dc);
  DL_DMA_clearInterruptStatus(DMA, 1u << FR_ADC_DMACH);
  a_dma_arm(0);
  a_dact = 1; a_dbusy = 1;
  DL_DMA_enableInterrupt(DMA, 1u << FR_ADC_DMACH); NVIC_EnableIRQ(DMA_INT_IRQn);
  DL_ADC12_enableDMATrigger(h->Instance, DL_ADC12_DMA_MEM0_RESULT_LOADED);
  DL_ADC12_setDMASamplesCnt(h->Instance, 1);
  DL_ADC12_enableDMA(h->Instance);
  if (a_awd.on && a_awd.it) { DL_ADC12_enableInterrupt(h->Instance, FR_ADC_WIN_FLAGS); NVIC_EnableIRQ(ADC0_INT_IRQn); }
  h->fr_next = 0;
  { HAL_StatusTypeDef s = a_arm(h); if (s != HAL_OK) { HAL_ADC_Stop_DMA(h); return s; } }
  return HAL_OK;
}
HAL_StatusTypeDef HAL_ADC_Stop_DMA(ADC_HandleTypeDef *h) {
  a_dact = 0; a_dbusy = 0; h->fr_dst = 0;
  DL_DMA_disableChannel(DMA, FR_ADC_DMACH); DL_DMA_disableInterrupt(DMA, 1u << FR_ADC_DMACH);
  DL_ADC12_disableDMATrigger(h->Instance, DL_ADC12_DMA_MEM0_RESULT_LOADED); DL_ADC12_disableDMA(h->Instance);
  return HAL_ADC_Stop_IT(h);
}
#include "stm32_ll_adc_g5187.inc"   /* the LL ADC calls, on the same code */
/* the copy of a several-rank sequence lands at the width the program's DMA handle names (as adc_store in stm32_hal_mspm0.c); a buffer with no handle is words */
static void a_store(ADC_HandleTypeDef *h, uint32_t i, uint32_t v) {
  uint32_t w = h->DMA_Handle ? ((DMA_HandleTypeDef *)h->DMA_Handle)->Init.MemDataAlignment : DMA_MDATAALIGN_WORD;
  if (w == DMA_MDATAALIGN_HALFWORD) ((uint16_t *)h->fr_dst)[i] = (uint16_t)v;
  else if (w == DMA_MDATAALIGN_BYTE) ((uint8_t *)h->fr_dst)[i] = (uint8_t)v;
  else ((uint32_t *)h->fr_dst)[i] = v;
}
void ADC0_IRQHandler(void) {
  ADC_HandleTypeDef *h = g_adc;
  uint32_t st = DL_ADC12_getEnabledInterruptStatus(ADC0, 0xFFFFFFFFu);   /* only what is enabled: every conversion sets its memory's raw flag */
  DL_ADC12_clearInterruptStatus(ADC0, DL_ADC12_getRawInterruptStatus(ADC0, 0xFFFFFFFFu));
  if (!h) return;
  if (st & FR_ADC_WIN_FLAGS) HAL_ADC_LevelOutOfWindowCallback(h);
  if (st & FR_ADC_MEM_FLAGS) {
    if (a_trig) DL_ADC12_enableConversions(ADC0);          /* ready for the next timer event */
    if (a_dact) return;                                    /* the DMA form reports through the DMA channel's two blocks */
    if (h->fr_dst) { for (uint32_t i = 0; i < h->fr_dst_n && i < h->fr_n; i++) a_store(h, i, DL_ADC12_getMemResult(ADC0, (DL_ADC12_MEM_IDX)i)); h->fr_dst = 0; }
    HAL_ADC_ConvCpltCallback(h);
  }
}
