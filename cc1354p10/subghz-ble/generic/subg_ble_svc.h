/*
 * SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026, rupolom
 */
/*
 * subg_ble_svc: one small GATT service for the base case.
 *
 * Service  73756267-0001-4253-6261-736530303031
 *   state    ...0002...  read          a short status record supplied by the application
 *   control  ...0003...  write         a short command handed to the application
 *
 * The service knows nothing about Thread or about any application; the application
 * fills the state record and takes the control bytes.
 */
#ifndef SUBG_BLE_SVC_H_
#define SUBG_BLE_SVC_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SUBG_BLE_SVC_STATE_MAX 16
#define SUBG_BLE_SVC_CONTROL_MAX 16

typedef struct
{
    /* Fill buf (at most SUBG_BLE_SVC_STATE_MAX bytes), return the length. Called
     * in the BLE stack's task: copy a snapshot, do not block. */
    uint16_t (*read_state)(uint8_t *buf);
    /* A central wrote len bytes (1..SUBG_BLE_SVC_CONTROL_MAX). Called in the BLE
     * stack's task: store or post, do not block. */
    void (*on_control)(const uint8_t *data, uint16_t len);
} subg_ble_svc_cbs_t;

/* Register the service with the GATT server. Call from the BLE application
 * task after GATTServApp_AddService. Returns the stack's status (0 = success). */
uint8_t subg_ble_svc_add(const subg_ble_svc_cbs_t *cbs);

#ifdef __cplusplus
}
#endif
#endif /* SUBG_BLE_SVC_H_ */
