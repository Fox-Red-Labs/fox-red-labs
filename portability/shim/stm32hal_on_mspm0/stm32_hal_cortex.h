/* Cortex-related HAL calls the middleware examples make. The MPU part (HAL_MPU_Enable, HAL_MPU_Disable, HAL_MPU_ConfigRegion, MPU_Region_InitTypeDef) is over the Cortex-M0+ MPU of the MSPM0 G-series
 * (ARMv6-M, eight regions). The names and values are those of ST's STM32G0 HAL, which has the same MPU. Included before stm32_hal_names.h. */
#ifndef STM32_HAL_MPU_H
#define STM32_HAL_MPU_H
#include <stdint.h>
#ifndef __MSPM33C321A__   /* the MSPM33C321A has an ARMv8-M MPU: stm32_hal_mpu_mspm33.h (proven on the board) owns these names */
typedef struct {
  uint8_t Enable; uint8_t Number; uint32_t BaseAddress; uint8_t Size; uint8_t SubRegionDisable; uint8_t TypeExtField;
  uint8_t AccessPermission; uint8_t DisableExec; uint8_t IsShareable; uint8_t IsCacheable; uint8_t IsBufferable;
} MPU_Region_InitTypeDef;
#define MPU_HFNMI_PRIVDEF_NONE 0x00000000U
#define MPU_HARDFAULT_NMI      (0x2U)       /* MPU_CTRL_HFNMIENA */
#define MPU_PRIVILEGED_DEFAULT (0x4U)       /* MPU_CTRL_PRIVDEFENA */
#define MPU_HFNMI_PRIVDEF      (0x6U)
#define MPU_REGION_ENABLE  ((uint8_t)0x01)
#define MPU_REGION_DISABLE ((uint8_t)0x00)
#define MPU_INSTRUCTION_ACCESS_ENABLE  ((uint8_t)0x00)
#define MPU_INSTRUCTION_ACCESS_DISABLE ((uint8_t)0x01)
#define MPU_ACCESS_SHAREABLE      ((uint8_t)0x01)
#define MPU_ACCESS_NOT_SHAREABLE  ((uint8_t)0x00)
#define MPU_ACCESS_CACHEABLE      ((uint8_t)0x01)
#define MPU_ACCESS_NOT_CACHEABLE  ((uint8_t)0x00)
#define MPU_ACCESS_BUFFERABLE     ((uint8_t)0x01)
#define MPU_ACCESS_NOT_BUFFERABLE ((uint8_t)0x00)
#define MPU_TEX_LEVEL0 ((uint8_t)0x00)
#define MPU_TEX_LEVEL1 ((uint8_t)0x01)
#define MPU_TEX_LEVEL2 ((uint8_t)0x02)
#define MPU_REGION_SIZE_256B ((uint8_t)0x07)
#define MPU_REGION_SIZE_512B ((uint8_t)0x08)
#define MPU_REGION_SIZE_1KB ((uint8_t)0x09)
#define MPU_REGION_SIZE_2KB ((uint8_t)0x0A)
#define MPU_REGION_SIZE_4KB ((uint8_t)0x0B)
#define MPU_REGION_SIZE_8KB ((uint8_t)0x0C)
#define MPU_REGION_SIZE_16KB ((uint8_t)0x0D)
#define MPU_REGION_SIZE_32KB ((uint8_t)0x0E)
#define MPU_REGION_SIZE_64KB ((uint8_t)0x0F)
#define MPU_REGION_SIZE_128KB ((uint8_t)0x10)
#define MPU_REGION_SIZE_256KB ((uint8_t)0x11)
#define MPU_REGION_SIZE_512KB ((uint8_t)0x12)
#define MPU_REGION_SIZE_1MB ((uint8_t)0x13)
#define MPU_REGION_SIZE_2MB ((uint8_t)0x14)
#define MPU_REGION_SIZE_4MB ((uint8_t)0x15)
#define MPU_REGION_SIZE_8MB ((uint8_t)0x16)
#define MPU_REGION_SIZE_16MB ((uint8_t)0x17)
#define MPU_REGION_SIZE_32MB ((uint8_t)0x18)
#define MPU_REGION_SIZE_64MB ((uint8_t)0x19)
#define MPU_REGION_SIZE_128MB ((uint8_t)0x1A)
#define MPU_REGION_SIZE_256MB ((uint8_t)0x1B)
#define MPU_REGION_SIZE_512MB ((uint8_t)0x1C)
#define MPU_REGION_SIZE_1GB ((uint8_t)0x1D)
#define MPU_REGION_SIZE_2GB ((uint8_t)0x1E)
#define MPU_REGION_SIZE_4GB ((uint8_t)0x1F)
#define MPU_REGION_NO_ACCESS    ((uint8_t)0x00)
#define MPU_REGION_PRIV_RW      ((uint8_t)0x01)
#define MPU_REGION_PRIV_RW_URO  ((uint8_t)0x02)
#define MPU_REGION_FULL_ACCESS  ((uint8_t)0x03)
#define MPU_REGION_PRIV_RO      ((uint8_t)0x05)
#define MPU_REGION_PRIV_RO_URO  ((uint8_t)0x06)
#define MPU_REGION_NUMBER0 ((uint8_t)0x00)
#define MPU_REGION_NUMBER1 ((uint8_t)0x01)
#define MPU_REGION_NUMBER2 ((uint8_t)0x02)
#define MPU_REGION_NUMBER3 ((uint8_t)0x03)
#define MPU_REGION_NUMBER4 ((uint8_t)0x04)
#define MPU_REGION_NUMBER5 ((uint8_t)0x05)
#define MPU_REGION_NUMBER6 ((uint8_t)0x06)
#define MPU_REGION_NUMBER7 ((uint8_t)0x07)
void HAL_MPU_Enable(uint32_t MPU_Control);
void HAL_MPU_Disable(void);
void HAL_MPU_ConfigRegion(MPU_Region_InitTypeDef *MPU_Init);
#endif
/* STM32F7 over-drive: the MSPM0 has no such mode, the clock is already at its one setting, so the calls succeed and do nothing */
HAL_StatusTypeDef HAL_PWREx_EnableOverDrive(void);
HAL_StatusTypeDef HAL_PWREx_DisableOverDrive(void);
/* Cortex-M7 cache control, called by ST's STM32F7 examples (CPU_CACHE_Enable): the Cortex-M0+ has no caches, so these do nothing */
void SCB_EnableICache(void); void SCB_DisableICache(void); void SCB_InvalidateICache(void);
void SCB_EnableDCache(void); void SCB_DisableDCache(void); void SCB_CleanDCache(void); void SCB_InvalidateDCache(void); void SCB_CleanInvalidateDCache(void);
void SCB_CleanDCache_by_Addr(uint32_t *addr, int32_t dsize); void SCB_InvalidateDCache_by_Addr(uint32_t *addr, int32_t dsize); void SCB_CleanInvalidateDCache_by_Addr(uint32_t *addr, int32_t dsize);
#endif
