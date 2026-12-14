/* STM32 HAL on TI Drivers (SimpleLink Low Power F3 on FreeRTOS): tick, delay, instances, DMA stand-in, NVIC; the peripherals are in the tidrv_*.inc files.
 * See stm32_hal_tidrivers.h and README.md. The chip-independent calls (RCC and PWR accepted, CRC, calendar RTC, accepted-no-effect calls, LL and BSP calls) are the
 * MSPM0 layer's own sources, compiled unchanged by tidrv_shared_*.c. */
#include "stm32_hal_tidrivers.h"
#include <FreeRTOS.h>
#include <task.h>
#include <timers.h>
#include "tidrv_checks.h"
_Static_assert(TC_DMA_M2M == DMA_MEMORY_TO_MEMORY && TC_DMA_PINC == DMA_PINC_ENABLE && TC_DMA_MINC == DMA_MINC_ENABLE && TC_DMA_NORMAL == DMA_NORMAL, "tidrv_checks.h DMA constants");
_Static_assert(TC_DMA_PALIGN_HALF == DMA_PDATAALIGN_HALFWORD && TC_DMA_PALIGN_WORD == DMA_PDATAALIGN_WORD && TC_DMA_MALIGN_HALF == DMA_MDATAALIGN_HALFWORD && TC_DMA_MALIGN_WORD == DMA_MDATAALIGN_WORD, "tidrv_checks.h DMA alignment constants");
_Static_assert(TC_TYPEERASE_PAGES == FLASH_TYPEERASE_PAGES, "tidrv_checks.h erase type");

GPIO_TypeDef fr_gpio_inst[8] = { {0}, {1}, {2}, {3}, {4}, {5}, {6}, {7} };
USART_TypeDef fr_usart_inst[8] = { {0}, {1}, {2}, {3}, {4}, {5}, {6}, {7} };
I2C_TypeDef fr_i2c_inst[4] = { {0}, {1}, {2}, {3} };
SPI_TypeDef fr_spi_inst[4] = { {0}, {1}, {2}, {3} };
ADC_TypeDef fr_adc_inst[3] = { {0}, {1}, {2} };
TIM_TypeDef fr_tim_inst[18] = { {0}, {1}, {2}, {3}, {4}, {5}, {6}, {7}, {8}, {9}, {10}, {11}, {12}, {13}, {14}, {15}, {16}, {17} };

/* ================= tick and delay: FreeRTOS's 1 kHz tick, read through the DPL's ClockP ================= */
volatile uint32_t uwTick;
static volatile uint32_t tick_adj;                 /* milliseconds a program added with HAL_IncTick */
uint32_t HAL_GetTick(void) {
  uint32_t ms = (uint32_t)(ClockP_getSystemTicks64() * ClockP_getSystemTickPeriod() / 1000u) + tick_adj;   /* the tick period is in microseconds (10 on this SDK's FreeRTOS port) */
  uwTick = ms; return ms;
}
void HAL_IncTick(void) { tick_adj += uwTickFreq; }
/* A task may sleep; an interrupt and the FreeRTOS timer task (where the time-base callbacks run) must not block, so they spin. */
static int can_sleep(void) { return xTaskGetSchedulerState() == taskSCHEDULER_RUNNING && !HwiP_inISR() && xTaskGetCurrentTaskHandle() != xTimerGetTimerDaemonTaskHandle(); }
/* Takes a busy flag atomically (a task and an interrupt, or two tasks, cannot both see it clear). 1 when taken. */
static int fr_claim(volatile uint8_t *f) { uintptr_t k = HwiP_disable(); int ok = !*f; if (ok) *f = 1u; HwiP_restore(k); return ok; }
void fr_yield(void) { if (can_sleep()) vTaskDelay(1); else __NOP(); }
/* ST waits at least ms ticks. The target is not computed as (ms + 1) * 1000 (that wraps at about 71 minutes and made HAL_Delay(HAL_MAX_DELAY) return at once):
   the sleep is cut into pieces of at most 60 s (tc_delay_chunk_us); the spin compares elapsed ticks. */
void HAL_Delay(uint32_t ms) {
  if (!ms) return;
  if (can_sleep()) { uint64_t rem = (uint64_t)ms + 1u; uint32_t us; while ((us = tc_delay_chunk_us(&rem)) != 0u) ClockP_usleep(us); return; }
  uint32_t want = ms == 0xFFFFFFFFu ? ms : ms + 1u, t0 = HAL_GetTick(); while ((uint32_t)(HAL_GetTick() - t0) < want) { }
}
void fr_stdio_init(void);
HAL_StatusTypeDef HAL_Init(void) {
  GPIO_init(); fr_stdio_init();
  SystemCoreClock = FR_CPUCLK_HZ;
  HAL_InitTick(15u);
  HAL_MspInit();
  return HAL_OK;
}
HAL_StatusTypeDef HAL_InitTick(uint32_t p) { uwTickPrio = p; return HAL_OK; }
HAL_StatusTypeDef HAL_DeInit(void) { return HAL_OK; }
__weak void HAL_SuspendTick(void) { }
__weak void HAL_ResumeTick(void) { }
uint32_t HAL_SYSTICK_Config(uint32_t ticks) { (void)ticks; return 0u; }
__weak void Error_Handler(void) { __disable_irq(); for (;;) { } }

