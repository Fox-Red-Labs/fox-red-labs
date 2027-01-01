/* STM32 HAL on MSPM0: calls that are accepted with no effect, return "not supported", or are thin forms of calls the layer has.
   Each one has a row in data/porting/apis/stm32-hal.json and impl/mspm0.json that says which it is. */
#ifdef FR_COMPANION_AM13      /* built by am13e230/stm32g4-hal/compat for the LP-AM13E230, see compat/README.md */
#include "st_am13_compat.h"
#else
#include "stm32_hal_mspm0.h"
#endif
#define OK_NOOP(sig) sig { return HAL_OK; }
#define NOT_SUPPORTED(sig) sig { return HAL_ERROR; }

/* ---- TIM ---- */
HAL_StatusTypeDef HAL_TIM_ConfigClockSource(TIM_HandleTypeDef *h, TIM_ClockConfigTypeDef *c) { (void)h; (void)c; return HAL_OK; }       /* the internal clock is the only source */
#if defined(__MSPM33C321A__) || defined(FR_COMPANION_AM13)   /* every MSPM0 chip has the trigger output, dead time and break in stm32_hal_timex.inc */
HAL_StatusTypeDef HAL_TIMEx_MasterConfigSynchronization(TIM_HandleTypeDef *h, TIM_MasterConfigTypeDef *c) { (void)h; (void)c; return HAL_OK; }   /* the M33's ADC is not mapped (HAL_ADC_Init returns HAL_ERROR), so nothing consumes the trigger output */
void fr_tim_moe_enable(TIM_HandleTypeDef *h) { (void)h; }       /* __HAL_TIM_MOE_ENABLE: no fault block here, nothing is latched (a break is refused above) */
#ifdef FR_COMPANION_AM13
HAL_StatusTypeDef HAL_TIMEx_ConfigBreakDeadTime(TIM_HandleTypeDef *h, TIM_BreakDeadTimeConfigTypeDef *c) { (void)h; (void)c; return HAL_OK; }
#else
/* The M33's timer code has no dead band, break or complementary output: the CubeMX default (no dead time, no break, no off-state or lock) is accepted, anything that asks for one is refused. */
HAL_StatusTypeDef HAL_TIMEx_ConfigBreakDeadTime(TIM_HandleTypeDef *h, TIM_BreakDeadTimeConfigTypeDef *c) {
  (void)h;
  if (c->BreakState == TIM_BREAK_ENABLE || c->Break2State == TIM_BREAK2_ENABLE || c->OffStateRunMode == TIM_OSSR_ENABLE || c->OffStateIDLEMode == TIM_OSSI_ENABLE ||
      c->LockLevel == TIM_LOCKLEVEL_1 || c->LockLevel == TIM_LOCKLEVEL_2 || c->LockLevel == TIM_LOCKLEVEL_3 || c->DeadTime != 0u) return HAL_ERROR;
  return HAL_OK;
}
HAL_StatusTypeDef HAL_TIMEx_PWMN_Start(TIM_HandleTypeDef *h, uint32_t ch) { (void)h; (void)ch; return HAL_ERROR; }
HAL_StatusTypeDef HAL_TIMEx_PWMN_Stop(TIM_HandleTypeDef *h, uint32_t ch) { (void)h; (void)ch; return HAL_ERROR; }
HAL_StatusTypeDef HAL_TIMEx_OCN_Start(TIM_HandleTypeDef *h, uint32_t ch) { (void)h; (void)ch; return HAL_ERROR; }
HAL_StatusTypeDef HAL_TIMEx_OCN_Stop(TIM_HandleTypeDef *h, uint32_t ch) { (void)h; (void)ch; return HAL_ERROR; }
#endif
#endif
HAL_StatusTypeDef HAL_TIM_SlaveConfigSynchro(TIM_HandleTypeDef *h, TIM_SlaveConfigTypeDef *c) { (void)h; (void)c; return HAL_ERROR; }
HAL_StatusTypeDef HAL_TIM_SlaveConfigSynchronization(TIM_HandleTypeDef *h, TIM_SlaveConfigTypeDef *c) { (void)h; (void)c; return HAL_ERROR; }
HAL_StatusTypeDef HAL_TIM_SlaveConfigSynchro_IT(TIM_HandleTypeDef *h, TIM_SlaveConfigTypeDef *c) { (void)h; (void)c; return HAL_ERROR; }
HAL_StatusTypeDef HAL_TIMEx_TISelection(TIM_HandleTypeDef *h, uint32_t sel, uint32_t ch) {
  (void)ch;
#ifdef FR_TIM_HAS_LSI
  h->fr_ti_lsi = (sel == TIM_TIM16_TI1_LSI || sel == TIM_TIM17_TI1_LSI || sel == TIM_TIM2_TI1_LSI || sel == TIM_TIM5_TI1_LSI);   /* ST's "LSI is the capture input": see HAL_TIM_IC_Start_IT */
#else
  (void)h; (void)sel;
#endif
  return HAL_OK;
}
HAL_StatusTypeDef HAL_TIM_IC_DeInit(TIM_HandleTypeDef *h) { return HAL_TIM_Base_DeInit(h); }
HAL_StatusTypeDef HAL_TIM_OC_Start(TIM_HandleTypeDef *h, uint32_t ch) { return HAL_TIM_PWM_Start(h, ch); }
HAL_StatusTypeDef HAL_TIM_OC_Stop(TIM_HandleTypeDef *h, uint32_t ch) { return HAL_TIM_PWM_Stop(h, ch); }
HAL_StatusTypeDef HAL_TIM_PWM_Start_DMA(TIM_HandleTypeDef *h, uint32_t ch, uint32_t *d, uint16_t n) { (void)h; (void)ch; (void)d; (void)n; return HAL_ERROR; }
HAL_StatusTypeDef HAL_TIM_PWM_Stop_DMA(TIM_HandleTypeDef *h, uint32_t ch) { return HAL_TIM_PWM_Stop(h, ch); }
HAL_StatusTypeDef HAL_TIM_OnePulse_Init(TIM_HandleTypeDef *h, uint32_t m) { (void)h; (void)m; return HAL_ERROR; }
HAL_StatusTypeDef HAL_TIM_OnePulse_ConfigChannel(TIM_HandleTypeDef *h, TIM_OnePulse_InitTypeDef *c, uint32_t o, uint32_t i) { (void)h; (void)c; (void)o; (void)i; return HAL_ERROR; }
HAL_StatusTypeDef HAL_TIM_OnePulse_Start(TIM_HandleTypeDef *h, uint32_t ch) { (void)h; (void)ch; return HAL_ERROR; }
HAL_StatusTypeDef HAL_TIM_OnePulse_Stop(TIM_HandleTypeDef *h, uint32_t ch) { (void)h; (void)ch; return HAL_ERROR; }
HAL_StatusTypeDef HAL_TIM_DMABurst_WriteStart(TIM_HandleTypeDef *h, uint32_t b, uint32_t s, uint32_t *buf, uint32_t n) { (void)h; (void)b; (void)s; (void)buf; (void)n; return HAL_ERROR; }
HAL_StatusTypeDef HAL_TIM_DMABurst_WriteStop(TIM_HandleTypeDef *h, uint32_t s) { (void)h; (void)s; return HAL_OK; }
__weak void HAL_TIM_MspPostInit(TIM_HandleTypeDef *h) { (void)h; }

