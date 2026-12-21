/*
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (c) 2026, rupolom
 *
 * Fast AES block path for OpenThread under Zephyr; see subg_ot_aes.c.
 */
#ifndef SUBG_OT_AES_H_
#define SUBG_OT_AES_H_

#include <stdint.h>

#if defined(CONFIG_SUBG_OT_AES_FAST)
/* For AES-128 keys imported with psa_import_key() directly, not through OpenThread. */
void subg_ot_aes_key_add(uint32_t key_ref, const uint8_t key[16]);
void subg_ot_aes_key_del(uint32_t key_ref);
/* Blocks encrypted on the fast path and on the original path; keys not kept because the
 * table was full. */
void subg_ot_aes_counts(uint32_t *fast, uint32_t *slow, uint32_t *table_full);
/* Bench: microseconds for 100 AES blocks with a local expanded key, and for 100 blocks
 * through the key look-up used on the fast path. */
void subg_ot_aes_bench(uint32_t *raw_us, uint32_t *lookup_us);
#else
static inline void subg_ot_aes_key_add(uint32_t key_ref, const uint8_t key[16])
{
	(void)key_ref;
	(void)key;
}
static inline void subg_ot_aes_key_del(uint32_t key_ref)
{
	(void)key_ref;
}
#endif

#endif /* SUBG_OT_AES_H_ */
