/* Host cut simulation of upstream FlashDB's key-value store, no board. A RAM flash with the MSPM0G3519 geometry (partition of 128 kB, 1 kB sectors) and
 * program unit FDB_WRITE_GRAN/8 bytes. The board's `kvloop` workload (write rNN = newest seq, then ctr) runs from a snapshot; the program is stopped after
 * the c-th program unit for every c in a window, FlashDB is opened again on what is left (its own recovery), and the board's `kvverify` rule is applied.
 *   flashdb_cutsim <warm-up passes> <window passes> [log]
 * A program unit is atomic here (a real cut can leave a unit half written; this model cannot show that). An erase is atomic too. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <setjmp.h>
#include <flashdb.h>
#include <fal.h>
#define BASE 0x40000u
#define LEN  0x20000u
#define UNIT (FDB_WRITE_GRAN / 8)
static uint8_t img[0x80000];
static long budget = -1; static unsigned long units_done, erases_done; static jmp_buf cutjb; static int armed;
static int fl_read(long off, uint8_t *b, size_t n) { memcpy(b, img + off, n); return (int)n; }
static int fl_write(long off, const uint8_t *b, size_t n)
{
    for (size_t i = 0; i < n; i += UNIT) {
        if (armed && budget == 0) longjmp(cutjb, 1);
        for (int k = 0; k < UNIT; k++) img[off + i + k] &= b[i + k];
        units_done++; if (armed) budget--;
    }
    return (int)n;
}
static int fl_erase(long off, size_t n)
{
    if (armed && budget == 0) longjmp(cutjb, 1);
    memset(img + off, 0xFF, n); erases_done++; if (armed) budget--; return (int)n;
}
const struct fal_flash_dev host_flash = { .name = "mspm0_main", .addr = 0, .len = 0x80000, .blk_size = 1024, .ops = { NULL, fl_read, fl_write, fl_erase }, .write_gran = FDB_WRITE_GRAN };
static struct fdb_kvdb kvdb; static struct fdb_default_kv kv_default = { NULL, 0 };
struct kvval { uint32_t a, b, c, d; };
static uint32_t mix(uint32_t x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }
static int kv_get(const char *key, void *v, size_t n) { struct fdb_blob blob; return (int)fdb_kv_get_blob(&kvdb, key, fdb_blob_make(&blob, v, n)); }
static fdb_err_t kv_put(const char *key, const void *v, size_t n) { struct fdb_blob blob; return fdb_kv_set_blob(&kvdb, key, fdb_blob_make(&blob, v, n)); }
static uint32_t seq; static char lost[32];
static void open_db(void) { memset(&kvdb, 0, sizeof kvdb); fal_init(); fdb_kvdb_init(&kvdb, "kv", "kvdb", &kv_default, NULL); }
static void pass(void)
{
    struct kvval v; char key[8]; seq++;
    sprintf(key, "r%02u", seq % 32); v.a = seq; v.b = mix(seq); v.c = mix(seq + 7); v.d = seq % 32;
    kv_put(key, &v, sizeof v); kv_put("ctr", &v, sizeof v);
}
/* the board's rule; returns 1 if ok, and in lost[] the slots that are missing or hold a wrong value, bit 31 = ctr problem */
static int verify(int *nmissing, int *ctrbad)
{
    struct kvval v, c; char key[8]; int has_ctr = kv_get("ctr", &c, sizeof c) == sizeof c, stale = 0, bad = 0; uint32_t M = 0, C = has_ctr ? c.a : 0, seqs[32]; int present[32];
    *nmissing = 0;
    for (int k = 0; k < 32; k++) { sprintf(key, "r%02d", k); present[k] = kv_get(key, &v, sizeof v) == sizeof v; if (!present[k]) continue; seqs[k] = v.a; if (v.a > M) M = v.a; if (v.b != mix(v.a) || v.a % 32 != (uint32_t)k) bad++; }
    for (int k = 0; k < 32; k++) { int64_t e = -1; if (!M) break; for (int64_t s = M; s > (int64_t)M - 32 && s >= 1; s--) if (s % 32 == k) { e = s; break; } if (e >= 0 && (!present[k] || seqs[k] != (uint32_t)e)) { stale++; if (!present[k]) (*nmissing)++; } }
    int ctr_ok = M == 0 ? !has_ctr || C <= 1 : (has_ctr && (C == M || C + 1 == M)); *ctrbad = !has_ctr;
    return bad == 0 && stale == 0 && ctr_ok;
}
int main(int argc, char **argv)
{
    if (argc < 3) return 2;
    int warm = atoi(argv[1]), win = atoi(argv[2]); FILE *lg = argc > 3 ? fopen(argv[3], "w") : stdout;
    memset(img, 0xFF, sizeof img); open_db();
    for (int i = 0; i < warm; i++) pass();
    static uint8_t snap[0x80000]; memcpy(snap, img, sizeof img); uint32_t seq0 = seq;
    /* count the units the window takes */
    units_done = erases_done = 0; for (int i = 0; i < win; i++) pass(); unsigned long total = units_done + erases_done;
    fprintf(lg, "gran=%d warm=%d window=%d program_units=%lu erases=%lu\n", FDB_WRITE_GRAN, warm, win, units_done, erases_done);
    unsigned long cuts = 0, ok = 0, lostkey = 0, ctrlost = 0, other = 0;
    for (unsigned long c = 0; c < total; c++) {
        memcpy(img, snap, sizeof img); seq = seq0; open_db(); /* opening the snapshot: no writes expected */
        budget = (long)c; armed = 1;
        if (setjmp(cutjb) == 0) { for (int i = 0; i < win; i++) pass(); armed = 0; continue; }
        armed = 0; cuts++;
        open_db(); int nm, cb; int r = verify(&nm, &cb);
        if (r) ok++; else { if (nm) lostkey++; else if (cb) ctrlost++; else other++; fprintf(lg, "FAIL cut after unit %lu (seq in flight %u): missing_slots=%d ctr_missing=%d\n", c, seq, nm, cb); }
    }
    fprintf(lg, "cuts=%lu clean=%lu key_lost=%lu ctr_lost=%lu other_bad=%lu\n", cuts, ok, lostkey, ctrlost, other);
    return 0;
}
