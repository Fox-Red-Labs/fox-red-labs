/*
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (c) 2026, rupolom
 *
 * Stand-in for the CMSIS device header that the soc.h of TI's zephyr PR #116784 includes
 * (<ti/devices/cc13x4_cc26x4/cmsis/cc13x4_cc26x4.h>). That file is not in the device files used here.
 * SimpleLink SDK 8.30.01.01 has cmsis/cc26x4.h, which defines IRQn_Type and the core
 * feature macros without an include guard or core include, so wrap that.
 */

#ifndef SUBG_CC13X4_CC26X4_CMSIS_SHIM_H_
#define SUBG_CC13X4_CC26X4_CMSIS_SHIM_H_

#include <ti/devices/cc13x4_cc26x4/cmsis/cc26x4.h>
#include <core_cm33.h>

#endif /* SUBG_CC13X4_CC26X4_CMSIS_SHIM_H_ */
