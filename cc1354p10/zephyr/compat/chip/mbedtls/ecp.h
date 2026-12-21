/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright (c) 2026, rupolom */
/* Mbed TLS 4 (Zephyr 4.5) keeps this header private; CHIP (matter-v1.5-ti-1.1) includes the old name. */
#ifndef MBEDTLS_DECLARE_PRIVATE_IDENTIFIERS
#define MBEDTLS_DECLARE_PRIVATE_IDENTIFIERS
#endif
#include <mbedtls/private/ecp.h>

/*
 * Stand-ins for two public-key calls Mbed TLS 4 removed, used by CHIP's
 * ExtractPubkeyFromX509Cert() (CHIPCryptoPALmbedTLSCert.cpp). In Mbed TLS 4 a parsed
 * key keeps its public point as raw bytes; mbedtls_pk_ec() here loads that into one
 * static key pair. Not reentrant: CHIP calls it under its stack lock. P-256 only.
 * Built, not run.
 */
#if defined(__cplusplus) && !defined(SUBG_CHIP_PK_COMPAT)
#define SUBG_CHIP_PK_COMPAT
#include <mbedtls/pk.h>

#define MBEDTLS_PK_NONE  0
#define MBEDTLS_PK_ECKEY 2

static inline int mbedtls_pk_get_type(const mbedtls_pk_context *pk)
{
	return PSA_KEY_TYPE_IS_ECC(mbedtls_pk_get_key_type(pk)) ? MBEDTLS_PK_ECKEY : MBEDTLS_PK_NONE;
}

static inline mbedtls_ecp_keypair *mbedtls_pk_ec(const mbedtls_pk_context &pk)
{
	static mbedtls_ecp_keypair kp;
	static bool init;

	if (init) {
		mbedtls_ecp_keypair_free(&kp);
	}
	mbedtls_ecp_keypair_init(&kp);
	init = true;
	if (mbedtls_pk_get_bitlen(&pk) == 256 &&
	    mbedtls_ecp_group_load(&kp.MBEDTLS_PRIVATE(grp), MBEDTLS_ECP_DP_SECP256R1) == 0) {
		if (mbedtls_ecp_point_read_binary(&kp.MBEDTLS_PRIVATE(grp), &kp.MBEDTLS_PRIVATE(Q),
						  pk.MBEDTLS_PRIVATE(pub_raw),
						  pk.MBEDTLS_PRIVATE(pub_raw_len)) != 0) {
			/* Leave a group the caller rejects. */
			mbedtls_ecp_group_free(&kp.MBEDTLS_PRIVATE(grp));
			mbedtls_ecp_group_init(&kp.MBEDTLS_PRIVATE(grp));
		}
	}
	return &kp;
}
#endif
