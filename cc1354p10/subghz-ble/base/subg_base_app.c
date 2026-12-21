/*
 * SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026, rupolom
 *
 * A few lines (the declaration of otAppCliInit, the weak otPlatCAlloc, otTaskletsSignalPending and the log hook) follow OpenThread's examples/apps/cli/main.c as carried in ot-ti, Copyright (c) 2016, The OpenThread Authors, BSD-3-Clause; its notice is kept here:
 *
 * Copyright (c) 2016, The OpenThread Authors.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. Neither the name of the copyright holder nor the
 *    names of its contributors may be used to endorse or promote products
 *    derived from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
 * LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 *
 * Modified by rupolom, 2026: the application, the Thread task, the BLE tasks and the `subgble` command are written here.
 */
/*
 * subg base case: the application.
 *
 * - OpenThread task: registers with the radio-sharing layer, runs the stack
 *   and the CLI, and reports the Thread role to the sharing policy.
 * - BLE peripheral: advertises "subg-base", serves the subg GATT service with
 *   a status record made here.
 * - CLI command `subgble` to watch and steer the BLE side from the UART.
 *
 * An application would replace this file; generic/ stays.
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <FreeRTOS.h>
#include <task.h>

#include <openthread-core-config.h>
#include <openthread/cli.h>
#include <openthread/config.h>
#include <openthread/instance.h>
#include <openthread/joiner.h>
#include <openthread/link.h>
#include <openthread/tasklet.h>
#include <openthread/thread.h>
#include <openthread/platform/misc.h>

#include "openthread-system.h"

#include <ti/drivers/GPIO.h>
#include "ti_drivers_config.h"

#include "subg_base_app.h"
#include "subg_diag.h"
#include "subg_ble_periph.h"
#include "subg_dmm.h"

extern void otAppCliInit(otInstance *aInstance);

static otInstance *sInstance;

/* ---- status record for the GATT service (written by the Thread task, read
 * by the BLE stack task) ---- */
#define STATE_LEN 12
static uint8_t          sState[STATE_LEN];
static volatile uint8_t sLastControl;

/* ---- BLE event log: last events with the tick they happened at ---- */
#define LOG_LEN 24
typedef struct
{
    uint32_t tick;
    uint8_t  evt;
    uint32_t arg;
} log_entry_t;
static log_entry_t       sLog[LOG_LEN];
static volatile uint32_t sLogCount;

/* TI's dmm_thread_activity.c asks the application for the instance. */
otInstance *OtInstance_get(void)
{
    return sInstance;
}

#if OPENTHREAD_CONFIG_HEAP_EXTERNAL_ENABLE
OT_TOOL_WEAK void *otPlatCAlloc(size_t aNum, size_t aSize)
{
    return calloc(aNum, aSize);
}

OT_TOOL_WEAK void otPlatFree(void *aPtr)
{
    free(aPtr);
}
#endif

void otTaskletsSignalPending(otInstance *aInstance)
{
    (void)aInstance;
}

#if OPENTHREAD_CONFIG_LOG_OUTPUT == OPENTHREAD_CONFIG_LOG_OUTPUT_APP
void otPlatLog(otLogLevel aLogLevel, otLogRegion aLogRegion, const char *aFormat, ...)
{
    va_list ap;

    va_start(ap, aFormat);
    otCliPlatLogv(aLogLevel, aLogRegion, aFormat, ap);
    va_end(ap);
}
#endif

/* ---------- radio-sharing policy input from Thread ---------- */

static void updateSharingState(void)
{
    otDeviceRole            role = otThreadGetDeviceRole(sInstance);
    subg_dmm_thread_state_t s;
    bool                    joining = false;

#if OPENTHREAD_CONFIG_JOINER_ENABLE
    {
        otJoinerState js = otJoinerGetState(sInstance);
        joining          = (js != OT_JOINER_STATE_IDLE && js != OT_JOINER_STATE_JOINED);
    }
#endif

    if (joining || role == OT_DEVICE_ROLE_DETACHED)
    {
        s = SUBG_DMM_THREAD_LINK_EST; /* joining or attaching: Thread gets its raised weight */
    }
    else if (role == OT_DEVICE_ROLE_DISABLED)
    {
        s = SUBG_DMM_THREAD_IDLE;
    }
    else
    {
        s = SUBG_DMM_THREAD_DATA;
    }
    if (s != subg_dmm_get_thread_state())
    {
        subg_dmm_thread_state(s);
    }
}

