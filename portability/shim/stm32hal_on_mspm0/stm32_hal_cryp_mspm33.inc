/* HAL_CRYP, HAL_RNG and HAL_HASH on the MSPM33C321A, included by stm32_hal_mspm33.inc. See stm32_hal_cryp_mspm33.h for the call shapes.
   AES: the chip's AESADV engine (128 and 256 bit keys; ECB, CBC, CTR, GCM here), run by polling one 16-byte block at a time. Key, IV and data are
   converted to the byte order of ST's DataType before and after the engine, so ST's example vectors (big-endian key and IV words) come out the same.
   RNG: the TRNG. HASH: software SHA-1, SHA-224, SHA-256 and HMAC written for this layer (the chip's SHA block is the next step). */

/* ---------------- AES engine ---------------- */
#define FR_AES_SPIN 2000000u
static int aes_wait_in(void) { for (uint32_t i = 0; i < FR_AES_SPIN; i++) if (DL_AESADV_isInputReady(AESADV)) return 0; return -2; }
static int aes_wait_out(void) { for (uint32_t i = 0; i < FR_AES_SPIN; i++) if (DL_AESADV_isOutputReady(AESADV)) return 0; return -3; }
static int aes_run(int mode, int dec, const uint8_t *key, unsigned keylen, const uint8_t *iv, const uint8_t *in, uint8_t *out, uint32_t n,
                   const uint8_t *aad, uint32_t aadn, uint8_t *tag, const uint32_t *hashkey) {
  uint32_t kw[8], ivw[4], bw[4], ow[4];
  DL_AESADV_KEY_SIZE ks = keylen == 32u ? DL_AESADV_KEY_SIZE_256_BIT : DL_AESADV_KEY_SIZE_128_BIT;
  memset(kw, 0, sizeof kw); memcpy(kw, key, keylen);
  if (iv) memcpy(ivw, iv, 16); else memset(ivw, 0, 16);
  DL_AESADV_reset(AESADV); DL_AESADV_enablePower(AESADV); delay_cycles(64);
  DL_AESADV_setKeySize(AESADV, ks);
  DL_AESADV_setKeyAligned(AESADV, kw, ks);
  DL_AESADV_Config c = { .direction = dec ? DL_AESADV_DIR_DECRYPT : DL_AESADV_DIR_ENCRYPT, .ctr_ctrWidth = DL_AESADV_CTR_WIDTH_128_BIT, .cfb_fbWidth = DL_AESADV_FB_WIDTH_128,
    .ccm_ctrWidth = DL_AESADV_CCM_CTR_WIDTH_2_BYTES, .ccm_tagWidth = DL_AESADV_CCM_TAG_WIDTH_1_BYTE, .iv = (uint8_t *)ivw, .lowerCryptoLength = n, .upperCryptoLength = 0, .aadLength = aadn };
  switch (mode) {
    case CRYP_AES_ECB: c.mode = DL_AESADV_MODE_ECB; DL_AESADV_initECB(AESADV, &c); break;
    case CRYP_AES_CBC: c.mode = DL_AESADV_MODE_CBC; DL_AESADV_initCBC(AESADV, &c); break;
    case CRYP_AES_CTR: c.mode = DL_AESADV_MODE_CTR; DL_AESADV_initCTR(AESADV, &c); break;
    case CRYP_AES_GCM_GMAC: c.mode = DL_AESADV_MODE_GCM_LOAD_HASH_KEY; DL_AESADV_setGCMHashKeyAligned(AESADV, hashkey); DL_AESADV_initGCM(AESADV, &c); break;
    default: return -1;
  }
  if (mode == CRYP_AES_GCM_GMAC) {                      /* the additional authenticated data first, padded with zeros to whole blocks */
    for (uint32_t off = 0; off < aadn; off += 16u) {
      uint32_t r = aadn - off; memset(bw, 0, 16); memcpy(bw, aad + off, r > 16u ? 16u : r);
      if (aes_wait_in()) return -2; DL_AESADV_loadInputDataAligned(AESADV, bw);
    }
  }
  for (uint32_t off = 0; off < n; off += 16u) {
    uint32_t r = n - off; memset(bw, 0, 16); memcpy(bw, in + off, r > 16u ? 16u : r);
    if (aes_wait_in()) return -2; DL_AESADV_loadInputDataAligned(AESADV, bw);
    if (aes_wait_out()) return -3; DL_AESADV_readOutputDataAligned(AESADV, ow);
    memcpy(out + off, ow, r > 16u ? 16u : r);
  }
  if (mode == CRYP_AES_GCM_GMAC && tag) {
    uint32_t tw[4], i;
    for (i = 0; i < FR_AES_SPIN && !DL_AESADV_isSavedOutputContextReady(AESADV); i++) { }
    if (i == FR_AES_SPIN) return -4;
    DL_AESADV_readTAGAligned(AESADV, tw); memcpy(tag, tw, 16);
  }
  return 0;
}
int fr_aes(uint32_t mode, int dec, const uint8_t *key, unsigned keylen, const uint8_t *iv, const uint8_t *in, uint8_t *out, uint32_t n,
           const uint8_t *aad, uint32_t aadn, uint8_t *tag) {
  if (!key || (keylen != 16u && keylen != 32u)) return -1;
  if (n && (!in || !out)) return -1;                                   /* no buffer, no work (the engine would read address 0) */
  if (aadn && !aad) return -1;
  if (mode == CRYP_AES_GCM_GMAC && !iv) return -1;
  if ((mode == CRYP_AES_ECB || mode == CRYP_AES_CBC) && (n & 15u)) return -1;
  if (mode == CRYP_AES_GCM_GMAC) {
    uint32_t hk[4]; static const uint8_t zero[16] = { 0 }; uint8_t h[16];
    if (aes_run(CRYP_AES_ECB, 0, key, keylen, 0, zero, h, 16, 0, 0, 0, 0)) return -5;   /* H = AES(K, 0), the GHASH key */
    memcpy(hk, h, 16);
    return aes_run(mode, dec, key, keylen, iv, in, out, n, aad, aadn, tag, hk);
  }
  return aes_run((int)mode, dec, key, keylen, iv, in, out, n, aad, aadn, tag, 0);
}

