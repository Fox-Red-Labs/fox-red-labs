/* ST's crypto HAL on the MSPM33C321A: HAL_CRYP (AES ECB, CBC, CTR, GCM) on the chip's AES engine, HAL_RNG on its TRNG, HAL_HASH (SHA-1, SHA-224, SHA-256 and HMAC) in software.
   Included by stm32_hal_mspm0.h after the types it needs. Written against the call shapes of ST's L4, G4 and U5 CRYP drivers (key and IV as big-endian 32-bit words,
   Encrypt/Decrypt(h, in, size, out, timeout)); build with -DFR_CRYP_F4 for the F4 form (key and IV as byte pointers). Data and Size are bytes unless -DFR_CRYP_SIZE_WORDS (U5 default). */
#ifndef STM32_HAL_CRYP_MSPM33_H
#define STM32_HAL_CRYP_MSPM33_H
typedef struct { uint32_t unused; } CRYP_TypeDef;
#define CRYP ((CRYP_TypeDef *)AESADV_BASE)
#define AES  ((CRYP_TypeDef *)AESADV_BASE)
#define CRYP_DATATYPE_32B 0u
#define CRYP_DATATYPE_16B 1u
#define CRYP_DATATYPE_8B  2u
#define CRYP_DATATYPE_1B  3u
#define CRYP_KEYSIZE_128B 0u
#define CRYP_KEYSIZE_192B 1u        /* the chip's engine has no 192-bit key: Init returns HAL_ERROR */
#define CRYP_KEYSIZE_256B 2u
#define CRYP_AES_ECB      0u
#define CRYP_AES_CBC      1u
#define CRYP_AES_CTR      2u
#define CRYP_AES_GCM_GMAC 3u
#define CRYP_AES_CMAC     4u        /* not mapped: Init returns HAL_ERROR */
#define CRYP_AES_CCM      5u        /* not mapped: Init returns HAL_ERROR */
#define CRYP_DATAWIDTHUNIT_WORD 0u
#define CRYP_DATAWIDTHUNIT_BYTE 1u
#define CRYP_HEADERWIDTHUNIT_WORD 0u
#define CRYP_HEADERWIDTHUNIT_BYTE 1u
#define CRYP_KEYIVCONFIG_ALWAYS 0u
#define CRYP_KEYIVCONFIG_ONCE   1u
#define CRYP_KEYMODE_NORMAL 0u
#define CRYP_KEYMODE_WRAPPED 1u
#define CRYP_KEYSEL_NORMAL 0u
#define HAL_CRYP_STATE_RESET 0u
#define HAL_CRYP_STATE_READY 1u
#define HAL_CRYP_STATE_BUSY  2u
#define HAL_CRYP_ERROR_NONE 0u
typedef struct { uint32_t DataType, KeySize; void *pKey; void *pInitVect; uint32_t Algorithm; void *Header; uint32_t HeaderSize, HeaderWidthUnit, KeyIVConfigSkip, DataWidthUnit, KeyMode, KeySelect; } CRYP_InitTypeDef;
typedef CRYP_InitTypeDef CRYP_ConfigTypeDef;
typedef struct __CRYP_HandleTypeDef { CRYP_TypeDef *Instance; CRYP_InitTypeDef Init; volatile uint32_t State, ErrorCode; HAL_LockTypeDef Lock;
  uint8_t fr_tag[16]; uint8_t fr_tag_ok; uint32_t fr_ctr; } CRYP_HandleTypeDef;
