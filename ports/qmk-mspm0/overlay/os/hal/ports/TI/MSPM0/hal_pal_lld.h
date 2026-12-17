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
 * @file    TI/MSPM0/hal_pal_lld.h
 * @brief   MSPM0G518x GPIO (PAL) low level driver header.
 *
 * Two 32-pad modules, GPIOA and GPIOB. A line is the module's base address
 * (0x2000 aligned) plus the pad number. The IOMUX register of a pad is found
 * through a table made from the SDK's device header (mspm0_pincm.h).
 */
#ifndef HAL_PAL_LLD_H
#define HAL_PAL_LLD_H

#if (HAL_USE_PAL == TRUE) || defined(__DOXYGEN__)

#include <ti/driverlib/driverlib.h>

#define PAL_NEW_INIT
#define PAL_IOPORTS_WIDTH           32U
#define PAL_WHOLE_PORT              ((ioportmask_t)0xFFFFFFFFU)

typedef GPIO_Regs mspm0_gpio_t;

#define MSPM0_GPIOA                 ((mspm0_gpio_t *)GPIOA_BASE)
#define MSPM0_GPIOB                 ((mspm0_gpio_t *)GPIOB_BASE)

#define PAL_LINE(port, pad)         ((ioline_t)((uint32_t)(port)) | (uint32_t)(pad))
#define PAL_PORT(line)              ((mspm0_gpio_t *)(((uint32_t)(line)) & 0xFFFFFFE0U))
#define PAL_PAD(line)               ((uint32_t)((uint32_t)(line) & 0x0000001FU))
#define PAL_NOLINE                  0U

typedef struct {
  uint32_t                  dummy;      /* no initial pad configuration */
} PALConfig;

typedef uint32_t            ioportmask_t;
typedef uint32_t            iomode_t;
typedef uint32_t            ioline_t;
typedef mspm0_gpio_t        *ioportid_t;
typedef uint32_t            iopadid_t;

#define IOPORT1                     MSPM0_GPIOA
#define IOPORT2                     MSPM0_GPIOB

#define pal_lld_init()              _pal_lld_init()
#define pal_lld_readport(port)      ((port)->DIN31_0)
#define pal_lld_readlatch(port)     ((port)->DOUT31_0)
#define pal_lld_writeport(port, bits)   ((port)->DOUT31_0 = (bits))
#define pal_lld_setport(port, bits)     ((port)->DOUTSET31_0 = (bits))
#define pal_lld_clearport(port, bits)   ((port)->DOUTCLR31_0 = (bits))
#define pal_lld_toggleport(port, bits)  ((port)->DOUTTGL31_0 = (bits))
#define pal_lld_readgroup(port, mask, offset)                               \
  (((port)->DIN31_0 >> (offset)) & (mask))
#define pal_lld_writegroup(port, mask, offset, bits)                        \
  do {                                                                      \
    (port)->DOUT31_0 = ((port)->DOUT31_0 & ~((mask) << (offset))) |         \
                       (((bits) & (mask)) << (offset));                     \
  } while (false)
#define pal_lld_setgroupmode(port, mask, offset, mode)                      \
  _pal_lld_setgroupmode(port, (mask) << (offset), mode)
#define pal_lld_readpad(port, pad)  (((port)->DIN31_0 >> (pad)) & 1U)
#define pal_lld_writepad(port, pad, bit)                                    \
  do {                                                                      \
    if (bit) { (port)->DOUTSET31_0 = (1U << (pad)); }                       \
    else { (port)->DOUTCLR31_0 = (1U << (pad)); }                           \
  } while (false)
#define pal_lld_setpad(port, pad)   ((port)->DOUTSET31_0 = (1U << (pad)))
#define pal_lld_clearpad(port, pad) ((port)->DOUTCLR31_0 = (1U << (pad)))
#define pal_lld_togglepad(port, pad)((port)->DOUTTGL31_0 = (1U << (pad)))
#define pal_lld_setpadmode(port, pad, mode)                                 \
  _pal_lld_setgroupmode(port, (1U << (pad)), mode)

#ifdef __cplusplus
extern "C" {
#endif
  void _pal_lld_init(void);
  void _pal_lld_setgroupmode(ioportid_t port, ioportmask_t mask, iomode_t mode);
#ifdef __cplusplus
}
#endif

#endif /* HAL_USE_PAL == TRUE */

#endif /* HAL_PAL_LLD_H */