/* ---- I2C: filter and fast-mode-plus settings have no counterpart; target (slave) mode is not in the layer ---- */
HAL_StatusTypeDef HAL_I2CEx_ConfigAnalogFilter(I2C_HandleTypeDef *h, uint32_t f) { (void)h; (void)f; return HAL_OK; }
HAL_StatusTypeDef HAL_I2CEx_ConfigDigitalFilter(I2C_HandleTypeDef *h, uint32_t f) { (void)h; (void)f; return HAL_OK; }
HAL_StatusTypeDef HAL_I2CEx_EnableFastModePlus(uint32_t p) { (void)p; return HAL_OK; }
HAL_StatusTypeDef HAL_I2CEx_DisableFastModePlus(uint32_t p) { (void)p; return HAL_OK; }
HAL_StatusTypeDef HAL_I2CEx_EnableWakeUp(I2C_HandleTypeDef *h) { (void)h; return HAL_OK; }
HAL_StatusTypeDef HAL_I2CEx_DisableWakeUp(I2C_HandleTypeDef *h) { (void)h; return HAL_OK; }
#define I2C_SLAVE_NS(NAME, ARGS) __attribute__((weak)) HAL_StatusTypeDef NAME ARGS { (void)h; return HAL_ERROR; }
I2C_SLAVE_NS(HAL_I2C_Slave_Transmit, (I2C_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t to))
I2C_SLAVE_NS(HAL_I2C_Slave_Receive, (I2C_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t to))
I2C_SLAVE_NS(HAL_I2C_Slave_Transmit_IT, (I2C_HandleTypeDef *h, uint8_t *d, uint16_t n))
I2C_SLAVE_NS(HAL_I2C_Slave_Receive_IT, (I2C_HandleTypeDef *h, uint8_t *d, uint16_t n))
I2C_SLAVE_NS(HAL_I2C_Slave_Transmit_DMA, (I2C_HandleTypeDef *h, uint8_t *d, uint16_t n))
I2C_SLAVE_NS(HAL_I2C_Slave_Receive_DMA, (I2C_HandleTypeDef *h, uint8_t *d, uint16_t n))
I2C_SLAVE_NS(HAL_I2C_EnableListen_IT, (I2C_HandleTypeDef *h))
I2C_SLAVE_NS(HAL_I2C_DisableListen_IT, (I2C_HandleTypeDef *h))
I2C_SLAVE_NS(HAL_I2C_Slave_Seq_Transmit_IT, (I2C_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t o))
I2C_SLAVE_NS(HAL_I2C_Slave_Seq_Receive_IT, (I2C_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t o))
I2C_SLAVE_NS(HAL_I2C_Slave_Sequential_Transmit_IT, (I2C_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t o))
I2C_SLAVE_NS(HAL_I2C_Slave_Sequential_Receive_IT, (I2C_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t o))
#if FR_HAS_I2C
/* controller sequences: ST's FIRST/NEXT/LAST frame options chain several calls into one bus transaction; here each call is a whole transaction with a stop */
HAL_StatusTypeDef HAL_I2C_Master_Seq_Transmit_IT(I2C_HandleTypeDef *h, uint16_t a, uint8_t *d, uint16_t n, uint32_t o) { (void)o; return HAL_I2C_Master_Transmit_IT(h, a, d, n); }
HAL_StatusTypeDef HAL_I2C_Master_Seq_Receive_IT(I2C_HandleTypeDef *h, uint16_t a, uint8_t *d, uint16_t n, uint32_t o) { (void)o; return HAL_I2C_Master_Receive_IT(h, a, d, n); }
HAL_StatusTypeDef HAL_I2C_Master_Sequential_Transmit_IT(I2C_HandleTypeDef *h, uint16_t a, uint8_t *d, uint16_t n, uint32_t o) { (void)o; return HAL_I2C_Master_Transmit_IT(h, a, d, n); }
HAL_StatusTypeDef HAL_I2C_Master_Sequential_Receive_IT(I2C_HandleTypeDef *h, uint16_t a, uint8_t *d, uint16_t n, uint32_t o) { (void)o; return HAL_I2C_Master_Receive_IT(h, a, d, n); }
#endif
__weak void HAL_I2C_SlaveTxCpltCallback(I2C_HandleTypeDef *h) { (void)h; }
__weak void HAL_I2C_SlaveRxCpltCallback(I2C_HandleTypeDef *h) { (void)h; }
__weak void HAL_I2C_AddrCallback(I2C_HandleTypeDef *h, uint8_t d, uint16_t a) { (void)h; (void)d; (void)a; }
__weak void HAL_I2C_ListenCpltCallback(I2C_HandleTypeDef *h) { (void)h; }

