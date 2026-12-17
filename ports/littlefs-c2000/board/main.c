/*
 * littlefs v2.11.3 on the LAUNCHXL-F2800137 (C28x, 16-bit char), on a block device held in RAM. The chip's flash is not used as storage.
 *
 * Storage model: ONE OCTET PER 16-bit WORD. The RAM block device is an array of uint8_t (unsigned char, 16 bits wide) that only ever holds
 * 0..0xff, so the image on disk is octet-exact: a standard littlefs image, dumped as hex and mounted on the Mac with the unmodified host build.
 *
 * At power-up the image runs its own checks, prints one line per check on SCI-A (the probe's serial port, 115200 8N1), a summary line
 * "LITTLEFS CHECK: PASS|FAIL", then the block device as hex ("IMG offset hex") and "IMGEND". No interrupts are used.
 *
 * printf note: on the C28x an int is 16 bits, so every argument passed to pf() is cast to unsigned long (%u) or long (%d) first.
 */
#include <limits.h>
#include <stdarg.h>
#include <string.h>
#include "lfs.h"
#include "hw.h"

#define CPU_MHZ 120UL
#define BS      256U            /* block size in octets */
#define NB      30U             /* blocks: 7,680 octets = 7,680 words = 15 kB of RAM */
#define CACHE   64U

/* ------------------------------------------------------------------ console */
static void putc_(char c) { hw_putc((int)c); }
static void puts_(const char* s) { while (*s) putc_(*s++); }
static void putu(unsigned long v, unsigned width, char pad, unsigned base) {
    char b[12]; unsigned n = 0;
    do { unsigned d = (unsigned)(v % base); b[n++] = (char)(d < 10 ? '0' + d : 'A' + d - 10); v /= base; } while (v);
    while (n < width) b[n++] = pad;
    while (n) putc_(b[--n]);
}
/* tiny printf: %u (unsigned long) %d (long) %x (unsigned long, upper case hex) %s %c, optional 0 and width */
static void pf(const char* f, ...) {
    va_list ap; va_start(ap, f);
    for (; *f; f++) {
        if (*f != '%') { if (*f == '\n') putc_('\r'); putc_(*f); continue; }
        f++;
        char pad = ' '; unsigned w = 0;
        if (*f == '0') { pad = '0'; f++; }
        while (*f >= '0' && *f <= '9') w = w * 10U + (unsigned)(*f++ - '0');
        switch (*f) {
            case 'u': putu(va_arg(ap, unsigned long), w, pad, 10); break;
            case 'd': { long v = va_arg(ap, long); if (v < 0) { putc_('-'); v = -v; } putu((unsigned long)v, w, pad, 10); break; }
            case 'x': putu(va_arg(ap, unsigned long), w, pad, 16); break;
            case 's': puts_(va_arg(ap, const char*)); break;
            case 'c': putc_((char)va_arg(ap, int)); break;
            default: putc_(*f); break;
        }
    }
    va_end(ap);
}
#define U(x) ((unsigned long)(x))
#define D(x) ((long)(x))

static unsigned long micros_since(unsigned long c0) { return (hw_cycles() - c0) / CPU_MHZ; }

/* ------------------------------------------------------------------ checks */
static unsigned g_pass, g_fail;
static void check(int ok, const char* name) {
    if (ok) { g_pass++; pf("ok   %s\n", name); }
    else    { g_fail++; pf("FAIL %s\n", name); }
}

/* ------------------------------------------------------------------ RAM block device, one octet per word */
#pragma DATA_SECTION(g_disk, ".diskbuf")      /* own output section: see board/f2800137_littlefs.cmd */
static uint8_t g_disk[(unsigned long)NB * BS];
static long g_prog_left = -1;       /* >= 0: program calls still allowed; 0: power is gone, every prog and erase fails; -1: unlimited */
static int g_torn;                  /* 1: the first refused program call still writes its first half */
static int g_torn_done;
static unsigned long g_reads, g_progs, g_erases, g_viol, g_badval;

static int bd_read(const struct lfs_config* c, lfs_block_t b, lfs_off_t off, void* buf, lfs_size_t size) {
    uint8_t* d = buf; const uint8_t* s = &g_disk[(unsigned long)b * BS + off]; lfs_size_t i;
    (void)c; g_reads++;
    for (i = 0; i < size; i++) d[i] = s[i];
    return 0;
}
static int bd_prog(const struct lfs_config* c, lfs_block_t b, lfs_off_t off, const void* buf, lfs_size_t size) {
    const uint8_t* s = buf; uint8_t* d = &g_disk[(unsigned long)b * BS + off]; lfs_size_t i, n = size;
    (void)c;
    if (g_prog_left == 0) {
        if (g_torn && !g_torn_done) { g_torn_done = 1; n = size / 2; } else return LFS_ERR_IO;
        for (i = 0; i < n; i++) d[i] = (uint8_t)(s[i] & 0xFFU);
        return LFS_ERR_IO;
    }
    if (g_prog_left > 0) g_prog_left--;
    g_progs++;
    for (i = 0; i < n; i++) {
        if (s[i] > 0xFFU) g_badval++;                 /* the library handed over something that is not an octet */
        if (d[i] != 0xFFU) g_viol++;                  /* a program into an octet that was not erased (flash-like rule) */
        d[i] = (uint8_t)(s[i] & 0xFFU);
    }
    return 0;
}
static int bd_erase(const struct lfs_config* c, lfs_block_t b) {
    lfs_size_t i; uint8_t* d = &g_disk[(unsigned long)b * BS];
    (void)c;
    if (g_prog_left == 0) return LFS_ERR_IO;
    g_erases++;
    for (i = 0; i < BS; i++) d[i] = 0xFFU;
    return 0;
}
static int bd_sync(const struct lfs_config* c) { (void)c; return 0; }

