/*
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (c) 2026, rupolom
 *
 * Watchdog driver for TI CC13x4/CC26x4.
 *
 * This family's watchdog is not the MCU-domain WDT of cc13x2 that Zephyr's
 * wdt_cc13xx_cc26xx.c drives. TI's own driver for it (WatchdogCC26X4.c, SimpleLink SDK)
 * uses three registers in AON_PMCTL: WDTLOCK, WDTLOAD, WDTTEST. It is clocked by SCLK_LF,
 * has no interrupt, resets the device when the counter reaches zero, starts when WDTLOAD
 * is first written and cannot be stopped. The registers are written here in the order that
 * driver uses. The old WDT block is still in the headers. Seen here with Zephyr v4.5.0's
 * driver on that block: the interrupt came, and the board did not start again after the
 * reset (debug probe attached; cause not established).
 */

#define DT_DRV_COMPAT ti_cc13x4_cc26x4_watchdog

#include <zephyr/device.h>
#include <zephyr/drivers/watchdog.h>
#include <zephyr/irq.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include <driverlib/ccfgread.h>
#include <inc/hw_aon_pmctl.h>
#include <inc/hw_memmap.h>
#include <inc/hw_types.h>

LOG_MODULE_REGISTER(wdt_cc13x4_cc26x4, CONFIG_WDT_LOG_LEVEL);

#define WDT_UNLOCK_KEY 0x1ACCE551

struct wdt_cc13x4_cc26x4_data {
	uint32_t reload; /* ticks of SCLK_LF; 0 = no timeout installed */
	bool started;
};

static uint32_t wdt_cc13x4_cc26x4_lf_hz(void)
{
	/* As TI's driver: the LF clock derived from the HF crystal runs at 31250 Hz. */
	if (CCFGRead_SCLK_LF_OPTION() == CCFGREAD_SCLK_LF_OPTION_XOSC_HF_DLF) {
		return 31250;
	}
	return 32768;
}

static void wdt_cc13x4_cc26x4_load(uint32_t ticks, bool set_stall, bool stall)
{
	unsigned int key = irq_lock();

	HWREG(AON_PMCTL_BASE + AON_PMCTL_O_WDTLOCK) = WDT_UNLOCK_KEY;
	/* The write-protect register (WDTLOCK) reads non-zero once the registers are writable. */
	while (HWREG(AON_PMCTL_BASE + AON_PMCTL_O_WDTLOCK) == 0) {
		;
	}
	if (set_stall) {
		HWREG(AON_PMCTL_BASE + AON_PMCTL_O_WDTTEST) = stall ? AON_PMCTL_WDTTEST_STALLEN : 0;
	}
	/* Writing the load value restarts the counter (and starts the watchdog). */
	HWREG(AON_PMCTL_BASE + AON_PMCTL_O_WDTLOAD) = ticks;
	HWREG(AON_PMCTL_BASE + AON_PMCTL_O_WDTLOCK) = 0;

	irq_unlock(key);
}

static int wdt_cc13x4_cc26x4_install_timeout(const struct device *dev,
					     const struct wdt_timeout_cfg *cfg)
{
	struct wdt_cc13x4_cc26x4_data *data = dev->data;
	uint64_t ticks;

	if (data->started) {
		return -EBUSY;
	}
	/* No window, no interrupt (so no callback), and reset is the only action. */
	if (cfg->window.min != 0U || cfg->window.max == 0U) {
		return -EINVAL;
	}
	if (cfg->callback != NULL) {
		return -ENOTSUP;
	}
	if ((cfg->flags & WDT_FLAG_RESET_MASK) != WDT_FLAG_RESET_SOC) {
		return -ENOTSUP;
	}

	ticks = ((uint64_t)cfg->window.max * wdt_cc13x4_cc26x4_lf_hz()) / 1000U;
	/* A load value of 0 resets the device at once. */
	if (ticks == 0U || ticks > UINT32_MAX) {
		return -EINVAL;
	}
	data->reload = (uint32_t)ticks;
	LOG_DBG("reload %u ticks", data->reload);

	return 0;
}

static int wdt_cc13x4_cc26x4_setup(const struct device *dev, uint8_t options)
{
	struct wdt_cc13x4_cc26x4_data *data = dev->data;

	if (data->reload == 0U) {
		return -EINVAL;
	}
	/* The counter runs on SCLK_LF, which keeps running in standby. */
	if (options & WDT_OPT_PAUSE_IN_SLEEP) {
		return -ENOTSUP;
	}

	wdt_cc13x4_cc26x4_load(data->reload, true, (options & WDT_OPT_PAUSE_HALTED_BY_DBG) != 0);
	data->started = true;

	return 0;
}

static int wdt_cc13x4_cc26x4_disable(const struct device *dev)
{
	struct wdt_cc13x4_cc26x4_data *data = dev->data;

	/* Once started it can only be stopped by a device reset. */
	return data->started ? -EPERM : -EFAULT;
}

static int wdt_cc13x4_cc26x4_feed(const struct device *dev, int channel_id)
{
	struct wdt_cc13x4_cc26x4_data *data = dev->data;

	if (channel_id != 0) {
		return -EINVAL;
	}
	if (!data->started) {
		return -EINVAL;
	}

	wdt_cc13x4_cc26x4_load(data->reload, false, false);

	return 0;
}

static DEVICE_API(wdt, wdt_cc13x4_cc26x4_api) = {
	.setup = wdt_cc13x4_cc26x4_setup,
	.disable = wdt_cc13x4_cc26x4_disable,
	.install_timeout = wdt_cc13x4_cc26x4_install_timeout,
	.feed = wdt_cc13x4_cc26x4_feed,
};

static struct wdt_cc13x4_cc26x4_data wdt_cc13x4_cc26x4_data_0;

DEVICE_DT_INST_DEFINE(0, NULL, NULL, &wdt_cc13x4_cc26x4_data_0, NULL, POST_KERNEL,
		      CONFIG_KERNEL_INIT_PRIORITY_DEVICE, &wdt_cc13x4_cc26x4_api);
