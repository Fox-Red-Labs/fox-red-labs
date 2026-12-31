/*
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (c) 2026, rupolom
 *
 * See subg_provision.h.
 */
#include "subg_provision.h"

#ifdef SUBG_JOINER_PSKD

#include <FreeRTOS.h>
#include <timers.h>

#include <app/server/CommissioningWindowManager.h>
#include <app/server/Server.h>
#include <platform/CHIPDeviceLayer.h>

#include <openthread/ip6.h>
#include <openthread/joiner.h>
#include <openthread/thread.h>

/* TI's platform log (src/platform/ti/cc13xx_26xx/Logging.cpp). */
extern "C" void cc13xx_26xxLog(const char * msg, ...);

using namespace chip;
using namespace chip::DeviceLayer;

static constexpr uint32_t kRetryMs = 15000;
static TimerHandle_t sRetryTimer;

/* Matter task: open the window on the network only, unless a fabric already owns the device. */
static void OpenWindow(intptr_t)
{
    if (Server::GetInstance().GetFabricTable().FabricCount() != 0)
    {
        return;
    }
    CommissioningWindowManager & mgr = Server::GetInstance().GetCommissioningWindowManager();
    if (mgr.IsCommissioningWindowOpen())
    {
        mgr.CloseCommissioningWindow();
    }
    CHIP_ERROR err = mgr.OpenBasicCommissioningWindow(mgr.MaxCommissioningTimeout(), CommissioningWindowAdvertisement::kDnssdOnly);
    cc13xx_26xxLog(err == CHIP_NO_ERROR ? "subg: on-network commissioning window open"
                                        : "subg: on-network commissioning window failed");
}

/* Thread task, OpenThread lock held. */
static void OnJoined(otError error, void *)
{
    if (error == OT_ERROR_NONE)
    {
        cc13xx_26xxLog("subg: joiner success, starting Thread");
        otThreadSetEnabled(ThreadStackMgrImpl().OTInstance(), true);
        PlatformMgr().ScheduleWork(OpenWindow);
        return;
    }
    cc13xx_26xxLog("subg: joiner failed (%d), retry in %u s", (int) error, (unsigned) (kRetryMs / 1000));
    xTimerStart(sRetryTimer, 0);
}

static void StartJoiner(intptr_t)
{
    ThreadStackMgr().LockThreadStack();
    otInstance * ot = ThreadStackMgrImpl().OTInstance();
    otIp6SetEnabled(ot, true);
    otError error = otJoinerStart(ot, SUBG_JOINER_PSKD, nullptr, "SubG", "matter-subg", "1", nullptr, OnJoined, nullptr);
    ThreadStackMgr().UnlockThreadStack();
    cc13xx_26xxLog("subg: joiner started (%d)", (int) error);
    if (error != OT_ERROR_NONE && error != OT_ERROR_BUSY)
    {
        xTimerStart(sRetryTimer, 0);
    }
}

static void OnRetry(TimerHandle_t)
{
    PlatformMgr().ScheduleWork(StartJoiner);
}

extern "C" void SubgProvisionThread(void)
{
    if (ThreadStackMgr().IsThreadProvisioned())
    {
        cc13xx_26xxLog("subg: Thread network stored, joiner not needed");
        if (!ThreadStackMgr().IsThreadEnabled())
        {
            ThreadStackMgr().SetThreadEnabled(true);
        }
        PlatformMgr().ScheduleWork(OpenWindow);
        return;
    }
    sRetryTimer = xTimerCreate("subgJoin", pdMS_TO_TICKS(kRetryMs), pdFALSE, nullptr, OnRetry);
    PlatformMgr().ScheduleWork(StartJoiner);
}

#else /* no joiner code in the build */

extern "C" void SubgProvisionThread(void) {}

#endif
