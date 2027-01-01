/*
    ChibiOS port to the TI MSPM0G518x (Cortex-M0+). Written for this port.
    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0

    Unless required by applicable law or agreed to in writing, software
    distributed under the License is distributed on an "AS IS" BASIS,
    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
    See the License for the specific language governing permissions and
    limitations under the License.
*/

/**
 * @file    TI/MSPM0/hal_pal_lld.c
 * @brief   MSPM0G518x GPIO (PAL) low level driver code.
 */
#include "hal.h"
#include "mspm0_pincm.h"

#if (HAL_USE_PAL == TRUE) || defined(__DOXYGEN__)

static const uint8_t pincm_a[32] = MSPM0_PINCM_GPIOA_TABLE;
static const uint8_t pincm_b[32] = MSPM0_PINCM_GPIOB_TABLE;

/**
 * @brief   Sets the mode of the pads of a port selected by a mask.
 * @note    Pads with no pin on the package are skipped.
 */
void _pal_lld_setgroupmode(ioportid_t port, ioportmask_t mask, iomode_t mode) {
  const uint8_t *tab = (port == MSPM0_GPIOA) ? pincm_a : pincm_b;
  uint32_t pad;

  for (pad = 0U; pad < 32U; pad++) {
    uint32_t pincm, v;

    if ((mask & (1U << pad)) == 0U) {
      continue;
    }
    pincm = tab[pad];
    if (pincm == MSPM0_PINCM_NONE) {
      continue;
    }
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
 *          code; this does not reset the modules.
 */
void _pal_lld_init(void) {
  DL_GPIO_enablePower(GPIOA);
  DL_GPIO_enablePower(GPIOB);
  /* 4 ULPCLK cycles before a register write is kept: 8 CPU cycles at 80/40 MHz. */
  delay_cycles(16U);
}

#endif /* HAL_USE_PAL == TRUE */
