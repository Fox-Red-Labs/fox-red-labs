/* Fox Red Labs: the SQL prompt for the SQLite port. See ports/sqlite/README.md for the line format.
 * Reply to every line: zero or more "ROW v1|v2|..." lines, then "OK <rows> <microseconds>" or "ERR <message>".
 * Dot commands: .ver  .ins <n> [t0]  .stat [reset]  .echo 0|1 (board layer)  .speedtest <size> (board layer). */
#include <string.h>
#include "sqlite3.h"
#include "sqlshell.h"

static sqlite3 *db;
void (*sh_extra)(const char *line);

static void puts_(const char *s) { sh_write(s, (int)strlen(s)); }

static void reply_err(const char *msg) {
  char b[200]; sqlite3_snprintf(sizeof b, b, "ERR %.180s\n", msg); puts_(b);
}

static void reply_ok(sqlite3_int64 rows, uint64_t t0) {
  char b[80]; uint64_t us = sh_now_us() - t0;
  sqlite3_snprintf(sizeof b, b, "OK %lld %llu\n", rows, (sqlite3_uint64)us); puts_(b);
}

int sh_init(void) {
  int rc = sqlite3_open(":memory:", &db);
  if (rc != SQLITE_OK) return rc;
  return SQLITE_OK;
}

/* Run SQL (one or more statements in a line). Rows returned by a statement are printed; the count in the OK line is the
 * number of rows printed, plus the rows changed by inserts, updates and deletes. */
static void run_sql(const char *sql) {
  uint64_t t0 = sh_now_us();
  sqlite3_int64 rows = 0, ch0 = sqlite3_total_changes64(db);
  const char *tail = sql; int rc = SQLITE_OK;
  while (*tail) {
    sqlite3_stmt *st = 0;
    rc = sqlite3_prepare_v2(db, tail, -1, &st, &tail);
    if (rc != SQLITE_OK) { reply_err(sqlite3_errmsg(db)); return; }
    if (!st) continue;  /* whitespace or comment only */
    int nc = sqlite3_column_count(st);
    while ((rc = sqlite3_step(st)) == SQLITE_ROW) {
      char line[260]; int n = 0; line[n++] = 'R'; line[n++] = 'O'; line[n++] = 'W'; line[n++] = ' ';
      for (int i = 0; i < nc; i++) {
        const unsigned char *v = sqlite3_column_text(st, i);
        if (i) line[n++] = '|';
        const char *s = v ? (const char *)v : "NULL";
        int l = (int)strlen(s); if (l > 60) l = 60;
        if (n + l > 250) l = 250 - n;
        memcpy(line + n, s, (size_t)l); n += l;
      }
      line[n++] = '\n'; sh_write(line, n);
      rows++;
    }
    if (rc != SQLITE_DONE) {
      char m[160]; sqlite3_snprintf(sizeof m, m, "%s", sqlite3_errmsg(db));
      sqlite3_finalize(st); reply_err(m); return;
    }
    sqlite3_finalize(st);
  }
  reply_ok(rows + (sqlite3_total_changes64(db) - ch0), t0);
}

/* .ins n [t0|t1]: n prepared inserts into t0 or t1 (a INTEGER, b INTEGER, c TEXT; t1 is the default) in one transaction.
 * a = i, b = (i * 7919) % 10007, c = 'item-' followed by i as five digits. */
static void cmd_ins(int n, const char *tab) {
  uint64_t t0 = sh_now_us(); sqlite3_stmt *st = 0; char c[24]; char sql[80]; int rc;
  sqlite3_snprintf(sizeof sql, sql, "INSERT INTO %s(a,b,c) VALUES(?1,?2,?3)", tab);
  if (sqlite3_exec(db, "BEGIN", 0, 0, 0) != SQLITE_OK) { reply_err(sqlite3_errmsg(db)); return; }
  rc = sqlite3_prepare_v2(db, sql, -1, &st, 0);
  for (int i = 1; rc == SQLITE_OK && i <= n; i++) {
    sqlite3_snprintf(sizeof c, c, "item-%05d", i);
    sqlite3_bind_int(st, 1, i); sqlite3_bind_int(st, 2, (int)(((long long)i * 7919) % 10007));
    sqlite3_bind_text(st, 3, c, -1, SQLITE_TRANSIENT);
    rc = sqlite3_step(st); if (rc == SQLITE_DONE) rc = SQLITE_OK;
    sqlite3_reset(st);
  }
  if (st) sqlite3_finalize(st);
  if (rc != SQLITE_OK) { char m[160]; sqlite3_snprintf(sizeof m, m, "%s", sqlite3_errmsg(db)); sqlite3_exec(db, "ROLLBACK", 0, 0, 0); reply_err(m); return; }
  rc = sqlite3_exec(db, "COMMIT", 0, 0, 0);
  if (rc != SQLITE_OK) { reply_err(sqlite3_errmsg(db)); return; }
  reply_ok(n, t0);
}

static void cmd_stat(int reset) {
  sqlite3_int64 cur = 0, hi = 0, mx = 0, mh = 0, cnt = 0, ch = 0; char b[200];
  sqlite3_status64(SQLITE_STATUS_MEMORY_USED, &cur, &hi, 0);
  sqlite3_status64(SQLITE_STATUS_MALLOC_SIZE, &mx, &mh, 0);
  sqlite3_status64(SQLITE_STATUS_MALLOC_COUNT, &cnt, &ch, 0);
  sqlite3_snprintf(sizeof b, b, "STAT mem_used=%lld mem_high=%lld malloc_size_high=%lld malloc_count=%lld\n", cur, hi, mh, cnt);
  puts_(b);
  if (reset) { sqlite3_status64(SQLITE_STATUS_MEMORY_USED, &cur, &hi, 1); sqlite3_status64(SQLITE_STATUS_MALLOC_SIZE, &mx, &mh, 1); }
  puts_("OK 0 0\n");
}

void sh_line(const char *line) {
  while (*line == ' ' || *line == '\t') line++;
  if (!*line) { puts_("OK 0 0\n"); return; }
  if (line[0] == '.') {
    if (!strcmp(line, ".ver")) { char b[160]; sqlite3_snprintf(sizeof b, b, "VER %s %s\nOK 0 0\n", sqlite3_libversion(), sqlite3_sourceid()); puts_(b); return; }
    if (!strncmp(line, ".ins ", 5)) {
      int n = 0; const char *p = line + 5, *tab = "t1";
      for (; *p >= '0' && *p <= '9'; p++) n = n * 10 + (*p - '0');
      if (!strcmp(p, " t0")) tab = "t0"; else if (*p) { reply_err("usage: .ins <n> [t0]"); return; }
      cmd_ins(n, tab); return; }
    if (!strcmp(line, ".stat")) { cmd_stat(0); return; }
    if (!strcmp(line, ".stat reset")) { cmd_stat(1); return; }
    if (sh_extra) { sh_extra(line); return; }
    reply_err("unknown dot command"); return;
  }
  run_sql(line);
}
