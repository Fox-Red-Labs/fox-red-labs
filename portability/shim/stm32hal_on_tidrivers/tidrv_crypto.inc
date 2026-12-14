/* HAL_RNG_* on the TI Drivers TRNG; HAL_CRYP_* on AESECB and AESGCM (the HSM engine on the CC27xx).
 * The handle types are this layer's: ST's STM32 parts in the corpus have neither block. A key is the pointer in Init.pKey, KeySize 128 or 256 bits. */
#include <ti/drivers/TRNG.h>
#include <ti/drivers/AESECB.h>
#include <ti/drivers/AESGCM.h>
#include <ti/drivers/cryptoutils/cryptokey/CryptoKeyPlaintext.h>
#if (DeviceFamily_PARENT == DeviceFamily_PARENT_CC27XX)
#define CryptoKeyPlaintext_initKey CryptoKeyPlaintextHSM_initKey
#endif
static TRNG_Handle g_trng;
static const uint8_t ti_trng_idx[] = { FR_TI_TRNG_LIST };
__weak void HAL_RNG_MspInit(RNG_HandleTypeDef *h) { (void)h; }
HAL_StatusTypeDef HAL_RNG_Init(RNG_HandleTypeDef *h) {
  if (!FR_N_TRNG) return HAL_ERROR;
  HAL_RNG_MspInit(h); TRNG_init();
  if (!g_trng) g_trng = TRNG_open(ti_trng_idx[0], NULL);
  h->State = g_trng ? 1u : 0u; return g_trng ? HAL_OK : HAL_ERROR;
}
HAL_StatusTypeDef HAL_RNG_DeInit(RNG_HandleTypeDef *h) { if (g_trng) { TRNG_close(g_trng); g_trng = NULL; } h->State = 0; return HAL_OK; }
HAL_StatusTypeDef HAL_RNG_GenerateRandomNumber(RNG_HandleTypeDef *h, uint32_t *r) {
  (void)h; if (!g_trng) return HAL_ERROR;
  return TRNG_getRandomBytes(g_trng, r, 4) == TRNG_STATUS_SUCCESS ? HAL_OK : HAL_ERROR;
}
uint32_t HAL_RNG_GetRandomNumber(RNG_HandleTypeDef *h) { uint32_t v = 0; (void)HAL_RNG_GenerateRandomNumber(h, &v); return v; }
static AESECB_Handle g_ecb; static AESGCM_Handle g_gcm;
static const uint8_t ti_ecb_idx[] = { FR_TI_AESECB_LIST }, ti_gcm_idx[] = { FR_TI_AESGCM_LIST };
__weak void HAL_CRYP_MspInit(CRYP_HandleTypeDef *h) { (void)h; }
HAL_StatusTypeDef HAL_CRYP_Init(CRYP_HandleTypeDef *h) {
  HAL_CRYP_MspInit(h);
  if (h->Init.Algorithm == CRYP_AES_ECB) { if (!FR_N_AESECB) return HAL_ERROR; AESECB_init(); if (!g_ecb) { AESECB_Params p; AESECB_Params_init(&p); p.returnBehavior = AESECB_RETURN_BEHAVIOR_POLLING; g_ecb = AESECB_open(ti_ecb_idx[0], &p); } if (!g_ecb) return HAL_ERROR; }
  else if (h->Init.Algorithm == CRYP_AES_GCM_GMAC) { if (!FR_N_AESGCM) return HAL_ERROR; AESGCM_init(); if (!g_gcm) { AESGCM_Params p; AESGCM_Params_init(&p); p.returnBehavior = AESGCM_RETURN_BEHAVIOR_POLLING; g_gcm = AESGCM_open(ti_gcm_idx[0], &p); } if (!g_gcm) return HAL_ERROR; }
  else return HAL_ERROR;
  h->State = 1u; return HAL_OK;
}
HAL_StatusTypeDef HAL_CRYP_DeInit(CRYP_HandleTypeDef *h) { h->State = 0; return HAL_OK; }
static HAL_StatusTypeDef cryp_run(CRYP_HandleTypeDef *h, uint8_t *in, uint16_t size, uint8_t *out, int enc) {
  CryptoKey key; uint16_t klen = h->Init.KeySize == CRYP_KEYSIZE_256B ? 32u : 16u;
  CryptoKeyPlaintext_initKey(&key, (uint8_t *)h->Init.pKey, klen);
  if (h->Init.Algorithm == CRYP_AES_ECB) {
    AESECB_Operation op; AESECB_Operation_init(&op); op.key = &key; op.input = in; op.output = out; op.inputLength = size;
    return (enc ? AESECB_oneStepEncrypt(g_ecb, &op) : AESECB_oneStepDecrypt(g_ecb, &op)) == AESECB_STATUS_SUCCESS ? HAL_OK : HAL_ERROR;
  }
  AESGCM_OneStepOperation op; AESGCM_OneStepOperation_init(&op);
  op.key = &key; op.aad = (uint8_t *)h->Init.Header; op.aadLength = (size_t)h->Init.HeaderSize; op.input = in; op.output = out; op.inputLength = size;
  op.iv = (uint8_t *)h->Init.pInitVect; op.ivLength = h->Init.IvSize ? (uint8_t)h->Init.IvSize : 12u; op.mac = h->fr_tag; op.macLength = 16u;
  return (enc ? AESGCM_oneStepEncrypt(g_gcm, &op) : AESGCM_oneStepDecrypt(g_gcm, &op)) == AESGCM_STATUS_SUCCESS ? HAL_OK : HAL_ERROR;
}
HAL_StatusTypeDef HAL_CRYP_Encrypt(CRYP_HandleTypeDef *h, uint32_t *in, uint16_t size, uint32_t *out, uint32_t to) { (void)to; return cryp_run(h, (uint8_t *)in, size, (uint8_t *)out, 1); }
HAL_StatusTypeDef HAL_CRYP_Decrypt(CRYP_HandleTypeDef *h, uint32_t *in, uint16_t size, uint32_t *out, uint32_t to) { (void)to; return cryp_run(h, (uint8_t *)in, size, (uint8_t *)out, 0); }
HAL_StatusTypeDef HAL_CRYPEx_AESGCM_GenerateAuthTAG(CRYP_HandleTypeDef *h, uint32_t *tag, uint32_t to) { (void)to; memcpy(tag, h->fr_tag, 16); return HAL_OK; }
