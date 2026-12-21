/*
 * LP-MSPM0G3519 port of mspm0g3507/third-party-bench/aes/main.c. The G3519 has AESADV (an advanced AES
 * module with ECB, CBC, CTR, GCM and more) instead of the G3507's AES: the hardware paths below use DL_AESADV_*,
 * and CBC runs in hardware (the module chains blocks itself) instead of ECB plus software XOR. Software side,
 * vectors, buffers and timing are the G3507 file unchanged.
 * Original header follows.
 *
 * AES-128 on 1024 bytes: tiny-AES-c (software) versus the hardware AES module through DriverLib.
 * Both are checked against the FIPS-197 C.1 vector and the NIST SP 800-38A F.2.1 CBC vector,
 * and against each other on the 1024-byte buffer. The hardware CBC path runs the module in ECB
 * mode and does the XOR chaining in software with DL_AES_xorDataAligned (the way TI's own
 * aes_cbc example does it). Hardware blocks use the *Aligned DriverLib calls (no alignment check).
 */
#include "ti_msp_dl_config.h"
#include <ti/driverlib/dl_aesadv.h>
#include <string.h>
#include "tb.h"
#include "aes.h"

#define LEN 1024U
#define NB (LEN / 16U)
#define SPIN_LIMIT 100000U

static const uint8_t fips_key[16] = {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15};
static const uint8_t fips_pt[16] = {0x00,0x11,0x22,0x33,0x44,0x55,0x66,0x77,0x88,0x99,0xaa,0xbb,0xcc,0xdd,0xee,0xff};
static const uint8_t fips_ct[16] = {0x69,0xc4,0xe0,0xd8,0x6a,0x7b,0x04,0x30,0xd8,0xcd,0xb7,0x80,0x70,0xb4,0xc5,0x5a};
static const uint8_t sp_key[16] = {0x2b,0x7e,0x15,0x16,0x28,0xae,0xd2,0xa6,0xab,0xf7,0x15,0x88,0x09,0xcf,0x4f,0x3c};
static const uint8_t sp_iv[16] = {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15};
static const uint8_t sp_pt[16] = {0x6b,0xc1,0xbe,0xe2,0x2e,0x40,0x9f,0x96,0xe9,0x3d,0x7e,0x11,0x73,0x93,0x17,0x2a};
static const uint8_t sp_ct[16] = {0x76,0x49,0xab,0xac,0x81,0x19,0xb2,0x46,0xce,0xe9,0x8e,0x9b,0x12,0xe9,0x19,0x7d};

static uint32_t plain[LEN / 4], work[LEN / 4], sw_ecb[LEN / 4], sw_cbc[LEN / 4];
static uint32_t keyw[4] , ivw[4];
static uint8_t *const plain8 = (uint8_t *)plain;
static uint8_t *const work8 = (uint8_t *)work;

static int hw_fail;

static void hw_wait_in(void)
{
	uint32_t n = 0;
	while (!DL_AESADV_isInputReady(AESADV)) { if (++n > SPIN_LIMIT) { hw_fail = 1; break; } }
}
static void hw_wait_out(void)
{
	uint32_t n = 0;
	while (!DL_AESADV_isOutputReady(AESADV)) { if (++n > SPIN_LIMIT) { hw_fail = 1; break; } }
}

/* One whole message in one mode: key and context loaded inside the timing (key setup inside), then one
 * 16-byte block at a time through DATA_IN and DATA_OUT by the CPU (no DMA). in and out may be the same. */
static void hw_run(DL_AESADV_MODE mode, DL_AESADV_DIR dir, const uint32_t *in, uint32_t *out, uint32_t nb)
{
	DL_AESADV_Config cfg = {0};
	cfg.mode = mode;
	cfg.direction = dir;
	cfg.iv = (uint8_t *)ivw;
	cfg.lowerCryptoLength = nb * 16U;
	cfg.upperCryptoLength = 0;
	cfg.aadLength = 0;
	DL_AESADV_setKeySize(AESADV, DL_AESADV_KEY_SIZE_128_BIT);
	DL_AESADV_setKeyAligned(AESADV, keyw, DL_AESADV_KEY_SIZE_128_BIT);
	if (mode == DL_AESADV_MODE_CBC) DL_AESADV_initCBC(AESADV, &cfg); else DL_AESADV_initECB(AESADV, &cfg);
	for (uint32_t i = 0; i < nb; i++) {
		hw_wait_in();
		DL_AESADV_loadInputDataAligned(AESADV, in + 4U * i);
		hw_wait_out();
		DL_AESADV_readOutputDataAligned(AESADV, out + 4U * i);
	}
}

static void hw_ecb_enc(const uint32_t *in, uint32_t *out, uint32_t nb) { hw_run(DL_AESADV_MODE_ECB, DL_AESADV_DIR_ENCRYPT, in, out, nb); }
static void hw_ecb_dec(const uint32_t *in, uint32_t *out, uint32_t nb) { hw_run(DL_AESADV_MODE_ECB, DL_AESADV_DIR_DECRYPT, in, out, nb); }
static void hw_cbc_enc(const uint32_t *in, uint32_t *out, uint32_t nb) { hw_run(DL_AESADV_MODE_CBC, DL_AESADV_DIR_ENCRYPT, in, out, nb); }
static void hw_cbc_dec(const uint32_t *in, uint32_t *out, uint32_t nb) { hw_run(DL_AESADV_MODE_CBC, DL_AESADV_DIR_DECRYPT, in, out, nb); }

