/* IWDG and WWDG on the TI Drivers Watchdog. Once started the chip's watchdog cannot be stopped, as ST's IWDG cannot.
 * IWDG timeout = Prescaler * (Reload + 1) / 32 kHz, WWDG timeout = 4096 * Prescaler * (Counter - 63) / the 96 MHz core clock: both become milliseconds for
 * Watchdog_setReload. A reset happens when HAL_IWDG_Refresh or HAL_WWDG_Refresh is not called in time. */
static Watchdog_Handle g_wdt;
static const uint8_t ti_wdt_idx[] = { FR_TI_WATCHDOG_LIST };
static HAL_StatusTypeDef wdt_start(uint32_t ms) {
  if (!FR_N_WATCHDOG) return HAL_ERROR;
  Watchdog_init();
  if (!g_wdt) { Watchdog_Params p; Watchdog_Params_init(&p); p.resetMode = Watchdog_RESET_ON; p.callbackFxn = NULL; g_wdt = Watchdog_open(ti_wdt_idx[0], &p); }
  if (!g_wdt) return HAL_ERROR;
  if (!ms) ms = 1u;
  Watchdog_setReload(g_wdt, Watchdog_convertMsToTicks(g_wdt, ms));
  Watchdog_clear(g_wdt); return HAL_OK;
}
HAL_StatusTypeDef HAL_IWDG_Init(IWDG_HandleTypeDef *h) {
  uint32_t ms = (uint32_t)((uint64_t)h->Init.Prescaler * (h->Init.Reload + 1u) * 1000u / 32000u);
  return wdt_start(ms);
}
HAL_StatusTypeDef HAL_IWDG_Refresh(IWDG_HandleTypeDef *h) { (void)h; if (!g_wdt) return HAL_ERROR; Watchdog_clear(g_wdt); return HAL_OK; }
__weak void HAL_WWDG_MspInit(WWDG_HandleTypeDef *h) { (void)h; }
__weak void HAL_WWDG_EarlyWakeupCallback(WWDG_HandleTypeDef *h) { (void)h; }
void HAL_WWDG_IRQHandler(WWDG_HandleTypeDef *h) { (void)h; }
HAL_StatusTypeDef HAL_WWDG_Init(WWDG_HandleTypeDef *h) {
  uint32_t presc = tc_wwdg_div(h->Init.Prescaler);                    /* ST's WWDG_PRESCALER_n carries its exponent in bits 9:7 */
  if (!presc) return HAL_ERROR;
  if (h->Init.Window != 0u && h->Init.Window < h->Init.Counter) return HAL_ERROR;     /* a closed window (refresh refused while the counter is above Window) is not built: say so, do not ignore it */
  HAL_WWDG_MspInit(h);
  uint32_t cnt = h->Init.Counter > 63u ? h->Init.Counter - 63u : 1u;
  return wdt_start((uint32_t)((uint64_t)4096u * presc * cnt * 1000u / FR_CPUCLK_HZ));
}
HAL_StatusTypeDef HAL_WWDG_Refresh(WWDG_HandleTypeDef *h) { (void)h; if (!g_wdt) return HAL_ERROR; Watchdog_clear(g_wdt); return HAL_OK; }
