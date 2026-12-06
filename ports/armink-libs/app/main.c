/* FlashDB, CmBacktrace and letter-shell on the LP-EM-CC2340R5 (Cortex-M0+, 512 kB flash, 36 kB RAM) and, with -DARMINK_G3519, on the
 * LP-MSPM0G3519 (Cortex-M0+, 512 kB flash, 128 kB RAM), no radio, no RTOS.
 * letter-shell is the console front end; every test is a shell command the Mac drives (host/armink_test.py). */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#ifdef ARMINK_G3519
#include <ti/devices/msp/msp.h>
#else
#include <ti/drivers/Board.h>
#include <NoRTOS.h>
#include <ti/drivers/dpl/ClockP.h>
#endif
#include "hal.h"
#include "fal_stats.h"
#include "shell.h"
#include <flashdb.h>
#include "cm_backtrace.h"

#define P hal_printf
volatile uint32_t g_stage;

/* ------------------------------------------------------------------ shell glue */
static Shell shell;
static char shell_buf[128 * 3];
static signed short sh_write(char *d, unsigned short n) { hal_write(d, n); return (signed short)n; }
static signed short sh_read(char *d, unsigned short n) { return (signed short)hal_read(d, n); }

/* ------------------------------------------------------------------ helpers */
static uint32_t mix(uint32_t x)
{
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}
static void sort_u32(uint32_t *a, int n)
{
    for (int i = 1; i < n; i++) { uint32_t v = a[i]; int j = i - 1; while (j >= 0 && a[j] > v) { a[j + 1] = a[j]; j--; } a[j + 1] = v; }
}
static int arg_int(int argc, char **argv, int i, int def) { return i < argc ? atoi(argv[i]) : def; }

/* ------------------------------------------------------------------ databases */
static struct fdb_kvdb kvdb;
static struct fdb_tsdb tsdb;
static struct fdb_default_kv kv_default = { NULL, 0 };
static int kv_rc = -1, ts_rc = -1;
static uint32_t kv_init_us, ts_init_us;
static fdb_time_t ts_last;

static fdb_time_t ts_clock(void) { return ++ts_last; }

static void kv_open(void)
{
    if (kvdb.parent.init_ok) fdb_kvdb_deinit(&kvdb);
    memset(&kvdb, 0, sizeof kvdb);
    uint32_t t0 = hal_us();
    kv_rc = fdb_kvdb_init(&kvdb, "kv", "kvdb", &kv_default, NULL);
    kv_init_us = hal_us() - t0;
}
static void ts_open(void)
{
    if (tsdb.parent.init_ok) fdb_tsdb_deinit(&tsdb);
    memset(&tsdb, 0, sizeof tsdb);
    uint32_t t0 = hal_us();
    ts_rc = fdb_tsdb_init(&tsdb, "ts", "tsdb", ts_clock, 16, NULL);
    ts_init_us = hal_us() - t0;
    fdb_tsdb_control(&tsdb, FDB_TSDB_CTRL_GET_LAST_TIME, &ts_last);
}

static void print_erases(const char *tag)
{
    P("%s total=%u erase_ms=%u prog_calls=%u prog_bytes=%u prog_ms=%u errs=%u/%u refused=%u\n", tag, (unsigned)g_fal.erase_total,
      (unsigned)(g_fal.erase_us / 1000), (unsigned)g_fal.prog_calls, (unsigned)g_fal.prog_bytes, (unsigned)(g_fal.prog_us / 1000),
      (unsigned)g_fal.erase_err, (unsigned)g_fal.prog_err, (unsigned)g_fal.refused);
}

/* ------------------------------------------------------------------ key values */
struct kvval { uint32_t a, b, c, d; };
static void kv_make(struct kvval *v, int i, uint32_t ver)
{
    v->a = (uint32_t)i; v->b = ver; v->c = mix((uint32_t)i * 0x9E3779B1U ^ ver); v->d = mix(v->c + 1);
}
static void kv_name(char *k, int i) { k[0] = 'k'; for (int d = 4; d >= 1; d--) { k[d] = (char)('0' + i % 10); i /= 10; } k[5] = 0; }

static uint32_t tbuf[512];