static uint8_t g_rbuf[CACHE], g_pbuf[CACHE], g_lbuf[8], g_fbuf[CACHE];
static const struct lfs_config g_cfg = {
    .read = bd_read, .prog = bd_prog, .erase = bd_erase, .sync = bd_sync,
    .read_size = 16, .prog_size = 16, .block_size = BS, .block_count = NB,
    .block_cycles = 500, .cache_size = CACHE, .lookahead_size = 8,
    .read_buffer = g_rbuf, .prog_buffer = g_pbuf, .lookahead_buffer = g_lbuf,
};
static const struct lfs_file_config g_fcfg = { .buffer = g_fbuf };
static lfs_t g_lfs;
static lfs_file_t g_f;

static void disk_erase_all(void) { unsigned long i; for (i = 0; i < (unsigned long)NB * BS; i++) g_disk[i] = 0xFFU; }
static int fs_remount_cold(void) {      /* a power cycle: the RAM image stays, every library object starts again */
    memset(&g_lfs, 0, sizeof(g_lfs)); memset(&g_f, 0, sizeof(g_f));
    return lfs_mount(&g_lfs, &g_cfg);
}

/* ------------------------------------------------------------------ test data: octets from a generator, so no big buffers */
static uint8_t pat(unsigned long i, unsigned seed) {
    return (uint8_t)(((i * 7UL) ^ (i >> 3) ^ ((unsigned long)seed * 29UL) ^ (i >> 8) * 61UL) & 0xFFU);
}
static uint8_t ALL256(unsigned long i) { return (uint8_t)(i & 0xFFU); }
static uint8_t HIGH(unsigned long i)   { return (uint8_t)(0x80U | (pat(i, 3) & 0x7FU)); }
typedef enum { K_PAT, K_ALL, K_HIGH, K_ZERO } kind_t;
static uint8_t gen(kind_t k, unsigned long i, unsigned seed) {
    switch (k) { case K_ALL: return ALL256(i); case K_HIGH: return HIGH(i); case K_ZERO: return 0; default: return pat(i, seed); }
}

static int open_(const char* p, int flags) { return lfs_file_opencfg(&g_lfs, &g_f, p, flags, &g_fcfg); }
/* write size octets in pieces of 'chunk'; returns 0 or a littlefs error */
static int wr_file(const char* path, unsigned long size, kind_t k, unsigned seed, unsigned chunk) {
    uint8_t b[128]; unsigned long pos = 0; int err = open_(path, LFS_O_WRONLY | LFS_O_CREAT | LFS_O_TRUNC);
    if (err) return err;
    if (chunk > sizeof(b)) chunk = sizeof(b);
    while (pos < size) {
        unsigned n = (size - pos > chunk) ? chunk : (unsigned)(size - pos), i;
        lfs_ssize_t w;
        for (i = 0; i < n; i++) b[i] = gen(k, pos + i, seed);
        w = lfs_file_write(&g_lfs, &g_f, b, n);
        if (w < 0) { lfs_file_close(&g_lfs, &g_f); return (int)w; }
        if ((unsigned)w != n) { lfs_file_close(&g_lfs, &g_f); return -1000; }
        pos += n;
    }
    return lfs_file_close(&g_lfs, &g_f);
}
/* read the file back and compare every octet; 0 = identical, -1000 = size or content differs, else a littlefs error */
static unsigned long g_firstbad;
static int rd_cmp(const char* path, unsigned long size, kind_t k, unsigned seed) {
    uint8_t b[128]; unsigned long pos = 0; int err; struct lfs_info in;
    err = lfs_stat(&g_lfs, path, &in);
    if (err) return err;
    if (in.type != LFS_TYPE_REG || in.size != size) { g_firstbad = in.size; return -1000; }
    err = open_(path, LFS_O_RDONLY);
    if (err) return err;
    while (pos < size) {
        unsigned n = (size - pos > sizeof(b)) ? (unsigned)sizeof(b) : (unsigned)(size - pos), i;
        lfs_ssize_t r = lfs_file_read(&g_lfs, &g_f, b, n);
        if (r < 0) { lfs_file_close(&g_lfs, &g_f); return (int)r; }
        if ((unsigned)r != n) { lfs_file_close(&g_lfs, &g_f); g_firstbad = pos; return -1000; }
        for (i = 0; i < n; i++) if (b[i] != gen(k, pos + i, seed)) { g_firstbad = pos + i; lfs_file_close(&g_lfs, &g_f); return -1000; }
        pos += n;
    }
    return lfs_file_close(&g_lfs, &g_f);
}
static void check_file(const char* path, unsigned long size, kind_t k, unsigned seed, const char* what) {
    int e = rd_cmp(path, size, k, seed);
    if (e) pf("     %s: error %d (first difference at %u)\n", path, D(e), U(g_firstbad));
    check(e == 0, what);
}

