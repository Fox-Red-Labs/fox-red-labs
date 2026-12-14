/* STM32 HAL on MSPM0: chip-independent parts of the layer (see stm32_hal_compat.h). */
#ifdef FR_COMPANION_AM13      /* built by am13e230/stm32g4-hal/compat for the LP-AM13E230: its header replaces the MSPM0 one, see compat/README.md */
#include "st_am13_compat.h"
#else
#include "stm32_hal_mspm0.h"
#endif
#ifndef FR_NOW_MS            /* the millisecond count the calendar runs on: the tick on MSPM0, a counter-derived count in the companion */
#define FR_NOW_MS() uwTick
#endif

uint32_t uwTickPrio = 3u, uwTickFreq = 1u;
#ifdef FR_COMPANION_AM13
uint32_t SystemCoreClock = 200000000u;     /* set to the real clock before main (st_am13_board.c) and by SystemCoreClockUpdate */
#else
uint32_t SystemCoreClock = 32000000u;        /* the real value is set at HAL_Init (fr_clk_init) and moves with ST's clock calls */
#endif
uint32_t HAL_GetTickPrio(void) { return uwTickPrio; }
uint32_t HAL_GetTickFreq(void) { return uwTickFreq; }
HAL_StatusTypeDef HAL_SetTickFreq(uint32_t f) {              /* ST's: 1, 10 or 100 (the tick period in ms); the time base is reprogrammed, and the old value stays if that fails */
  if (f != 1u && f != 10u && f != 100u) return HAL_ERROR;
  if (f == uwTickFreq) return HAL_OK;
  uint32_t prev = uwTickFreq; uwTickFreq = f;
  HAL_StatusTypeDef s = HAL_InitTick(uwTickPrio);
  if (s != HAL_OK) { uwTickFreq = prev; HAL_InitTick(uwTickPrio); }
  return s;
}
#ifdef FR_TICK_TIMER   /* the LP-MSPM0C1104: SysTick does nothing on this chip, a timer makes the tick */
#include "stm32_hal_tick_timer.inc"
#elif !defined(FR_COMPANION_AM13)   /* the companion has no SysTick tick: the SDK's tick is a free-running counter (st_am13_extra.c) */
/* The tick's vector must be the layer's SysTick_Handler (weak) or the program's own (ST's stm32xx_it.c, strong), never the startup file's weak default: both the layer's and the startup's
   definitions are weak, so only the order of the objects on the link line (build.sh puts the layer's first) decides, and a wrong order gave a tick that never counted. Fail loudly instead of hanging. */
extern void Default_Handler(void);
static int systick_vector_ok(void) { return ((volatile uint32_t *)SCB->VTOR)[15] != (((uint32_t)&Default_Handler) | 1u); }
__weak HAL_StatusTypeDef HAL_InitTick(uint32_t p) { uwTickPrio = p; if (!systick_vector_ok()) return HAL_ERROR; return SysTick_Config(FR_CPUCLK_HZ / (1000u / uwTickFreq)) ? HAL_ERROR : HAL_OK; }   /* the tick period is uwTickFreq ms (ST: SystemCoreClock / (1000 / uwTickFreq)); SysTick_Config fails when the reload does not fit 24 bits */
HAL_StatusTypeDef HAL_DeInit(void) { SysTick->CTRL = 0; return HAL_OK; }
__weak void HAL_SuspendTick(void) { SysTick->CTRL &= ~SysTick_CTRL_TICKINT_Msk; }
__weak void HAL_ResumeTick(void) { SysTick->CTRL |= SysTick_CTRL_TICKINT_Msk; }
#endif
__weak void HAL_MspInit(void) { }
__weak void HAL_MspDeInit(void) { }
void SystemInit(void) { }
#ifdef FR_COMPANION_AM13
void SystemCoreClockUpdate(void) { SystemCoreClock = FR_CPUCLK_HZ; }
#else
void SystemCoreClockUpdate(void) { SystemCoreClock = fr_clk_hclk(); }
#endif
uint32_t HAL_GetHalVersion(void) { return 0x01000000u; }

/* ================= C library names ST projects call and TI's library lacks ================= */
/* timegm: struct tm in UTC to time_t (GNU and BSD libraries have it; NMEA parsers use it). The count starts where this library's own gmtime
   starts (asked once, so the answer is right whether time_t counts from 1900 or from 1970). A program's own timegm wins (weak). */