static fdb_err_t kv_put(const char *key, const void *v, size_t n)
{
    struct fdb_blob blob;
    return fdb_kv_set_blob(&kvdb, key, fdb_blob_make(&blob, v, n));
}
static int kv_get(const char *key, void *v, size_t n)
{
    struct fdb_blob blob;
    return (int)fdb_kv_get_blob(&kvdb, key, fdb_blob_make(&blob, v, n));
}

static int cmd_kvfill(int argc, char **argv)
{
    int n = arg_int(argc, argv, 1, 500), ver = arg_int(argc, argv, 2, 1), bad = 0, i;
    char key[8]; struct kvval v;
    uint32_t t_all = hal_us(), e0 = g_fal.erase_total, mx = 0;
    if (n > 512) n = 512;
    for (i = 0; i < n; i++) {
        kv_name(key, i); kv_make(&v, i, (uint32_t)ver);
        uint32_t t0 = hal_us();
        if (kv_put(key, &v, sizeof v) != FDB_NO_ERR) bad++;
        tbuf[i] = hal_us() - t0; if (tbuf[i] > mx) mx = tbuf[i];
    }
    t_all = hal_us() - t_all;
    uint32_t sum = 0; for (i = 0; i < n; i++) sum += tbuf[i];
    sort_u32(tbuf, n);
    P("KVFILL n=%d ver=%d errors=%d total_us=%u mean_us=%u median_us=%u max_us=%u erases=%u\n", n, ver, bad, (unsigned)t_all,
      (unsigned)(sum / n), (unsigned)tbuf[n / 2], (unsigned)mx, (unsigned)(g_fal.erase_total - e0));
    return 0;
}
SHELL_EXPORT_CMD(SHELL_CMD_PERMISSION(0)|SHELL_CMD_TYPE(SHELL_TYPE_CMD_MAIN)|SHELL_CMD_DISABLE_RETURN, kvfill, cmd_kvfill, kvfill [n] [ver]: write n keys);

static int kv_check_all(int n, uint32_t ver, int *missing, int *bad, uint32_t *med, uint32_t *tot)
{
    char key[8]; struct kvval v, w; int ok = 0, i;
    *missing = *bad = 0; uint32_t t_all = hal_us();
    for (i = 0; i < n; i++) {
        kv_name(key, i); kv_make(&w, i, ver); memset(&v, 0, sizeof v);
        uint32_t t0 = hal_us();
        int got = kv_get(key, &v, sizeof v);
        tbuf[i] = hal_us() - t0;
        if (got == 0) (*missing)++; else if (got != (int)sizeof v || memcmp(&v, &w, sizeof v)) (*bad)++; else ok++;
    }
    *tot = hal_us() - t_all; sort_u32(tbuf, n); *med = tbuf[n / 2];
    return ok;
}
static int cmd_kvcheck(int argc, char **argv)
{
    int n = arg_int(argc, argv, 1, 500), ver = arg_int(argc, argv, 2, 1), miss, bad; uint32_t med, tot;
    if (n > 512) n = 512;
    int ok = kv_check_all(n, (uint32_t)ver, &miss, &bad, &med, &tot);
    P("KVCHECK n=%d ver=%d ok=%d missing=%d bad=%d total_us=%u median_read_us=%u\n", n, ver, ok, miss, bad, (unsigned)tot, (unsigned)med);
    return 0;
}
SHELL_EXPORT_CMD(SHELL_CMD_PERMISSION(0)|SHELL_CMD_TYPE(SHELL_TYPE_CMD_MAIN)|SHELL_CMD_DISABLE_RETURN, kvcheck, cmd_kvcheck, kvcheck [n] [ver]: read n keys back);