HAL_StatusTypeDef HAL_CRYP_Init(CRYP_HandleTypeDef *h);
HAL_StatusTypeDef HAL_CRYP_DeInit(CRYP_HandleTypeDef *h);
HAL_StatusTypeDef HAL_CRYP_SetConfig(CRYP_HandleTypeDef *h, CRYP_ConfigTypeDef *c);
HAL_StatusTypeDef HAL_CRYP_GetConfig(CRYP_HandleTypeDef *h, CRYP_ConfigTypeDef *c);
void HAL_CRYP_MspInit(CRYP_HandleTypeDef *h);
void HAL_CRYP_MspDeInit(CRYP_HandleTypeDef *h);
HAL_StatusTypeDef HAL_CRYP_Encrypt(CRYP_HandleTypeDef *h, uint32_t *in, uint16_t size, uint32_t *out, uint32_t timeout);
HAL_StatusTypeDef HAL_CRYP_Decrypt(CRYP_HandleTypeDef *h, uint32_t *in, uint16_t size, uint32_t *out, uint32_t timeout);
HAL_StatusTypeDef HAL_CRYP_Encrypt_IT(CRYP_HandleTypeDef *h, uint32_t *in, uint16_t size, uint32_t *out);
HAL_StatusTypeDef HAL_CRYP_Decrypt_IT(CRYP_HandleTypeDef *h, uint32_t *in, uint16_t size, uint32_t *out);
HAL_StatusTypeDef HAL_CRYP_Encrypt_DMA(CRYP_HandleTypeDef *h, uint32_t *in, uint16_t size, uint32_t *out);
HAL_StatusTypeDef HAL_CRYP_Decrypt_DMA(CRYP_HandleTypeDef *h, uint32_t *in, uint16_t size, uint32_t *out);
HAL_StatusTypeDef HAL_CRYPEx_AESGCM_GenerateAuthTAG(CRYP_HandleTypeDef *h, uint32_t *tag, uint32_t timeout);
void HAL_CRYP_InCpltCallback(CRYP_HandleTypeDef *h);
void HAL_CRYP_OutCpltCallback(CRYP_HandleTypeDef *h);
void HAL_CRYP_ErrorCallback(CRYP_HandleTypeDef *h);
#define HAL_CRYP_GetState(h) ((h)->State)
#define HAL_CRYP_GetError(h) ((h)->ErrorCode)
/* F4 legacy calls: byte buffers, one call per mode */
HAL_StatusTypeDef HAL_CRYP_AESECB_Encrypt(CRYP_HandleTypeDef *h, uint8_t *in, uint16_t size, uint8_t *out, uint32_t timeout);
HAL_StatusTypeDef HAL_CRYP_AESECB_Decrypt(CRYP_HandleTypeDef *h, uint8_t *in, uint16_t size, uint8_t *out, uint32_t timeout);
HAL_StatusTypeDef HAL_CRYP_AESCBC_Encrypt(CRYP_HandleTypeDef *h, uint8_t *in, uint16_t size, uint8_t *out, uint32_t timeout);
HAL_StatusTypeDef HAL_CRYP_AESCBC_Decrypt(CRYP_HandleTypeDef *h, uint8_t *in, uint16_t size, uint8_t *out, uint32_t timeout);
HAL_StatusTypeDef HAL_CRYP_AESCTR_Encrypt(CRYP_HandleTypeDef *h, uint8_t *in, uint16_t size, uint8_t *out, uint32_t timeout);
HAL_StatusTypeDef HAL_CRYP_AESCTR_Decrypt(CRYP_HandleTypeDef *h, uint8_t *in, uint16_t size, uint8_t *out, uint32_t timeout);
HAL_StatusTypeDef HAL_CRYP_AESGCM_Encrypt(CRYP_HandleTypeDef *h, uint8_t *in, uint16_t size, uint8_t *out, uint32_t timeout);
HAL_StatusTypeDef HAL_CRYP_AESGCM_Decrypt(CRYP_HandleTypeDef *h, uint8_t *in, uint16_t size, uint8_t *out, uint32_t timeout);
/* the engine's own call, for code that is not ST's: one-shot AES on byte buffers. mode CRYP_AES_*; iv is 16 bytes (for GCM the 12-byte IV followed by 00 00 00 01);
   aad may be NULL; tag (16 bytes) may be NULL. Returns 0 on success. */
int fr_aes(uint32_t mode, int decrypt, const uint8_t *key, unsigned keylen, const uint8_t *iv, const uint8_t *in, uint8_t *out, uint32_t n, const uint8_t *aad, uint32_t aadn, uint8_t *tag);

