/*
 * SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026, rupolom
 *
 * OPENTHREAD_PROJECT_CORE_CONFIG_FILE for sub-GHz test images built with
 * SUBG_ENFORCE_CHANNEL_MASK=1 (build-ot-ti.sh): radio_subg.c itself refuses
 * channels outside the supported mask, for a host that tunes to channels outside the
 * mask the RCP reports. A test build until the refusal has passed a check
 * on hardware; the normal images keep it off.
 */
#ifndef OPENTHREAD_CORE_SUBG_ENFORCE_WRAPPER_H_
#define OPENTHREAD_CORE_SUBG_ENFORCE_WRAPPER_H_

#define SUBG_ENFORCE_CHANNEL_MASK 1
#include "openthread-core-subg-wrapper.h"

#endif /* OPENTHREAD_CORE_SUBG_ENFORCE_WRAPPER_H_ */