/* Overwrite every key `rounds` times. A set call that erased a sector is a garbage-collection pass. */
static int cmd_kvchurn(int argc, char **argv)
{
    int n = arg_int(argc, argv, 1, 500), rounds = arg_int(argc, argv, 2, 14), r, i, bad = 0, gc = 0, secs = 0, miss, cb;
    int start = arg_int(argc, argv, 3, 100);
    uint32_t med, tot, pauses[40], maxp = 0, set_us = 0, sets = 0; char key[8]; struct kvval v;
    if (n > 512) n = 512;
    memset(pauses, 0, sizeof pauses);
    for (r = 0; r < rounds; r++) {
        uint32_t ver = (uint32_t)(start + r);
        for (i = 0; i < n; i++) {
            kv_name(key, i); kv_make(&v, i, ver);
            uint32_t e0 = g_fal.erase_total, t0 = hal_us();
            if (kv_put(key, &v, sizeof v) != FDB_NO_ERR) bad++;
            uint32_t dt = hal_us() - t0; set_us += dt; sets++;
            if (g_fal.erase_total != e0) {
                if (gc < 40) pauses[gc] = dt;
                gc++; secs += (int)(g_fal.erase_total - e0); if (dt > maxp) maxp = dt;
            }
        }
        int ok = kv_check_all(n, ver, &miss, &cb, &med, &tot);
        P("CHURN round=%d ver=%u ok=%d missing=%d bad=%d gc_so_far=%d\n", r + 1, (unsigned)ver, ok, miss, cb, gc);
        bad += miss + cb;
    }
    int np = gc < 40 ? gc : 40; sort_u32(pauses, np);
    P("KVCHURN n=%d rounds=%d sets=%u errors_or_bad=%d gc_runs=%d sectors_erased=%d gc_pause_median_us=%u gc_pause_max_us=%u mean_set_us=%u\n",
      n, rounds, (unsigned)sets, bad, gc, secs, np ? (unsigned)pauses[np / 2] : 0u, (unsigned)maxp, (unsigned)(set_us / sets));
    return 0;
}
SHELL_EXPORT_CMD(SHELL_CMD_PERMISSION(0)|SHELL_CMD_TYPE(SHELL_TYPE_CMD_MAIN)|SHELL_CMD_DISABLE_RETURN, kvchurn, cmd_kvchurn, kvchurn [n] [rounds] [startver]: overwrite until GC);

static int cmd_kvwipe(int argc, char **argv)
{
    (void)argc; (void)argv;
    const struct fal_partition *p = fal_partition_find("kvdb");
    uint32_t t0 = hal_us();
    fal_partition_erase_all(p);
    P("KVWIPE erase_us=%u\n", (unsigned)(hal_us() - t0));
    kv_open();
    P("KVOPEN rc=%d init_us=%u\n", kv_rc, (unsigned)kv_init_us);
    return 0;
}
SHELL_EXPORT_CMD(SHELL_CMD_PERMISSION(0)|SHELL_CMD_TYPE(SHELL_TYPE_CMD_MAIN)|SHELL_CMD_DISABLE_RETURN, kvwipe, cmd_kvwipe, erase the key-value partition and open it);

#ifdef ARMINK_G3519
#define MARK(n, k) do { g_mark.opn = (n); g_mark.key = (k); } while (0)
#else
#define MARK(n, k) do { } while (0)
#endif
/* Power-cut test: each pass writes rec[seq%32] then ctr. Cut at any point; kvverify judges. */
#define NREC 32
static int cmd_kvloop(int argc, char **argv)
{
    (void)argc; (void)argv;
    struct kvval v; char key[8]; uint32_t seq = 0;
    if (kv_get("ctr", &v, sizeof v) == sizeof v) seq = v.a;
    P("LOOP start seq=%u\n", (unsigned)seq);
    for (;;) {
        seq++;
        key[0] = 'r'; key[1] = (char)('0' + (seq % NREC) / 10); key[2] = (char)('0' + (seq % NREC) % 10); key[3] = 0;
        v.a = seq; v.b = mix(seq); v.c = mix(seq + 7); v.d = seq % NREC;
        MARK(seq, 1 + (seq % NREC));
        kv_put(key, &v, sizeof v);
        MARK(seq, 33);
        kv_put("ctr", &v, sizeof v);
        MARK(seq, 0);
        if ((seq & 31) == 0) P("L %u %u %u %u %u\n", (unsigned)seq, (unsigned)hal_us(), (unsigned)g_fal.erase_total, (unsigned)g_fal.prog_us, (unsigned)g_fal.erase_us);
    }
}
SHELL_EXPORT_CMD(SHELL_CMD_PERMISSION(0)|SHELL_CMD_TYPE(SHELL_TYPE_CMD_MAIN)|SHELL_CMD_DISABLE_RETURN, kvloop, cmd_kvloop, write forever for the power-cut test);

