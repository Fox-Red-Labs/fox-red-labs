/* Mount the RAM block device dumped by the F2800137 image with the UNMODIFIED littlefs (third-party/littlefs) built for the host.
 *   mount_check <image file> <run log>
 * The image is the octets of the dump (one octet per byte here). The run log carries the manifest ("MAN path size kind seed isdir zfrom") and
 * the "IMGCRC" line. The program lists every entry, compares each file octet by octet with the generator the firmware used, checks the attribute,
 * and prints one summary line "MAC MOUNT: PASS|FAIL". Exit 0 on PASS. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "lfs.h"

#define BS 256
static uint8_t *img; static size_t imglen;
static int rd(const struct lfs_config *c, lfs_block_t b, lfs_off_t o, void *buf, lfs_size_t n) { (void)c; if ((size_t)b * BS + o + n > imglen) return LFS_ERR_IO; memcpy(buf, img + (size_t)b * BS + o, n); return 0; }
static int pr(const struct lfs_config *c, lfs_block_t b, lfs_off_t o, const void *buf, lfs_size_t n) { (void)c; if ((size_t)b * BS + o + n > imglen) return LFS_ERR_IO; memcpy(img + (size_t)b * BS + o, buf, n); return 0; }
static int er(const struct lfs_config *c, lfs_block_t b) { (void)c; memset(img + (size_t)b * BS, 0xff, BS); return 0; }
static int sy(const struct lfs_config *c) { (void)c; return 0; }

/* the firmware's generator (board/main.c), unchanged */
static uint8_t pat(unsigned long i, unsigned seed) { return (uint8_t)(((i * 7UL) ^ (i >> 3) ^ ((unsigned long)seed * 29UL) ^ (i >> 8) * 61UL) & 0xFFU); }
static uint8_t gen(int kind, unsigned long i, unsigned seed) {
    switch (kind) { case 1: return (uint8_t)(i & 0xFF); case 2: return (uint8_t)(0x80U | (pat(i, 3) & 0x7FU)); case 3: return 0; default: return pat(i, seed); }
}
typedef struct { char path[64]; unsigned long size; int kind; unsigned seed; int isdir; unsigned long zfrom; int seen; } man_t;
static man_t man[64]; static int nman;

static lfs_t lfs;
static unsigned long octets, diffs; static int entries;

static man_t *find(const char *p) { for (int i = 0; i < nman; i++) if (!strcmp(man[i].path, p)) return &man[i]; return NULL; }

static void check_file(const char *path, man_t *m) {
    lfs_file_t f; uint8_t b[64]; unsigned long pos = 0;
    if (lfs_file_open(&lfs, &f, path, LFS_O_RDONLY)) { printf("MAC   cannot open %s\n", path); diffs++; return; }
    lfs_soff_t sz = lfs_file_size(&lfs, &f);
    if ((unsigned long)sz != m->size) { printf("MAC   %s: size %ld, expected %lu\n", path, (long)sz, m->size); diffs++; }
    for (;;) {
        lfs_ssize_t r = lfs_file_read(&lfs, &f, b, sizeof b);
        if (r <= 0) break;
        for (lfs_ssize_t j = 0; j < r; j++, pos++) {
            uint8_t want = (m->zfrom && pos >= m->zfrom) ? 0 : gen(m->kind, pos, m->seed);
            octets++;
            if (b[j] != want) { if (diffs < 10) printf("MAC   %s: octet %lu is 0x%02x, expected 0x%02x\n", path, pos, b[j], want); diffs++; }
        }
    }
    if (pos != m->size) { printf("MAC   %s: read %lu octets, expected %lu\n", path, pos, m->size); diffs++; }
    lfs_file_close(&lfs, &f);
}