#include <time.h>
__attribute__((section(".text.fr_timegm"))) static int32_t fr_days_from_civil(int32_t y, int32_t m, int32_t d) {      /* days since 1970-01-01 in the proleptic Gregorian calendar */
  y -= m <= 2;
  int32_t era = (y >= 0 ? y : y - 399) / 400;
  int32_t yoe = y - era * 400, doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1, doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}
__attribute__((weak, section(".text.fr_timegm"))) time_t timegm(struct tm *tm) {
  static int32_t epoch_days; static uint8_t known;
  if (!known) { time_t zero = 0; struct tm *e = gmtime(&zero); epoch_days = e ? fr_days_from_civil(e->tm_year + 1900, e->tm_mon + 1, e->tm_mday) : 0; known = 1; }
  int32_t y = tm->tm_year + 1900 + tm->tm_mon / 12, m = tm->tm_mon % 12;
  if (m < 0) { m += 12; y--; }
  int64_t days = (int64_t)fr_days_from_civil(y, m + 1, 1) + (tm->tm_mday - 1) - epoch_days;
  return (time_t)(days * 86400 + (int64_t)tm->tm_hour * 3600 + (int64_t)tm->tm_min * 60 + tm->tm_sec);
}
#ifdef FR_SPI_CR1
uint32_t fr_reg_unused;
#endif                       /* MODIFY_REG's stand-in target for a register that is handled by a function (stm32_hal_compat.h) */
uint32_t HAL_GetREVID(void) { return 0u; }
uint32_t HAL_GetDEVID(void) { return 0u; }
uint32_t HAL_GetUIDw0(void) { return 0u; }
uint32_t HAL_GetUIDw1(void) { return 0u; }
uint32_t HAL_GetUIDw2(void) { return 0u; }
#ifndef FR_COMPANION_AM13
#ifdef FR_COMPANION_AM13
uint32_t HAL_SYSTICK_Config(uint32_t ticks) { return SysTick_Config(ticks); }
#else
uint32_t HAL_SYSTICK_Config(uint32_t ticks) {            /* ticks are cycles of the clock the program believes; the reload counts real CPU cycles (and ST's DIV8 source counts eight cycles) */
  return SysTick_Config(fr_clk_scale_cpu(ticks) * (fr_clk.systick_div8 ? 8u : 1u));
}
#endif
#endif
#ifdef FR_COMPANION_AM13
void HAL_SYSTICK_CLKSourceConfig(uint32_t src) { (void)src; }
#else
void HAL_SYSTICK_CLKSourceConfig(uint32_t src) { fr_clk.systick_div8 = (src == SYSTICK_CLKSOURCE_HCLK_DIV8); }
#endif
__weak void HAL_SYSTICK_Callback(void) { }
void HAL_SYSTICK_IRQHandler(void) { HAL_SYSTICK_Callback(); }

