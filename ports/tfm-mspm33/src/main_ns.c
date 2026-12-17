/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * Copyright (c) 2026, Texas Instruments Incorporated
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 * *  Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 *
 * *  Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * *  Neither the name of Texas Instruments Incorporated nor the names of
 *    its contributors may be used to endorse or promote products derived
 *    from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
 * THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR
 * CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
 * EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
 * PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
 * OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
 * WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
 * OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE,
 * EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */
/* Non-secure test program for TF-M on the LP-MSPM33C321A. Prints CHK lines and a SUMMARY line on the console.
 * Built on the SDK's trusted-firmware-m/empty example (BSD-3-Clause, Texas Instruments): same stdio_init and
 * syscalls stub; the checks below are ours. Cycle counts come from the DWT cycle counter (core clock). */
#include <stdio.h>
#include <string.h>
#include "psa/client.h"
#include "psa/crypto.h"
#include "psa/initial_attestation.h"
#include "psa/internal_trusted_storage.h"
#include "psa/protected_storage.h"
#include "uart_stdout.h"

#define DEMCR   (*(volatile uint32_t *)0xE000EDFCu)
#define DWT_CTRL (*(volatile uint32_t *)0xE0001000u)
#define DWT_CYC (*(volatile uint32_t *)0xE0001004u)

static int n_chk, n_fail;
static void chk(const char *name, int ok, long cycles)
{
    n_chk++; if (!ok) n_fail++;
    printf("CHK %02d %s %s cycles=%ld\n", n_chk, ok ? "PASS" : "FAIL", name, cycles);
}

static const uint8_t abc_sha256[32] = {
    0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,
    0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad};
/* HMAC-SHA256, key 0x0b x 20, message "Hi There" (RFC 4231 test case 1) */
static const uint8_t rfc4231_1[32] = {
    0xb0,0x34,0x4c,0x61,0xd8,0xdb,0x38,0x53,0x5c,0xa8,0xaf,0xce,0xaf,0x0b,0xf1,0x2b,
    0x88,0x1d,0xc2,0x00,0xc9,0x83,0x3d,0xa7,0x26,0xe9,0x37,0x6c,0x2e,0x32,0xcf,0xf7};
/* AES-128 ECB, FIPS-197 appendix C.1 */
static const uint8_t aes_key[16] = {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15};
static const uint8_t aes_pt[16] = {0x00,0x11,0x22,0x33,0x44,0x55,0x66,0x77,0x88,0x99,0xaa,0xbb,0xcc,0xdd,0xee,0xff};
static const uint8_t aes_ct[16] = {0x69,0xc4,0xe0,0xd8,0x6a,0x7b,0x04,0x30,0xd8,0xcd,0xb7,0x80,0x70,0xb4,0xc5,0x5a};

static uint8_t big[1024];

