/*
    ChibiOS port to the TI AM13E230 (Cortex-M33). Written for this port.
    Licensed under the Apache License, Version 2.0; see hal_lld.h for the text.
*/

/**
 * @file    TI/AM13/hal_pal_lld.c
 * @brief   AM13E230 GPIO (PAL) low level driver code.
 */

#include "hal.h"

#if (HAL_USE_PAL == TRUE) || defined(__DOXYGEN__)

/* IOMUX register index of a pad: 32 per GPIO module. */
static uint32_t pincm_index(ioportid_t port, uint32_t pad) {

  return ((((uint32_t)port) - GPIO0_BASE) / 0x2000U) * 32U + pad;
}

/**
 * @brief   Sets the mode of the pads of a port selected by a mask.
 */
void _pal_lld_setgroupmode(ioportid_t port, ioportmask_t mask, iomode_t mode) {
  uint32_t pad;

  for (pad = 0U; pad < 32U; pad++) {
    uint32_t pincm, v;

    if ((mask & (1U << pad)) == 0U) {
      continue;
    }
    pincm = pincm_index(port, pad);

    /* Function 1 is GPIO on every pad; PC connects it to the pad. */
    v = IOMUX_PINCM_PC_CONNECTED | 1U;
    switch (mode) {
    case PAL_MODE_OUTPUT_PUSHPULL:
      /* The input path stays on so palReadPad() returns the level of the pad. */
      IOMUX->SECCFG.PINCM[pincm] = v | IOMUX_PINCM_INENA_ENABLE;
      port->DOESET31_0 = (1U << pad);
      break;
    case PAL_MODE_INPUT_PULLUP:
      port->DOECLR31_0 = (1U << pad);
      IOMUX->SECCFG.PINCM[pincm] = v | IOMUX_PINCM_INENA_ENABLE |
                                   IOMUX_PINCM_PIPU_ENABLE;
      break;
    case PAL_MODE_INPUT_PULLDOWN:
      port->DOECLR31_0 = (1U << pad);
      IOMUX->SECCFG.PINCM[pincm] = v | IOMUX_PINCM_INENA_ENABLE |
                                   IOMUX_PINCM_PIPD_ENABLE;
      break;
    case PAL_MODE_UNCONNECTED:
    case PAL_MODE_INPUT_ANALOG:
      port->DOECLR31_0 = (1U << pad);
      IOMUX->SECCFG.PINCM[pincm] = 1U;
      break;
    default: /* PAL_MODE_RESET, PAL_MODE_INPUT */
      port->DOECLR31_0 = (1U << pad);
      IOMUX->SECCFG.PINCM[pincm] = v | IOMUX_PINCM_INENA_ENABLE;
      break;
    }
  }
}

/**
 * @brief   GPIO low level initialization.
 * @note    Pin mux and the power of the GPIO modules come from the SysConfig
 *          code; this does not reset the modules, so pads already set up by
 *          it keep their configuration.
 */
void _pal_lld_init(void) {

  DL_GPIO_enablePower(GPIO0);
  DL_GPIO_enablePower(GPIO1);
  DL_GPIO_enablePower(GPIO2);
  DL_GPIO_enablePower(GPIO3);
}

#endif /* HAL_USE_PAL == TRUE */
