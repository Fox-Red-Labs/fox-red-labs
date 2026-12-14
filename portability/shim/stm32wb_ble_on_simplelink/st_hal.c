/* st_hal.c: the small STM32 pieces ST's BLE applications use, on a TI LaunchPad with TI Drivers and FreeRTOS:
 * the tick and HAL_Delay, the Nucleo LEDs and buttons (BSP_LED_*, BSP_PB_*), ST's timer server (HW_TS_*) on TI's clock driver,
 * the low power manager's sleep hook (the sequencer waits here for work), the unique device number, and stand-ins for the
 * trace UART and the one-time-programmable area. ST's own files for these (hw_timerserver.c, stm32_lpm_if.c, hw_uart.c, hw_ipcc.c,
 * system_stm32wbxx.c, main.c) program STM32WB registers and are not compiled.
 *
 * Built with the layer's force-included header and the application's include folders. */
#include "app_common.h"
#include "hw_if.h"
#include "stm32_lpm.h"
#include "stm32_seq.h"
#include "otp.h"
#include "st_vc.h"

#include <FreeRTOS.h>
#include <task.h>
#include <semphr.h>
#include <ti/drivers/GPIO.h>
#include <ti/drivers/dpl/ClockP.h>
#include <ti/drivers/dpl/HwiP.h>
#include <ti/drivers/apps/Button.h>
#include "ti_drivers_config.h"

#ifndef CFG_TS_TICK_VAL
#define CFG_TS_TICK_VAL 1000u
#endif
#ifndef ST_TS_MAX
#define ST_TS_MAX 4u    /* ST's applications create at most two timers (advertising manager plus GPIO switch-off, or the heart-rate measurement) */
#endif
#define TS_MAX ST_TS_MAX

/* ---- time ---- */
uint32_t SystemCoreClock = 48000000u;
HAL_StatusTypeDef HAL_Init(void) { return HAL_OK; }
uint32_t HAL_GetTick(void) { return (uint32_t)(((uint64_t)ClockP_getSystemTicks() * ClockP_getSystemTickPeriod()) / 1000u); }
uint32_t HAL_GetTickFreq(void) { return 1u; }
void HAL_IncTick(void) {}
void HAL_SuspendTick(void) {}
void HAL_ResumeTick(void) {}
void Error_Handler(void) { for (;;) {} }
SCB_Type FR_SCB;
RTC_HandleTypeDef hrtc;
static RTC_TypeDef rtcRegs;
RTC_TypeDef *FR_RtcRegs(void) { rtcRegs.SSR = 0x7FFFu - (uint32_t)(((uint64_t)HAL_GetTick() * 2048u / 1000u) & 0x7FFFu); return &rtcRegs; }
EXTI_HandleTypeDef hexti;
void HAL_EXTI_GenerateSWI(EXTI_HandleTypeDef *h) { (void)h; }
void HAL_NVIC_SystemReset(void) { for (;;) {} }

/* ---- the Bluetooth address words: ST's applications build their address from the unique device number (BleGetBdAddress in app_ble.c);
 * these return the words that rebuild the TI chip's own address, so the address the application prints is the one on the air ---- */
static void addr6(uint8_t a[6]) { StVc_getAddr(a); }
uint32_t FR_GetUDN(void) { uint8_t a[6]; addr6(a); return (uint32_t)a[0] | ((uint32_t)a[1] << 8) | ((uint32_t)a[2] << 16); }
uint32_t FR_GetDeviceID(void) { uint8_t a[6]; addr6(a); return a[3]; }
uint32_t FR_GetSTCompanyID(void) { uint8_t a[6]; addr6(a); return (uint32_t)a[4] | ((uint32_t)a[5] << 8); }
uint8_t *OTP_Read(uint8_t id) { (void)id; return NULL; }       /* no one-time-programmable record: the application builds its address from the device number */

/* ---- GPIO ---- */
void HAL_GPIO_Init(GPIO_TypeDef *port, GPIO_InitTypeDef *init) { (void)port; (void)init; }
void HAL_GPIO_DeInit(GPIO_TypeDef *port, uint32_t pin) { (void)port; (void)pin; }
void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState s) { (void)port; (void)pin; (void)s; }
GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *port, uint16_t pin) { (void)port; (void)pin; return GPIO_PIN_RESET; }
void HAL_GPIO_TogglePin(GPIO_TypeDef *port, uint16_t pin) { (void)port; (void)pin; }
void HAL_NVIC_SetPriority(IRQn_Type irq, uint32_t pre, uint32_t sub) { (void)irq; (void)pre; (void)sub; }
void HAL_NVIC_EnableIRQ(IRQn_Type irq) { (void)irq; }
void HAL_NVIC_DisableIRQ(IRQn_Type irq) { (void)irq; }