/* RCC: ST's clock calls drive the chip's clock (stm32_hal_rcc.inc, CLOCKS.md). PWR: accepted. */
#ifndef FR_COMPANION_AM13
#include "stm32_hal_rcc.inc"
#include "stm32_ll_rcc.inc"
#else
/* RCC and PWR: accepted, no effect. The clock stays where SysConfig put it (FR_CPUCLK_HZ). */
HAL_StatusTypeDef HAL_RCC_OscConfig(RCC_OscInitTypeDef *o) { (void)o; return HAL_OK; }
HAL_StatusTypeDef HAL_RCC_ClockConfig(RCC_ClkInitTypeDef *c, uint32_t l) { (void)c; (void)l; return HAL_OK; }
HAL_StatusTypeDef HAL_RCCEx_PeriphCLKConfig(RCC_PeriphCLKInitTypeDef *p) { (void)p; return HAL_OK; }
void HAL_RCC_GetOscConfig(RCC_OscInitTypeDef *o) { memset(o, 0, sizeof *o); }
void HAL_RCC_GetClockConfig(RCC_ClkInitTypeDef *c, uint32_t *l) { memset(c, 0, sizeof *c); *l = 0; }
HAL_StatusTypeDef HAL_RCC_DeInit(void) { return HAL_OK; }
void HAL_RCC_EnableCSS(void) { }
void HAL_RCC_DisableCSS(void) { }
void HAL_RCC_MCOConfig(uint32_t m, uint32_t s, uint32_t d) { (void)m; (void)s; (void)d; }
uint32_t HAL_RCC_GetSysClockFreq(void) { return FR_CPUCLK_HZ; }
uint32_t HAL_RCC_GetHCLKFreq(void) { return FR_CPUCLK_HZ; }
uint32_t HAL_RCC_GetPCLK1Freq(void) { return FR_CPUCLK_HZ; }
uint32_t HAL_RCC_GetPCLK2Freq(void) { return FR_CPUCLK_HZ; }
uint32_t HAL_RCCEx_GetPeriphCLKFreq(uint32_t p) { (void)p; return FR_CPUCLK_HZ; }
#endif
HAL_StatusTypeDef HAL_PWREx_ControlVoltageScaling(uint32_t s) { (void)s; return HAL_OK; }
#ifdef __MSPM0L2228__
#include "stm32_hal_lp_l2228.inc"   /* PWR modes, RTC_A calendar, alarms, wake-up timer, tamper, time stamp, backup registers */
#include "stm32_hal_lcd_l2228.inc"  /* ST's LCD calls on the segment LCD controller */
void fr_rtc_poll(void) { }
#else
#ifdef FR_SMALL                /* the policy stays where the last call left it: SLEEP and STOP are separate states, and the debugger must find the chip in RUN afterwards */
void HAL_PWR_EnterSLEEPMode(uint32_t r, uint8_t e) { (void)r; (void)e; DL_SYSCTL_setPowerPolicyRUN0SLEEP0(); SCB->SCR &= ~SCB_SCR_SLEEPDEEP_Msk; __WFI(); }
#else
void HAL_PWR_EnterSLEEPMode(uint32_t r, uint8_t e) { (void)r; (void)e; SCB->SCR &= ~SCB_SCR_SLEEPDEEP_Msk; __WFI(); }
#endif
#ifdef FR_COMPANION_AM13     /* the chip's power states are not set here: the core sleeps until an interrupt */
void HAL_PWR_EnterSTOPMode(uint32_t r, uint8_t e) { (void)r; (void)e; __WFI(); }
void HAL_PWR_EnterSTANDBYMode(void) { __WFI(); }
#else
#ifdef FR_SMALL
void HAL_PWR_EnterSTOPMode(uint32_t r, uint8_t e) { (void)r; (void)e; DL_SYSCTL_setPowerPolicySTOP0(); __WFI(); DL_SYSCTL_setPowerPolicyRUN0SLEEP0(); }
#else
void HAL_PWR_EnterSTOPMode(uint32_t r, uint8_t e) { (void)r; (void)e; DL_SYSCTL_setPowerPolicySTOP0(); __WFI(); }
#endif
void HAL_PWR_EnterSTANDBYMode(void) { DL_SYSCTL_setPowerPolicySTANDBY0(); __WFI(); }
#endif
#endif
HAL_StatusTypeDef HAL_GPIO_LockPin(GPIO_TypeDef *p, uint32_t pin) { (void)p; (void)pin; return HAL_OK; }