#ifdef ARMINK_G3519
static int cmd_kvinj(int argc, char **argv)
{
    /* kvinj <1 program|2 erase> <calls to skip> <microseconds to wait after the command starts> */
    if (argc < 4) return 0;
    g_inj.loops = (uint32_t)strtoul(argv[3], 0, 0) * 20u; g_inj.skip = (uint32_t)strtoul(argv[2], 0, 0); g_inj.kind = (uint32_t)strtoul(argv[1], 0, 0);
    P("INJ armed kind=%u skip=%u loops=%u\n", (unsigned)g_inj.kind, (unsigned)g_inj.skip, (unsigned)g_inj.loops);
    return 0;
}
SHELL_EXPORT_CMD(SHELL_CMD_PERMISSION(0)|SHELL_CMD_TYPE(SHELL_TYPE_CMD_MAIN)|SHELL_CMD_DISABLE_RETURN, kvinj, cmd_kvinj, kvinj kind skip us: reset the chip inside a flash call);
#endif
static int cmd_kvverify(int argc, char **argv)
{
    (void)argc; (void)argv;
    struct kvval v, c; char key[8]; int k, bad = 0, have = 0; uint32_t M = 0, C = 0;
    uint32_t seqs[NREC]; int present[NREC];
    int has_ctr = kv_get("ctr", &c, sizeof c) == sizeof c;
    if (has_ctr && (c.b != mix(c.a) || c.c != mix(c.a + 7))) bad++;
    if (has_ctr) C = c.a;
    for (k = 0; k < NREC; k++) {
        key[0] = 'r'; key[1] = (char)('0' + k / 10); key[2] = (char)('0' + k % 10); key[3] = 0;
        present[k] = kv_get(key, &v, sizeof v) == sizeof v;
        if (!present[k]) continue;
        have++;
        if (v.b != mix(v.a) || v.c != mix(v.a + 7) || v.d != (uint32_t)k || v.a % NREC != (uint32_t)k) bad++;
        seqs[k] = v.a; if (v.a > M) M = v.a;
    }
    /* every record must be the newest write at or below M for its slot; ctr is M or M-1 */
    int stale = 0;
    for (k = 0; k < NREC; k++) {
        if (M == 0) break;
        int64_t e = -1; for (int64_t s = M; s > (int64_t)M - NREC && s >= 1; s--) if (s % NREC == k) { e = s; break; }
        if (e < 0) { if (present[k]) bad++; continue; }
        if (!present[k] || seqs[k] != (uint32_t)e) stale++;
    }
    int ctr_ok = M == 0 ? !has_ctr || C <= 1 : (has_ctr && (C == M || C + 1 == M));
    P("KEYS ctr=");
    if (has_ctr) P("%u", (unsigned)C); else P("-");
    for (k = 0; k < NREC; k++) { if (present[k]) P(" %u", (unsigned)seqs[k]); else P(" -"); }
    P("\n");
    P("KVVERIFY ok=%d records=%d max_seq=%u ctr=%u torn=%d stale=%d ctr_ok=%d\n", (bad == 0 && stale == 0 && ctr_ok), have, (unsigned)M, (unsigned)C, bad, stale, ctr_ok);
    return 0;
}
SHELL_EXPORT_CMD(SHELL_CMD_PERMISSION(0)|SHELL_CMD_TYPE(SHELL_TYPE_CMD_MAIN)|SHELL_CMD_DISABLE_RETURN, kvverify, cmd_kvverify, check the power-cut loop records);