static void updateStateRecord(void)
{
    uint8_t                  rec[STATE_LEN];
    subg_ble_periph_status_t ble;
    uint16_t                 rloc16 = otThreadGetRloc16(sInstance);
    uint32_t                 up     = (uint32_t)(xTaskGetTickCount() / configTICK_RATE_HZ);

    subg_ble_periph_get_status(&ble);
    rec[0]  = 1; /* record format */
    rec[1]  = (uint8_t)otThreadGetDeviceRole(sInstance);
    rec[2]  = (uint8_t)((ble.adv_on ? 1 : 0) | (ble.connected ? 2 : 0));
    rec[3]  = (uint8_t)subg_dmm_get_thread_state();
    rec[4]  = (uint8_t)(rloc16 & 0xff);
    rec[5]  = (uint8_t)(rloc16 >> 8);
    rec[6]  = otLinkGetChannel(sInstance);
    rec[7]  = sLastControl;
    rec[8]  = (uint8_t)(up);
    rec[9]  = (uint8_t)(up >> 8);
    rec[10] = (uint8_t)(up >> 16);
    rec[11] = (uint8_t)(up >> 24);

    taskENTER_CRITICAL();
    memcpy(sState, rec, sizeof(sState));
    taskEXIT_CRITICAL();
}

static void stateChanged(otChangedFlags aFlags, void *aContext)
{
    (void)aContext;
    if (aFlags & (OT_CHANGED_THREAD_ROLE | OT_CHANGED_JOINER_STATE | OT_CHANGED_THREAD_NETIF_STATE))
    {
        updateSharingState();
        updateStateRecord();
    }
}

/* ---------- BLE side ---------- */

static uint16_t bleReadState(uint8_t *buf)
{
    /* BLE stack task. */
    taskENTER_CRITICAL();
    memcpy(buf, sState, sizeof(sState));
    taskEXIT_CRITICAL();
    return sizeof(sState);
}

static void bleOnControl(const uint8_t *data, uint16_t len)
{
    /* BLE stack task. Byte 0: 0x01 toggles the red LED; the first byte of the last
     * write is kept and shown in the status record and by `subgble`. */
    if (len >= 1)
    {
        sLastControl = data[0];
        if (data[0] == 0x01)
        {
            GPIO_toggle(CONFIG_GPIO_RLED);
        }
    }
}

static void bleOnEvent(subg_ble_evt_t evt, uint32_t arg)
{
    /* BLE application task. OpenThread calls are not allowed here. */
    uint32_t     n = sLogCount;
    log_entry_t *e = &sLog[n % LOG_LEN];

    e->tick   = (uint32_t)xTaskGetTickCount();
    e->evt    = (uint8_t)evt;
    e->arg    = arg;
    sLogCount = n + 1;

    if (evt == SUBG_BLE_EVT_CONNECTED)
    {
        GPIO_write(CONFIG_GPIO_GLED, 1);
    }
    else if (evt == SUBG_BLE_EVT_DISCONNECTED)
    {
        GPIO_write(CONFIG_GPIO_GLED, 0);
    }
}

void subg_base_ble_start(void)
{
    subg_ble_periph_cfg_t cfg;

    memset(&cfg, 0, sizeof(cfg));
    cfg.advertise_at_start = true;
    cfg.readvertise        = true;
    cfg.on_event           = bleOnEvent;
    cfg.svc.read_state     = bleReadState;
    cfg.svc.on_control     = bleOnControl;
    subg_ble_periph_start(&cfg);
}

/* ---------- CLI: subgble ---------- */

static const char *const kEvtNames[] = {"ready", "adv-on", "adv-off", "connected", "param-update", "disconnected",
                                        "error"};
static const char *const kBleStates[]    = {"idle", "adv", "connecting", "busy", "connected"};
static const char *const kThreadStates[] = {"idle", "link-est", "data"};

