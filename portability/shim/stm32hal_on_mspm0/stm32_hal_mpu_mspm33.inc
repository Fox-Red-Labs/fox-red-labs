/* HAL_MPU_* on the ARMv8-M MPU through CMSIS (mpu_armv8.h), and HAL_DMA_RegisterCallback. Included by stm32_hal_mspm33.inc.
   Mapping: size 2^(n+1) bytes from the base address (a base that is not a multiple of the size is rounded down to 32 bytes: the M33 has no size alignment rule);
   AccessPermission 1 (privileged read-write) and 5 (privileged read-only) keep unprivileged code out; 3 is read-write for all; 6 is read-only for all;
   2 (privileged read-write, unprivileged read-only) has no ARMv8-M form and becomes privileged read-write with no unprivileged access; 0 (no access) has none either and becomes privileged read-only;
   TEX, sub-region disable and the number of regions above what the chip has (8) are ignored or refused. Attributes: cacheable maps to write-back normal memory, otherwise device memory
   for peripheral addresses and non-cacheable normal memory for the rest. */
void HAL_MPU_Disable(void) { ARM_MPU_Disable(); }
void HAL_MPU_Enable(uint32_t control) { ARM_MPU_Enable(control & 7u); }
void HAL_MPU_ConfigRegion(MPU_Region_InitTypeDef *m) {
  if (m->Number >= 8u) return;
  if (!m->Enable) { ARM_MPU_ClrRegion(m->Number); return; }
  ARM_MPU_SetMemAttr(0, ARM_MPU_ATTR(ARM_MPU_ATTR_MEMORY_(1, 1, 1, 1), ARM_MPU_ATTR_MEMORY_(1, 1, 1, 1)));      /* 0: normal, write-back */
  ARM_MPU_SetMemAttr(1, ARM_MPU_ATTR_DEVICE_nGnRE);                                                              /* 1: device */
  ARM_MPU_SetMemAttr(2, ARM_MPU_ATTR(ARM_MPU_ATTR_NON_CACHEABLE, ARM_MPU_ATTR_NON_CACHEABLE));                   /* 2: normal, non-cacheable */
  if (m->Size < 4u || m->Size > 31u) return;                                         /* ST's sizes are 32 bytes (4) to 4 GB (31); the shift below is only defined inside that range */
  uint64_t size = 1ull << ((uint32_t)m->Size + 1u);
  uint32_t base = m->BaseAddress & ~31u; uint64_t end = (uint64_t)base + size - 1u;
  uint32_t limit = end > 0xFFFFFFFFull ? 0xFFFFFFFFu : (uint32_t)end;               /* a region that runs past the top of the address space stops at it */
  uint32_t ap = m->AccessPermission & 7u, ro, np;
  switch (ap) { case 1: ro = 0; np = 0; break; case 2: ro = 0; np = 0; break; case 3: ro = 0; np = 1; break; case 5: ro = 1; np = 0; break; case 6: case 7: ro = 1; np = 1; break; default: ro = 1; np = 0; break; }
  uint32_t attr = m->IsCacheable ? 0u : (base >= 0x40000000u ? 1u : 2u);
  ARM_MPU_SetRegion(m->Number, ARM_MPU_RBAR(base, m->IsShareable ? ARM_MPU_SH_INNER : ARM_MPU_SH_NON, ro, np, m->DisableExec ? 1u : 0u), ARM_MPU_RLAR(limit, attr));
}
HAL_StatusTypeDef HAL_DMA_RegisterCallback(DMA_HandleTypeDef *h, HAL_DMA_CallbackIDTypeDef id, void (*cb)(DMA_HandleTypeDef *)) {
  switch (id) { case HAL_DMA_XFER_CPLT_CB_ID: h->XferCpltCallback = cb; break; case HAL_DMA_XFER_HALFCPLT_CB_ID: h->XferHalfCpltCallback = cb; break;
    case HAL_DMA_XFER_ERROR_CB_ID: h->XferErrorCallback = cb; break; case HAL_DMA_XFER_ABORT_CB_ID: h->XferAbortCallback = cb; break; default: return HAL_ERROR; }
  return HAL_OK;
}
HAL_StatusTypeDef HAL_DMA_UnRegisterCallback(DMA_HandleTypeDef *h, HAL_DMA_CallbackIDTypeDef id) {
  if (id == HAL_DMA_XFER_ALL_CB_ID) { h->XferCpltCallback = h->XferHalfCpltCallback = h->XferErrorCallback = h->XferAbortCallback = 0; return HAL_OK; }
  return HAL_DMA_RegisterCallback(h, id, 0);
}