/* ---------------- ST's call shapes ---------------- */
__weak void HAL_CRYP_MspInit(CRYP_HandleTypeDef *h) { (void)h; }
__weak void HAL_CRYP_MspDeInit(CRYP_HandleTypeDef *h) { (void)h; }
__weak void HAL_CRYP_InCpltCallback(CRYP_HandleTypeDef *h) { (void)h; }
__weak void HAL_CRYP_OutCpltCallback(CRYP_HandleTypeDef *h) { (void)h; }
__weak void HAL_CRYP_ErrorCallback(CRYP_HandleTypeDef *h) { (void)h; }
HAL_StatusTypeDef HAL_CRYP_Init(CRYP_HandleTypeDef *h) {
  if (!h) return HAL_ERROR;
  if (h->Init.KeySize == CRYP_KEYSIZE_192B || h->Init.Algorithm > CRYP_AES_GCM_GMAC || h->Init.DataType == CRYP_DATATYPE_1B) return HAL_ERROR;   /* what the engine or this layer does not do */
  HAL_CRYP_MspInit(h);
  h->State = HAL_CRYP_STATE_READY; h->ErrorCode = 0; h->fr_tag_ok = 0;
  return HAL_OK;
}
HAL_StatusTypeDef HAL_CRYP_DeInit(CRYP_HandleTypeDef *h) { if (!h) return HAL_ERROR; HAL_CRYP_MspDeInit(h); h->State = HAL_CRYP_STATE_RESET; return HAL_OK; }
HAL_StatusTypeDef HAL_CRYP_SetConfig(CRYP_HandleTypeDef *h, CRYP_ConfigTypeDef *c) { if (!h || !c) return HAL_ERROR; h->Init = *c; return HAL_OK; }
HAL_StatusTypeDef HAL_CRYP_GetConfig(CRYP_HandleTypeDef *h, CRYP_ConfigTypeDef *c) { if (!h || !c) return HAL_ERROR; *c = h->Init; return HAL_OK; }

