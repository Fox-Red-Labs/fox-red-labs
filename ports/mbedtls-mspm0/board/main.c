/* Mbed TLS 3.6.8 on the LP-MSPM0L2228: a serial command loop. One line in, the library's own output and one result line out.
   I                  info: version, heap and stack sizes
   T <name>           run the library's self-test: sha256 aes gcm ccm mpi ecp drbg entropy      -> R <name> rc=.. ticks=.. heap_peak=.. heap_left=.. stack_free=..
   K <name>           known-answer or round-trip check: hmac hkdf x25519 ecdsa ecdh rng trng    -> R <name> rc=.. ...
   B <name> <iters>   timing, ticks of the 32 MHz clock per call: sha256 gcm ecdsa_sign ecdsa_verify -> B <name> iters=.. ticks_total=.. ticks_each=..
   M                  millisecond counter and the 64-bit tick count (for the clock fit)
   C <ms>             wait <ms> of the board's clock, then answer
   X                  reset */
#define MBEDTLS_ALLOW_PRIVATE_ACCESS
#include <stdint.h>
#include <string.h>
#include "board.h"
#include "ti_msp_dl_config.h"
#include "mbedtls/build_info.h"
#include "mbedtls/version.h"
#include "mbedtls/platform.h"
#include "mbedtls/memory_buffer_alloc.h"
#include "mbedtls/sha256.h"
#include "mbedtls/aes.h"
#include "mbedtls/gcm.h"
#include "mbedtls/ccm.h"
#include "mbedtls/bignum.h"
#include "mbedtls/ecp.h"
#include "mbedtls/ecdh.h"
#include "mbedtls/ecdsa.h"
#include "mbedtls/md.h"
#include "mbedtls/hkdf.h"
#include "mbedtls/entropy.h"
#include "mbedtls/ctr_drbg.h"

#ifndef FRL_HEAP
#define FRL_HEAP 12288
#endif
static unsigned char gHeap[FRL_HEAP] __attribute__((aligned(8)));
extern volatile uint32_t gTrngWords, gTrngFail;

static void puts_(const char *s) { while (*s) board_putc((uint8_t) *s++); }
static void putu(uint32_t v) { char b[12]; int n = 0; do { b[n++] = (char) ('0' + v % 10); v /= 10; } while (v); while (n) board_putc((uint8_t) b[--n]); }
static void putu64(uint64_t v) { char b[21]; int n = 0; do { b[n++] = (char) ('0' + (int) (v % 10)); v /= 10; } while (v); while (n) board_putc((uint8_t) b[--n]); }
static void putk(const char *k, uint32_t v) { board_putc(' '); puts_(k); board_putc('='); putu(v); }
static void puthex(const unsigned char *p, size_t n) { for (size_t i = 0; i < n; i++) { board_putc((uint8_t) "0123456789abcdef"[p[i] >> 4]); board_putc((uint8_t) "0123456789abcdef"[p[i] & 15]); } }
static int next_num(const char **p)
{
    while (**p == ' ') (*p)++;
    int v = 0, ok = 0;
    while (**p >= '0' && **p <= '9') { v = v * 10 + (**p - '0'); (*p)++; ok = 1; }
    return ok ? v : -1;
}

/* ---- random source: CTR_DRBG seeded from the TRNG ---- */
static mbedtls_entropy_context gEnt;
static mbedtls_ctr_drbg_context gDrbg;
static int rng_start(void)
{
    mbedtls_entropy_init(&gEnt); mbedtls_ctr_drbg_init(&gDrbg);
    return mbedtls_ctr_drbg_seed(&gDrbg, mbedtls_entropy_func, &gEnt, (const unsigned char *) "frl-mbedtls-mspm0", 17);
}
static void rng_stop(void) { mbedtls_ctr_drbg_free(&gDrbg); mbedtls_entropy_free(&gEnt); }

