/* Native meter: DLMS server on the slave end of a pseudo-terminal. Prints "PTY <path>" and serves until SIGTERM. */
#define _DARWIN_C_SOURCE
#define _DEFAULT_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <fcntl.h>
#include <unistd.h>
#include <termios.h>
#include <time.h>
#include "meter_app.h"
#include "meter_store.h"
#include "meter_heap.h"

static volatile sig_atomic_t stop;
static void on_sig(int s) { (void)s; stop = 1; }

int main(int argc, char **argv) {
  setenv("TZ", "UTC", 1); tzset();   /* the stack turns date-times into epoch with mktime: on a target there is no time zone, so make the host the same */
  const char *flash = "meter-flash.img"; uint32_t power = 3600, cap = 1, prefill = 0;
  for (int i = 1; i < argc - 1; i++) {
    if (!strcmp(argv[i], "--flash")) flash = argv[i + 1];
    else if (!strcmp(argv[i], "--power")) power = (uint32_t)atoi(argv[i + 1]);
    else if (!strcmp(argv[i], "--prefill")) prefill = (uint32_t)atoi(argv[i + 1]);
    else if (!strcmp(argv[i], "--capture")) cap = (uint32_t)atoi(argv[i + 1]);
  }
  int m = posix_openpt(O_RDWR | O_NOCTTY); if (m < 0 || grantpt(m) || unlockpt(m)) { perror("pty"); return 2; }
  struct termios t; tcgetattr(m, &t); cfmakeraw(&t); tcsetattr(m, TCSANOW, &t);
  fcntl(m, F_SETFL, fcntl(m, F_GETFL) | O_NONBLOCK);
  static UART_HandleTypeDef u; static RTC_HandleTypeDef r; u.fd = m;
  if (host_flash_open(flash, (METER_STORE_PAGES + 1) * FLASH_PAGE_SIZE)) return 2;
  signal(SIGTERM, on_sig); signal(SIGINT, on_sig);
  printf("PTY %s\n", ptsname(m)); fflush(stdout);
  usleep(300000);          /* let the client open the slave end: a boot line written before that has nowhere to go */
  int rc = meter_init(&u, &r, 0);
  if (rc) { fprintf(stderr, "meter_init failed %d\n", rc); return 3; }
  if (prefill && store_count(REC_LOAD) == 0) { uint32_t now = meter_epoch(); for (uint32_t k = 0; k < prefill; k++) store_append(REC_LOAD, now - prefill + k, 0); }   /* test aid: synthetic past rows */
  meter_set_sim_power_w(power); meter_set_capture_period_s(cap);
  while (!stop) { meter_poll(); usleep(1000); }
  const meter_stats_t *s = meter_stats();
  printf("STATS heap_peak=%u heap_fails=%u rx=%u tx=%u frames=%u captures=%u store_errors=%u ic_saves=%u energy_wh=%u ic=%u flash_programs=%u flash_erases=%u\n",
         meter_heap_peak(), meter_heap_fails(), s->rx_bytes, s->tx_bytes, s->frames_out, s->captures, s->store_errors, s->ic_saves, s->energy_wh, s->last_ic, host_flash_programs, host_flash_erases);
  return 0;
}
