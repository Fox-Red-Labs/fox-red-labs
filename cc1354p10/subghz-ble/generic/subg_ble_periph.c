/*
 * SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026, rupolom
 *
 * The structure follows TI's dmm_thread_ts_remote_display example (SimpleLink SDK,
 * BSD-3-Clause); a few lines of BLE event handling are the same as there. TI's notice
 * is kept here:
 *
 * Copyright (c) 2020-2024, Texas Instruments Incorporated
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
 * Modified by rupolom, 2026: reduced to one BLE peripheral task for this image, with
 * its own service, start-up order and event reporting.
 */
/*
 * subg_ble_periph: see subg_ble_periph.h.
 *
 * TI BLE5-Stack (SimpleLink CC13xx/CC26xx SDK), ICall, FreeRTOS. The start-up
 * order follows TI's DMM applications: ICall_init, ICall_createRemoteTasks,
 * DMM registration of the BLE stack task, then ICall_registerApp and the GAP
 * and GATT set-up. The BLE stack opens the radio from its own task once it
 * runs, so the DMM registration has to come before this task first blocks.
 */
#include "subg_ble_periph.h"

#include <string.h>

#include <FreeRTOS.h>
#include <queue.h>
#include <task.h>
#include <timers.h>

#include <ti/drivers/TRNG.h>
#include <ti/drivers/dpl/EventP.h>

#include <icall.h>
#include "icall_ble_api.h"
#include "ti_ble_config.h"

#include "subg_diag.h"
#include "subg_dmm.h"

#ifndef SUBG_BLE_TASK_STACK_WORDS
#define SUBG_BLE_TASK_STACK_WORDS 1024
#endif
#ifndef SUBG_BLE_TASK_PRIORITY
#define SUBG_BLE_TASK_PRIORITY 1 /* below the Thread task and the BLE stack task */
#endif
/* Created above the BLE stack task so that ICall and DMM registration finish
 * before the stack task first runs; lowered once that is done. */
#ifndef SUBG_BLE_TASK_START_PRIORITY
#define SUBG_BLE_TASK_START_PRIORITY 7 /* above the BLE stack task (BLE_STACK_TASK_PRIORITY, 6) */
#endif

/* Any ICall event bit wakes the task; bit 0 is this module's own queue. */
#define EVT_QUEUE 0x00000001u
#define EVT_ALL 0x00FFFFFFu

/* After a connection is made, ask the central for the SysConfig "desired"
 * parameters (100-130 ms here). A long interval leaves the radio to Thread. */
#define PARAM_UPDATE_DELAY_MS SEND_PARAM_UPDATE_DELAY

typedef enum
{
    REQ_ADV_ON,
    REQ_ADV_OFF,
    REQ_DISCONNECT,
    REQ_PARAM_UPDATE,
    REQ_ADV_EVT,
} req_type_t;

typedef struct
{
    uint8_t  type;
    uint32_t event;
    void    *buf;
} req_t;

static subg_ble_periph_cfg_t    sCfg;
static subg_ble_periph_status_t sStatus;
static TaskHandle_t             sTask;
static QueueHandle_t            sQueue;
static TimerHandle_t            sParamTimer;
static ICall_EntityID           sSelfEntity;
static ICall_SyncHandle         sSyncEvent;
static uint8_t                  sAdvHandle = 0xFF;

/* TI's icall_FreeRTOS.c: the handle xTaskCreate returned for the BLE stack task. */
extern TaskHandle_t RemoteTask;
static uint16_t                 sConnHandle = LINKDB_CONNHANDLE_INVALID;

#ifdef SUBG_BLE_STACK_BEFORE_THREAD
#include <semphr.h>
/* TI's stack_main runs the whole BLE stack set-up (LL_Init and the rest)
 * inside one critical section. Nothing in there can wait for an interrupt or
 * for another task, so the set-up must find the shared drivers idle and the
 * TRNG driver's entropy pool full. Hold the other stack's task at a known
 * point while that runs. */
#define ENTROPY_POOL_FILL_MS 40 /* pool of 4 x 64 bit, about 5 ms each (TRNGCC26XX.c) */
static StaticSemaphore_t sOtherAtGateBuf, sStackUpBuf;
static SemaphoreHandle_t sOtherAtGate, sStackUp;
#endif

