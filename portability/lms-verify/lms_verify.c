/* LMS and HSS signature check, RFC 8554 sections 4 to 6. SPDX-License-Identifier: BSD-3-Clause */
#include "lms_verify.h"

/* ---- SHA-256 (FIPS 180-4) */
static const uint32_t K[64] = {
0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,0x3956c25bu,0x59f111f1u,0x923f82a4u,0xab1c5ed5u,0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,
0xe49b69c1u,0xefbe4786u,0x0fc19dc6u,0x240ca1ccu,0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,0xc6e00bf3u,0xd5a79147u,0x06ca6351u,0x14292967u,
0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,0xa2bfe8a1u,0xa81a664bu,0xc24b8b70u,0xc76c51a3u,0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,0x391c0cb3u,0x4ed8aa4au,0x5b9cca4fu,0x682e6ff3u,0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,0x90befffau,0xa4506cebu,0xbef9a3f7u,0xc67178f2u};
#define ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

static void block(lms_sha *s) {
    uint32_t v[8], *w = s->w; unsigned i;
    for (i = 0; i < 8; i++) v[i] = s->h[i];
    for (i = 0; i < 64; i++) {
        uint32_t a, b;
        if (i >= 16) {
            a = w[(i + 1) & 15]; b = w[(i + 14) & 15];
            w[i & 15] += (ROR(a, 7) ^ ROR(a, 18) ^ (a >> 3)) + w[(i + 9) & 15] + (ROR(b, 17) ^ ROR(b, 19) ^ (b >> 10));
        }
        a = v[7] + (ROR(v[4], 6) ^ ROR(v[4], 11) ^ ROR(v[4], 25)) + (v[6] ^ (v[4] & (v[5] ^ v[6]))) + K[i] + w[i & 15];
        b = (ROR(v[0], 2) ^ ROR(v[0], 13) ^ ROR(v[0], 22)) + ((v[0] & v[1]) | (v[2] & (v[0] | v[1])));
        v[7] = v[6]; v[6] = v[5]; v[5] = v[4]; v[4] = v[3] + a; v[3] = v[2]; v[2] = v[1]; v[1] = v[0]; v[0] = a + b;
    }
    for (i = 0; i < 8; i++) s->h[i] += v[i];
    for (i = 0; i < 16; i++) w[i] = 0;
}
void lms_sha_init(lms_sha *s) {
    static const uint32_t iv[8] = {0x6a09e667u,0xbb67ae85u,0x3c6ef372u,0xa54ff53au,0x510e527fu,0x9b05688cu,0x1f83d9abu,0x5be0cd19u};
    unsigned i; for (i = 0; i < 8; i++) s->h[i] = iv[i];
    for (i = 0; i < 16; i++) s->w[i] = 0;
    s->len = 0;
}
static void add1(lms_sha *s, uint32_t b) {
    s->w[(s->len >> 2) & 15] |= (b & 0xffu) << (24 - 8 * (unsigned)(s->len & 3));
    if ((++s->len & 63) == 0) block(s);
}
void lms_sha_add(lms_sha *s, const lms_byte *p, uint32_t n) { while (n--) add1(s, *p++); }
void lms_sha_end(lms_sha *s, lms_byte out[32]) {
    uint32_t n = s->len; unsigned i;
    add1(s, 0x80); while ((s->len & 63) != 56) add1(s, 0);
    s->w[14] = n >> 29; s->w[15] = n << 3; block(s);
    for (i = 0; i < 32; i++) out[i] = (lms_byte)((s->h[i >> 2] >> (24 - 8 * (i & 3))) & 0xffu);
}

/* ---- LM-OTS and LMS */
static uint32_t be32(const lms_byte *p) { return ((uint32_t)(p[0] & 0xffu) << 24) | ((uint32_t)(p[1] & 0xffu) << 16) | ((uint32_t)(p[2] & 0xffu) << 8) | (p[3] & 0xffu); }
static void add32(lms_sha *s, uint32_t v) { add1(s, v >> 24); add1(s, v >> 16); add1(s, v >> 8); add1(s, v); }
static void add16(lms_sha *s, uint32_t v) { add1(s, v >> 8); add1(s, v); }
static void start(lms_sha *s, const lms_byte *I, uint32_t q) { lms_sha_init(s); lms_sha_add(s, I, 16); add32(s, q); }