static int hexcmp(const unsigned char *got, const char *want, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        unsigned hi = (unsigned) (want[2 * i] <= '9' ? want[2 * i] - '0' : want[2 * i] - 'a' + 10);
        unsigned lo = (unsigned) (want[2 * i + 1] <= '9' ? want[2 * i + 1] - '0' : want[2 * i + 1] - 'a' + 10);
        if (got[i] != (hi << 4 | lo)) return 1;
    }
    return 0;
}
static void unhex(unsigned char *out, const char *h, size_t n) { for (size_t i = 0; i < n; i++) { unsigned hi = (unsigned) (h[2 * i] <= '9' ? h[2 * i] - '0' : h[2 * i] - 'a' + 10); unsigned lo = (unsigned) (h[2 * i + 1] <= '9' ? h[2 * i + 1] - '0' : h[2 * i + 1] - 'a' + 10); out[i] = (unsigned char) (hi << 4 | lo); } }

/* ---- the library's own self-tests ---- */
typedef int (*selftest_fn)(int);
static const struct { const char *name; selftest_fn fn; } gSelf[] = {
    { "sha256", mbedtls_sha256_self_test }, { "aes", mbedtls_aes_self_test }, { "gcm", mbedtls_gcm_self_test }, { "ccm", mbedtls_ccm_self_test },
    { "mpi", mbedtls_mpi_self_test }, { "ecp", mbedtls_ecp_self_test }, { "drbg", mbedtls_ctr_drbg_self_test }, { "entropy", mbedtls_entropy_self_test },
};

