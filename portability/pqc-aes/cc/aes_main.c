/*
 * AES-128 on 1024 bytes: tiny-AES-c (software, kokke, commit 2385675, Unlicense) against the chip's AES
 * hardware through TI's AESECB and AESCBC drivers in polling mode. Same data, keys, vectors and line
 * names as mspm0g3507/third-party-bench/aes/main.c (the MSPM0G3507 run), so aes_speedup lines up.
 * Checks: FIPS-197 C.1 and NIST SP 800-38A F.2.1 block 1, round trip, and hardware output equal to
 * software output over the 1024 bytes.
 * CC2340R5: the AES block encrypts only (TI's AESECB/AESCBC drivers return AES_STATUS_FEATURE_NOT_SUPPORTED
 * for decrypt, F3 SDK AESECBXXF3.c and AESCBCXXF3.c); the hw decrypt lines record that status.
 * CC1354P10: the CRYPTO block does both directions.
 * Hardware timings include the driver call (key setup, mode setup, completion), as an application sees it.
 * 16-byte rows (hw_ecb_enc_16b, hw_cbc_enc_16b, sw_ecb_enc_16b, sw_ecb_enc_16b_key) are cycles for one block.
 * Every timing note ends key_setup_outside (software: context expanded before timing) or key_setup_inside
 * (hardware: each driver call loads the key, F3 AESCommonXXF3_setupOperation -> AESWriteKEY; sw_ecb_enc_16b_key
 * runs AES_init_ctx inside the timing).
 * R lines: R,aes,<test>,<cycles for 1024 bytes>,<ok|FAIL>,<note>; aes_speedup = sw_ecb_enc_1k / hw_ecb_enc_1k.
 */
#include <string.h>
#include <ti/drivers/AESECB.h>
#include <ti/drivers/AESCBC.h>
#include <ti/drivers/cryptoutils/cryptokey/CryptoKeyPlaintext.h>
#include "ti_drivers_config.h"
#include "tb.h"
#include "aes.h"

#define LEN 1024U
#define NB (LEN / 16U)

static const uint8_t fips_key[16] = {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15};
static const uint8_t fips_pt[16] = {0x00,0x11,0x22,0x33,0x44,0x55,0x66,0x77,0x88,0x99,0xaa,0xbb,0xcc,0xdd,0xee,0xff};
static const uint8_t fips_ct[16] = {0x69,0xc4,0xe0,0xd8,0x6a,0x7b,0x04,0x30,0xd8,0xcd,0xb7,0x80,0x70,0xb4,0xc5,0x5a};
static const uint8_t sp_key[16] = {0x2b,0x7e,0x15,0x16,0x28,0xae,0xd2,0xa6,0xab,0xf7,0x15,0x88,0x09,0xcf,0x4f,0x3c};
static const uint8_t sp_iv[16] = {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15};
static const uint8_t sp_pt[16] = {0x6b,0xc1,0xbe,0xe2,0x2e,0x40,0x9f,0x96,0xe9,0x3d,0x7e,0x11,0x73,0x93,0x17,0x2a};
static const uint8_t sp_ct[16] = {0x76,0x49,0xab,0xac,0x81,0x19,0xb2,0x46,0xce,0xe9,0x8e,0x9b,0x12,0xe9,0x19,0x7d};

static uint32_t plain[LEN / 4], work[LEN / 4], sw_ecb[LEN / 4], sw_cbc[LEN / 4];
static uint8_t *const plain8 = (uint8_t *)plain;
static uint8_t *const work8 = (uint8_t *)work;
static uint8_t keybuf[16], ivbuf[16];

static AESECB_Handle ecb;
static AESCBC_Handle cbc;
static CryptoKey key;
static int_fast16_t st;

static int hw_ecb(int enc, const void *in, void *out, size_t len)
{
	AESECB_Operation op;
	AESECB_Operation_init(&op);
	op.key = &key;
	op.input = (uint8_t *)in;
	op.output = (uint8_t *)out;
	op.inputLength = len;
	st = enc ? AESECB_oneStepEncrypt(ecb, &op) : AESECB_oneStepDecrypt(ecb, &op);
	return st == AESECB_STATUS_SUCCESS;
}

static int hw_cbc(int enc, const void *in, void *out, size_t len)
{
	AESCBC_OneStepOperation op;
	AESCBC_OneStepOperation_init(&op);
	memcpy(ivbuf, sp_iv, 16);
	op.key = &key;
	op.input = (uint8_t *)in;
	op.output = (uint8_t *)out;
	op.inputLength = len;
	op.iv = ivbuf;
	st = enc ? AESCBC_oneStepEncrypt(cbc, &op) : AESCBC_oneStepDecrypt(cbc, &op);
	return st == AESCBC_STATUS_SUCCESS;
}

static void status_note(tb_note_t *n, const char *ok_text)
{
	if (st == 0) {
		tb_ns(n, ok_text);
	} else {
		tb_ns(n, st == AES_STATUS_FEATURE_NOT_SUPPORTED ? "hw_not_supported;status=-" : "driver_error;status=-");
		tb_nu(n, (uint32_t)(-st));
	}
}

