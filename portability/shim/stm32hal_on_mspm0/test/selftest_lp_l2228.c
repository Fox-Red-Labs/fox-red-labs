/* Low power and RTC on the LP-MSPM0L2228, written against ST's HAL names. Prints one line per row ("T<n> <row> PASS|FAIL <detail>").
 * Needs no wire: every wake-up comes from a chip-internal source (the RTC wake-up timer, an RTC alarm) and the tamper and
 * time-stamp events are forced through the chip's own tamper I/O. The program keeps its stage in backup registers because STANDBY
 * restarts it, as on an ST chip. Expectations: EXPECTATION-l2228-2026-12-08.txt. */
#include <stdio.h>
#include "ti_msp_dl_config.h"

static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static RTC_HandleTypeDef hrtc;
/* Each boot ends with one line "COUNT boot=<k> of <n> pass=<p> fail=<f> skip=<s>": the rows this boot printed, counted as check_selftest.py counts them (a line with the word PASS, FAIL or SKIP in it). The checker holds the log to it. */
static unsigned n_p, n_f, n_s;
static void out(const char *s) { n_p += strstr(s, " PASS ") != 0; n_f += strstr(s, " FAIL ") != 0; n_s += strstr(s, " SKIP ") != 0; HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }
static void count_line(int k, int n) { char b[80]; snprintf(b, sizeof b, "COUNT boot=%d of %d pass=%d fail=%d skip=%d\r\n", k, n, (int)n_p, (int)n_f, (int)n_s); out(b); }
static char line[256];
#define REPORT(n, row, ok, ...) do { int l = snprintf(line, sizeof line, "T%d %s %s ", n, row, (ok) ? "PASS" : "FAIL"); \
  l += snprintf(line + l, sizeof line - l, __VA_ARGS__); snprintf(line + l, sizeof line - l, "\r\n"); out(line); } while (0)

static volatile uint32_t alarm_n, wut_n, ts_n, tamp_n;
void HAL_RTC_AlarmAEventCallback(RTC_HandleTypeDef *h) { (void)h; alarm_n++; }
void HAL_RTCEx_WakeUpTimerEventCallback(RTC_HandleTypeDef *h) { (void)h; wut_n++; }
void HAL_RTCEx_TimeStampEventCallback(RTC_HandleTypeDef *h) { (void)h; ts_n++; }
void HAL_RTCEx_Tamper1EventCallback(RTC_HandleTypeDef *h) { (void)h; tamp_n++; }

static uint32_t tod(void) { RTC_TimeTypeDef t; RTC_DateTypeDef d; HAL_RTC_GetTime(&hrtc, &t, RTC_FORMAT_BIN); HAL_RTC_GetDate(&hrtc, &d, RTC_FORMAT_BIN); return (uint32_t)t.Hours * 3600u + t.Minutes * 60u + t.Seconds; }
static void settime(uint8_t h, uint8_t m, uint8_t s) { RTC_TimeTypeDef t = { h, m, s, 0, 0, 0, 0, 0 }; HAL_RTC_SetTime(&hrtc, &t, RTC_FORMAT_BIN); }
static void setdate(uint8_t y, uint8_t mo, uint8_t d, uint8_t wd) { RTC_DateTypeDef dt = { wd, mo, d, y }; HAL_RTC_SetDate(&hrtc, &dt, RTC_FORMAT_BIN); }
/* ms on the host-visible HAL tick across a block, and seconds on the RTC */
static void wut_start_s(uint32_t secs) { HAL_RTCEx_SetWakeUpTimer_IT(&hrtc, secs - 1u, RTC_WAKEUPCLOCK_CK_SPRE_16BITS); }
#define STAGE_MAGIC 0xC0DE0001u   /* BKP_DR4: this program's own stage record is valid */
#define BKP_STAGE RTC_BKP_DR1
#define BKP_T0 RTC_BKP_DR2
#define BKP_DATE RTC_BKP_DR3
#define BKP_MAGIC RTC_BKP_DR4

