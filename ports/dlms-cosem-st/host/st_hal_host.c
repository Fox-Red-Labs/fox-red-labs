#include "meter_port.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <poll.h>
#include <unistd.h>
#include <errno.h>

uint32_t HAL_GetTick(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint32_t)(t.tv_sec * 1000u + t.tv_nsec / 1000000u); }

HAL_StatusTypeDef HAL_UART_Transmit(UART_HandleTypeDef *h, const uint8_t *d, uint16_t n, uint32_t timeout) {
  (void)timeout; uint16_t o = 0; int spins = 0;
  while (o < n) { ssize_t w = write(h->fd, d + o, n - o); if (w < 0) { if (errno == EAGAIN || errno == EINTR) { if (++spins > 10000) return HAL_TIMEOUT; usleep(200); continue; } return HAL_ERROR; } o += (uint16_t)w; }
  return HAL_OK;
}
HAL_StatusTypeDef HAL_UART_Receive(UART_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t timeout) {
  for (uint16_t i = 0; i < n; i++) {
    struct pollfd p = { h->fd, POLLIN, 0 };
    if (poll(&p, 1, (int)timeout) <= 0 || !(p.revents & POLLIN)) return HAL_TIMEOUT;
    if (read(h->fd, &d[i], 1) != 1) return HAL_TIMEOUT;
  }
  return HAL_OK;
}

/* RTC: a counter of seconds that starts at the Mac's clock and moves with the monotonic tick, like the layer's. */
static uint32_t rtc_secs, rtc_t0; static int rtc_ready;
static void rtc_init(void) { if (!rtc_ready) { rtc_secs = (uint32_t)time(NULL); rtc_t0 = HAL_GetTick(); rtc_ready = 1; } }
static uint32_t rtc_now(void) { rtc_init(); return rtc_secs + (HAL_GetTick() - rtc_t0) / 1000u; }
static void split(uint32_t e, int *y, int *mo, int *d, int *hh, int *mi, int *s) {
  time_t t = e; struct tm tm; gmtime_r(&t, &tm); *y = tm.tm_year + 1900; *mo = tm.tm_mon + 1; *d = tm.tm_mday; *hh = tm.tm_hour; *mi = tm.tm_min; *s = tm.tm_sec;
}
static uint32_t join(int y, int mo, int d, int hh, int mi, int s) {
  struct tm tm; memset(&tm, 0, sizeof tm); tm.tm_year = y - 1900; tm.tm_mon = mo - 1; tm.tm_mday = d; tm.tm_hour = hh; tm.tm_min = mi; tm.tm_sec = s; return (uint32_t)timegm(&tm);
}
HAL_StatusTypeDef HAL_RTC_GetTime(RTC_HandleTypeDef *h, RTC_TimeTypeDef *t, uint32_t f) { (void)h; (void)f; int y, mo, d, hh, mi, s; split(rtc_now(), &y, &mo, &d, &hh, &mi, &s); t->Hours = hh; t->Minutes = mi; t->Seconds = s; return HAL_OK; }
HAL_StatusTypeDef HAL_RTC_GetDate(RTC_HandleTypeDef *h, RTC_DateTypeDef *dt, uint32_t f) { (void)h; (void)f; int y, mo, d, hh, mi, s; split(rtc_now(), &y, &mo, &d, &hh, &mi, &s); dt->Year = (uint8_t)(y - 2000); dt->Month = mo; dt->Date = d; return HAL_OK; }
HAL_StatusTypeDef HAL_RTC_SetTime(RTC_HandleTypeDef *h, RTC_TimeTypeDef *t, uint32_t f) { (void)h; (void)f; int y, mo, d, hh, mi, s; split(rtc_now(), &y, &mo, &d, &hh, &mi, &s); rtc_secs = join(y, mo, d, t->Hours, t->Minutes, t->Seconds); rtc_t0 = HAL_GetTick(); return HAL_OK; }
HAL_StatusTypeDef HAL_RTC_SetDate(RTC_HandleTypeDef *h, RTC_DateTypeDef *dt, uint32_t f) { (void)h; (void)f; int y, mo, d, hh, mi, s; split(rtc_now(), &y, &mo, &d, &hh, &mi, &s); rtc_secs = join(2000 + dt->Year, dt->Month, dt->Date, hh, mi, s); rtc_t0 = HAL_GetTick(); return HAL_OK; }

/* Flash: an image in memory, saved to a file after each change, so a restart keeps it. 1 to 0 only, as real flash. */
static uint8_t *img; static uint32_t img_bytes; static char img_file[512]; uint32_t host_flash_programs, host_flash_erases;
static void save(void) { FILE *f = fopen(img_file, "wb"); if (f) { fwrite(img, 1, img_bytes, f); fclose(f); } }
int host_flash_open(const char *file, uint32_t bytes) {
  img = malloc(bytes); if (!img) return -1; img_bytes = bytes; memset(img, 0xFF, bytes); snprintf(img_file, sizeof img_file, "%s", file);
  FILE *f = fopen(file, "rb"); if (f) { size_t n = fread(img, 1, bytes, f); (void)n; fclose(f); } else save();
  return 0;
}
uint64_t host_flash_rd64(uint32_t a) { uint64_t v = ~0ull; if (img && a + 8 <= img_bytes) memcpy(&v, img + a, 8); return v; }
HAL_StatusTypeDef HAL_FLASH_Unlock(void) { return HAL_OK; }
HAL_StatusTypeDef HAL_FLASH_Lock(void) { return HAL_OK; }
HAL_StatusTypeDef HAL_FLASHEx_Erase(FLASH_EraseInitTypeDef *e, uint32_t *pe) {
  for (uint32_t p = 0; p < e->NbPages; p++) { uint32_t a = (e->Page + p) * FLASH_PAGE_SIZE; if (a + FLASH_PAGE_SIZE > img_bytes) return HAL_ERROR; memset(img + a, 0xFF, FLASH_PAGE_SIZE); host_flash_erases++; }
  if (pe) *pe = 0xFFFFFFFFu; save(); return HAL_OK;
}
HAL_StatusTypeDef HAL_FLASH_Program(uint32_t type, uint32_t addr, uint64_t data) {
  (void)type; if ((addr & 7u) || addr + 8 > img_bytes) return HAL_ERROR;
  uint64_t old; memcpy(&old, img + addr, 8);
  if ((old & data) != data) return HAL_ERROR;      /* would need a 0 to 1 change: erase first */
  data &= old; memcpy(img + addr, &data, 8); host_flash_programs++; save(); return HAL_OK;
}