void subg_ble_periph_wait_stack_up(void)
{
#ifdef SUBG_BLE_STACK_BEFORE_THREAD
    if (sOtherAtGate == NULL)
    {
        return;
    }
    xSemaphoreGive(sOtherAtGate);
    if (xSemaphoreTake(sStackUp, pdMS_TO_TICKS(3000)) != pdTRUE)
    {
        SUBG_DIAG("!! BLE stack set-up not reported done after 3 s; the other stack goes on");
    }
#endif
}

static void notify(subg_ble_evt_t evt, uint32_t arg)
{
    if (evt == SUBG_BLE_EVT_ERROR)
    {
        sStatus.errors++;
    }
    if (sCfg.on_event != NULL)
    {
        sCfg.on_event(evt, arg);
    }
}

static void check(uint8_t step, bStatus_t status)
{
    if (status != SUCCESS)
    {
        SUBG_DIAG_XX("!! BLE call failed; step, status", step, status);
        notify(SUBG_BLE_EVT_ERROR, ((uint32_t)step << 8) | status);
    }
}

static void post(req_type_t type, uint32_t event, void *buf)
{
    req_t req = {.type = (uint8_t)type, .event = event, .buf = buf};

    if (sQueue == NULL || xQueueSend(sQueue, &req, 0) != pdTRUE)
    {
        if (buf != NULL)
        {
            ICall_free(buf);
        }
        return;
    }
    if (sSyncEvent != NULL)
    {
        EventP_post((EventP_Handle)sSyncEvent, EVT_QUEUE);
    }
}

/* Runs in the BLE stack's context: hand the event to the application task. */
static void advCallback(uint32_t event, void *pBuf, uintptr_t arg)
{
    (void)arg;
    if (event == GAP_EVT_INSUFFICIENT_MEMORY)
    {
        return; /* pBuf is not allocated for this event */
    }
    post(REQ_ADV_EVT, event, pBuf);
}

static void paramTimerCb(TimerHandle_t t)
{
    (void)t;
    post(REQ_PARAM_UPDATE, 0, NULL);
}

static void updatePolicy(void)
{
    if (sStatus.connected)
    {
        return; /* set where the connection changes state */
    }
    subg_dmm_ble_state(sStatus.adv_on ? SUBG_DMM_BLE_ADV : SUBG_DMM_BLE_IDLE);
}

static void advSet(bool on)
{
    if (!sStatus.ready || sAdvHandle == 0xFF)
    {
        return;
    }
    if (on && !sStatus.connected)
    {
        check(0x10, GapAdv_enable(sAdvHandle, GAP_ADV_ENABLE_OPTIONS_USE_MAX, 0));
    }
    else if (!on)
    {
        bStatus_t s = GapAdv_disable(sAdvHandle);
        if (s != SUCCESS && s != bleAlreadyInRequestedMode)
        {
            check(0x11, s);
        }
    }
}