int main(void) {
  SYSCFG_DL_init(); HAL_Init();
  HAL_UART_Init(&huart);
  hrtc.Instance = RTC; hrtc.Init.HourFormat = RTC_HOURFORMAT_24;
  HAL_RTC_Init(&hrtc);
  uint32_t cause = fr_pwr_reset_cause();
  int sb = __HAL_PWR_GET_FLAG(PWR_FLAG_SB) != 0;
  char b[160]; RTC_TimeTypeDef bt; RTC_DateTypeDef bd; HAL_RTC_GetTime(&hrtc, &bt, RTC_FORMAT_BIN); HAL_RTC_GetDate(&hrtc, &bd, RTC_FORMAT_BIN);
  snprintf(b, sizeof b, "\r\nBOOT stm32-hal-on-mspm0 l2228-lp reset_cause=0x%x SB=%d rtc=20%02d-%02d-%02d %02d:%02d:%02d\r\n", (unsigned)cause, sb, bd.Year, bd.Month, bd.Date, bt.Hours, bt.Minutes, bt.Seconds); out(b);
  if (HAL_RTCEx_BKUPRead(&hrtc, BKP_MAGIC) == STAGE_MAGIC && HAL_RTCEx_BKUPRead(&hrtc, BKP_STAGE) == 12u && cause == DL_SYSCTL_RESET_CAUSE_CPURST_SW_TRIGGERED) goto after_reset;
  if (sb && HAL_RTCEx_BKUPRead(&hrtc, BKP_MAGIC) == STAGE_MAGIC && HAL_RTCEx_BKUPRead(&hrtc, BKP_STAGE) == 10u) goto after_standby;

  /* T13 and T14 (printed first): the first power entry with the HAL tick suspended must neither hang on the boot guard nor accept a wake-up setting ST does not have */
  {
    HAL_StatusTypeDef bad_clock = HAL_RTCEx_SetWakeUpTimer_IT(&hrtc, 10u, 0x1234u), bad_count = HAL_RTCEx_SetWakeUpTimer_IT(&hrtc, 0x10000u, RTC_WAKEUPCLOCK_CK_SPRE_16BITS);
    HAL_StatusTypeDef good = HAL_RTCEx_SetWakeUpTimer_IT(&hrtc, 1023u, RTC_WAKEUPCLOCK_RTCCLK_DIV16);   /* 0.5 s on the LFCLK timer: wakes SLEEP */
    HAL_SuspendTick(); wut_n = 0; HAL_PWR_EnterSLEEPMode(PWR_MAINREGULATOR_ON, PWR_SLEEPENTRY_WFI); HAL_ResumeTick(); HAL_RTCEx_DeactivateWakeUpTimer(&hrtc);
    REPORT(13, "rtc.wakeup_arguments_checked", bad_clock == HAL_ERROR && bad_count == HAL_ERROR && good == HAL_OK, "unknown clock value %d, counter 0x10000 %d (HAL_ERROR is 1), valid setting %d", (int)bad_clock, (int)bad_count, (int)good);
    REPORT(14, "pwr.sleep_with_tick_suspended_returns", wut_n >= 1, "the first SLEEP entry came back with the HAL tick suspended (the boot guard counted its own milliseconds); %d wake-up callback(s)", (int)wut_n);
  }
  /* T1 set and read back, binary and BCD */
  {
    RTC_TimeTypeDef t = { 10, 20, 30, 0, 0, 0, 0, 0 }, g; RTC_DateTypeDef d = { RTC_WEEKDAY_TUESDAY, 12, 8, 26 }, gd;
    HAL_RTC_SetDate(&hrtc, &d, RTC_FORMAT_BIN); HAL_RTC_SetTime(&hrtc, &t, RTC_FORMAT_BIN);
    HAL_RTC_GetTime(&hrtc, &g, RTC_FORMAT_BIN); HAL_RTC_GetDate(&hrtc, &gd, RTC_FORMAT_BIN);
    int ok1 = g.Hours == 10 && g.Minutes == 20 && g.Seconds >= 30 && g.Seconds <= 31 && gd.Year == 26 && gd.Month == 12 && gd.Date == 8 && gd.WeekDay == RTC_WEEKDAY_TUESDAY;
    RTC_TimeTypeDef tb = { 0x23, 0x45, 0x10, 0, 0, 0, 0, 0 }, gb; RTC_DateTypeDef db = { RTC_WEEKDAY_FRIDAY, 0x01, 0x30, 0x27 }, gdb;
    HAL_RTC_SetDate(&hrtc, &db, RTC_FORMAT_BCD); HAL_RTC_SetTime(&hrtc, &tb, RTC_FORMAT_BCD);
    HAL_RTC_GetTime(&hrtc, &gb, RTC_FORMAT_BCD); HAL_RTC_GetDate(&hrtc, &gdb, RTC_FORMAT_BCD);
    int ok2 = gb.Hours == 0x23 && gb.Minutes == 0x45 && (gb.Seconds == 0x10 || gb.Seconds == 0x11) && gdb.Year == 0x27 && gdb.Month == 0x01 && gdb.Date == 0x30 && gdb.WeekDay == RTC_WEEKDAY_FRIDAY;
    REPORT(1, "rtc.set_get_bin_bcd", ok1 && ok2, "bin %02d:%02d:%02d 20%02d-%02d-%02d wd %d; bcd %02x:%02x:%02x 20%02x-%02x-%02x wd %d", g.Hours, g.Minutes, g.Seconds, gd.Year, gd.Month, gd.Date, gd.WeekDay, gb.Hours, gb.Minutes, gb.Seconds, gdb.Year, gdb.Month, gdb.Date, gdb.WeekDay);
  }
  /* T2 GetDate follows GetTime: the date stays the one GetTime saw until GetDate reads it */
  {
    RTC_TimeTypeDef t; RTC_DateTypeDef d1, d2;
    setdate(26, 12, 31, RTC_WEEKDAY_THURSDAY); settime(23, 59, 58);
    HAL_RTC_GetTime(&hrtc, &t, RTC_FORMAT_BIN); HAL_Delay(3000); HAL_RTC_GetDate(&hrtc, &d1, RTC_FORMAT_BIN); HAL_RTC_GetDate(&hrtc, &d2, RTC_FORMAT_BIN);
    REPORT(2, "rtc.getdate_after_gettime", d1.Year == 26 && d1.Month == 12 && d1.Date == 31 && d2.Year == 27 && d2.Month == 1 && d2.Date == 1, "time seen %02d:%02d:%02d; GetDate after 3 s: 20%02d-%02d-%02d; a second GetDate: 20%02d-%02d-%02d", t.Hours, t.Minutes, t.Seconds, d1.Year, d1.Month, d1.Date, d2.Year, d2.Month, d2.Date);
  }
  /* T3 the calendar runs against the HAL tick, and a leap day */
  {
    setdate(28, 2, 28, RTC_WEEKDAY_MONDAY); settime(23, 59, 59); uint32_t t0 = HAL_GetTick(); uint32_t a = tod(); HAL_Delay(2300); uint32_t bb = tod(); uint32_t dt = HAL_GetTick() - t0;
    RTC_DateTypeDef d; RTC_TimeTypeDef t; HAL_RTC_GetTime(&hrtc, &t, RTC_FORMAT_BIN); HAL_RTC_GetDate(&hrtc, &d, RTC_FORMAT_BIN);
    uint32_t el = (bb + 86400u - a) % 86400u;
    REPORT(3, "rtc.runs_and_leap_day", el == 2 && d.Year == 28 && d.Month == 2 && d.Date == 29, "RTC counted %d s over %d ms of HAL ticks (read %d then %d s of day); date now 20%02d-%02d-%02d", (int)el, (int)dt, (int)a, (int)bb, d.Year, d.Month, d.Date);
  }
  /* T4 alarm A, 3 s ahead */
  {
    setdate(26, 12, 8, RTC_WEEKDAY_TUESDAY); settime(12, 0, 0);
    RTC_AlarmTypeDef al; memset(&al, 0, sizeof al); al.AlarmTime.Hours = 12; al.AlarmTime.Minutes = 0; al.AlarmTime.Seconds = 3; al.Alarm = RTC_ALARM_A; al.AlarmMask = RTC_ALARMMASK_DATEWEEKDAY;
    alarm_n = 0; uint32_t t0 = HAL_GetTick(); HAL_RTC_SetAlarm_IT(&hrtc, &al, RTC_FORMAT_BIN);
    while (!alarm_n && HAL_GetTick() - t0 < 6000) { }
    uint32_t dt = HAL_GetTick() - t0; HAL_Delay(1500); HAL_RTC_DeactivateAlarm(&hrtc, RTC_ALARM_A);
    REPORT(4, "rtc.alarm_a_it", alarm_n >= 1 && alarm_n <= 2 && dt >= 2000 && dt <= 4100, "first callback after %d ms; %d callbacks in the next 1.5 s window (a masked-date alarm that is not cleared repeats only at the next 12:00:03, so 1 expected)", (int)dt, (int)alarm_n);
  }
  /* T5 wake-up timer: 1 s form and the sub-second form */
  {
    wut_n = 0; uint32_t t0 = HAL_GetTick(); wut_start_s(1); while (wut_n < 3 && HAL_GetTick() - t0 < 6000) { } uint32_t dt = HAL_GetTick() - t0; HAL_RTCEx_DeactivateWakeUpTimer(&hrtc);
    wut_n = 0; t0 = HAL_GetTick(); HAL_RTCEx_SetWakeUpTimer_IT(&hrtc, 1023u, RTC_WAKEUPCLOCK_RTCCLK_DIV16);   /* (1023 + 1) * 16 / 32768 = 0.5 s */
    while (wut_n < 4 && HAL_GetTick() - t0 < 4000) { } uint32_t dt2 = HAL_GetTick() - t0; HAL_RTCEx_DeactivateWakeUpTimer(&hrtc);
    REPORT(5, "rtc.wakeup_timer", dt >= 2000 && dt <= 3100 && dt2 >= 1900 && dt2 <= 2100, "3 callbacks of the 1 s form took %d ms; 4 of the 0.5 s form took %d ms", (int)dt, (int)dt2);
  }
  /* T6 SLEEP returns on the next tick */
  { uint32_t t0 = HAL_GetTick(); uint32_t n = 0; for (int i = 0; i < 20; i++) { uint32_t a = HAL_GetTick(); HAL_PWR_EnterSLEEPMode(PWR_MAINREGULATOR_ON, PWR_SLEEPENTRY_WFI); n += HAL_GetTick() - a; }
    REPORT(6, "pwr.sleep_wakes_on_tick", n <= 40 && HAL_GetTick() - t0 < 100, "20 sleeps took %d ms in all", (int)(HAL_GetTick() - t0)); }
  /* T7 STOP0, STOP1, STOP2 with a 2 s wake-up timer */
  {
    const char *nm[3] = { "STOP0", "STOP1", "STOP2" }; uint32_t el[3] = { 0, 0, 0 }; int ok = 1;
    for (int i = 0; i < 3; i++) {
      settime(12, 0, 5); wut_n = 0; HAL_RTCEx_SetWakeUpTimer_IT(&hrtc, 4095u, RTC_WAKEUPCLOCK_RTCCLK_DIV16); uint32_t a = tod();   /* (4095 + 1) * 16 / 32768 = 2.000 s */
      char m[80]; snprintf(m, sizeof m, "before %s\r\n", nm[i]); out(m);
      if (i == 0) HAL_PWR_EnterSTOPMode(PWR_MAINREGULATOR_ON, PWR_STOPENTRY_WFI); else if (i == 1) HAL_PWREx_EnterSTOP1Mode(PWR_STOPENTRY_WFI); else HAL_PWREx_EnterSTOP2Mode(PWR_STOPENTRY_WFI);
      uint32_t bb = tod(); HAL_RTCEx_DeactivateWakeUpTimer(&hrtc); el[i] = bb - a; if (el[i] < 1 || el[i] > 3 || !wut_n) ok = 0;
      snprintf(m, sizeof m, "after %s\r\n", nm[i]); out(m);
    }
    REPORT(7, "pwr.stop_modes", ok, "RTC seconds asleep (wake-up timer 2.000 s): STOP0 %d, STOP1 %d, STOP2 %d; current not measured", (int)el[0], (int)el[1], (int)el[2]);
  }
  /* T8 backup registers: values for the reset test below */
  HAL_RTCEx_BKUPWrite(&hrtc, RTC_BKP_DR5, 0x5A5A1234u); HAL_RTCEx_BKUPWrite(&hrtc, RTC_BKP_DR9, 0xA5A5A5A5u);
  REPORT(8, "rtc.backup_registers_write", HAL_RTCEx_BKUPRead(&hrtc, RTC_BKP_DR5) == 0x5A5A1234u && HAL_RTCEx_BKUPRead(&hrtc, RTC_BKP_DR9) == 0xA5A5A5A5u, "DR5 %08x DR9 %08x (DR0 to DR6 are the chip's VBAT scratchpad, DR7 and up RAM)", (unsigned)HAL_RTCEx_BKUPRead(&hrtc, RTC_BKP_DR5), (unsigned)HAL_RTCEx_BKUPRead(&hrtc, RTC_BKP_DR9));
  /* T9 tamper 1 and time stamp, forced through the chip's tamper I/O */
  {
    RTC_TamperTypeDef tp; memset(&tp, 0, sizeof tp); tp.Tamper = RTC_TAMPER_1; tp.Interrupt = RTC_TAMPER1_INTERRUPT; tamp_n = 0; ts_n = 0;
    HAL_RTCEx_SetTamper_IT(&hrtc, &tp); HAL_RTCEx_SetTimeStamp_IT(&hrtc, RTC_TIMESTAMPEDGE_RISING, RTC_TIMESTAMPPIN_DEFAULT);
    settime(14, 30, 0); HAL_Delay(100); uint32_t raw0 = DL_RTC_A_getRawInterruptStatus(RTC_A, DL_RTC_A_INTERRUPT_TSEVT), en0 = DL_RTC_A_getEnabledInterrupts(RTC_A, DL_RTC_A_INTERRUPT_TSEVT); fr_rtc_force_event(0); uint32_t raw1 = DL_RTC_A_getRawInterruptStatus(RTC_A, DL_RTC_A_INTERRUPT_TSEVT); HAL_Delay(100); uint32_t n1 = tamp_n; char dbg[80]; snprintf(dbg, sizeof dbg, "tsevt raw %d,%d enabled %d, nvic %d\r\n", (int)raw0, (int)raw1, (int)en0, (int)NVIC_GetEnableIRQ(RTC_A_INT_IRQn)); out(dbg);
    HAL_Delay(1200); fr_rtc_force_event(1); HAL_Delay(100);
    RTC_TimeTypeDef t; RTC_DateTypeDef d; HAL_RTCEx_GetTimeStamp(&hrtc, &t, &d, RTC_FORMAT_BIN); uint32_t now = tod();
    uint32_t tsec = (uint32_t)t.Hours * 3600u + t.Minutes * 60u + t.Seconds;
    HAL_RTCEx_DeactivateTamper(&hrtc, RTC_TAMPER_1); HAL_RTCEx_DeactivateTimeStamp(&hrtc);
    REPORT(9, "rtc.tamper_timestamp_forced", n1 == 1 && ts_n >= 1 && now >= tsec && now - tsec <= 2, "tamper 1 callbacks %d; time stamp callbacks %d, stamp %02d:%02d:%02d, RTC now %d s past 14:30:00 (stamp %d)", (int)n1, (int)ts_n, t.Hours, t.Minutes, t.Seconds, (int)(now - 52200u), (int)(tsec - 52200u));
  }
  /* T15 the T14 scenario of the main self-test, 12 times at different phases against the RTC second: set 23:59:58, alarm at 00:00:00, the callback must come about 2 s later, every time */
  {
    int bad = 0; uint32_t worst = 0, best = 99999; char lat[120]; int n = 0;
    for (int i = 0; i < 12; i++) {
      HAL_Delay((uint32_t)i * 97u + 5u);                      /* moves the start across the second */
      setdate(26, 12, 7, RTC_WEEKDAY_MONDAY); settime(23, 59, 58);
      RTC_AlarmTypeDef al; memset(&al, 0, sizeof al); al.Alarm = RTC_ALARM_A; al.AlarmMask = RTC_ALARMMASK_DATEWEEKDAY;
      alarm_n = 0; uint32_t t0 = HAL_GetTick(); HAL_RTC_SetAlarm_IT(&hrtc, &al, RTC_FORMAT_BIN);
      while (!alarm_n && HAL_GetTick() - t0 < 3500) { }
      uint32_t dt = HAL_GetTick() - t0; HAL_RTC_DeactivateAlarm(&hrtc, RTC_ALARM_A);
      if (!alarm_n || dt < 1700 || dt > 2300) bad++;
      if (dt > worst) worst = dt;
      if (dt < best) best = dt;
      if (n < (int)sizeof lat - 8) n += snprintf(lat + n, sizeof lat - n, "%d ", (int)dt);
    }
    REPORT(15, "rtc.alarm_a_repeat_12", bad == 0, "12 alarms at 00:00:00 after a start at 23:59:58, %d late or missing; callback after %d to %d ms: %s", bad, (int)best, (int)worst, lat);
  }
  /* T10 STANDBY: write the stage and the time, sleep 2 s, restart */
  setdate(26, 12, 8, RTC_WEEKDAY_TUESDAY); settime(9, 15, 0);
  { uint32_t t0 = tod(); HAL_RTCEx_BKUPWrite(&hrtc, BKP_T0, t0); HAL_RTCEx_BKUPWrite(&hrtc, BKP_DATE, 0x261208u); HAL_RTCEx_BKUPWrite(&hrtc, BKP_STAGE, 10u); HAL_RTCEx_BKUPWrite(&hrtc, BKP_MAGIC, STAGE_MAGIC); }
  __HAL_PWR_CLEAR_FLAG(PWR_FLAG_SB);
  count_line(1, 3);
  wut_start_s(2); out("before STANDBY (the program restarts on wake)\r\n"); HAL_Delay(100);
  HAL_PWR_EnterSTANDBYMode();
  out("FAIL: STANDBY returned\r\n"); for (;;) { }

after_standby:
  {
    RTC_DateTypeDef d; uint32_t now = tod(), t0 = HAL_RTCEx_BKUPRead(&hrtc, BKP_T0); HAL_RTC_GetDate(&hrtc, &d, RTC_FORMAT_BIN);
    int sb1 = __HAL_PWR_GET_FLAG(PWR_FLAG_SB) != 0; __HAL_PWR_CLEAR_FLAG(PWR_FLAG_SB); int sb2 = __HAL_PWR_GET_FLAG(PWR_FLAG_SB) != 0;
    uint32_t el = now - t0;
    REPORT(10, "pwr.standby_restart_flag_date", sb1 && !sb2 && el >= 1 && el <= 3 && d.Year == 26 && d.Month == 12 && d.Date == 8 && HAL_RTCEx_BKUPRead(&hrtc, RTC_BKP_DR5) == 0x5A5A1234u && HAL_RTCEx_BKUPRead(&hrtc, RTC_BKP_DR9) == 0u,
           "reset_cause 0x%x, SB %d then %d after clear, RTC counted %d s since the program set 09:15:00, date 20%02d-%02d-%02d kept, DR5 %08x kept, DR9 (RAM) %08x", (unsigned)cause, sb1, sb2, (int)el, d.Year, d.Month, d.Date, (unsigned)HAL_RTCEx_BKUPRead(&hrtc, RTC_BKP_DR5), (unsigned)HAL_RTCEx_BKUPRead(&hrtc, RTC_BKP_DR9));
  }
  /* T11 and T12: a software reset keeps the date and the backup registers and does not set SB */
  HAL_RTCEx_BKUPWrite(&hrtc, BKP_STAGE, 12u); HAL_RTCEx_BKUPWrite(&hrtc, BKP_T0, tod()); HAL_RTCEx_BKUPWrite(&hrtc, BKP_DATE, 0x261208u);
  count_line(2, 3);
  out("software reset\r\n"); HAL_Delay(50); HAL_NVIC_SystemReset();
  for (;;) { }

after_reset:
  {
    RTC_DateTypeDef d; uint32_t now = tod(), t0 = HAL_RTCEx_BKUPRead(&hrtc, BKP_T0); HAL_RTC_GetDate(&hrtc, &d, RTC_FORMAT_BIN);
    uint32_t el = now - t0;
    REPORT(11, "rtc.date_and_backup_survive_software_reset", d.Year == 26 && d.Month == 12 && d.Date == 8 && el <= 3 && HAL_RTCEx_BKUPRead(&hrtc, RTC_BKP_DR5) == 0x5A5A1234u && HAL_RTCEx_BKUPRead(&hrtc, RTC_BKP_DR9) == 0u,
           "reset_cause 0x%x, date 20%02d-%02d-%02d, the RTC kept counting (%d s since the last write), DR5 %08x, DR9 (RAM) %08x", (unsigned)cause, d.Year, d.Month, d.Date, (int)el, (unsigned)HAL_RTCEx_BKUPRead(&hrtc, RTC_BKP_DR5), (unsigned)HAL_RTCEx_BKUPRead(&hrtc, RTC_BKP_DR9));
    REPORT(12, "pwr.sb_flag_clear_after_plain_reset", !sb, "PWR_FLAG_SB reads %d after a software reset with no standby", sb);
    count_line(3, 3);
    HAL_RTCEx_BKUPWrite(&hrtc, BKP_STAGE, 0u); HAL_RTCEx_BKUPWrite(&hrtc, BKP_MAGIC, 0u);
  }
  for (;;) { HAL_Delay(2000); out("DONE\r\n"); }
}
