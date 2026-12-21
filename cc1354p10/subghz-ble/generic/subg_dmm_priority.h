/*
 * SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026, rupolom
 */
/*
 * subg_dmm_priority: the DMM Global Priority Table for BLE peripheral +
 * sub-GHz Thread. This table is the sharing policy; see README.md, "Sharing policy".
 */
#ifndef SUBG_DMM_PRIORITY_H_
#define SUBG_DMM_PRIORITY_H_

#include <dmm/dmm_policy.h>

#ifdef __cplusplus
extern "C" {
#endif

extern GlobalTable subg_dmm_priority_table[DMMPOLICY_NUM_STACKS];

#ifdef __cplusplus
}
#endif
#endif /* SUBG_DMM_PRIORITY_H_ */