static void processGap(gapEventHdr_t *pMsg)
{
    switch (pMsg->opcode)
    {
    case GAP_DEVICE_INIT_DONE_EVENT:
    {
        gapDeviceInitDoneEvent_t *pPkt = (gapDeviceInitDoneEvent_t *)pMsg;

        SUBG_DIAG_X("B09 GAP_DEVICE_INIT_DONE_EVENT; status", pPkt->hdr.status);

        if (pPkt->hdr.status != SUCCESS)
        {
            check(0x20, pPkt->hdr.status);
            break;
        }
        memcpy(sStatus.addr, pPkt->devAddr, sizeof(sStatus.addr));

        check(0x21, GapAdv_create(&advCallback, &advParams1, &sAdvHandle));
        check(0x22, GapAdv_loadByHandle(sAdvHandle, GAP_ADV_DATA_TYPE_ADV, sizeof(advData1), advData1));
        check(0x23, GapAdv_loadByHandle(sAdvHandle, GAP_ADV_DATA_TYPE_SCAN_RSP, sizeof(scanResData1),
                                        scanResData1));
        check(0x24, GapAdv_setEventMask(sAdvHandle,
                                        (GapAdv_eventMaskFlags_t)(GAP_ADV_EVT_MASK_START_AFTER_ENABLE |
                                                                  GAP_ADV_EVT_MASK_END_AFTER_DISABLE |
                                                                  GAP_ADV_EVT_MASK_SET_TERMINATED)));
        sStatus.ready = true;
        notify(SUBG_BLE_EVT_READY, 0);
        if (sStatus.adv_wanted)
        {
            advSet(true);
            SUBG_DIAG("B10 advertising set created and enable requested");
        }
        break;
    }

    case GAP_LINK_ESTABLISHED_EVENT:
    {
        gapEstLinkReqEvent_t *pPkt = (gapEstLinkReqEvent_t *)pMsg;

        if (pPkt->hdr.status != SUCCESS)
        {
            check(0x30, pPkt->hdr.status);
            break;
        }
        sConnHandle           = pPkt->connectionHandle;
        sStatus.connected     = true;
        sStatus.adv_on        = false; /* a legacy connectable set ends with the connection */
        sStatus.conn_interval = pPkt->connInterval;
        sStatus.connects++;
        /* GATT discovery and the parameter update follow at the central's
         * (short) interval: give BLE connection events their raised weight. */
        subg_dmm_ble_state(SUBG_DMM_BLE_CONNECTING);
        if (sParamTimer != NULL)
        {
            xTimerStart(sParamTimer, 0);
        }
        notify(SUBG_BLE_EVT_CONNECTED, pPkt->connInterval);
        break;
    }

    case GAP_LINK_PARAM_UPDATE_EVENT:
    {
        gapLinkUpdateEvent_t *pPkt = (gapLinkUpdateEvent_t *)pMsg;

        if (pPkt->hdr.status == SUCCESS)
        {
            sStatus.conn_interval = pPkt->connInterval;
        }
        subg_dmm_ble_state(SUBG_DMM_BLE_CONNECTED);
        notify(SUBG_BLE_EVT_PARAM_UPDATE, sStatus.conn_interval);
        break;
    }

    case GAP_LINK_TERMINATED_EVENT:
    {
        gapTerminateLinkEvent_t *pPkt = (gapTerminateLinkEvent_t *)pMsg;

        if (sParamTimer != NULL)
        {
            xTimerStop(sParamTimer, 0);
        }
        sConnHandle              = LINKDB_CONNHANDLE_INVALID;
        sStatus.connected        = false;
        sStatus.conn_interval    = 0;
        sStatus.last_disc_reason = pPkt->reason;
        sStatus.disconnects++;
        subg_dmm_ble_state(SUBG_DMM_BLE_IDLE);
        notify(SUBG_BLE_EVT_DISCONNECTED, pPkt->reason);
        if (sCfg.readvertise && sStatus.adv_wanted)
        {
            advSet(true);
        }
        break;
    }

    default:
        break;
    }
}

static void processAdvEvt(uint32_t event, void *buf)
{
    switch (event)
    {
    case GAP_EVT_ADV_START_AFTER_ENABLE:
        SUBG_DIAG("B11 advertising started (GAP_EVT_ADV_START_AFTER_ENABLE)");
        sStatus.adv_on = true;
        sStatus.adv_starts++;
        updatePolicy();
        notify(SUBG_BLE_EVT_ADV_ON, 0);
        break;
    case GAP_EVT_ADV_END_AFTER_DISABLE:
    case GAP_EVT_ADV_SET_TERMINATED:
        sStatus.adv_on = false;
        updatePolicy();
        notify(SUBG_BLE_EVT_ADV_OFF, 0);
        break;
    default:
        break;
    }
    if (buf != NULL)
    {
        ICall_free(buf);
    }
}

static uint8_t processStackMsg(ICall_Hdr *pMsg)
{
    uint8_t safeToDealloc = TRUE;

    switch (pMsg->event)
    {
    case GAP_MSG_EVENT:
        processGap((gapEventHdr_t *)pMsg);
        break;
    case GATT_MSG_EVENT:
    {
        gattMsgEvent_t *pGatt = (gattMsgEvent_t *)pMsg;
        /* Nothing to act on here (the server answers by itself); free the payload. */
        GATT_bm_free(&pGatt->msg, pGatt->method);
        break;
    }
    default:
        break;
    }
    return safeToDealloc;
}