/* ================= CRC (software) ================= */
__weak void HAL_CRC_MspInit(CRC_HandleTypeDef *h) { (void)h; }
static uint32_t crc_poly(CRC_HandleTypeDef *h) { return h->Init.DefaultPolynomialUse ? 0x04C11DB7u : h->Init.GeneratingPolynomial; }
static uint32_t crc_init(CRC_HandleTypeDef *h) { return h->Init.DefaultInitValueUse ? 0xFFFFFFFFu : h->Init.InitValue; }
HAL_StatusTypeDef HAL_CRC_Init(CRC_HandleTypeDef *h) {
  /* F4-style handles have no Init fields set: all zero means ST's fixed CRC-32 defaults */
  if (!h->Init.DefaultPolynomialUse && !h->Init.GeneratingPolynomial) h->Init.DefaultPolynomialUse = 1;
  if (!h->Init.DefaultInitValueUse && !h->Init.InitValue) h->Init.DefaultInitValueUse = 1;
  if (!h->InputDataFormat) h->InputDataFormat = CRC_INPUTDATA_FORMAT_WORDS;
  h->fr_crc = crc_init(h); return HAL_OK;
}
HAL_StatusTypeDef HAL_CRC_DeInit(CRC_HandleTypeDef *h) { (void)h; return HAL_OK; }
static uint32_t rev32(uint32_t x) { uint32_t r = 0; for (int i = 0; i < 32; i++) { r = (r << 1) | (x & 1u); x >>= 1; } return r; }
static uint32_t crc_bits(CRC_HandleTypeDef *h, uint32_t crc, uint32_t data, unsigned nbits) {
  uint32_t poly = crc_poly(h), len = h->Init.CRCLength;
  unsigned w = len == CRC_POLYLENGTH_16B ? 16 : len == CRC_POLYLENGTH_8B ? 8 : len == CRC_POLYLENGTH_7B ? 7 : 32;
  uint32_t mask = w == 32 ? 0xFFFFFFFFu : (1u << w) - 1u, top = 1u << (w - 1);
  crc &= mask; poly &= mask;
  for (unsigned i = 0; i < nbits; i++) {
    uint32_t bit = (data >> (nbits - 1 - i)) & 1u;
    uint32_t fb = ((crc & top) ? 1u : 0u) ^ bit;
    crc = (crc << 1) & mask; if (fb) crc ^= poly;
  }
  return crc;
}
uint32_t HAL_CRC_Accumulate(CRC_HandleTypeDef *h, uint32_t *buf, uint32_t len) {
  uint32_t crc = h->fr_crc, inv = h->Init.InputDataInversionMode;
  for (uint32_t i = 0; i < len; i++) {
    uint32_t v; unsigned n;
    if (h->InputDataFormat == CRC_INPUTDATA_FORMAT_BYTES) { v = ((uint8_t *)buf)[i]; n = 8; if (inv == CRC_INPUTDATA_INVERSION_BYTE) v = rev32(v) >> 24; }
    else if (h->InputDataFormat == CRC_INPUTDATA_FORMAT_HALFWORDS) { v = ((uint16_t *)buf)[i]; n = 16; if (inv == CRC_INPUTDATA_INVERSION_BYTE) v = ((rev32(v & 0xFF) >> 24) << 8) | (rev32(v >> 8) >> 24); else if (inv) v = rev32(v) >> 16; }
    else { v = buf[i]; n = 32; if (inv == CRC_INPUTDATA_INVERSION_BYTE) v = (rev32(v & 0xFF) >> 24) | ((rev32((v >> 8) & 0xFF) >> 24) << 8) | ((rev32((v >> 16) & 0xFF) >> 24) << 16) | ((rev32(v >> 24) >> 24) << 24); else if (inv) v = rev32(v); }
    crc = crc_bits(h, crc, v, n);
  }
  h->fr_crc = crc;
  if (h->Init.OutputDataInversionMode == CRC_OUTPUTDATA_INVERSION_ENABLE) {
    uint32_t len2 = h->Init.CRCLength; unsigned w = len2 == CRC_POLYLENGTH_16B ? 16 : len2 == CRC_POLYLENGTH_8B ? 8 : len2 == CRC_POLYLENGTH_7B ? 7 : 32;
    return rev32(crc) >> (32 - w);
  }
  return crc;
}
uint32_t HAL_CRC_Calculate(CRC_HandleTypeDef *h, uint32_t *buf, uint32_t len) { h->fr_crc = crc_init(h); return HAL_CRC_Accumulate(h, buf, len); }
HAL_StatusTypeDef HAL_CRCEx_Polynomial_Set(CRC_HandleTypeDef *h, uint32_t pol, uint32_t length) { h->Init.GeneratingPolynomial = pol; h->Init.CRCLength = length; h->Init.DefaultPolynomialUse = 0; return HAL_OK; }
HAL_StatusTypeDef HAL_CRCEx_Input_Data_Reverse(CRC_HandleTypeDef *h, uint32_t m) { h->Init.InputDataInversionMode = m; return HAL_OK; }
HAL_StatusTypeDef HAL_CRCEx_Output_Data_Reverse(CRC_HandleTypeDef *h, uint32_t m) { h->Init.OutputDataInversionMode = m; return HAL_OK; }

