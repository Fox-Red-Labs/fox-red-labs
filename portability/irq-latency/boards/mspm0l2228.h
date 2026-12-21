/* LP-MSPM0L2228: 32 MHz from SYSOSC (TI example gpio_toggle_output). SysTick on the CPU clock. */
#include "../bench_timer.h"
#define SPARE_IRQ AESADV_INT_IRQn /* line 28, unused here */
#define IRQ_HANDLER AESADV_IRQHandler
#define TIMER_NOW() (SysTick->VAL)
#define TOG_PORT GPIO_LEDS_USER_LED_3_PORT /* PB9, already an output from SYSCFG_DL_init */
#define TOG_PIN GPIO_LEDS_USER_LED_3_PIN
#define TOG_SETUP() do { } while (0)
#define CLKSTATUS_READ() (tm.clkstatus = SYSCTL->SOCLOCK.CLKSTATUS)
#define END_IDLE() __NOP()
