/* Crypto self-test for the STM32 HAL layer on the LP-MSPM33C321A: HAL_CRYP (AES ECB, CBC, CTR, GCM) on the chip's AES engine, HAL_RNG on its TRNG, HAL_HASH in software.
   Every row compares with a published vector (FIPS-197, NIST SP 800-38A, the GCM specification's test cases 2 and 4, FIPS 180-4, RFC 4231).
   Rows are "K<n> <row> PASS|FAIL <detail>", written to the UART and to the RAM buffer fr_log that run_mspm33.sh reads over the probe. No wires, no header pins. */
#include <stdio.h>
#include "ti_msp_dl_config.h"

char fr_log[6144]; volatile uint32_t fr_log_n; volatile uint32_t fr_done;
static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static void out(const char *s) {
  uint32_t n = (uint32_t)strlen(s);
  for (uint32_t i = 0; i < n && fr_log_n < sizeof fr_log - 1; i++) fr_log[fr_log_n++] = s[i];
  HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)n, 1000);
}
static char line[256];
#define REPORT(n, row, ok, ...) do { int l = snprintf(line, sizeof line, "K%d %s %s ", n, row, (ok) ? "PASS" : "FAIL"); \
  l += snprintf(line + l, sizeof line - l, __VA_ARGS__); snprintf(line + l, sizeof line - l, "\r\n"); out(line); } while (0)
static int hx(const char *s, uint8_t *b) { int n = 0; for (; s[0] && s[1]; s += 2) { unsigned v; sscanf(s, "%2x", &v); b[n++] = (uint8_t)v; } return n; }
static uint8_t key[32], iv[16], pt[64], ct[64], exp_ct[64], aad[32], exp_tag[16], tag[16];
#define NIST_PT "6bc1bee22e409f96e93d7e117393172aae2d8a571e03ac9c9eb76fac45af8e5130c81c46a35ce411e5fbc1191a0a52eff69f2445df4f9b17ad2b417be66c3710"
static int vec_run(uint32_t mode, int dec, const char *k, const char *ivs, const char *in, const char *want) {
  int kl = hx(k, key); if (ivs) hx(ivs, iv); int n = hx(in, pt); hx(want, exp_ct);
  int r = fr_aes(mode, dec, key, (unsigned)kl, ivs ? iv : 0, pt, ct, (uint32_t)n, 0, 0, 0);
  return r == 0 && !memcmp(ct, exp_ct, (size_t)n);
}

/* the interrupt side of K21: a 10 ms timer interrupt that runs its own HMAC under another key and compares it with the value computed before the interrupts started */
static HASH_HandleTypeDef *hmac_h; static uint8_t *hmac_msg, *hmac_out; static volatile uint32_t hmac_n, hmac_bad; static uint8_t hmac_want[32]; 
static TIM_HandleTypeDef htim_h = { .Instance = TIM6, .Init = { 31999, 0, 9, 0, 0, 0 } };      /* 10 ms: an HMAC of 600 bytes takes a few ms in software, so a 1 ms timer would starve the main line */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *t) {
  if (t != &htim_h || !hmac_h) return;
  uint8_t d[32]; HAL_StatusTypeDef x = HAL_HMACEx_SHA256_Start(hmac_h, hmac_msg, 600, d, 100);
  if (x != HAL_OK || memcmp(d, hmac_want, 32)) hmac_bad++;                                 /* the reference is the value computed in the main line before the interrupt ran */
  memcpy(hmac_out, d, 32); hmac_n++;
}
static uint32_t cyc(void) { return DWT->CYCCNT; }
static const uint8_t k128[16] = { 0x2b,0x7e,0x15,0x16,0x28,0xae,0xd2,0xa6,0xab,0xf7,0x15,0x88,0x09,0xcf,0x4f,0x3c };

