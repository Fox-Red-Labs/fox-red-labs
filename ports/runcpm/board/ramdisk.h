/* A small RAM disk for RunCPM on the LP-AM243: files by path ("A/0/NAME.EXT"), 4 kB chunks from one static pool.
 * No sector or block structure: the files are plain byte arrays, as they are on the host folders RunCPM expects. Written for this port. */
#ifndef RAMDISK_H
#define RAMDISK_H

#include <stdint.h>
#include <string.h>

#ifndef RD_MAXFILES
#define RD_MAXFILES 48
#endif
#ifndef RD_NCHUNK
#define RD_NCHUNK 160 /* pool of 160 x 4 kB = 640 kB */
#endif
#define RD_CHUNK 4096
#define RD_MAXCH 96 /* one file holds at most 384 kB */
#define RD_NAMELEN 24

typedef struct {
    char name[RD_NAMELEN]; /* empty = slot free */
    uint32_t size;
    uint16_t ch[RD_MAXCH]; /* pool chunk number + 1, 0 = none */
} rd_file;

static rd_file rd_files[RD_MAXFILES];
static uint8_t rd_pool[RD_NCHUNK][RD_CHUNK] __attribute__((aligned(64)));
static uint8_t rd_chunk_used[RD_NCHUNK];
static uint32_t rd_drives = 0;       /* bit n: drive 'A'+n exists */
static uint32_t rd_users[16];        /* per drive: bit n = user area n exists */

static int rd_userbit(char c) { return c >= '0' && c <= '9' ? c - '0' : (c >= 'A' && c <= 'Z' ? c - 'A' + 10 : -1); }

static int rd_find(const char *path) {
    if (strlen(path) >= RD_NAMELEN) return -1;
    for (int i = 0; i < RD_MAXFILES; i++)
        if (rd_files[i].name[0] && !strcmp(rd_files[i].name, path)) return i;
    return -1;
}

static const char *rd_slot_name(int i) { return rd_files[i].name[0] ? rd_files[i].name : 0; }
static long rd_size(int f) { return (long)rd_files[f].size; }

static int rd_drive_exists(char d) { return d >= 'A' && d <= 'P' && (rd_drives >> (d - 'A') & 1); }

static int rd_make_drive(char d) {
    if (d < 'A' || d > 'P' || rd_drive_exists(d)) return 0;
    rd_drives |= 1u << (d - 'A');
    rd_users[d - 'A'] |= 1u;
    return 1;
}

static void rd_make_user(char d, char u) {
    int b = rd_userbit(u);
    if (d >= 'A' && d <= 'P' && b >= 0) rd_users[d - 'A'] |= 1u << b;
}

static int rd_exists(const char *path) {
    char p[RD_NAMELEN + 2];
    size_t n = strlen(path);
    if (n >= RD_NAMELEN) return 0;
    memcpy(p, path, n + 1);
    if (n > 1 && p[n - 1] == '/') p[--n] = 0;
    if (n == 1) return rd_drive_exists(p[0]);
    if (n == 3 && p[1] == '/') { int b = rd_userbit(p[2]); return rd_drive_exists(p[0]) && b >= 0 && (rd_users[p[0] - 'A'] >> b & 1); }
    return rd_find(p) >= 0;
}

static int rd_alloc_chunk(void) {
    for (int i = 0; i < RD_NCHUNK; i++)
        if (!rd_chunk_used[i]) { rd_chunk_used[i] = 1; memset(rd_pool[i], 0, RD_CHUNK); return i; }
    return -1;
}

static void rd_free_from(int f, uint32_t first) { /* free chunks first.. */
    for (uint32_t c = first; c < RD_MAXCH; c++)
        if (rd_files[f].ch[c]) { rd_chunk_used[rd_files[f].ch[c] - 1] = 0; rd_files[f].ch[c] = 0; }
}

static int rd_truncate(int f, long len) {
    rd_file *F = &rd_files[f];
    if (len < 0) return -1;
    if ((uint32_t)len < F->size) {
        rd_free_from(f, ((uint32_t)len + RD_CHUNK - 1) / RD_CHUNK);
        uint32_t c = (uint32_t)len / RD_CHUNK, off = (uint32_t)len % RD_CHUNK; /* keep the unused tail of the last chunk zero */
        if (off && F->ch[c]) memset(&rd_pool[F->ch[c] - 1][off], 0, RD_CHUNK - off);
    }
    if ((uint32_t)len > RD_MAXCH * RD_CHUNK) return -1;
    F->size = (uint32_t)len;
    return 0;
}

static int rd_create(const char *path, int truncate) {
    int f = rd_find(path);
    if (f >= 0) { if (truncate) rd_truncate(f, 0); return f; }
    if (strlen(path) >= RD_NAMELEN) return -1;
    for (int i = 0; i < RD_MAXFILES; i++)
        if (!rd_files[i].name[0]) { memset(&rd_files[i], 0, sizeof rd_files[i]); strcpy(rd_files[i].name, path); return i; }
    return -1;
}

static long rd_read(int f, long pos, void *buf, long n) {
    rd_file *F = &rd_files[f];
    if (pos < 0 || (uint32_t)pos >= F->size) return 0;
    if ((uint32_t)(pos + n) > F->size) n = (long)F->size - pos;
    long done = 0;
    while (done < n) {
        uint32_t c = (uint32_t)(pos + done) / RD_CHUNK, off = (uint32_t)(pos + done) % RD_CHUNK;
        long k = RD_CHUNK - off; if (k > n - done) k = n - done;
        if (F->ch[c]) memcpy((uint8_t *)buf + done, &rd_pool[F->ch[c] - 1][off], k); else memset((uint8_t *)buf + done, 0, k);
        done += k;
    }
    return n;
}

/* Writes n bytes at pos, growing the file (a gap reads as zeros). Returns the bytes written, fewer than n when the pool is full. */
static long rd_write(int f, long pos, const void *buf, long n) {
    rd_file *F = &rd_files[f];
    if (pos < 0 || (uint32_t)(pos + n) > RD_MAXCH * RD_CHUNK) return 0;
    long done = 0;
    while (done < n) {
        uint32_t c = (uint32_t)(pos + done) / RD_CHUNK, off = (uint32_t)(pos + done) % RD_CHUNK;
        long k = RD_CHUNK - off; if (k > n - done) k = n - done;
        if (!F->ch[c]) { int a = rd_alloc_chunk(); if (a < 0) break; F->ch[c] = (uint16_t)(a + 1); }
        memcpy(&rd_pool[F->ch[c] - 1][off], (const uint8_t *)buf + done, k);
        done += k;
    }
    if ((uint32_t)(pos + done) > F->size) F->size = (uint32_t)(pos + done);
    return done;
}

static int rd_remove(const char *path) {
    int f = rd_find(path);
    if (f < 0) return -1;
    rd_free_from(f, 0);
    memset(&rd_files[f], 0, sizeof rd_files[f]);
    return 0;
}

static int rd_rename(const char *a, const char *b) {
    int f = rd_find(a);
    if (f < 0 || strlen(b) >= RD_NAMELEN) return -1;
    int g = rd_find(b);
    if (g >= 0 && g != f) rd_remove(b);
    strcpy(rd_files[f].name, b);
    return 0;
}

static uint32_t rd_chunks_free(void) {
    uint32_t n = 0;
    for (int i = 0; i < RD_NCHUNK; i++) n += !rd_chunk_used[i];
    return n;
}

#endif
