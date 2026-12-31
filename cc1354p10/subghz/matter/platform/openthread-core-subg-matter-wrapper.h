/*
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (c) 2026, rupolom
 *
 * OpenThread project configuration for a Matter app on the S1G radio: TI's Matter
 * configuration first, then the band settings of the S1G driver folder, then the MeshCoP
 * joiner, which TI's Matter configuration turns off.
 *
 * TI's file ends with "#include OPENTHREAD_PROJECT_CORE_CONFIG_FILE", which points back
 * here; the guard makes that inner include empty.
 */
#ifndef OPENTHREAD_CORE_SUBG_MATTER_WRAPPER_H_
#define OPENTHREAD_CORE_SUBG_MATTER_WRAPPER_H_

#include "openthread-core-cc13xx_cc26xx-config-matter.h"
#include "openthread-core-subg-config.h"

#undef OPENTHREAD_CONFIG_JOINER_ENABLE
#define OPENTHREAD_CONFIG_JOINER_ENABLE 1

#endif /* OPENTHREAD_CORE_SUBG_MATTER_WRAPPER_H_ */