int main(void) {
  SYSCFG_DL_init(); HAL_Init(); HAL_UART_Init(&huart);
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk; DWT->CYCCNT = 0; DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
  snprintf(line, sizeof line, "\r\nBOOT stm32-hal-crypto-on-mspm33 SystemCoreClock=%u\r\n", (unsigned)SystemCoreClock); out(line);

  /* K1 to K6 the engine through fr_aes with the published vectors, encrypt and decrypt */
  int ok = vec_run(CRYP_AES_ECB, 0, "000102030405060708090a0b0c0d0e0f", 0, "00112233445566778899aabbccddeeff", "69c4e0d86a7b0430d8cdb78070b4c55a")
        && vec_run(CRYP_AES_ECB, 1, "000102030405060708090a0b0c0d0e0f", 0, "69c4e0d86a7b0430d8cdb78070b4c55a", "00112233445566778899aabbccddeeff");
  REPORT(1, "aes128.ecb_fips197_c1", ok, "encrypt and decrypt of the FIPS-197 C.1 block");
  ok = vec_run(CRYP_AES_ECB, 0, "000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f", 0, "00112233445566778899aabbccddeeff", "8ea2b7ca516745bfeafc49904b496089")
    && vec_run(CRYP_AES_ECB, 1, "000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f", 0, "8ea2b7ca516745bfeafc49904b496089", "00112233445566778899aabbccddeeff");
  REPORT(2, "aes256.ecb_fips197_c3", ok, "encrypt and decrypt of the FIPS-197 C.3 block");
  const char *c_ecb = "3ad77bb40d7a3660a89ecaf32466ef97f5d3d58503b9699de785895a96fdbaaf43b1cd7f598ece23881b00e3ed0306887b0c785e27e8ad3f8223207104725dd4";
  ok = vec_run(CRYP_AES_ECB, 0, "2b7e151628aed2a6abf7158809cf4f3c", 0, NIST_PT, c_ecb) && vec_run(CRYP_AES_ECB, 1, "2b7e151628aed2a6abf7158809cf4f3c", 0, c_ecb, NIST_PT);
  REPORT(3, "aes128.ecb_sp800_38a_f1_1", ok, "4 blocks, encrypt and decrypt");
  const char *c_cbc = "7649abac8119b246cee98e9b12e9197d5086cb9b507219ee95db113a917678b273bed6b8e3c1743b7116e69e222295163ff1caa1681fac09120eca307586e1a7";
  ok = vec_run(CRYP_AES_CBC, 0, "2b7e151628aed2a6abf7158809cf4f3c", "000102030405060708090a0b0c0d0e0f", NIST_PT, c_cbc) && vec_run(CRYP_AES_CBC, 1, "2b7e151628aed2a6abf7158809cf4f3c", "000102030405060708090a0b0c0d0e0f", c_cbc, NIST_PT);
  REPORT(4, "aes128.cbc_sp800_38a_f2_1", ok, "4 blocks, encrypt and decrypt");
  const char *c_ctr = "874d6191b620e3261bef6864990db6ce9806f66b7970fdff8617187bb9fffdff5ae4df3edbd5d35e5b4f09020db03eab1e031dda2fbe03d1792170a0f3009cee";
  int ctr_enc = vec_run(CRYP_AES_CTR, 0, "2b7e151628aed2a6abf7158809cf4f3c", "f0f1f2f3f4f5f6f7f8f9fafbfcfdfeff", NIST_PT, c_ctr);
  uint8_t ct1[64]; memcpy(ct1, ct, 64);
  ok = ctr_enc && vec_run(CRYP_AES_CTR, 1, "2b7e151628aed2a6abf7158809cf4f3c", "f0f1f2f3f4f5f6f7f8f9fafbfcfdfeff", c_ctr, NIST_PT);
  REPORT(5, "aes128.ctr_sp800_38a_f5_1", ok, "4 blocks (the counter carries from ff into the next byte at block 2), encrypt %s", ctr_enc ? "equal" : "differs");
  const char *c_cbc256 = "f58c4c04d6e5f1ba779eabfb5f7bfbd69cfc4e967edb808d679f777bc6702c7d39f23369a9d9bacfa530e26304231461b2eb05e2c39be9fcda6c19078c6a9d1b";
  ok = vec_run(CRYP_AES_CBC, 0, "603deb1015ca71be2b73aef0857d77811f352c073b6108d72d9810a30914dff4", "000102030405060708090a0b0c0d0e0f", NIST_PT, c_cbc256);
  REPORT(6, "aes256.cbc_sp800_38a_f2_5", ok, "4 blocks, encrypt");

  /* K7, K8 GCM: the specification's test case 4 (60 bytes of data, 20 of header) and test case 2 (16 zero bytes, no header) */
  int kl = hx("feffe9928665731c6d6a8f9467308308", key); hx("cafebabefacedbaddecaf88800000001", iv);
  int n = hx("d9313225f88406e5a55909c5aff5269a86a7a9531534f7da2e4c303d8a318a721c3c0c95956809532fcf0e2449a6b525b16aedf5aa0de657ba637b39", pt);
  int an = hx("feedfacedeadbeeffeedfacedeadbeefabaddad2", aad);
  hx("42831ec2217774244b7221b784d0d49ce3aa212f2c02a4e035c17e2329aca12e21d514b25466931c7d8f6a5aac84aa051ba30b396a0aac973d58e091", exp_ct); hx("5bc94fbc3221a5db94fae95ae7121a47", exp_tag);
  uint32_t t0 = cyc(); int r = fr_aes(CRYP_AES_GCM_GMAC, 0, key, (unsigned)kl, iv, pt, ct, (uint32_t)n, aad, (uint32_t)an, tag); uint32_t gc = cyc() - t0;
  ok = r == 0 && !memcmp(ct, exp_ct, (size_t)n) && !memcmp(tag, exp_tag, 16);
  uint8_t back[64], tag2[16]; int r2 = fr_aes(CRYP_AES_GCM_GMAC, 1, key, (unsigned)kl, iv, ct, back, (uint32_t)n, aad, (uint32_t)an, tag2);
  int ok_dec = r2 == 0 && !memcmp(back, pt, (size_t)n) && !memcmp(tag2, exp_tag, 16);
  REPORT(7, "aes128.gcm_case4", ok && ok_dec, "60 bytes and 20 bytes of header: ciphertext %s, tag %s (status %d), decrypt gives the plaintext and the same tag: %s; %u cycles", !memcmp(ct, exp_ct, (size_t)n) ? "equal" : "differs", !memcmp(tag, exp_tag, 16) ? "equal" : "differs", r, ok_dec ? "yes" : "no", (unsigned)gc);
  memset(key, 0, 16); memset(iv, 0, 16); iv[15] = 1; memset(pt, 0, 16); hx("0388dace60b6a392f328c2b971b2fe78", exp_ct); hx("ab6e47d42cec13bdf53a67b21257bddf", exp_tag);
  r = fr_aes(CRYP_AES_GCM_GMAC, 0, key, 16, iv, pt, ct, 16, 0, 0, tag);
  REPORT(8, "aes128.gcm_case2", r == 0 && !memcmp(ct, exp_ct, 16) && !memcmp(tag, exp_tag, 16), "16 zero bytes, no header: status %d ciphertext %s tag %s", r, !memcmp(ct, exp_ct, 16) ? "equal" : "differs", !memcmp(tag, exp_tag, 16) ? "equal" : "differs");

  /* K9 to K11 the same operations through ST's calls: key and IV as big-endian words, data as words (DataType 32B) and as bytes (8B) */
  {
    static const uint32_t kw[4] = { 0x2B7E1516, 0x28AED2A6, 0xABF71588, 0x09CF4F3C }, ivw[4] = { 0x00010203, 0x04050607, 0x08090A0B, 0x0C0D0E0F };
    static const uint32_t in32[4] = { 0x6BC1BEE2, 0x2E409F96, 0xE93D7E11, 0x7393172A }, want32[4] = { 0x7649ABAC, 0x8119B246, 0xCEE98E9B, 0x12E9197D };
    uint32_t o32[4] = { 0 }, back32[4] = { 0 };
    CRYP_HandleTypeDef hc = { .Instance = AES, .Init = { CRYP_DATATYPE_32B, CRYP_KEYSIZE_128B, (void *)kw, (void *)ivw, CRYP_AES_CBC, 0, 0, 0, 0, 0, 0, 0 } };
    HAL_StatusTypeDef a = HAL_CRYP_Init(&hc), b = HAL_CRYP_Encrypt(&hc, (uint32_t *)in32, 16, o32, 1000), c = HAL_CRYP_Decrypt(&hc, o32, 16, back32, 1000);
    REPORT(9, "hal_cryp.cbc_words_32b", a == HAL_OK && b == HAL_OK && c == HAL_OK && !memcmp(o32, want32, 16) && !memcmp(back32, in32, 16), "init %d encrypt %d decrypt %d, ciphertext words %08X %08X %08X %08X (want 7649ABAC 8119B246 CEE98E9B 12E9197D)", (int)a, (int)b, (int)c, (unsigned)o32[0], (unsigned)o32[1], (unsigned)o32[2], (unsigned)o32[3]);
    static const uint8_t in8[16] = { 0x6b,0xc1,0xbe,0xe2,0x2e,0x40,0x9f,0x96,0xe9,0x3d,0x7e,0x11,0x73,0x93,0x17,0x2a }, want8[16] = { 0x76,0x49,0xab,0xac,0x81,0x19,0xb2,0x46,0xce,0xe9,0x8e,0x9b,0x12,0xe9,0x19,0x7d };
    uint8_t o8[16] = { 0 }; hc.Init.DataType = CRYP_DATATYPE_8B; HAL_CRYP_Init(&hc);
    a = HAL_CRYP_Encrypt(&hc, (uint32_t *)in8, 16, (uint32_t *)o8, 1000);
    REPORT(10, "hal_cryp.cbc_bytes_8b", a == HAL_OK && !memcmp(o8, want8, 16), "status %d, bytes %s", (int)a, !memcmp(o8, want8, 16) ? "equal" : "differ");
    /* GCM, ST's way: IV words end in 0x00000002, header from Init, tag from GenerateAuthTAG */
    static const uint32_t gk[4] = { 0xFEFFE992, 0x8665731C, 0x6D6A8F94, 0x67308308 }, giv[4] = { 0xCAFEBABE, 0xFACEDBAD, 0xDECAF888, 0x00000002 };
    static const uint32_t gaad[5] = { 0xFEEDFACE, 0xDEADBEEF, 0xFEEDFACE, 0xDEADBEEF, 0xABADDAD2 };
    static const uint32_t gpt[16] = { 0xD9313225,0xF88406E5,0xA55909C5,0xAFF5269A,0x86A7A953,0x1534F7DA,0x2E4C303D,0x8A318A72,0x1C3C0C95,0x95680953,0x2FCF0E24,0x49A6B525,0xB16AEDF5,0xAA0DE657,0xBA637B39,0 };
    static const uint32_t gct[15] = { 0x42831EC2,0x21777424,0x4B7221B7,0x84D0D49C,0xE3AA212F,0x2C02A4E0,0x35C17E23,0x29ACA12E,0x21D514B2,0x5466931C,0x7D8F6A5A,0xAC84AA05,0x1BA30B39,0x6A0AAC97,0x3D58E091 };
    uint32_t gout[16] = { 0 }, gtag[4] = { 0 };
    CRYP_HandleTypeDef hg = { .Instance = AES, .Init = { CRYP_DATATYPE_32B, CRYP_KEYSIZE_128B, (void *)gk, (void *)giv, CRYP_AES_GCM_GMAC, (void *)gaad, 20, CRYP_HEADERWIDTHUNIT_BYTE, 0, CRYP_DATAWIDTHUNIT_BYTE, 0, 0 } };
    a = HAL_CRYP_Init(&hg); b = HAL_CRYP_Encrypt(&hg, (uint32_t *)gpt, 60, gout, 1000); c = HAL_CRYPEx_AESGCM_GenerateAuthTAG(&hg, gtag, 1000);
    int eq = !memcmp(gout, gct, 60) && gtag[0] == 0x5BC94FBC && gtag[1] == 0x3221A5DB && gtag[2] == 0x94FAE95A && gtag[3] == 0xE7121A47;
    REPORT(11, "hal_cryp.gcm_words_with_header", a == HAL_OK && b == HAL_OK && c == HAL_OK && eq, "init %d encrypt %d tag %d, ciphertext and tag %s, tag words %08X %08X %08X %08X", (int)a, (int)b, (int)c, eq ? "equal" : "differ", (unsigned)gtag[0], (unsigned)gtag[1], (unsigned)gtag[2], (unsigned)gtag[3]);
  }

  /* K12 timing: 1 kB through the engine, best of 5 (cycles at the CPU clock, key setup included) */
  {
    static uint8_t big[1024], bigo[1024], bigt[16]; uint8_t bk[16], biv[16]; memcpy(bk, k128, 16); memset(biv, 0, 16); biv[15] = 1; memset(big, 0x5A, sizeof big);
    uint32_t best_ecb = 0xFFFFFFFFu, best_cbc = 0xFFFFFFFFu, best_ctr = 0xFFFFFFFFu, best_gcm = 0xFFFFFFFFu; int rr = 0;
    for (int i = 0; i < 5; i++) {
      t0 = cyc(); rr |= fr_aes(CRYP_AES_ECB, 0, bk, 16, 0, big, bigo, 1024, 0, 0, 0); uint32_t d = cyc() - t0; if (d < best_ecb) best_ecb = d;
      t0 = cyc(); rr |= fr_aes(CRYP_AES_CBC, 0, bk, 16, biv, big, bigo, 1024, 0, 0, 0); d = cyc() - t0; if (d < best_cbc) best_cbc = d;
      t0 = cyc(); rr |= fr_aes(CRYP_AES_CTR, 0, bk, 16, biv, big, bigo, 1024, 0, 0, 0); d = cyc() - t0; if (d < best_ctr) best_ctr = d;
      t0 = cyc(); rr |= fr_aes(CRYP_AES_GCM_GMAC, 0, bk, 16, biv, big, bigo, 1024, 0, 0, bigt); d = cyc() - t0; if (d < best_gcm) best_gcm = d;
    }
    REPORT(12, "aes128.time_1kb", rr == 0, "cycles for 1024 bytes at %u Hz: ECB %u, CBC %u, CTR %u, GCM %u (GCM is %u.%u us per kB)", (unsigned)SystemCoreClock, (unsigned)best_ecb, (unsigned)best_cbc, (unsigned)best_ctr, (unsigned)best_gcm,
           (unsigned)(best_gcm / (SystemCoreClock / 1000000u)), (unsigned)((best_gcm * 10u / (SystemCoreClock / 1000000u)) % 10u));
  }

  /* K13 RNG: 256 words from the TRNG through ST's calls */
  {
    RNG_HandleTypeDef hr = { .Instance = RNG }; static uint32_t w[256]; int fails = HAL_RNG_Init(&hr) != HAL_OK;
    for (int i = 0; i < 256; i++) if (HAL_RNG_GenerateRandomNumber(&hr, &w[i]) != HAL_OK) fails++;
    unsigned ones = 0, adj = 0, dup = 0; for (int i = 0; i < 256; i++) { ones += (unsigned)__builtin_popcount(w[i]); if (i && w[i] == w[i-1]) adj++; for (int j = 0; j < i; j++) if (w[j] == w[i]) { dup++; break; } }
    unsigned shifted = 0; for (int i = 1; i < 256; i++) for (unsigned sh = 1; sh <= 16u; sh++) if ((w[i] >> sh) == (w[i-1] & (0xFFFFFFFFu >> sh))) { shifted++; break; }   /* a word that is the previous one shifted left, with fresh bits only at the bottom */
    REPORT(13, "rng.trng_256_words", fails == 0 && ones > 3600u && ones < 4600u && adj == 0 && dup == 0 && shifted == 0, "failures %d, ones %u of 8192 bits, equal neighbours %u, repeated words %u, words that are the previous word shifted %u, first four %08X %08X %08X %08X", fails, ones, adj, dup, shifted, (unsigned)w[0], (unsigned)w[1], (unsigned)w[2], (unsigned)w[3]);
  }

  /* K14 to K16 hashes against FIPS 180-4 and RFC 4231 */
  {
    HASH_HandleTypeDef hh = { .Instance = HASH }; uint8_t d[32]; HAL_HASH_Init(&hh);
    static const uint8_t e256[32] = { 0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad };
    static const uint8_t e1[20] = { 0xa9,0x99,0x3e,0x36,0x47,0x06,0x81,0x6a,0xba,0x3e,0x25,0x71,0x78,0x50,0xc2,0x6c,0x9c,0xd0,0xd8,0x9d };
    static const uint8_t e224[28] = { 0x23,0x09,0x7d,0x22,0x34,0x05,0xd8,0x22,0x86,0x42,0xa4,0x77,0xbd,0xa2,0x55,0xb3,0x2a,0xad,0xbc,0xe4,0xbd,0xa0,0xb3,0xf7,0xe3,0x6c,0x9d,0xa7 };
    HAL_HASHEx_SHA256_Start(&hh, (uint8_t *)"abc", 3, d, 100); int a = !memcmp(d, e256, 32);
    static const uint8_t e256b[32] = { 0x24,0x8d,0x6a,0x61,0xd2,0x06,0x38,0xb8,0xe5,0xc0,0x26,0x93,0x0c,0x3e,0x60,0x39,0xa3,0x3c,0xe4,0x59,0x64,0xff,0x21,0x67,0xf6,0xec,0xed,0xd4,0x19,0xdb,0x06,0xc1 };
    const char *m448 = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"; HAL_HASHEx_SHA256_Start(&hh, (uint8_t *)m448, 56, d, 100); int b = !memcmp(d, e256b, 32);
    REPORT(14, "hash.sha256_fips180", a && b, "abc %s, the 448-bit message (two blocks of padding) %s", a ? "equal" : "differs", b ? "equal" : "differs");
    HAL_HASHEx_SHA224_Start(&hh, (uint8_t *)"abc", 3, d, 100); int c = !memcmp(d, e224, 28);
    HAL_HASH_SHA1_Start(&hh, (uint8_t *)"abc", 3, d, 100); int e = !memcmp(d, e1, 20);
    REPORT(15, "hash.sha224_sha1", c && e, "SHA-224 abc %s, SHA-1 abc %s", c ? "equal" : "differs", e ? "equal" : "differs");
    static uint8_t hk[20]; memset(hk, 0x0b, 20); hh.Init.pKey = hk; hh.Init.KeySize = 20;
    static const uint8_t eh[32] = { 0xb0,0x34,0x4c,0x61,0xd8,0xdb,0x38,0x53,0x5c,0xa8,0xaf,0xce,0xaf,0x0b,0xf1,0x2b,0x88,0x1d,0xc2,0x00,0xc9,0x83,0x3d,0xa7,0x26,0xe9,0x37,0x6c,0x2e,0x32,0xcf,0xf7 };
    HAL_HMACEx_SHA256_Start(&hh, (uint8_t *)"Hi There", 8, d, 100);
    REPORT(16, "hash.hmac_sha256_rfc4231_1", !memcmp(d, eh, 32), "RFC 4231 test case 1 %s", !memcmp(d, eh, 32) ? "equal" : "differs");
  }

  /* K17 to K22 negative tests (Codex findings 16, 17, 18): every bad call returns HAL_ERROR, none of them faults or hangs, and a good call still works afterwards */
  {
    static const uint32_t kw[4] = { 0x2B7E1516, 0x28AED2A6, 0xABF71588, 0x09CF4F3C }, ivw[4] = { 0x00010203, 0x04050607, 0x08090A0B, 0x0C0D0E0F };
    static const uint32_t in32[4] = { 0x6BC1BEE2, 0x2E409F96, 0xE93D7E11, 0x7393172A }; static uint32_t o32[4], big_in[256], big_out[256];
    CRYP_HandleTypeDef hc = { .Instance = AES, .Init = { CRYP_DATATYPE_32B, CRYP_KEYSIZE_128B, (void *)kw, (void *)ivw, CRYP_AES_CBC, 0, 0, 0, 0, 0, 0, 0 } };
    HAL_CRYP_Init(&hc);
    HAL_StatusTypeDef n1 = HAL_CRYP_Encrypt(0, (uint32_t *)in32, 16, o32, 100), n2 = HAL_CRYP_Decrypt(0, (uint32_t *)in32, 16, o32, 100);
    HAL_StatusTypeDef n3 = HAL_CRYP_Encrypt(&hc, 0, 16, o32, 100), n4 = HAL_CRYP_Encrypt(&hc, (uint32_t *)in32, 16, 0, 100);
    HAL_StatusTypeDef n5 = HAL_CRYP_Encrypt(&hc, (uint32_t *)in32, 0, o32, 100), n6 = HAL_CRYP_Encrypt(&hc, big_in, 1024, big_out, 100);   /* zero length; 1024 bytes into a 512-byte working buffer */
    HAL_StatusTypeDef n7 = HAL_CRYP_Encrypt(&hc, (uint32_t *)in32, 15, o32, 100);                                                       /* CBC wants whole blocks */
    CRYP_HandleTypeDef hn = hc; hn.Init.pKey = 0; HAL_StatusTypeDef n8 = HAL_CRYP_Encrypt(&hn, (uint32_t *)in32, 16, o32, 100);        /* no key */
    HAL_StatusTypeDef n9 = HAL_CRYP_Init(0), n10 = HAL_CRYP_DeInit(0), n11 = HAL_CRYP_SetConfig(0, &hc.Init), n12 = HAL_CRYPEx_AESGCM_GenerateAuthTAG(0, o32, 10);
    HAL_StatusTypeDef g1 = HAL_CRYP_Encrypt(&hc, (uint32_t *)in32, 16, o32, 100);                                                       /* a good call after all the bad ones */
    int bad_ok = n1 == HAL_ERROR && n2 == HAL_ERROR && n3 == HAL_ERROR && n4 == HAL_ERROR && n5 == HAL_ERROR && n6 == HAL_ERROR && n7 == HAL_ERROR && n8 == HAL_ERROR && n9 == HAL_ERROR && n10 == HAL_ERROR && n11 == HAL_ERROR && n12 == HAL_ERROR;
    REPORT(17, "hal_cryp.rejects_bad_calls", bad_ok && g1 == HAL_OK && o32[0] == 0x7649ABACu, "NULL handle %d %d, NULL in %d, NULL out %d, zero length %d, 1024 bytes %d, 15 bytes %d, no key %d, NULL Init/DeInit/SetConfig/Tag %d %d %d %d (all must be %d); good call after: %d, word 0 %08X",
           (int)n1, (int)n2, (int)n3, (int)n4, (int)n5, (int)n6, (int)n7, (int)n8, (int)n9, (int)n10, (int)n11, (int)n12, (int)HAL_ERROR, (int)g1, (unsigned)o32[0]);
    uint8_t ob[16]; static const uint8_t ib[16] = { 0 };
    int f1 = fr_aes(CRYP_AES_ECB, 0, 0, 16, 0, ib, ob, 16, 0, 0, 0), f2 = fr_aes(CRYP_AES_ECB, 0, k128, 16, 0, 0, ob, 16, 0, 0, 0), f3 = fr_aes(CRYP_AES_ECB, 0, k128, 16, 0, ib, 0, 16, 0, 0, 0);
    int f4 = fr_aes(CRYP_AES_ECB, 0, k128, 24, 0, ib, ob, 16, 0, 0, 0), f5 = fr_aes(CRYP_AES_GCM_GMAC, 0, k128, 16, 0, ib, ob, 16, 0, 0, 0), f6 = fr_aes(CRYP_AES_GCM_GMAC, 0, k128, 16, iv, ib, ob, 16, 0, 20, 0);
    REPORT(18, "fr_aes.rejects_bad_buffers", f1 && f2 && f3 && f4 && f5 && f6, "NULL key %d, NULL in %d, NULL out %d, 24-byte key %d, GCM without IV %d, header length with no header %d (all must be non-zero)", f1, f2, f3, f4, f5, f6);
    HAL_StatusTypeDef h1 = HAL_RNG_Init(0), h2 = HAL_RNG_DeInit(0); uint32_t rv = 0; RNG_HandleTypeDef hz = { .Instance = RNG };
    HAL_StatusTypeDef h3 = HAL_RNG_GenerateRandomNumber(&hz, &rv), h4 = HAL_RNG_GenerateRandomNumber(0, &rv);                          /* never started: no word */
    REPORT(19, "rng.rejects_bad_calls", h1 == HAL_ERROR && h2 == HAL_ERROR && h3 == HAL_ERROR && h4 == HAL_ERROR, "Init(NULL) %d, DeInit(NULL) %d, Generate on a handle never started %d, Generate(NULL) %d (all must be %d)", (int)h1, (int)h2, (int)h3, (int)h4, (int)HAL_ERROR);
    /* TRNG failure path: the generator is powered off under a started handle, so no capture ever becomes ready: the call must time out with HAL_ERROR and leave the handle in the error state */
    RNG_HandleTypeDef hr = { .Instance = RNG }; int init_ok = HAL_RNG_Init(&hr) == HAL_OK; uint32_t w0 = HAL_GetTick();
    DL_TRNG_disablePower(TRNG); HAL_StatusTypeDef tr = HAL_RNG_GenerateRandomNumber(&hr, &rv); uint32_t dtm = HAL_GetTick() - w0;
    int st_err = hr.State == HAL_RNG_STATE_ERROR && hr.ErrorCode == HAL_RNG_ERROR_TIMEOUT;
    HAL_StatusTypeDef again = HAL_RNG_Init(&hr), word = HAL_RNG_GenerateRandomNumber(&hr, &rv);                                          /* a new Init brings the generator back */
    REPORT(20, "rng.trng_dead_times_out", init_ok && tr == HAL_ERROR && st_err && dtm >= 900u && dtm <= 1200u && again == HAL_OK && word == HAL_OK, "started %d; generator off: status %d after %u ms (1000 ms limit), state error %d; re-Init %d, next word %d", init_ok, (int)tr, (unsigned)dtm, st_err, (int)again, (int)word);
    /* HMAC: two handles with different keys, one running while another is interrupted by a SysTick-time callback is not possible here; what is checked is that the scratch is the caller's:
       the HMAC of the same message under two keys, computed in turn from a nested call made inside a timer interrupt, matches the values computed in the main line */
    HASH_HandleTypeDef ha = { .Instance = HASH }, hb = { .Instance = HASH }; static uint8_t ka[20], kb[20], da[32], db[32], ea[32], eb[32], msg[600];
    memset(ka, 0x0b, 20); memset(kb, 0x0c, 20); for (int i = 0; i < 600; i++) msg[i] = (uint8_t)i; ha.Init.pKey = ka; ha.Init.KeySize = 20; hb.Init.pKey = kb; hb.Init.KeySize = 20; HAL_HASH_Init(&ha); HAL_HASH_Init(&hb);
    HAL_StatusTypeDef m1 = HAL_HMACEx_SHA256_Start(&ha, msg, 600, ea, 100), m2 = HAL_HMACEx_SHA256_Start(&hb, msg, 600, eb, 100);
    hmac_h = &hb; hmac_msg = msg; hmac_out = db; hmac_n = 0; memcpy(hmac_want, eb, 32);
    HAL_TIM_Base_Init(&htim_h); HAL_TIM_Base_Start_IT(&htim_h);
    int runs = 0; int agree = 1; uint32_t th = HAL_GetTick();
    while (HAL_GetTick() - th < 400u) { HAL_StatusTypeDef x = HAL_HMACEx_SHA256_Start(&ha, msg, 600, da, 100); runs++; if (x != HAL_OK || memcmp(da, ea, 32)) agree = 0; }
    HAL_TIM_Base_Stop_IT(&htim_h);
    REPORT(21, "hmac.interrupt_does_not_corrupt_main_line", m1 == HAL_OK && m2 == HAL_OK && memcmp(ea, eb, 32) && agree && hmac_n > 5 && hmac_bad == 0 && runs > 5, "%d main-line HMACs of 600 bytes while a 10 ms timer interrupt ran %u of its own under another key: main line %s, interrupt results %s (%u mismatches)", runs, (unsigned)hmac_n, agree ? "all equal" : "CORRUPTED", hmac_bad == 0 ? "all equal" : "CORRUPTED", (unsigned)hmac_bad);
    uint8_t dd[32]; int o1 = HAL_HMACEx_SHA256_Start(&ha, msg, 2000, dd, 100), o2 = HAL_HMACEx_SHA256_Start(&ha, 0, 10, dd, 100), o3 = HAL_HMACEx_SHA256_Start(&ha, msg, 10, 0, 100), o4 = HAL_HMACEx_SHA256_Start(0, msg, 10, dd, 100);
    int o5 = HAL_HASHEx_SHA256_Start(&ha, 0, 3, dd, 100), o6 = HAL_HASHEx_SHA256_Start(&ha, msg, 3, 0, 100);
    REPORT(22, "hash.rejects_bad_calls", o1 == HAL_ERROR && o2 == HAL_ERROR && o3 == HAL_ERROR && o4 == HAL_ERROR && o5 == HAL_ERROR && o6 == HAL_ERROR, "HMAC 2000 bytes %d, NULL input %d, NULL output %d, NULL handle %d; SHA-256 NULL input %d, NULL output %d (all must be %d)", o1, o2, o3, o4, o5, o6, (int)HAL_ERROR);
  }
  out("DONE\r\n"); fr_done = 0xD0D0D0D0u;
  for (;;) { HAL_Delay(500); }
}
