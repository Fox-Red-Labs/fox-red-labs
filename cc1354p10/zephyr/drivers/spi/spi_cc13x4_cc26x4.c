/*
 * Copyright (c) 2019 Brett Witherspoon
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * SPI controller for CC13x4/CC26x4. Port of Zephyr v4.5.0
 * drivers/spi/spi_cc13xx_cc26xx.c, which is written against the SSI block of the
 * CC13x2/CC26x2 (driverlib/ssi.h). This family has a different SPI block (hw_spi.h:
 * CTL0/CTL1/CLKCTL/STAT/TXDATA/RXDATA) and driverlib/spi.h in place of ssi.h, so the
 * in-tree driver does not compile here. Same structure, calls renamed, the clock limits
 * taken from SPIConfigSetExpClk() in SDK 8.30 driverlib/spi.c.
 *
 * Controller mode, 8-bit words, MSB or LSB first, chip select by GPIO (3-wire Motorola
 * frame). Polled, one byte at a time, like the original. Power: the PRCM path only; with
 * CONFIG_PM the TI Power driver dependency is set (same resource ids as the cc13x2:
 * PowerCC26XX_PERIPH_SSI0 is what TI's SPICC26X4DMA uses for SPI0).
 *
 * Instances: SPI0 (0x40000000, serial power domain) and SPI1 (0x40008000, peripheral
 * domain). SPI2 and SPI3 exist on the chip but are refused at build time: their power
 * domain and resource ids have not been read.
 *
 * LSB first: CTL1.MSB (hw_spi.h) selects the shift direction. driverlib's
 * SPIConfigSetExpClk() always sets it, and TI's SPICC26X4DMA.c never clears it, so the
 * LSB-first path has no TI code to compare with.
 *
 * Run on hardware with the board's SPI flash (MSB first); the LSB-first path was not run.
 */

#define DT_DRV_COMPAT ti_cc13x4_cc26x4_spi

#define LOG_LEVEL CONFIG_SPI_LOG_LEVEL
#include <zephyr/logging/log.h>
LOG_MODULE_REGISTER(spi_cc13x4_cc26x4);

#include <zephyr/drivers/spi.h>
#include "spi_rtio.h"
#include <zephyr/drivers/pinctrl.h>
#include <zephyr/pm/device.h>
#include <zephyr/pm/policy.h>

#include <driverlib/prcm.h>
#include <driverlib/spi.h>

#ifdef CONFIG_PM
#include <ti/drivers/Power.h>
#include <ti/drivers/power/PowerCC26X2.h>
#endif

#include "spi_context.h"

struct spi_cc13x4_cc26x4_config {
	uint32_t base;
	const struct pinctrl_dev_config *pcfg;
};

struct spi_cc13x4_cc26x4_data {
	struct spi_context ctx;
};

#define CPU_FREQ DT_PROP(DT_PATH(cpus, cpu_0), clock_frequency)

/* CLKCTL.SCR is 10 bits: bit rate = clock / (2 * (SCR + 1)). */
#define SPI_CC13X4_MIN_FREQ (CPU_FREQ / (2 * 1024))

/* TI's DSAMPLE_MED_BITRATE (SPICC26X4DMA.c:140). */
#define SPI_CC13X4_DSAMPLE_FREQ 4000000U