/* ST's word order: key, IV and (with DataType 32B) data are big-endian numbers; DataType 8B is memory bytes; 16B swaps the half-words of each word */
static void cr_words_to_bytes(const uint32_t *w, uint8_t *b, uint32_t nbytes, uint32_t dt) {
  for (uint32_t i = 0; i < nbytes; i++) {
    uint32_t v = w[i / 4u]; uint32_t sh = 8u * (3u - (i & 3u));
    if (dt == CRYP_DATATYPE_16B) v = (v >> 16) | (v << 16);
    b[i] = dt == CRYP_DATATYPE_8B ? ((const uint8_t *)w)[i] : (uint8_t)(v >> sh);
  }
}
static void cr_bytes_to_words(const uint8_t *b, uint32_t *w, uint32_t nbytes, uint32_t dt) {
  uint32_t nw = (nbytes + 3u) / 4u;
  if (dt == CRYP_DATATYPE_8B) { memcpy(w, b, nbytes); return; }
  for (uint32_t i = 0; i < nw; i++) {
    uint32_t v = 0; for (uint32_t k = 0; k < 4u; k++) { uint32_t j = i * 4u + k; v = (v << 8) | (j < nbytes ? b[j] : 0u); }
    if (dt == CRYP_DATATYPE_16B) v = (v >> 16) | (v << 16);
    if ((i + 1u) * 4u <= nbytes) w[i] = v; else { for (uint32_t k = 0; k < nbytes - i * 4u; k++) ((uint8_t *)&w[i])[k] = (uint8_t)(v >> (8u * (3u - k))); }
  }
}
#ifdef FR_CRYP_F4
#define CR_KEYBYTES(h, b, n) memcpy((b), (h)->Init.pKey, (n))
#define CR_IVBYTES(h, b) memcpy((b), (h)->Init.pInitVect, 16)
#else
#define CR_KEYBYTES(h, b, n) cr_words_to_bytes((const uint32_t *)(h)->Init.pKey, (b), (n), CRYP_DATATYPE_32B)
#define CR_IVBYTES(h, b) cr_words_to_bytes((const uint32_t *)(h)->Init.pInitVect, (b), 16, CRYP_DATATYPE_32B)
#endif
static HAL_StatusTypeDef cryp_do(CRYP_HandleTypeDef *h, const void *in, uint32_t size, void *out, int dec) {
  uint8_t key[32], iv[16], ib[512], ob[512];
  if (!h) return HAL_ERROR;                                          /* every check comes before the first use of h, in or out */
  if (!in || !out || h->Init.pKey == 0) { h->ErrorCode = 1u; return HAL_ERROR; }
  uint32_t dt = h->Init.DataType;
  unsigned kl = h->Init.KeySize == CRYP_KEYSIZE_256B ? 32u : 16u;
  uint32_t n = size;
#ifdef FR_CRYP_SIZE_WORDS
  if (h->Init.DataWidthUnit == CRYP_DATAWIDTHUNIT_WORD) { if (size > 0xFFFFFFFFu / 4u) { h->ErrorCode = 1u; return HAL_ERROR; } n = size * 4u; }
#endif
  if (n == 0 || n > sizeof ib) { h->ErrorCode = 1u; return HAL_ERROR; }
  CR_KEYBYTES(h, key, kl);
  if (h->Init.pInitVect) { CR_IVBYTES(h, iv); } else memset(iv, 0, 16);
  if (h->Init.Algorithm == CRYP_AES_GCM_GMAC) {            /* ST's counter starts at 2 after the 96-bit IV, the engine's block at 1 (it counts before it uses) */
    uint32_t c = ((uint32_t)iv[12] << 24) | ((uint32_t)iv[13] << 16) | ((uint32_t)iv[14] << 8) | iv[15]; c -= 1u;
    iv[12] = (uint8_t)(c >> 24); iv[13] = (uint8_t)(c >> 16); iv[14] = (uint8_t)(c >> 8); iv[15] = (uint8_t)c;
  }
  uint8_t aad[128]; uint32_t aadn = 0;
  if (h->Init.Algorithm == CRYP_AES_GCM_GMAC && h->Init.Header) {
    aadn = h->Init.HeaderSize;
#ifdef FR_CRYP_SIZE_WORDS
    if (h->Init.HeaderWidthUnit == CRYP_HEADERWIDTHUNIT_WORD) { if (aadn > sizeof aad / 4u) return HAL_ERROR; aadn *= 4u; }
#endif
    if (aadn > sizeof aad) return HAL_ERROR;
    cr_words_to_bytes((const uint32_t *)h->Init.Header, aad, aadn, h->Init.DataType == CRYP_DATATYPE_8B ? CRYP_DATATYPE_8B : dt);
  }
  cr_words_to_bytes((const uint32_t *)in, ib, n, dt);
  h->State = HAL_CRYP_STATE_BUSY;
  int r = fr_aes(h->Init.Algorithm, dec, key, kl, iv, ib, ob, n, aad, aadn, h->fr_tag);
  h->State = HAL_CRYP_STATE_READY;
  if (r) { h->ErrorCode = 1u; return HAL_ERROR; }
  h->fr_tag_ok = h->Init.Algorithm == CRYP_AES_GCM_GMAC;
  cr_bytes_to_words(ob, (uint32_t *)out, n, dt);
  return HAL_OK;
}
HAL_StatusTypeDef HAL_CRYP_Encrypt(CRYP_HandleTypeDef *h, uint32_t *in, uint16_t size, uint32_t *out, uint32_t timeout) { (void)timeout; return cryp_do(h, in, size, out, 0); }
HAL_StatusTypeDef HAL_CRYP_Decrypt(CRYP_HandleTypeDef *h, uint32_t *in, uint16_t size, uint32_t *out, uint32_t timeout) { (void)timeout; return cryp_do(h, in, size, out, 1); }
static HAL_StatusTypeDef cryp_async(CRYP_HandleTypeDef *h, uint32_t *in, uint16_t size, uint32_t *out, int dec) {   /* _IT and _DMA: done inside the call, then the callbacks, from the caller's context */
  HAL_StatusTypeDef r = cryp_do(h, in, size, out, dec);
  if (r == HAL_OK) { HAL_CRYP_InCpltCallback(h); HAL_CRYP_OutCpltCallback(h); } else HAL_CRYP_ErrorCallback(h);
  return r;
}
HAL_StatusTypeDef HAL_CRYP_Encrypt_IT(CRYP_HandleTypeDef *h, uint32_t *in, uint16_t size, uint32_t *out) { return cryp_async(h, in, size, out, 0); }
HAL_StatusTypeDef HAL_CRYP_Decrypt_IT(CRYP_HandleTypeDef *h, uint32_t *in, uint16_t size, uint32_t *out) { return cryp_async(h, in, size, out, 1); }
HAL_StatusTypeDef HAL_CRYP_Encrypt_DMA(CRYP_HandleTypeDef *h, uint32_t *in, uint16_t size, uint32_t *out) { return cryp_async(h, in, size, out, 0); }
HAL_StatusTypeDef HAL_CRYP_Decrypt_DMA(CRYP_HandleTypeDef *h, uint32_t *in, uint16_t size, uint32_t *out) { return cryp_async(h, in, size, out, 1); }
HAL_StatusTypeDef HAL_CRYPEx_AESGCM_GenerateAuthTAG(CRYP_HandleTypeDef *h, uint32_t *tag, uint32_t timeout) {
  (void)timeout; if (!h || !tag || !h->fr_tag_ok) return HAL_ERROR;
  cr_bytes_to_words(h->fr_tag, tag, 16, h->Init.DataType); return HAL_OK;
}
/* F4 legacy: byte buffers in and out, mode fixed by the call; the handle's Init carries the key and IV bytes (build with -DFR_CRYP_F4) */
static HAL_StatusTypeDef cryp_legacy(CRYP_HandleTypeDef *h, uint32_t alg, uint8_t *in, uint16_t size, uint8_t *out, int dec) {
  uint8_t key[32], iv[16];
  if (!h || !in || !out || size == 0 || !h->Init.pKey) return HAL_ERROR;
  unsigned kl = h->Init.KeySize == CRYP_KEYSIZE_256B ? 32u : 16u;
  memcpy(key, h->Init.pKey, kl); if (h->Init.pInitVect) memcpy(iv, h->Init.pInitVect, 16); else memset(iv, 0, 16);
  if (alg == CRYP_AES_GCM_GMAC) { uint32_t c = ((uint32_t)iv[12] << 24) | ((uint32_t)iv[13] << 16) | ((uint32_t)iv[14] << 8) | iv[15]; c -= 1u; iv[12] = (uint8_t)(c >> 24); iv[13] = (uint8_t)(c >> 16); iv[14] = (uint8_t)(c >> 8); iv[15] = (uint8_t)c; }
  int r = fr_aes(alg, dec, key, kl, iv, in, out, size, (const uint8_t *)h->Init.Header, h->Init.Header ? h->Init.HeaderSize : 0, h->fr_tag);
  h->fr_tag_ok = alg == CRYP_AES_GCM_GMAC;
  return r ? HAL_ERROR : HAL_OK;
}
HAL_StatusTypeDef HAL_CRYP_AESECB_Encrypt(CRYP_HandleTypeDef *h, uint8_t *in, uint16_t n, uint8_t *out, uint32_t t) { (void)t; return cryp_legacy(h, CRYP_AES_ECB, in, n, out, 0); }
HAL_StatusTypeDef HAL_CRYP_AESECB_Decrypt(CRYP_HandleTypeDef *h, uint8_t *in, uint16_t n, uint8_t *out, uint32_t t) { (void)t; return cryp_legacy(h, CRYP_AES_ECB, in, n, out, 1); }
HAL_StatusTypeDef HAL_CRYP_AESCBC_Encrypt(CRYP_HandleTypeDef *h, uint8_t *in, uint16_t n, uint8_t *out, uint32_t t) { (void)t; return cryp_legacy(h, CRYP_AES_CBC, in, n, out, 0); }
HAL_StatusTypeDef HAL_CRYP_AESCBC_Decrypt(CRYP_HandleTypeDef *h, uint8_t *in, uint16_t n, uint8_t *out, uint32_t t) { (void)t; return cryp_legacy(h, CRYP_AES_CBC, in, n, out, 1); }
HAL_StatusTypeDef HAL_CRYP_AESCTR_Encrypt(CRYP_HandleTypeDef *h, uint8_t *in, uint16_t n, uint8_t *out, uint32_t t) { (void)t; return cryp_legacy(h, CRYP_AES_CTR, in, n, out, 0); }
HAL_StatusTypeDef HAL_CRYP_AESCTR_Decrypt(CRYP_HandleTypeDef *h, uint8_t *in, uint16_t n, uint8_t *out, uint32_t t) { (void)t; return cryp_legacy(h, CRYP_AES_CTR, in, n, out, 1); }
HAL_StatusTypeDef HAL_CRYP_AESGCM_Encrypt(CRYP_HandleTypeDef *h, uint8_t *in, uint16_t n, uint8_t *out, uint32_t t) { (void)t; return cryp_legacy(h, CRYP_AES_GCM_GMAC, in, n, out, 0); }
HAL_StatusTypeDef HAL_CRYP_AESGCM_Decrypt(CRYP_HandleTypeDef *h, uint8_t *in, uint16_t n, uint8_t *out, uint32_t t) { (void)t; return cryp_legacy(h, CRYP_AES_GCM_GMAC, in, n, out, 1); }

