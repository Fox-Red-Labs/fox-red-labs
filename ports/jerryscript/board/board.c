/*
 * Board layer and REPL for JerryScript on the LP-MSPM33C321A (MSPM33C321A, Cortex-M33 160 MHz, 256 kB RAM) and, with
 * -DFRL_G3519, the LP-MSPM0G3519 (Cortex-M0+ 80 MHz, 128 kB RAM), TI Arm Clang, DriverLib, no RTOS.
 * The text below describes the M33 build (SysConfig); the G3519 build sets the clock and UART0 in hw_init. Back-channel UART UC12 (PA10 TX, PA11 RX) at 115200 with a receive ring filled by the
 * interrupt, SysTick at 1 kHz, the DWT cycle counter. Clock tree: TI's sysctl_mclk_syspll example (jerryscript.syscfg).
 *
 * Console: a "js> " prompt. A typed line is run as a script and its value printed (backspace edits).
 * Ctrl-E starts paste mode: everything up to Ctrl-D is run as one script, then "ok" is printed.
 */
#include <stdint.h>
#include <string.h>
#ifdef FRL_G3519
#define BOARD_NAME "MSPM0G3519"
/* LP-MSPM0G3519 (Cortex-M0+): no SysConfig. SYSPLL to 80 MHz as ports/ulisp/boards/hal.c does it (with the PLL check from the
 * SYSPLL_ERR_01 erratum), UART0 on PA10 (TX) and PA11 (RX), the XDS110 back channel with jumpers J12 and J13 on XDS. */
#include <ti/devices/msp/msp.h>
#include <ti/driverlib/driverlib.h>
#define UART_INST UART0
#define UART_IRQN UART0_INT_IRQn
#define UART_ISR  UART0_IRQHandler
#define HW_RX_EMPTY()   DL_UART_Main_isRXFIFOEmpty(UART_INST)
#define HW_RX_BYTE()    DL_UART_Main_receiveData(UART_INST)
#define HW_TX_FULL()    DL_UART_Main_isTXFIFOFull(UART_INST)
#define HW_TX_BYTE(b)   DL_UART_Main_transmitData(UART_INST, (b))
#define HW_TX_IDLE()    (DL_UART_Main_isTXFIFOEmpty(UART_INST) && !DL_UART_Main_isBusy(UART_INST))
#define HW_RX_CLEAR()   DL_UART_Main_clearInterruptStatus(UART_INST, DL_UART_MAIN_INTERRUPT_RX | DL_UART_MAIN_INTERRUPT_RX_TIMEOUT_ERROR)
#define CPUCLK_FREQ     80000000u
#else
#define BOARD_NAME "MSPM33C321A"
#include "ti_msp_dl_config.h"
#define UART_INST UART_0_INST
#define UART_IRQN UART_0_INST_INT_IRQN
#define UART_ISR  UART_0_INST_IRQHandler
#define HW_RX_EMPTY()   DL_UART_isRXFIFOEmpty(UART_INST)
#define HW_RX_BYTE()    DL_UART_receiveData(UART_INST)
#define HW_TX_FULL()    DL_UART_isTXFIFOFull(UART_INST)
#define HW_TX_BYTE(b)   DL_UART_transmitData(UART_INST, (b))
#define HW_TX_IDLE()    (DL_UART_isTXFIFOEmpty(UART_INST) && !DL_UART_isBusy(UART_INST))
#define HW_RX_CLEAR()   DL_UART_clearInterruptStatus(UART_INST, DL_UART_INTERRUPT_RX | DL_UART_INTERRUPT_RX_TIMEOUT_ERROR)
#endif
#include "jerryscript.h"
#include "engine.h"

#define RXN 1024
static volatile uint8_t rxbuf[RXN];
static volatile uint16_t rxh, rxt;
static volatile uint32_t tick_ms;
static volatile uint8_t script_running, break_req;   /* Ctrl-C (0x03) while a script runs sets break_req instead of entering the ring */

void SysTick_Handler(void) { tick_ms++; }
static void rx_drain(void)
{
    while (!HW_RX_EMPTY()) {
        uint8_t b = HW_RX_BYTE();
        if (b == 0x03 && script_running) { break_req = 1; continue; }
        uint16_t n = (uint16_t)((rxh + 1) % RXN);
        if (n != rxt) { rxbuf[rxh] = b; rxh = n; }
    }
}
void UART_ISR(void)
{
    rx_drain();
    HW_RX_CLEAR();
}

