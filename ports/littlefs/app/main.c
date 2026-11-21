// littlefs v2.11.3 on the LP-MSPM0G3519: boot counter, boot log, directory listing, timings.
//   default build  : demo. Mounts (formats if needed), counts the boot, appends a log line, lists the root
//                    directory, then times mount, a 4 kB write and a 4 kB read three times each.
//   -DPOWERLOSS    : test image. Same boot steps, then rewrites a 4 kB file and a counter file in a loop
//                    until the Mac resets the chip. Every boot prints a CHK line the Mac script checks.
// Console: UART0 on PA10/PA11 (the probe's serial port), 115200 8N1.
#include <string.h>
#include <ti/devices/msp/msp.h>
#include <ti/driverlib/driverlib.h>
#include "hal.h"
#include "lfs.h"
#include "lfs_flash.h"

static void ps(const char *s) { while (*s) { if (*s == '\n') hal_putc('\r'); hal_putc(*s++); } }
static void pd(int32_t v) {
    char b[12]; int n = 0; uint32_t u = v < 0 ? (uint32_t)(-v) : (uint32_t)v;
    if (v < 0) hal_putc('-');
    do { b[n++] = '0' + u % 10; u /= 10; } while (u);
    while (n) hal_putc(b[--n]);
}
__attribute__((unused)) static void px(uint32_t v) { for (int i = 28; i >= 0; i -= 4) hal_putc("0123456789abcdef"[(v >> i) & 15]); }

void NMI_Handler(void) {   // flash ECC double error or another NMI: say which, then wait for a reset
    ps("NMI idx="); pd(SYSCTL->SOCLOCK.NMIIIDX); ps("\n");
    for (;;) {}
}

static lfs_t lfs;
static const struct lfs_file_config fcfg = { .buffer = lfs_file_buf };

static int read_u32(const char *path, uint32_t *v) {
    lfs_file_t f;
    int e = lfs_file_opencfg(&lfs, &f, path, LFS_O_RDONLY, &fcfg);
    if (e < 0) return e;
    lfs_ssize_t n = lfs_file_read(&lfs, &f, v, 4);
    lfs_file_close(&lfs, &f);
    return n == 4 ? 0 : LFS_ERR_CORRUPT;
}
static int write_u32(const char *path, uint32_t v) {
    lfs_file_t f;
    int e = lfs_file_opencfg(&lfs, &f, path, LFS_O_WRONLY | LFS_O_CREAT | LFS_O_TRUNC, &fcfg);
    if (e < 0) return e;
    lfs_file_write(&lfs, &f, &v, 4);
    return lfs_file_close(&lfs, &f);
}

// 4 kB file: 4-byte sequence number, 4088 bytes of pattern from the sequence, 4-byte CRC of the first 4092.
#define BLOB 4096u
static void blob_chunk(uint32_t seq, uint32_t off, uint8_t *p, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) {
        uint32_t k = off + i;
        p[i] = k < 4 ? (uint8_t)(seq >> (8 * k)) : (uint8_t)(seq * 31u + k * 7u);
    }
}
static int blob_write(uint32_t seq) {
    lfs_file_t f; uint8_t c[128]; uint32_t crc = 0xffffffffu;
    int e = lfs_file_opencfg(&lfs, &f, "blob", LFS_O_WRONLY | LFS_O_CREAT | LFS_O_TRUNC, &fcfg);
    if (e < 0) return e;
    for (uint32_t off = 0; off < BLOB - 4; off += sizeof c) {
        uint32_t n = BLOB - 4 - off < sizeof c ? BLOB - 4 - off : sizeof c;
        blob_chunk(seq, off, c, n); crc = lfs_crc(crc, c, n);
        if (lfs_file_write(&lfs, &f, c, n) != (lfs_ssize_t)n) { lfs_file_close(&lfs, &f); return LFS_ERR_IO; }
    }
    lfs_file_write(&lfs, &f, &crc, 4);
    return lfs_file_close(&lfs, &f);
}
// returns 0 and the sequence when the file is whole; a negative code otherwise (-101 short, -102 CRC, -103 pattern)
static int blob_check(uint32_t *seq) {
    lfs_file_t f; uint8_t c[128], x[128]; uint32_t crc = 0xffffffffu, s = 0;
    int e = lfs_file_opencfg(&lfs, &f, "blob", LFS_O_RDONLY, &fcfg);
    if (e < 0) return e;
    int bad = 0;
    for (uint32_t off = 0; off < BLOB - 4; off += sizeof c) {
        uint32_t n = BLOB - 4 - off < sizeof c ? BLOB - 4 - off : sizeof c;
        if (lfs_file_read(&lfs, &f, c, n) != (lfs_ssize_t)n) { lfs_file_close(&lfs, &f); return -101; }
        if (off == 0) memcpy(&s, c, 4);
        blob_chunk(s, off, x, n);
        if (memcmp(c, x, n)) bad = -103;
        crc = lfs_crc(crc, c, n);
    }
    uint32_t stored = 0;
    if (lfs_file_read(&lfs, &f, &stored, 4) != 4) bad = -101;
    lfs_file_close(&lfs, &f);
    if (bad) return bad;
    if (stored != crc) return -102;
    *seq = s;
    return 0;
}