/* Types: LMS 5 to 9 are heights 5, 10, 15, 20, 25; LM-OTS 1 to 4 are Winternitz widths 1, 2, 4, 8 with p chains and checksum shift ls. */
static unsigned height(uint32_t t) { return t >= 5 && t <= 9 ? (unsigned)(t - 4) * 5 : 0; }
static const uint16_t P[5] = {0, 265, 133, 67, 34};
static const lms_byte LS[5] = {0, 7, 6, 4, 0};

/* One LMS signature. key: lms type, ots type, I, root (56 bytes). Returns its length if it is right, else 0. */
static uint32_t lms_one(const lms_byte *key, const lms_byte *sig, uint32_t left, const lms_part *msg, unsigned parts) {
    const uint32_t lt = be32(key), ot = be32(key + 4); const lms_byte *I = key + 8, *root = key + 24, *y, *path;
    const unsigned h = height(lt); unsigned w, i, j, p, r; uint32_t need, q, node, sum = 0; lms_sha s, kc; lms_byte Q[34], t[32];
    if (h == 0 || ot < 1 || ot > 4) return 0;
    w = 1u << (ot - 1); p = P[ot]; need = 4 + 4 + 32 + 32 * (uint32_t)p + 4 + 32 * (uint32_t)h;
    if (left < need) return 0;
    q = be32(sig); y = sig + 40; path = y + 32 * (uint32_t)p + 4;
    if ((q >> h) != 0 || be32(sig + 4) != ot || be32(path - 4) != lt) return 0;
    start(&s, I, q); add16(&s, 0x8181); lms_sha_add(&s, sig + 8, 32);                       /* D_MESG, C, message */
    for (i = 0; i < parts; i++) lms_sha_add(&s, msg[i].p, msg[i].n);
    lms_sha_end(&s, Q);
    for (i = 0; i < 32; i++) for (j = 0; j < 8; j += w) sum += ((1u << w) - 1) - ((Q[i] >> j) & ((1u << w) - 1));
    sum <<= LS[ot]; Q[32] = (lms_byte)((sum >> 8) & 0xffu); Q[33] = (lms_byte)(sum & 0xffu);
    start(&kc, I, q); add16(&kc, 0x8080);                                                   /* D_PBLK */
    for (i = 0; i < p; i++, y += 32) {
        const unsigned a = (Q[(i * w) >> 3] >> (8 - w - ((i * w) & 7))) & ((1u << w) - 1);
        for (j = 0; j < 32; j++) t[j] = y[j];
        for (j = a; j < (1u << w) - 1; j++) { start(&s, I, q); add16(&s, i); add1(&s, j); lms_sha_add(&s, t, 32); lms_sha_end(&s, t); }
        lms_sha_add(&kc, t, 32);
    }
    lms_sha_end(&kc, t);
    node = ((uint32_t)1 << h) + q;
    start(&s, I, node); add16(&s, 0x8282); lms_sha_add(&s, t, 32); lms_sha_end(&s, t);      /* D_LEAF */
    for (i = 0; i < h; i++, path += 32) {
        start(&s, I, node >> 1); add16(&s, 0x8383);                                         /* D_INTR */
        if (node & 1) { lms_sha_add(&s, path, 32); lms_sha_add(&s, t, 32); } else { lms_sha_add(&s, t, 32); lms_sha_add(&s, path, 32); }
        lms_sha_end(&s, t); node >>= 1;
    }
    for (i = 0, r = 0; i < 32; i++) r |= (t[i] ^ root[i]) & 0xffu;
    return r == 0 ? need : 0;
}

int lms_hss_verify(const lms_byte pub[LMS_PUB_LEN], const lms_byte *sig, uint32_t n, const lms_part *msg, unsigned parts) {
    const uint32_t levels = be32(pub); const lms_byte *key = pub + 4; uint32_t i, k;
    if (levels < 1 || levels > 8 || n < 4 || be32(sig) != levels - 1) return 0;
    sig += 4; n -= 4;
    for (i = 1; i < levels; i++) {                          /* each level signs the next level's public key, which follows the signature */
        uint32_t lt, ot; lms_part next;
        if (n < 8) return 0;
        ot = be32(sig + 4); if (ot < 1 || ot > 4) return 0;
        k = 40 + 32 * (uint32_t)P[ot]; if (n < k + 4) return 0;
        lt = be32(sig + k); if (height(lt) == 0) return 0;
        k += 4 + 32 * (uint32_t)height(lt); if (n < k + 56) return 0;
        next.p = sig + k; next.n = 56;
        if (lms_one(key, sig, n, &next, 1) != k) return 0;
        key = sig + k; sig += k + 56; n -= k + 56;
    }
    k = lms_one(key, sig, n, msg, parts);
    return k != 0 && k == n;
}
