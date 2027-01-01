/* LP-MSPM0L2228: ST's low-power, RTC, tamper, time stamp and backup-register calls (included by stm32_hal_compat.c).
 * The RTC is the chip's RTC_A in the VBAT domain (32.768 kHz crystal, LFCLK): the calendar and the eight scratchpad words
 * outlive a reset. Mapping tables, what each mode keeps and what was measured: LOW-POWER.md, METERING.md.
 * RTC_A has no sub-second counter and its alarms match to the minute, so ST's second-resolution alarms run from RTC_A's own
 * 1 Hz prescaler interrupt; the interrupt stays off until an alarm, a wake-up timer or the bench wake-up option is armed. */
#include <string.h>
#include <stdio.h>
#include "boards/mspm0l2228/fr_pincm.h"

/* ---------------- boot: reset cause and the flags that outlive a reset ---------------- */
uint32_t fr_reset_cause;                 /* DL_SYSCTL_RESET_CAUSE of this boot (the register clears on read: read once, here) */
static uint32_t lp_flags;                /* scratchpad word 7 at boot */
static uint8_t lp_boot_done;
static uint32_t lp_bkp_ram[32];          /* BKP_DR7 to DR31: RAM only */
#define LP_F_SB      0x01u               /* ST's SBF: the last wake-up came from STANDBY or SHUTDOWN, not yet cleared */
#define LP_F_WU      0x02u               /* ST's WUF: a wake-up pin woke the chip */
#define LP_F_WUPIN   0x0000FC00u         /* which pin (bit 10 + n) */
#define LP_F_CALOK   0x10u               /* the calendar holds a date the program or the layer set */

__attribute__((constructor(101))) static void lp_capture_reset(void) { fr_reset_cause = (uint32_t)DL_SYSCTL_getResetCause(); }

static uint32_t sp_get(int w) { uint32_t v = 0; for (int j = 0; j < 4; j++) v |= (uint32_t)DL_ScratchPad_readDataByte(LFSS, w, j) << (8 * j); return v; }
static void sp_set(int w, uint32_t v) {
  for (int j = 0; j < 4; j++) { DL_ScratchPad_disableWriteProtectByte(LFSS, w, j); DL_ScratchPad_writeDataByte(LFSS, w, j, (v >> (8 * j)) & 0xFFu); DL_ScratchPad_enableWriteProtectByte(LFSS, w, j); }
}
#ifdef FR_TRACE_LP
/* Bench option: one console line on every low-power entry and wake, with the RTC seconds, so an ST example that prints nothing still shows what it did. */
static UART_HandleTypeDef lp_trace_uart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static void lp_tr(const char *f, ...) {
  char b[128]; __builtin_va_list ap; __builtin_va_start(ap, f); int n = vsnprintf(b, sizeof b - 2, f, ap); __builtin_va_end(ap);
  if (!lp_trace_uart.gState) HAL_UART_Init(&lp_trace_uart);
  b[n++] = '\r'; b[n++] = '\n'; HAL_UART_Transmit(&lp_trace_uart, (const uint8_t *)b, (uint16_t)n, 1000);
}
#define LP_TR(...) lp_tr(__VA_ARGS__)
static uint32_t lp_tod(void) { for (uint32_t t = 0; !DL_RTC_A_isSafeToRead(RTC_A) && t < 2000000u; t++) { } DL_RTC_Common_Calendar c = DL_RTC_A_getCalendarTime(RTC_A); return (uint32_t)c.hours * 3600u + (uint32_t)c.minutes * 60u + c.seconds; }
#else
#define LP_TR(...) ((void)0)
#endif
static void lp_boot(void) {
  if (lp_boot_done) return;
  lp_boot_done = 1;
  for (uint32_t t = 0; !(DL_SYSCTL_getStatus() & DL_SYSCTL_STATUS_VBAT_GOOD) && t < 2000000u; t++) { }
  if (DL_SYSCTL_getStatus() & DL_SYSCTL_STATUS_SHUTDOWN_IO_LOCK_TRUE) DL_SYSCTL_releaseShutdownIO();
  lp_flags = sp_get(7);
  /* ST clears SBF only by software or a power-on reset: a power-on or brown-out reset starts the flags over */
  if (fr_reset_cause == DL_SYSCTL_RESET_CAUSE_POR_HW_FAILURE || fr_reset_cause == DL_SYSCTL_RESET_CAUSE_BOR_SUPPLY_FAILURE) { lp_flags &= LP_F_CALOK; sp_set(7, lp_flags); }
  if (fr_reset_cause == DL_SYSCTL_RESET_CAUSE_BOR_WAKE_FROM_SHUTDOWN && !(lp_flags & LP_F_SB)) { lp_flags |= LP_F_SB; sp_set(7, lp_flags); }
#ifdef FR_TRACE_LP
  if (lp_flags & LP_F_SB) {
    uint32_t e = 0; for (int i = 0; i < 3; i++) e |= (uint32_t)DL_SYSCTL_getShutdownStorageByte((DL_SYSCTL_SHUTDOWN_STORAGE_BYTE)i) << (8 * i);
    uint32_t now = lp_tod();
    LP_TR("LP wake from STANDBY as a reset: reset_cause=0x%x SB=1 WU=%d rtc_tod=%d s asleep_by_rtc=%d s", (int)fr_reset_cause, !!(lp_flags & LP_F_WU), (int)now, (int)((now + 86400u - e) % 86400u));
  }
#endif
}
uint32_t fr_pwr_reset_cause(void) { return fr_reset_cause; }

uint32_t fr_pwr_get_flag(uint32_t f) {
  lp_boot();
#ifdef PWR_FLAG_SB
  if (f == PWR_FLAG_SB) return !!(lp_flags & LP_F_SB);
#endif
#ifdef PWR_FLAG_SBF
  if (f == PWR_FLAG_SBF) return !!(lp_flags & LP_F_SB);
#endif
#ifdef PWR_FLAG_WU
  if (f == PWR_FLAG_WU) return !!(lp_flags & LP_F_WU);
#endif
#ifdef PWR_FLAG_WUF
  if (f == PWR_FLAG_WUF) return !!(lp_flags & LP_F_WU);
#endif
#define LP_WUF(n) if (f == PWR_FLAG_WUF##n) return !!(lp_flags & LP_F_WU) && ((lp_flags >> 10) & 0x3Fu) == (n - 1u);
#ifdef PWR_FLAG_WUF1
  LP_WUF(1)
#endif
#ifdef PWR_FLAG_WUF2
  LP_WUF(2)
#endif
#ifdef PWR_FLAG_WUF3
  LP_WUF(3)
#endif
#ifdef PWR_FLAG_WUF4
  LP_WUF(4)
#endif
#ifdef PWR_FLAG_WUF5
  LP_WUF(5)
#endif
#ifdef PWR_FLAG_WUF6
  LP_WUF(6)
#endif
  return 0;
}
void fr_pwr_clear_flag(uint32_t f) {
  lp_boot();
  uint32_t before = lp_flags;
#ifdef PWR_FLAG_SB
  if (f == PWR_FLAG_SB) lp_flags &= ~LP_F_SB;
#endif
#ifdef PWR_FLAG_SBF
  if (f == PWR_FLAG_SBF) lp_flags &= ~LP_F_SB;
#endif
#ifdef PWR_FLAG_WU
  if (f == PWR_FLAG_WU) lp_flags &= ~(LP_F_WU | LP_F_WUPIN);
#endif
#ifdef PWR_FLAG_WUF
  if (f == PWR_FLAG_WUF) lp_flags &= ~(LP_F_WU | LP_F_WUPIN);
#endif
#define LP_CWUF(n) if (f == PWR_FLAG_WUF##n) lp_flags &= ~(LP_F_WU | LP_F_WUPIN);
#ifdef PWR_FLAG_WUF1
  LP_CWUF(1)
#endif
#ifdef PWR_FLAG_WUF2
  LP_CWUF(2)
#endif
#ifdef PWR_FLAG_WUF3
  LP_CWUF(3)
#endif
#ifdef PWR_FLAG_WUF4
  LP_CWUF(4)
#endif
#ifdef PWR_FLAG_WUF5
  LP_CWUF(5)
#endif
#ifdef PWR_FLAG_WUF6
  LP_CWUF(6)
#endif
  if (lp_flags != before) sp_set(7, lp_flags);
}
static void lp_flags_store(uint32_t set, uint32_t clr) { lp_boot(); lp_flags = (lp_flags & ~clr) | set; sp_set(7, lp_flags); }