/* ---- UART extras ---- */
HAL_StatusTypeDef HAL_UARTEx_DisableFifoMode(UART_HandleTypeDef *h) { (void)h; return HAL_OK; }
HAL_StatusTypeDef HAL_UARTEx_EnableFifoMode(UART_HandleTypeDef *h) { (void)h; return HAL_OK; }
HAL_StatusTypeDef HAL_UARTEx_SetTxFifoThreshold(UART_HandleTypeDef *h, uint32_t t) { (void)h; (void)t; return HAL_OK; }
HAL_StatusTypeDef HAL_UARTEx_SetRxFifoThreshold(UART_HandleTypeDef *h, uint32_t t) { (void)h; (void)t; return HAL_OK; }
HAL_StatusTypeDef HAL_UARTEx_StopModeWakeUpSourceConfig(UART_HandleTypeDef *h, UART_WakeUpTypeDef w) { (void)h; (void)w; return HAL_OK; }
HAL_StatusTypeDef HAL_UARTEx_EnableStopMode(UART_HandleTypeDef *h) { (void)h; return HAL_OK; }
HAL_StatusTypeDef HAL_UARTEx_DisableStopMode(UART_HandleTypeDef *h) { (void)h; return HAL_OK; }
HAL_StatusTypeDef HAL_HalfDuplex_Init(UART_HandleTypeDef *h) { return HAL_UART_Init(h); }
HAL_StatusTypeDef HAL_LIN_Init(UART_HandleTypeDef *h, uint32_t b) { (void)b; return HAL_UART_Init(h); }
HAL_StatusTypeDef HAL_MultiProcessor_Init(UART_HandleTypeDef *h, uint8_t a, uint32_t l) { (void)a; (void)l; return HAL_UART_Init(h); }
HAL_StatusTypeDef HAL_UART_DeInit(UART_HandleTypeDef *h) { if (!h) return HAL_ERROR; HAL_UART_Abort(h); HAL_UART_MspDeInit(h); return HAL_OK; }
__weak void HAL_UART_MspDeInit(UART_HandleTypeDef *h) { (void)h; }
HAL_StatusTypeDef HAL_UART_AbortReceive(UART_HandleTypeDef *h) { return HAL_UART_Abort(h); }
HAL_StatusTypeDef HAL_UART_AbortTransmit(UART_HandleTypeDef *h) { return HAL_UART_Abort(h); }
HAL_StatusTypeDef HAL_UART_Abort_IT(UART_HandleTypeDef *h) { HAL_UART_Abort(h); HAL_UART_AbortCpltCallback(h); return HAL_OK; }
__attribute__((weak)) HAL_StatusTypeDef HAL_UART_DMAStop(UART_HandleTypeDef *h) { return HAL_UART_Abort(h); }
HAL_StatusTypeDef HAL_UART_DMAPause(UART_HandleTypeDef *h) { (void)h; return HAL_OK; }
HAL_StatusTypeDef HAL_UART_DMAResume(UART_HandleTypeDef *h) { (void)h; return HAL_OK; }
void HAL_UART_IRQHandler(UART_HandleTypeDef *h) { (void)h; }            /* ST's _it.c calls this; the shim's own vector does the work */
__weak void HAL_UART_AbortCpltCallback(UART_HandleTypeDef *h) { (void)h; }
__weak void HAL_UART_AbortTransmitCpltCallback(UART_HandleTypeDef *h) { (void)h; }
__weak void HAL_UART_AbortReceiveCpltCallback(UART_HandleTypeDef *h) { (void)h; }
__weak void HAL_UART_RxHalfCpltCallback(UART_HandleTypeDef *h) { (void)h; }
__weak void HAL_UART_TxHalfCpltCallback(UART_HandleTypeDef *h) { (void)h; }
uint32_t HAL_UART_GetError(UART_HandleTypeDef *h) { return h->ErrorCode; }
/* receive until idle: HAL_UARTEx_RxEventCallback runs when the buffer is full (once, with the full count, fr_uart_rx_done in stm32_hal_mspm0.h); the chip's idle-line event is not used */
__weak void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *h, uint16_t n) { (void)h; (void)n; }
HAL_StatusTypeDef HAL_UARTEx_ReceiveToIdle(UART_HandleTypeDef *h, uint8_t *d, uint16_t n, uint16_t *got, uint32_t to) {
  uint32_t t0 = HAL_GetTick(); uint16_t k = 0;
  while (k < n) {
    if (HAL_UART_Receive(h, d + k, 1, 1) == HAL_OK) { k++; t0 = HAL_GetTick(); }
    else if (to != HAL_MAX_DELAY && (HAL_GetTick() - t0) > to) break;
    else if (k && (HAL_GetTick() - t0) > 2) break;                    /* a gap of a few ms after data counts as idle */
  }
  *got = k; return k ? HAL_OK : HAL_TIMEOUT;
}
#ifdef FR_COMPANION_AM13     /* TI's UART handle has no ReceptionType field */
#define FR_SET_RECEPTION(h) ((void)(h))
#define FR_CLR_RECEPTION(h) ((void)(h))
#else
#define FR_SET_RECEPTION(h) ((h)->ReceptionType = 1)
#define FR_CLR_RECEPTION(h) ((h)->ReceptionType = 0)
#endif
HAL_StatusTypeDef HAL_UARTEx_ReceiveToIdle_IT(UART_HandleTypeDef *h, uint8_t *d, uint16_t n) {
  if (!h) return HAL_ERROR;
  int idle = h->RxState == HAL_UART_STATE_READY;           /* a busy handle keeps its plain receive */
  if (idle) FR_SET_RECEPTION(h);
  HAL_StatusTypeDef s = HAL_UART_Receive_IT(h, d, n);
  if (s != HAL_OK && idle) FR_CLR_RECEPTION(h);
  return s;
}
__attribute__((weak)) HAL_StatusTypeDef HAL_UARTEx_ReceiveToIdle_DMA(UART_HandleTypeDef *h, uint8_t *d, uint16_t n) {
  if (!h) return HAL_ERROR;
  int idle = h->RxState == HAL_UART_STATE_READY;
  if (idle) FR_SET_RECEPTION(h);
  HAL_StatusTypeDef s = HAL_UART_Receive_DMA(h, d, n);
  if (s != HAL_OK && idle) FR_CLR_RECEPTION(h);
  return s;
}

