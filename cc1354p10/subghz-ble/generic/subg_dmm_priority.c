/*
 * SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026, rupolom
 *
 * The priority numbers are TI's SDK table, BSD-3-Clause; TI's notice is kept here:
 *
 * Copyright (c) 2017-2024, Texas Instruments Incorporated
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 * *  Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 *
 * *  Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * *  Neither the name of Texas Instruments Incorporated nor the names of
 *    its contributors may be used to endorse or promote products derived
 *    from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
 * THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR
 * CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
 * EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
 * PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
 * OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
 * WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
 * OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE,
 * EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 *
 * Modified by rupolom, 2026: the numbers are kept in this file in this form, with the
 * table's data structure, the stack roles and the policy hooks of this image.
 */
/*
 * subg_dmm_priority: DMM Global Priority Table, BLE peripheral + sub-GHz Thread.
 *
 * Higher number wins the radio. Three levels per activity: normal, high,
 * urgent; each stack escalates its own level after missed commands.
 *
 * The numbers are TI's SDK table, source/ti/dmm/dmm_priority_ble_thread.c
 * (identical in SDK 7.40 and 8.30), which is Copyright (c) 2017-2024, Texas
 * Instruments Incorporated, under the BSD 3-Clause licence of the SimpleLink
 * SDK. ot-ti's rcp_ble_controller example uses a different table (for example
 * Thread TX_DATA 180/180/240); this image does not.
 *
 * Kept in this generic layer, and not taken from TI's file by path, so that
 * the numbers can be changed per application and band. They are TI's;
 * they were not tuned for this image.
 */
#include "subg_dmm_priority.h"

#include <dmm/dmm_priority_ble_thread.h> /* ACTIVITY_NUM_BLE, ACTIVITY_NUM_THREAD */

/* Activity numbers. TI defines them inside its table source files, not in a
 * header; the values are fixed by the stacks: the BLE numbers by TI's BLE
 * controller, the Thread numbers by dmm_thread_activity.h (THREAD_ACTIVITY_*),
 * which the radio layer uses to tag each command. */
enum
{
    DMM_BLE_CONNECTION   = 0x07D0,
    DMM_BLE_CON_EST      = 0x03E8,
    DMM_BLE_BROADCASTING = 0x0BB8,
    DMM_BLE_OBSERVING    = 0x0FA0,
};

enum
{
    DMM_THREAD_TX_DATA = 0x0001,
    DMM_THREAD_TX_POLL = 0x0002,
    DMM_THREAD_RX_POLL = 0x0003,
    DMM_THREAD_RX_SCAN = 0x0004,
    DMM_THREAD_RX_IDLE = 0x0005,
};

#ifndef SUBG_DMM_THREAD_ROLE
#define SUBG_DMM_THREAD_ROLE DMMPolicy_StackRole_threadFtd
#endif

static StackActivity sBleActivity[ACTIVITY_NUM_BLE * PRIORITY_NUM] = {
    DMM_GLOBAL_PRIORITY(DMM_BLE_CONNECTION, DMM_StackPNormal, 70),
    DMM_GLOBAL_PRIORITY(DMM_BLE_CONNECTION, DMM_StackPHigh, 170),
    DMM_GLOBAL_PRIORITY(DMM_BLE_CONNECTION, DMM_StackPUrgent, 250),

    DMM_GLOBAL_PRIORITY(DMM_BLE_CON_EST, DMM_StackPNormal, 70),
    DMM_GLOBAL_PRIORITY(DMM_BLE_CON_EST, DMM_StackPHigh, 195),
    DMM_GLOBAL_PRIORITY(DMM_BLE_CON_EST, DMM_StackPUrgent, 220),

    DMM_GLOBAL_PRIORITY(DMM_BLE_BROADCASTING, DMM_StackPNormal, 60),
    DMM_GLOBAL_PRIORITY(DMM_BLE_BROADCASTING, DMM_StackPHigh, 160),
    DMM_GLOBAL_PRIORITY(DMM_BLE_BROADCASTING, DMM_StackPUrgent, 210),

    DMM_GLOBAL_PRIORITY(DMM_BLE_OBSERVING, DMM_StackPNormal, 60),
    DMM_GLOBAL_PRIORITY(DMM_BLE_OBSERVING, DMM_StackPHigh, 160),
    DMM_GLOBAL_PRIORITY(DMM_BLE_OBSERVING, DMM_StackPUrgent, 210),
};

static StackActivity sThreadActivity[ACTIVITY_NUM_THREAD * PRIORITY_NUM] = {
    DMM_GLOBAL_PRIORITY(DMM_THREAD_TX_DATA, DMM_StackPNormal, 150),
    DMM_GLOBAL_PRIORITY(DMM_THREAD_TX_DATA, DMM_StackPHigh, 200),
    DMM_GLOBAL_PRIORITY(DMM_THREAD_TX_DATA, DMM_StackPUrgent, 240),

    DMM_GLOBAL_PRIORITY(DMM_THREAD_TX_POLL, DMM_StackPNormal, 100),
    DMM_GLOBAL_PRIORITY(DMM_THREAD_TX_POLL, DMM_StackPHigh, 200),
    DMM_GLOBAL_PRIORITY(DMM_THREAD_TX_POLL, DMM_StackPUrgent, 230),

    DMM_GLOBAL_PRIORITY(DMM_THREAD_RX_POLL, DMM_StackPNormal, 100),
    DMM_GLOBAL_PRIORITY(DMM_THREAD_RX_POLL, DMM_StackPHigh, 200),
    DMM_GLOBAL_PRIORITY(DMM_THREAD_RX_POLL, DMM_StackPUrgent, 230),

    DMM_GLOBAL_PRIORITY(DMM_THREAD_RX_SCAN, DMM_StackPNormal, 90),
    DMM_GLOBAL_PRIORITY(DMM_THREAD_RX_SCAN, DMM_StackPHigh, 190),
    DMM_GLOBAL_PRIORITY(DMM_THREAD_RX_SCAN, DMM_StackPUrgent, 215),

    DMM_GLOBAL_PRIORITY(DMM_THREAD_RX_IDLE, DMM_StackPNormal, 80),
    DMM_GLOBAL_PRIORITY(DMM_THREAD_RX_IDLE, DMM_StackPHigh, 80),
    DMM_GLOBAL_PRIORITY(DMM_THREAD_RX_IDLE, DMM_StackPUrgent, 175),
};

/* The order of stacks must match the SysConfig policy table (BLE first). */
GlobalTable subg_dmm_priority_table[DMMPOLICY_NUM_STACKS] = {
    {
        .globalTableArray = sBleActivity,
        .tableSize        = (uint8_t)(ACTIVITY_NUM_BLE * PRIORITY_NUM),
        .stackRole        = DMMPolicy_StackRole_BlePeripheral,
    },
    {
        .globalTableArray = sThreadActivity,
        .tableSize        = (uint8_t)(ACTIVITY_NUM_THREAD * PRIORITY_NUM),
        .stackRole        = SUBG_DMM_THREAD_ROLE,
    },
};