void js_putc(int c)
{
    while (HW_TX_FULL()) {}
    HW_TX_BYTE((uint8_t)c);
}
#ifdef FRL_G3519
/* Cortex-M0+ has no DWT cycle counter: milliseconds times 80,000 plus the SysTick count within the millisecond (wraps like a 32-bit counter). */
uint32_t js_cycles(void)
{
    uint32_t ms, val;
    do { ms = tick_ms; val = SysTick->VAL; } while (ms != tick_ms);
    return ms * (CPUCLK_FREQ / 1000u) + (SysTick->LOAD - val);
}
#else
uint32_t js_cycles(void) { return DWT->CYCCNT; }
#endif
uint32_t js_millis(void) { return tick_ms; }
uint32_t js_cpu_hz(void) { return CPUCLK_FREQ; }
void js_reset(void)
{
    while (!HW_TX_IDLE()) {}
    NVIC_SystemReset();
}
void js_run_state(int running) { if (running) break_req = 0; script_running = (uint8_t)running; }
int js_break_requested(void)
{
    if (!break_req && !HW_RX_EMPTY()) {   /* a lone byte can sit in the FIFO below the interrupt threshold */
        NVIC_DisableIRQ(UART_IRQN); rx_drain(); NVIC_EnableIRQ(UART_IRQN);
    }
    return break_req;
}
void js_fatal_hook(int code) { (void)code; js_reset(); for (;;) {} }

static int getc_nb(void)
{
    if (rxt == rxh) {   /* the prompt also polls the FIFO: the last byte of a short burst can sit below the interrupt threshold */
        NVIC_DisableIRQ(UART_IRQN); rx_drain(); NVIC_EnableIRQ(UART_IRQN);
        if (rxt == rxh) return -1;
    }
    uint8_t b = rxbuf[rxt];
    rxt = (uint16_t)((rxt + 1) % RXN);
    return b;
}
static int getc_wait(void) { int c; while ((c = getc_nb()) < 0) {} return c; }

#define LINEMAX 512
#define PASTEMAX 12288
static char line[LINEMAX];
static char paste[PASTEMAX];

static void banner(void)
{
    jerry_heap_stats_t st; memset(&st, 0, sizeof st); jerry_heap_stats(&st);
    js_puts("\r\nJerryScript "); js_print_u32(JERRY_API_MAJOR_VERSION); js_putc('.'); js_print_u32(JERRY_API_MINOR_VERSION);
    js_putc('.'); js_print_u32(JERRY_API_PATCH_VERSION);
    js_puts(" on " BOARD_NAME ", heap "); js_print_u32((uint32_t)st.size); js_puts(" B, "); js_print_u32((uint32_t)st.allocated_bytes);
    js_puts(" B in use\r\n");
}

