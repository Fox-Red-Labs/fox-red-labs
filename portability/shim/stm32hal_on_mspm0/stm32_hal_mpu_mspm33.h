/* ST's MPU HAL (HAL_MPU_*) on the Cortex-M33's ARMv8-M MPU, and HAL_DMA_RegisterCallback. Included by stm32_hal_mspm0.h for the MSPM33C321A.
   ST's Cortex-M0+ and M4 regions are base address, size 2^(n+1), access permission 0 to 7, execute-never, TEX/C/B/S; the M33 has base and limit plus an access
   field with read-only and unprivileged bits, and a memory-attribute table. The mapping and what does not map are in stm32_hal_mpu_mspm33.inc. */
#ifndef STM32_HAL_MPU_MSPM33_H
#define STM32_HAL_MPU_MSPM33_H
#define MPU_REGION_ENABLE  1u
#define MPU_REGION_DISABLE 0u
#define MPU_REGION_NUMBER0 0u
#define MPU_REGION_NUMBER1 1u
#define MPU_REGION_NUMBER2 2u
#define MPU_REGION_NUMBER3 3u
#define MPU_REGION_NUMBER4 4u
#define MPU_REGION_NUMBER5 5u
#define MPU_REGION_NUMBER6 6u
#define MPU_REGION_NUMBER7 7u
#define MPU_INSTRUCTION_ACCESS_ENABLE  0u
#define MPU_INSTRUCTION_ACCESS_DISABLE 1u
#define MPU_ACCESS_NOT_SHAREABLE 0u
#define MPU_ACCESS_SHAREABLE     1u
#define MPU_ACCESS_NOT_CACHEABLE 0u
#define MPU_ACCESS_CACHEABLE     1u
#define MPU_ACCESS_NOT_BUFFERABLE 0u
#define MPU_ACCESS_BUFFERABLE    1u
#define MPU_TEX_LEVEL0 0u
#define MPU_TEX_LEVEL1 1u
#define MPU_TEX_LEVEL2 2u
#define MPU_REGION_NO_ACCESS   0x00u
#define MPU_REGION_PRIV_RW     0x01u
#define MPU_REGION_PRIV_RW_URO 0x02u
#define MPU_REGION_FULL_ACCESS 0x03u
#define MPU_REGION_PRIV_RO     0x05u
#define MPU_REGION_PRIV_RO_URO 0x06u
#define MPU_REGION_SIZE_32B   0x04u
#define MPU_REGION_SIZE_64B   0x05u
#define MPU_REGION_SIZE_128B  0x06u
#define MPU_REGION_SIZE_256B  0x07u
#define MPU_REGION_SIZE_512B  0x08u
#define MPU_REGION_SIZE_1KB   0x09u
#define MPU_REGION_SIZE_2KB   0x0Au
#define MPU_REGION_SIZE_4KB   0x0Bu
#define MPU_REGION_SIZE_8KB   0x0Cu
#define MPU_REGION_SIZE_16KB  0x0Du
#define MPU_REGION_SIZE_32KB  0x0Eu
#define MPU_REGION_SIZE_64KB  0x0Fu
#define MPU_REGION_SIZE_128KB 0x10u
#define MPU_REGION_SIZE_256KB 0x11u
#define MPU_REGION_SIZE_512KB 0x12u
#define MPU_REGION_SIZE_1MB   0x13u
#define MPU_REGION_SIZE_2MB   0x14u
#define MPU_REGION_SIZE_4MB   0x15u
#define MPU_REGION_SIZE_8MB   0x16u
#define MPU_REGION_SIZE_16MB  0x17u
#define MPU_REGION_SIZE_32MB  0x18u
#define MPU_REGION_SIZE_64MB  0x19u
#define MPU_REGION_SIZE_128MB 0x1Au
#define MPU_REGION_SIZE_256MB 0x1Bu
#define MPU_REGION_SIZE_512MB 0x1Cu
#define MPU_REGION_SIZE_1GB   0x1Du
#define MPU_REGION_SIZE_2GB   0x1Eu
#define MPU_REGION_SIZE_4GB   0x1Fu
#define MPU_HFNMI_PRIVDEF_NONE 0x00u
#define MPU_HARDFAULT_NMI      0x02u
#define MPU_PRIVILEGED_DEFAULT 0x04u
#define MPU_HFNMI_PRIVDEF      0x06u
typedef struct { uint8_t Enable, Number; uint32_t BaseAddress; uint8_t Size, SubRegionDisable, TypeExtField, AccessPermission, DisableExec, IsShareable, IsCacheable, IsBufferable; } MPU_Region_InitTypeDef;
void HAL_MPU_Enable(uint32_t control);
void HAL_MPU_Disable(void);
void HAL_MPU_ConfigRegion(MPU_Region_InitTypeDef *init);
typedef enum { HAL_DMA_XFER_CPLT_CB_ID = 0, HAL_DMA_XFER_HALFCPLT_CB_ID = 1, HAL_DMA_XFER_ERROR_CB_ID = 2, HAL_DMA_XFER_ABORT_CB_ID = 3, HAL_DMA_XFER_ALL_CB_ID = 4 } HAL_DMA_CallbackIDTypeDef;
struct __DMA_HandleTypeDef;
HAL_StatusTypeDef HAL_DMA_RegisterCallback(struct __DMA_HandleTypeDef *h, HAL_DMA_CallbackIDTypeDef id, void (*cb)(struct __DMA_HandleTypeDef *));
HAL_StatusTypeDef HAL_DMA_UnRegisterCallback(struct __DMA_HandleTypeDef *h, HAL_DMA_CallbackIDTypeDef id);
#endif
