/* STM32 HAL on MSPM0: LPTIM on a low-power timer, DMA callback registration, and the small names ST's examples use that the
 * generated headers cannot supply (DMA channel names, I2C and WWDG constants). Included from stm32_hal_mspm0.h before the generated headers.
 * What each one does on the chip is in README.md ("LPTIM") and REGISTERS.md; every body is in stm32_hal_more.c. */
#ifndef STM32_HAL_MORE_H
#define STM32_HAL_MORE_H

#ifdef __cplusplus
extern "C" {
#endif

/* ---- DMA: more channel names and callback registration (the callbacks the DMA interrupt already calls) ---- */
#define DMA1_Channel6 ((DMA_Channel_TypeDef *)6)
#define DMA1_Channel7 ((DMA_Channel_TypeDef *)7)
#define DMA2_Channel1 ((DMA_Channel_TypeDef *)9)
#define DMA2_Channel2 ((DMA_Channel_TypeDef *)10)
#define DMA2_Channel3 ((DMA_Channel_TypeDef *)11)
#define DMA2_Channel4 ((DMA_Channel_TypeDef *)12)
#define DMA2_Channel5 ((DMA_Channel_TypeDef *)13)
#define DMA2_Channel6 ((DMA_Channel_TypeDef *)14)
#define DMA2_Channel7 ((DMA_Channel_TypeDef *)15)
#ifndef __MSPM33C321A__   /* the MSPM33C321A has these in stm32_hal_mpu_mspm33.h */
typedef enum { HAL_DMA_XFER_CPLT_CB_ID = 0, HAL_DMA_XFER_HALFCPLT_CB_ID = 1, HAL_DMA_XFER_ERROR_CB_ID = 2, HAL_DMA_XFER_ABORT_CB_ID = 3, HAL_DMA_XFER_ALL_CB_ID = 4 } HAL_DMA_CallbackIDTypeDef;
HAL_StatusTypeDef HAL_DMA_RegisterCallback(DMA_HandleTypeDef *h, HAL_DMA_CallbackIDTypeDef id, void (*cb)(DMA_HandleTypeDef *));
HAL_StatusTypeDef HAL_DMA_UnRegisterCallback(DMA_HandleTypeDef *h, HAL_DMA_CallbackIDTypeDef id);
#endif

/* The Cortex MPU calls and names are in stm32_hal_cortex.[ch]. */

/* ---- LPTIM: the low-power timer of ST's G0, L4 and U5 is a general-purpose timer clocked from LFCLK (32.768 kHz) ---- */
typedef enum { HAL_LPTIM_STATE_RESET = 0, HAL_LPTIM_STATE_READY = 1, HAL_LPTIM_STATE_BUSY = 2, HAL_LPTIM_STATE_TIMEOUT = 3, HAL_LPTIM_STATE_ERROR = 4 } HAL_LPTIM_StateTypeDef;
typedef struct __LPTIM_HandleTypeDef { LPTIM_TypeDef *Instance; LPTIM_InitTypeDef Init; HAL_LockTypeDef Lock; volatile HAL_LPTIM_StateTypeDef State; uint32_t fr_period; uint32_t fr_cmp; } LPTIM_HandleTypeDef;
HAL_StatusTypeDef HAL_LPTIM_Init(LPTIM_HandleTypeDef *h);
HAL_StatusTypeDef HAL_LPTIM_DeInit(LPTIM_HandleTypeDef *h);
void HAL_LPTIM_MspInit(LPTIM_HandleTypeDef *h);
void HAL_LPTIM_MspDeInit(LPTIM_HandleTypeDef *h);
HAL_StatusTypeDef HAL_LPTIM_PWM_Start(LPTIM_HandleTypeDef *h, uint32_t period, uint32_t pulse);
HAL_StatusTypeDef HAL_LPTIM_PWM_Start_IT(LPTIM_HandleTypeDef *h, uint32_t period, uint32_t pulse);
HAL_StatusTypeDef HAL_LPTIM_PWM_Stop(LPTIM_HandleTypeDef *h);
HAL_StatusTypeDef HAL_LPTIM_PWM_Stop_IT(LPTIM_HandleTypeDef *h);
HAL_StatusTypeDef HAL_LPTIM_OnePulse_Start(LPTIM_HandleTypeDef *h, uint32_t period, uint32_t pulse);
HAL_StatusTypeDef HAL_LPTIM_OnePulse_Start_IT(LPTIM_HandleTypeDef *h, uint32_t period, uint32_t pulse);
HAL_StatusTypeDef HAL_LPTIM_OnePulse_Stop(LPTIM_HandleTypeDef *h);
HAL_StatusTypeDef HAL_LPTIM_OnePulse_Stop_IT(LPTIM_HandleTypeDef *h);
HAL_StatusTypeDef HAL_LPTIM_SetOnce_Start(LPTIM_HandleTypeDef *h, uint32_t period, uint32_t pulse);
HAL_StatusTypeDef HAL_LPTIM_SetOnce_Start_IT(LPTIM_HandleTypeDef *h, uint32_t period, uint32_t pulse);
HAL_StatusTypeDef HAL_LPTIM_SetOnce_Stop(LPTIM_HandleTypeDef *h);
HAL_StatusTypeDef HAL_LPTIM_SetOnce_Stop_IT(LPTIM_HandleTypeDef *h);
HAL_StatusTypeDef HAL_LPTIM_TimeOut_Start(LPTIM_HandleTypeDef *h, uint32_t period, uint32_t timeout);
HAL_StatusTypeDef HAL_LPTIM_TimeOut_Start_IT(LPTIM_HandleTypeDef *h, uint32_t period, uint32_t timeout);
HAL_StatusTypeDef HAL_LPTIM_TimeOut_Stop(LPTIM_HandleTypeDef *h);
HAL_StatusTypeDef HAL_LPTIM_TimeOut_Stop_IT(LPTIM_HandleTypeDef *h);
HAL_StatusTypeDef HAL_LPTIM_Counter_Start(LPTIM_HandleTypeDef *h, uint32_t period);
HAL_StatusTypeDef HAL_LPTIM_Counter_Start_IT(LPTIM_HandleTypeDef *h, uint32_t period);
HAL_StatusTypeDef HAL_LPTIM_Counter_Stop(LPTIM_HandleTypeDef *h);
HAL_StatusTypeDef HAL_LPTIM_Counter_Stop_IT(LPTIM_HandleTypeDef *h);
uint32_t HAL_LPTIM_ReadCounter(LPTIM_HandleTypeDef *h);
uint32_t HAL_LPTIM_ReadAutoReload(LPTIM_HandleTypeDef *h);
uint32_t HAL_LPTIM_ReadCompare(LPTIM_HandleTypeDef *h);
void HAL_LPTIM_IRQHandler(LPTIM_HandleTypeDef *h);
void HAL_LPTIM_CompareMatchCallback(LPTIM_HandleTypeDef *h);
void HAL_LPTIM_AutoReloadMatchCallback(LPTIM_HandleTypeDef *h);
void HAL_LPTIM_TriggerCallback(LPTIM_HandleTypeDef *h);
void HAL_LPTIM_CompareWriteCallback(LPTIM_HandleTypeDef *h);
void HAL_LPTIM_AutoReloadWriteCallback(LPTIM_HandleTypeDef *h);
void HAL_LPTIM_DirectionUpCallback(LPTIM_HandleTypeDef *h);
void HAL_LPTIM_DirectionDownCallback(LPTIM_HandleTypeDef *h);
#define HAL_LPTIM_GetState(h) ((h)->State)
#define __HAL_LPTIM_RESET_HANDLE_STATE(h) ((h)->State = HAL_LPTIM_STATE_RESET)


/* ---- LL helper macros that are plain arithmetic: ST's LL headers give them a value; the generated names header would otherwise make them 0 ----
   Written against the constant names, not their values, so they hold whatever number the constant has. */
#ifndef __LL_ADC_DIGITAL_SCALE
#define __LL_ADC_DIGITAL_SCALE(res) (((res) == LL_ADC_RESOLUTION_12B) ? 4095u : ((res) == LL_ADC_RESOLUTION_10B) ? 1023u : ((res) == LL_ADC_RESOLUTION_8B) ? 255u : 63u)
#endif
#ifndef __LL_ADC_CALC_DATA_TO_VOLTAGE
#define __LL_ADC_CALC_DATA_TO_VOLTAGE(vref_mv, data, res) (((uint32_t)(data) * (uint32_t)(vref_mv)) / __LL_ADC_DIGITAL_SCALE(res))
#endif
#ifndef __LL_ADC_CONVERT_DATA_RESOLUTION
#define __LL_ADC_BITS_(res) (((res) == LL_ADC_RESOLUTION_12B) ? 12u : ((res) == LL_ADC_RESOLUTION_10B) ? 10u : ((res) == LL_ADC_RESOLUTION_8B) ? 8u : 6u)
#define __LL_ADC_CONVERT_DATA_RESOLUTION(data, from, to) (((to) >= (from)) ? (((uint32_t)(data)) << (__LL_ADC_BITS_(to) - __LL_ADC_BITS_(from))) : (((uint32_t)(data)) >> (__LL_ADC_BITS_(from) - __LL_ADC_BITS_(to))))
#endif
#ifndef __LL_DAC_DIGITAL_SCALE
#define __LL_DAC_DIGITAL_SCALE(res) (((res) == LL_DAC_RESOLUTION_12B) ? 4095u : 255u)
#endif
#ifndef __LL_DAC_CALC_VOLTAGE_TO_DATA
#define __LL_DAC_CALC_VOLTAGE_TO_DATA(vref_mv, vout_mv, res) (((uint32_t)(vout_mv) * __LL_DAC_DIGITAL_SCALE(res)) / (uint32_t)(vref_mv))
#endif

/* ---- UART: the interrupt forms of abort, and the half-duplex direction calls ---- */
HAL_StatusTypeDef HAL_UART_AbortReceive_IT(UART_HandleTypeDef *h);
HAL_StatusTypeDef HAL_UART_AbortTransmit_IT(UART_HandleTypeDef *h);
HAL_StatusTypeDef HAL_HalfDuplex_EnableReceiver(UART_HandleTypeDef *h);
HAL_StatusTypeDef HAL_HalfDuplex_EnableTransmitter(UART_HandleTypeDef *h);
void HAL_UART_AbortTransmitCpltCallback(UART_HandleTypeDef *h);

/* ---- small names ---- */
#ifndef SPI5
#define SPI5 SPI1      /* ST's SPI5 and SPI6 are further blocks; the layer has the one controller, as for SPI2 to SPI4 */
#endif
#ifndef SPI6
#define SPI6 SPI1
#endif
#define HAL_I2C_STATE_LISTEN 0x28u
#ifndef SVC_IRQn
#define SVC_IRQn SVCall_IRQn
#endif
#define WWDG_CFR_WDGTB_Pos 7u            /* the prescaler's place in ST's WWDG_PRESCALER_* values, so ST's shift arithmetic gives 2 to the power WDGTB */
#define WWDG_PRESCALER_1   (0u << WWDG_CFR_WDGTB_Pos)
#define WWDG_PRESCALER_2   (1u << WWDG_CFR_WDGTB_Pos)
#define WWDG_PRESCALER_4   (2u << WWDG_CFR_WDGTB_Pos)
#define WWDG_PRESCALER_8   (3u << WWDG_CFR_WDGTB_Pos)
#define WWDG_PRESCALER_16  (4u << WWDG_CFR_WDGTB_Pos)
#define WWDG_PRESCALER_32  (5u << WWDG_CFR_WDGTB_Pos)
#define WWDG_PRESCALER_64  (6u << WWDG_CFR_WDGTB_Pos)
#define WWDG_PRESCALER_128 (7u << WWDG_CFR_WDGTB_Pos)

#ifdef __cplusplus
}
#endif
#endif