/* Raw flash dump for post-mortems: hexd <addr> <words> prints the words as hex. */
static int cmd_hexd(int argc, char **argv)
{
    if (argc < 3) return 0;
    uint32_t a = (uint32_t)strtoul(argv[1], 0, 0), n = (uint32_t)strtoul(argv[2], 0, 0);
    for (uint32_t i = 0; i < n; i++) {
        if ((i & 7) == 0) P("%s%08x:", i ? "\n" : "", (unsigned)(a + 4 * i));
        P(" %08x", (unsigned)*(volatile uint32_t *)(a + 4 * i));
    }
    P("\nHEXD_END\n");
    return 0;
}
SHELL_EXPORT_CMD(SHELL_CMD_PERMISSION(0)|SHELL_CMD_TYPE(SHELL_TYPE_CMD_MAIN)|SHELL_CMD_DISABLE_RETURN, hexd, cmd_hexd, hexd addr words: dump memory);

/* ------------------------------------------------------------------ time series */
struct tsrec { uint32_t ts, chk; };

static int cmd_tswipe(int argc, char **argv)
{
    (void)argc; (void)argv;
    const struct fal_partition *p = fal_partition_find("tsdb");
    uint32_t t0 = hal_us();
    fal_partition_erase_all(p);
    P("TSWIPE erase_us=%u\n", (unsigned)(hal_us() - t0));
    ts_open();
    P("TSOPEN rc=%d init_us=%u last=%d\n", ts_rc, (unsigned)ts_init_us, (int)ts_last);
    return 0;
}
SHELL_EXPORT_CMD(SHELL_CMD_PERMISSION(0)|SHELL_CMD_TYPE(SHELL_TYPE_CMD_MAIN)|SHELL_CMD_DISABLE_RETURN, tswipe, cmd_tswipe, erase the time-series partition and open it);

static int cmd_tsfill(int argc, char **argv)
{
    int n = arg_int(argc, argv, 1, 2000), i, bad = 0;
    uint32_t e0 = g_fal.erase_total, t_all = hal_us(), mx = 0, sum = 0, slow = 0; struct fdb_blob blob; struct tsrec r;
    for (i = 0; i < n; i++) {
        fdb_time_t ts = ts_last + 10;
        r.ts = (uint32_t)ts; r.chk = mix((uint32_t)ts);
        uint32_t t0 = hal_us();
        if (fdb_tsl_append_with_ts(&tsdb, fdb_blob_make(&blob, &r, sizeof r), ts) != FDB_NO_ERR) bad++; else ts_last = ts;
        uint32_t dt = hal_us() - t0; sum += dt; if (dt > mx) mx = dt; if (dt > 5000) slow++;
    }
    t_all = hal_us() - t_all;
    P("TSFILL n=%d errors=%d last_ts=%d total_us=%u mean_us=%u max_us=%u over_5ms=%u erases=%u\n", n, bad, (int)ts_last, (unsigned)t_all,
      (unsigned)(sum / n), (unsigned)mx, (unsigned)slow, (unsigned)(g_fal.erase_total - e0));
    return 0;
}
SHELL_EXPORT_CMD(SHELL_CMD_PERMISSION(0)|SHELL_CMD_TYPE(SHELL_TYPE_CMD_MAIN)|SHELL_CMD_DISABLE_RETURN, tsfill, cmd_tsfill, tsfill [n]: append n records);

struct tsq { int n, bad; int32_t first, last; uint32_t prev; int order_bad; };
static bool ts_cb(fdb_tsl_t tsl, void *arg)
{
    struct tsq *q = arg; struct tsrec r = {0, 0}; struct fdb_blob blob;
    fdb_blob_read((fdb_db_t)&tsdb, fdb_tsl_to_blob(tsl, fdb_blob_make(&blob, &r, sizeof r)));
    if (r.ts != (uint32_t)tsl->time || r.chk != mix(r.ts)) q->bad++;
    if (q->n == 0) q->first = tsl->time; else if ((uint32_t)tsl->time <= q->prev) q->order_bad++;
    q->prev = (uint32_t)tsl->time; q->last = tsl->time; q->n++;
    return false;
}
static int cmd_tsquery(int argc, char **argv)
{
    int from = arg_int(argc, argv, 1, 0), to = arg_int(argc, argv, 2, 0x7fffffff);
    struct tsq q; memset(&q, 0, sizeof q);
    uint32_t t0 = hal_us(); size_t cnt = fdb_tsl_query_count(&tsdb, from, to, FDB_TSL_WRITE); uint32_t t_cnt = hal_us() - t0;
    t0 = hal_us(); fdb_tsl_iter_by_time(&tsdb, from, to, ts_cb, &q); uint32_t t_it = hal_us() - t0;
    P("TSQUERY from=%d to=%d count=%u iter_n=%d bad=%d order_bad=%d first=%d last=%d count_us=%u iter_us=%u\n", from, to, (unsigned)cnt, q.n, q.bad,
      q.order_bad, (int)q.first, (int)q.last, (unsigned)t_cnt, (unsigned)t_it);
    return 0;
}
SHELL_EXPORT_CMD(SHELL_CMD_PERMISSION(0)|SHELL_CMD_TYPE(SHELL_TYPE_CMD_MAIN)|SHELL_CMD_DISABLE_RETURN, tsquery, cmd_tsquery, tsquery [from] [to]: count and check a time range);