static char logbuf[8192];
static void append_log(uint32_t boot) {
    lfs_file_t f; char l[24]; int n = 0; uint32_t u = boot; char t[12]; int m = 0;
    memcpy(l, "boot ", 5); n = 5;
    do { t[m++] = '0' + u % 10; u /= 10; } while (u);
    while (m) l[n++] = t[--m];
    l[n++] = '\n';
    if (lfs_file_opencfg(&lfs, &f, "boot.log", LFS_O_WRONLY | LFS_O_CREAT | LFS_O_APPEND, &fcfg) < 0) return;
    lfs_file_write(&lfs, &f, l, n);
    lfs_file_close(&lfs, &f);
}
// Checks boot.log: every line is "boot <k>" and k rises. Returns the line count, or -1 when a line is malformed.
// *gaps counts lines whose number skipped ahead; *last is the last number.
static int log_check(int *gaps, uint32_t *last) {
    lfs_file_t f;
    *gaps = 0; *last = 0;
    if (lfs_file_opencfg(&lfs, &f, "boot.log", LFS_O_RDONLY, &fcfg) < 0) return 0;
    lfs_ssize_t n = lfs_file_read(&lfs, &f, logbuf, sizeof logbuf - 1);
    lfs_file_close(&lfs, &f);
    if (n < 0) return -1;
    logbuf[n] = 0;
    uint32_t prev = 0; int lines = 0; const char *p = logbuf;
    while (*p) {
        if (memcmp(p, "boot ", 5)) return -1;
        p += 5; uint32_t k = 0; int d = 0;
        while (*p >= '0' && *p <= '9') { k = k * 10 + (*p++ - '0'); d++; }
        if (!d || *p != '\n' || k <= prev) return -1;
        if (k != prev + 1) (*gaps)++;
        p++; prev = k; lines++;
    }
    *last = prev;
    return lines;
}

__attribute__((unused)) static void list_root(void) {
    lfs_dir_t d; struct lfs_info info;
    if (lfs_dir_open(&lfs, &d, "/") < 0) { ps("LS open failed\n"); return; }
    while (lfs_dir_read(&lfs, &d, &info) > 0) {
        ps("LS "); ps(info.type == LFS_TYPE_DIR ? "d " : "- "); pd(info.size); ps(" "); ps(info.name); ps("\n");
    }
    lfs_dir_close(&lfs, &d);
}

static int mount_or_format(uint32_t *us, int *formatted) {
    uint32_t t = hal_us();
#ifdef FORCE_FORMAT   // one-off image that wipes the file system, for a clean start
    lfs_format(&lfs, &lfs_cfg);
    t = hal_us();
#endif
    int e = lfs_mount(&lfs, &lfs_cfg);
    *formatted = 0;
    if (e < 0) {
        ps("MOUNT err="); pd(e); ps(" formatting\n");
        e = lfs_format(&lfs, &lfs_cfg);
        if (e < 0) return e;
        t = hal_us(); e = lfs_mount(&lfs, &lfs_cfg); *us = hal_us() - t; *formatted = 1;
        return e;
    }
    *us = hal_us() - t;
    return 0;
}

