/* LP-MSPM0L2228: the first-use alarm of the main self-test's T14, repeated across software resets. Each boot does exactly what T14 does as the first RTC use of a boot
 * (HAL_RTC_Init, SetDate 2026-12-07, SetTime 23:59:58, alarm A at 00:00:00, HAL_Delay(2100), read) after a start-up delay that changes with the boot number, so the start lands
 * on a different phase of the RTC second each time. BKP_DR1 counts boots, DR2 passes, DR3 the failing boots as a bit mask, DR4 the magic. Prints one line per boot and a summary at boot N.
 * Rows: "R<n> rtc.first_use_alarm PASS|FAIL <detail>". Build: BOARD=mspm0l2228 build.sh rtc_alarm_boots_l2228 boards/mspm0l2228/selftest.syscfg test/rtc_alarm_boots_l2228.c -DUSE_HAL_DRIVER */
#include <stdio.h>
#include "ti_msp_dl_config.h"
#ifndef BOOTS
#define BOOTS 12
#endif
static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static RTC_HandleTypeDef hrtc;
static void out(const char *s) { HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }
static char line[200];
static volatile uint32_t alarm_n, alarm_tick;
void HAL_RTC_AlarmAEventCallback(RTC_HandleTypeDef *h) { (void)h; alarm_n++; alarm_tick = HAL_GetTick(); }
#define MAGIC 0xC0DE0A11u

int main(void) {
  SYSCFG_DL_init(); HAL_Init(); HAL_UART_Init(&huart);
  hrtc.Instance = RTC; hrtc.Init.HourFormat = RTC_HOURFORMAT_24;
  uint32_t boot = 0, pass = 0, mask = 0;
  /* the counters live in the RTC's scratchpad, which only this program touches; HAL_RTCEx_BKUPRead needs the RTC layer started, so HAL_RTC_Init first */
  HAL_RTC_Init(&hrtc);
  if (HAL_RTCEx_BKUPRead(&hrtc, RTC_BKP_DR4) == MAGIC) { boot = HAL_RTCEx_BKUPRead(&hrtc, RTC_BKP_DR1); pass = HAL_RTCEx_BKUPRead(&hrtc, RTC_BKP_DR2); mask = HAL_RTCEx_BKUPRead(&hrtc, RTC_BKP_DR3); }
  else { HAL_RTCEx_BKUPWrite(&hrtc, RTC_BKP_DR4, MAGIC); HAL_RTCEx_BKUPWrite(&hrtc, RTC_BKP_DR1, 0); HAL_RTCEx_BKUPWrite(&hrtc, RTC_BKP_DR2, 0); HAL_RTCEx_BKUPWrite(&hrtc, RTC_BKP_DR3, 0); }
  snprintf(line, sizeof line, "\r\nBOOT stm32-hal-on-mspm0 l2228-rtc-alarm-boots boot=%d\r\n", (int)boot); out(line);
  if (boot >= BOOTS) {
    snprintf(line, sizeof line, "R0 rtc.first_use_alarm_all_boots %s %d of %d boots passed, failing boots mask %x\r\n", pass == BOOTS ? "PASS" : "FAIL", (int)pass, (int)BOOTS, (int)mask); out(line);
    HAL_RTCEx_BKUPWrite(&hrtc, RTC_BKP_DR4, 0);
    for (;;) { HAL_Delay(2000); out("DONE\r\n"); }
  }
  HAL_Delay(3000u + boot * 83u);                        /* boot guard is not involved; this only moves the phase */
  RTC_TimeTypeDef tm = { 23, 59, 58, 0, 0, 0, 0, 0 }; RTC_DateTypeDef dt = { RTC_WEEKDAY_MONDAY, 12, 7, 26 }, d2;
  RTC_AlarmTypeDef al; memset(&al, 0, sizeof al); al.Alarm = RTC_ALARM_A; al.AlarmMask = RTC_ALARMMASK_DATEWEEKDAY;
  HAL_StatusTypeDef rd = HAL_RTC_SetDate(&hrtc, &dt, RTC_FORMAT_BIN), rt = HAL_RTC_SetTime(&hrtc, &tm, RTC_FORMAT_BIN);
  alarm_n = 0; uint32_t t0 = HAL_GetTick(); HAL_RTC_SetAlarm_IT(&hrtc, &al, RTC_FORMAT_BIN);
  HAL_Delay(2100);
  uint32_t seen = alarm_n, at = alarm_tick - t0;
  HAL_RTC_GetTime(&hrtc, &tm, RTC_FORMAT_BIN); HAL_RTC_GetDate(&hrtc, &d2, RTC_FORMAT_BIN);
  int ok = rd == HAL_OK && rt == HAL_OK && tm.Hours == 0 && tm.Minutes == 0 && tm.Seconds <= 1 && d2.Date == 8 && seen == 1;
  snprintf(line, sizeof line, "R%d rtc.first_use_alarm %s %02d:%02d:%02d date %d, alarm callbacks %d at %d ms (set %d/%d)\r\n", (int)boot + 1, ok ? "PASS" : "FAIL", tm.Hours, tm.Minutes, tm.Seconds, (int)d2.Date, (int)seen, (int)(seen ? at : 0), (int)rd, (int)rt); out(line);
  HAL_RTCEx_BKUPWrite(&hrtc, RTC_BKP_DR1, boot + 1); HAL_RTCEx_BKUPWrite(&hrtc, RTC_BKP_DR2, pass + (ok ? 1u : 0u)); HAL_RTCEx_BKUPWrite(&hrtc, RTC_BKP_DR3, mask | (ok ? 0u : 1u << boot));
#ifdef FRESH
  HAL_RTC_DeInit(&hrtc);                                /* the next boot's HAL_RTC_Init finds no calendar and writes ST's reset date, as on a first boot after a flash */
#endif
  HAL_Delay(50); HAL_NVIC_SystemReset();
  for (;;) { }
}
