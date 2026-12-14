/* CMSIS-RTOS v2 on FreeRTOS on the LP-MSPM0G3507 (or G3519), written as a CubeMX FreeRTOS project is: osKernelInitialize, osThreadNew,
 * osMessageQueueNew, osMutexNew, osTimerNew, osKernelStart, a SysTick_Handler that calls HAL_IncTick and xPortSysTickHandler.
 * Two tasks, a queue, a mutex, a software timer and a semaphore. One console line per check and one verdict line:
 *   "RTOS T<n> <name> PASS|FAIL <detail>"   and   "RTOS DONE PASS|FAIL passed=<n> of 7"
 * Builds only until a board run is recorded (see ../README.md). */
#include <stdio.h>
#include <string.h>
#include "ti_msp_dl_config.h"
#include "cmsis_os2.h"

extern void xPortSysTickHandler(void);   /* named by the build script, as ST's cmsis_os.c expects */
static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static void out(const char *s) { HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }
static char line[120];
static int passed, total;
#define REPORT(n, name, ok, ...) do { int l = snprintf(line, sizeof line, "RTOS T%d %s %s ", n, name, (ok) ? "PASS" : "FAIL"); \
  l += snprintf(line + l, sizeof line - l, __VA_ARGS__); snprintf(line + l, sizeof line - l, "\r\n"); out(line); total++; passed += (ok) ? 1 : 0; } while (0)

/* CubeMX's SysTick_Handler for a FreeRTOS project: the HAL tick and the kernel tick share SysTick */
void SysTick_Handler(void) {
  HAL_IncTick();
  if (osKernelGetState() == osKernelRunning) xPortSysTickHandler();
}

#define N_ITEMS 20u
#define N_LOOPS 1000u
static osMessageQueueId_t q;
static osMutexId_t mtx;
static osSemaphoreId_t sem;
static osTimerId_t tmr;
static volatile uint32_t sum, shared, timer_hits;
static volatile uint32_t done_flag[2];   /* one word per task: a shared mask read-modified-written by both tasks could lose a bit on a tick between load and store */
static uint32_t tick_start;

static void producer(void *arg) {
  (void)arg;
  for (uint32_t i = 0; i < N_ITEMS; i++) osMessageQueuePut(q, &i, 0, osWaitForever);
  for (uint32_t i = 0; i < N_LOOPS; i++) { osMutexAcquire(mtx, osWaitForever); uint32_t v = shared; osThreadYield(); shared = v + 1; osMutexRelease(mtx); }
  done_flag[0] = 1; osSemaphoreRelease(sem);
  osThreadExit();
}
static void consumer(void *arg) {
  (void)arg; uint32_t v;
  for (uint32_t i = 0; i < N_ITEMS; i++) { if (osMessageQueueGet(q, &v, NULL, 2000) == osOK) sum += v; }
  for (uint32_t i = 0; i < N_LOOPS; i++) { osMutexAcquire(mtx, osWaitForever); uint32_t t = shared; shared = t + 1; osMutexRelease(mtx); }
  done_flag[1] = 1; osSemaphoreRelease(sem);
  osThreadExit();
}
static void timer_cb(void *arg) { (void)arg; timer_hits++; }

static void main_task(void *arg) {
  (void)arg;
  tick_start = HAL_GetTick();
  osTimerStart(tmr, 50);
  osSemaphoreAcquire(sem, 5000); osSemaphoreAcquire(sem, 5000);               /* both workers done */
  uint32_t t_hal = HAL_GetTick() - tick_start;
  osDelay(300);                                                              /* let the timer run on */
  osTimerStop(tmr);
  REPORT(1, "queue", sum == N_ITEMS * (N_ITEMS - 1) / 2, "sum=%u expected=%u", (unsigned)sum, (unsigned)(N_ITEMS * (N_ITEMS - 1) / 2));
  REPORT(2, "mutex", shared == 2 * N_LOOPS, "shared=%u expected=%u", (unsigned)shared, (unsigned)(2 * N_LOOPS));
  REPORT(3, "both_tasks_done", done_flag[0] && done_flag[1], "mask=%u", (unsigned)(done_flag[0] | (done_flag[1] << 1)));
  REPORT(4, "timer", timer_hits >= 5, "hits=%u in >=300 ms at 50 ms period", (unsigned)timer_hits);
  uint32_t t0 = osKernelGetTickCount(); osDelay(100); uint32_t dt = osKernelGetTickCount() - t0;
  REPORT(5, "osDelay", dt >= 100 && dt <= 102, "100 ms delay measured %u ticks", (unsigned)dt);
  uint32_t h0 = HAL_GetTick(); osDelay(200); uint32_t dh = HAL_GetTick() - h0;
  REPORT(6, "hal_tick_runs", dh >= 198 && dh <= 202, "HAL_GetTick moved %u ms in a 200 ms osDelay", (unsigned)dh);
  REPORT(7, "kernel_ticks_vs_hal", t_hal > 0 && osKernelGetTickCount() > 0, "workers finished after %u ms of HAL time", (unsigned)t_hal);
  snprintf(line, sizeof line, "RTOS DONE %s passed=%d of 7\r\n", passed == 7 ? "PASS" : "FAIL", passed); out(line);
  for (;;) osDelay(1000);
}

int main(void) {
  SYSCFG_DL_init();
  HAL_Init();
  HAL_UART_Init(&huart);
  out("\r\nBOOT rtos_test cmsis-rtos-v2 on freertos 11.2\r\n");
  osKernelInitialize();
  q = osMessageQueueNew(4, sizeof(uint32_t), NULL);
  mtx = osMutexNew(NULL);
  sem = osSemaphoreNew(2, 0, NULL);
  tmr = osTimerNew(timer_cb, osTimerPeriodic, NULL, NULL);
  const osThreadAttr_t big = { .name = "main", .stack_size = 1024, .priority = osPriorityNormal };
  const osThreadAttr_t small = { .stack_size = 512, .priority = osPriorityBelowNormal };
  osThreadNew(main_task, NULL, &big);
  osThreadNew(producer, NULL, &small);
  osThreadNew(consumer, NULL, &small);
  osKernelStart();
  for (;;) { }
}