static otError cmdSubgBle(void *aContext, uint8_t aArgsLength, char *aArgs[])
{
    (void)aContext;

    if (aArgsLength == 0)
    {
        subg_ble_periph_status_t st;

        subg_ble_periph_get_status(&st);
        otCliOutputFormat("ready %d adv_wanted %d adv_on %d connected %d interval %u\r\n", st.ready, st.adv_wanted,
                          st.adv_on, st.connected, st.conn_interval);
        otCliOutputFormat("addr %02x:%02x:%02x:%02x:%02x:%02x\r\n", st.addr[5], st.addr[4], st.addr[3], st.addr[2],
                          st.addr[1], st.addr[0]);
        otCliOutputFormat("adv_starts %lu connects %lu disconnects %lu last_reason 0x%02x errors %lu\r\n",
                          (unsigned long)st.adv_starts, (unsigned long)st.connects, (unsigned long)st.disconnects,
                          st.last_disc_reason, (unsigned long)st.errors);
        otCliOutputFormat("policy ble %s thread %s control 0x%02x\r\n", kBleStates[subg_dmm_get_ble_state()],
                          kThreadStates[subg_dmm_get_thread_state()], sLastControl);
        otCliOutputFormat("heap free %lu min %lu of %lu\r\n", (unsigned long)xPortGetFreeHeapSize(),
                          (unsigned long)xPortGetMinimumEverFreeHeapSize(), (unsigned long)configTOTAL_HEAP_SIZE);
        return OT_ERROR_NONE;
    }
    if (strcmp(aArgs[0], "adv") == 0 && aArgsLength == 2)
    {
        subg_ble_periph_advertise(strcmp(aArgs[1], "on") == 0);
        return OT_ERROR_NONE;
    }
    if (strcmp(aArgs[0], "disc") == 0)
    {
        subg_ble_periph_disconnect();
        return OT_ERROR_NONE;
    }
    if (strcmp(aArgs[0], "block") == 0 && aArgsLength == 2)
    {
        /* Hard turn-taking test: stop BLE's radio commands in DMM. */
        return subg_dmm_block_ble(strcmp(aArgs[1], "on") == 0) ? OT_ERROR_NONE : OT_ERROR_FAILED;
    }
    {
        /* Words added by a local trace build (subg_diag.h); -1 in this package. */
        int handled = SUBG_DIAG_CLI(aArgsLength, aArgs);

        if (handled >= 0)
        {
            return (otError)handled;
        }
    }
    if (strcmp(aArgs[0], "trace") == 0)
    {
        /* Only in a build that links the traced RF driver copy (scripts/rf-trace-patch.py). */
        extern void subg_rf_snapshot(uint32_t out[28]) __attribute__((weak));
        uint32_t    v[28];
        char        line[280];
        int         n = 0;

        if (subg_rf_snapshot == NULL)
        {
            otCliOutputFormat("T=none=\r\n");
            return OT_ERROR_NONE;
        }
        subg_rf_snapshot(v);
        for (int i = 0; i < 28 && n < (int)sizeof(line) - 10; i++)
        {
            n += snprintf(&line[n], sizeof(line) - (size_t)n, "%lx%s", (unsigned long)v[i], (i < 27) ? "," : "");
        }
        otCliOutputFormat("T=%s=\r\n", line);
        return OT_ERROR_NONE;
    }
    if (strcmp(aArgs[0], "log") == 0)
    {
        uint32_t n     = sLogCount;
        uint32_t first = (n > LOG_LEN) ? n - LOG_LEN : 0;

        for (uint32_t i = first; i < n; i++)
        {
            const log_entry_t *e = &sLog[i % LOG_LEN];

            otCliOutputFormat("%lu ms %s 0x%lx\r\n", (unsigned long)(e->tick * (1000 / configTICK_RATE_HZ)),
                              (e->evt < 7) ? kEvtNames[e->evt] : "?", (unsigned long)e->arg);
        }
        return OT_ERROR_NONE;
    }
    return OT_ERROR_INVALID_ARGS;
}

static const otCliCommand kCommands[] = {
    {"subgble", cmdSubgBle},
};

/* ---------- Thread task ---------- */

void subg_base_thread_task(void *arg)
{
    TickType_t lastRecord = 0;

    (void)arg;

    /* Before otSysInit: the radio layer opens the RF driver from this task, and
     * DMM ties the RF handle to the role registered for the calling task. */
    SUBG_DIAG_X("T01 Thread task running; handle", xTaskGetCurrentTaskHandle());
    subg_dmm_register_thread();
    SUBG_DIAG("T02 registered with DMM");

    otSysInit(0, NULL);
    SUBG_DIAG("T03 otSysInit done (UART driver open, platform up)");
    /* With SUBG_BLE_STACK_BEFORE_THREAD: wait here until TI's BLE stack
     * set-up has run (it cannot share the TRNG and crypto drivers with a
     * Thread stack that is starting at the same time). Otherwise returns at once. */
    subg_ble_periph_wait_stack_up();
    SUBG_DIAG("T03a past the BLE start-up gate");
    sInstance = otInstanceInitSingle();
    SUBG_DIAG_X("T04 otInstanceInitSingle done; instance", sInstance);
    otAppCliInit(sInstance);
    otCliSetUserCommands(kCommands, sizeof(kCommands) / sizeof(kCommands[0]), NULL);
    otSetStateChangedCallback(sInstance, stateChanged, NULL);
    updateSharingState();
    updateStateRecord();
    SUBG_DIAG_X("T05 CLI ready, entering the main loop; free heap", xPortGetFreeHeapSize());

    for (;;)
    {
        TickType_t now;

        otTaskletsProcess(sInstance);
        otSysProcessDrivers(sInstance);
        SUBG_DIAG_LOOP_PASS();

        now = xTaskGetTickCount();
        if ((TickType_t)(now - lastRecord) >= pdMS_TO_TICKS(500))
        {
            lastRecord = now;
            updateStateRecord();
        }
    }
}