/* ---- LEDs: LED1 (blue) and LED3 (red) on the red LED, LED2 (green) on the green LED ---- */
static uint8_t ledOn[3];
static uint32_t ledIdx(Led_TypeDef l) { return (l == LED2) ? CONFIG_GPIO_LED_GREEN : CONFIG_GPIO_LED_RED; }
int32_t BSP_LED_Init(Led_TypeDef l) { (void)l; return BSP_ERROR_NONE; }
int32_t BSP_LED_DeInit(Led_TypeDef l) { (void)l; return BSP_ERROR_NONE; }
#if defined(ST_CONSOLE) && defined(ST_LED_DOUT)
#define ST_LED_DOUT_BIT14() ((*(volatile uint32_t *)ST_LED_DOUT >> 14) & 1u)   /* the red LED is DIO14; ST_LED_DOUT is the board's GPIO DOUT register (build.sh sets it for the CC2340R5) */
#else
#define ST_LED_DOUT_BIT14() 0u
#endif
static void ledLine(Led_TypeDef l, uint32_t want) { StCon_line("led index/want/DOUT_bit14_after", l, want, ST_LED_DOUT_BIT14()); }
int32_t BSP_LED_On(Led_TypeDef l) { if ((unsigned)l > 2u) return BSP_ERROR_WRONG_PARAM; ledOn[l] = 1; GPIO_write(ledIdx(l), 1); ledLine(l, 1); return BSP_ERROR_NONE; }
int32_t BSP_LED_Off(Led_TypeDef l) { if ((unsigned)l > 2u) return BSP_ERROR_WRONG_PARAM; ledOn[l] = 0; GPIO_write(ledIdx(l), 0); ledLine(l, 0); return BSP_ERROR_NONE; }
int32_t BSP_LED_Toggle(Led_TypeDef l) { return ledOn[l] ? BSP_LED_Off(l) : BSP_LED_On(l); }
int32_t BSP_LED_GetState(Led_TypeDef l) { return (unsigned)l > 2u ? 0 : ledOn[l]; }

/* ---- buttons: SW1 and SW2 on the LaunchPad kit's two buttons (the Button driver debounces; callback in interrupt context) ---- */
static Button_Handle btn[2];
static const uint16_t btnPin[2] = { BUTTON_SW1_PIN, BUTTON_SW2_PIN };
static void btnCb(Button_Handle h, Button_EventMask ev)
{
    if (!(ev & Button_EV_CLICKED)) return;
    for (unsigned i = 0; i < 2u; i++)
        if (h == btn[i]) { HAL_GPIO_EXTI_Callback(btnPin[i]); StApp_wake(); }
}
int32_t BSP_PB_Init(Button_TypeDef b, ButtonMode_TypeDef m)
{
    (void)m;
    if ((unsigned)b > 1u) return BSP_ERROR_NONE;               /* SW3: the board has two buttons */
    if (!btn[b]) {
        Button_Params bp;
        Button_Params_init(&bp);
        bp.buttonEventMask = Button_EV_CLICKED;
        bp.buttonCallback = btnCb;
        btn[b] = Button_open(b == 0 ? CONFIG_ST_BTN1 : CONFIG_ST_BTN2, &bp);
    }
    return BSP_ERROR_NONE;
}
int32_t BSP_PB_DeInit(Button_TypeDef b) { (void)b; return BSP_ERROR_NONE; }
int32_t BSP_PB_GetState(Button_TypeDef b) { (void)b; return 0; }
void BSP_PB_IRQHandler(Button_TypeDef b) { (void)b; }

/* ---- timer server on TI's clock driver. Timeouts are in ST's ticks (CFG_TS_TICK_VAL microseconds); the callback runs in the clock's context
 * and, like in ST's timer server, only has to set a sequencer task. ---- */
