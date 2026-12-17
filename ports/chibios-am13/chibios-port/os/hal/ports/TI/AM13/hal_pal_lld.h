/*
    ChibiOS port to the TI AM13E230 (Cortex-M33). Written for this port.
    Licensed under the Apache License, Version 2.0; see hal_lld.h for the text.
*/

/**
 * @file    TI/AM13/hal_pal_lld.h
 * @brief   AM13E230 GPIO (PAL) low level driver header.
 *
 * Ports are the four 32-pad GPIO modules (GPIO0 is PA0..PA31, GPIO1 is PB,
 * GPIO2 is PC, GPIO3 is PD). A pad's IOMUX register index is 32 * port + pad.
 * Interrupts on pads (events and callbacks) are not part of this skeleton.
 */

#ifndef HAL_PAL_LLD_H
#define HAL_PAL_LLD_H

#if (HAL_USE_PAL == TRUE) || defined(__DOXYGEN__)

#include "device.h"
#include "dl_gpio.h"

#define PAL_NEW_INIT

#define PAL_IOPORTS_WIDTH           32U
#define PAL_WHOLE_PORT              ((ioportmask_t)0xFFFFFFFFU)

/* Module base addresses, GPIO modules are 0x2000 apart. Pads are 0..31, so
   the pad number fits under the 0x2000-aligned base address. */
#define AM13_GPIOA                  ((am13_gpio_t *)GPIO0_BASE)
#define AM13_GPIOB                  ((am13_gpio_t *)GPIO1_BASE)
#define AM13_GPIOC                  ((am13_gpio_t *)GPIO2_BASE)
#define AM13_GPIOD                  ((am13_gpio_t *)GPIO3_BASE)

#define PAL_LINE(port, pad)         ((ioline_t)((uint32_t)(port)) | (uint32_t)(pad))
#define PAL_PORT(line)              ((am13_gpio_t *)(((uint32_t)(line)) & 0xFFFFFFE0U))
#define PAL_PAD(line)               ((uint32_t)((uint32_t)(line) & 0x0000001FU))
#define PAL_NOLINE                  0U

/** @brief GPIO module register block, the SDK's overlay. */
typedef GPIO_Regs am13_gpio_t;

typedef struct {
  uint32_t                  dummy;      /* no initial pad configuration */
} PALConfig;

typedef uint32_t            ioportmask_t;
typedef uint32_t            iomode_t;
typedef uint32_t            ioline_t;
typedef am13_gpio_t         *ioportid_t;
typedef uint32_t            iopadid_t;

#define IOPORT1                     AM13_GPIOA
#define IOPORT2                     AM13_GPIOB
#define IOPORT3                     AM13_GPIOC
#define IOPORT4                     AM13_GPIOD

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
  void _pal_lld_setgroupmode(ioportid_t port,
                             ioportmask_t mask,
                             iomode_t mode);
#ifdef __cplusplus
}
#endif

#endif /* HAL_USE_PAL == TRUE */

#endif /* HAL_PAL_LLD_H */