/* ------------------------------------------------------------------ erase counts, info, flash granularity probe */
static int cmd_erases(int argc, char **argv)
{
    (void)argc; (void)argv;
    P("ERASES since_boot sector_size=%u first=0x%x\n", (unsigned)FAL_SECSZ, (unsigned)ARMINK_KV_ADDR);
    for (unsigned i = 0; i < FAL_NSEC; i++) P("E %x %u\n", (unsigned)(ARMINK_KV_ADDR + i * FAL_SECSZ), (unsigned)g_fal.erase_cnt[i]);
    print_erases("ERASES_END");
    return 0;
}
SHELL_EXPORT_CMD(SHELL_CMD_PERMISSION(0)|SHELL_CMD_TYPE(SHELL_TYPE_CMD_MAIN)|SHELL_CMD_DISABLE_RETURN, erases, cmd_erases, erase count per sector since boot);

extern uint32_t _sstack, _estack;
static int cmd_info(int argc, char **argv)
{
    (void)argc; (void)argv;
#ifdef ARMINK_G3519
    unsigned tick_us = 1000u;
#else
    unsigned tick_us = (unsigned)ClockP_getSystemTickPeriod();
#endif
    P("INFO armink libs, write_gran=%d bits, tick_us=%u, kv=0x%x+0x%x ts=0x%x+0x%x\n", FDB_WRITE_GRAN, tick_us, (unsigned)ARMINK_KV_ADDR,
      (unsigned)ARMINK_KV_LEN, (unsigned)ARMINK_TS_ADDR, (unsigned)ARMINK_TS_LEN);
    P("INFO kv_rc=%d kv_init_us=%u ts_rc=%d ts_init_us=%u ts_last=%d\n", kv_rc, (unsigned)kv_init_us, ts_rc, (unsigned)ts_init_us, (int)ts_last);
    uint32_t sp; __asm volatile("mov %0, sp" : "=r"(sp));
    P("INFO stack=%x..%x sp=%x\n", (unsigned)(uintptr_t)&_sstack, (unsigned)(uintptr_t)&_estack, (unsigned)sp);
    print_erases("INFO flash");
    return 0;
}
SHELL_EXPORT_CMD(SHELL_CMD_PERMISSION(0)|SHELL_CMD_TYPE(SHELL_TYPE_CMD_MAIN)|SHELL_CMD_DISABLE_RETURN, info, cmd_info, build and flash counters);

/* Does the flash accept a second program of other bytes in the same 8-byte word, and a read of it? (decides FDB_WRITE_GRAN) */
#ifdef ARMINK_G3519
/* On this chip a word is programmed once between erases, so there is no sub-word probe to run. This command checks the one thing that can be checked
 * without breaking the ECC code of a word: that a whole 8-byte word programs and reads back, that the FlashDB setting is 64 bits, and that the write
 * layer refuses a program that is not a whole aligned word. */
