/*
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (c) 2026, rupolom
 *
 * Joins a TI cc13x4 Matter app to an S1G Thread network and opens it for Matter pairing.
 *
 * The image holds no network key. The device joins with OpenThread's MeshCoP joiner and the
 * joiner code it was built with (GN argument subg_thread_joiner_pskd); the border router's
 * commissioner admits it. Once on the network, and only while it belongs to no Matter
 * fabric, it opens a commissioning window that is announced over the network only.
 *
 * Call SubgProvisionThread() once from the app's init, after the Matter server and the
 * Thread stack are up. Without a joiner code in the build it does nothing.
 */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

void SubgProvisionThread(void);

#ifdef __cplusplus
}
#endif