typedef struct { ClockP_Struct clk; HW_TS_pTimerCb_t cb; uint8_t used, repeat, started; uint32_t proc; } TsTimer;
static TsTimer ts[TS_MAX];
static void tsCb(uintptr_t arg)
{
    TsTimer *t = &ts[arg];
    if (t->cb) t->cb();
    StApp_wake();
}
void HW_TS_Init(HW_TS_InitMode_t mode, RTC_HandleTypeDef *h) { (void)mode; (void)h; }
HW_TS_ReturnStatus_t HW_TS_Create(uint32_t proc, uint8_t *pId, HW_TS_Mode_t mode, HW_TS_pTimerCb_t cb)
{
    for (unsigned i = 0; i < TS_MAX; i++)
        if (!ts[i].used) { ts[i].used = 1; ts[i].repeat = (mode == hw_ts_Repeated); ts[i].cb = cb; ts[i].proc = proc; *pId = (uint8_t)i; return hw_ts_Successful; }
    return hw_ts_Failed;
}
static uint32_t ticksFromTs(uint32_t tsTicks)
{
    uint64_t us = (uint64_t)tsTicks * CFG_TS_TICK_VAL;
    uint32_t t = (uint32_t)(us / ClockP_getSystemTickPeriod());
    return t ? t : 1u;
}
void HW_TS_Start(uint8_t id, uint32_t timeout)
{
    TsTimer *t = &ts[id];
    ClockP_Params p;
    uint32_t n = ticksFromTs(timeout);
    if (t->started) { ClockP_stop(ClockP_handle(&t->clk)); ClockP_destruct(&t->clk); }
    ClockP_Params_init(&p);
    p.period = t->repeat ? n : 0u;
    p.startFlag = true;
    p.arg = id;
    ClockP_construct(&t->clk, tsCb, n, &p);
    t->started = 1u;
}
void HW_TS_Stop(uint8_t id)
{
    TsTimer *t = &ts[id];
    if (t->started) { ClockP_stop(ClockP_handle(&t->clk)); ClockP_destruct(&t->clk); t->started = 0u; }
}
void HW_TS_Delete(uint8_t id) { HW_TS_Stop(id); ts[id].used = 0; }
void HW_TS_RTC_Wakeup_Handler(void) {}

/* ---- the trace UART and the debug hooks: no UART channel is opened by the layer; traces are dropped (st_vctrl.c has a counter) ---- */
void HW_UART_Receive_IT(hw_uart_id_t id, uint8_t *p, uint16_t n, void (*cb)(void)) { (void)id; (void)p; (void)n; (void)cb; }
void HW_UART_Init(hw_uart_id_t id) { (void)id; }
void MX_USART1_UART_Init(void) {}
void HAL_DBGMCU_EnableDBGSleepMode(void) {}
void HAL_DBGMCU_EnableDBGStopMode(void) {}
void HAL_DBGMCU_EnableDBGStandbyMode(void) {}
void HAL_DBGMCU_DisableDBGSleepMode(void) {}
void HAL_DBGMCU_DisableDBGStopMode(void) {}
void HAL_DBGMCU_DisableDBGStandbyMode(void) {}

/* ---- sleep: the sequencer's idle hook (ST's UTIL_SEQ_Idle -> UTIL_LPM_EnterLowPower) waits here until something sets a task ---- */
static SemaphoreHandle_t wakeSem;
static StaticSemaphore_t wakeSemBuf;
void StApp_wake(void)
{
    if (!wakeSem) return;
    if (HwiP_inISR()) { BaseType_t w = pdFALSE; xSemaphoreGiveFromISR(wakeSem, &w); portYIELD_FROM_ISR(w); }
    else xSemaphoreGive(wakeSem);
}
static void lpmSleep(void) { xSemaphoreTake(wakeSem, pdMS_TO_TICKS(100)); }
/* ST's sequencer has no blocking wait of its own: UTIL_SEQ_Idle does something only when low power is on (ST's app_conf.h turns it off when traces are on),
 * and UTIL_SEQ_WaitEvt spins in UTIL_SEQ_EvtIdle. Spinning at the BLE task's priority (FreeRTOS time slicing is off in TI's configuration) starved TI's BLE task:
 * with the console off, the first command never ran. Both places now wait on the wake semaphore. */
void StApp_idleWait(void) { if (wakeSem) xSemaphoreTake(wakeSem, pdMS_TO_TICKS(100)); }
void UTIL_SEQ_EvtIdle(UTIL_SEQ_bm_t TaskId_bm, UTIL_SEQ_bm_t EvtWaited_bm)      /* replaces the weak one in ST's stm32_seq.c */
{
    (void)EvtWaited_bm;
    UTIL_SEQ_Run(~TaskId_bm);
    if (!UTIL_SEQ_IsEvtPend()) StApp_idleWait();
}       /* the 100 ms timeout is a safety net: every source of work calls StApp_wake */
static void lpmNop(void) {}
const struct UTIL_LPM_Driver_s UTIL_PowerDriver = { lpmSleep, lpmNop, lpmSleep, lpmNop, lpmSleep, lpmNop };
void StHal_init(void) { wakeSem = xSemaphoreCreateBinaryStatic(&wakeSemBuf); }