static void walk(const char *dir) {
    lfs_dir_t d; struct lfs_info in;
    if (lfs_dir_open(&lfs, &d, dir)) { printf("MAC   cannot open directory %s\n", dir); diffs++; return; }
    while (lfs_dir_read(&lfs, &d, &in) > 0) {
        char path[128];
        if (!strcmp(in.name, ".") || !strcmp(in.name, "..")) continue;
        snprintf(path, sizeof path, "%s%s%s", dir[0] == '/' && dir[1] == 0 ? "" : dir, dir[0] == '/' && dir[1] == 0 ? "" : "/", in.name);
        const char *key = path[0] == '/' ? path + 1 : path;
        man_t *m = find(key); entries++;
        printf("MAC   %-14s %s %5lu\n", key, in.type == LFS_TYPE_DIR ? "dir " : "file", (unsigned long)in.size);
        if (!m) { printf("MAC   %s is not in the manifest\n", key); diffs++; }
        else {
            m->seen = 1;
            if (m->isdir != (in.type == LFS_TYPE_DIR)) { printf("MAC   %s: wrong type\n", key); diffs++; }
            if (!m->isdir) check_file(key, m);
        }
        if (in.type == LFS_TYPE_DIR) walk(path);
    }
    lfs_dir_close(&lfs, &d);
}

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: mount_check <image> <log>\n"); return 2; }
    FILE *f = fopen(argv[1], "rb"); if (!f) { perror("image"); return 2; }
    fseek(f, 0, SEEK_END); imglen = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
    img = malloc(imglen); if (fread(img, 1, imglen, f) != imglen) return 2; fclose(f);
    unsigned long wantcrc = 0; int havecrc = 0;
    f = fopen(argv[2], "r"); if (!f) { perror("log"); return 2; }
    char line[256];
    while (fgets(line, sizeof line, f)) {
        man_t *m = &man[nman];
        char *p = strstr(line, " MAN ");     /* log lines are "<seconds> MAN ..." */
        if (p) {
            unsigned long size, zfrom; int kind, isdir; unsigned seed; char path[64];
            if (sscanf(p + 5, "%63s %lu %d %u %d %lu", path, &size, &kind, &seed, &isdir, &zfrom) == 6) {
                strcpy(m->path, path); m->size = size; m->kind = kind; m->seed = seed; m->isdir = isdir; m->zfrom = zfrom; nman++;
            }
        }
        p = strstr(line, " IMGCRC ");
        if (p) { wantcrc = strtoul(p + 8, NULL, 16); havecrc = 1; }
    }
    fclose(f);
    printf("MAC image %zu octets, manifest %d entries\n", imglen, nman);
    uint32_t crc = lfs_crc(0xffffffff, img, imglen);
    printf("MAC image crc %08lx, the board sent %08lx: %s\n", (unsigned long)crc, wantcrc, (havecrc && crc == wantcrc) ? "same" : "DIFFERENT");
    if (!havecrc || crc != wantcrc) diffs++;
    struct lfs_config cfg = { .read = rd, .prog = pr, .erase = er, .sync = sy, .read_size = 16, .prog_size = 16, .block_size = BS,
        .block_count = 0, .block_cycles = 500, .cache_size = 64, .lookahead_size = 16 };
    int e = lfs_mount(&lfs, &cfg);
    printf("MAC mount: %d\n", e);
    if (e) { printf("MAC MOUNT: FAIL (mount returned %d)\n", e); return 1; }
    struct lfs_fsinfo fi; lfs_fs_stat(&lfs, &fi);
    printf("MAC superblock: disk_version %x block_size %u block_count %u name_max %u file_max %u attr_max %u\n", fi.disk_version, fi.block_size, fi.block_count, fi.name_max, fi.file_max, fi.attr_max);
    printf("MAC blocks in use: %ld of %u\n", (long)lfs_fs_size(&lfs), fi.block_count);
    walk("/");
    for (int i = 0; i < nman; i++) if (!man[i].seen) { printf("MAC   %s is in the manifest but not on the disk\n", man[i].path); diffs++; }
    uint8_t v[4] = {0}; lfs_ssize_t n = lfs_getattr(&lfs, "f1", 0x74, v, 4);
    int attr_ok = (n == 4 && v[0] == 0xDE && v[1] == 0xAD && v[2] == 0xBE && v[3] == 0xEF);
    printf("MAC attribute 0x74 on f1: %s\n", attr_ok ? "DE AD BE EF" : "WRONG");
    if (!attr_ok) diffs++;
    /* the host can also write to this image: add a file and read it back (in memory only) */
    { lfs_file_t w; const char msg[] = "written on the Mac"; char back[32] = {0};
      int ok = !lfs_file_open(&lfs, &w, "mac.txt", LFS_O_WRONLY | LFS_O_CREAT) && lfs_file_write(&lfs, &w, msg, sizeof msg) == (lfs_ssize_t)sizeof msg && !lfs_file_close(&lfs, &w)
            && !lfs_file_open(&lfs, &w, "mac.txt", LFS_O_RDONLY) && lfs_file_read(&lfs, &w, back, sizeof back) == (lfs_ssize_t)sizeof msg && !strcmp(back, msg) && !lfs_file_close(&lfs, &w);
      printf("MAC the host can write into the image: %s\n", ok ? "yes" : "NO"); if (!ok) diffs++; }
    lfs_unmount(&lfs);
    printf("MAC MOUNT: %s (%d entries listed, %lu octets compared, %lu differences)\n", diffs == 0 ? "PASS" : "FAIL", entries, octets, diffs);
    return diffs == 0 ? 0 : 1;
}