__attribute__((unused)) static uint32_t med3(uint32_t a, uint32_t b, uint32_t c) { return a > b ? (b > c ? b : (a > c ? c : a)) : (a > c ? a : (b > c ? c : b)); }

int main(void) {
    hal_init();
    ps("\nLFS v2.11.3 MSPM0G3519 flash 0x70000 64x1kB\n");
    uint32_t mount_us = 0; int formatted = 0;
    int e = mount_or_format(&mount_us, &formatted);
    if (e < 0) { ps("FATAL mount err="); pd(e); ps("\n"); for (;;) {} }
    if (formatted) ps("FORMATTED\n");

    // CHK values describe the state found at boot, before this boot changes anything.
    uint32_t boot = 0, ctr = 0, bseq = 0;
    int eb = read_u32("boot", &boot), ec = read_u32("ctr", &ctr);
    int ek = blob_check(&bseq);
    int lg; uint32_t llast; int nl = log_check(&lg, &llast);
    ps("CHK formatted="); pd(formatted); ps(" boot="); pd(eb ? -1 : (int32_t)boot);
    ps(" ctr="); pd(ec ? -1 : (int32_t)ctr); ps(" blob="); pd(ek ? ek : (int32_t)bseq);
    ps(" log="); pd(nl); ps(" gaps="); pd(lg); ps(" last="); pd(llast); ps(" mount_us="); pd(mount_us); ps("\n");

    boot = eb ? 1 : boot + 1;
    write_u32("boot", boot);
    append_log(boot);
    ps("READY boot="); pd(boot); ps("\n");

#ifdef POWERLOSS
    uint32_t seq = ec ? 0 : ctr; if (!ek && bseq > seq) seq = bseq;
    for (;;) {
        seq++;
        if (blob_write(seq) < 0) { ps("WRITE FAIL blob\n"); for (;;) {} }
        if (write_u32("ctr", seq) < 0) { ps("WRITE FAIL ctr\n"); for (;;) {} }
    }
#else
    list_root();
    struct lfs_fsinfo fi; lfs_fs_stat(&lfs, &fi);
    ps("FS blocks_used="); pd(lfs_fs_size(&lfs)); ps(" of "); pd(LFS_FLASH_BLOCKS); ps(" disk_version=0x"); px(fi.disk_version); ps("\n");
    uint32_t mt[3], wt[3], rt[3];
    mt[0] = mount_us;
    for (int i = 1; i < 3; i++) { lfs_unmount(&lfs); uint32_t t = hal_us(); lfs_mount(&lfs, &lfs_cfg); mt[i] = hal_us() - t; }
    for (int i = 0; i < 3; i++) {
        uint32_t f0 = lfs_flash_us, e0 = lfs_erases, p0 = lfs_progs;
        uint32_t t = hal_us(); int w = blob_write(0x1000 + i); wt[i] = hal_us() - t;
        uint32_t s = 0; t = hal_us(); int r = blob_check(&s); rt[i] = hal_us() - t;
        ps("BENCH run="); pd(i + 1); ps(" write_us="); pd(wt[i]); ps(" flash_us="); pd(lfs_flash_us - f0); ps(" erases="); pd(lfs_erases - e0); ps(" progs="); pd(lfs_progs - p0); ps(" read_us="); pd(rt[i]);
        ps(" ok="); pd(w == 0 && r == 0 && s == 0x1000u + i); ps("\n");
    }
    lfs_remove(&lfs, "blob");
    ps("MOUNT_US "); pd(mt[0]); ps(" "); pd(mt[1]); ps(" "); pd(mt[2]); ps(" median "); pd(med3(mt[0], mt[1], mt[2])); ps("\n");
    ps("WRITE_US median "); pd(med3(wt[0], wt[1], wt[2])); ps("\nREAD_US median "); pd(med3(rt[0], rt[1], rt[2])); ps("\n");
    ps("DEMO DONE\n");
    for (;;) { hal_led(1); hal_delay_ms(500); hal_led(0); hal_delay_ms(500); }
#endif
}