/* ---- RTC wake-up timer, tamper and time stamp: not supported ---- */
#ifndef __MSPM0L2228__   /* the L2228 has them in stm32_hal_lp_l2228.inc */
HAL_StatusTypeDef HAL_RTCEx_SetWakeUpTimer_IT(RTC_HandleTypeDef *h, uint32_t c, uint32_t k) { (void)h; (void)c; (void)k; return HAL_ERROR; }
HAL_StatusTypeDef HAL_RTCEx_SetWakeUpTimer(RTC_HandleTypeDef *h, uint32_t c, uint32_t k) { (void)h; (void)c; (void)k; return HAL_ERROR; }
HAL_StatusTypeDef HAL_RTCEx_DeactivateWakeUpTimer(RTC_HandleTypeDef *h) { (void)h; return HAL_OK; }
HAL_StatusTypeDef HAL_RTCEx_SetTamper_IT(RTC_HandleTypeDef *h, void *t) { (void)h; (void)t; return HAL_ERROR; }
HAL_StatusTypeDef HAL_RTCEx_DeactivateTamper(RTC_HandleTypeDef *h, uint32_t t) { (void)h; (void)t; return HAL_OK; }
HAL_StatusTypeDef HAL_RTCEx_SetTimeStamp_IT(RTC_HandleTypeDef *h, uint32_t e, uint32_t p) { (void)h; (void)e; (void)p; return HAL_ERROR; }
HAL_StatusTypeDef HAL_RTCEx_DeactivateTimeStamp(RTC_HandleTypeDef *h) { (void)h; return HAL_OK; }
HAL_StatusTypeDef HAL_RTCEx_GetTimeStamp(RTC_HandleTypeDef *h, RTC_TimeTypeDef *t, RTC_DateTypeDef *d, uint32_t f) { (void)h; (void)t; (void)d; (void)f; return HAL_ERROR; }
void HAL_RTCEx_TamperIRQHandler(RTC_HandleTypeDef *h) { (void)h; }
void HAL_RTCEx_TimeStampIRQHandler(RTC_HandleTypeDef *h) { (void)h; }
void HAL_RTCEx_WakeUpTimerIRQHandler(RTC_HandleTypeDef *h) { (void)h; }
__weak void HAL_RTCEx_WakeUpTimerEventCallback(RTC_HandleTypeDef *h) { (void)h; }
__weak void HAL_RTCEx_TimeStampEventCallback(RTC_HandleTypeDef *h) { (void)h; }
__weak void HAL_RTCEx_Tamper1EventCallback(RTC_HandleTypeDef *h) { (void)h; }
#endif