/* ------------------------------------------------------------------ the manifest of the final image (the Mac checks it) */
typedef struct { const char* path; unsigned long size; kind_t k; unsigned seed; int isdir; unsigned long zfrom; } man_t;
static const man_t MAN[] = {
    {"f0", 0, K_PAT, 1, 0, 0}, {"f1", 1, K_PAT, 1, 0, 0}, {"f255", 255, K_PAT, 2, 0, 0}, {"f256", 256, K_PAT, 3, 0, 0},
    {"f257", 257, K_PAT, 4, 0, 0}, {"f1000", 1000, K_PAT, 5, 0, 0},
    {"all256", 256, K_ALL, 0, 0, 0}, {"high", 200, K_HIGH, 0, 0, 0},
    {"d1", 0, K_PAT, 0, 1, 0}, {"d1/sub", 0, K_PAT, 0, 1, 0}, {"d1/sub/deep", 300, K_PAT, 9, 0, 0},
    {"d1/moved", 40, K_PAT, 7, 0, 0}, {"ren", 40, K_PAT, 8, 0, 0}, {"trunc", 300, K_PAT, 10, 0, 150},
};
#define NMAN (sizeof(MAN) / sizeof(MAN[0]))
static kind_t mk_kind(const man_t* m) { return m->zfrom ? K_PAT : m->k; }

static int build_final_image(void) {
    int e; uint8_t v[4] = { 0xDE, 0xAD, 0xBE, 0xEF };
    disk_erase_all();
    if ((e = lfs_format(&g_lfs, &g_cfg)) != 0) return e;
    if ((e = lfs_mount(&g_lfs, &g_cfg)) != 0) return e;
    if ((e = wr_file("f0", 0, K_PAT, 1, 64)) != 0) return e;
    if ((e = wr_file("f1", 1, K_PAT, 1, 64)) != 0) return e;
    if ((e = wr_file("f255", 255, K_PAT, 2, 100)) != 0) return e;
    if ((e = wr_file("f256", 256, K_PAT, 3, 128)) != 0) return e;
    if ((e = wr_file("f257", 257, K_PAT, 4, 128)) != 0) return e;
    if ((e = wr_file("f1000", 1000, K_PAT, 5, 100)) != 0) return e;
    if ((e = wr_file("all256", 256, K_ALL, 0, 64)) != 0) return e;
    if ((e = wr_file("high", 200, K_HIGH, 0, 50)) != 0) return e;
    if ((e = lfs_mkdir(&g_lfs, "d1")) != 0) return e;
    if ((e = lfs_mkdir(&g_lfs, "d1/sub")) != 0) return e;
    if ((e = wr_file("d1/sub/deep", 300, K_PAT, 9, 128)) != 0) return e;
    if ((e = wr_file("tomove", 40, K_PAT, 7, 100)) != 0) return e;
    if ((e = lfs_rename(&g_lfs, "tomove", "d1/moved")) != 0) return e;
    if ((e = wr_file("old", 40, K_PAT, 8, 100)) != 0) return e;
    if ((e = lfs_rename(&g_lfs, "old", "ren")) != 0) return e;
    if ((e = wr_file("gone", 700, K_PAT, 11, 100)) != 0) return e;
    if ((e = lfs_remove(&g_lfs, "gone")) != 0) return e;
    if ((e = wr_file("trunc", 300, K_PAT, 10, 100)) != 0) return e;
    if ((e = open_("trunc", LFS_O_RDWR)) != 0) return e;
    if ((e = lfs_file_truncate(&g_lfs, &g_f, 150)) != 0) { lfs_file_close(&g_lfs, &g_f); return e; }
    if ((e = lfs_file_truncate(&g_lfs, &g_f, 300)) != 0) { lfs_file_close(&g_lfs, &g_f); return e; }
    if ((e = lfs_file_close(&g_lfs, &g_f)) != 0) return e;
    if ((e = lfs_setattr(&g_lfs, "f1", 0x74, v, 4)) != 0) return e;
    return lfs_unmount(&g_lfs);
}

static int verify_manifest(unsigned* bad) {
    unsigned i; int e, nbad = 0;
    for (i = 0; i < NMAN; i++) {
        const man_t* m = &MAN[i];
        if (m->isdir) {
            struct lfs_info in; e = lfs_stat(&g_lfs, m->path, &in);
            if (e || in.type != LFS_TYPE_DIR) { nbad++; pf("     %s: not a directory (%d)\n", m->path, D(e)); }
        } else if (m->zfrom) {
            /* first part is pattern, the rest is zero: compare the two pieces */
            struct lfs_info in; uint8_t b[64]; unsigned long pos = 0; e = lfs_stat(&g_lfs, m->path, &in);
            if (e || in.size != m->size) { nbad++; continue; }
            e = open_(m->path, LFS_O_RDONLY);
            if (e) { nbad++; continue; }
            while (pos < m->size) {
                unsigned n = (m->size - pos > sizeof(b)) ? (unsigned)sizeof(b) : (unsigned)(m->size - pos), j;
                lfs_ssize_t r = lfs_file_read(&g_lfs, &g_f, b, n);
                if (r != (lfs_ssize_t)n) { nbad++; break; }
                for (j = 0; j < n; j++) {
                    uint8_t want = (pos + j < m->zfrom) ? pat(pos + j, m->seed) : 0;
                    if (b[j] != want) { nbad++; pf("     %s differs at %u\n", m->path, U(pos + j)); pos = m->size; break; }
                }
                pos += n;
            }
            lfs_file_close(&g_lfs, &g_f);
        } else {
            e = rd_cmp(m->path, m->size, mk_kind(m), m->seed);
            if (e) { nbad++; pf("     %s: error %d (first difference at %u)\n", m->path, D(e), U(g_firstbad)); }
        }
    }
    *bad = (unsigned)nbad;
    return 0;
}

