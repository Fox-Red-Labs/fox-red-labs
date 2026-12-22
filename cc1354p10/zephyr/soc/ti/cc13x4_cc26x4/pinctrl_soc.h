/*
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (c) 2026, rupolom
 *
 * Stands in front of the pinctrl_soc.h of TI's zephyr PR #116784. The in-tree driver
 * drivers/pinctrl/pinctrl_cc13xx_cc26xx.c takes NUM_IO_MAX, NUM_IO_PORTS and
 * IOCPortConfigureSet() from this header (the cc13x2 one includes driverlib/ioc.h); the
 * PR's header does not include it and instead defines its own IOC_* bit macros under the
 * same names driverlib uses. Take the PR's types and DT macros, drop its duplicate bit
 * macros (same values in driverlib/ioc.h), then include driverlib.
 */

#ifndef SUBG_CC13X4_CC26X4_PINCTRL_SOC_SHIM_H_
#define SUBG_CC13X4_CC26X4_PINCTRL_SOC_SHIM_H_

#include_next <pinctrl_soc.h>

#undef IOC_INPUT_ENABLE
#undef IOC_HYST_ENABLE
#undef IOC_IOMODE_OPEN_DRAIN_NORMAL
#undef IOC_IOMODE_OPEN_SRC_NORMAL
#undef IOC_NO_IOPULL
#undef IOC_IOPULL_UP
#undef IOC_IOPULL_DOWN

#include <driverlib/ioc.h>

#endif /* SUBG_CC13X4_CC26X4_PINCTRL_SOC_SHIM_H_ */