static int cmd_gran(int argc, char **argv)
{
    (void)argc; (void)argv;
    const uint32_t base = ARMINK_KV_ADDR + ARMINK_KV_LEN - FAL_SECSZ;   /* last sector of the kv partition, wiped anyway */
    const struct fal_flash_dev *d = fal_flash_device_find(FAL_DEVNAME);
    uint8_t w[8] = {1, 2, 3, 4, 5, 6, 7, 8}, buf[16]; int bad = 0;
    uint32_t r0 = g_fal.refused;
    d->ops.erase((long)base, FAL_SECSZ);
    if (d->ops.write((long)base, w, 8) != 8) bad++;
    d->ops.read((long)base, buf, 16);
    if (memcmp(buf, w, 8) || buf[8] != 0xFF) bad++;
    if (d->ops.write((long)base + 8, w, 3) >= 0) bad++;          /* not a whole word: refused */
    if (d->ops.write((long)base + 12, w, 8) >= 0) bad++;         /* not aligned: refused */
    if (g_fal.refused - r0 != 2) bad++;
    if (FDB_WRITE_GRAN != 64) bad++;
    P("GRAN write_gran=%d word_bytes=8 refused=%u bad=%d\n", FDB_WRITE_GRAN, (unsigned)(g_fal.refused - r0), bad);
    return 0;
}
#else
static int cmd_gran(int argc, char **argv)
{
    (void)argc; (void)argv;
    const uint32_t base = ARMINK_KV_ADDR + ARMINK_KV_LEN - 2048u;   /* last sector of the kv partition, wiped anyway */
    const struct fal_flash_dev *d = fal_flash_device_find("cc23_main");
    uint8_t a = 0x5A, b = 0xA5, c = 0x3C, buf[16]; int bad = 0;
    d->ops.erase((long)base, 2048);
    d->ops.write((long)base + 0, &a, 1);
    d->ops.write((long)base + 1, &b, 1);
    d->ops.write((long)base + 5, &c, 1);
    d->ops.write((long)base + 8, &a, 1);
    d->ops.read((long)base, buf, 16);
    if (buf[0] != a || buf[1] != b || buf[5] != c || buf[8] != a || buf[2] != 0xFF || buf[7] != 0xFF) bad++;
    uint8_t z = 0x00;
    d->ops.write((long)base + 0, &z, 1);              /* clear the remaining bits of byte 0: the status-table pattern */
    d->ops.read((long)base, buf, 16);
    if (buf[0] != 0x00 || buf[1] != b) bad++;
    P("GRAN bytes=%02x %02x %02x %02x %02x %02x %02x %02x %02x bad=%d\n", buf[0], buf[1], buf[2], buf[3], buf[4], buf[5], buf[6], buf[7], buf[8], bad);
    return 0;
}
#endif
SHELL_EXPORT_CMD(SHELL_CMD_PERMISSION(0)|SHELL_CMD_TYPE(SHELL_TYPE_CMD_MAIN)|SHELL_CMD_DISABLE_RETURN, gran, cmd_gran, probe sub-word programming);

static int cmd_reboot(int argc, char **argv) { (void)argc; (void)argv; P("REBOOT\n"); hal_reset(); return 0; }
SHELL_EXPORT_CMD(SHELL_CMD_PERMISSION(0)|SHELL_CMD_TYPE(SHELL_TYPE_CMD_MAIN)|SHELL_CMD_DISABLE_RETURN, reboot, cmd_reboot, software reset);

/* ------------------------------------------------------------------ faults, each three calls deep */
#define NOINL __attribute__((noinline, used))
static volatile uint32_t sink;
static volatile uint32_t zero;

NOINL void fault_null_c(volatile uint32_t *p) { *p = 0xDEAD0001u; }
NOINL void fault_null_b(volatile uint32_t *p) { fault_null_c(p); sink++; }
NOINL void fault_null_a(volatile uint32_t *p) { fault_null_b(p); sink++; }

NOINL uint32_t fault_div_c(uint32_t d) { return 1000u / d; }
NOINL uint32_t fault_div_b(uint32_t d) { uint32_t r = fault_div_c(d); sink += r; return r; }
NOINL uint32_t fault_div_a(uint32_t d) { uint32_t r = fault_div_b(d); sink += r; return r; }

NOINL void fault_call_c(void (*f)(void)) { f(); }
NOINL void fault_call_b(void (*f)(void)) { fault_call_c(f); sink++; }
NOINL void fault_call_a(void (*f)(void)) { fault_call_b(f); sink++; }