/* ---------------- RNG on the TRNG ---------------- */
HAL_StatusTypeDef HAL_RNG_GenerateRandomNumber(RNG_HandleTypeDef *h, uint32_t *out);
__weak void HAL_RNG_MspInit(RNG_HandleTypeDef *h) { (void)h; }
__weak void HAL_RNG_MspDeInit(RNG_HandleTypeDef *h) { (void)h; }
__weak void HAL_RNG_ReadyDataCallback(RNG_HandleTypeDef *h, uint32_t v) { (void)h; (void)v; }
__weak void HAL_RNG_ErrorCallback(RNG_HandleTypeDef *h) { (void)h; }
void HAL_RNG_IRQHandler(RNG_HandleTypeDef *h) { (void)h; }
HAL_StatusTypeDef HAL_RNG_Init(RNG_HandleTypeDef *h) {
  if (!h) return HAL_ERROR;
  HAL_RNG_MspInit(h);
  DL_TRNG_reset(TRNG); DL_TRNG_enablePower(TRNG); delay_cycles(64);
  DL_TRNG_setClockDivider(TRNG, DL_TRNG_CLOCK_DIVIDE_2);
  DL_TRNG_sendCommand(TRNG, DL_TRNG_CMD_NORM_FUNC);
  uint32_t i; for (i = 0; i < FR_AES_SPIN && !DL_TRNG_isCommandDone(TRNG); i++) { }
  if (i == FR_AES_SPIN) { DL_TRNG_disablePower(TRNG); h->ErrorCode = HAL_RNG_ERROR_TIMEOUT; h->State = HAL_RNG_STATE_ERROR; return HAL_ERROR; }   /* the start command never finished */
  DL_TRNG_clearInterruptStatus(TRNG, DL_TRNG_INTERRUPT_CMD_DONE_EVENT);
  DL_TRNG_setDecimationRate(TRNG, DL_TRNG_DECIMATION_RATE_4);
  h->State = HAL_RNG_STATE_READY; h->ErrorCode = 0;
  { uint32_t junk;                                                    /* the first word after the start has the same top byte every time (0xC7 in the 3 saved starts, crypto-rng-first-word-c7-a.log, -b.log and crypto-rng-overlap-before-fix.log): thrown away, and a failed read means the generator is not up */
    if (HAL_RNG_GenerateRandomNumber(h, &junk) != HAL_OK) { h->State = HAL_RNG_STATE_ERROR; return HAL_ERROR; } }
  return HAL_OK;
}
HAL_StatusTypeDef HAL_RNG_DeInit(RNG_HandleTypeDef *h) { if (!h) return HAL_ERROR; DL_TRNG_disablePower(TRNG); HAL_RNG_MspDeInit(h); h->State = HAL_RNG_STATE_RESET; return HAL_OK; }
HAL_StatusTypeDef HAL_RNG_GenerateRandomNumber(RNG_HandleTypeDef *h, uint32_t *out) {
  if (!h || !out || h->State == HAL_RNG_STATE_RESET) return HAL_ERROR;      /* ST: only a started generator gives a word */
  uint32_t t0 = uwTick;
  DL_TRNG_clearInterruptStatus(TRNG, DL_TRNG_INTERRUPT_CAPTURE_RDY_EVENT);   /* a stale ready flag returns a window that shares 26 of its 32 bits with the last word (mspm33c321a/FAQ.md) */
  while (!DL_TRNG_isCaptureReady(TRNG)) { if (uwTick - t0 > 2u + 1000u) { h->ErrorCode = HAL_RNG_ERROR_TIMEOUT; h->State = HAL_RNG_STATE_ERROR; return HAL_ERROR; } }
  if (DL_TRNG_isHealthTestFail(TRNG)) { h->ErrorCode = 1u; h->State = HAL_RNG_STATE_ERROR; return HAL_ERROR; }
  h->RandomNumber = DL_TRNG_getCapture(TRNG); *out = h->RandomNumber; return HAL_OK;
}
uint32_t HAL_RNG_GetRandomNumber(RNG_HandleTypeDef *h) { uint32_t v = 0; HAL_RNG_GenerateRandomNumber(h, &v); return v; }
uint32_t HAL_RNG_ReadLastRandomNumber(RNG_HandleTypeDef *h) { return h ? h->RandomNumber : 0u; }
HAL_StatusTypeDef HAL_RNG_GenerateRandomNumber_IT(RNG_HandleTypeDef *h) {            /* done inside the call, then the callback */
  uint32_t v = 0; HAL_StatusTypeDef r = HAL_RNG_GenerateRandomNumber(h, &v);
  if (!h) return HAL_ERROR;
  if (r == HAL_OK) HAL_RNG_ReadyDataCallback(h, v); else HAL_RNG_ErrorCallback(h);
  return r;
}