#ifdef FRL_G3519
static const DL_SYSCTL_SYSPLLConfig pll_cfg = {
    .inputFreq = DL_SYSCTL_SYSPLL_INPUT_FREQ_16_32_MHZ, .rDivClk2x = 3, .rDivClk1 = 1, .rDivClk0 = 0,
    .enableCLK2x = DL_SYSCTL_SYSPLL_CLK2X_ENABLE, .enableCLK1 = DL_SYSCTL_SYSPLL_CLK1_ENABLE, .enableCLK0 = DL_SYSCTL_SYSPLL_CLK0_DISABLE,
    .sysPLLMCLK = DL_SYSCTL_SYSPLL_MCLK_CLK2X, .sysPLLRef = DL_SYSCTL_SYSPLL_REF_SYSOSC, .qDiv = 9, .pDiv = DL_SYSCTL_SYSPLL_PDIV_2,
};
static uint32_t fcc_count(DL_SYSCTL_FCC_CLOCK_SOURCE src)
{
    uint32_t guard;
    DL_SYSCTL_setFCCPeriods(DL_SYSCTL_FCC_TRIG_CNT_01);
    DL_SYSCTL_configFCC(DL_SYSCTL_FCC_TRIG_TYPE_RISE_RISE, DL_SYSCTL_FCC_TRIG_SOURCE_LFCLK, src);
    DL_SYSCTL_startFCC();
    for (guard = 0; !DL_SYSCTL_isFCCDone() && guard < 70; guard++) delay_cycles(977);
    return DL_SYSCTL_readFCC();
}
static int pll_ratio_ok(void)
{
    uint32_t pll = fcc_count(DL_SYSCTL_FCC_CLOCK_SOURCE_SYSPLLCLK1), osc = fcc_count(DL_SYSCTL_FCC_CLOCK_SOURCE_SYSOSC);
    if (osc == 0) return 0;
    uint32_t ratio = (pll * 1000u) / osc;
    return ratio > 1246 && ratio < 1254;
}
static void hw_init(void)
{
    DL_GPIO_reset(GPIOA); DL_GPIO_enablePower(GPIOA); delay_cycles(32);
    DL_SYSCTL_setBORThreshold(DL_SYSCTL_BOR_THRESHOLD_LEVEL_0);
    DL_SYSCTL_setFlashWaitState(DL_SYSCTL_FLASH_WAIT_STATE_2);
    DL_SYSCTL_setSYSOSCFreq(DL_SYSCTL_SYSOSC_FREQ_BASE);
    DL_SYSCTL_disableHFXT(); DL_SYSCTL_disableSYSPLL();
    DL_SYSCTL_configSYSPLL((DL_SYSCTL_SYSPLLConfig *)&pll_cfg);
    int tries = 0;
    while (!pll_ratio_ok()) {
        if (++tries >= 20) for (;;) {}   /* no PLL: stay silent rather than run at the wrong clock */
        DL_SYSCTL_disableSYSPLL(); DL_SYSCTL_enableSYSPLL();
        while ((DL_SYSCTL_getClockStatus() & DL_SYSCTL_CLK_STATUS_SYSPLL_GOOD) == 0) {}
    }
    DL_SYSCTL_setULPCLKDivider(DL_SYSCTL_ULPCLK_DIV_2);
    DL_SYSCTL_setMCLKSource(SYSOSC, HSCLK, DL_SYSCTL_HSCLK_SOURCE_SYSPLL);
    DL_UART_Main_reset(UART_INST); DL_UART_Main_enablePower(UART_INST); delay_cycles(32);
    DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM21, IOMUX_PINCM21_PF_UART0_TX);   /* PA10 */
    DL_GPIO_initPeripheralInputFunction(IOMUX_PINCM22, IOMUX_PINCM22_PF_UART0_RX);    /* PA11 */
    static const DL_UART_Main_ClockConfig ck = { .clockSel = DL_UART_MAIN_CLOCK_BUSCLK, .divideRatio = DL_UART_MAIN_CLOCK_DIVIDE_RATIO_1 };
    static const DL_UART_Main_Config cfg = {
        .mode = DL_UART_MAIN_MODE_NORMAL, .direction = DL_UART_MAIN_DIRECTION_TX_RX, .flowControl = DL_UART_MAIN_FLOW_CONTROL_NONE,
        .parity = DL_UART_MAIN_PARITY_NONE, .wordLength = DL_UART_MAIN_WORD_LENGTH_8_BITS, .stopBits = DL_UART_MAIN_STOP_BITS_ONE,
    };
    DL_UART_Main_setClockConfig(UART_INST, (DL_UART_Main_ClockConfig *)&ck);
    DL_UART_Main_init(UART_INST, (DL_UART_Main_Config *)&cfg);
    DL_UART_Main_configBaudRate(UART_INST, 40000000, 115200);
    DL_UART_Main_enableFIFOs(UART_INST);
    DL_UART_Main_setRXFIFOThreshold(UART_INST, DL_UART_RX_FIFO_LEVEL_ONE_ENTRY);
    DL_UART_Main_enableInterrupt(UART_INST, DL_UART_MAIN_INTERRUPT_RX | DL_UART_MAIN_INTERRUPT_RX_TIMEOUT_ERROR);
    DL_UART_Main_enable(UART_INST);
    NVIC_ClearPendingIRQ(UART_IRQN);
}
#else
static void hw_init(void)
{
    SYSCFG_DL_init();
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk; DWT->CYCCNT = 0; DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}
#endif

int main(void)
{
    hw_init();
    NVIC_EnableIRQ(UART_IRQN);
    SysTick->CTRL = 0; SysTick->LOAD = CPUCLK_FREQ / 1000 - 1; SysTick->VAL = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_TICKINT_Msk | SysTick_CTRL_ENABLE_Msk;

    js_engine_init();
    banner();
    for (;;) {
        js_puts("js> ");
        size_t n = 0; int c;
        for (;;) {
            c = getc_wait();
            if (c == '\r' || c == '\n') { js_puts("\r\n"); break; }
            if (c == 0x05) {                         /* Ctrl-E: paste mode */
                size_t m = 0; int over = 0;
                while ((c = getc_wait()) != 0x04) { if (m < PASTEMAX - 1) paste[m++] = (char)(c == '\r' ? '\n' : c); else over = 1; }
                if (over) js_puts("paste buffer full\r\n");
                else if (js_run(paste, m, 0) == 0) js_puts("ok\r\n");
                n = (size_t)-1; break;
            }
            if (c == 0x7f || c == 0x08) { if (n) { n--; js_puts("\b \b"); } continue; }
            if (c == 0x03) { n = 0; js_puts("^C"); continue; }
            if (c >= 0x20 && n < LINEMAX - 1) { line[n++] = (char)c; js_putc(c); }
        }
        if (n != (size_t)-1 && n > 0) js_run(line, n, 1);
    }
}
