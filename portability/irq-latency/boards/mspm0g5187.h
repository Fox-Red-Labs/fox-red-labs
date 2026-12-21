/* LP-MSPM0G5187: 80 MHz from the PLL (TI example sysctl_mclk_syspll). SysTick on the CPU clock. Also times sinf/cosf and a divide first. */
#include "../bench_timer.h"
#include <math.h>
#define EXTRA_MATH 1
#define SPARE_IRQ AESADV_INT_IRQn /* line 28, unused here */
#define IRQ_HANDLER AESADV_IRQHandler
#define TIMER_NOW() (SysTick->VAL)
#define TOG_PORT GPIOB
#define TOG_PIN DL_GPIO_PIN_13
#define TOG_SETUP() do { /* PB13 as a plain output */ \
	DL_GPIO_initDigitalOutput(IOMUX_PINCM30); DL_GPIO_clearPins(GPIOB, DL_GPIO_PIN_13); DL_GPIO_enableOutput(GPIOB, DL_GPIO_PIN_13); } while (0)
#define CLKSTATUS_READ() (tm.clkstatus = SYSCTL->SOCLOCK.CLKSTATUS)
#define END_IDLE() __WFI()
