/*
 * Copyright (c) 2021 Florin Stancu
 * Copyright (c) 2026, rupolom
 * Parts from Zephyr boards/ti/common/board_antenna.c.
 * SPDX-License-Identifier: Apache-2.0
 * RF driver board hooks for LP-EM-CC1354P10-1: the RF driver's hardware attributes and
 * the antenna switch callback. It does what the rfDriverCallbackAntennaSwitching() that TI's
 * SysConfig tool generates for this board does (same pins, same order),
 * written here with driverlib calls because two of the three switch pins are above DIO31,
 * which Zephyr's in-tree GPIO and pinctrl drivers for this family do not reach.
 *
 * Switch pins (SysConfig, LP_EM_CC1354P10_1): DIO34 = 2.4 GHz path, DIO35 = S1G
 * path, DIO3 = high-PA path. Not confirmed by measurement under Zephyr.
 */
#include <zephyr/init.h>
#include <zephyr/kernel.h>

#include <ti/drivers/rf/RF.h>

#include <driverlib/gpio.h>
#include <driverlib/interrupt.h>
#include <driverlib/ioc.h>
#include <driverlib/rf_common_cmd.h>
#include <driverlib/rf_prop_cmd.h>

#define ANT_DIO_24G     34
#define ANT_DIO_HIGH_PA 3
#define ANT_DIO_SUBG    35

static void ant_callback(RF_Handle client, RF_GlobalEvent events, void *arg);

const RFCC26XX_HWAttrsV2 RFCC26XX_hwAttrs = {
	.hwiPriority = INT_PRI_LEVEL7,
	.swiPriority = 0,
	.xoscHfAlwaysNeeded = true,
	.globalCallback = ant_callback,
	.globalEventMask = RF_GlobalEventRadioSetup | RF_GlobalEventRadioPowerDown,
};

/* Pin as a plain GPIO output at the given level. */
static void ant_gpio(uint32_t dio, uint32_t level)
{
	GPIO_writeDio(dio, level);
	IOCPortConfigureSet(dio, IOC_PORT_GPIO, IOC_STD_OUTPUT);
	GPIO_setOutputEnableDio(dio, GPIO_OUTPUT_ENABLE);
}

/* Pin driven by an RF core output signal (the core switches it with TX/RX). */
static void ant_rfc(uint32_t dio, uint32_t port)
{
	IOCPortConfigureSet(dio, port, IOC_STD_OUTPUT);
}

static void ant_all_off(void)
{
	ant_gpio(ANT_DIO_24G, 0);
	ant_gpio(ANT_DIO_HIGH_PA, 0);
	ant_gpio(ANT_DIO_SUBG, 0);
}

static void ant_callback(RF_Handle client, RF_GlobalEvent events, void *arg)
{
	if (events & RF_GlobalEventRadioSetup) {
		RF_TxPowerTable_PAType pa = (RF_TxPowerTable_PAType)RF_getTxPower(client).paType;
		RF_RadioSetup *setup = (RF_RadioSetup *)arg;
		uint8_t lo_divider = 0;
		bool sub1g;

		ant_all_off();

		switch (setup->common.commandNo) {
		case CMD_RADIO_SETUP:
		case CMD_BLE5_RADIO_SETUP:
			lo_divider = RF_LODIVIDER_MASK & setup->common.loDivider;
			break;
		case CMD_PROP_RADIO_DIV_SETUP:
			lo_divider = RF_LODIVIDER_MASK & setup->prop_div.loDivider;
			break;
		default:
			break;
		}
		sub1g = (lo_divider != 0);

		if (sub1g) {
			if (pa == RF_TxPowerTable_HighPA) {
				/* PA enable --> high PA, LNA enable --> S1G */
				ant_rfc(ANT_DIO_HIGH_PA, IOC_PORT_RFC_GPO3);
				ant_rfc(ANT_DIO_SUBG, IOC_PORT_RFC_GPO0);
			} else {
				/* RF core active --> S1G */
				ant_gpio(ANT_DIO_SUBG, 1);
			}
		} else {
			if (pa == RF_TxPowerTable_HighPA) {
				ant_rfc(ANT_DIO_24G, IOC_PORT_RFC_GPO0);
				ant_rfc(ANT_DIO_HIGH_PA, IOC_PORT_RFC_GPO3);
			} else {
				ant_gpio(ANT_DIO_24G, 1);
			}
		}
	} else if (events & RF_GlobalEventRadioPowerDown) {
		ant_all_off();
	}
}

static int board_antenna_init(void)
{
	ant_all_off();
	return 0;
}

SYS_INIT(board_antenna_init, POST_KERNEL, CONFIG_KERNEL_INIT_PRIORITY_DEVICE);