/* ---------------- HASH: SHA-1, SHA-224, SHA-256, HMAC (software) ---------------- */
#define ROR32(x, n) (((x) >> (n)) | ((x) << (32 - (n))))
static const uint32_t sha_k[64] = {
  0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
  0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
  0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
  0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };
static void sha256_block(uint32_t s[8], const uint8_t *p) {
  uint32_t w[64], a, b, c, d, e, f, g, h;
  for (int i = 0; i < 16; i++) w[i] = ((uint32_t)p[4*i] << 24) | ((uint32_t)p[4*i+1] << 16) | ((uint32_t)p[4*i+2] << 8) | p[4*i+3];
  for (int i = 16; i < 64; i++) { uint32_t s0 = ROR32(w[i-15], 7) ^ ROR32(w[i-15], 18) ^ (w[i-15] >> 3), s1 = ROR32(w[i-2], 17) ^ ROR32(w[i-2], 19) ^ (w[i-2] >> 10); w[i] = w[i-16] + s0 + w[i-7] + s1; }
  a = s[0]; b = s[1]; c = s[2]; d = s[3]; e = s[4]; f = s[5]; g = s[6]; h = s[7];
  for (int i = 0; i < 64; i++) {
    uint32_t t1 = h + (ROR32(e, 6) ^ ROR32(e, 11) ^ ROR32(e, 25)) + ((e & f) ^ (~e & g)) + sha_k[i] + w[i];
    uint32_t t2 = (ROR32(a, 2) ^ ROR32(a, 13) ^ ROR32(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
    h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
  }
  s[0] += a; s[1] += b; s[2] += c; s[3] += d; s[4] += e; s[5] += f; s[6] += g; s[7] += h;
}
static void sha_pad(uint8_t *last, uint32_t rem, uint64_t total_bits, int *nblocks) {   /* last holds rem bytes already; writes padding and length (big endian) */
  last[rem] = 0x80; uint32_t end = rem < 56u ? 64u : 128u; for (uint32_t i = rem + 1u; i < end; i++) last[i] = 0;
  for (int i = 0; i < 8; i++) last[end - 1u - (uint32_t)i] = (uint8_t)(total_bits >> (8 * i));
  *nblocks = (int)(end / 64u);
}
void fr_sha256(const uint8_t *in, uint32_t n, uint8_t out[32], int is224) {
  static const uint32_t i256[8] = { 0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19 };
  static const uint32_t i224[8] = { 0xc1059ed8,0x367cd507,0x3070dd17,0xf70e5939,0xffc00b31,0x68581511,0x64f98fa7,0xbefa4fa4 };
  uint32_t s[8]; memcpy(s, is224 ? i224 : i256, sizeof s);
  uint32_t full = n / 64u; for (uint32_t i = 0; i < full; i++) sha256_block(s, in + 64u * i);
  uint8_t last[128]; uint32_t rem = n - full * 64u; memcpy(last, in + full * 64u, rem); int nb; sha_pad(last, rem, (uint64_t)n * 8u, &nb);
  for (int i = 0; i < nb; i++) sha256_block(s, last + 64 * i);
  for (int i = 0; i < (is224 ? 7 : 8); i++) { out[4*i] = (uint8_t)(s[i] >> 24); out[4*i+1] = (uint8_t)(s[i] >> 16); out[4*i+2] = (uint8_t)(s[i] >> 8); out[4*i+3] = (uint8_t)s[i]; }
}
static void sha1_block(uint32_t s[5], const uint8_t *p) {
  uint32_t w[80], a = s[0], b = s[1], c = s[2], d = s[3], e = s[4];
  for (int i = 0; i < 16; i++) w[i] = ((uint32_t)p[4*i] << 24) | ((uint32_t)p[4*i+1] << 16) | ((uint32_t)p[4*i+2] << 8) | p[4*i+3];
  for (int i = 16; i < 80; i++) { uint32_t x = w[i-3] ^ w[i-8] ^ w[i-14] ^ w[i-16]; w[i] = (x << 1) | (x >> 31); }
  for (int i = 0; i < 80; i++) {
    uint32_t f, k;
    if (i < 20) { f = (b & c) | (~b & d); k = 0x5A827999; } else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1; }
    else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; } else { f = b ^ c ^ d; k = 0xCA62C1D6; }
    uint32_t t = ((a << 5) | (a >> 27)) + f + e + k + w[i]; e = d; d = c; c = (b << 30) | (b >> 2); b = a; a = t;
  }
  s[0] += a; s[1] += b; s[2] += c; s[3] += d; s[4] += e;
}
void fr_sha1(const uint8_t *in, uint32_t n, uint8_t out[20]) {
  uint32_t s[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 };
  uint32_t full = n / 64u; for (uint32_t i = 0; i < full; i++) sha1_block(s, in + 64u * i);
  uint8_t last[128]; uint32_t rem = n - full * 64u; memcpy(last, in + full * 64u, rem); int nb; sha_pad(last, rem, (uint64_t)n * 8u, &nb);
  for (int i = 0; i < nb; i++) sha1_block(s, last + 64 * i);
  for (int i = 0; i < 5; i++) { out[4*i] = (uint8_t)(s[i] >> 24); out[4*i+1] = (uint8_t)(s[i] >> 16); out[4*i+2] = (uint8_t)(s[i] >> 8); out[4*i+3] = (uint8_t)s[i]; }
}
typedef void (*hash_fn)(const uint8_t *, uint32_t, uint8_t *);
static void h_sha1(const uint8_t *i, uint32_t n, uint8_t *o) { fr_sha1(i, n, o); }
static void h_sha224(const uint8_t *i, uint32_t n, uint8_t *o) { uint8_t t[32]; fr_sha256(i, n, t, 1); memcpy(o, t, 28); }
static void h_sha256(const uint8_t *i, uint32_t n, uint8_t *o) { fr_sha256(i, n, o, 0); }
static HAL_StatusTypeDef hash_hmac(HASH_HandleTypeDef *h, hash_fn f, unsigned dlen, const uint8_t *in, uint32_t n, uint8_t *out) {
  uint8_t buf[64 + 1024], k[64], inner[32];                           /* on the caller's stack: two HMACs (a handle each, or main code and an interrupt) never share scratch */
  if (!h || !out || (n && !in) || n > 1024u || h->Init.KeySize > 0xFFFFu || (h->Init.KeySize && !h->Init.pKey)) return HAL_ERROR;
  memset(k, 0, 64);
  if (h->Init.KeySize > 64u) f(h->Init.pKey, h->Init.KeySize, k); else memcpy(k, h->Init.pKey, h->Init.KeySize);
  for (int i = 0; i < 64; i++) buf[i] = k[i] ^ 0x36u; memcpy(buf + 64, in, n); f(buf, 64u + n, inner);
  for (int i = 0; i < 64; i++) buf[i] = k[i] ^ 0x5Cu; memcpy(buf + 64, inner, dlen); f(buf, 64u + dlen, out);
  return HAL_OK;
}
__weak void HAL_HASH_MspInit(HASH_HandleTypeDef *h) { (void)h; }
HAL_StatusTypeDef HAL_HASH_Init(HASH_HandleTypeDef *h) { HAL_HASH_MspInit(h); h->State = HAL_HASH_STATE_READY; return HAL_OK; }
HAL_StatusTypeDef HAL_HASH_DeInit(HASH_HandleTypeDef *h) { (void)h; return HAL_OK; }
HAL_StatusTypeDef HAL_HASH_SHA1_Start(HASH_HandleTypeDef *h, uint8_t *in, uint32_t n, uint8_t *out, uint32_t t) { (void)h; (void)t; if (!out || (n && !in)) return HAL_ERROR; fr_sha1(in, n, out); return HAL_OK; }
HAL_StatusTypeDef HAL_HASHEx_SHA224_Start(HASH_HandleTypeDef *h, uint8_t *in, uint32_t n, uint8_t *out, uint32_t t) { (void)h; (void)t; if (!out || (n && !in)) return HAL_ERROR; h_sha224(in, n, out); return HAL_OK; }
HAL_StatusTypeDef HAL_HASHEx_SHA256_Start(HASH_HandleTypeDef *h, uint8_t *in, uint32_t n, uint8_t *out, uint32_t t) { (void)h; (void)t; if (!out || (n && !in)) return HAL_ERROR; fr_sha256(in, n, out, 0); return HAL_OK; }
HAL_StatusTypeDef HAL_HMAC_SHA1_Start(HASH_HandleTypeDef *h, uint8_t *in, uint32_t n, uint8_t *out, uint32_t t) { (void)t; return hash_hmac(h, h_sha1, 20, in, n, out); }
HAL_StatusTypeDef HAL_HMACEx_SHA224_Start(HASH_HandleTypeDef *h, uint8_t *in, uint32_t n, uint8_t *out, uint32_t t) { (void)t; return hash_hmac(h, h_sha224, 28, in, n, out); }
HAL_StatusTypeDef HAL_HMACEx_SHA256_Start(HASH_HandleTypeDef *h, uint8_t *in, uint32_t n, uint8_t *out, uint32_t t) { (void)t; return hash_hmac(h, h_sha256, 32, in, n, out); }
