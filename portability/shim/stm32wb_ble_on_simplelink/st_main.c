/* st_main.c: the "main" of an ST application on a TI chip: one FreeRTOS task runs ST's sequencer loop (what main.c's while(1) does on an
 * STM32WB: MX_APPE_Config, MX_APPE_Init, then MX_APPE_Process forever). TI's BLE stack runs in its own task; st_vctrl.c is the bridge.
 *
 * Built with the layer's force-included header and the application's include folders. */
#include "app_common.h"
#include "app_entry.h"
#include "st_vc.h"

#include <FreeRTOS.h>
#include <task.h>
#include <semphr.h>

#ifndef ST_APP_STACK_WORDS
#define ST_APP_STACK_WORDS 384
#endif

static SemaphoreHandle_t upSem;
static StaticSemaphore_t upSemBuf;
static StaticTask_t taskBuf;
static StackType_t taskStack[ST_APP_STACK_WORDS];
uint8_t *StSt_stackBase(void) { return (uint8_t *)taskStack; }
uint32_t StSt_stackBytes(void) { return sizeof(taskStack); }

void StApp_waitStackUp(void) { xSemaphoreTake(upSem, portMAX_DELAY); xSemaphoreGive(upSem); }

static void stTask(void *arg)
{
    (void)arg;
    MX_APPE_Config();
    MX_APPE_Init();
    StTest_init();                                     /* test options (st_test.c); empty in a normal build */
    for (;;) { MX_APPE_Process(); StApp_idleWait(); }      /* the sequencer returns when nothing is pending; wait for work instead of spinning (st_hal.c) */
}

/* Called from TI's App_StackInitDoneHandler. The stack is up: let ST's "radio core boot" finish, and start ST's task the first time. */
static uint8_t started;
void StApp_start(void)
{
    if (!started) {
        started = 1;
        StHal_init();
        upSem = xSemaphoreCreateBinaryStatic(&upSemBuf);
        xTaskCreateStatic(stTask, "stapp", ST_APP_STACK_WORDS, NULL, 1, taskStack, &taskBuf);
    }
    StVc_stackUp();
    xSemaphoreGive(upSem);
}