#ifndef __MSPM0L2228__
/* ================= RTC (calendar counted from the tick) ================= */
static uint32_t rtc_secs;            /* seconds since 2000-01-01 00:00:00 at rtc_t0 */
static uint32_t rtc_t0;              /* tick when rtc_secs was set */
static uint32_t rtc_bkp[32];
static struct { uint8_t on, it; uint32_t h, m, s; } rtc_alarm;
static RTC_HandleTypeDef *rtc_h;
static const uint8_t mdays[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
uint8_t RTC_ByteToBcd2(uint8_t v) { return (uint8_t)(((v / 10u) << 4) | (v % 10u)); }
uint8_t RTC_Bcd2ToByte(uint8_t v) { return (uint8_t)(((v >> 4) * 10u) + (v & 0xFu)); }
static uint32_t rtc_now(void) { return rtc_secs + (uint32_t)(FR_NOW_MS() - rtc_t0) / 1000u; }
static uint32_t rtc_leap(uint32_t y) { return (y % 4u == 0 && y % 100u != 0) || y % 400u == 0; }
static void rtc_split(uint32_t secs, uint32_t *y, uint32_t *mo, uint32_t *d, uint32_t *h, uint32_t *mi, uint32_t *s, uint32_t *wd) {
  uint32_t days = secs / 86400u, rem = secs % 86400u; *wd = (days + 5u) % 7u + 1u;   /* 2000-01-01 was a Saturday (6) */
  *h = rem / 3600u; *mi = rem % 3600u / 60u; *s = rem % 60u;
  uint32_t yy = 2000;
  for (;;) { uint32_t n = rtc_leap(yy) ? 366u : 365u; if (days < n) break; days -= n; yy++; }
  uint32_t m = 0;
  for (;; m++) { uint32_t n = mdays[m] + (m == 1 && rtc_leap(yy)); if (days < n) break; days -= n; }
  *y = yy; *mo = m + 1; *d = days + 1;
}
static uint32_t rtc_join(uint32_t y, uint32_t mo, uint32_t d, uint32_t h, uint32_t mi, uint32_t s) {
  uint32_t days = 0;
  for (uint32_t yy = 2000; yy < y; yy++) days += rtc_leap(yy) ? 366u : 365u;
  for (uint32_t m = 1; m < mo; m++) days += mdays[m - 1] + (m == 2 && rtc_leap(y));
  days += d - 1;
  return days * 86400u + h * 3600u + mi * 60u + s;
}
__weak void HAL_RTC_MspInit(RTC_HandleTypeDef *h) { (void)h; }
__weak void HAL_RTC_AlarmAEventCallback(RTC_HandleTypeDef *h) { (void)h; }
HAL_StatusTypeDef HAL_RTC_Init(RTC_HandleTypeDef *h) { rtc_h = h; HAL_RTC_MspInit(h); h->State = 1; return HAL_OK; }
HAL_StatusTypeDef HAL_RTC_DeInit(RTC_HandleTypeDef *h) { (void)h; return HAL_OK; }
HAL_StatusTypeDef HAL_RTC_WaitForSynchro(RTC_HandleTypeDef *h) { (void)h; return HAL_OK; }
HAL_StatusTypeDef HAL_RTC_SetTime(RTC_HandleTypeDef *h, RTC_TimeTypeDef *t, uint32_t f) {
  (void)h; uint32_t y, mo, d, hh, mi, s, wd; rtc_split(rtc_now(), &y, &mo, &d, &hh, &mi, &s, &wd);
  uint32_t H = f == RTC_FORMAT_BCD ? RTC_Bcd2ToByte(t->Hours) : t->Hours, M = f == RTC_FORMAT_BCD ? RTC_Bcd2ToByte(t->Minutes) : t->Minutes, S = f == RTC_FORMAT_BCD ? RTC_Bcd2ToByte(t->Seconds) : t->Seconds;
  rtc_secs = rtc_join(y, mo, d, H, M, S); rtc_t0 = FR_NOW_MS(); return HAL_OK;
}
HAL_StatusTypeDef HAL_RTC_GetTime(RTC_HandleTypeDef *h, RTC_TimeTypeDef *t, uint32_t f) {
  (void)h; uint32_t y, mo, d, hh, mi, s, wd; rtc_split(rtc_now(), &y, &mo, &d, &hh, &mi, &s, &wd);
  t->Hours = f == RTC_FORMAT_BCD ? RTC_ByteToBcd2((uint8_t)hh) : (uint8_t)hh; t->Minutes = f == RTC_FORMAT_BCD ? RTC_ByteToBcd2((uint8_t)mi) : (uint8_t)mi;
  t->Seconds = f == RTC_FORMAT_BCD ? RTC_ByteToBcd2((uint8_t)s) : (uint8_t)s; t->SubSeconds = 999u - (uint32_t)(FR_NOW_MS() - rtc_t0) % 1000u; t->SecondFraction = 999u; t->TimeFormat = 0;
  return HAL_OK;
}
HAL_StatusTypeDef HAL_RTC_SetDate(RTC_HandleTypeDef *h, RTC_DateTypeDef *dt, uint32_t f) {
  (void)h; uint32_t y, mo, d, hh, mi, s, wd; rtc_split(rtc_now(), &y, &mo, &d, &hh, &mi, &s, &wd);
  uint32_t Y = 2000u + (f == RTC_FORMAT_BCD ? RTC_Bcd2ToByte(dt->Year) : dt->Year), M = f == RTC_FORMAT_BCD ? RTC_Bcd2ToByte(dt->Month) : dt->Month, D = f == RTC_FORMAT_BCD ? RTC_Bcd2ToByte(dt->Date) : dt->Date;
  rtc_secs = rtc_join(Y, M, D, hh, mi, s); rtc_t0 = FR_NOW_MS(); return HAL_OK;
}
HAL_StatusTypeDef HAL_RTC_GetDate(RTC_HandleTypeDef *h, RTC_DateTypeDef *dt, uint32_t f) {
  (void)h; uint32_t y, mo, d, hh, mi, s, wd; rtc_split(rtc_now(), &y, &mo, &d, &hh, &mi, &s, &wd);
  dt->Year = f == RTC_FORMAT_BCD ? RTC_ByteToBcd2((uint8_t)(y - 2000u)) : (uint8_t)(y - 2000u); dt->Month = f == RTC_FORMAT_BCD ? RTC_ByteToBcd2((uint8_t)mo) : (uint8_t)mo;
  dt->Date = f == RTC_FORMAT_BCD ? RTC_ByteToBcd2((uint8_t)d) : (uint8_t)d; dt->WeekDay = (uint8_t)wd; return HAL_OK;
}
HAL_StatusTypeDef HAL_RTC_SetAlarm_IT(RTC_HandleTypeDef *h, RTC_AlarmTypeDef *a, uint32_t f) {
  rtc_h = h; rtc_alarm.h = f == RTC_FORMAT_BCD ? RTC_Bcd2ToByte(a->AlarmTime.Hours) : a->AlarmTime.Hours; rtc_alarm.m = f == RTC_FORMAT_BCD ? RTC_Bcd2ToByte(a->AlarmTime.Minutes) : a->AlarmTime.Minutes;
  rtc_alarm.s = f == RTC_FORMAT_BCD ? RTC_Bcd2ToByte(a->AlarmTime.Seconds) : a->AlarmTime.Seconds; rtc_alarm.on = 1; rtc_alarm.it = 1; return HAL_OK;
}
HAL_StatusTypeDef HAL_RTC_SetAlarm(RTC_HandleTypeDef *h, RTC_AlarmTypeDef *a, uint32_t f) { return HAL_RTC_SetAlarm_IT(h, a, f); }
HAL_StatusTypeDef HAL_RTC_DeactivateAlarm(RTC_HandleTypeDef *h, uint32_t alarm) { (void)h; (void)alarm; rtc_alarm.on = 0; return HAL_OK; }
void HAL_RTC_AlarmIRQHandler(RTC_HandleTypeDef *h) { (void)h; }
void HAL_RTCEx_BKUPWrite(RTC_HandleTypeDef *h, uint32_t r, uint32_t d) { (void)h; rtc_bkp[r & 31u] = d; }
uint32_t HAL_RTCEx_BKUPRead(RTC_HandleTypeDef *h, uint32_t r) { (void)h; return rtc_bkp[r & 31u]; }
void fr_rtc_poll(void) {
  static uint32_t last = 0xFFFFFFFFu;
  if (!rtc_alarm.on || (uint32_t)(FR_NOW_MS() - rtc_t0) % 1000u) return;
  uint32_t now = rtc_now(); if (now == last) return; last = now;
  uint32_t y, mo, d, hh, mi, s, wd; rtc_split(now, &y, &mo, &d, &hh, &mi, &s, &wd);
  if (hh == rtc_alarm.h && mi == rtc_alarm.m && s == rtc_alarm.s) { if (rtc_alarm.it) HAL_RTC_AlarmAEventCallback(rtc_h); }
}

#endif /* __MSPM0L2228__: the RTC is in stm32_hal_lp_l2228.inc */

#ifndef FR_COMPANION_AM13
/* DWT->CYCCNT from SysTick: ticks * cycles per tick + elapsed cycles in this tick. Valid while SysTick runs at the CPU clock (HAL_Init). */
static FR_DWT_TypeDef dwt_state;
FR_CoreDebug_TypeDef fr_coredebug;
FR_DWT_TypeDef *fr_dwt(void) {
  uint32_t t1, v, t2;
  do { t1 = uwTick; v = SysTick->VAL; t2 = uwTick; } while (t1 != t2);
  uint32_t per = SysTick->LOAD + 1u;
  dwt_state.CYCCNT = t1 * per + (per - 1u - v);
  return &dwt_state;
}
#endif
