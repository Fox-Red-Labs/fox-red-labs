/* Fox Red Labs: FreeRTOS task-switch benchmark for the LP-AM243 (R5F core 0), timed the way the ThreadX harness times its switch.
 *
 * The same two-task round trip as the SDK's kernel/freertos/task_switch example (ping, priority 2, gives a semaphore or a task
 * notification to pong, priority 3, and waits for the answer; one iteration is two task switches), but each batch of 1,000
 * iterations is timed with the Cortex-R5 PMU cycle counter, 100 batches, exactly as board/main.c does for ThreadX. The whole run is
 * also timed with the SDK's ClockP_getTimeUsec, the clock the SDK example uses, so one run gives both methods on one loop.
 * Output lines (115200 baud console, DebugP_log): "FR_SEM", "FR_NOTIFY", "FR_DONE". Build: ports/threadx-am243/build-freertos.sh. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <kernel/dpl/DebugP.h>
#include <kernel/dpl/ClockP.h>
#include "ti_drivers_config.h"
#include "ti_board_config.h"
#include "ti_drivers_open_close.h"
#include "ti_board_open_close.h"
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"

#define BATCHES 100
#define PER_BATCH 1000

static inline uint32_t pmu(void) { uint32_t v; __asm__ volatile("mrc p15, 0, %0, c9, c13, 0" : "=r"(v)); return v; }
static void pmu_init(void) {
  uint32_t v;
  __asm__ volatile("mrc p15, 0, %0, c9, c12, 0" : "=r"(v));
  v |= 5u; v &= ~8u;                                   /* E = 1, reset cycle counter, D = 0 (count every cycle) */
  __asm__ volatile("mcr p15, 0, %0, c9, c12, 0" :: "r"(v));
  v = 0x80000000u;
  __asm__ volatile("mcr p15, 0, %0, c9, c12, 1" :: "r"(v));
}

static StackType_t gPingStack[1024] __attribute__((aligned(32))), gPongStack[1024] __attribute__((aligned(32))), gMainStack[4096] __attribute__((aligned(32)));
static StaticTask_t gPingObj, gPongObj, gMainObj;
static TaskHandle_t gPing, gPong;
static StaticSemaphore_t gPingSemObj, gPongSemObj;
static SemaphoreHandle_t gPingSem, gPongSem;
static uint32_t cycles[BATCHES];

static void sort_u32(uint32_t *a, uint32_t n) {
  for (uint32_t gap = n / 2; gap > 0; gap /= 2)
    for (uint32_t i = gap; i < n; i++) { uint32_t v = a[i], j = i; while (j >= gap && a[j - gap] > v) { a[j] = a[j - gap]; j -= gap; } a[j] = v; }
}
static void report(const char *tag, uint64_t us) {
  uint32_t srt[BATCHES]; uint64_t sum = 0;
  memcpy(srt, cycles, sizeof srt); sort_u32(srt, BATCHES);
  for (int i = 0; i < BATCHES; i++) sum += cycles[i];
  /* per batch: 1,000 iterations = 2,000 switches, so cycles per switch = batch cycles / 2000 */
  DebugP_log("%s switches=%d min_cycles=%lu median_cycles=%lu mean_cycles=%lu max_cycles=%lu clockp_total_us=%lu (per switch, times 2000)\r\n", tag,
             BATCHES * PER_BATCH * 2, (unsigned long)srt[0], (unsigned long)srt[BATCHES / 2], (unsigned long)(sum / BATCHES), (unsigned long)srt[BATCHES - 1], (unsigned long)us);
}

static void ping_main(void *arg) {
  (void)arg;
  uint64_t t;
  DebugP_log("\r\nFREERTOS BENCH READY tick_hz=%lu\r\n", (unsigned long)configTICK_RATE_HZ);
  for (int rep = 0; rep < 2; rep++) {                      /* the first pass warms the caches and is not reported */
    t = ClockP_getTimeUsec();
    for (int b = 0; b < BATCHES; b++) {
      uint32_t t0 = pmu();
      for (int i = 0; i < PER_BATCH; i++) { xSemaphoreGive(gPongSem); xSemaphoreTake(gPingSem, portMAX_DELAY); }
      cycles[b] = pmu() - t0;
    }
    t = ClockP_getTimeUsec() - t;
    if (rep) report("FR_SEM", t);
  }
  for (int rep = 0; rep < 2; rep++) {
    t = ClockP_getTimeUsec();
    for (int b = 0; b < BATCHES; b++) {
      uint32_t t0 = pmu();
      for (int i = 0; i < PER_BATCH; i++) { xTaskNotifyGive(gPong); ulTaskNotifyTake(pdTRUE, portMAX_DELAY); }
      cycles[b] = pmu() - t0;
    }
    t = ClockP_getTimeUsec() - t;
    if (rep) report("FR_NOTIFY", t);
  }
  DebugP_log("FR_DONE\r\n");
  vTaskDelete(NULL);
}

static void pong_main(void *arg) {
  (void)arg;
  for (int i = 0; i < 2 * BATCHES * PER_BATCH; i++) { xSemaphoreTake(gPongSem, portMAX_DELAY); xSemaphoreGive(gPingSem); }
  for (int i = 0; i < 2 * BATCHES * PER_BATCH; i++) { ulTaskNotifyTake(pdTRUE, portMAX_DELAY); xTaskNotifyGive(gPing); }
  vTaskDelete(NULL);
}

static void main_task(void *arg) {
  (void)arg;
  Drivers_open();
  Board_driversOpen();
  pmu_init();
  gPingSem = xSemaphoreCreateBinaryStatic(&gPingSemObj);
  gPongSem = xSemaphoreCreateBinaryStatic(&gPongSemObj);
  gPong = xTaskCreateStatic(pong_main, "pong", 1024, NULL, 3, gPongStack, &gPongObj);
  gPing = xTaskCreateStatic(ping_main, "ping", 1024, NULL, 2, gPingStack, &gPingObj);
  vTaskDelete(NULL);
}

int main(void) {
  System_init();
  Board_init();
  xTaskCreateStatic(main_task, "main", 4096, NULL, configMAX_PRIORITIES - 1, gMainStack, &gMainObj);
  vTaskStartScheduler();
  DebugP_assertNoLog(0);
  return 0;
}