/* ---- checks of ours (the library has no self-test for these) ---- */
static int k_hmac(void)   /* RFC 4231 test case 1 */
{
    unsigned char key[20], out[32]; memset(key, 0x0b, 20);
    int rc = mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), key, 20, (const unsigned char *) "Hi There", 8, out);
    if (rc) return rc;
    return hexcmp(out, "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7", 32) ? -1 : 0;
}
static int k_hkdf(void)   /* RFC 5869 test case 1 */
{
    unsigned char ikm[22], salt[13], info[10], okm[42];
    memset(ikm, 0x0b, 22); for (int i = 0; i < 13; i++) salt[i] = (unsigned char) i; for (int i = 0; i < 10; i++) info[i] = (unsigned char) (0xf0 + i);
    int rc = mbedtls_hkdf(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), salt, 13, ikm, 22, info, 10, okm, 42);
    if (rc) return rc;
    return hexcmp(okm, "3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf34007208d5b887185865", 42) ? -1 : 0;
}
static int k_x25519(void) /* RFC 7748 section 6.1 */
{
    mbedtls_ecp_group grp; mbedtls_ecp_point Q, P; mbedtls_mpi da, db; unsigned char a[32], b[32], pa[32], pb[32], out[32]; int rc;
    mbedtls_ecp_group_init(&grp); mbedtls_ecp_point_init(&Q); mbedtls_ecp_point_init(&P); mbedtls_mpi_init(&da); mbedtls_mpi_init(&db);
    unhex(a, "77076d0a7318a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a", 32);
    unhex(b, "5dab087e624a8a4b79e17f8b83800ee66f3bb1292618b6fd1c2f8b27ff88e0eb", 32);
    a[0] &= 248; a[31] &= 127; a[31] |= 64; b[0] &= 248; b[31] &= 127; b[31] |= 64;   /* RFC 7748 decodeScalar25519 */
    if ((rc = mbedtls_ecp_group_load(&grp, MBEDTLS_ECP_DP_CURVE25519))) goto done;
    if ((rc = mbedtls_mpi_read_binary_le(&da, a, 32)) || (rc = mbedtls_mpi_read_binary_le(&db, b, 32))) goto done;
    if ((rc = mbedtls_ecp_mul(&grp, &Q, &da, &grp.G, mbedtls_ctr_drbg_random, &gDrbg))) goto done;
    mbedtls_mpi_write_binary_le(&Q.X, pa, 32);
    if (hexcmp(pa, "8520f0098930a754748b7ddcb43ef75a0dbf3a0d26381af4eba4a98eaa9b4e6a", 32)) { rc = -2; goto done; }
    if ((rc = mbedtls_ecp_mul(&grp, &Q, &db, &grp.G, mbedtls_ctr_drbg_random, &gDrbg))) goto done;
    mbedtls_mpi_write_binary_le(&Q.X, pb, 32);
    if (hexcmp(pb, "de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f", 32)) { rc = -3; goto done; }
    mbedtls_mpi_read_binary_le(&P.X, pb, 32); mbedtls_mpi_lset(&P.Z, 1);       /* Alice's secret with Bob's public value */
    if ((rc = mbedtls_ecp_mul(&grp, &Q, &da, &P, mbedtls_ctr_drbg_random, &gDrbg))) goto done;
    mbedtls_mpi_write_binary_le(&Q.X, out, 32);
    if (hexcmp(out, "4a5d9d5ba4ce2de1728e3bf480350f25e07e21c947d19e3376f09b3c1e161742", 32)) { rc = -4; goto done; }
    mbedtls_mpi_read_binary_le(&P.X, pa, 32); mbedtls_mpi_lset(&P.Z, 1);       /* and the other way round */
    if ((rc = mbedtls_ecp_mul(&grp, &Q, &db, &P, mbedtls_ctr_drbg_random, &gDrbg))) goto done;
    mbedtls_mpi_write_binary_le(&Q.X, out, 32);
    if (hexcmp(out, "4a5d9d5ba4ce2de1728e3bf480350f25e07e21c947d19e3376f09b3c1e161742", 32)) { rc = -5; goto done; }
done:
    mbedtls_ecp_group_free(&grp); mbedtls_ecp_point_free(&Q); mbedtls_ecp_point_free(&P); mbedtls_mpi_free(&da); mbedtls_mpi_free(&db);
    return rc;
}
static int k_ecdh(void)   /* P-256, two fresh key pairs, both shared secrets equal */
{
    mbedtls_ecp_group grp; mbedtls_mpi da, db, za, zb; mbedtls_ecp_point Qa, Qb; int rc;
    mbedtls_ecp_group_init(&grp); mbedtls_mpi_init(&da); mbedtls_mpi_init(&db); mbedtls_mpi_init(&za); mbedtls_mpi_init(&zb);
    mbedtls_ecp_point_init(&Qa); mbedtls_ecp_point_init(&Qb);
    if ((rc = mbedtls_ecp_group_load(&grp, MBEDTLS_ECP_DP_SECP256R1))) goto done;
    if ((rc = mbedtls_ecdh_gen_public(&grp, &da, &Qa, mbedtls_ctr_drbg_random, &gDrbg))) goto done;
    if ((rc = mbedtls_ecdh_gen_public(&grp, &db, &Qb, mbedtls_ctr_drbg_random, &gDrbg))) goto done;
    if ((rc = mbedtls_ecdh_compute_shared(&grp, &za, &Qb, &da, mbedtls_ctr_drbg_random, &gDrbg))) goto done;
    if ((rc = mbedtls_ecdh_compute_shared(&grp, &zb, &Qa, &db, mbedtls_ctr_drbg_random, &gDrbg))) goto done;
    rc = mbedtls_mpi_cmp_mpi(&za, &zb) ? -1 : 0;
    if (!rc && mbedtls_mpi_cmp_int(&za, 0) == 0) rc = -2;
done:
    mbedtls_ecp_group_free(&grp); mbedtls_mpi_free(&da); mbedtls_mpi_free(&db); mbedtls_mpi_free(&za); mbedtls_mpi_free(&zb);
    mbedtls_ecp_point_free(&Qa); mbedtls_ecp_point_free(&Qb);
    return rc;
}