void *mainThread(void *arg)
{
	struct AES_ctx ctx;
	uint32_t c;
	int ok;

	(void)arg;
	tb_start("aes");
	AESECB_init();
	AESCBC_init();
	{
		AESECB_Params p;
		AESECB_Params_init(&p);
		p.returnBehavior = AESECB_RETURN_BEHAVIOR_POLLING;
		ecb = AESECB_open(CONFIG_AESECB_0, &p);
		AESCBC_Params q;
		AESCBC_Params_init(&q);
		q.returnBehavior = AESCBC_RETURN_BEHAVIOR_POLLING;
		cbc = AESCBC_open(CONFIG_AESCBC_0, &q);
		tb_info("aes_driver_open", "%s,%s", ecb ? "ecb_ok" : "ecb_NULL", cbc ? "cbc_ok" : "cbc_NULL");
		if (!ecb || !cbc) {
			tb_result("aes", "driver_open", 0, 0, "AESECB_open_or_AESCBC_open_returned_NULL");
			tb_done();
		}
	}

	for (uint32_t i = 0; i < LEN; i++) plain8[i] = (uint8_t)(i * 7U + 3U);

	/* ---- single block vectors ---- */
	{
		uint8_t b[16];
		uint32_t in[4], out[4];
		TB_NOTE(n1);
		memcpy(b, fips_pt, 16);
		AES_init_ctx(&ctx, fips_key);
		AES_ECB_encrypt(&ctx, b);
		ok = !memcmp(b, fips_ct, 16);
		AES_ECB_decrypt(&ctx, b);
		tb_result("aes", "sw_fips197_block", 0, ok && !memcmp(b, fips_pt, 16), "enc_and_dec");

		memcpy(keybuf, fips_key, 16);
		CryptoKeyPlaintext_initKey(&key, keybuf, 16);
		memcpy(in, fips_pt, 16);
		ok = hw_ecb(1, in, out, 16) && !memcmp(out, fips_ct, 16);
		status_note(&n1, "enc");
		tb_result("aes", "hw_fips197_block_enc", 0, ok, n1.b);
		{
			TB_NOTE(n2);
			uint32_t back[4];
			int okd = hw_ecb(0, out, back, 16) && !memcmp(back, fips_pt, 16);
			status_note(&n2, "dec");
			tb_result("aes", "hw_fips197_block_dec", 0, okd || st == AES_STATUS_FEATURE_NOT_SUPPORTED, n2.b);
		}

		uint8_t buf[16];
		memcpy(buf, sp_pt, 16);
		AES_init_ctx_iv(&ctx, sp_key, sp_iv);
		AES_CBC_encrypt_buffer(&ctx, buf, 16);
		tb_result("aes", "sw_sp800_38a_cbc", 0, !memcmp(buf, sp_ct, 16), "F.2.1_block1");

		TB_NOTE(n3);
		memcpy(keybuf, sp_key, 16);
		CryptoKeyPlaintext_initKey(&key, keybuf, 16);
		memcpy(in, sp_pt, 16);
		ok = hw_cbc(1, in, out, 16) && !memcmp(out, sp_ct, 16);
		status_note(&n3, "F.2.1_block1_enc");
		tb_result("aes", "hw_sp800_38a_cbc", 0, ok, n3.b);
		memcpy(keybuf, fips_key, 16);
		CryptoKeyPlaintext_initKey(&key, keybuf, 16);
	}

	/* ---- 1024 bytes, software ---- */
	AES_init_ctx_iv(&ctx, fips_key, sp_iv);
	TB_BEST(c, 3, { memcpy(work, plain, LEN); for (uint32_t i = 0; i < NB; i++) AES_ECB_encrypt(&ctx, work8 + 16U * i); });
	memcpy(sw_ecb, work, LEN);
	tb_result("aes", "sw_ecb_enc_1k", c, memcmp(work, plain, LEN) != 0, "tiny-AES-c;includes_1k_memcpy;key_setup_outside");
	TB_BEST(c, 3, { memcpy(work, sw_ecb, LEN); for (uint32_t i = 0; i < NB; i++) AES_ECB_decrypt(&ctx, work8 + 16U * i); });
	tb_result("aes", "sw_ecb_dec_1k", c, !memcmp(work, plain, LEN), "roundtrip;includes_1k_memcpy;key_setup_outside");
	TB_BEST(c, 3, { memcpy(work, plain, LEN); AES_ctx_set_iv(&ctx, sp_iv); AES_CBC_encrypt_buffer(&ctx, work8, LEN); });
	memcpy(sw_cbc, work, LEN);
	tb_result("aes", "sw_cbc_enc_1k", c, memcmp(work, sw_ecb, LEN) != 0, "tiny-AES-c;includes_1k_memcpy;key_setup_outside");
	TB_BEST(c, 3, { memcpy(work, sw_cbc, LEN); AES_ctx_set_iv(&ctx, sp_iv); AES_CBC_decrypt_buffer(&ctx, work8, LEN); });
	tb_result("aes", "sw_cbc_dec_1k", c, !memcmp(work, plain, LEN), "roundtrip;includes_1k_memcpy;key_setup_outside");
	TB_BEST(c, 3, memcpy(work, plain, LEN));
	tb_result("aes", "memcpy_1k", c, 1, "subtract_from_the_sw_rows_if_wanted");

	/* ---- 1024 bytes, hardware through TI's drivers (polling) ---- */
	{
		TB_NOTE(n);
		TB_BEST(c, 3, ok = hw_ecb(1, plain, work, LEN));
		status_note(&n, "matches_sw;AESECB_oneStepEncrypt_polling;key_setup_inside");
		tb_result("aes", "hw_ecb_enc_1k", c, ok && !memcmp(work, sw_ecb, LEN), n.b);
	}
	{
		TB_NOTE(n);
		memset(work, 0, LEN);
		TB_BEST(c, 3, ok = hw_ecb(0, sw_ecb, work, LEN));
		status_note(&n, "roundtrip;AESECB_oneStepDecrypt_polling;key_setup_inside");
		tb_result("aes", "hw_ecb_dec_1k", ok ? c : 0, (ok && !memcmp(work, plain, LEN)) || st == AES_STATUS_FEATURE_NOT_SUPPORTED, n.b);
	}
	{
		TB_NOTE(n);
		TB_BEST(c, 3, ok = hw_cbc(1, plain, work, LEN));
		status_note(&n, "matches_sw;AESCBC_oneStepEncrypt_polling;key_setup_inside");
		tb_result("aes", "hw_cbc_enc_1k", c, ok && !memcmp(work, sw_cbc, LEN), n.b);
	}
	{
		TB_NOTE(n);
		memset(work, 0, LEN);
		TB_BEST(c, 3, ok = hw_cbc(0, sw_cbc, work, LEN));
		status_note(&n, "roundtrip;AESCBC_oneStepDecrypt_polling;key_setup_inside");
		tb_result("aes", "hw_cbc_dec_1k", ok ? c : 0, (ok && !memcmp(work, plain, LEN)) || st == AES_STATUS_FEATURE_NOT_SUPPORTED, n.b);
	}
	{
		/* one block through the driver: the fixed cost per call */
		TB_NOTE(n);
		TB_BEST(c, 5, ok = hw_ecb(1, plain, work, 16));
		status_note(&n, "one_16_byte_block;driver_call_overhead;key_setup_inside");
		tb_result("aes", "hw_ecb_enc_16b", c, ok, n.b);
	}
	{
		/* one block through the driver, CBC (SP 800-38A F.2.1 key and IV; the FIPS key is restored after) */
		TB_NOTE(n);
		uint32_t in[4], out[4];
		memcpy(keybuf, sp_key, 16);
		CryptoKeyPlaintext_initKey(&key, keybuf, 16);
		memcpy(in, sp_pt, 16);
		ok = hw_cbc(1, in, out, 16) && !memcmp(out, sp_ct, 16);
		status_note(&n, "one_16_byte_block;F.2.1_block1_checked;AESCBC_oneStepEncrypt_polling;key_setup_inside");
		TB_BEST(c, 5, ok = ok && hw_cbc(1, plain, work, 16));
		tb_result("aes", "hw_cbc_enc_16b", c, ok, n.b);
		memcpy(keybuf, fips_key, 16);
		CryptoKeyPlaintext_initKey(&key, keybuf, 16);
	}
	{
		/* one block in software, tiny-AES-c ECB, FIPS-197 C.1; the timed block is re-encrypted in place (timing does not depend on data) */
		uint8_t blk[16];
		memcpy(blk, fips_pt, 16);
		AES_init_ctx(&ctx, fips_key);
		AES_ECB_encrypt(&ctx, blk);
		ok = !memcmp(blk, fips_ct, 16);
		TB_BEST(c, 5, AES_ECB_encrypt(&ctx, blk));
		tb_result("aes", "sw_ecb_enc_16b", c, ok, "tiny-AES-c;one_16_byte_block;FIPS-197_C.1_checked;key_setup_outside");
		memcpy(blk, fips_pt, 16);
		AES_init_ctx(&ctx, fips_key);
		AES_ECB_encrypt(&ctx, blk);
		ok = !memcmp(blk, fips_ct, 16);
		TB_BEST(c, 5, { AES_init_ctx(&ctx, fips_key); AES_ECB_encrypt(&ctx, blk); });
		tb_result("aes", "sw_ecb_enc_16b_key", c, ok, "tiny-AES-c;one_16_byte_block;FIPS-197_C.1_checked;key_setup_inside");
	}
	TB_BEST(c, 5, AES_init_ctx_iv(&ctx, fips_key, sp_iv));
	tb_result("aes", "sw_key_expand", c, 1, "tiny-AES-c_key_expansion");
	tb_done();
}
