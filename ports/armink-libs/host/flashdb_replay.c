/* Replay a kept pre-boot dump of the MSPM0G3519 key-value partition through upstream FlashDB on the host.
 *   flashdb_replay <dump.bin> [boots]
 * The flash layer is a RAM image with the board's geometry (partition 0x40000, 128 kB, 1 kB sectors, 8-byte program words), flash semantics
 * (a program can only clear bits) and a count of every word programmed twice or erased. After FlashDB's init (its own recovery) the same checks
 * as the board's `kvverify` run. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <flashdb.h>
#include <fal.h>
#define BASE 0x40000u
#define LEN  0x20000u
static uint8_t img[0x80000];
static unsigned n_prog, n_erase, n_reprog, n_bitset;
static int trace = 1;
static int fl_read(long off, uint8_t *b, size_t n) { memcpy(b, img + off, n); return (int)n; }
static int fl_write(long off, const uint8_t *b, size_t n)
{
    if (off < BASE || off + n > BASE + LEN || (off & 7) || (n & 7)) { printf("REFUSED write off=%lx n=%zu\n", off, n); return -1; }
    for (size_t i = 0; i < n; i += 8) {
        int blank = 1; for (int k = 0; k < 8; k++) if (img[off + i + k] != 0xFF) blank = 0;
        if (!blank) { n_reprog++; if (trace) printf("  reprogram word %05lx (was %02x%02x%02x%02x%02x%02x%02x%02x)\n", off + (long)i, img[off+i], img[off+i+1], img[off+i+2], img[off+i+3], img[off+i+4], img[off+i+5], img[off+i+6], img[off+i+7]); }
        for (int k = 0; k < 8; k++) { if ((uint8_t)(img[off + i + k] & b[i + k]) != b[i + k]) n_bitset++; img[off + i + k] &= b[i + k]; }
        n_prog++;
    }
    if (trace) printf("  write  %05lx +%zu\n", off, n);
    return (int)n;
}
static int fl_erase(long off, size_t n)
{
    if (off < BASE || off + n > BASE + LEN || (off % 1024) || (n % 1024)) { printf("REFUSED erase\n"); return -1; }
    memset(img + off, 0xFF, n); n_erase++; if (trace) printf("  erase  %05lx +%zu\n", off, n); return (int)n;
}
const struct fal_flash_dev host_flash = { .name = "mspm0_main", .addr = 0, .len = 0x80000, .blk_size = 1024, .ops = { NULL, fl_read, fl_write, fl_erase }, .write_gran = 64 };

static struct fdb_kvdb kvdb; static struct fdb_default_kv kv_default = { NULL, 0 };
struct kvval { uint32_t a, b, c, d; };
static uint32_t mix(uint32_t x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }
static int kv_get(const char *key, void *v, size_t n) { struct fdb_blob blob; return (int)fdb_kv_get_blob(&kvdb, key, fdb_blob_make(&blob, v, n)); }
static void verify(const char *tag)
{
    /* same logic as cmd_kvverify in app/main.c; mix() must match the board's (checked: torn=0 on intact records) */
    struct kvval v, c; char key[8]; int has_ctr = kv_get("ctr", &c, sizeof c) == sizeof c, have = 0, stale = 0, bad = 0; uint32_t M = 0, C = 0, seqs[32]; int present[32];
    if (has_ctr) C = c.a;
    for (int k = 0; k < 32; k++) {
        sprintf(key, "r%02d", k); present[k] = kv_get(key, &v, sizeof v) == sizeof v;
        if (!present[k]) continue; have++; seqs[k] = v.a; if (v.a > M) M = v.a; if (v.a % 32 != (uint32_t)k || v.d != (uint32_t)k) bad++;
    }
    printf("%s KEYS ctr=", tag); if (has_ctr) printf("%u", C); else printf("-");
    for (int k = 0; k < 32; k++) { if (present[k]) printf(" %u", seqs[k]); else printf(" -"); }
    for (int k = 0; k < 32; k++) { int64_t e = -1; if (!M) break; for (int64_t s = M; s > (int64_t)M - 32 && s >= 1; s--) if (s % 32 == k) { e = s; break; } if (e >= 0 && (!present[k] || seqs[k] != (uint32_t)e)) stale++; }
    int ctr_ok = M == 0 ? !has_ctr || C <= 1 : (has_ctr && (C == M || C + 1 == M));
    printf("\n%s KVVERIFY ok=%d records=%d max_seq=%u ctr=%u torn=%d stale=%d ctr_ok=%d\n", tag, (bad == 0 && stale == 0 && ctr_ok), have, M, C, bad, stale, ctr_ok);
}
int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: %s dump.bin [boots]\n", argv[0]); return 2; }
    int boots = argc > 2 ? atoi(argv[2]) : 2;
    FILE *f = fopen(argv[1], "rb"); if (!f) { perror("dump"); return 2; }
    memset(img, 0xFF, sizeof img); if (fread(img + BASE, 1, LEN, f) != LEN) { fprintf(stderr, "dump is not %u bytes\n", LEN); return 2; } fclose(f);
    for (int b = 1; b <= boots; b++) {
        printf("== boot %d (FlashDB init)\n", b);
        n_prog = n_erase = n_reprog = n_bitset = 0;
        fal_init();
        memset(&kvdb, 0, sizeof kvdb);
        fdb_err_t rc = fdb_kvdb_init(&kvdb, "kv", "kvdb", &kv_default, NULL);
        printf("init rc=%d programs=%u erases=%u reprogrammed_words=%u\n", (int)rc, n_prog, n_erase, n_reprog);
        char tag[16]; sprintf(tag, "boot%d", b); verify(tag);
        fdb_kvdb_deinit(&kvdb);
    }
    if (getenv("REPLAY_OUT")) { FILE *o = fopen(getenv("REPLAY_OUT"), "wb"); fwrite(img + BASE, 1, LEN, o); fclose(o); }
    return 0;
}
