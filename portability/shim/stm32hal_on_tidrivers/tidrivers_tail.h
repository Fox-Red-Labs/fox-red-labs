
/* ---- peripheral-specific pieces of this layer ---- */
#define __HAL_RCC_GPIOA_CLK_ENABLE() ((void)0)
#define __HAL_RCC_GPIOB_CLK_ENABLE() ((void)0)
#define ADC_CHANNEL_0 0u
#define ADC_CHANNEL_1 1u
#define ADC_CHANNEL_2 2u
#define ADC_CHANNEL_3 3u
#define ADC_CHANNEL_4 4u
#define ADC_CHANNEL_5 5u
#define ADC_CHANNEL_6 6u
#define ADC_CHANNEL_7 7u
#define ADC_CHANNEL_TEMPSENSOR 16u   /* the chip's temperature through the Temperature driver, in ADC counts of ST's 12-bit scale at 3.3 V with ST's 0.76 V and 2.5 mV per degree */
#define ADC_CHANNEL_VREFINT 17u      /* 1.2 V expressed in counts of VDDS */
#define ADC_CHANNEL_VBAT 18u         /* VDDS / 3, the chip's battery channel (the ADC driver's internal signal) */
#define HAL_ADCEx_Calibration_Start(h, ...) HAL_OK   /* no calibration step on this ADC */
#define HAL_ADC_GetState(h) ((h)->State)
#define __HAL_SPI_ENABLE(h)  ((void)(h))
#define __HAL_SPI_DISABLE(h) ((void)(h))
#define __HAL_TIM_ENABLE(h)             ((void)HAL_TIM_Base_Start(h))
#define __HAL_TIM_DISABLE(h)            ((void)HAL_TIM_Base_Stop(h))
#define __HAL_DMA_GET_COUNTER(h)    0u
#define __HAL_GPIO_EXTI_GET_FLAG(p)       (fr_exti_pending & (p) ? 1u : 0u)
#define __HAL_GPIO_EXTI_GET_IT(p)         (fr_exti_pending & (p) ? 1u : 0u)
#define __HAL_GPIO_EXTI_CLEAR_FLAG(p)     (fr_exti_pending &= ~(uint32_t)(p))
#define __HAL_GPIO_EXTI_CLEAR_IT(p)       (fr_exti_pending &= ~(uint32_t)(p))
extern volatile uint32_t fr_exti_pending;

/* handle types of blocks the MSPM0 layer has none for: random number generator and AES */
#define RNG ((void *)0)
#define CRYP ((void *)0)
typedef struct { void *Instance; volatile uint32_t State; } RNG_HandleTypeDef;
#define CRYP_AES_ECB 0x0u
#define CRYP_AES_GCM_GMAC 0x1u
#define CRYP_KEYSIZE_128B 128u
#define CRYP_KEYSIZE_256B 256u
typedef struct { uint32_t DataType, KeySize; uint32_t *pKey; uint32_t *pInitVect; uint32_t Algorithm; uint32_t *Header; uint32_t HeaderSize; uint32_t IvSize; } CRYP_InitTypeDef;
typedef struct { void *Instance; CRYP_InitTypeDef Init; volatile uint32_t State; uint8_t fr_tag[16]; } CRYP_HandleTypeDef;
HAL_StatusTypeDef HAL_RNG_Init(RNG_HandleTypeDef *h);
HAL_StatusTypeDef HAL_RNG_DeInit(RNG_HandleTypeDef *h);
HAL_StatusTypeDef HAL_RNG_GenerateRandomNumber(RNG_HandleTypeDef *h, uint32_t *r);
uint32_t HAL_RNG_GetRandomNumber(RNG_HandleTypeDef *h);
HAL_StatusTypeDef HAL_CRYP_Init(CRYP_HandleTypeDef *h);
HAL_StatusTypeDef HAL_CRYP_DeInit(CRYP_HandleTypeDef *h);
HAL_StatusTypeDef HAL_CRYP_Encrypt(CRYP_HandleTypeDef *h, uint32_t *in, uint16_t size, uint32_t *out, uint32_t timeout);
HAL_StatusTypeDef HAL_CRYP_Decrypt(CRYP_HandleTypeDef *h, uint32_t *in, uint16_t size, uint32_t *out, uint32_t timeout);
HAL_StatusTypeDef HAL_CRYPEx_AESGCM_GenerateAuthTAG(CRYP_HandleTypeDef *h, uint32_t *tag, uint32_t timeout);
#define HAL_I2C_ERROR_NONE 0u
#define HAL_I2C_ERROR_AF 4u
uint32_t fr_flash_base(void);
void fr_yield(void);
void fr_uart_close(UART_HandleTypeDef *h);
uint32_t fr_standby_count(int start);
int fr_temp_c(void);
int fr_temp_raw_q(void);
void fr_pwm_regs(uint32_t *tgt, uint32_t *cc);
void fr_exti_arm(int dio, unsigned bit);
int fr_dio(const GPIO_TypeDef *p, unsigned bit);
#undef FLASH_PAGE_SIZE
#define FLASH_PAGE_SIZE 2048u          /* the chip's flash sector; ST G0 is 2048, F4 sectors are 16 to 128 kB: use this macro, not a literal */
#define FLASH_TYPEPROGRAM_WORD 2u
#define FLASH_TYPEPROGRAM_HALFWORD 1u

/* ST's Nucleo examples call these directly; the GPIO block needs no clock enable here (guarded: the MSPM0 header defines the same names in newer revisions) */
#ifndef LED4_GPIO_CLK_ENABLE
#define LED1_GPIO_CLK_ENABLE() ((void)0)
#define LED2_GPIO_CLK_ENABLE() ((void)0)
#define LED3_GPIO_CLK_ENABLE() ((void)0)
#define LED4_GPIO_CLK_ENABLE() ((void)0)
#define LED1_GPIO_CLK_DISABLE() ((void)0)
#define LED2_GPIO_CLK_DISABLE() ((void)0)
#define LED3_GPIO_CLK_DISABLE() ((void)0)
#define LED4_GPIO_CLK_DISABLE() ((void)0)
#endif
#include "stm32_hal_compat.h"
#include "stm32_ll_mspm0.h"
#include "stm32_ll_names.h"   /* generated: the LL_ names this layer does not implement */
#include "stm32_hal_names.h"  /* last: every name the layer did not define itself, accepted with no effect */

#ifdef __cplusplus
}
#endif
#endif
