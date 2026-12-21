/* LP-MSPM0G3519: 80 MHz from the PLL (TI example sysctl_mclk_syspll). SysTick on the CPU clock. */
#include "../bench_timer.h"
#define SPARE_IRQ AESADV_INT_IRQn /* line 28, unused here */
#define IRQ_HANDLER AESADV_IRQHandler
#define TIMER_NOW() (SysTick->VAL)
#define TOG_PORT GPIOB
#define TOG_PIN DL_GPIO_PIN_22
#define TOG_SETUP() do { /* PB22 as a plain output */ \
	DL_GPIO_initDigitalOutput(IOMUX_PINCM50); DL_GPIO_clearPins(GPIOB, DL_GPIO_PIN_22); DL_GPIO_enableOutput(GPIOB, DL_GPIO_PIN_22); } while (0)
#define CLKSTATUS_READ() (tm.clkstatus = SYSCTL->SOCLOCK.CLKSTATUS)
#define END_IDLE() __NOP() /* not WFI: a sleeping core can make the chip refuse programming */
