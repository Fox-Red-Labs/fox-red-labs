/* wolfCrypt settings for the LP-MSPM33C321A (Cortex-M33, 1 MB flash, 256 kB RAM), TI Arm Clang, no operating system, no TLS layer.
   Written for this port. Build options set on the compiler command line (build.sh) add to these: FRL_SP_ASM, FRL_ARMASM, FRL_CPU_HZ. */
#ifndef FRL_USER_SETTINGS_H
#define FRL_USER_SETTINGS_H

#define WOLFCRYPT_ONLY
#define SINGLE_THREADED
#define WOLFSSL_SMALL_STACK
#define WOLFSSL_GENERAL_ALIGNMENT 4
#define SIZEOF_LONG_LONG 8
#define NO_FILESYSTEM
#define NO_WRITEV
#define NO_DEV_RANDOM
#define NO_MAIN_DRIVER              /* test.c and benchmark.c have no main(); board/main.c calls them */
#define BENCH_EMBEDDED              /* smaller benchmark data sets */
#define WOLFSSL_USER_CURRTIME       /* current_time() is in board/main.c */
#define USE_CERT_BUFFERS_256
#define NO_ERROR_STRINGS

/* Random: wolfSSL's SHA-256 hash DRBG, seeded from the chip's TRNG (board/main.c, frl_trng_seed) */
#define HAVE_HASHDRBG
extern int frl_trng_seed(unsigned char *out, unsigned int sz);
#define CUSTOM_RAND_GENERATE_SEED frl_trng_seed

/* Public key: ECC with P-256 only, SP math (no RSA, no DH, no DSA) */
#define NO_RSA
#define NO_DH
#define NO_DSA
#define HAVE_ECC
#define ECC_USER_CURVES
#define ECC_SHAMIR
#define ECC_TIMING_RESISTANT
#define WOLFSSL_SP
#define WOLFSSL_SP_MATH
#define WOLFSSL_HAVE_SP_ECC
#define WOLFSSL_SP_NO_MALLOC
#ifdef FRL_SP_ASM
  #define WOLFSSL_SP_ASM
  #define WOLFSSL_SP_ARM_CORTEX_M_ASM
#endif
#define HAVE_CURVE25519
#define HAVE_ED25519

/* Symmetric, hashes, MACs */
#define HAVE_AES_CBC
#define HAVE_AES_ECB
#define WOLFSSL_AES_DIRECT
#define WOLFSSL_AES_COUNTER
#define HAVE_AESGCM
#define GCM_TABLE_4BIT
#define HAVE_AESCCM
#define HAVE_CHACHA
#define HAVE_POLY1305
#define HAVE_ONE_TIME_AUTH
#define WOLFSSL_SHA224
#define WOLFSSL_SHA384
#define WOLFSSL_SHA512
#define WOLFSSL_SHA3
#define HAVE_HKDF
#define WOLFSSL_CMAC
#define NO_DES3
#define NO_RC4
#define NO_MD4
#define NO_PSK
#define NO_OLD_TLS

#ifdef FRL_ARMASM
  #define WOLFSSL_ARMASM
  #define WOLFSSL_ARMASM_THUMB2
  #define WOLFSSL_ARMASM_INLINE
  #define WOLFSSL_ARMASM_NO_HW_CRYPTO
  #define WOLFSSL_ARMASM_NO_NEON
#endif

#endif