/* ---- PWR, SYSCFG, flash option bytes (never written) ---- */
HAL_StatusTypeDef HAL_PWR_ConfigPVD(void *c) { (void)c; return HAL_OK; }
__weak void HAL_PWR_PVDCallback(void) { }
void HAL_SYSCFG_StrobeDBattpinsConfig(uint32_t p) { (void)p; }
#ifndef FR_COMPANION_AM13   /* the companion has its own empty MSI PLL calls (st_am13_periph.c) */
/* VREFBUF: built in stm32_hal_vrefbuf.inc (inside stm32_hal_mspm0.c) when the program calls a VREFBUF name (build.sh passes FR_WANT_VREFBUF). A build without that flag, which no program of
   its own can be, keeps the old bodies: the enable is an error and the rest do nothing. The M33's ADC always reads its own 2.5 V reference, so there the 2.5 V scale is already what the ADC uses. */
#ifndef FR_WANT_VREFBUF
#ifdef __MSPM33C321A__
static uint32_t g_vb_scale_m33;
HAL_StatusTypeDef HAL_SYSCFG_EnableVREFBUF(void) { return FR_VREFBUF_MV(g_vb_scale_m33) == 2500u ? HAL_OK : HAL_ERROR; }   /* HAL_ADC_Init turns the 2.5 V reference on; other scales have no equivalent */
void HAL_SYSCFG_VREFBUF_VoltageScalingConfig(uint32_t s) { g_vb_scale_m33 = s; }
#else
HAL_StatusTypeDef HAL_SYSCFG_EnableVREFBUF(void) { return HAL_ERROR; }
void HAL_SYSCFG_VREFBUF_VoltageScalingConfig(uint32_t s) { (void)s; }
#endif
void HAL_SYSCFG_DisableVREFBUF(void) { }
void HAL_SYSCFG_VREFBUF_TrimmingConfig(uint32_t t) { (void)t; }
void HAL_SYSCFG_VREFBUF_HighImpedanceConfig(uint32_t m) { (void)m; }
#endif
/* MSI PLL mode (STM32L4): ST locks the MSI to the 32.768 kHz crystal. The SYSOSC has no lock to a crystal and the layer runs the nearest SYSOSC clock whatever MSI range was asked (CLOCKS.md), so only the accuracy differs. */
void HAL_RCCEx_EnableMSIPLLMode(void) { }
void HAL_RCCEx_DisableMSIPLLMode(void) { }
#endif
HAL_StatusTypeDef HAL_FLASH_OB_Launch(void) { return HAL_ERROR; }
HAL_StatusTypeDef HAL_FLASH_OB_Lock(void) { return HAL_OK; }
HAL_StatusTypeDef HAL_FLASH_OB_Unlock(void) { return HAL_OK; }
HAL_StatusTypeDef HAL_FLASHEx_OBProgram(void *i) { (void)i; return HAL_ERROR; }          /* the layer never writes the boot configuration area */
void HAL_FLASHEx_OBGetConfig(void *i) { (void)i; }
HAL_StatusTypeDef HAL_FLASHEx_Erase_IT(FLASH_EraseInitTypeDef *e) { uint32_t pe; HAL_StatusTypeDef s = HAL_FLASHEx_Erase(e, &pe); if (s == HAL_OK) HAL_FLASH_EndOfOperationCallback(0); else HAL_FLASH_OperationErrorCallback(pe); return s; }
HAL_StatusTypeDef HAL_FLASH_Program_IT(uint32_t t, uint32_t a, uint64_t d) { HAL_StatusTypeDef s = HAL_FLASH_Program(t, a, d); if (s == HAL_OK) HAL_FLASH_EndOfOperationCallback(a); else HAL_FLASH_OperationErrorCallback(a); return s; }
void HAL_FLASH_IRQHandler(void) { }
__weak void HAL_FLASH_EndOfOperationCallback(uint32_t v) { (void)v; }
__weak void HAL_FLASH_OperationErrorCallback(uint32_t v) { (void)v; }
#ifndef __MSPM0L2228__
#ifdef FR_COMPANION_AM13
HAL_StatusTypeDef HAL_PWREx_EnterSTOP2Mode(uint8_t e) { (void)e; __WFI(); return HAL_OK; }
HAL_StatusTypeDef HAL_PWREx_EnterSHUTDOWNMode(void) { __WFI(); return HAL_OK; }
#else
HAL_StatusTypeDef HAL_PWREx_EnterSTOP2Mode(uint8_t e) { (void)e; DL_SYSCTL_setPowerPolicySTOP2(); __WFI(); return HAL_OK; }
HAL_StatusTypeDef HAL_PWREx_EnterSHUTDOWNMode(void) { DL_SYSCTL_setPowerPolicySHUTDOWN(); __WFI(); return HAL_OK; }
#endif
#endif


