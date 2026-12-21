/* Names the LP-AM13E230 board file (ports/libcanard-am13/board/main.c) uses, mapped to the MSPM33 SDK's. That file is compiled unchanged. */
#ifndef DEVICE_H
#define DEVICE_H
#include "ti_msp_dl_config.h"
#define CPUCLK_FREQ_HZ        CPUCLK_FREQ
#define CANCLK_FREQ_HZ        40000000U              /* the 40 MHz crystal, see mcan.syscfg */
#define APP_MCAN_0_INST       CANFD0
#define MCAN0_INT_IRQn        CANFD0_INT_IRQn
#define DL_SYSCTL_RESET_SYS   DL_SYSCTL_RESET_SYSRST
#define GPIO_LED_PORT         GPIO_LEDS_PORT
#define GPIO_LED_LED4_PIN     GPIO_LEDS_USER_LED_1_PIN
static inline void Device_Init(void) {}              /* SYSCFG_DL_init does all of it on this chip */
#endif