NOINL void fault_udf_c(void) { __asm volatile(".inst.n 0xde00"); }
NOINL void fault_udf_b(void) { fault_udf_c(); sink++; }
NOINL void fault_udf_a(void) { fault_udf_b(); sink++; }

static int cmd_fault(int argc, char **argv)
{
    const char *k = argc > 1 ? argv[1] : "";
    P("FAULT %s start\n", k);
    if (!strcmp(k, "null")) fault_null_a((volatile uint32_t *)0x0);
    else if (!strcmp(k, "unmapped")) fault_null_a((volatile uint32_t *)0x70000000);
    else if (!strcmp(k, "unaligned")) fault_null_a((volatile uint32_t *)(0x20000001));
    else if (!strcmp(k, "div")) fault_div_a(zero);
    else if (!strcmp(k, "call")) fault_call_a((void (*)(void))0x70000001);
    else if (!strcmp(k, "callarm")) fault_call_a((void (*)(void))0x00001000);   /* even address: Thumb bit clear */
    else if (!strcmp(k, "udf")) fault_udf_a();
    else { P("FAULT kinds: null unmapped unaligned div call callarm udf\n"); return 0; }
    P("FAULT %s returned with no fault\n", k);
    return 0;
}
SHELL_EXPORT_CMD(SHELL_CMD_PERMISSION(0)|SHELL_CMD_TYPE(SHELL_TYPE_CMD_MAIN)|SHELL_CMD_DISABLE_RETURN, fault, cmd_fault, fault <null|unmapped|unaligned|div|call|callarm|udf>);

NOINL void bt_c(void) { cm_backtrace_assert(({ uint32_t sp; __asm volatile("mov %0, sp" : "=r"(sp)); sp; })); }
NOINL void bt_b(void) { bt_c(); sink++; }
NOINL void bt_a(void) { bt_b(); sink++; }
static int cmd_bt(int argc, char **argv) { (void)argc; (void)argv; bt_a(); return 0; }
SHELL_EXPORT_CMD(SHELL_CMD_PERMISSION(0)|SHELL_CMD_TYPE(SHELL_TYPE_CMD_MAIN)|SHELL_CMD_DISABLE_RETURN, bt, cmd_bt, print a call stack without a fault);

void fault_finished(void)
{
    P("FAULT-DONE resetting\n");
    hal_reset();
}

/* ------------------------------------------------------------------ main */
int main(void)
{
    g_stage = 1;
#ifdef ARMINK_G3519
    hal_init();
    g_stage = 4;
    cm_backtrace_init("armink", "LP-MSPM0G3519", "0.1");
    if (g_hold == HOLD_MAGIC) { P("\nHOLD\n"); while (g_hold == HOLD_MAGIC) { } }
    if (g_mark.magic == OPMARK_MAGIC) P("\nPREV opn=%u key=%u fop=%u addr=%x nprog=%u nerase=%u\n", (unsigned)g_mark.opn, (unsigned)g_mark.key, (unsigned)g_mark.fop,
                                         (unsigned)g_mark.addr, (unsigned)g_mark.nprog, (unsigned)g_mark.nerase);
    else P("\nPREV none\n");
    g_mark.magic = OPMARK_MAGIC; g_mark.opn = g_mark.key = g_mark.fop = g_mark.addr = g_mark.nprog = g_mark.nerase = 0;
#else
    Board_init();
    g_stage = 2;
    NoRTOS_start();
    g_stage = 3;
    hal_init();
    g_stage = 4;
    cm_backtrace_init("armink", "LP-EM-CC2340R5", "0.1");
#endif
    g_stage = 5;
    P("\n\nARMINK boot, write_gran=%d\n", FDB_WRITE_GRAN);
    g_stage = 6;
    kv_open();
    g_stage = 7;
    ts_open();
    g_stage = 8;
    P("READY kv_rc=%d kv_init_us=%u ts_rc=%d ts_init_us=%u ts_last=%d\n", kv_rc, (unsigned)kv_init_us, ts_rc, (unsigned)ts_init_us, (int)ts_last);
    shell.write = sh_write;
    shell.read = sh_read;
    shellInit(&shell, shell_buf, sizeof shell_buf);
    for (;;) shellTask(&shell);
}
