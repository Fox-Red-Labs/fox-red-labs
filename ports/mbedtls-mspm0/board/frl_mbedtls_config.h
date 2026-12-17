/* Trimmed Mbed TLS 3.6 configuration for the LP-MSPM0L2228 (Cortex-M0+, 32 MHz, 256 kB flash, 32 kB RAM): crypto only, no TLS, no X.509, no PSA, no file system, no clock.
   Selected with -DMBEDTLS_CONFIG_FILE='"frl_mbedtls_config.h"'. */
#ifndef FRL_MBEDTLS_CONFIG_H
#define FRL_MBEDTLS_CONFIG_H

int frl_printf(const char *fmt, ...);

/* System */
#define MBEDTLS_NO_PLATFORM_ENTROPY
#define MBEDTLS_ENTROPY_HARDWARE_ALT       /* mbedtls_hardware_poll() in board/trng.c reads the chip's TRNG */
#define MBEDTLS_PLATFORM_C
#define MBEDTLS_PLATFORM_MEMORY
#define MBEDTLS_MEMORY_DEBUG               /* peak and current heap use */
#define MBEDTLS_MEMORY_BUFFER_ALLOC_C      /* fixed heap, with a peak counter */
#define MBEDTLS_PLATFORM_PRINTF_MACRO frl_printf
#define MBEDTLS_SELF_TEST

/* Hash, MAC, KDF */
#define MBEDTLS_SHA256_C
#define MBEDTLS_SHA224_C
#define MBEDTLS_MD_C
#define MBEDTLS_HKDF_C

/* Ciphers */
#define MBEDTLS_AES_C
#define MBEDTLS_AES_ROM_TABLES
#define MBEDTLS_CIPHER_C
#define MBEDTLS_CIPHER_MODE_CTR
#define MBEDTLS_CCM_C
#define MBEDTLS_GCM_C

/* Public key: bignum, P-256, Curve25519, ECDSA, ECDH */
#define MBEDTLS_BIGNUM_C
#define MBEDTLS_ECP_C
#define MBEDTLS_ECP_DP_SECP256R1_ENABLED
#define MBEDTLS_ECP_DP_CURVE25519_ENABLED
#define MBEDTLS_ECP_NIST_OPTIM
#define MBEDTLS_ECDH_C
#define MBEDTLS_ECDSA_C
#define MBEDTLS_ASN1_PARSE_C
#define MBEDTLS_ASN1_WRITE_C

/* Random */
#define MBEDTLS_ENTROPY_C
#define MBEDTLS_CTR_DRBG_C
#define MBEDTLS_CTR_DRBG_USE_128_BIT_KEY

#endif
