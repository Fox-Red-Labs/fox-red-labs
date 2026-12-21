/* Check an LMS or HSS signature (RFC 8554, SHA-256 with 32-byte hashes). Check only: no key or signature can be made with this code.
 * No heap, no static data but the SHA-256 constants. Works where a char is 16 bits: every byte is one array element holding 0 to 255.
 * SPDX-License-Identifier: BSD-3-Clause */
#ifndef LMS_VERIFY_H
#define LMS_VERIFY_H
#include <stdint.h>
typedef unsigned char lms_byte;
typedef struct { const lms_byte *p; uint32_t n; } lms_part;       /* the message may be in several pieces, hashed one after the other */
typedef struct { uint32_t h[8], w[16], len; } lms_sha;            /* messages up to 512 MB */

#define LMS_PUB_LEN 60u                                           /* HSS public key: levels(4) lms type(4) ots type(4) I(16) root(32) */

void lms_sha_init(lms_sha *s);
void lms_sha_add(lms_sha *s, const lms_byte *p, uint32_t n);
void lms_sha_end(lms_sha *s, lms_byte out[32]);
/* 1: the signature is right for this message and key. 0: anything else, also a malformed or wrong-length signature. */
int lms_hss_verify(const lms_byte pub[LMS_PUB_LEN], const lms_byte *sig, uint32_t sig_len, const lms_part *msg, unsigned parts);
#endif
