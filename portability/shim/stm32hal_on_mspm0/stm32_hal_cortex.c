/* ST's Cortex MPU HAL over the ARMv6-M MPU registers (RNR, RBAR, RASR). One region per call; ST's own code does the same. */
#include "stm32_hal_mspm0.h"

#ifndef __MSPM33C321A__   /* the MSPM33C321A: HAL_MPU_* are in stm32_hal_mpu_mspm33.inc (ARMv8-M, proven on the board) */
#if defined(__MPU_PRESENT) && (__MPU_PRESENT == 1U) && defined(MPU_RASR_ENABLE_Msk)   /* ARMv6-M and v7-M MPU; the M33 MPU (v8) has RBAR and RLAR instead */
void HAL_MPU_Disable(void) { __DMB(); MPU->CTRL = 0U; }
void HAL_MPU_Enable(uint32_t MPU_Control) { MPU->CTRL = MPU_Control | 1U; __DSB(); __ISB(); }
void HAL_MPU_ConfigRegion(MPU_Region_InitTypeDef *p) {
  MPU->RNR = p->Number;
  if (p->Enable == MPU_REGION_ENABLE) {
    MPU->RBAR = p->BaseAddress & ~0xFFu;
    MPU->RASR = ((uint32_t)p->DisableExec << 28) | ((uint32_t)p->AccessPermission << 24) | ((uint32_t)p->TypeExtField << 19) |
                ((uint32_t)p->IsShareable << 18) | ((uint32_t)p->IsCacheable << 17) | ((uint32_t)p->IsBufferable << 16) |
                ((uint32_t)p->SubRegionDisable << 8) | ((uint32_t)p->Size << 1) | 1U;
  } else {
    MPU->RASR = 0U;
  }
}
#else
void HAL_MPU_Disable(void) { }
void HAL_MPU_Enable(uint32_t MPU_Control) { (void)MPU_Control; }
void HAL_MPU_ConfigRegion(MPU_Region_InitTypeDef *p) { (void)p; }
#endif
#endif

HAL_StatusTypeDef HAL_PWREx_EnableOverDrive(void) { return HAL_OK; }
HAL_StatusTypeDef HAL_PWREx_DisableOverDrive(void) { return HAL_OK; }

void SCB_EnableICache(void) { } void SCB_DisableICache(void) { } void SCB_InvalidateICache(void) { }
void SCB_EnableDCache(void) { } void SCB_DisableDCache(void) { } void SCB_CleanDCache(void) { } void SCB_InvalidateDCache(void) { } void SCB_CleanInvalidateDCache(void) { }
void SCB_CleanDCache_by_Addr(uint32_t *addr, int32_t dsize) { (void)addr; (void)dsize; }
void SCB_InvalidateDCache_by_Addr(uint32_t *addr, int32_t dsize) { (void)addr; (void)dsize; }
void SCB_CleanInvalidateDCache_by_Addr(uint32_t *addr, int32_t dsize) { (void)addr; (void)dsize; }
