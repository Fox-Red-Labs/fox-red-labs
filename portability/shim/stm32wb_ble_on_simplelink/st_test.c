/* st_test.c: the layer's test options. Nothing here is in a normal build; ST's files are never touched.
 *   -DST_CONSOLE        a console on the LaunchPad kit's serial port (the example's display UART, 115200 8N1): what ST's APP_DBG_MSG prints, one line per
 *                       layer event (connect, disconnect, attribute write, LED pin), and every 5 s a line of memory high-water marks.
 *   -DFR_PB_SCRIPT=<s>  a press of SW1 every <s> seconds: the application's own button callback (HAL_GPIO_EXTI_Callback) is called from a timer,
 *                       the way the HAL layer's -DFR_PB_SCRIPT does it. Nobody has to touch the board.
 * Built with the layer's force-included header and the application's include folders (ST-facing). */
#include "app_common.h"
#include "stm32_seq.h"
#include "st_vc.h"

#if defined(ST_CONSOLE) || defined(FR_PB_SCRIPT) || defined(FR_PB2_SCRIPT)
#include <FreeRTOS.h>
#include <task.h>
#include <ti/drivers/dpl/ClockP.h>

extern uint8_t *StSt_stackBase(void);                  /* st_main.c: the layer's own task stack */
extern uint32_t StSt_stackBytes(void);
extern volatile uint32_t StDbg_written;
#define TASK_BIT (1u << 27)                            /* a sequencer task id no ST application uses (ST's go up to about 16) */

/* "tag a b c" with decimal numbers, no printf: the BLE task's stack is small */
void StCon_line(const char *tag, uint32_t a, uint32_t b, uint32_t c)
{
#ifdef ST_CONSOLE
    char buf[64]; uint32_t n = 0; const uint32_t v[3] = { a, b, c };
    buf[n++] = '@';
    while (*tag && n < 28u) buf[n++] = *tag++;
    for (unsigned k = 0; k < 3u; k++) {
        char t[10]; unsigned m = 0; uint32_t x = v[k];
        buf[n++] = ' ';
        if (x == 0) t[m++] = '0';
        while (x) { t[m++] = (char)('0' + x % 10u); x /= 10u; }
        while (m) buf[n++] = t[--m];
    }
    buf[n++] = '\r'; buf[n++] = '\n';
    StCon_write(buf, n);
#else
    (void)tag; (void)a; (void)b; (void)c;
#endif
}

#ifdef ST_CONSOLE
static uint32_t freeBytes(const uint8_t *base, uint32_t size)    /* untouched 0xA5 fill from the low end of a descending stack */
{
    uint32_t i = 0;
    while (i < size && base[i] == 0xA5u) i++;
    return i;
}
static void statsTask(void)
{
    uint32_t sf = StSt_stackBytes();
    uint32_t stapp = freeBytes(StSt_stackBase(), sf);              /* read before anything below uses this task's stack */
    uint32_t v[8];
    StVc_stats(v);                                                 /* ICall heap: total, free, largest free, minimum free */
    StCon_line("heap_rtos free/min/total", (uint32_t)xPortGetFreeHeapSize(), (uint32_t)xPortGetMinimumEverFreeHeapSize(), (uint32_t)configTOTAL_HEAP_SIZE);
    StCon_line("heap_icall free/largest/total", v[1], v[2], v[0]);
    StCon_line("layer cmds/dropped_evts/unknown_cmds+lastop<<16", v[3], v[4], v[5]);
    StCon_line("layer run/answered+failed<<16", v[6], v[7], 0);
    StCon_line("trace_bytes", StDbg_written, 0, 0);
    StCon_line("stack_stapp free_min/size/-", stapp, sf, 0);
    TaskStatus_t ts[10];
    UBaseType_t n = uxTaskGetSystemState(ts, 10, NULL);
    for (UBaseType_t i = 0; i < n; i++) {
        if (ts[i].pxStackBase == (StackType_t *)StSt_stackBase()) continue;
        StCon_line(ts[i].pcTaskName, (uint32_t)ts[i].usStackHighWaterMark * sizeof(StackType_t), 0, 0);   /* free bytes at the low-water mark */
    }
}
#endif

static ClockP_Struct tickClk;
static volatile uint8_t linked;
static uint32_t linkSecs;
void StTest_link(int up) { linked = (uint8_t)up; linkSecs = 0; }
static uint32_t secs;
static void tickCb(uintptr_t arg)
{
    (void)arg;
    secs++;
#ifdef FR_PB_SCRIPT
    if (secs % FR_PB_SCRIPT == 0u) { HAL_GPIO_EXTI_Callback(BUTTON_SW1_PIN); StApp_wake(); StCon_line("script_press SW1 at s", secs, 0, 0); }
#endif
#ifdef FR_PB2_SCRIPT
    if (linked && ++linkSecs == FR_PB2_SCRIPT) { HAL_GPIO_EXTI_Callback(BUTTON_SW2_PIN); StApp_wake(); StCon_line("script_press SW2 s_after_link", linkSecs, 0, 0); }   /* once per link */
#endif
#ifdef ST_CONSOLE
    if (secs % 5u == 0u) { UTIL_SEQ_SetTask(TASK_BIT, 0); StApp_wake(); }
#endif
}

void StTest_init(void)
{
    ClockP_Params p;
#ifdef ST_CONSOLE
    UTIL_SEQ_RegTask(TASK_BIT, UTIL_SEQ_RFU, statsTask);
    StCon_line("console up; ST app starts", 0, 0, 0);
#endif
    ClockP_Params_init(&p);
    p.period = 1000000u / ClockP_getSystemTickPeriod();
    p.startFlag = true;
    ClockP_construct(&tickClk, tickCb, p.period, &p);
}
#else
void StTest_init(void) {}
void StTest_link(int up) { (void)up; }
void StCon_line(const char *tag, uint32_t a, uint32_t b, uint32_t c) { (void)tag; (void)a; (void)b; (void)c; }
#endif