static int spi_cc13x4_cc26x4_configure(const struct device *dev,
				       const struct spi_config *config)
{
	const struct spi_cc13x4_cc26x4_config *cfg = dev->config;
	struct spi_cc13x4_cc26x4_data *data = dev->data;
	struct spi_context *ctx = &data->ctx;
	uint32_t prot;
	int ret;

	if (spi_context_configured(ctx, config)) {
		return 0;
	}

	if (config->operation & SPI_HALF_DUPLEX) {
		LOG_ERR("Half-duplex not supported");
		return -ENOTSUP;
	}

	if (SPI_OP_MODE_GET(config->operation) != SPI_OP_MODE_CONTROLLER) {
		LOG_ERR("Peripheral mode is not supported");
		return -ENOTSUP;
	}

	if (SPI_WORD_SIZE_GET(config->operation) != 8) {
		LOG_ERR("Word sizes other than 8 bits are not supported");
		return -ENOTSUP;
	}

	if (IS_ENABLED(CONFIG_SPI_EXTENDED_MODES) &&
	    (config->operation & SPI_LINES_MASK) != SPI_LINES_SINGLE) {
		LOG_ERR("Multiple lines are not supported");
		return -EINVAL;
	}

	if (!spi_cs_is_gpio(config)) {
		LOG_ERR("Chip select must be a GPIO (cs-gpios)");
		return -EINVAL;
	}

	if (config->frequency < SPI_CC13X4_MIN_FREQ) {
		LOG_ERR("Frequencies lower than %d Hz are not supported", SPI_CC13X4_MIN_FREQ);
		return -EINVAL;
	}

	if (2 * config->frequency > CPU_FREQ) {
		LOG_ERR("Frequency greater than supported in controller mode");
		return -EINVAL;
	}

	if (SPI_MODE_GET(config->operation) & SPI_MODE_CPOL) {
		if (SPI_MODE_GET(config->operation) & SPI_MODE_CPHA) {
			prot = SPI_FRF_MOTO_MODE_3;
		} else {
			prot = SPI_FRF_MOTO_MODE_2;
		}
	} else {
		if (SPI_MODE_GET(config->operation) & SPI_MODE_CPHA) {
			prot = SPI_FRF_MOTO_MODE_1;
		} else {
			prot = SPI_FRF_MOTO_MODE_0;
		}
	}

	ret = pinctrl_apply_state(cfg->pcfg, PINCTRL_STATE_DEFAULT);
	if (ret < 0) {
		LOG_ERR("applying SPI pinctrl state failed");
		return ret;
	}

	ctx->config = config;

	/* Disable the block before making configuration changes */
	SPIDisable(cfg->base);

	/* Empty both FIFOs, as TI's SPICC26X4DMA.c does in flushFifos() before it configures. */
	HWREG(cfg->base + SPI_O_CTL1) |= SPI_CTL1_FIFORST_SET;
	for (volatile int i = 0; i < 8; i++) {
	}
	HWREG(cfg->base + SPI_O_CTL1) &= ~SPI_CTL1_FIFORST_SET;

	SPIConfigSetExpClk(cfg->base, CPU_FREQ, prot, SPI_MODE_CONTROLLER,
			   config->frequency, 8);

	/*
	 * Input sample delay. driverlib's SPIConfigSetExpClk() leaves CLKCTL.DSAMPLE at 0;
	 * TI's SPICC26X4DMA.c sets it to 1 from 4 MHz up (DSAMPLE_MED_BITRATE), which is the
	 * rate TI runs the kit's flash at. Without it the controller samples POCI
	 * before the flash's output is valid. Whether that explains a "device not
	 * ready" seen on hardware without it was not confirmed.
	 */
	if (config->frequency >= SPI_CC13X4_DSAMPLE_FREQ) {
		HWREG(cfg->base + SPI_O_CLKCTL) =
			(HWREG(cfg->base + SPI_O_CLKCTL) & ~SPI_CLKCTL_DSAMPLE_M) |
			(1U << SPI_CLKCTL_DSAMPLE_S);
	}

	/* SPIConfigSetExpClk() wrote CTL1 with MSB first; the block is still disabled. */
	if (config->operation & SPI_TRANSFER_LSB) {
		HWREG(cfg->base + SPI_O_CTL1) &= ~SPI_CTL1_MSB_M;
	}

	if (SPI_MODE_GET(config->operation) & SPI_MODE_LOOP) {
		HWREG(cfg->base + SPI_O_CTL1) |= SPI_CTL1_LBM_ENABLE;
	}

	SPIEnable(cfg->base);

	return 0;
}

static int spi_cc13x4_cc26x4_transceive(const struct device *dev,
					const struct spi_config *config,
					const struct spi_buf_set *tx_bufs,
					const struct spi_buf_set *rx_bufs)
{
	const struct spi_cc13x4_cc26x4_config *cfg = dev->config;
	struct spi_cc13x4_cc26x4_data *data = dev->data;
	struct spi_context *ctx = &data->ctx;
	uint32_t txd, rxd;
	int err;

	spi_context_lock(ctx, false, NULL, NULL, config);
	pm_policy_state_lock_get(PM_STATE_STANDBY, PM_ALL_SUBSTATES);

	err = spi_cc13x4_cc26x4_configure(dev, config);
	if (err) {
		goto done;
	}

	spi_context_buffers_setup(ctx, tx_bufs, rx_bufs, 1);

	spi_context_cs_control(ctx, true);

	do {
		if (spi_context_tx_buf_on(ctx)) {
			txd = *ctx->tx_buf;
		} else {
			txd = 0U;
		}

		SPIDataPut(cfg->base, txd);

		spi_context_update_tx(ctx, 1, 1);

		SPIDataGet(cfg->base, &rxd);

		if (spi_context_rx_buf_on(ctx)) {
			*ctx->rx_buf = rxd;
		}

		spi_context_update_rx(ctx, 1, 1);
	} while (spi_context_tx_on(ctx) || spi_context_rx_on(ctx));

	spi_context_cs_control(ctx, false);

done:
	pm_policy_state_lock_put(PM_STATE_STANDBY, PM_ALL_SUBSTATES);
	spi_context_release(ctx, err);
	return err;
}

static int spi_cc13x4_cc26x4_release(const struct device *dev,
				     const struct spi_config *config)
{
	const struct spi_cc13x4_cc26x4_config *cfg = dev->config;
	struct spi_cc13x4_cc26x4_data *data = dev->data;
	struct spi_context *ctx = &data->ctx;

	if (!spi_context_configured(ctx, config)) {
		return -EINVAL;
	}

	if (SPIBusy(cfg->base)) {
		return -EBUSY;
	}

	spi_context_unlock_unconditionally(ctx);

	return 0;
}

