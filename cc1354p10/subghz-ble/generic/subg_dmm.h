/*
 * SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026, rupolom
 */
/*
 * subg_dmm: radio sharing between a BLE stack and an OpenThread stack on one
 * CC13x4 radio core, through TI's Dynamic Multi-protocol Manager (DMM).
 *
 * Generic layer: no OpenThread include, no application code. An application
 * (a light, a sensor) and its provisioning code sit on top and only report what they are
 * doing through subg_dmm_thread_state() / subg_dmm_ble_state().
 *
 * Call order (it matters, see README.md, "Sharing policy"):
 *   main():            subg_dmm_open()            before the scheduler starts
 *   OpenThread task:   subg_dmm_register_thread() before otSysInit() (RF_open)
 *   BLE app task:      subg_dmm_register_ble()    after ICall_createRemoteTasks(),
 *                                                 before the BLE stack opens the radio
 */
#ifndef SUBG_DMM_H_
#define SUBG_DMM_H_

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* What each stack is doing, as far as the sharing policy cares. */
typedef enum
{
    SUBG_DMM_BLE_IDLE = 0,   /* not advertising, no connection */
    SUBG_DMM_BLE_ADV,        /* advertising, no connection */
    SUBG_DMM_BLE_CONNECTING, /* link just made: GATT discovery, parameter update pending */
    SUBG_DMM_BLE_BUSY,       /* connected, heavy transfer (commissioning, image transfer) */
    SUBG_DMM_BLE_CONNECTED,  /* connected, settled */
} subg_dmm_ble_state_t;

typedef enum
{
    SUBG_DMM_THREAD_IDLE = 0, /* interface down */
    SUBG_DMM_THREAD_LINK_EST, /* joining, attaching, detached: must not be starved */
    SUBG_DMM_THREAD_DATA,     /* attached (child, router, leader) */
} subg_dmm_thread_state_t;

/* Open TI's policy manager and scheduler with the policy table from SysConfig
 * (ti_dmm_application_policy.c) and the priority table in subg_dmm_priority.c. */
void subg_dmm_open(void);

/* Tie the calling task to the Thread stack role. Must run in the task that
 * later calls RF_open for the Thread radio (otSysInit -> otPlatRadioEnable). */
void subg_dmm_register_thread(void);

/* Tie the BLE stack task (FreeRTOS TaskHandle_t, passed as void *) to the BLE
 * peripheral role. */
void subg_dmm_register_ble(void *bleStackTask);

void subg_dmm_ble_state(subg_dmm_ble_state_t state);
void subg_dmm_thread_state(subg_dmm_thread_state_t state);

subg_dmm_ble_state_t    subg_dmm_get_ble_state(void);
subg_dmm_thread_state_t subg_dmm_get_thread_state(void);

/* Hard turn-taking, for a caller that needs the radio for one stack only for a
 * short time (the alternative is to stop one stack). Blocks the
 * BLE stack's radio commands in DMM while on. Returns false if DMM refused. */
bool subg_dmm_block_ble(bool on);

#ifdef __cplusplus
}
#endif
#endif /* SUBG_DMM_H_ */
