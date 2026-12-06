/* Fox Red Labs: the smallest operating-system layer SQLite accepts (SQLITE_OS_OTHER). There are no files: every open fails,
 * so only ":memory:" databases work, and temp tables stay in memory (SQLITE_TEMP_STORE=3). */
#include <string.h>
#include "sqlite3.h"
#include "../shell/sqlshell.h"

static int vOpen(sqlite3_vfs *v, sqlite3_filename n, sqlite3_file *f, int fl, int *o) { (void)v; (void)n; (void)f; (void)fl; (void)o; return SQLITE_CANTOPEN; }
static int vDelete(sqlite3_vfs *v, const char *n, int s) { (void)v; (void)n; (void)s; return SQLITE_OK; }
static int vAccess(sqlite3_vfs *v, const char *n, int fl, int *r) { (void)v; (void)n; (void)fl; *r = 0; return SQLITE_OK; }
static int vFull(sqlite3_vfs *v, const char *n, int nOut, char *out) { (void)v; sqlite3_snprintf(nOut, out, "%s", n); return SQLITE_OK; }
static int vRandom(sqlite3_vfs *v, int n, char *out) {
  static uint32_t s = 0x2545F491u; (void)v; s ^= (uint32_t)sh_now_us();
  for (int i = 0; i < n; i++) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; out[i] = (char)s; }
  return n;
}
static int vSleep(sqlite3_vfs *v, int us) { (void)v; uint64_t e = sh_now_us() + (uint64_t)us; while (sh_now_us() < e) { } return us; }
/* The board has no calendar: time counts from 2026-12-04 00:00 UTC (unix 1796342400) at each reset. */
static int vTime64(sqlite3_vfs *v, sqlite3_int64 *t) { (void)v; *t = 210866760000000LL + 1796342400000LL + (sqlite3_int64)(sh_now_us() / 1000); return SQLITE_OK; }
static int vTime(sqlite3_vfs *v, double *t) { sqlite3_int64 i; vTime64(v, &i); *t = (double)i / 86400000.0; return SQLITE_OK; }
static int vErr(sqlite3_vfs *v, int n, char *b) { (void)v; (void)n; (void)b; return 0; }

static sqlite3_vfs frl_vfs = { 2, 0, 1024, 0, "frl", 0, vOpen, vDelete, vAccess, vFull, 0, 0, 0, 0, vRandom, vSleep, vTime, vErr, vTime64, 0, 0, 0 };

int sqlite3_os_init(void) { return sqlite3_vfs_register(&frl_vfs, 1); }
int sqlite3_os_end(void) { return SQLITE_OK; }
