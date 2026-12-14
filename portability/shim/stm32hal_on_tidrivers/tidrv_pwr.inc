/* Power. The TI Drivers Power policy puts the chip in standby by itself whenever the FreeRTOS idle task runs and no peripheral holds a constraint.
 * HAL_PWR_EnterSLEEPMode, STOPMode and STANDBYMode (the shared bodies) wait for an interrupt with __WFI; inside a task that returns at the next tick or event,
 * and the idle task that follows is what enters standby. A program that expects a Stop call to hold the chip until a wake-up pin should sleep on an RTOS
 * object or HAL_Delay instead (HAL_Delay blocks the task, so the idle task runs). fr_standby_ms measures what the policy did. */

/* Standby evidence: the Power driver notifies a callback when the chip is about to enter standby; fr_standby_count(1) starts a count, (0) reads it. */
static Power_NotifyObj standby_obj; static volatile uint32_t standby_n; static uint8_t standby_reg;
static int standby_cb(unsigned int ev, uintptr_t evArg, uintptr_t clientArg) { (void)ev; (void)evArg; (void)clientArg; standby_n++; return Power_NOTIFYDONE; }
uint32_t fr_standby_count(int start) {
  if (!standby_reg) { Power_registerNotify(&standby_obj, PowerLPF3_ENTERING_STANDBY, standby_cb, 0); standby_reg = 1; }
  if (start) standby_n = 0;
  return standby_n;
}
