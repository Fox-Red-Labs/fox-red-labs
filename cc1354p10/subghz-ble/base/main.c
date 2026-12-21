/*
 * SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026, rupolom
 */
/*
 * subg base case, FreeRTOS: start-up.
 *
 * One image: OpenThread (CLI on the XDS110 UART) on the sub-GHz radio layer
 * (radio_subg.c) and a BLE peripheral (subg_ble_periph), sharing the CC1354's
 * radio core through TI's DMM (subg_dmm). No application code on top.
 *
 * Order, which matters:
 *   1. drivers
 *   2. the Thread task is created (it registers with DMM when it first runs)
 *   3. DMM policy manager and scheduler are opened
 *   4. the BLE application task is created (it starts ICall and the BLE stack
 *      task and registers that task with DMM)
 *   5. scheduler
 */
#include <stdbool.h>
#include <stdint.h>

#include <FreeRTOS.h>
#include <task.h>

#include <ti/drivers/AESCTRDRBG.h>
#include <ti/drivers/AESECB.h>
#include <ti/drivers/Board.h>
#include <ti/drivers/ECDH.h>
#include <ti/drivers/ECDSA.h>
#include <ti/drivers/ECJPAKE.h>
#include <ti/drivers/GPIO.h>
#include <ti/drivers/NVS.h>
#include <ti/drivers/SHA2.h>

#include <driverlib/vims.h>
#include <inc/hw_memmap.h>

#include <icall.h>
#include "ble_user_config.h"
#include "hal_assert.h"

#include "subg_base_app.h"
#include "subg_diag.h"
#include "subg_dmm.h"

/* BLE stack configuration handed to the stack task by ICall. */
icall_userCfg_t user0Cfg = BLE_USER_CFG;

#define THREAD_TASK_STACK_WORDS (2048)
#define THREAD_TASK_PRIORITY (tskIDLE_PRIORITY + 6) /* BLE stack task: BLE_STACK_TASK_PRIORITY */

static StackType_t  sThreadStack[THREAD_TASK_STACK_WORDS];
static StaticTask_t sThreadTcb;

volatile uint8_t  subg_base_assert_cause;
volatile uint8_t  subg_base_assert_subcause;
volatile uint32_t subg_base_stack_overflows;

static void AssertHandler(uint8_t assertCause, uint8_t assertSubcause)
{
    /* The BLE stack asserted. Keep the cause where a debugger can read it and stop. */
    subg_base_assert_cause    = assertCause;
    subg_base_assert_subcause = assertSubcause;
    /* A local trace build (see subg_diag.h) reports here; otherwise spin below. */
    SUBG_DIAG_FAIL("!! BLE stack assert (hal_assert.h); cause, subcause", assertCause, assertSubcause);
    for (;;)
    {
    }
}

int main(void)
{
    SUBG_DIAG_INIT_EARLY();
    Board_init();
    SUBG_DIAG_INIT_LATE();
    SUBG_DIAG("D02 Board_init done");
    GPIO_init();
    NVS_init();
    ECDH_init();
    ECDSA_init();
    AESECB_init();
    ECJPAKE_init();
    SHA2_init();
    AESCTRDRBG_init();
    SUBG_DIAG("D03 driver init calls done");

    RegisterAssertCback(AssertHandler);

    /* Instruction cache with prefetch, as TI's DMM example. */
    VIMSConfigure(VIMS_BASE, true, true);
    VIMSModeSet(VIMS_BASE, VIMS_MODE_ENABLED);

    if (xTaskCreateStatic(subg_base_thread_task, "subgOT", THREAD_TASK_STACK_WORDS, NULL, THREAD_TASK_PRIORITY,
                          sThreadStack, &sThreadTcb) == NULL)
    {
        SUBG_DIAG("!! Thread task not created");
        for (;;)
        {
        }
    }

    SUBG_DIAG_X("D04 Thread task created; handle", &sThreadTcb);

    user0Cfg.appServiceInfo->timerTickPeriod     = ICall_getTickPeriod();
    user0Cfg.appServiceInfo->timerMaxMillisecond = ICall_getMaxMSecs();

    subg_dmm_open();
    SUBG_DIAG("D05 DMM policy and scheduler open");
    subg_base_ble_start();
    SUBG_DIAG_X("D06 BLE application task created; free heap", xPortGetFreeHeapSize());
    SUBG_DIAG_MONITOR();
    SUBG_DIAG("D07 starting the scheduler");

    vTaskStartScheduler();
    SUBG_DIAG("!! vTaskStartScheduler returned");

    for (;;)
    {
    }
}

void vApplicationStackOverflowHook(TaskHandle_t pxTask, char *pcTaskName)
{
    (void)pxTask;
    (void)pcTaskName;
    subg_base_stack_overflows++;
    SUBG_DIAG(pcTaskName);
    SUBG_DIAG_FAIL("!! stack overflow in the task named above; handle, -", pxTask, 0);
    for (;;)
    {
    }
}