__weak void SPI_TransferError_Callback(void) { }     /* ST's LL USART-as-SPI examples call it from their interrupt file and define it in main; here it is a no-effect default */

/* ================= NVIC: the TI Drivers own the vectors; ST's interrupt names are FR_IRQ_NONE ================= */
void HAL_NVIC_SetPriority(int irq, uint32_t preempt, uint32_t sub) { (void)irq; (void)preempt; (void)sub; }
void fr_nvic_enable(int irq) { (void)irq; }
void fr_nvic_disable(int irq) { (void)irq; }

/* ================= DMA: memory to memory by software; peripheral channels are accepted (the TI Drivers move their own data with DMA) ================= */
__weak void HAL_DMA_MspInit(DMA_HandleTypeDef *h) { (void)h; }
HAL_StatusTypeDef HAL_DMA_Init(DMA_HandleTypeDef *h) { h->State = HAL_DMA_STATE_READY; h->ErrorCode = 0; return HAL_OK; }
HAL_StatusTypeDef HAL_DMA_DeInit(DMA_HandleTypeDef *h) { h->State = HAL_DMA_STATE_RESET; return HAL_OK; }
/* Software DMA does one thing: a memory to memory copy with both sides incrementing, normal mode and one unit size (tc_dma_m2m_unit). Anything else (a
   peripheral request, a fixed address, circular mode, mixed unit sizes, a misaligned address) returns HAL_ERROR with ErrorCode HAL_DMA_ERROR_NOT_SUPPORTED (0x100)
   and moves nothing: a CPU copy to a peripheral address would corrupt the peripheral and report success. The TI Drivers move their own peripheral data with DMA. */
#define FR_DMA_ERR_NOT_SUPPORTED 0x100u
static HAL_StatusTypeDef dma_copy(DMA_HandleTypeDef *h, uint32_t src, uint32_t dst, uint32_t len) {
  uint32_t unit = tc_dma_m2m_unit(h->Init.Direction, h->Init.PeriphInc, h->Init.MemInc, h->Init.Mode, h->Init.PeriphDataAlignment, h->Init.MemDataAlignment, src, dst);
  if (!unit || len > 0xFFFFFFFFu / unit) { h->ErrorCode = FR_DMA_ERR_NOT_SUPPORTED; return HAL_ERROR; }
  memmove((void *)(uintptr_t)dst, (const void *)(uintptr_t)src, (size_t)len * unit);
  return HAL_OK;
}
HAL_StatusTypeDef HAL_DMA_Start(DMA_HandleTypeDef *h, uint32_t src, uint32_t dst, uint32_t len) {
  if (h->State == HAL_DMA_STATE_BUSY) return HAL_BUSY;
  h->State = HAL_DMA_STATE_BUSY; h->ErrorCode = 0; HAL_StatusTypeDef s = dma_copy(h, src, dst, len); h->State = HAL_DMA_STATE_READY; return s;
}
HAL_StatusTypeDef HAL_DMA_Start_IT(DMA_HandleTypeDef *h, uint32_t src, uint32_t dst, uint32_t len) {
  HAL_StatusTypeDef s = HAL_DMA_Start(h, src, dst, len);
  if (s == HAL_OK) { if (h->XferCpltCallback) h->XferCpltCallback(h); }
  else if (s == HAL_ERROR && h->XferErrorCallback) h->XferErrorCallback(h);
  return s;
}
HAL_StatusTypeDef HAL_DMA_Abort(DMA_HandleTypeDef *h) { h->State = HAL_DMA_STATE_READY; return HAL_OK; }
HAL_StatusTypeDef HAL_DMA_Abort_IT(DMA_HandleTypeDef *h) { h->State = HAL_DMA_STATE_READY; if (h->XferAbortCallback) h->XferAbortCallback(h); return HAL_OK; }
HAL_StatusTypeDef HAL_DMA_PollForTransfer(DMA_HandleTypeDef *h, uint32_t level, uint32_t timeout) { (void)level; (void)timeout; return h->ErrorCode ? HAL_ERROR : HAL_OK; }      /* a transfer is complete when Start returns */
void HAL_DMA_IRQHandler(DMA_HandleTypeDef *h) { (void)h; }
uint32_t HAL_DMA_GetError(DMA_HandleTypeDef *h) { return h->ErrorCode; }

#include "tidrv_gpio.inc"
#include "tidrv_uart.inc"
#include "tidrv_spi.inc"
#include "tidrv_i2c.inc"
#include "tidrv_adc.inc"
#include "tidrv_tim.inc"
#include "tidrv_wdt.inc"
#include "tidrv_flash.inc"
#include "tidrv_crypto.inc"
#include "tidrv_pwr.inc"