/* ---- WWDG on WWDT1 (the companion for the LP-AM13E230 has none: st_am13_extra.c) ---- */
#ifndef FR_COMPANION_AM13
#ifdef __MSPM33C321A__
#define WWDT1 WWDT0   /* the MSPM33 has one window watchdog, WWDT0 */
#endif
__weak void HAL_WWDG_MspInit(WWDG_HandleTypeDef *h) { (void)h; }
__weak void HAL_WWDG_EarlyWakeupCallback(WWDG_HandleTypeDef *h) { (void)h; }
void HAL_WWDG_IRQHandler(WWDG_HandleTypeDef *h) { (void)h; }
HAL_StatusTypeDef HAL_WWDG_Init(WWDG_HandleTypeDef *h) {
  HAL_WWDG_MspInit(h);
  DL_WWDT_reset(WWDT1); DL_WWDT_enablePower(WWDT1); delay_cycles(FR_PWREN_CYCLES);
  /* ST counts down from Counter (64 to 127) at PCLK / 4096 / prescaler; here the period is a power of two of the 32.768 kHz clock, fixed at 2^15 */
  DL_WWDT_initWatchdogMode(WWDT1, DL_WWDT_CLOCK_DIVIDE_1, DL_WWDT_TIMER_PERIOD_15_BITS, DL_WWDT_STOP_IN_SLEEP, DL_WWDT_WINDOW_PERIOD_0, DL_WWDT_WINDOW_PERIOD_0);
  return HAL_OK;
}
HAL_StatusTypeDef HAL_WWDG_Refresh(WWDG_HandleTypeDef *h) { (void)h; DL_WWDT_restart(WWDT1); return HAL_OK; }
#endif