/* ---- RNG on the TRNG ---- */
typedef struct { uint32_t unused; } RNG_TypeDef;
#define RNG ((RNG_TypeDef *)TRNG_BASE)
#define HAL_RNG_STATE_RESET 0u
#define HAL_RNG_STATE_READY 1u
#define HAL_RNG_STATE_BUSY  2u
#define HAL_RNG_STATE_TIMEOUT 3u
#define HAL_RNG_STATE_ERROR 4u
#define HAL_RNG_ERROR_NONE 0u
#define HAL_RNG_ERROR_TIMEOUT 4u
typedef struct { uint32_t ClockErrorDetection; } RNG_InitTypeDef;
typedef struct __RNG_HandleTypeDef { RNG_TypeDef *Instance; RNG_InitTypeDef Init; HAL_LockTypeDef Lock; volatile uint32_t State, ErrorCode; uint32_t RandomNumber; } RNG_HandleTypeDef;
HAL_StatusTypeDef HAL_RNG_Init(RNG_HandleTypeDef *h);
HAL_StatusTypeDef HAL_RNG_DeInit(RNG_HandleTypeDef *h);
void HAL_RNG_MspInit(RNG_HandleTypeDef *h);
void HAL_RNG_MspDeInit(RNG_HandleTypeDef *h);
HAL_StatusTypeDef HAL_RNG_GenerateRandomNumber(RNG_HandleTypeDef *h, uint32_t *out);
HAL_StatusTypeDef HAL_RNG_GenerateRandomNumber_IT(RNG_HandleTypeDef *h);
uint32_t HAL_RNG_GetRandomNumber(RNG_HandleTypeDef *h);
uint32_t HAL_RNG_ReadLastRandomNumber(RNG_HandleTypeDef *h);
void HAL_RNG_ReadyDataCallback(RNG_HandleTypeDef *h, uint32_t random32bit);
void HAL_RNG_ErrorCallback(RNG_HandleTypeDef *h);
void HAL_RNG_IRQHandler(RNG_HandleTypeDef *h);
#define HAL_RNG_GetState(h) ((h)->State)
#define HAL_RNG_GetError(h) ((h)->ErrorCode)

/* ---- HASH: SHA-1, SHA-224, SHA-256 and HMAC in software (the chip's SHA block is not used yet) ---- */
typedef struct { uint32_t unused; } HASH_TypeDef;
#define HASH ((HASH_TypeDef *)0x1)
typedef struct { uint32_t DataType; uint32_t KeySize; uint8_t *pKey; } HASH_InitTypeDef;
typedef struct __HASH_HandleTypeDef { HASH_TypeDef *Instance; HASH_InitTypeDef Init; volatile uint32_t State, ErrorCode; HAL_LockTypeDef Lock; } HASH_HandleTypeDef;
#define HASH_DATATYPE_32B 0u
#define HASH_DATATYPE_16B 1u
#define HASH_DATATYPE_8B  2u
#define HASH_DATATYPE_1B  3u
#define HAL_HASH_STATE_READY 1u
HAL_StatusTypeDef HAL_HASH_Init(HASH_HandleTypeDef *h);
HAL_StatusTypeDef HAL_HASH_DeInit(HASH_HandleTypeDef *h);
void HAL_HASH_MspInit(HASH_HandleTypeDef *h);
HAL_StatusTypeDef HAL_HASH_SHA1_Start(HASH_HandleTypeDef *h, uint8_t *in, uint32_t size, uint8_t *out, uint32_t timeout);
HAL_StatusTypeDef HAL_HASHEx_SHA224_Start(HASH_HandleTypeDef *h, uint8_t *in, uint32_t size, uint8_t *out, uint32_t timeout);
HAL_StatusTypeDef HAL_HASHEx_SHA256_Start(HASH_HandleTypeDef *h, uint8_t *in, uint32_t size, uint8_t *out, uint32_t timeout);
HAL_StatusTypeDef HAL_HMAC_SHA1_Start(HASH_HandleTypeDef *h, uint8_t *in, uint32_t size, uint8_t *out, uint32_t timeout);
HAL_StatusTypeDef HAL_HMACEx_SHA224_Start(HASH_HandleTypeDef *h, uint8_t *in, uint32_t size, uint8_t *out, uint32_t timeout);
HAL_StatusTypeDef HAL_HMACEx_SHA256_Start(HASH_HandleTypeDef *h, uint8_t *in, uint32_t size, uint8_t *out, uint32_t timeout);
/* the same calls with ST's other name forms */
#define HAL_HASH_SHA256_Start HAL_HASHEx_SHA256_Start
#define HAL_HASH_SHA224_Start HAL_HASHEx_SHA224_Start
#define HAL_HMAC_SHA256_Start HAL_HMACEx_SHA256_Start
#define HAL_HMAC_SHA224_Start HAL_HMACEx_SHA224_Start
/* the software hashes themselves, for code that is not ST's */
void fr_sha256(const uint8_t *in, uint32_t n, uint8_t out[32], int is224);
void fr_sha1(const uint8_t *in, uint32_t n, uint8_t out[20]);
#endif