static mbedtls_ecdsa_context gKey;
static unsigned char gHash[32], gSig[MBEDTLS_ECDSA_MAX_LEN];
static size_t gSigLen;
static int ecdsa_prepare(void)
{
    int rc;
    mbedtls_ecdsa_init(&gKey);
    if ((rc = mbedtls_ecdsa_genkey(&gKey, MBEDTLS_ECP_DP_SECP256R1, mbedtls_ctr_drbg_random, &gDrbg))) return rc;
    return mbedtls_sha256((const unsigned char *) "Fox Red Labs: Mbed TLS on a Cortex-M0+", 38, gHash, 0);
}
static int k_ecdsa(void)  /* sign, print key and signature for the Mac to verify, verify here, a flipped bit must fail */
{
    int rc = ecdsa_prepare(); if (rc) return rc;
    if ((rc = mbedtls_ecdsa_write_signature(&gKey, MBEDTLS_MD_SHA256, gHash, 32, gSig, sizeof gSig, &gSigLen, mbedtls_ctr_drbg_random, &gDrbg))) return rc;
    unsigned char pub[65]; size_t pl;
    mbedtls_ecp_point_write_binary(&gKey.grp, &gKey.Q, MBEDTLS_ECP_PF_UNCOMPRESSED, &pl, pub, sizeof pub);
    puts_("E ecdsa pub="); puthex(pub, pl); puts_(" hash="); puthex(gHash, 32); puts_(" sig="); puthex(gSig, gSigLen); puts_("\r\n");
    if ((rc = mbedtls_ecdsa_read_signature(&gKey, gHash, 32, gSig, gSigLen))) return rc;
    gHash[0] ^= 1;
    rc = mbedtls_ecdsa_read_signature(&gKey, gHash, 32, gSig, gSigLen);
    gHash[0] ^= 1;
    mbedtls_ecdsa_free(&gKey);
    return rc == MBEDTLS_ERR_ECP_VERIFY_FAILED ? 0 : -7;
}
static int k_rng(void)    /* the DRBG seeded from the TRNG: two draws differ, and the entropy source reports no failure */
{
    unsigned char a[32], b[32]; int rc;
    if ((rc = mbedtls_ctr_drbg_random(&gDrbg, a, 32)) || (rc = mbedtls_ctr_drbg_random(&gDrbg, b, 32))) return rc;
    if (!memcmp(a, b, 32)) return -1;
    return gTrngFail ? -2 : 0;
}
/* Raw TRNG words: how long a capture takes, and a plain look at the bits (ones count over N words, distinct values). */
static int k_trng(void)
{
    enum { N = 256 }; static uint32_t w[N]; unsigned ones = 0, dup = 0; uint64_t t0, t1; size_t ol; unsigned char b[4];
    t0 = board_ticks64();
    for (int i = 0; i < N; i++) { mbedtls_hardware_poll(0, b, 4, &ol); w[i] = (uint32_t) b[0] | (uint32_t) b[1] << 8 | (uint32_t) b[2] << 16 | (uint32_t) b[3] << 24; }
    t1 = board_ticks64();
    for (int i = 0; i < N; i++) { for (uint32_t v = w[i]; v; v &= v - 1) ones++; for (int j = 0; j < i; j++) if (w[j] == w[i]) { dup++; break; } }
    puts_("E trng"); putk("words", N); putk("ones", ones); putk("of_bits", N * 32); putk("duplicates", dup); putk("ticks_per_word", (uint32_t) ((t1 - t0) / N)); putk("fail", gTrngFail); puts_("\r\n");
    /* 256 words * 32 bits = 8192 bits; ones should be near 4096 (a fair coin: standard deviation 45) */
    return (ones < 3800 || ones > 4400 || dup || gTrngFail) ? -1 : 0;
}

static uint32_t heap_peak(void) { size_t m, c; mbedtls_memory_buffer_alloc_max_get(&m, &c); return (uint32_t) m; }
static uint32_t heap_cur(void) { size_t m, c; mbedtls_memory_buffer_alloc_cur_get(&m, &c); return (uint32_t) m; }

static void report(const char *tag, const char *name, int rc, uint64_t ticks)
{
        puts_("R "); puts_(name); puts_(" "); puts_(tag);
    puts_(" rc="); if (rc < 0) { board_putc('-'); putu((uint32_t) -rc); } else putu((uint32_t) rc);
    puts_(" ticks="); putu64(ticks);
    putk("heap_peak", heap_peak()); putk("heap_left", heap_cur());
    putk("stack_free", board_stack_free()); putk("trng_words", gTrngWords);
    puts_("\r\n");
}