/* ---- DAC12 ---- */
#ifdef FR_WANT_VREFBUF
extern uint32_t fr_vref_dac_src(void);   /* stm32_hal_vrefbuf.inc: the VREF+ pad while the VREFBUF call has the internal reference on */
#define FR_DAC_REF ((DL_DAC12_VREF_SOURCE)fr_vref_dac_src())
#else
#define FR_DAC_REF DL_DAC12_VREF_SOURCE_VDDA_VSSA
#endif
#ifdef DAC0_BASE   /* DAC0 itself is a pointer variable in the device header, not a macro: test the base address */
__weak void HAL_DAC_MspInit(DAC_HandleTypeDef *h) { (void)h; }
HAL_StatusTypeDef HAL_DAC_Init(DAC_HandleTypeDef *h) { HAL_DAC_MspInit(h); DL_DAC12_reset(DAC0); DL_DAC12_enablePower(DAC0); delay_cycles(FR_PWREN_CYCLES); h->State = 1; return HAL_OK; }
HAL_StatusTypeDef HAL_DAC_DeInit(DAC_HandleTypeDef *h) { (void)h; DL_DAC12_disable(DAC0); return HAL_OK; }
HAL_StatusTypeDef HAL_DAC_ConfigChannel(DAC_HandleTypeDef *h, DAC_ChannelConfTypeDef *c, uint32_t ch) {
  (void)h; (void)c; (void)ch;
  DL_DAC12_Config cfg = { .outputEnable = DL_DAC12_OUTPUT_ENABLED, .resolution = DL_DAC12_RESOLUTION_12BIT, .representation = DL_DAC12_REPRESENTATION_BINARY,
    .voltageReferenceSource = FR_DAC_REF, .amplifierSetting = DL_DAC12_AMP_ON, .fifoEnable = DL_DAC12_FIFO_DISABLED,
    .fifoTriggerSource = DL_DAC12_FIFO_TRIGGER_HWTRIG0, .dmaTriggerEnable = DL_DAC12_DMA_TRIGGER_DISABLED, .dmaTriggerThreshold = DL_DAC12_FIFO_THRESHOLD_ONE_QTR_EMPTY,
    .sampleTimeGeneratorEnable = DL_DAC12_SAMPLETIMER_DISABLE, .sampleRate = DL_DAC12_SAMPLES_PER_SECOND_500 };
  DL_DAC12_init(DAC0, &cfg);
  DL_GPIO_initPeripheralAnalogFunction(IOMUX_PINCM37);   /* PA15, the DAC0 output pad (J3 pin 30 on the LP-MSPM0G3519) */
  return HAL_OK;
}
HAL_StatusTypeDef HAL_DAC_Start(DAC_HandleTypeDef *h, uint32_t ch) { (void)h; (void)ch; DL_DAC12_enable(DAC0); return HAL_OK; }
HAL_StatusTypeDef HAL_DAC_Stop(DAC_HandleTypeDef *h, uint32_t ch) { (void)h; (void)ch; DL_DAC12_disable(DAC0); return HAL_OK; }
static uint32_t dac12_last;
HAL_StatusTypeDef HAL_DAC_SetValue(DAC_HandleTypeDef *h, uint32_t ch, uint32_t align, uint32_t data) {
  (void)h; (void)ch;
  dac12_last = align == DAC_ALIGN_12B_L ? (data >> 4) & 0xFFFu : align == DAC_ALIGN_8B_R ? (data & 0xFFu) << 4 : data & 0xFFFu;   /* ST's 8-bit right-aligned value is the top 8 bits of the 12-bit code */
  DL_DAC12_output12(DAC0, dac12_last); return HAL_OK; }