static void processReq(const req_t *req)
{
    switch (req->type)
    {
    case REQ_ADV_ON:
        sStatus.adv_wanted = true;
        advSet(true);
        break;
    case REQ_ADV_OFF:
        sStatus.adv_wanted = false;
        advSet(false);
        break;
    case REQ_DISCONNECT:
        if (sStatus.connected)
        {
            check(0x40, GAP_TerminateLinkReq(sConnHandle, HCI_DISCONNECT_REMOTE_USER_TERM));
        }
        break;
    case REQ_PARAM_UPDATE:
        if (sStatus.connected)
        {
            gapUpdateLinkParamReq_t r;

            r.connectionHandle = sConnHandle;
            r.intervalMin      = DEFAULT_DESIRED_MIN_CONN_INTERVAL;
            r.intervalMax      = DEFAULT_DESIRED_MAX_CONN_INTERVAL;
            r.connLatency      = DEFAULT_DESIRED_PERIPHERAL_LATENCY;
            r.connTimeout      = DEFAULT_DESIRED_CONN_TIMEOUT;
            if (GAP_UpdateLinkParamReq(&r) != SUCCESS)
            {
                /* No update will come: settle the policy state now. */
                subg_dmm_ble_state(SUBG_DMM_BLE_CONNECTED);
            }
        }
        break;
    case REQ_ADV_EVT:
        processAdvEvt(req->event, req->buf);
        break;
    default:
        break;
    }
}

static void init(void)
{
    TaskHandle_t bleStackTask;

    SUBG_DIAG_X("B01 BLE application task running; handle", xTaskGetCurrentTaskHandle());
    ICall_init();
    SUBG_DIAG("B02 ICall_init done");
#ifdef SUBG_BLE_STACK_BEFORE_THREAD
    /* Do not create the BLE stack task until the other stack's task waits at
     * its gate, then give the TRNG driver time to fill its pool by interrupt. */
    TRNG_init();
    if (xSemaphoreTake(sOtherAtGate, pdMS_TO_TICKS(2000)) != pdTRUE)
    {
        SUBG_DIAG("!! the other stack's task did not reach its gate in 2 s; BLE goes on");
    }
    vTaskDelay(pdMS_TO_TICKS(ENTROPY_POOL_FILL_MS));
    SUBG_DIAG("B02a other stack held at its gate, entropy pool fill time given");
#endif
    ICall_createRemoteTasks();
    bleStackTask = (TaskHandle_t)(*((TaskHandle_t *)ICall_getRemoteTaskHandle(0)));
    SUBG_DIAG_XX("B03 BLE stack task created; handle in ICall's table, handle from xTaskCreate", bleStackTask,
                 RemoteTask);
    /* The table entry is NULL here.
     * TI's FreeRTOS ICall port fills its task table only when the BLE stack
     * task itself first runs (ICall_taskEntry -> ICall_newTask); the TI-RTOS
     * port fills it at creation. This task runs above the stack task here, so
     * the table entry is still NULL at this point and DMM would be given no
     * task to tie the BLE radio client to. Take the handle xTaskCreate
     * returned to ICall_createRemoteTasks instead. */
    if (bleStackTask == NULL)
    {
        bleStackTask = RemoteTask;
    }
    /* Before the BLE stack task runs and opens the radio. */
    subg_dmm_register_ble(bleStackTask);
    SUBG_DIAG_X("B04 BLE stack task registered with DMM; handle given", bleStackTask);

    vTaskPrioritySet(NULL, SUBG_BLE_TASK_PRIORITY);
    SUBG_DIAG("B05 back in the BLE application task at its low priority (the stack task has run and blocked)");
#ifdef SUBG_BLE_STACK_BEFORE_THREAD
    xSemaphoreGive(sStackUp);
#endif

    /* No stack API call may come before this. */
    ICall_registerApp(&sSelfEntity, &sSyncEvent);
    SUBG_DIAG_XX("B06 ICall_registerApp done; entity, BLE service entity (ff = stack not enrolled)", sSelfEntity,
                 ICall_searchServiceEntity(ICALL_SERVICE_CLASS_BLE));

    /* Let the central's parameter updates through without asking the application. */
    check(0x01, GAP_SetParamValue(GAP_PARAM_LINK_UPDATE_DECISION, GAP_UPDATE_REQ_ACCEPT_ALL));

    GGS_SetParameter(GGS_DEVICE_NAME_ATT, GAP_DEVICE_NAME_LEN, attDeviceName);
    check(0x02, GGS_AddService(GAP_SERVICE));
    check(0x03, GATTServApp_AddService(GATT_ALL_SERVICES));
    check(0x04, subg_ble_svc_add(&sCfg.svc));

#if defined(GAP_BOND_MGR)
    setBondManagerParameters();
#endif

    GAP_RegisterForMsgs(sSelfEntity);
    GATT_RegisterForMsgs(sSelfEntity);

    SUBG_DIAG("B07 GAP and GATT set-up calls done");
    check(0x05, GAP_DeviceInit(GAP_PROFILE_PERIPHERAL, sSelfEntity, DEFAULT_ADDRESS_MODE, pRandomAddress));
    SUBG_DIAG("B08 GAP_DeviceInit returned; waiting for the stack's events");
}

