/* FatFs on the RAM disk: mkfs, mount, write a file, read it back, list the directory, delete, unmount.
 * Same source for the host build (run_native.sh, prints to stdout) and the board builds (FR_BOARD defined, prints on the console):
 *   "FATFS T<n> <name> PASS|FAIL <detail>"   and   "FATFS DONE PASS|FAIL passed=<n> of 8"                                         */
#include <stdio.h>
#include <string.h>
#include "ff_gen_drv.h"
#include "ram_diskio.h"

#ifdef FR_BOARD
#include "stm32_hal_mspm0.h"
void fr_out(const char *s);
#define PUT(s) fr_out(s)
#else
#define PUT(s) fputs(s, stdout)
#endif

static char line[160]; static int passed, total;
#define REPORT(n, name, ok, ...) do { int l = snprintf(line, sizeof line, "FATFS T%d %s %s ", n, name, (ok) ? "PASS" : "FAIL"); \
  l += snprintf(line + l, sizeof line - l, __VA_ARGS__); snprintf(line + l, sizeof line - l, "\r\n"); PUT(line); total++; passed += (ok) ? 1 : 0; } while (0)

#define PAYLOAD 3000u
static FATFS fs; static FIL f; static BYTE work[512]; static char path[4]; static uint8_t wbuf[PAYLOAD], rbuf[PAYLOAD];

int fatfs_ram_test(void) {
  FRESULT r; UINT n = 0; passed = total = 0;
  for (UINT i = 0; i < PAYLOAD; i++) wbuf[i] = (uint8_t)(i * 7u + 3u);
  REPORT(1, "link_driver", FATFS_LinkDriver(&RAMDISK_Driver, path) == 0, "path=%s", path);
  r = f_mkfs(path, FM_ANY, 0, work, sizeof work); REPORT(2, "mkfs", r == FR_OK, "fr=%d", (int)r);
  r = f_mount(&fs, path, 1); REPORT(3, "mount", r == FR_OK, "fr=%d fs_type=%d", (int)r, (int)fs.fs_type);
  char name[16]; snprintf(name, sizeof name, "%sDATA.BIN", path);
  r = f_open(&f, name, FA_CREATE_ALWAYS | FA_WRITE); if (r == FR_OK) { r = f_write(&f, wbuf, PAYLOAD, &n); f_close(&f); }
  REPORT(4, "write", r == FR_OK && n == PAYLOAD, "fr=%d wrote=%u", (int)r, (unsigned)n);
  memset(rbuf, 0, sizeof rbuf); n = 0;
  r = f_open(&f, name, FA_READ); if (r == FR_OK) { r = f_read(&f, rbuf, PAYLOAD, &n); f_close(&f); }
  REPORT(5, "read_back", r == FR_OK && n == PAYLOAD && memcmp(rbuf, wbuf, PAYLOAD) == 0, "fr=%d read=%u equal=%d", (int)r, (unsigned)n, memcmp(rbuf, wbuf, PAYLOAD) == 0);
  DIR d; FILINFO fi; int found = 0; DWORD size = 0;
  r = f_opendir(&d, path);
  while (r == FR_OK && f_readdir(&d, &fi) == FR_OK && fi.fname[0]) { if (strcmp(fi.fname, "DATA.BIN") == 0) { found = 1; size = fi.fsize; } }
  REPORT(6, "list", found && size == PAYLOAD, "found=%d size=%u", found, (unsigned)size);
  r = f_unlink(name); REPORT(7, "delete", r == FR_OK, "fr=%d", (int)r);
  FIL g; r = f_open(&g, name, FA_READ); REPORT(8, "gone", r == FR_NO_FILE, "open after delete returns %d (FR_NO_FILE is 4)", (int)r);
  f_mount(NULL, path, 0); FATFS_UnLinkDriver(path);
  snprintf(line, sizeof line, "FATFS DONE %s passed=%d of 8\r\n", passed == 8 ? "PASS" : "FAIL", passed); PUT(line);
  return passed == 8 ? 0 : 1;
}
#ifndef FR_BOARD
int main(void) { return fatfs_ram_test(); }
#endif