static DEVICE_API(spi, spi_cc13x4_cc26x4_driver_api) = {
	.transceive = spi_cc13x4_cc26x4_transceive,
	.release = spi_cc13x4_cc26x4_release,
#ifdef CONFIG_SPI_RTIO
	.iodev_submit = spi_rtio_iodev_default_submit,
#endif
};

/*
 * SPI0 is in the serial power domain, SPI1 in the peripheral domain (prcm.h; TI's
 * resource table PowerCC26X2.c has PERIPH_SSI1 in DOMAIN_PERIPH).
 */
#define SPI_CC13X4_CC26X4_SPI0_BASE 0x40000000
#define SPI_CC13X4_CC26X4_SPI1_BASE 0x40008000
#define SPI_CC13X4_CC26X4_BASE_OK(n)						\
	BUILD_ASSERT(DT_INST_REG_ADDR(n) == SPI_CC13X4_CC26X4_SPI0_BASE ||	\
		     DT_INST_REG_ADDR(n) == SPI_CC13X4_CC26X4_SPI1_BASE,	\
		     "only SPI0 and SPI1 are supported");

#ifdef CONFIG_PM
#define SPI_CC13X4_CC26X4_POWER_SPI(n)					  \
	do {								  \
		if (DT_INST_REG_ADDR(n) == 0x40000000) {		  \
			Power_setDependency(PowerCC26XX_PERIPH_SSI0);	  \
		} else {						  \
			Power_setDependency(PowerCC26XX_PERIPH_SSI1);	  \
		}							  \
	} while (false)
#else
#define SPI_CC13X4_CC26X4_POWER_SPI(n)					  \
	do {								  \
		uint32_t domain, periph;				  \
									  \
		if (DT_INST_REG_ADDR(n) == 0x40000000) {		  \
			domain = PRCM_DOMAIN_SERIAL;			  \
			periph = PRCM_PERIPH_SPI0;			  \
		} else {						  \
			domain = PRCM_DOMAIN_PERIPH;			  \
			periph = PRCM_PERIPH_SPI1;			  \
		}							  \
		PRCMPowerDomainOn(domain);				  \
									  \
		PRCMPeripheralRunEnable(periph);			  \
		PRCMPeripheralSleepEnable(periph);			  \
		PRCMPeripheralDeepSleepEnable(periph);			  \
									  \
		PRCMLoadSet();						  \
		while (!PRCMLoadGet()) {				  \
			continue;					  \
		}							  \
									  \
		/* Do not touch the block until its domain is on. */	  \
		while (PRCMPowerDomainsAllOn(domain) !=			  \
			PRCM_DOMAIN_POWER_ON) {				  \
			continue;					  \
		}							  \
	} while (false)
#endif

#define SPI_CC13X4_CC26X4_INIT(n)						\
	SPI_CC13X4_CC26X4_BASE_OK(n)						\
	PINCTRL_DT_INST_DEFINE(n);						\
										\
	static int spi_cc13x4_cc26x4_init_##n(const struct device *dev)	\
	{									\
		struct spi_cc13x4_cc26x4_data *data = dev->data;		\
		int err;							\
										\
		SPI_CC13X4_CC26X4_POWER_SPI(n);				\
										\
		err = spi_context_cs_configure_all(&data->ctx);			\
		if (err < 0) {							\
			return err;						\
		}								\
										\
		spi_context_unlock_unconditionally(&data->ctx);			\
										\
		return 0;							\
	}									\
										\
	static const struct spi_cc13x4_cc26x4_config				\
		spi_cc13x4_cc26x4_config_##n = {				\
		.base = DT_INST_REG_ADDR(n),					\
		.pcfg = PINCTRL_DT_INST_DEV_CONFIG_GET(n)			\
	};									\
										\
	static struct spi_cc13x4_cc26x4_data					\
		spi_cc13x4_cc26x4_data_##n = {					\
		SPI_CONTEXT_INIT_LOCK(spi_cc13x4_cc26x4_data_##n, ctx),	\
		SPI_CONTEXT_INIT_SYNC(spi_cc13x4_cc26x4_data_##n, ctx),	\
		SPI_CONTEXT_CS_GPIOS_INITIALIZE(DT_DRV_INST(n), ctx)		\
	};									\
										\
	SPI_DEVICE_DT_INST_DEFINE(n,						\
		spi_cc13x4_cc26x4_init_##n,					\
		NULL,								\
		&spi_cc13x4_cc26x4_data_##n, &spi_cc13x4_cc26x4_config_##n,	\
		POST_KERNEL, CONFIG_SPI_INIT_PRIORITY,				\
		&spi_cc13x4_cc26x4_driver_api);

DT_INST_FOREACH_STATUS_OKAY(SPI_CC13X4_CC26X4_INIT)