/* ------------------------------------------------------------------ timing helpers */
/* pure library calls: the data comes from one buffer filled before the clock starts, and nothing is compared while timing */
static uint8_t g_tb[128];
static int tm_write(const char* path, unsigned long size) {
    unsigned long pos = 0; int err = open_(path, LFS_O_WRONLY | LFS_O_CREAT | LFS_O_TRUNC);
    if (err) return err;
    while (pos < size) {
        unsigned n = (size - pos > sizeof(g_tb)) ? (unsigned)sizeof(g_tb) : (unsigned)(size - pos);
        lfs_ssize_t w = lfs_file_write(&g_lfs, &g_f, g_tb, n);
        if (w != (lfs_ssize_t)n) { lfs_file_close(&g_lfs, &g_f); return -1000; }
        pos += n;
    }
    return lfs_file_close(&g_lfs, &g_f);
}
static int tm_read(const char* path, unsigned long size) {
    unsigned long pos = 0; int err = open_(path, LFS_O_RDONLY);
    if (err) return err;
    while (pos < size) {
        lfs_ssize_t r = lfs_file_read(&g_lfs, &g_f, g_tb, sizeof(g_tb));
        if (r <= 0) { lfs_file_close(&g_lfs, &g_f); return -1000; }
        pos += (unsigned long)r;
    }
    lfs_file_close(&g_lfs, &g_f);
    return pos == size ? 0 : -1000;
}
static unsigned long median(unsigned long* a, unsigned n) {
    unsigned i, j;
    for (i = 1; i < n; i++) { unsigned long t = a[i]; for (j = i; j > 0 && a[j - 1] > t; j--) a[j] = a[j - 1]; a[j] = t; }
    return a[n / 2];
}

/* ------------------------------------------------------------------ stack high-water mark: paint the unused stack, scan it at the end */
extern unsigned int __stack;            /* linker symbols: first word of the stack and the word after the last */
extern unsigned int __TI_STACK_END;
static void paint_stack(void) {
    volatile unsigned int here; unsigned int* p = (unsigned int*)&here + 40; unsigned int* e = &__TI_STACK_END;
    while (p < e) *p++ = 0xA5A5U;
}
static unsigned long stack_used_words(void) {
    unsigned int* e = &__TI_STACK_END; unsigned int* b = &__stack;
    while (e > b && e[-1] == 0xA5A5U) e--;
    return (unsigned long)(e - b);
}