uint32_t HAL_DAC_GetValue(DAC_HandleTypeDef *h, uint32_t ch) { (void)h; (void)ch; return dac12_last; }
#elif defined(__MSPM0G5187__)
#include "stm32_hal_dac_g5187.inc"   /* the 8-bit DAC inside COMP0, output on PA11 */
#else
/* This chip has no DAC and no stand-in for one: the calls return HAL_ERROR, as for every block the chip lacks. */
__weak void HAL_DAC_MspInit(DAC_HandleTypeDef *h) { (void)h; }
HAL_StatusTypeDef HAL_DAC_Init(DAC_HandleTypeDef *h) { (void)h; return HAL_ERROR; }
HAL_StatusTypeDef HAL_DAC_DeInit(DAC_HandleTypeDef *h) { (void)h; return HAL_ERROR; }
HAL_StatusTypeDef HAL_DAC_ConfigChannel(DAC_HandleTypeDef *h, DAC_ChannelConfTypeDef *c, uint32_t ch) { (void)h; (void)c; (void)ch; return HAL_ERROR; }
HAL_StatusTypeDef HAL_DAC_Start(DAC_HandleTypeDef *h, uint32_t ch) { (void)h; (void)ch; return HAL_ERROR; }
HAL_StatusTypeDef HAL_DAC_Stop(DAC_HandleTypeDef *h, uint32_t ch) { (void)h; (void)ch; return HAL_ERROR; }
HAL_StatusTypeDef HAL_DAC_SetValue(DAC_HandleTypeDef *h, uint32_t ch, uint32_t a, uint32_t d) { (void)h; (void)ch; (void)a; (void)d; return HAL_ERROR; }
uint32_t HAL_DAC_GetValue(DAC_HandleTypeDef *h, uint32_t ch) { (void)h; (void)ch; return 0; }
#endif
HAL_StatusTypeDef HAL_DAC_Start_DMA(DAC_HandleTypeDef *h, uint32_t ch, uint32_t *d, uint32_t n, uint32_t a) { (void)h; (void)ch; (void)d; (void)n; (void)a; return HAL_ERROR; }
HAL_StatusTypeDef HAL_DAC_Stop_DMA(DAC_HandleTypeDef *h, uint32_t ch) { return HAL_DAC_Stop(h, ch); }
HAL_StatusTypeDef HAL_DACEx_SetUserTrimming(DAC_HandleTypeDef *h, DAC_ChannelConfTypeDef *c, uint32_t ch, uint32_t t) { (void)h; (void)c; (void)ch; (void)t; return HAL_OK; }
HAL_StatusTypeDef HAL_DACEx_TriangleWaveGenerate(DAC_HandleTypeDef *h, uint32_t ch, uint32_t a) { (void)h; (void)ch; (void)a; return HAL_ERROR; }
HAL_StatusTypeDef HAL_DACEx_NoiseWaveGenerate(DAC_HandleTypeDef *h, uint32_t ch, uint32_t a) { (void)h; (void)ch; (void)a; return HAL_ERROR; }
HAL_StatusTypeDef HAL_DACEx_DualSetValue(DAC_HandleTypeDef *h, uint32_t a, uint32_t d1, uint32_t d2) { (void)h; (void)a; (void)d1; (void)d2; return HAL_ERROR; }

/* ---- a few more no-effect forms found by the coverage run ---- */
void HAL_DAC_IRQHandler(DAC_HandleTypeDef *h) { (void)h; }
#if !defined(__MSPM0G5187__) || defined(__MSPM33C321A__)   /* the LP-MSPM0G5187 has the watchdog (stm32_hal_adc_g5187.inc) */
HAL_StatusTypeDef HAL_ADC_AnalogWDGConfig(ADC_HandleTypeDef *h, ADC_AnalogWDGConfTypeDef *c) { (void)h; (void)c; return HAL_ERROR; }
#endif          /* no analog watchdog call in the layer */
void HAL_RCCEx_GetPeriphCLKConfig(RCC_PeriphCLKInitTypeDef *p) { memset(p, 0, sizeof *p); }

/* ---- libc names TI's C library lacks (no symbol in its libc.a: only strnlen_s). Weak, so a project's own definition wins; a section nothing refers to is dropped from the image. ---- */
#ifndef strnlen
__attribute__((weak)) size_t strnlen(const char *s, size_t n) { size_t k = 0; while (k < n && s[k]) k++; return k; }
#endif
__attribute__((weak)) size_t strlcpy(char *dst, const char *src, size_t size) {
  size_t len = 0; while (src[len]) len++;                     /* the length the copy would need, as BSD's strlcpy returns it */
  if (size) { size_t k = len < size - 1 ? len : size - 1; for (size_t i = 0; i < k; i++) dst[i] = src[i]; dst[k] = 0; }
  return len;
}
__attribute__((weak)) char *strtok_r(char *s, const char *delim, char **save) {
  if (!s) s = *save;
  if (!s) return 0;
  while (*s && strchr(delim, *s)) s++;                        /* leading delimiters */
  if (!*s) { *save = s; return 0; }
  char *tok = s;
  while (*s && !strchr(delim, *s)) s++;
  if (*s) { *s = 0; *save = s + 1; } else *save = s;
  return tok;
}
