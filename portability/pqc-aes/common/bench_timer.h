/*
 * bench_timer.h: CPU cycle counter for the CC2340R5 (Cortex-M0+) and CC1354P10 (Cortex-M33) bench images.
 *
 * Same method and code as cc2340r5/baremetal/bench_timer.h and
 * cc1354p10/baremetal/bench_timer.h (and mspm0g3507/mcu-bench/sdk-common/bench_timer.h):
 * SysTick runs on the CPU clock (CLKSOURCE = 1), counting down from 0xFFFFFF, and its interrupt
 * counts each wrap. bench_cycles() returns a 64-bit count of CPU cycles since bench_timer_start().
 * At 48 MHz one wrap is 0.35 s. The Cortex-M0+ has no DWT cycle counter, so both chips use SysTick
 * to keep one method.
 *
 * The wrap handler is installed with HwiP_plug in tb.c. Neither SDK's NoRTOS ClockP uses SysTick
 * (F3: SYSTIM; F2: the RTC), so nothing else touches it.
 */
#ifndef BENCH_TIMER_H_
#define BENCH_TIMER_H_
#include <stdint.h>
#include <ti/devices/DeviceFamily.h>
#if defined(DeviceFamily_CC13X4)
#include DeviceFamily_constructPath(cmsis/cc26x4.h)          /* F2 SDK name; the F3 SDK calls it cmsis/device.h */
#include DeviceFamily_constructPath(cmsis/core/core_cm33.h)  /* F2 cc26x4.h does not include the core header */
#else
#include DeviceFamily_constructPath(cmsis/device.h)
#endif
#include DeviceFamily_constructPath(inc/hw_ints.h)

extern volatile uint32_t bench_wraps;

static inline void bench_timer_start(void)
{
	SysTick->CTRL = 0;
	SysTick->LOAD = 0xFFFFFFu;
	SysTick->VAL = 0;
	bench_wraps = 0;
	NVIC_SetPriority(SysTick_IRQn, 0);
	SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_TICKINT_Msk | SysTick_CTRL_ENABLE_Msk;
	__enable_irq();
}

static inline uint64_t bench_cycles(void)
{
	uint32_t hi, lo;

	do {
		hi = bench_wraps;
		lo = SysTick->VAL;
	} while (hi != bench_wraps);
	return ((uint64_t)hi << 24) + (0xFFFFFFu - lo);
}

#endif /* BENCH_TIMER_H_ */
