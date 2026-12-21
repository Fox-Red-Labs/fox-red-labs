/*
 * Copyright (c) 2019 Brett Witherspoon
 * Copyright (c) 2026, rupolom
 * Parts from Zephyr drivers/gpio/gpio_cc13xx_cc26xx.c.
 * SPDX-License-Identifier: Apache-2.0
 * DIO32 to DIO47 of the CC13x4/CC26x4 as a second GPIO port. Zephyr's
 * ti,cc13xx-cc26xx-gpio driver models one 32-bit port (the *31_0 registers) and one
 * instance, so the upper sixteen pins of this family cannot be reached through it. The
 * kit's SPI flash chip select is DIO38, which is why this exists.
 *
 * Pin n of this port is DIO(32 + n). Input and output only: no interrupts (the edge
 * interrupt is shared with the lower port's driver and is left to it).
 *
 * Run on hardware as an output (the SPI flash chip select); input was not run.
 */

#define DT_DRV_COMPAT ti_cc13x4_cc26x4_gpio_hi

#include <errno.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/gpio/gpio_utils.h>

#include <driverlib/gpio.h>
#include <driverlib/ioc.h>
#include <driverlib/prcm.h>

#define SUBG_GPIO_HI_FIRST_DIO 32
#define SUBG_GPIO_HI_MASK      0xFFFFU

struct subg_gpio_hi_data {
	/* gpio_driver_data needs to be first */
	struct gpio_driver_data common;
};

static int subg_gpio_hi_config(const struct device *port, gpio_pin_t pin, gpio_flags_t flags)
{
	uint32_t dio = SUBG_GPIO_HI_FIRST_DIO + pin;
	uint32_t config;

	if (pin > 15) {
		return -EINVAL;
	}
	if ((flags & (GPIO_SINGLE_ENDED | GPIO_INT_ENABLE)) != 0) {
		return -ENOTSUP;
	}

	if ((flags & (GPIO_INPUT | GPIO_OUTPUT)) == 0) { /* disconnected */
		IOCPortConfigureSet(dio, IOC_PORT_GPIO, IOC_NO_IOPULL);
		GPIO_setOutputEnableDio(dio, GPIO_OUTPUT_DISABLE);
		return 0;
	}

	/* Output with the input buffer on is allowed, so the pad level can be read back. */
	config = (flags & GPIO_INPUT) != 0 ? IOC_INPUT_ENABLE : IOC_INPUT_DISABLE;

	config |= IOC_SLEW_DISABLE | IOC_NO_WAKE_UP | IOC_HYST_DISABLE |
		  IOC_CURRENT_2MA | IOC_STRENGTH_AUTO;

	switch (flags & (GPIO_PULL_UP | GPIO_PULL_DOWN)) {
	case 0:
		config |= IOC_NO_IOPULL;
		break;
	case GPIO_PULL_UP:
		config |= IOC_IOPULL_UP;
		break;
	case GPIO_PULL_DOWN:
		config |= IOC_IOPULL_DOWN;
		break;
	default:
		return -EINVAL;
	}

	IOCPortConfigureSet(dio, IOC_PORT_GPIO, config);

	if ((flags & GPIO_OUTPUT) != 0) {
		if ((flags & GPIO_OUTPUT_INIT_HIGH) != 0) {
			HWREG(GPIO_BASE + GPIO_O_DOUTSET47_32) = BIT(pin);
		} else if ((flags & GPIO_OUTPUT_INIT_LOW) != 0) {
			HWREG(GPIO_BASE + GPIO_O_DOUTCLR47_32) = BIT(pin);
		}
		GPIO_setOutputEnableDio(dio, GPIO_OUTPUT_ENABLE);
	} else {
		GPIO_setOutputEnableDio(dio, GPIO_OUTPUT_DISABLE);
	}

	return 0;
}

static int subg_gpio_hi_port_get_raw(const struct device *port, uint32_t *value)
{
	*value = HWREG(GPIO_BASE + GPIO_O_DIN47_32) & SUBG_GPIO_HI_MASK;
	return 0;
}

static int subg_gpio_hi_port_set_bits_raw(const struct device *port, uint32_t mask)
{
	HWREG(GPIO_BASE + GPIO_O_DOUTSET47_32) = mask & SUBG_GPIO_HI_MASK;
	return 0;
}

static int subg_gpio_hi_port_clear_bits_raw(const struct device *port, uint32_t mask)
{
	HWREG(GPIO_BASE + GPIO_O_DOUTCLR47_32) = mask & SUBG_GPIO_HI_MASK;
	return 0;
}

static int subg_gpio_hi_port_set_masked_raw(const struct device *port, uint32_t mask,
					    uint32_t value)
{
	subg_gpio_hi_port_set_bits_raw(port, mask & value);
	subg_gpio_hi_port_clear_bits_raw(port, mask & ~value);
	return 0;
}

static int subg_gpio_hi_port_toggle_bits(const struct device *port, uint32_t mask)
{
	HWREG(GPIO_BASE + GPIO_O_DOUTTGL47_32) = mask & SUBG_GPIO_HI_MASK;
	return 0;
}

static int subg_gpio_hi_pin_interrupt_configure(const struct device *port, gpio_pin_t pin,
						enum gpio_int_mode mode, enum gpio_int_trig trig)
{
	return mode == GPIO_INT_MODE_DISABLED ? 0 : -ENOTSUP;
}

static int subg_gpio_hi_init(const struct device *dev)
{
	/* Same peripheral and power domain as the lower port; enabling twice is harmless. */
	PRCMPowerDomainOn(PRCM_DOMAIN_PERIPH);
	PRCMPeripheralRunEnable(PRCM_PERIPH_GPIO);
	PRCMLoadSet();
	while (!PRCMLoadGet()) {
		continue;
	}
	while (PRCMPowerDomainsAllOn(PRCM_DOMAIN_PERIPH) != PRCM_DOMAIN_POWER_ON) {
		continue;
	}
	return 0;
}

static DEVICE_API(gpio, subg_gpio_hi_api) = {
	.pin_configure = subg_gpio_hi_config,
	.port_get_raw = subg_gpio_hi_port_get_raw,
	.port_set_masked_raw = subg_gpio_hi_port_set_masked_raw,
	.port_set_bits_raw = subg_gpio_hi_port_set_bits_raw,
	.port_clear_bits_raw = subg_gpio_hi_port_clear_bits_raw,
	.port_toggle_bits = subg_gpio_hi_port_toggle_bits,
	.pin_interrupt_configure = subg_gpio_hi_pin_interrupt_configure,
};

static struct subg_gpio_hi_data subg_gpio_hi_data_0;

static const struct gpio_driver_config subg_gpio_hi_cfg_0 = GPIO_COMMON_CONFIG_FROM_DT_INST(0);

DEVICE_DT_INST_DEFINE(0, subg_gpio_hi_init, NULL, &subg_gpio_hi_data_0, &subg_gpio_hi_cfg_0,
		      PRE_KERNEL_1, CONFIG_GPIO_INIT_PRIORITY, &subg_gpio_hi_api);