static void cmd_test(char kind, const char *p)
{
    while (*p == ' ') p++;
    mbedtls_memory_buffer_alloc_init(gHeap, sizeof gHeap);
    board_stack_paint();
    int rc = -100; uint64_t t0 = board_ticks64(), t1;
    if (kind == 'T') {
        for (unsigned i = 0; i < sizeof gSelf / sizeof gSelf[0]; i++) if (!strcmp(p, gSelf[i].name)) { t0 = board_ticks64(); rc = gSelf[i].fn(1); }
        t1 = board_ticks64();
        report("self", p, rc, t1 - t0);
    } else {
        int need_rng = strcmp(p, "hmac") && strcmp(p, "hkdf");
        if (need_rng && (rc = rng_start())) { t1 = board_ticks64(); report("seed", p, rc, t1 - t0); mbedtls_memory_buffer_alloc_free(); return; }
        t0 = board_ticks64();
        if (!strcmp(p, "hmac")) rc = k_hmac(); else if (!strcmp(p, "hkdf")) rc = k_hkdf(); else if (!strcmp(p, "x25519")) rc = k_x25519();
        else if (!strcmp(p, "ecdsa")) rc = k_ecdsa(); else if (!strcmp(p, "ecdh")) rc = k_ecdh(); else if (!strcmp(p, "rng")) rc = k_rng(); else if (!strcmp(p, "trng")) rc = k_trng();
        t1 = board_ticks64();
        if (need_rng) rng_stop();
        report("check", p, rc, t1 - t0);
    }
    mbedtls_memory_buffer_alloc_free();
}

static int streq(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }

static void cmd_bench(const char *p)
{
    while (*p == ' ') p++;
    const char *e = p; while (*e && *e != ' ') e++;
    char name[16]; size_t nl = (size_t) (e - p); if (nl >= sizeof name) nl = sizeof name - 1; memcpy(name, p, nl); name[nl] = 0;
    p = e; int iters = next_num(&p); if (iters < 1) iters = 1;
    int mode = streq(name, "sha256") ? 1 : streq(name, "gcm") ? 2 : streq(name, "ecdsa_sign") ? 3 : streq(name, "ecdsa_verify") ? 4 : streq(name, "ecdh") ? 5 : 0;
    static unsigned char buf[1024], out[1040], tag[16]; unsigned char key[16], iv[12], aad[16];
    memset(buf, 0x5a, sizeof buf); memset(key, 0x11, 16); memset(iv, 0x22, 12); memset(aad, 0x33, 16);
    mbedtls_memory_buffer_alloc_init(gHeap, sizeof gHeap); board_stack_paint();
    int rc = 0; uint64_t t0 = 0, t1 = 0;
    if (mode == 1) {
        t0 = board_ticks64(); for (int i = 0; i < iters && !rc; i++) rc = mbedtls_sha256(buf, 1024, out, 0); t1 = board_ticks64();
    } else if (mode == 2) {
        mbedtls_gcm_context g; mbedtls_gcm_init(&g); rc = mbedtls_gcm_setkey(&g, MBEDTLS_CIPHER_ID_AES, key, 128);
        t0 = board_ticks64(); for (int i = 0; i < iters && !rc; i++) rc = mbedtls_gcm_crypt_and_tag(&g, MBEDTLS_GCM_ENCRYPT, 1024, iv, 12, aad, 16, buf, out, 16, tag); t1 = board_ticks64();
        mbedtls_gcm_free(&g);
    } else if (mode == 5) {      /* one side of an ECDHE exchange on P-256: make a key pair, then the shared secret with a fixed peer key */
        mbedtls_ecp_group grp; mbedtls_mpi d, z; mbedtls_ecp_point Q, Qp; mbedtls_ecp_group_init(&grp); mbedtls_mpi_init(&d); mbedtls_mpi_init(&z); mbedtls_ecp_point_init(&Q); mbedtls_ecp_point_init(&Qp);
        if ((rc = rng_start()) == 0 && (rc = mbedtls_ecp_group_load(&grp, MBEDTLS_ECP_DP_SECP256R1)) == 0 && (rc = mbedtls_ecp_copy(&Qp, &grp.G)) == 0) {
            t0 = board_ticks64();
            for (int i = 0; i < iters && !rc; i++) { rc = mbedtls_ecdh_gen_public(&grp, &d, &Q, mbedtls_ctr_drbg_random, &gDrbg); if (!rc) rc = mbedtls_ecdh_compute_shared(&grp, &z, &Qp, &d, mbedtls_ctr_drbg_random, &gDrbg); }
            t1 = board_ticks64();
        }
        mbedtls_ecp_group_free(&grp); mbedtls_mpi_free(&d); mbedtls_mpi_free(&z); mbedtls_ecp_point_free(&Q); mbedtls_ecp_point_free(&Qp); rng_stop();
    } else if (mode == 3 || mode == 4) {
        if ((rc = rng_start()) == 0 && (rc = ecdsa_prepare()) == 0) {
            rc = mbedtls_ecdsa_write_signature(&gKey, MBEDTLS_MD_SHA256, gHash, 32, gSig, sizeof gSig, &gSigLen, mbedtls_ctr_drbg_random, &gDrbg);
            if (mode == 3) { t0 = board_ticks64(); for (int i = 0; i < iters && !rc; i++) rc = mbedtls_ecdsa_write_signature(&gKey, MBEDTLS_MD_SHA256, gHash, 32, gSig, sizeof gSig, &gSigLen, mbedtls_ctr_drbg_random, &gDrbg); t1 = board_ticks64(); }
            else { t0 = board_ticks64(); for (int i = 0; i < iters && !rc; i++) rc = mbedtls_ecdsa_read_signature(&gKey, gHash, 32, gSig, gSigLen); t1 = board_ticks64(); }
            mbedtls_ecdsa_free(&gKey);
        }
        rng_stop();
    } else rc = -100;
    puts_("B "); puts_(name); putk("iters", (uint32_t) iters); puts_(" rc="); if (rc < 0) { board_putc('-'); putu((uint32_t) -rc); } else putu((uint32_t) rc);
    puts_(" ticks_total="); putu64(t1 - t0); puts_(" ticks_each="); putu64((t1 - t0) / (uint64_t) iters);
    putk("heap_peak", heap_peak()); putk("stack_free", board_stack_free()); puts_("\r\n");
    mbedtls_memory_buffer_alloc_free();
}

int main(void)
{
    char line[64]; int n = 0;
    board_init();
    board_stack_paint();
    puts_("READY mbedtls "); puts_(MBEDTLS_VERSION_STRING); putk("ms", board_millis()); puts_("\r\n");
    for (;;) {
        int c = board_getc();
        if (c < 0) continue;
        if (c == '\r' || c == '\n') {
            line[n] = 0; n = 0;
            if (!line[0]) continue;
            if (line[0] == 'I') {
                puts_("I mbedtls "); puts_(MBEDTLS_VERSION_STRING); putk("heap", sizeof gHeap); putk("stack_free", board_stack_free()); putk("ram_top", 0x20208000u); puts_("\r\n");
            } else if (line[0] == 'T' || line[0] == 'K') {
                cmd_test(line[0], line + 1);
            } else if (line[0] == 'B') {
                cmd_bench(line + 1);
            } else if (line[0] == 'M') {
                puts_("M ms="); putu(board_millis()); puts_(" ticks="); putu64(board_ticks64()); puts_("\r\n");
            } else if (line[0] == 'C') {
                const char *p = line + 1; int ms = next_num(&p);
                uint32_t t0 = board_ticks(); uint32_t want = (uint32_t) ms * 32000u;
                while (board_ticks() - t0 < want) { }
                puts_("C"); putk("ms", (uint32_t) ms); putk("ticks", board_ticks() - t0); puts_("\r\n");
            } else if (line[0] == 'X') {
                board_reset();
            } else puts_("E unknown\r\n");
        } else if (n < (int) sizeof line - 1) line[n++] = (char) c;
    }
}
