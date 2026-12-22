/*
 * ClockP for Zephyr, replacing hal_ti's kernel/zephyr/dpl/ClockP_zephyr.c in builds of
 * this module: a 68-byte object, and TI's 10 us tick.
 * Copyright (c) 2017, Texas Instruments Incorporated
 * Copyright (c) 2026, rupolom
 * Parts from hal_ti kernel/zephyr/dpl/ClockP_zephyr.c.
 *
 * Why the object: TI's drivers and prebuilt libraries reserve ClockP_STRUCT_SIZE (68) bytes per
 * clock. In hal_ti at 5e2cb42 the object (k_timer + fxn + arg + timeout + period + bool)
 * is 80 bytes with 64-bit kernel timeouts, 12 more than that room. Seen here on the
 * CC1354P10: the clock at the end of RF_Object cleared the first byte of what followed
 * it on every RF_yield(). By the same sizes the three clocks in the Power driver's state
 * overlap each other.
 * 64-bit timeouts cannot simply be turned off: deferred logging selects them.
 *
 * Why the tick: Zephyr's tick
 * here is 1/32768 s = 30.517 us. ClockP_getSystemTickPeriod() can only say 30, so
 * every "microseconds / tick period" in TI's code comes out 1.7 % long:
 *   - RF driver (RFCC26X2_multiMode.c, hal_ti at 5e2cb42): the wake-up before a command with an
 *     absolute start time is 1.7 % of the wait late. 0.5 ms for a BLE connection event
 *     30 ms ahead, against a margin of 314 us (RF_DEFAULT_POWER_UP_MARGIN): by that
 *     arithmetic the radio is not up when the event starts.
 *   - TI's ICall (icall_FreeRTOS.c, SimpleLink SDK 8.30.01.01) has the tick period
 *     compiled in as 10 us, so on a 30.5 us tick its timers would run 3.05 times slow.
 *     No BLE build is part of this folder.
 * With a virtual 10 us tick (100 kHz, what TI's ports for this family use) both are
 * exact: timeouts go to the kernel in microseconds and Zephyr rounds them up to its
 * own tick, at most two kernel ticks (61 us) late.
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>
#include <zephyr/sys/time_units.h>
#include <ti/drivers/dpl/ClockP.h>

#define SUBG_CLOCKP_TICK_US 10U

struct subg_clockp_obj {
	struct k_timer timer; /* .period: period (kernel timeout); .user_data: active flag */
	ClockP_Fxn clock_fxn;
	uintptr_t arg;
	uint32_t timeout; /* in ClockP ticks (10 us) */
};

/* On the bytes used, not sizeof (tail padding with 64-bit timeouts); never memset the
 * object or assign it as a whole. */
BUILD_ASSERT(offsetof(struct subg_clockp_obj, timeout) + sizeof(uint32_t) <= sizeof(ClockP_Struct),
	     "Zephyr clock object does not fit TI's ClockP_Struct");

static inline k_timeout_t to_kernel(uint32_t clockp_ticks)
{
	return K_USEC((uint64_t)clockp_ticks * SUBG_CLOCKP_TICK_US);
}

static void expiry_fxn(struct k_timer *timer_id)
{
	struct subg_clockp_obj *obj = CONTAINER_OF(timer_id, struct subg_clockp_obj, timer);

	if (K_TIMEOUT_EQ(obj->timer.period, K_NO_WAIT)) {
		k_timer_user_data_set(&obj->timer, NULL); /* one-shot: no longer active */
	}
	if (obj->clock_fxn != NULL) {
		obj->clock_fxn(obj->arg);
	}
}

ClockP_Handle ClockP_construct(ClockP_Struct *handle, ClockP_Fxn clockFxn, uint32_t timeout,
			       ClockP_Params *params)
{
	struct subg_clockp_obj *obj = (struct subg_clockp_obj *)handle;
	uint32_t period = (params != NULL) ? params->period : 0U;

	if (handle == NULL) {
		return NULL;
	}

	obj->clock_fxn = clockFxn;
	obj->arg = (params != NULL) ? params->arg : 0U;
	obj->timeout = timeout;

	k_timer_init(&obj->timer, expiry_fxn, NULL);
	obj->timer.period = (period != 0U) ? to_kernel(period) : K_NO_WAIT;
	k_timer_user_data_set(&obj->timer, NULL);

	if (params != NULL && params->startFlag) {
		ClockP_start((ClockP_Handle)handle);
	}

	return (ClockP_Handle)handle;
}