int main(void)
{
	struct AES_ctx ctx;
	uint32_t c;
	TB_NOTE(nt);

	tb_start("aes");
	DL_AESADV_reset(AESADV);
	DL_AESADV_enablePower(AESADV);
	delay_cycles(POWER_STARTUP_DELAY);

	for (uint32_t i = 0; i < LEN; i++) plain8[i] = (uint8_t)(i * 7U + 3U);
	memcpy(keyw, fips_key, 16);
	memcpy(ivw, sp_iv, 16);

	/* ---- single block vectors ---- */
	{
		uint8_t b[16];
		memcpy(b, fips_pt, 16);
		AES_init_ctx(&ctx, fips_key);
		AES_ECB_encrypt(&ctx, b);
		int ok1 = !memcmp(b, fips_ct, 16);
		AES_ECB_decrypt(&ctx, b);
		tb_result("aes", "sw_fips197_block", 0, ok1 && !memcmp(b, fips_pt, 16), "enc_and_dec");

		uint32_t in[4], out[4];
		memcpy(in, fips_pt, 16);
		hw_fail = 0;
		hw_ecb_enc(in, out, 1);
		ok1 = !memcmp(out, fips_ct, 16);
		hw_ecb_dec(out, out, 1);
		tb_result("aes", "hw_fips197_block", 0, !hw_fail && ok1 && !memcmp(out, fips_pt, 16), hw_fail ? "hw_timeout" : "enc_and_dec");

		/* SP 800-38A CBC, first block, key 2b7e..., IV 0001... */
		uint8_t buf[16];
		memcpy(buf, sp_pt, 16);
		AES_init_ctx_iv(&ctx, sp_key, sp_iv);
		AES_CBC_encrypt_buffer(&ctx, buf, 16);
		tb_result("aes", "sw_sp800_38a_cbc", 0, !memcmp(buf, sp_ct, 16), "F.2.1_block1");

		memcpy(keyw, sp_key, 16);
		memcpy(in, sp_pt, 16);
		hw_fail = 0;
		hw_cbc_enc(in, out, 1);
		int okc = !memcmp(out, sp_ct, 16);
		hw_cbc_dec(out, out, 1);
		tb_result("aes", "hw_sp800_38a_cbc", 0, !hw_fail && okc && !memcmp(out, sp_pt, 16), hw_fail ? "hw_timeout" : "F.2.1_block1");
		memcpy(keyw, fips_key, 16);
	}

	/* ---- 1024 byte software ---- */
	AES_init_ctx_iv(&ctx, fips_key, sp_iv);

	TB_BEST(c, 3, { memcpy(work, plain, LEN); for (uint32_t i = 0; i < NB; i++) AES_ECB_encrypt(&ctx, work8 + 16U * i); });
	memcpy(sw_ecb, work, LEN);
	tb_result("aes", "sw_ecb_enc_1k", c, memcmp(work, plain, LEN) != 0, "tiny-AES-c");
	TB_BEST(c, 3, { memcpy(work, sw_ecb, LEN); for (uint32_t i = 0; i < NB; i++) AES_ECB_decrypt(&ctx, work8 + 16U * i); });
	tb_result("aes", "sw_ecb_dec_1k", c, !memcmp(work, plain, LEN), "roundtrip");

	TB_BEST(c, 3, { memcpy(work, plain, LEN); AES_ctx_set_iv(&ctx, sp_iv); AES_CBC_encrypt_buffer(&ctx, work8, LEN); });
	memcpy(sw_cbc, work, LEN);
	tb_result("aes", "sw_cbc_enc_1k", c, memcmp(work, sw_ecb, LEN) != 0, "tiny-AES-c");
	TB_BEST(c, 3, { memcpy(work, sw_cbc, LEN); AES_ctx_set_iv(&ctx, sp_iv); AES_CBC_decrypt_buffer(&ctx, work8, LEN); });
	tb_result("aes", "sw_cbc_dec_1k", c, !memcmp(work, plain, LEN), "roundtrip");

	/* ---- 1024 byte hardware ---- */
	hw_fail = 0;
	TB_BEST(c, 3, hw_ecb_enc(plain, work, NB));
	tb_result("aes", "hw_ecb_enc_1k", c, !hw_fail && !memcmp(work, sw_ecb, LEN), hw_fail ? "hw_timeout" : "matches_sw");
	TB_BEST(c, 3, hw_ecb_dec(sw_ecb, work, NB));
	tb_result("aes", "hw_ecb_dec_1k", c, !hw_fail && !memcmp(work, plain, LEN), hw_fail ? "hw_timeout" : "roundtrip");
	TB_BEST(c, 3, hw_cbc_enc(plain, work, NB));
	tb_result("aes", "hw_cbc_enc_1k", c, !hw_fail && !memcmp(work, sw_cbc, LEN), hw_fail ? "hw_timeout" : "matches_sw");
	TB_BEST(c, 3, hw_cbc_dec(sw_cbc, work, NB));
	tb_result("aes", "hw_cbc_dec_1k", c, !hw_fail && !memcmp(work, plain, LEN), hw_fail ? "hw_timeout" : "roundtrip");

	/* key schedule cost for the software side */
	TB_BEST(c, 5, AES_init_ctx_iv(&ctx, fips_key, sp_iv));
	tb_ns(&nt, "tiny-AES-c_key_expansion");
	tb_result("aes", "sw_key_expand", c, 1, nt.b);

	tb_done();
}
