/*
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (c) 2026, rupolom
 *
 * Fast AES block encryption for OpenThread under Zephyr.
 *
 * Zephyr v4.5.0's OpenThread platform (modules/openthread/platform/crypto_psa.c) runs
 * every 16-byte AES block of AES-CCM* as one complete psa_cipher_encrypt(): look up the
 * key, allocate a cipher context, expand the key, encrypt, free. Sealing one enhanced
 * ACK took up to 4.3 ms on the CC1354 (measured), which is why self-timed frames
 * need a 5 ms lead without this file.
 *
 * This file does not change that platform file. The linker's --wrap option (set in
 * drivers/CMakeLists.txt) routes three of its functions through here:
 *   otPlatCryptoImportKey   remembers 128-bit AES keys by key reference, expanded
 *   otPlatCryptoDestroyKey  forgets them
 *   otPlatCryptoAesEncrypt  encrypts with the kept expanded key when the reference is known
 * Anything not known here goes to the original function, so the result is the same
 * either way. The driver adds the keys it imports itself with subg_ot_aes_key_add().
 *
 * The expanded key is used where it lies. Copying it out for every block and wiping
 * the copy measured 83 us a block against 23 us for the AES itself, so it
 * is not copied. A slot in use by an encryption is not wiped or
 * reused until that encryption is done.
 *
 * The keys kept here are a second copy in RAM of keys PSA already holds in RAM in this
 * build (no TF-M, no secure key store).
 */

#define MBEDTLS_DECLARE_PRIVATE_IDENTIFIERS

#include <zephyr/kernel.h>
#include <zephyr/spinlock.h>
#include <string.h>
#include <psa/crypto.h>
#include <mbedtls/private/aes.h>
#include <mbedtls/platform_util.h>
#include <openthread/platform/crypto.h>

#include "subg_ot_aes.h"

#define KEY_SLOTS CONFIG_SUBG_OT_AES_FAST_KEYS

struct key_slot {
	psa_key_id_t id;  /* 0: no key; a slot is free when id == 0 and busy == 0 */
	uint16_t busy;    /* encryptions using aes right now */
	bool wipe;        /* forgotten while busy: wipe when busy drops to 0 */
	mbedtls_aes_context aes;
};

static struct key_slot slots[KEY_SLOTS];
static struct k_spinlock lock;
static uint32_t n_fast, n_slow, n_full;

otError __real_otPlatCryptoImportKey(otCryptoKeyRef *aKeyRef, otCryptoKeyType aKeyType,
				     otCryptoKeyAlgorithm aKeyAlgorithm, int aKeyUsage,
				     otCryptoKeyStorage aKeyPersistence, const uint8_t *aKey,
				     size_t aKeyLen);
otError __real_otPlatCryptoDestroyKey(otCryptoKeyRef aKeyRef);
otError __real_otPlatCryptoAesEncrypt(otCryptoContext *aContext, const uint8_t *aInput,
				      uint8_t *aOutput);

static void forget_locked(psa_key_id_t id)
{
	for (int i = 0; i < KEY_SLOTS; i++) {
		if (slots[i].id == id) {
			slots[i].id = 0;
			if (slots[i].busy == 0) {
				mbedtls_platform_zeroize(&slots[i].aes, sizeof(slots[i].aes));
			} else {
				slots[i].wipe = true;
			}
		}
	}
}

void subg_ot_aes_key_add(uint32_t key_ref, const uint8_t key[16])
{
	mbedtls_aes_context aes;
	k_spinlock_key_t k;
	struct key_slot *s = NULL;

	if (key_ref == 0 || key == NULL) {
		return;
	}
	/* Expand outside the critical section. */
	mbedtls_aes_init(&aes);
	if (mbedtls_aes_setkey_enc(&aes, key, 128) != 0) {
		subg_ot_aes_key_del(key_ref);
		return;
	}
	k = k_spin_lock(&lock);
	forget_locked(key_ref);
	for (int i = 0; i < KEY_SLOTS; i++) {
		if (slots[i].id == 0 && slots[i].busy == 0) {
			s = &slots[i];
			break;
		}
	}
	if (s != NULL) {
		/* The context holds an offset into its own buffer, not a pointer, so a
		 * plain copy is a valid context. */
		memcpy(&s->aes, &aes, sizeof(aes));
		s->wipe = false;
		s->id = key_ref;
	} else {
		n_full++; /* this key takes the original, slow path */
	}
	k_spin_unlock(&lock, k);
	mbedtls_platform_zeroize(&aes, sizeof(aes));
}