uint32_t ClockP_getSystemTickFreq(void)
{
	return USEC_PER_SEC / SUBG_CLOCKP_TICK_US;
}

uint32_t ClockP_getSystemTickPeriod(void)
{
	return SUBG_CLOCKP_TICK_US;
}

uint32_t ClockP_getSystemTicks(void)
{
	/* wraps after 11.9 hours, as on TI's ports */
	return (uint32_t)(k_ticks_to_us_floor64(k_uptime_ticks()) / SUBG_CLOCKP_TICK_US);
}

void ClockP_Params_init(ClockP_Params *params)
{
	params->arg = 0;
	params->startFlag = false;
	params->period = 0;
}

void ClockP_setTimeout(ClockP_Handle handle, uint32_t timeout)
{
	struct subg_clockp_obj *obj = (struct subg_clockp_obj *)handle;

	obj->timeout = timeout;
}

void ClockP_start(ClockP_Handle handle)
{
	struct subg_clockp_obj *obj = (struct subg_clockp_obj *)handle;
	k_timeout_t period = obj->timer.period; /* k_timer_start() writes it back */

	k_timer_user_data_set(&obj->timer, (void *)1);
	k_timer_start(&obj->timer, to_kernel(obj->timeout), period);
}

void ClockP_stop(ClockP_Handle handle)
{
	struct subg_clockp_obj *obj = (struct subg_clockp_obj *)handle;

	k_timer_stop(&obj->timer);
	k_timer_user_data_set(&obj->timer, NULL);
}

void ClockP_usleep(uint32_t usec)
{
	k_sleep(K_USEC(usec));
}

uint32_t ClockP_getTimeout(ClockP_Handle handle)
{
	struct subg_clockp_obj *obj = (struct subg_clockp_obj *)handle;

	if (!ClockP_isActive(handle)) {
		return obj->timeout;
	}
	return (uint32_t)(k_ticks_to_us_floor64(k_timer_remaining_ticks(&obj->timer)) /
			  SUBG_CLOCKP_TICK_US);
}

bool ClockP_isActive(ClockP_Handle handle)
{
	struct subg_clockp_obj *obj = (struct subg_clockp_obj *)handle;

	return k_timer_user_data_get(&obj->timer) != NULL;
}

void ClockP_destruct(ClockP_Struct *clockP)
{
	struct subg_clockp_obj *obj = (struct subg_clockp_obj *)clockP->data;

	k_timer_stop(&obj->timer);
	k_timer_user_data_set(&obj->timer, NULL);
	obj->clock_fxn = NULL;
	obj->arg = 0;
	obj->timeout = 0;
	obj->timer.period = K_NO_WAIT;
}

/*
 * hal_ti's SemaphoreP_pend() (SemaphoreP_zephyr.c at 5e2cb42) hands its timeout to the
 * kernel as kernel ticks. TI's callers count in ClockP ticks, so scale here
 * (-Wl,--wrap=SemaphoreP_pend). "Forever" passes through.
 *
 * A timeout of 0 is TI's non-blocking try: SemaphoreP_OK if the semaphore was
 * available, SemaphoreP_TIMEOUT if not (FreeRTOS and TI-RTOS ports). hal_ti's port
 * at that revision instead resets the semaphore and returns SemaphoreP_OK (its comment
 * says a timeout of 0 is only used to clear), so a caller that uses 0 as a try would
 * always "succeed". Do the try here. For a binary semaphore that is available the
 * result is the same as hal_ti's reset (count goes to 0, OK).
 */
int __real_SemaphoreP_pend(void *handle, uint32_t timeout);
int __wrap_SemaphoreP_pend(void *handle, uint32_t timeout)
{
	if (timeout == 0U) {
		/* SemaphoreP_OK is 0, SemaphoreP_TIMEOUT is -1 (ti/drivers/dpl/SemaphoreP.h). */
		return (k_sem_take((struct k_sem *)handle, K_NO_WAIT) == 0) ? 0 : -1;
	}
	if (timeout != 0U && timeout != UINT32_MAX) {
		uint64_t kt = k_us_to_ticks_ceil64((uint64_t)timeout * SUBG_CLOCKP_TICK_US);

		timeout = (kt >= UINT32_MAX) ? (UINT32_MAX - 1U) : (uint32_t)kt;
	}
	return __real_SemaphoreP_pend(handle, timeout);
}
