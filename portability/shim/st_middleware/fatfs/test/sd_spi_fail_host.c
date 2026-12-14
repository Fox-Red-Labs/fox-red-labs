/* Host test: sd_spi_diskio.c reports a failed SPI transfer instead of returning stale data as a good read (Codex review 2026-12-08, item 13).
 * A scripted SD card (SDv2, block addressed) sits behind fake HAL_SPI_* calls. Without the fix the failed block receive was ignored and
 * disk_read returned RES_OK with the buffer unchanged. Cases: a good read, a failed data receive, a failed command send, a failed SPI init. */
#include <stdio.h>
#include <string.h>
#include "stm32_hal_mspm0.h"
#include "sd_spi_diskio.h"

static uint8_t outq[1024]; static int oh, ot;           /* bytes the card will clock out next */
static uint8_t cmdbuf[6]; static int cn;                /* the command frame being collected */
static int app_cmd, fail_recv_len, fail_send, fail_init, calls_after_up;
static uint32_t tick;
static void q(uint8_t b) { outq[ot++ % sizeof outq] = b; }
static void card_byte_in(uint8_t b) {
  if (cn == 0 && (b & 0xC0) != 0x40) return;            /* idle clocks and tokens */
  cmdbuf[cn++] = b; if (cn < 6) return; cn = 0;
  int c = cmdbuf[0] & 0x3F;
  if (c == 55) { app_cmd = 1; q(0xFF); q(0x01); return; }
  if (c == 41 && app_cmd) { app_cmd = 0; q(0xFF); q(0x00); return; }
  app_cmd = 0;
  q(0xFF);
  if (c == 0) q(0x01);
  else if (c == 8) { q(0x01); q(0); q(0); q(0x01); q(0xAA); }
  else if (c == 58) { q(0x00); q(0xC0); q(0xFF); q(0x80); q(0x00); }
  else if (c == 17) { q(0x00); q(0xFF); q(0xFE); for (int i = 0; i < 512; i++) q((uint8_t)(i + 1)); q(0x12); q(0x34); }
  else q(0x00);
}
static uint8_t card_byte_out(void) { return oh < ot ? outq[oh++ % sizeof outq] : 0xFF; }

void HAL_GPIO_WritePin(GPIO_TypeDef *p, uint16_t pin, GPIO_PinState s) { (void)p; (void)pin; (void)s; }
HAL_StatusTypeDef HAL_SPI_Init(SPI_HandleTypeDef *h) { (void)h; return fail_init ? HAL_ERROR : HAL_OK; }
HAL_StatusTypeDef HAL_SPI_Transmit(SPI_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t to) {
  (void)h; (void)to; if (fail_send) return HAL_ERROR; for (int i = 0; i < n; i++) card_byte_in(d[i]); return HAL_OK;
}
HAL_StatusTypeDef HAL_SPI_TransmitReceive(SPI_HandleTypeDef *h, uint8_t *t, uint8_t *r, uint16_t n, uint32_t to) {
  (void)h; (void)to; if (fail_recv_len && n == fail_recv_len) return HAL_ERROR;
  for (int i = 0; i < n; i++) { card_byte_in(t[i]); r[i] = card_byte_out(); } return HAL_OK;
}
uint32_t HAL_GetTick(void) { return tick += 1; }       /* every call is a millisecond, so no wait loop can run for ever */

static int fails;
#define EXPECT(what, got, want) do { int g_ = (int)(got); if (g_ != (int)(want)) { printf("SD_SPI_FAIL FAIL %s: got %d want %d\n", what, g_, (int)(want)); fails++; } } while (0)

int main(void) {
  static SPI_HandleTypeDef h; static GPIO_TypeDef gp; static uint8_t buf[512]; (void)calls_after_up;
  fr_sd_spi.hspi = &h; fr_sd_spi.cs_port = &gp; fr_sd_spi.cs_pin = 1; fr_sd_spi.fast_prescaler = 8;
  const Diskio_drvTypeDef *d = &SD_SPI_Driver;
  EXPECT("init", d->disk_initialize(0), 0);
  memset(buf, 0xEE, sizeof buf);
  EXPECT("good read", d->disk_read(0, buf, 0, 1), RES_OK); EXPECT("good read data", buf[0] == 1 && buf[511] == (uint8_t)512, 1);
  memset(buf, 0xEE, sizeof buf); oh = ot = 0;
  fail_recv_len = 64;                                   /* the 512-byte block arrives in 64-byte pieces: the receive fails */
  EXPECT("failed data receive", d->disk_read(0, buf, 0, 1), RES_ERROR);
  fail_recv_len = 0; oh = ot = 0;
  fail_send = 1; EXPECT("failed command send", d->disk_read(0, buf, 0, 1), RES_ERROR); fail_send = 0; oh = ot = 0;
  EXPECT("read recovers", d->disk_read(0, buf, 0, 1), RES_OK);
  EXPECT("no buffer", d->disk_read(0, 0, 0, 1), RES_PARERR);
  fail_init = 1; EXPECT("failed SPI init", d->disk_initialize(0) & STA_NOINIT, STA_NOINIT); fail_init = 0;
  printf("SD_SPI_FAIL %s\n", fails ? "FAIL" : "PASS");
  return fails ? 1 : 0;
}