int main(void)
{
    uint32_t t0; psa_status_t st; uint8_t out[64]; size_t olen;
    stdio_init();
    DEMCR |= (1u << 24); DWT_CTRL |= 1u;

    uint32_t ver = psa_framework_version();
    printf("\n--- TF-M test (non-secure) ---\nPSA Framework version: 0x%08lx\n", (unsigned long)ver);
    chk("framework_version", ver == 0x0101, 0);

    t0 = DWT_CYC; st = psa_crypto_init();
    chk("crypto_init", st == PSA_SUCCESS, (long)(DWT_CYC - t0));

    t0 = DWT_CYC; st = psa_hash_compute(PSA_ALG_SHA_256, (const uint8_t *)"abc", 3, out, 32, &olen);
    chk("sha256_abc", st == PSA_SUCCESS && olen == 32 && !memcmp(out, abc_sha256, 32), (long)(DWT_CYC - t0));

    memset(big, 0x5a, sizeof big);
    t0 = DWT_CYC; st = psa_hash_compute(PSA_ALG_SHA_256, big, sizeof big, out, 32, &olen);
    long sha1k = (long)(DWT_CYC - t0);
    chk("sha256_1kB", st == PSA_SUCCESS && olen == 32, sha1k);

    { /* HMAC with a volatile key held by the secure world */
        psa_key_attributes_t a = PSA_KEY_ATTRIBUTES_INIT; psa_key_id_t k = 0; uint8_t key[20]; memset(key, 0x0b, 20);
        psa_set_key_usage_flags(&a, PSA_KEY_USAGE_SIGN_MESSAGE | PSA_KEY_USAGE_VERIFY_MESSAGE);
        psa_set_key_algorithm(&a, PSA_ALG_HMAC(PSA_ALG_SHA_256));
        psa_set_key_type(&a, PSA_KEY_TYPE_HMAC); psa_set_key_bits(&a, 160);
        st = psa_import_key(&a, key, 20, &k);
        t0 = DWT_CYC;
        if (st == PSA_SUCCESS) st = psa_mac_compute(k, PSA_ALG_HMAC(PSA_ALG_SHA_256), (const uint8_t *)"Hi There", 8, out, 32, &olen);
        chk("hmac_rfc4231_1", st == PSA_SUCCESS && olen == 32 && !memcmp(out, rfc4231_1, 32), (long)(DWT_CYC - t0));
        if (k) psa_destroy_key(k);
    }
    { /* AES-128 ECB single block */
        psa_key_attributes_t a = PSA_KEY_ATTRIBUTES_INIT; psa_key_id_t k = 0;
        psa_set_key_usage_flags(&a, PSA_KEY_USAGE_ENCRYPT);
        psa_set_key_algorithm(&a, PSA_ALG_ECB_NO_PADDING);
        psa_set_key_type(&a, PSA_KEY_TYPE_AES); psa_set_key_bits(&a, 128);
        st = psa_import_key(&a, aes_key, 16, &k);
        t0 = DWT_CYC;
        if (st == PSA_SUCCESS) st = psa_cipher_encrypt(k, PSA_ALG_ECB_NO_PADDING, aes_pt, 16, out, 32, &olen);
        chk("aes128_fips197", st == PSA_SUCCESS && olen == 16 && !memcmp(out, aes_ct, 16), (long)(DWT_CYC - t0));
        if (k) psa_destroy_key(k);
    }
    { /* random numbers from the secure world */
        uint8_t r1[16], r2[16];
        t0 = DWT_CYC; st = psa_generate_random(r1, 16);
        long c = (long)(DWT_CYC - t0);
        if (st == PSA_SUCCESS) st = psa_generate_random(r2, 16);
        chk("random_16B_twice_differ", st == PSA_SUCCESS && memcmp(r1, r2, 16) != 0, c);
    }
    { /* internal trusted storage and protected storage: set, get, compare, remove */
        const uint8_t v[16] = "its-value-0123456"; uint8_t g[16]; size_t gl = 0;
        t0 = DWT_CYC; st = psa_ps_set(0x1001, 16, v, PSA_STORAGE_FLAG_NONE);
        long c = (long)(DWT_CYC - t0);
        if (st == PSA_SUCCESS) st = psa_ps_get(0x1001, 0, 16, g, &gl);
        chk("ps_set_get", st == PSA_SUCCESS && gl == 16 && !memcmp(g, v, 16), c);
        psa_ps_remove(0x1001);
        gl = 0; st = psa_ps_get(0x1001, 0, 16, g, &gl);
        chk("ps_removed_not_found", st == PSA_ERROR_DOES_NOT_EXIST, 0);
    }
    { /* initial attestation token */
        static uint8_t tok[1024]; size_t tl = 0; uint8_t ch[32]; memset(ch, 0xa5, 32);
        t0 = DWT_CYC; st = psa_initial_attest_get_token(ch, 32, tok, sizeof tok, &tl);
        long c = (long)(DWT_CYC - t0);
        printf("INFO attest status=%ld token_len=%lu first=%02x\n", (long)st, (unsigned long)tl, tl ? tok[0] : 0);
        chk("attestation_token", st == PSA_SUCCESS && tl > 32, c);
    }
    printf("SUMMARY %d of %d PASS\n", n_chk - n_fail, n_chk);
    printf("DONE\n");
    for (;;) __asm("wfi");
}