/* ------------------------------------------------------------------ main */
int main(void) {
    int e; unsigned i;
    hw_init();
    paint_stack();
    pf("\nLITTLEFS on F2800137: build %s %s\n", __DATE__, __TIME__);
    pf("sizeof: char=%u uint32=%u lfs_t=%u lfs_file_t=%u (words), CHAR_BIT=%u\n", U(sizeof(char)), U(sizeof(uint32_t)), U(sizeof(lfs_t)), U(sizeof(lfs_file_t)), U(CHAR_BIT));
    pf("block device: %u blocks of %u octets, one octet per 16-bit word = %u words of RAM\n", U(NB), U(BS), U(sizeof(g_disk)));
    pf("lfs_crc test vector: %x\n", U(lfs_crc(0xFFFFFFFFUL, "123456789", 9)));
    check(lfs_crc(0xFFFFFFFFUL, "123456789", 9) == 0x340BC6D9UL, "lfs_crc of \"123456789\" is the CRC-32 check value (0x340BC6D9 before the final xor)");

    /* ---- format and mount */
    disk_erase_all();
    e = lfs_format(&g_lfs, &g_cfg); check(e == 0, "format"); if (e) pf("     format returned %d\n", D(e));
    e = lfs_mount(&g_lfs, &g_cfg);  check(e == 0, "mount after format"); if (e) pf("     mount returned %d\n", D(e));
    if (e) goto summary;
    {
        struct lfs_fsinfo fi; e = lfs_fs_stat(&g_lfs, &fi);
        check(e == 0 && fi.disk_version == 0x00020001UL && fi.block_size == BS && fi.block_count == NB, "fs_stat: disk version 2.1, block size 256, 30 blocks");
        pf("     disk_version=%x block_size=%u block_count=%u name_max=%u file_max=%u attr_max=%u\n", U(fi.disk_version), U(fi.block_size), U(fi.block_count), U(fi.name_max), U(fi.file_max), U(fi.attr_max));
    }
    /* the superblock sits in block 0 and 1: the magic is the 8 octets "littlefs" at offset 8 of the live block */
    {
        int found = 0; lfs_block_t b;
        for (b = 0; b < 2; b++) if (memcmp(&g_disk[(unsigned long)b * BS + 8], "littlefs", 8) == 0) found = 1;
        check(found, "disk image has the octets \"littlefs\" at offset 8 of block 0 or 1");
    }

    /* ---- files of several sizes, written in pieces, read back and compared octet by octet */
    check(wr_file("f0", 0, K_PAT, 1, 64) == 0, "write f0 (0 octets)");
    check(wr_file("f1", 1, K_PAT, 1, 64) == 0, "write f1 (1 octet)");
    check(wr_file("f255", 255, K_PAT, 2, 100) == 0, "write f255 (255 octets)");
    check(wr_file("f256", 256, K_PAT, 3, 128) == 0, "write f256 (256 octets)");
    check(wr_file("f257", 257, K_PAT, 4, 128) == 0, "write f257 (257 octets)");
    check(wr_file("f1000", 1000, K_PAT, 5, 100) == 0, "write f1000 (1,000 octets, spans blocks)");
    check(wr_file("big1300", 1300, K_PAT, 6, 37) == 0, "write big1300 (1,300 octets in pieces of 37, 6 blocks, skip pointers)");
    check(wr_file("all256", 256, K_ALL, 0, 64) == 0, "write all256 (octet values 0..255 in order)");
    check(wr_file("high", 200, K_HIGH, 0, 50) == 0, "write high (200 octets, all above 0x7F)");
    check_file("f0", 0, K_PAT, 1, "read f0: size 0");
    check_file("f1", 1, K_PAT, 1, "read f1: 1 octet identical");
    check_file("f255", 255, K_PAT, 2, "read f255: 255 octets identical");
    check_file("f256", 256, K_PAT, 3, "read f256: 256 octets identical");
    check_file("f257", 257, K_PAT, 4, "read f257: 257 octets identical");
    check_file("f1000", 1000, K_PAT, 5, "read f1000: 1,000 octets identical");
    check_file("big1300", 1300, K_PAT, 6, "read big1300: 1,300 octets identical");
    check(lfs_remove(&g_lfs, "big1300") == 0, "remove big1300 (its 6 blocks are free again)");
    check_file("all256", 256, K_ALL, 0, "read all256: all 256 octet values identical");
    check_file("high", 200, K_HIGH, 0, "read high: octets above 0x7F identical");

    /* ---- append, seek, truncate */
    {
        uint8_t b[16]; lfs_soff_t p; lfs_ssize_t r; int ok = 1; unsigned j;
        e = open_("f1000", LFS_O_RDWR | LFS_O_APPEND);
        for (j = 0; j < 16; j++) b[j] = pat(1000UL + j, 5);
        r = lfs_file_write(&g_lfs, &g_f, b, 16);
        ok = (e == 0 && r == 16 && lfs_file_close(&g_lfs, &g_f) == 0);
        check(ok, "append 16 octets to f1000");
        check_file("f1000", 1016, K_PAT, 5, "read f1000 after append: 1,016 octets identical");
        e = open_("f1000", LFS_O_RDONLY);
        p = lfs_file_seek(&g_lfs, &g_f, 500, LFS_SEEK_SET);
        r = lfs_file_read(&g_lfs, &g_f, b, 10);
        ok = (e == 0 && p == 500 && r == 10);
        for (j = 0; j < 10 && ok; j++) if (b[j] != pat(500UL + j, 5)) ok = 0;
        check(ok, "seek to 500 and read 10 octets");
        p = lfs_file_seek(&g_lfs, &g_f, -6, LFS_SEEK_END);
        r = lfs_file_read(&g_lfs, &g_f, b, 10);
        ok = (p == 1010 && r == 6);
        for (j = 0; j < 6 && ok; j++) if (b[j] != pat(1010UL + j, 5)) ok = 0;
        check(ok, "seek from the end and read the last 6 octets");
        p = lfs_file_seek(&g_lfs, &g_f, 20, LFS_SEEK_CUR);
        check(p == 1036 && lfs_file_tell(&g_lfs, &g_f) == 1036 && lfs_file_size(&g_lfs, &g_f) == 1016, "seek past the end: tell 1,036, size 1,016");
        lfs_file_close(&g_lfs, &g_f);
        e = open_("f1000", LFS_O_RDWR);
        e |= lfs_file_truncate(&g_lfs, &g_f, 300);
        e |= lfs_file_close(&g_lfs, &g_f);
        check(e == 0, "truncate f1000 to 300 octets");
        check_file("f1000", 300, K_PAT, 5, "read f1000 after truncate: 300 octets identical");
        e = open_("f1000", LFS_O_RDWR);
        e |= lfs_file_truncate(&g_lfs, &g_f, 700);
        e |= lfs_file_close(&g_lfs, &g_f);
        check(e == 0, "extend f1000 to 700 octets");
        {   /* octets 300..699 must be zero */
            int z = 1; uint8_t q[100]; unsigned long pos;
            e = open_("f1000", LFS_O_RDONLY); lfs_file_seek(&g_lfs, &g_f, 300, LFS_SEEK_SET);
            for (pos = 300; pos < 700 && z; pos += 100) {
                r = lfs_file_read(&g_lfs, &g_f, q, 100);
                if (r != 100) { z = 0; break; }
                for (j = 0; j < 100; j++) if (q[j] != 0) z = 0;
            }
            lfs_file_close(&g_lfs, &g_f);
            check(e == 0 && z, "octets 300..699 of the extended file are zero");
        }
    }

    /* ---- directories, rename, remove */
    {
        struct lfs_info in; lfs_dir_t d; int n = 0, names_ok = 0; unsigned seen = 0;
        check(lfs_mkdir(&g_lfs, "d1") == 0, "mkdir d1");
        check(lfs_mkdir(&g_lfs, "d1/sub") == 0, "mkdir d1/sub");
        check(lfs_mkdir(&g_lfs, "d1") == LFS_ERR_EXIST, "mkdir of an existing name returns LFS_ERR_EXIST");
        check(wr_file("d1/sub/deep", 500, K_PAT, 9, 128) == 0, "write d1/sub/deep (500 octets)");
        check(wr_file("tomove", 300, K_PAT, 7, 100) == 0, "write tomove (300 octets)");
        check(lfs_rename(&g_lfs, "tomove", "d1/moved") == 0, "rename tomove to d1/moved (across directories)");
        check(lfs_stat(&g_lfs, "tomove", &in) == LFS_ERR_NOENT, "old name tomove is gone (LFS_ERR_NOENT)");
        check_file("d1/moved", 300, K_PAT, 7, "read d1/moved: 300 octets identical");
        check(wr_file("old", 100, K_PAT, 8, 100) == 0, "write old (100 octets)");
        check(lfs_rename(&g_lfs, "old", "ren") == 0, "rename old to ren (same directory)");
        check_file("ren", 100, K_PAT, 8, "read ren: 100 octets identical");
        check(lfs_remove(&g_lfs, "d1") == LFS_ERR_NOTEMPTY, "remove of a non-empty directory returns LFS_ERR_NOTEMPTY");
        e = lfs_dir_open(&g_lfs, &d, "/");
        while (e == 0 && lfs_dir_read(&g_lfs, &d, &in) > 0) {
            n++;
            if (!strcmp(in.name, "f257")) { if (in.type == LFS_TYPE_REG && in.size == 257) seen |= 1; }
            if (!strcmp(in.name, "d1")) { if (in.type == LFS_TYPE_DIR) seen |= 2; }
            if (!strcmp(in.name, "f1000")) { if (in.size == 700) seen |= 4; }
        }
        names_ok = (seen == 7);
        lfs_dir_close(&g_lfs, &d);
        pf("     root listing: %u entries (. and .. included)\n", U(n));
        check(e == 0 && names_ok && n == 12, "root listing: 10 entries plus . and .., names, types and sizes right (f257, d1, f1000 spot-checked)");
        e = lfs_dir_open(&g_lfs, &d, "d1"); n = 0; seen = 0;
        while (e == 0 && lfs_dir_read(&g_lfs, &d, &in) > 0) { n++; if (!strcmp(in.name, "moved") && in.size == 300) seen |= 1; if (!strcmp(in.name, "sub") && in.type == LFS_TYPE_DIR) seen |= 2; }
        lfs_dir_close(&g_lfs, &d);
        check(e == 0 && n == 4 && seen == 3, "d1 listing: moved (300) and sub");
        check(wr_file("gone", 700, K_PAT, 11, 100) == 0, "write gone (700 octets)");
        check(lfs_remove(&g_lfs, "gone") == 0, "remove gone");
        check(lfs_stat(&g_lfs, "gone", &in) == LFS_ERR_NOENT, "stat of a removed file returns LFS_ERR_NOENT");
        check(lfs_remove(&g_lfs, "d1/sub") == LFS_ERR_NOTEMPTY, "remove d1/sub with a file in it returns LFS_ERR_NOTEMPTY");
        check(lfs_mkdir(&g_lfs, "e1") == 0 && lfs_remove(&g_lfs, "e1") == 0, "mkdir then remove an empty directory");
    }

    /* ---- user attribute with octets above 0x7F */
    {
        uint8_t v[4] = { 0xDE, 0xAD, 0xBE, 0xEF }, r[4] = { 0, 0, 0, 0 };
        e = lfs_setattr(&g_lfs, "f1", 0x74, v, 4);
        i = (unsigned)lfs_getattr(&g_lfs, "f1", 0x74, r, 4);
        check(e == 0 && i == 4 && r[0] == 0xDE && r[1] == 0xAD && r[2] == 0xBE && r[3] == 0xEF, "set and get a 4-octet attribute (0xDE 0xAD 0xBE 0xEF)");
    }

    /* ---- extend a file with a truncated copy for the final image later; first: unmount, mount, re-read everything */
    check(lfs_unmount(&g_lfs) == 0, "unmount");
    check(lfs_mount(&g_lfs, &g_cfg) == 0, "mount again (warm)");
    check_file("f257", 257, K_PAT, 4, "after remount: f257 identical");
    check_file("all256", 256, K_ALL, 0, "after remount: all256 identical");
    check_file("d1/sub/deep", 500, K_PAT, 9, "after remount: d1/sub/deep identical");
    check(fs_remount_cold() == 0, "cold mount (library state wiped, RAM image kept)");
    check_file("high", 200, K_HIGH, 0, "after cold mount: high identical");
    {
        lfs_ssize_t used = lfs_fs_size(&g_lfs);
        pf("     fs_size: %d blocks in use of %u\n", D(used), U(NB));
        check(used > 0 && used < (lfs_ssize_t)NB, "fs_size reports blocks in use");
    }

    /* ---- the stress tests start on a fresh format: the files above occupy most of the 30 blocks */
    disk_erase_all();
    check(lfs_format(&g_lfs, &g_cfg) == 0 && lfs_mount(&g_lfs, &g_cfg) == 0, "fresh format and mount for the stress tests");

    /* ---- fill until LFS_ERR_NOSPC, recover */
    {
        char nm[12]; unsigned k = 0; int werr = 0, last = 0; unsigned long total = 0;
        check(wr_file("keep", 500, K_PAT, 12, 100) == 0, "write keep (500 octets) before the fill");
        for (k = 0; k < 40U && !werr; k++) {
            nm[0] = 'z'; nm[1] = (char)('0' + k / 10U); nm[2] = (char)('0' + k % 10U); nm[3] = 0;
            werr = wr_file(nm, 1000, K_PAT, 20 + k, 100);
            if (!werr) total += 1000; else last = (int)k;
        }
        pf("     filled %u octets in %u files, then error %d\n", U(total), U(k - 1), D(werr));
        check(werr == LFS_ERR_NOSPC, "filling the device ends in LFS_ERR_NOSPC");
        {   /* the files written before the error are whole */
            int allok = 1; unsigned q;
            for (q = 0; q < (unsigned)last; q++) {
                nm[1] = (char)('0' + q / 10U); nm[2] = (char)('0' + q % 10U);
                if (rd_cmp(nm, 1000, K_PAT, 20 + q)) allok = 0;
            }
            check(allok, "files written before the NOSPC are intact");
        }
        check_file("keep", 500, K_PAT, 12, "older file keep intact after NOSPC");
        e = 0;
        {   /* the file that hit NOSPC may or may not have an entry; the others must */
            unsigned q;
            for (q = 0; q <= (unsigned)last; q++) {
                int r2;
                nm[1] = (char)('0' + q / 10U); nm[2] = (char)('0' + q % 10U);
                r2 = lfs_remove(&g_lfs, nm);
                if (r2 != 0 && !(q == (unsigned)last && r2 == LFS_ERR_NOENT)) e = r2;
            }
        }
        check(e == 0, "remove the filler files");
        check(wr_file("after_fill", 1500, K_PAT, 30, 100) == 0, "after the filler is removed a 1,500 octet file can be written");
        check_file("after_fill", 1500, K_PAT, 30, "after_fill identical");
        check(lfs_remove(&g_lfs, "after_fill") == 0, "remove after_fill");
    }

    /* ---- simulated power loss: the block device refuses every write after N program calls */
    {
        unsigned mode, n, whole = 0, ones_old = 0, ones_new = 0, bad = 0, nmount = 0, ver = 0, total = 0; int okstable = 1;
        check(wr_file("stable", 400, K_PAT, 40, 100) == 0, "write stable (400 octets)");
        check(wr_file("pl", 700, K_PAT, 100, 100) == 0, "write pl (700 octets, version 100)");
        for (mode = 0; mode < 2; mode++) {
            for (n = 1; n <= 60; n++) {
                int err; int ok;
                total++;
                g_torn = (int)mode; g_torn_done = 0; g_prog_left = (long)n;
                err = wr_file("pl", 700, K_PAT, ver + 101, 100);       /* rewrite pl with the next version */
                g_prog_left = -1;                                       /* power is back */
                ok = (fs_remount_cold() == 0);
                if (!ok) { nmount++; pf("     cut %u/%u: mount failed\n", U(mode), U(n)); continue; }
                if (rd_cmp("pl", 700, K_PAT, ver + 101) == 0) { ones_new++; ver++; whole++; }
                else if (rd_cmp("pl", 700, K_PAT, ver + 100) == 0) { ones_old++; whole++; }
                else { bad++; pf("     cut %u/%u: pl is neither the old nor the new version (write returned %d)\n", U(mode), U(n), D(err)); }
                if (rd_cmp("stable", 400, K_PAT, 40)) okstable = 0;
            }
        }
        pf("     %u cuts: %u left the new version, %u the old version, %u neither, %u failed to mount\n", U(total), U(ones_new), U(ones_old), U(bad), U(nmount));
        check(nmount == 0, "every power cut was followed by a successful mount");
        check(bad == 0 && whole == total, "after every cut the file is whole: the old or the new version, never a mix");
        check(ones_old > 0 && ones_new > 0, "the sweep produced both outcomes (old kept, new committed)");
        check(okstable, "the untouched file stable is intact after every cut");
        g_prog_left = -1; g_torn = 0;
        check(wr_file("pl", 700, K_PAT, 7, 100) == 0 && rd_cmp("pl", 700, K_PAT, 7) == 0, "the file system accepts writes after the cuts");
        check(lfs_remove(&g_lfs, "pl") == 0 && lfs_remove(&g_lfs, "stable") == 0, "remove pl and stable");
    }

    /* ---- timings on the CPU timer (120 MHz), median of 8 */
    {
        unsigned long tw[8], tr[8], tm[8], tf[8], tren[8], trm[8], tapp[8], tstat[8], c0; unsigned r; struct lfs_info in; int allok = 1;
        check(lfs_mkdir(&g_lfs, "tm") == 0, "mkdir tm for timing");
        for (r = 0; r < 8; r++) {
            { unsigned q; for (q = 0; q < sizeof(g_tb); q++) g_tb[q] = pat(q, r); }
            c0 = hw_cycles(); e = tm_write("tm/a", 1000); tw[r] = micros_since(c0); if (e) allok = 0;
            c0 = hw_cycles(); e = tm_read("tm/a", 1000); tr[r] = micros_since(c0); if (e) allok = 0;
            c0 = hw_cycles(); e = lfs_stat(&g_lfs, "tm/a", &in); tstat[r] = micros_since(c0); if (e) allok = 0;
            c0 = hw_cycles(); e = lfs_rename(&g_lfs, "tm/a", "tm/b"); tren[r] = micros_since(c0); if (e) allok = 0;
            { uint8_t b[16] = {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16}; lfs_ssize_t w = 0;
              c0 = hw_cycles(); e = open_("tm/b", LFS_O_WRONLY | LFS_O_APPEND); if (!e) { w = lfs_file_write(&g_lfs, &g_f, b, 16); e = lfs_file_close(&g_lfs, &g_f); } tapp[r] = micros_since(c0); if (e || w != 16) allok = 0; }
            c0 = hw_cycles(); e = lfs_remove(&g_lfs, "tm/b"); trm[r] = micros_since(c0); if (e) allok = 0;
            c0 = hw_cycles(); e = lfs_mkdir(&g_lfs, "tm/dd"); tm[r] = micros_since(c0); if (e) allok = 0;
            e = lfs_remove(&g_lfs, "tm/dd"); if (e) allok = 0;
        }
        check(allok, "timing loop: every operation returned 0");
        for (r = 0; r < 8; r++) {
            c0 = hw_cycles(); e = lfs_unmount(&g_lfs); e |= lfs_mount(&g_lfs, &g_cfg); tf[r] = micros_since(c0); if (e) allok = 0;
        }
        check(allok, "timing loop: unmount and mount returned 0");
        pf("TIME write_1000_octets_us %u\n", U(median(tw, 8)));
        pf("TIME read_1000_octets_us %u\n", U(median(tr, 8)));
        pf("TIME stat_us %u\n", U(median(tstat, 8)));
        pf("TIME rename_us %u\n", U(median(tren, 8)));
        pf("TIME append_16_octets_us %u\n", U(median(tapp, 8)));
        pf("TIME remove_1000_octet_file_us %u\n", U(median(trm, 8)));
        pf("TIME mkdir_us %u\n", U(median(tm, 8)));
        pf("TIME unmount_plus_mount_us %u\n", U(median(tf, 8)));
        lfs_remove(&g_lfs, "tm");
        {   unsigned long t[8]; for (r = 0; r < 8; r++) { disk_erase_all(); c0 = hw_cycles(); e = lfs_format(&g_lfs, &g_cfg); t[r] = micros_since(c0); } pf("TIME format_us %u\n", U(median(t, 8))); check(e == 0, "format timing loop returned 0"); }
    }

    /* ---- the final image: a fixed set of files on a fresh format, checked here, dumped for the Mac */
    {
        unsigned bad = 0;
        e = build_final_image();
        check(e == 0, "build the final image on a fresh format"); if (e) pf("     returned %d\n", D(e));
        e = lfs_mount(&g_lfs, &g_cfg); check(e == 0, "mount the final image");
        if (e == 0) {
            verify_manifest(&bad);
            check(bad == 0, "final image: all 14 manifest entries identical (files, directories, zero-filled tail)");
            { uint8_t r[4] = {0,0,0,0}; lfs_ssize_t n = lfs_getattr(&g_lfs, "f1", 0x74, r, 4);
              check(n == 4 && r[0] == 0xDE && r[1] == 0xAD && r[2] == 0xBE && r[3] == 0xEF, "final image: attribute on f1 identical"); }
            lfs_unmount(&g_lfs);
        }
    }
    check(g_viol == 0, "no program went into an octet that was not erased (whole run)");
    check(g_badval == 0, "no program carried a value above 0xFF (whole run)");

summary:
    pf("PROGVIOL %u BADVAL %u (program into a non-erased octet, value above 0xFF)\n", U(g_viol), U(g_badval));
    pf("STACK used %u of %u words\n", U(stack_used_words()), U((unsigned long)(&__TI_STACK_END - &__stack)));
    pf("OPS reads=%u progs=%u erases=%u\n", U(g_reads), U(g_progs), U(g_erases));
    pf("LITTLEFS CHECK: %s (%u checks passed, %u failed)\n", g_fail == 0 ? "PASS" : "FAIL", U(g_pass), U(g_fail));
    /* the image: 32 octets per line, as hex */
    {
        unsigned long off, j; unsigned long crc = lfs_crc(0xFFFFFFFFUL, g_disk, sizeof(g_disk));
        for (off = 0; off < sizeof(g_disk); off += 32) {
            pf("IMG %04x ", U(off));
            for (j = 0; j < 32; j++) pf("%02x", U(g_disk[off + j] & 0xFFU));
            pf("\n");
        }
        pf("IMGCRC %08x\n", U(crc));
        pf("IMGEND\n");
        for (off = 0; off < sizeof(MAN) / sizeof(MAN[0]); off++)
            pf("MAN %s %u %u %u %u %u\n", MAN[off].path, U(MAN[off].size), U(mk_kind(&MAN[off])), U(MAN[off].seed), U(MAN[off].isdir), U(MAN[off].zfrom));
    }
    for (;;) {
        unsigned long c0 = hw_cycles();
        while (hw_cycles() - c0 < 2UL * 120000000UL) {}
        pf("IDLE %u\n", U(hw_cycles() / 120000000UL));
    }
}
