/*
 * SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026, rupolom
 */
/*
 * subg_dmm: see subg_dmm.h. FreeRTOS, TI SimpleLink CC13xx/CC26xx SDK (DMM).
 */
#include "subg_dmm.h"

#include <string.h>

#include <FreeRTOS.h>
#include <task.h>

#include <ti/drivers/rf/RF.h>

#include <dmm/dmm_policy.h>
#include <dmm/dmm_scheduler.h>
#include "ti_dmm_application_policy.h"
#include "subg_dmm_priority.h"

/* The Thread stack role in the SysConfig policy table. FTD and MTD share the
 * same table rows; the build picks the role that matches the syscfg. */
#ifndef SUBG_DMM_THREAD_ROLE
#define SUBG_DMM_THREAD_ROLE DMMPolicy_StackRole_threadFtd
#endif

static volatile subg_dmm_ble_state_t    sBleState    = SUBG_DMM_BLE_IDLE;
static volatile subg_dmm_thread_state_t sThreadState = SUBG_DMM_THREAD_IDLE;

void subg_dmm_open(void)
{
    DMMPolicy_Params policyParams;
    DMMSch_Params    schedParams;

    DMMPolicy_init();
    DMMPolicy_Params_init(&policyParams);
    policyParams.numPolicyTableEntries = DMMPolicy_ApplicationPolicySize;
    policyParams.policyTable           = DMMPolicy_ApplicationPolicyTable;
    policyParams.globalPriorityTable   = subg_dmm_priority_table;
    DMMPolicy_open(&policyParams);

    DMMSch_init();
    DMMSch_Params_init(&schedParams);
    memcpy(schedParams.stackRoles, DMMPolicy_ApplicationPolicyTable.stackRole,
           sizeof(DMMPolicy_StackRole) * DMMPOLICY_NUM_STACKS);
    schedParams.indexTable = DMMPolicy_ApplicationPolicyTable.indexTable;
    DMMSch_open(&schedParams);
}

void subg_dmm_register_thread(void)
{
    DMMSch_registerClient(xTaskGetCurrentTaskHandle(), SUBG_DMM_THREAD_ROLE);
    subg_dmm_thread_state(SUBG_DMM_THREAD_IDLE);
}

void subg_dmm_register_ble(void *bleStackTask)
{
    DMMSch_registerClient((TaskHandle_t)bleStackTask, DMMPolicy_StackRole_BlePeripheral);
    subg_dmm_ble_state(SUBG_DMM_BLE_IDLE);
}

void subg_dmm_ble_state(subg_dmm_ble_state_t state)
{
    uint32_t s;

    switch (state)
    {
    case SUBG_DMM_BLE_ADV:
        s = DMMPOLICY_BLE_ADV;
        break;
    case SUBG_DMM_BLE_CONNECTING:
        s = DMMPOLICY_BLE_CONNECTING;
        break;
    case SUBG_DMM_BLE_BUSY:
        s = DMMPOLICY_BLE_HIGH_BANDWIDTH;
        break;
    case SUBG_DMM_BLE_CONNECTED:
        s = DMMPOLICY_BLE_CONNECTED;
        break;
    case SUBG_DMM_BLE_IDLE:
    default:
        s = DMMPOLICY_BLE_IDLE;
        break;
    }
    sBleState = state;
    DMMPolicy_updateApplicationState(DMMPolicy_StackRole_BlePeripheral, s);
}

void subg_dmm_thread_state(subg_dmm_thread_state_t state)
{
    uint32_t s;

    switch (state)
    {
    case SUBG_DMM_THREAD_LINK_EST:
        s = DMMPOLICY_THREAD_LINK_EST;
        break;
    case SUBG_DMM_THREAD_DATA:
        s = DMMPOLICY_THREAD_DATA;
        break;
    case SUBG_DMM_THREAD_IDLE:
    default:
        s = DMMPOLICY_THREAD_IDLE;
        break;
    }
    sThreadState = state;
    DMMPolicy_updateApplicationState(SUBG_DMM_THREAD_ROLE, s);
}

subg_dmm_ble_state_t subg_dmm_get_ble_state(void)
{
    return sBleState;
}

subg_dmm_thread_state_t subg_dmm_get_thread_state(void)
{
    return sThreadState;
}

bool subg_dmm_block_ble(bool on)
{
    return on ? DMMSch_setBlockModeOn(DMMPolicy_StackRole_BlePeripheral)
              : DMMSch_setBlockModeOff(DMMPolicy_StackRole_BlePeripheral);
}
