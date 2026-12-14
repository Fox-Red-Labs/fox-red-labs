/* Hardware layer for the LP-MSPM0G5187 LaunchPad build with a simulated sensor input (no ADXL part on the bench).
 * Uses the SDK driverlib and the SysConfig output of the example named in BUILD.md. On the product boards the
 * simulated input is replaced by the ADXL366 and ADXL371 interrupt handlers (not in this session: see ../README.md). */
#include <string.h>
#include "ti_msp_dl_config.h"
#include "dd_hal.h"
#include "dd_store.h"

#define PARAM_FLASH_BASE 0x0001F800u        /* last 2 kB of the 128 kB main flash; the build checks the image ends below it */
static volatile uint32_t g_ms;
void SysTick_Handler(void) { g_ms++; }
uint32_t dd_hal_ms(void) { return g_ms; }
/* CPU cycles from the 1 ms SysTick (count down from LOAD): ms * (LOAD + 1) + (LOAD - VAL); wraps after 2^32 cycles. Used for per-event timing only. */
uint32_t dd_hal_cycles(void) {
    uint32_t m, v;
    do { m = g_ms; v = SysTick->VAL; } while (m != g_ms);
    uint32_t per = SysTick->LOAD + 1u; return m * per + (per - 1u - v);
}

static uint32_t g_cause;                              /* RSTCAUSE clears when read: read once, first */
void dd_hal_init(void) {
    g_cause = (uint32_t)DL_SYSCTL_getResetCause();
    SYSCFG_DL_init();
    DL_SYSTICK_config(CPUCLK_FREQ / 1000u - 1u);       /* 1 ms tick */
    NVIC_EnableIRQ(SysTick_IRQn);
}

void dd_hal_uart_write(const char *s, uint32_t n) { while (n--) DL_UART_Main_transmitDataBlocking(UART_0_INST, (uint8_t)*s++); }
int dd_hal_uart_read(void) { uint8_t b; return DL_UART_Main_receiveDataCheck(UART_0_INST, &b) ? (int)b : -1; }

void dd_hal_led(int on) {
#ifdef DD_LED_ACTIVE_LOW
    if (on) DL_GPIO_clearPins(GPIO_LEDS_PORT, GPIO_LEDS_USER_LED_1_PIN); else DL_GPIO_setPins(GPIO_LEDS_PORT, GPIO_LEDS_USER_LED_1_PIN);
#else
    if (on) DL_GPIO_setPins(GPIO_LEDS_PORT, GPIO_LEDS_USER_LED_1_PIN); else DL_GPIO_clearPins(GPIO_LEDS_PORT, GPIO_LEDS_USER_LED_1_PIN);
#endif
}

static void f_read(uint32_t o, void *d, uint32_t n) { memcpy(d, (const void *)(PARAM_FLASH_BASE + o), n); }
static int f_erase(uint32_t sec) {          /* the journal is two 1 kB sectors */
    uint32_t a = PARAM_FLASH_BASE + sec * DD_SECTOR_BYTES;
    DL_FlashCTL_unprotectSector(FLASHCTL, a, DL_FLASHCTL_REGION_SELECT_MAIN);
    return DL_FlashCTL_eraseMemoryFromRAM(FLASHCTL, a, DL_FLASHCTL_COMMAND_SIZE_SECTOR) == DL_FLASHCTL_COMMAND_STATUS_PASSED ? 0 : -1;
}
static volatile int g_cut;
void dd_hal_arm_cut(int k) { g_cut = k; }
static int f_prog(uint32_t o, const uint32_t w[2]) {
    if (g_cut && --g_cut == 0) DL_SYSCTL_resetDevice(DL_SYSCTL_RESET_BOOT);
    uint32_t t[2] = { w[0], w[1] };
    DL_FlashCTL_unprotectSector(FLASHCTL, PARAM_FLASH_BASE + (o & ~(DD_SECTOR_BYTES - 1u)), DL_FLASHCTL_REGION_SELECT_MAIN);
    return DL_FlashCTL_programMemoryFromRAM64WithECCGenerated(FLASHCTL, PARAM_FLASH_BASE + o, t) == DL_FLASHCTL_COMMAND_STATUS_PASSED ? 0 : -1;
}
/* Reset cause (SDK 2.11 DL_SYSCTL_getResetCause). A user or debugger reset clears the LED latch; a power loss (brown-out,
 * power-up) relights it. Any cause not listed as a user reset counts as power loss. */
uint32_t dd_hal_reset_cause(void) { return g_cause; }
int dd_hal_reset_is_power_loss(void) {
    switch ((DL_SYSCTL_RESET_CAUSE)g_cause) {
    case DL_SYSCTL_RESET_CAUSE_POR_EXTERNAL_NRST: case DL_SYSCTL_RESET_CAUSE_BOOTRST_EXTERNAL_NRST:
    case DL_SYSCTL_RESET_CAUSE_POR_SW_TRIGGERED: case DL_SYSCTL_RESET_CAUSE_BOOTRST_SW_TRIGGERED:
    case DL_SYSCTL_RESET_CAUSE_SYSRST_SW_TRIGGERED: case DL_SYSCTL_RESET_CAUSE_SYSRST_DEBUG_TRIGGERED:
    case DL_SYSCTL_RESET_CAUSE_CPURST_DEBUG_TRIGGERED: return 0;
    default: return 1; }
}
void dd_hal_reset_boot(void) { DL_SYSCTL_resetDevice(DL_SYSCTL_RESET_BOOT); }
static uint16_t f_batt(void) { return 3300; }         /* LaunchPad is USB powered: no VIN_B measurement (product boards: ADC PA22) */
const dd_flash_t dd_hal_flash = { f_read, f_erase, f_prog, f_batt };