void subg_ot_aes_key_del(uint32_t key_ref)
{
	k_spinlock_key_t k;

	if (key_ref == 0) {
		return;
	}
	k = k_spin_lock(&lock);
	forget_locked(key_ref);
	k_spin_unlock(&lock, k);
}

void subg_ot_aes_counts(uint32_t *fast, uint32_t *slow, uint32_t *table_full)
{
	*fast = n_fast;
	*slow = n_slow;
	*table_full = n_full;
}

/* Find the slot for a reference and mark it in use. */
static struct key_slot *slot_get(psa_key_id_t id)
{
	k_spinlock_key_t k = k_spin_lock(&lock);
	struct key_slot *s = NULL;

	for (int i = 0; i < KEY_SLOTS; i++) {
		if (slots[i].id == id) {
			s = &slots[i];
			s->busy++;
			break;
		}
	}
	k_spin_unlock(&lock, k);
	return s;
}

static void slot_put(struct key_slot *s)
{
	k_spinlock_key_t k = k_spin_lock(&lock);

	if (--s->busy == 0 && s->wipe) {
		mbedtls_platform_zeroize(&s->aes, sizeof(s->aes));
		s->wipe = false;
	}
	k_spin_unlock(&lock, k);
}

/* One block with the kept key for a reference. False when the reference is not known. */
static bool encrypt_block(psa_key_id_t id, const uint8_t *in, uint8_t *out)
{
	struct key_slot *s = slot_get(id);
	int rc;

	if (s == NULL) {
		return false;
	}
	/* mbedtls_aes_crypt_ecb() only reads the context when encrypting. */
	rc = mbedtls_aes_crypt_ecb(&s->aes, MBEDTLS_AES_ENCRYPT, in, out);
	slot_put(s);
	return rc == 0;
}

void subg_ot_aes_bench(uint32_t *raw_us, uint32_t *lookup_us)
{
	static const uint8_t key[16];
	const psa_key_id_t id = 0x7ffffff0U; /* not a reference PSA hands out here */
	uint8_t blk[16] = {0};
	mbedtls_aes_context aes;
	uint32_t t;

	mbedtls_aes_init(&aes);
	(void)mbedtls_aes_setkey_enc(&aes, key, 128);
	t = k_cycle_get_32();
	for (int i = 0; i < 100; i++) {
		(void)mbedtls_aes_crypt_ecb(&aes, MBEDTLS_AES_ENCRYPT, blk, blk);
	}
	*raw_us = k_cyc_to_us_floor32(k_cycle_get_32() - t);

	subg_ot_aes_key_add(id, key);
	t = k_cycle_get_32();
	for (int i = 0; i < 100; i++) {
		(void)encrypt_block(id, blk, blk);
	}
	*lookup_us = k_cyc_to_us_floor32(k_cycle_get_32() - t);
	subg_ot_aes_key_del(id);
}

otError __wrap_otPlatCryptoImportKey(otCryptoKeyRef *aKeyRef, otCryptoKeyType aKeyType,
				     otCryptoKeyAlgorithm aKeyAlgorithm, int aKeyUsage,
				     otCryptoKeyStorage aKeyPersistence, const uint8_t *aKey,
				     size_t aKeyLen)
{
	otError err = __real_otPlatCryptoImportKey(aKeyRef, aKeyType, aKeyAlgorithm, aKeyUsage,
						   aKeyPersistence, aKey, aKeyLen);

	if (err == OT_ERROR_NONE && aKeyRef != NULL) {
		if (aKeyType == OT_CRYPTO_KEY_TYPE_AES && aKeyLen == 16) {
			subg_ot_aes_key_add(*aKeyRef, aKey);
		} else {
			/* A reference can be reused for another kind of key. */
			subg_ot_aes_key_del(*aKeyRef);
		}
	}
	return err;
}

otError __wrap_otPlatCryptoDestroyKey(otCryptoKeyRef aKeyRef)
{
	subg_ot_aes_key_del(aKeyRef);
	return __real_otPlatCryptoDestroyKey(aKeyRef);
}

otError __wrap_otPlatCryptoAesEncrypt(otCryptoContext *aContext, const uint8_t *aInput,
				      uint8_t *aOutput)
{
	if (aContext != NULL && aContext->mContext != NULL &&
	    aContext->mContextSize >= sizeof(psa_key_id_t) && aInput != NULL && aOutput != NULL) {
		psa_key_id_t id = *(const psa_key_id_t *)aContext->mContext;

		if (id != 0 && encrypt_block(id, aInput, aOutput)) {
			n_fast++;
			return OT_ERROR_NONE;
		}
	}
	n_slow++;
	return __real_otPlatCryptoAesEncrypt(aContext, aInput, aOutput);
}