static void taskFxn(void *arg)
{
    (void)arg;
    init();

    for (;;)
    {
        uint32_t events = EventP_pend((EventP_Handle)sSyncEvent, EVT_ALL, 0, ICALL_TIMEOUT_FOREVER);

        if (events != 0)
        {
            ICall_EntityID    dest;
            ICall_ServiceEnum src;
            ICall_HciExtEvt  *pMsg = NULL;
            req_t             req;

            while (ICall_fetchServiceMsg(&src, &dest, (void **)&pMsg) == ICALL_ERRNO_SUCCESS)
            {
                uint8_t safeToDealloc = TRUE;

                if (src == ICALL_SERVICE_CLASS_BLE && dest == sSelfEntity)
                {
                    ICall_Stack_Event *pEvt = (ICall_Stack_Event *)pMsg;

                    if (pEvt->signature != 0xffff)
                    {
                        safeToDealloc = processStackMsg((ICall_Hdr *)pMsg);
                    }
                }
                if (pMsg != NULL && safeToDealloc)
                {
                    ICall_freeMsg(pMsg);
                }
                pMsg = NULL;
            }

            while (xQueueReceive(sQueue, &req, 0) == pdTRUE)
            {
                processReq(&req);
            }
        }
    }
}

void subg_ble_periph_start(const subg_ble_periph_cfg_t *cfg)
{
    if (cfg != NULL)
    {
        sCfg = *cfg;
    }
    sStatus.adv_wanted = sCfg.advertise_at_start;

#ifdef SUBG_BLE_STACK_BEFORE_THREAD
    sOtherAtGate = xSemaphoreCreateBinaryStatic(&sOtherAtGateBuf);
    sStackUp     = xSemaphoreCreateBinaryStatic(&sStackUpBuf);
#endif
    sQueue      = xQueueCreate(8, sizeof(req_t));
    sParamTimer = xTimerCreate("subgBleParam", pdMS_TO_TICKS(PARAM_UPDATE_DELAY_MS), pdFALSE, NULL, paramTimerCb);

    if (sQueue == NULL ||
        xTaskCreate(taskFxn, "subgBle", SUBG_BLE_TASK_STACK_WORDS, NULL, SUBG_BLE_TASK_START_PRIORITY, &sTask) !=
            pdPASS)
    {
        SUBG_DIAG_X("!! BLE application queue or task not created; free heap", xPortGetFreeHeapSize());
        for (;;)
        {
        }
    }
}

void subg_ble_periph_advertise(bool on)
{
    post(on ? REQ_ADV_ON : REQ_ADV_OFF, 0, NULL);
}

void subg_ble_periph_disconnect(void)
{
    post(REQ_DISCONNECT, 0, NULL);
}

void subg_ble_periph_get_status(subg_ble_periph_status_t *out)
{
    taskENTER_CRITICAL();
    *out = sStatus;
    taskEXIT_CRITICAL();
}