/* ---------------- RTC_A: the calendar ---------------- */
static const uint8_t mdays[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
uint8_t RTC_ByteToBcd2(uint8_t v) { return (uint8_t)(((v / 10u) << 4) | (v % 10u)); }
uint8_t RTC_Bcd2ToByte(uint8_t v) { return (uint8_t)(((v >> 4) * 10u) + (v & 0xFu)); }
static RTC_HandleTypeDef *rtc_h;
static uint8_t tick_prev_sec = 0xFFu;
static uint32_t rtc_ev;                  /* events the tick found, not yet delivered */
#define EV_ALARM_A 0x01u
#define EV_ALARM_B 0x02u
#define EV_WAKEUP  0x04u
#define EV_TS      0x08u
#define EV_TAMP1   0x10u
#define EV_TAMP2   0x20u
#define EV_AUTO    0x40u                 /* the bench wake-up option expired */
static struct { uint8_t on, it, mask_hh, mask_mm, mask_ss, mask_dd, wdsel, dwd, h, m, s; } rtc_al[2];
static struct { uint8_t on; uint8_t sub; uint32_t period_s, left_s; } rtc_wut;   /* sub: running on the LFCLK timer */
static uint32_t rtc_tick_users;          /* 1 Hz tick wanted: bit0 alarm A, bit1 alarm B, bit2 wake-up timer, bit3 bench wake-up */
static uint32_t rtc_auto_left;           /* ticks left of the bench wake-up option */
static uint8_t rtc_hour12;               /* handle asked for the 12-hour format */
static DL_RTC_Common_Calendar rtc_snap; static uint8_t rtc_snap_valid;
static DL_RTC_Common_Calendar rtc_ts_cal;   /* the last time stamp, kept when the event is served */
/* Every wait on the RTC spends from one budget of polls, and says whether it ran out: a calendar write that never reads back is a failure the caller returns (Codex finding 21). */
#define LP_RTC_BUDGET 2000000u
static int rtc_wait_safe(uint32_t *budget) { while (!DL_RTC_A_isSafeToRead(RTC_A)) { if (!*budget) return 0; (*budget)--; } return 1; }
static int rtc_read_b(DL_RTC_Common_Calendar *c, uint32_t *budget) { if (!rtc_wait_safe(budget)) return 0; *c = DL_RTC_A_getCalendarTime(RTC_A); return 1; }
static DL_RTC_Common_Calendar rtc_read(void) {          /* for the tick engine and the trace: on a timeout the registers are read anyway, as before */
  uint32_t b = LP_RTC_BUDGET; (void)rtc_wait_safe(&b); return DL_RTC_A_getCalendarTime(RTC_A);
}
static uint32_t rtc_leap(uint32_t y) { return (y % 4u == 0 && y % 100u != 0) || y % 400u == 0; }
static uint32_t rtc_dow_of(uint32_t y, uint32_t mo, uint32_t d) {   /* 0 Sunday .. 6 Saturday */
  static const uint8_t t[12] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
  if (mo < 3) y--;
  return (y + y / 4 - y / 100 + y / 400 + t[mo - 1] + d) % 7u;
}
static int rtc_write(const DL_RTC_Common_Calendar *c) {         /* 1 when written and read back, 0 on a timeout */
  DL_RTC_A_disableClockControl(RTC_A);
  DL_RTC_A_setClockFormat(RTC_A, DL_RTC_A_FORMAT_BINARY);
  DL_RTC_A_setCalendarSecondsBinary(RTC_A, c->seconds); delay_cycles(6000);
  DL_RTC_A_setCalendarMinutesBinary(RTC_A, c->minutes); delay_cycles(6000);
  DL_RTC_A_setCalendarHoursBinary(RTC_A, c->hours); delay_cycles(6000);
  DL_RTC_A_setCalendarDayOfWeekBinary(RTC_A, c->dayOfWeek); delay_cycles(6000);
  DL_RTC_A_setCalendarDayOfMonthBinary(RTC_A, c->dayOfMonth); delay_cycles(6000);
  DL_RTC_A_setCalendarMonthBinary(RTC_A, c->month); delay_cycles(6000);
  DL_RTC_A_setCalendarYearBinary(RTC_A, c->year); delay_cycles(6000);
  DL_RTC_A_enableClockControl(RTC_A);
  uint32_t budget = LP_RTC_BUDGET;                      /* the writes take a few LFCLK cycles: read until they show, one budget for all the polling */
  for (;;) {
    DL_RTC_Common_Calendar r;
    if (!rtc_read_b(&r, &budget)) return 0;
    if (r.seconds == c->seconds && r.minutes == c->minutes && r.hours == c->hours && r.dayOfMonth == c->dayOfMonth && r.month == c->month && r.year == c->year) return 1;
    if (!budget) return 0;
    budget--;
  }
}
static void rtc_tick_en(uint32_t user, int on) {
  if (on) { if (!rtc_tick_users) tick_prev_sec = rtc_read().seconds; rtc_tick_users |= user; } else rtc_tick_users &= ~user;
  if (rtc_tick_users) {
    DL_RTC_A_setPrescalerEvents(RTC_A, DL_RTC_A_PRESCALER0_DIVIDE_256, DL_RTC_A_PRESCALER1_DIVIDE_128, (DL_RTC_COMMON_PRESCALER2_DIVIDE)0);   /* 32768 / 256 / 128 = 1 Hz, in step with the seconds register */
    DL_RTC_A_clearInterruptStatus(RTC_A, DL_RTC_A_INTERRUPT_PRESCALER1);
    DL_RTC_A_enableInterrupt(RTC_A, DL_RTC_A_INTERRUPT_PRESCALER1);
    NVIC_EnableIRQ(RTC_A_INT_IRQn);
  } else DL_RTC_A_disableInterrupt(RTC_A, DL_RTC_A_INTERRUPT_PRESCALER1);
}

__weak void HAL_RTC_MspInit(RTC_HandleTypeDef *h) { (void)h; }
__weak void HAL_RTC_MspDeInit(RTC_HandleTypeDef *h) { (void)h; }
__weak void HAL_RTC_AlarmAEventCallback(RTC_HandleTypeDef *h) { (void)h; }
void HAL_RTCEx_AlarmBEventCallback(RTC_HandleTypeDef *h);
__weak void HAL_RTCEx_AlarmBEventCallback(RTC_HandleTypeDef *h) { (void)h; }
HAL_StatusTypeDef HAL_RTC_Init(RTC_HandleTypeDef *h) {
  lp_boot(); rtc_h = h; HAL_RTC_MspInit(h);
  rtc_hour12 = (h->Init.HourFormat == RTC_HOURFORMAT_12);
  DL_RTC_A_enableClockControl(RTC_A);
  if (!(lp_flags & LP_F_CALOK)) {                       /* ST's reset state: Saturday 2000-01-01 00:00:00 */
    DL_RTC_Common_Calendar c = { .seconds = 0, .minutes = 0, .hours = 0, .dayOfWeek = 6, .dayOfMonth = 1, .month = 1, .year = 2000 };
    if (!rtc_write(&c)) return HAL_TIMEOUT;               /* not marked as set: ST's RTC_FLAG_INITS stays 0 until the program sets the time or the date */
  }
  h->State = 1; return HAL_OK;
}
HAL_StatusTypeDef HAL_RTC_DeInit(RTC_HandleTypeDef *h) { lp_flags_store(0, LP_F_CALOK); HAL_RTC_MspDeInit(h); return HAL_OK; }
HAL_StatusTypeDef HAL_RTC_WaitForSynchro(RTC_HandleTypeDef *h) { (void)h; uint32_t b = LP_RTC_BUDGET; return rtc_wait_safe(&b) ? HAL_OK : HAL_TIMEOUT; }
static uint32_t rtc_in(uint32_t f, uint32_t v) { return f == RTC_FORMAT_BCD ? RTC_Bcd2ToByte((uint8_t)v) : v; }
static uint32_t rtc_out(uint32_t f, uint32_t v) { return f == RTC_FORMAT_BCD ? RTC_ByteToBcd2((uint8_t)v) : v; }
HAL_StatusTypeDef HAL_RTC_SetTime(RTC_HandleTypeDef *h, RTC_TimeTypeDef *t, uint32_t f) {
  lp_boot(); (void)h; DL_RTC_Common_Calendar c; { uint32_t b = LP_RTC_BUDGET; if (!rtc_read_b(&c, &b)) return HAL_TIMEOUT; }
  uint32_t H = rtc_in(f, t->Hours);
  if (rtc_hour12) { if (H == 12) H = 0; if (t->TimeFormat == RTC_HOURFORMAT12_PM) H += 12; }
  c.hours = (uint8_t)H; c.minutes = (uint8_t)rtc_in(f, t->Minutes); c.seconds = (uint8_t)rtc_in(f, t->Seconds);
  if (!rtc_write(&c)) return HAL_TIMEOUT;
  lp_flags_store(LP_F_CALOK, 0); rtc_snap_valid = 0; return HAL_OK;
}
HAL_StatusTypeDef HAL_RTC_GetTime(RTC_HandleTypeDef *h, RTC_TimeTypeDef *t, uint32_t f) {
  lp_boot(); (void)h; { uint32_t b = LP_RTC_BUDGET; if (!rtc_read_b(&rtc_snap, &b)) return HAL_TIMEOUT; } rtc_snap_valid = 1;   /* ST: reading the time freezes the date until GetDate */
  uint32_t H = rtc_snap.hours; uint8_t pm = 0;
  if (rtc_hour12) { pm = H >= 12; H %= 12; if (H == 0) H = 12; }
  t->Hours = (uint8_t)rtc_out(f, H); t->Minutes = (uint8_t)rtc_out(f, rtc_snap.minutes); t->Seconds = (uint8_t)rtc_out(f, rtc_snap.seconds);
  t->SubSeconds = 0; t->SecondFraction = 255; t->TimeFormat = pm; return HAL_OK;
}
HAL_StatusTypeDef HAL_RTC_SetDate(RTC_HandleTypeDef *h, RTC_DateTypeDef *d, uint32_t f) {
  lp_boot(); (void)h; DL_RTC_Common_Calendar c; { uint32_t b = LP_RTC_BUDGET; if (!rtc_read_b(&c, &b)) return HAL_TIMEOUT; }
  uint32_t Y = 2000u + rtc_in(f, d->Year), M = rtc_in(f, d->Month), D = rtc_in(f, d->Date), W = rtc_in(f, d->WeekDay);
  if (M < 1 || M > 12 || D < 1 || D > (uint32_t)(mdays[M - 1] + (M == 2 && rtc_leap(Y)))) return HAL_ERROR;
  c.year = (uint16_t)Y; c.month = (uint8_t)M; c.dayOfMonth = (uint8_t)D;
  c.dayOfWeek = (W >= 1 && W <= 7) ? (uint8_t)(W % 7u) : (uint8_t)rtc_dow_of(Y, M, D);
  if (!rtc_write(&c)) return HAL_TIMEOUT;
  lp_flags_store(LP_F_CALOK, 0); rtc_snap_valid = 0; return HAL_OK;
}
HAL_StatusTypeDef HAL_RTC_GetDate(RTC_HandleTypeDef *h, RTC_DateTypeDef *d, uint32_t f) {
  lp_boot(); (void)h; DL_RTC_Common_Calendar c; if (rtc_snap_valid) c = rtc_snap; else { uint32_t b = LP_RTC_BUDGET; if (!rtc_read_b(&c, &b)) return HAL_TIMEOUT; } rtc_snap_valid = 0;
  d->Year = (uint8_t)rtc_out(f, (uint32_t)(c.year >= 2000 ? c.year - 2000u : 0)); d->Month = (uint8_t)rtc_out(f, c.month); d->Date = (uint8_t)rtc_out(f, c.dayOfMonth);
  d->WeekDay = (uint8_t)rtc_out(f, c.dayOfWeek == 0 ? 7u : c.dayOfWeek); return HAL_OK;
}

/* ---------------- ST's RTC flags: INITS (the calendar was set), and the event flags the dispatcher raises ---------------- */
static uint32_t rtc_fl;
#define RF_ALRA 1u
#define RF_ALRB 2u
#define RF_WUT 4u
#define RF_TS 8u
#define RF_TAMP 16u
static uint32_t rtc_flag_bit(uint32_t f) {
#ifdef RTC_FLAG_ALRAF
  if (f == RTC_FLAG_ALRAF) return RF_ALRA;
#endif
#ifdef RTC_FLAG_ALRBF
  if (f == RTC_FLAG_ALRBF) return RF_ALRB;
#endif
#ifdef RTC_FLAG_WUTF
  if (f == RTC_FLAG_WUTF) return RF_WUT;
#endif
#ifdef RTC_FLAG_TSF
  if (f == RTC_FLAG_TSF) return RF_TS;
#endif
#ifdef RTC_FLAG_TAMP1F
  if (f == RTC_FLAG_TAMP1F) return RF_TAMP;
#endif
  return 0;
}
uint32_t fr_rtc_flag(uint32_t f) {
  lp_boot();
#ifdef RTC_FLAG_INITS
  if (f == RTC_FLAG_INITS) return !!(lp_flags & LP_F_CALOK);
#endif
#ifdef RTC_FLAG_RSF
  if (f == RTC_FLAG_RSF) return 1;
#endif
#ifdef RTC_FLAG_INITF
  if (f == RTC_FLAG_INITF) return 1;
#endif
  return !!(rtc_fl & rtc_flag_bit(f));
}
void fr_rtc_clear_flag(uint32_t f) { rtc_fl &= ~rtc_flag_bit(f); }

/* ---------------- alarms A and B (second resolution, from the 1 Hz tick) ---------------- */
static int rtc_al_idx(uint32_t a) { return a == RTC_ALARM_B ? 1 : 0; }
HAL_StatusTypeDef HAL_RTC_SetAlarm_IT(RTC_HandleTypeDef *h, RTC_AlarmTypeDef *a, uint32_t f) {
  lp_boot(); rtc_h = h; int i = rtc_al_idx(a->Alarm); uint32_t m = a->AlarmMask;
  rtc_al[i].h = (uint8_t)rtc_in(f, a->AlarmTime.Hours); rtc_al[i].m = (uint8_t)rtc_in(f, a->AlarmTime.Minutes); rtc_al[i].s = (uint8_t)rtc_in(f, a->AlarmTime.Seconds);
  if (rtc_hour12 && a->AlarmTime.TimeFormat == RTC_HOURFORMAT12_PM) rtc_al[i].h = (uint8_t)((rtc_al[i].h % 12u) + 12u); else if (rtc_hour12 && rtc_al[i].h == 12) rtc_al[i].h = 0;
  rtc_al[i].mask_ss = !!(m & RTC_ALARMMASK_SECONDS); rtc_al[i].mask_mm = !!(m & RTC_ALARMMASK_MINUTES); rtc_al[i].mask_hh = !!(m & RTC_ALARMMASK_HOURS); rtc_al[i].mask_dd = !!(m & RTC_ALARMMASK_DATEWEEKDAY);
  if ((m & RTC_ALARMMASK_ALL) == RTC_ALARMMASK_ALL) { rtc_al[i].mask_ss = rtc_al[i].mask_mm = rtc_al[i].mask_hh = rtc_al[i].mask_dd = 1; }
  rtc_al[i].wdsel = (a->AlarmDateWeekDaySel != RTC_ALARMDATEWEEKDAYSEL_DATE); rtc_al[i].dwd = (uint8_t)rtc_in(f, a->AlarmDateWeekDay);
  rtc_al[i].on = 1; rtc_al[i].it = 1; rtc_tick_en(1u << i, 1); return HAL_OK;
}
HAL_StatusTypeDef HAL_RTC_SetAlarm(RTC_HandleTypeDef *h, RTC_AlarmTypeDef *a, uint32_t f) { return HAL_RTC_SetAlarm_IT(h, a, f); }
HAL_StatusTypeDef HAL_RTC_DeactivateAlarm(RTC_HandleTypeDef *h, uint32_t alarm) { (void)h; int i = rtc_al_idx(alarm); rtc_al[i].on = 0; rtc_tick_en(1u << i, 0); return HAL_OK; }
HAL_StatusTypeDef HAL_RTC_GetAlarm(RTC_HandleTypeDef *h, RTC_AlarmTypeDef *a, uint32_t alarm, uint32_t f) {
  (void)h; int i = rtc_al_idx(alarm); memset(a, 0, sizeof *a);
  a->AlarmTime.Hours = (uint8_t)rtc_out(f, rtc_al[i].h); a->AlarmTime.Minutes = (uint8_t)rtc_out(f, rtc_al[i].m); a->AlarmTime.Seconds = (uint8_t)rtc_out(f, rtc_al[i].s);
  a->AlarmMask = (rtc_al[i].mask_ss ? RTC_ALARMMASK_SECONDS : 0) | (rtc_al[i].mask_mm ? RTC_ALARMMASK_MINUTES : 0) | (rtc_al[i].mask_hh ? RTC_ALARMMASK_HOURS : 0) | (rtc_al[i].mask_dd ? RTC_ALARMMASK_DATEWEEKDAY : 0);
  a->Alarm = alarm; return HAL_OK;
}
void HAL_RTC_AlarmIRQHandler(RTC_HandleTypeDef *h) { (void)h; }   /* ST's _it.c calls this; the layer's own vector delivers the callbacks */
static int rtc_al_match(int i, const DL_RTC_Common_Calendar *c) {
  if (!rtc_al[i].on) return 0;
  if (!rtc_al[i].mask_ss && c->seconds != rtc_al[i].s) return 0;
  if (!rtc_al[i].mask_mm && c->minutes != rtc_al[i].m) return 0;
  if (!rtc_al[i].mask_hh && c->hours != rtc_al[i].h) return 0;
  if (!rtc_al[i].mask_dd) { uint32_t wd = c->dayOfWeek == 0 ? 7u : c->dayOfWeek; if (rtc_al[i].wdsel ? wd != rtc_al[i].dwd : c->dayOfMonth != rtc_al[i].dwd) return 0; }
  return 1;
}

/* ---------------- wake-up timer: counts of LFCLK divided by 2..16, or seconds ---------------- */
void HAL_RTCEx_WakeUpTimerEventCallback(RTC_HandleTypeDef *h);
__weak void HAL_RTCEx_WakeUpTimerEventCallback(RTC_HandleTypeDef *h) { (void)h; }
static void rtc_wut_timer_stop(void) { DL_Timer_stopCounter(TIMG12); DL_Timer_disableInterrupt(TIMG12, DL_TIMER_INTERRUPT_ZERO_EVENT); NVIC_DisableIRQ(TIMG12_INT_IRQn); }
static void rtc_wut_timer_start(uint32_t ticks) {            /* TIMG12 on LFCLK, periodic, ticks of 1/32768 s */
  uint32_t pre = 0;                                          /* TIMG12 is the chip's 32-bit timer: no prescaler, ticks up to 2^32 */
  DL_Timer_reset(TIMG12); DL_Timer_enablePower(TIMG12); delay_cycles(FR_PWREN_CYCLES);
  DL_Timer_ClockConfig cc = { .clockSel = DL_TIMER_CLOCK_LFCLK, .divideRatio = DL_TIMER_CLOCK_DIVIDE_1, .prescale = (uint8_t)pre };
  DL_Timer_setClockConfig(TIMG12, &cc);
  DL_Timer_TimerConfig tc = { .period = ticks / (pre + 1u) - 1u, .timerMode = DL_TIMER_TIMER_MODE_PERIODIC, .startTimer = DL_TIMER_STOP };
  DL_Timer_initTimerMode(TIMG12, &tc);
  DL_Timer_enableInterrupt(TIMG12, DL_TIMER_INTERRUPT_ZERO_EVENT); NVIC_EnableIRQ(TIMG12_INT_IRQn);
  DL_Timer_enableClock(TIMG12); DL_Timer_startCounter(TIMG12);
}
HAL_StatusTypeDef HAL_RTCEx_SetWakeUpTimer_IT(RTC_HandleTypeDef *h, uint32_t counter, uint32_t clock) {
  lp_boot(); rtc_h = h; rtc_wut.on = 0; rtc_wut_timer_stop();
  uint32_t div = 0; int spre = 0;                          /* spre: one of ST's two CK_SPRE encodings; any other value is refused (Codex finding 22) */
#ifdef RTC_WAKEUPCLOCK_RTCCLK_DIV16
  if (clock == RTC_WAKEUPCLOCK_RTCCLK_DIV16) div = 16;
#endif
#ifdef RTC_WAKEUPCLOCK_RTCCLK_DIV8
  if (clock == RTC_WAKEUPCLOCK_RTCCLK_DIV8) div = 8;
#endif
#ifdef RTC_WAKEUPCLOCK_RTCCLK_DIV4
  if (clock == RTC_WAKEUPCLOCK_RTCCLK_DIV4) div = 4;
#endif
#ifdef RTC_WAKEUPCLOCK_RTCCLK_DIV2
  if (clock == RTC_WAKEUPCLOCK_RTCCLK_DIV2) div = 2;
#endif
#ifdef RTC_WAKEUPCLOCK_CK_SPRE_16BITS
  if (clock == RTC_WAKEUPCLOCK_CK_SPRE_16BITS) spre = 1;
#endif
#ifdef RTC_WAKEUPCLOCK_CK_SPRE_17BITS
  if (clock == RTC_WAKEUPCLOCK_CK_SPRE_17BITS) spre = 1;
#endif
  if ((!div && !spre) || counter > 0xFFFFu) return HAL_ERROR;      /* ST's counter is 16 bits; the 17-bit form adds 65536 seconds, not counter bits */
  if (div) { rtc_wut.sub = 1; rtc_wut_timer_start((uint32_t)(((uint64_t)counter + 1u) * div)); }       /* at most 65536 * 16 LFCLK ticks: fits the 32-bit timer */
  else {                                                   /* CK_SPRE: one second per count, the 17-bit form adds 65536 */
    rtc_wut.sub = 0; rtc_wut.period_s = counter + 1u;
#ifdef RTC_WAKEUPCLOCK_CK_SPRE_17BITS
    if (clock == RTC_WAKEUPCLOCK_CK_SPRE_17BITS) rtc_wut.period_s += 65536u;
#endif
    rtc_wut.left_s = rtc_wut.period_s; rtc_tick_en(4u, 1);
  }
  rtc_wut.on = 1; return HAL_OK;
}
HAL_StatusTypeDef HAL_RTCEx_SetWakeUpTimer(RTC_HandleTypeDef *h, uint32_t c, uint32_t k) { return HAL_RTCEx_SetWakeUpTimer_IT(h, c, k); }
HAL_StatusTypeDef HAL_RTCEx_DeactivateWakeUpTimer(RTC_HandleTypeDef *h) { (void)h; rtc_wut.on = 0; rtc_wut_timer_stop(); rtc_tick_en(4u, 0); return HAL_OK; }
void HAL_RTCEx_WakeUpTimerIRQHandler(RTC_HandleTypeDef *h) { (void)h; }
uint32_t HAL_RTCEx_GetWakeUpTimer(RTC_HandleTypeDef *h) { (void)h; return rtc_wut.left_s; }
void TIMG12_IRQHandler(void) { if (DL_Timer_getPendingInterrupt(TIMG12) && rtc_wut.on && rtc_wut.sub) HAL_RTCEx_WakeUpTimerEventCallback(rtc_h); }

/* ---------------- tamper and time stamp on the chip's tamper I/Os ---------------- */
/* The LQFP-80 package bonds two tamper I/Os (a loopback scan found events on TIO0 and TIO1 only): tamper 1 is TIO0 (PA7, J3 pin 5); tamper 2 and the time-stamp pin share TIO1.
   Both keep working while the main supply is gone. */
void HAL_RTCEx_Tamper1EventCallback(RTC_HandleTypeDef *h);
__weak void HAL_RTCEx_Tamper1EventCallback(RTC_HandleTypeDef *h) { (void)h; }
void HAL_RTCEx_Tamper2EventCallback(RTC_HandleTypeDef *h);
__weak void HAL_RTCEx_Tamper2EventCallback(RTC_HandleTypeDef *h) { (void)h; }
void HAL_RTCEx_TimeStampEventCallback(RTC_HandleTypeDef *h);
__weak void HAL_RTCEx_TimeStampEventCallback(RTC_HandleTypeDef *h) { (void)h; }
static uint8_t tio_edge[2], ts_armed;              /* 1 rising, 2 falling, 3 both, 0 not armed */
static DL_LFSS_TAMPERIO tio_id(int n) { return n == 0 ? DL_TAMPERIO_0 : DL_TAMPERIO_1; }
static void tio_arm(int n, uint32_t edge) {
  DL_LFSS_TAMPERIO t = tio_id(n); tio_edge[n] = (uint8_t)edge;
  DL_TamperIO_setMode(LFSS, t, DL_TAMPERIO_MODE_TAMPER);
  DL_TamperIO_setOutputSource(LFSS, t, DL_TAMPERIO_OUTPUT_SOURCE_TOUT);
  DL_TamperIO_setOutputValue(LFSS, t, edge == 1 ? 0 : 1);                 /* the level the pad idles at: the forced event drives the other one */
  DL_TamperIO_disableOutput(LFSS, t);
  if (edge == 1) { DL_TamperIO_disableInternalPullUp(LFSS, t); DL_TamperIO_enableInternalPullDown(LFSS, t); } else { DL_TamperIO_disableInternalPullDown(LFSS, t); DL_TamperIO_enableInternalPullUp(LFSS, t); }
  DL_TamperIO_enableInput(LFSS, t);
  DL_TamperIO_setEdgeDetectionPolarity(LFSS, t, edge == 1 ? DL_TAMPERIO_EDGE_DETECTION_POLARITY_RISE : edge == 2 ? DL_TAMPERIO_EDGE_DETECTION_POLARITY_FALL : DL_TAMPERIO_EDGE_DETECTION_POLARITY_BOTH);
  uint32_t src = (tio_edge[0] ? DL_RTC_A_TIME_STAMP_EVENT_SOURCE_TIO_0 : 0) | (tio_edge[1] ? DL_RTC_A_TIME_STAMP_EVENT_SOURCE_TIO_1 : 0);
  DL_RTC_A_setTimeStampEventSource(RTC_A, src); DL_RTC_A_setTimeStampEventCapture(RTC_A, DL_RTC_A_TIME_STAMP_EVENT_CAPTURE_LAST);
  DL_RTC_A_enableInterrupt(RTC_A, DL_RTC_A_INTERRUPT_TSEVT); DL_RTC_A_enableClockControl(RTC_A);
  delay_cycles(640000);                                                    /* the pad settles on its pull, 20 ms; then the flags from the settling are cleared */
  DL_RTC_A_clearTimeStamp(RTC_A); DL_RTC_A_clearInterruptStatus(RTC_A, DL_RTC_A_INTERRUPT_TSEVT); delay_cycles(64000);
  NVIC_EnableIRQ(RTC_A_INT_IRQn);
}
static uint32_t tio_trigger_edge(uint32_t trig) {
  (void)trig;
#ifdef RTC_TAMPERTRIGGER_RISINGEDGE
  if (trig == RTC_TAMPERTRIGGER_RISINGEDGE) return 1;
#endif
#ifdef RTC_TAMPERTRIGGER_HIGHLEVEL
  if (trig == RTC_TAMPERTRIGGER_HIGHLEVEL) return 1;
#endif
#ifdef RTC_TAMPERTRIGGER_FALLINGEDGE
  if (trig == RTC_TAMPERTRIGGER_FALLINGEDGE) return 2;
#endif
#ifdef RTC_TAMPERTRIGGER_LOWLEVEL
  if (trig == RTC_TAMPERTRIGGER_LOWLEVEL) return 2;
#endif
  return 2;                                  /* ST's default trigger is the falling edge or low level */
}
HAL_StatusTypeDef HAL_RTCEx_SetTamper_IT(RTC_HandleTypeDef *h, void *tp) {
  lp_boot(); rtc_h = h; RTC_TamperTypeDef *t = (RTC_TamperTypeDef *)tp; int n = 0;
#ifdef RTC_TAMPER_2
  if (t->Tamper == RTC_TAMPER_2) n = 1;
#endif
  ts_armed = n == 1 ? 0 : ts_armed; tio_arm(n, tio_trigger_edge(t->Trigger)); return HAL_OK;
}
HAL_StatusTypeDef HAL_RTCEx_DeactivateTamper(RTC_HandleTypeDef *h, uint32_t tamper) {
  (void)h; int n = 0;
#ifdef RTC_TAMPER_2
  if (tamper == RTC_TAMPER_2) n = 1;
#endif
  (void)tamper; tio_edge[n] = 0; DL_TamperIO_disableInput(LFSS, tio_id(n)); return HAL_OK;
}
HAL_StatusTypeDef HAL_RTCEx_SetTimeStamp_IT(RTC_HandleTypeDef *h, uint32_t edge, uint32_t pin) {
  lp_boot(); rtc_h = h; (void)pin; uint32_t e = 1;
#ifdef RTC_TIMESTAMPEDGE_FALLING
  if (edge == RTC_TIMESTAMPEDGE_FALLING) e = 2;
#endif
  (void)edge; ts_armed = 1; tio_arm(1, e); return HAL_OK;
}
HAL_StatusTypeDef HAL_RTCEx_SetTimeStamp(RTC_HandleTypeDef *h, uint32_t edge, uint32_t pin) { return HAL_RTCEx_SetTimeStamp_IT(h, edge, pin); }
HAL_StatusTypeDef HAL_RTCEx_DeactivateTimeStamp(RTC_HandleTypeDef *h) { (void)h; ts_armed = 0; tio_edge[1] = 0; DL_TamperIO_disableInput(LFSS, DL_TAMPERIO_1); return HAL_OK; }
HAL_StatusTypeDef HAL_RTCEx_GetTimeStamp(RTC_HandleTypeDef *h, RTC_TimeTypeDef *t, RTC_DateTypeDef *d, uint32_t f) {
  (void)h; DL_RTC_Common_Calendar c = rtc_ts_cal;
  uint32_t H = c.hours; uint8_t pm = 0; if (rtc_hour12) { pm = H >= 12; H %= 12; if (H == 0) H = 12; }
  t->Hours = (uint8_t)rtc_out(f, H); t->Minutes = (uint8_t)rtc_out(f, c.minutes); t->Seconds = (uint8_t)rtc_out(f, c.seconds); t->SubSeconds = 0; t->SecondFraction = 255; t->TimeFormat = pm;
  d->Year = (uint8_t)rtc_out(f, (uint32_t)(c.year >= 2000 ? c.year - 2000u : 0)); d->Month = (uint8_t)rtc_out(f, c.month); d->Date = (uint8_t)rtc_out(f, c.dayOfMonth); d->WeekDay = (uint8_t)rtc_out(f, c.dayOfWeek == 0 ? 7u : c.dayOfWeek);
  return HAL_OK;
}
void HAL_RTCEx_TamperIRQHandler(RTC_HandleTypeDef *h) { (void)h; }
void HAL_RTCEx_TimeStampIRQHandler(RTC_HandleTypeDef *h) { (void)h; }
/* No pin can be toggled from the bench without hands, so a test can force one: the tamper I/O is driven as an output for a moment and its own input
   sees the edge (the same path an outside signal takes). n is 0 for tamper 1 (TIO0), 1 for tamper 2 or the time-stamp pin (TIO1). */
void fr_rtc_force_event(int n) {
  DL_LFSS_TAMPERIO t = tio_id(n); uint32_t e = tio_edge[n]; if (!e) return;
  DL_TamperIO_setOutputValue(LFSS, t, e == 1 ? 1 : 0); DL_TamperIO_enableOutput(LFSS, t); delay_cycles(640000);
  DL_TamperIO_disableOutput(LFSS, t); delay_cycles(64000);
}

/* ---------------- the RTC vector and the tick engine ---------------- */
/* Reads and clears the RTC flags; sets rtc_ev. Called from the vector, or from the sleep loop with interrupts masked. */
static void rtc_service(void) {
  for (;;) {
    DL_RTC_COMMON_IIDX x = DL_RTC_A_getPendingInterrupt(RTC_A);
    if (x == DL_RTC_A_IIDX_PRESCALER1) {
      DL_RTC_Common_Calendar c = rtc_read();
      if (c.seconds == tick_prev_sec) {                    /* the tick can come a few LFCLK cycles before the seconds register moves: wait for the new second */
        for (uint32_t n = 0; n < 20000u; n++) { DL_RTC_Common_Calendar c2 = rtc_read(); if (c2.seconds != tick_prev_sec) { c = c2; break; } }
      }
      tick_prev_sec = c.seconds;
      if (rtc_al_match(0, &c)) rtc_ev |= EV_ALARM_A;
      if (rtc_al_match(1, &c)) rtc_ev |= EV_ALARM_B;
      if (rtc_wut.on && !rtc_wut.sub && rtc_wut.left_s && --rtc_wut.left_s == 0) { rtc_wut.left_s = rtc_wut.period_s; rtc_ev |= EV_WAKEUP; }
      if (rtc_auto_left && --rtc_auto_left == 0) rtc_ev |= EV_AUTO;
    } else if (x == DL_RTC_A_IIDX_TSEVT) {
      uint32_t cs = 0;                                     /* the cause bits land a few LFCLK cycles after the interrupt flag: wait for them */
      for (uint32_t n = 0; n < 30000u && !cs; n++) cs = DL_RTC_A_getTimeStampEventCause(RTC_A, DL_RTC_A_TIME_STAMP_EVENT_CAUSE_TIO_0 | DL_RTC_A_TIME_STAMP_EVENT_CAUSE_TIO_1);
      if (cs & DL_RTC_A_TIME_STAMP_EVENT_CAUSE_TIO_0) rtc_ev |= EV_TAMP1;
      if (cs & DL_RTC_A_TIME_STAMP_EVENT_CAUSE_TIO_1) rtc_ev |= ts_armed ? EV_TS : EV_TAMP2;
      rtc_ts_cal = DL_RTC_A_getTimeStampCalendar(RTC_A); DL_RTC_A_clearTimeStamp(RTC_A);
    } else if (x == 0) break;
  }
}
static void rtc_dispatch(void) {
  uint32_t e = rtc_ev & ~EV_AUTO; rtc_ev &= EV_AUTO;
  if (e & EV_ALARM_A) rtc_fl |= RF_ALRA;
  if (e & EV_ALARM_B) rtc_fl |= RF_ALRB;
  if (e & EV_WAKEUP) rtc_fl |= RF_WUT;
  if (e & EV_TS) rtc_fl |= RF_TS;
  if (e & (EV_TAMP1 | EV_TAMP2)) rtc_fl |= RF_TAMP;
  if (e & EV_ALARM_A) HAL_RTC_AlarmAEventCallback(rtc_h);
  if (e & EV_ALARM_B) HAL_RTCEx_AlarmBEventCallback(rtc_h);
  if (e & EV_WAKEUP) HAL_RTCEx_WakeUpTimerEventCallback(rtc_h);
  if (e & EV_TAMP1) HAL_RTCEx_Tamper1EventCallback(rtc_h);
  if (e & EV_TAMP2) HAL_RTCEx_Tamper2EventCallback(rtc_h);
  if (e & EV_TS) HAL_RTCEx_TimeStampEventCallback(rtc_h);
}
void LFSS_IRQHandler(void) { rtc_service(); rtc_dispatch(); }

/* ---------------- backup registers: BKP_DR0 to DR6 are the scratchpad (they outlive a reset), DR7 to DR31 are RAM ---------------- */
void HAL_RTCEx_BKUPWrite(RTC_HandleTypeDef *h, uint32_t r, uint32_t d) { (void)h; lp_boot(); r &= 31u; if (r < 7u) sp_set((int)r, d); else lp_bkp_ram[r] = d; }
uint32_t HAL_RTCEx_BKUPRead(RTC_HandleTypeDef *h, uint32_t r) { (void)h; lp_boot(); r &= 31u; return r < 7u ? sp_get((int)r) : lp_bkp_ram[r]; }

/* ---------------- power modes ---------------- */
#ifndef FR_LP_BOOT_GUARD_MS
#define FR_LP_BOOT_GUARD_MS 3000u        /* the first low-power entry waits until the program has run this long, so the debugger can always get in after a reset */
#endif
/* Waits until the HAL tick reads FR_LP_BOOT_GUARD_MS, but counts its own milliseconds too and gives up after that many: with the tick suspended (HAL_SuspendTick) or never started,
   HAL_GetTick() stays below the guard and a wait on it alone would hang the first low-power call for good (Codex finding 23). */
static void lp_guard(void) {
  static uint8_t done;                                  /* only the first entry waits */
  if (done) return;
  for (uint32_t waited = 0; FR_LP_BOOT_GUARD_MS && waited < FR_LP_BOOT_GUARD_MS && HAL_GetTick() < FR_LP_BOOT_GUARD_MS; waited++) delay_cycles(SystemCoreClock / 1000u);
  done = 1;
}
static void lp_flush_console(void) { if (DL_UART_Main_isPowerEnabled(UART0)) { uint32_t t = 0; while (DL_UART_Main_isBusy(UART0) && t++ < 2000000u) { } } }
#define LP_SLEEP 0
#define LP_STOP0 1
#define LP_STOP1 2
#define LP_STOP2 3
#define LP_STANDBY 4
#define LP_SHUTDOWN 5
static uint8_t lp_wakepin;               /* wake-up pin armed by HAL_PWR_EnableWakeUpPin: 1 = S1 (PA18), 2 = S2 (PB8); bit 7 = active low */
static void lp_policy(int mode) {
  switch (mode) {
    case LP_STOP0: DL_SYSCTL_setPowerPolicySTOP0(); break;
    case LP_STOP1: DL_SYSCTL_setPowerPolicySTOP1(); break;
    case LP_STOP2: DL_SYSCTL_setPowerPolicySTOP2(); break;
    case LP_STANDBY: DL_SYSCTL_setPowerPolicySTANDBY0(); break;
    case LP_SHUTDOWN: DL_SYSCTL_setPowerPolicySHUTDOWN(); break;
    default: DL_SYSCTL_setPowerPolicyRUN0SLEEP0(); break;
  }
}
static void lp_wakepin_arm(void) {
  if (!lp_wakepin) return;
  uint32_t pc = (lp_wakepin & 3u) == 1u ? FR_PINCM_A[18] - 1u : FR_PINCM_B[8] - 1u; GPIO_Regs *port = (lp_wakepin & 3u) == 1u ? GPIOA : GPIOB; uint32_t bit = (lp_wakepin & 3u) == 1u ? (1u << 18) : (1u << 8);
  int low = !!(lp_wakepin & 0x80u);
  DL_GPIO_initDigitalInputFeatures(pc, DL_GPIO_INVERSION_DISABLE, low ? DL_GPIO_RESISTOR_PULL_UP : DL_GPIO_RESISTOR_PULL_DOWN, DL_GPIO_HYSTERESIS_DISABLE, low ? DL_GPIO_WAKEUP_ON_0 : DL_GPIO_WAKEUP_ON_1);
  volatile uint32_t *pol = bit >= (1u << 16) ? &port->POLARITY31_16 : &port->POLARITY15_0; int sh = (int)(__builtin_ctz(bit) & 15) * 2;
  *pol = (*pol & ~(3u << sh)) | ((low ? 2u : 1u) << sh);
  DL_GPIO_clearInterruptStatus(port, bit); DL_GPIO_enableInterrupt(port, bit); NVIC_EnableIRQ(port == GPIOA ? GPIOA_INT_IRQn : GPIOB_INT_IRQn);
}
static int lp_wakepin_seen(void) {
  if (!lp_wakepin) return 0;
  GPIO_Regs *port = (lp_wakepin & 3u) == 1u ? GPIOA : GPIOB; uint32_t bit = (lp_wakepin & 3u) == 1u ? (1u << 18) : (1u << 8);
  return !!DL_GPIO_getRawInterruptStatus(port, bit);
}
/* Sleeps with interrupts masked: a pending interrupt still ends WFI, but its handler does not run, so the layer can tell a wake from the RTC tick
   (no program event) from a real one and go back to sleep. Returns when a program event is due. */
static void lp_sleep_loop(int mode) {
  uint32_t pm = __get_PRIMASK(); __disable_irq();
  uint32_t stc = SysTick->CTRL; if (mode != LP_SLEEP) SysTick->CTRL = stc & ~SysTick_CTRL_ENABLE_Msk;   /* the core clock stops in STOP and STANDBY: the tick does not count and must not end the sleep */
  for (;;) {
    lp_policy(mode); __DSB(); __WFI(); lp_policy(LP_SLEEP);
    uint32_t pend = NVIC->ISPR[0] & NVIC->ISER[0], rtcbit = 1u << (uint32_t)RTC_A_INT_IRQn;
    if (pend & ~rtcbit) break;
    if (mode == LP_SLEEP && (SCB->ICSR & SCB_ICSR_PENDSTSET_Msk)) break;
    if (pend & rtcbit) { rtc_service(); NVIC_ClearPendingIRQ(RTC_A_INT_IRQn); if (rtc_ev) break; continue; }
    break;
  }
  SCB->ICSR = SCB_ICSR_PENDSTCLR_Msk; SysTick->CTRL = stc;
  if (!pm) __enable_irq();
}
#ifdef FR_LP_AUTOWAKE_S
/* Bench option: every STOP and STANDBY entry also arms a wake-up FR_LP_AUTOWAKE_S ticks of the RTC later, so ST's examples (which wait for a button) wake by themselves. */
#define LP_AUTO_ARM() do { rtc_auto_left = FR_LP_AUTOWAKE_S; rtc_tick_en(8u, 1); } while (0)
#define LP_AUTO_END() do { rtc_tick_en(8u, 0); rtc_auto_left = 0; rtc_ev &= ~EV_AUTO; } while (0)
#else
#define LP_AUTO_ARM() ((void)0)
#define LP_AUTO_END() ((void)0)
#endif
static void lp_enter(int mode) {
  lp_boot(); lp_guard(); lp_flush_console();
#ifndef FR_LP_AUTOWAKE_S
  if (mode == LP_SLEEP) { lp_policy(LP_SLEEP); __WFI(); return; }
#endif
  LP_AUTO_ARM();
  static const char *const mname[] = { "SLEEP", "STOP0", "STOP1", "STOP2", "STANDBY", "SHUTDOWN" };
  (void)mname;
#ifdef FR_TRACE_LP
  uint32_t tr_t0 = lp_tod(); uint32_t tr_k0 = HAL_GetTick();
  LP_TR("LP enter %s rtc_tod=%d s tick=%d", mname[mode], (int)tr_t0, (int)tr_k0);
  if (mode >= LP_STANDBY) for (int i = 0; i < 3; i++) DL_SYSCTL_setShutdownStorageByte((DL_SYSCTL_SHUTDOWN_STORAGE_BYTE)i, (uint8_t)(tr_t0 >> (8 * i)));
  lp_flush_console();
#endif
  if (mode >= LP_STANDBY) {
    lp_flags_store(LP_F_SB, LP_F_WU | LP_F_WUPIN);
    lp_wakepin_arm();
  }
  if (mode == LP_SHUTDOWN) { lp_policy(LP_SHUTDOWN); __DSB(); __WFI(); for (;;) { } }   /* SHUTDOWN wakes only through NRST or a wake-up pin, as a reset */
  lp_sleep_loop(mode);
  LP_AUTO_END();
#ifdef FR_TRACE_LP
  if (mode != LP_STANDBY) { uint32_t n = lp_tod(); LP_TR("LP wake %s asleep_by_rtc=%d s rtc_tod=%d s", mname[mode], (int)((n + 86400u - tr_t0) % 86400u), (int)n); }
#endif
  if (mode == LP_STANDBY) {
    /* ST's STANDBY wakes as a reset with SBF set: so does this. Wake-up pin: record which. */
    if (lp_wakepin_seen()) lp_flags_store(LP_F_WU | (((uint32_t)(lp_wakepin & 3u) - 1u) << 10), LP_F_WUPIN);
    DL_SYSCTL_resetDevice(DL_SYSCTL_RESET_BOOT); for (;;) { }
  }
  rtc_dispatch();
}
void HAL_PWR_EnterSLEEPMode(uint32_t r, uint8_t e) { (void)r; (void)e; lp_enter(LP_SLEEP); }
void HAL_PWR_EnterSTOPMode(uint32_t r, uint8_t e) {
  (void)e;
#ifdef PWR_LOWPOWERREGULATOR_ON
  lp_enter(r == PWR_LOWPOWERREGULATOR_ON ? LP_STOP1 : LP_STOP0);
#else
  (void)r; lp_enter(LP_STOP0);
#endif
}
void HAL_PWR_EnterSTANDBYMode(void) { lp_enter(LP_STANDBY); }
HAL_StatusTypeDef HAL_PWREx_EnterSTOP0Mode(uint8_t e) { (void)e; lp_enter(LP_STOP0); return HAL_OK; }
HAL_StatusTypeDef HAL_PWREx_EnterSTOP1Mode(uint8_t e) { (void)e; lp_enter(LP_STOP1); return HAL_OK; }
HAL_StatusTypeDef HAL_PWREx_EnterSTOP2Mode(uint8_t e) { (void)e; lp_enter(LP_STOP2); return HAL_OK; }
HAL_StatusTypeDef HAL_PWREx_EnterSHUTDOWNMode(void) { lp_enter(LP_SHUTDOWN); return HAL_OK; }
/* ST's wake-up pin n: pin 1 is the LaunchPad kit's S1 (PA18), pin 2 is S2 (PB8), the others have no pin here. The _LOW forms wake on a falling edge. */
void fr_pwr_wakepin(uint32_t p, int on) {
  uint8_t id = 0, low = 0;
#ifdef PWR_WAKEUP_PIN1
  if (p == PWR_WAKEUP_PIN1) id = 1;
#endif
#ifdef PWR_WAKEUP_PIN1_HIGH
  if (p == PWR_WAKEUP_PIN1_HIGH) id = 1;
#endif
#ifdef PWR_WAKEUP_PIN1_LOW
  if (p == PWR_WAKEUP_PIN1_LOW) { id = 1; low = 0x80; }
#endif
#ifdef PWR_WAKEUP_PIN2
  if (p == PWR_WAKEUP_PIN2) id = 2;
#endif
#ifdef PWR_WAKEUP_PIN2_HIGH
  if (p == PWR_WAKEUP_PIN2_HIGH) id = 2;
#endif
#ifdef PWR_WAKEUP_PIN2_LOW
  if (p == PWR_WAKEUP_PIN2_LOW) { id = 2; low = 0x80; }
#endif
  if (on) lp_wakepin = (uint8_t)(id | low); else if (!id || (lp_wakepin & 3u) == id) lp_wakepin = 0;
}
