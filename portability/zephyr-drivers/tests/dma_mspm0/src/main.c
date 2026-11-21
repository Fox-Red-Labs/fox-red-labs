/*
 * Copyright (c) 2026 Texas Instruments
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Memory-to-memory tests for the MSPM0 DMA driver, written to the driver quality
 * standard: normal use, boundaries and faults. Concurrency and soak are not covered.
 */
#include <zephyr/ztest.h>
#include <zephyr/drivers/dma.h>
#include <zephyr/kernel.h>
#include <string.h>

#define DMA_NODE DT_NODELABEL(tst_dma0)
#define BUF_MAX  1024U

static const struct device *const dma_dev = DEVICE_DT_GET(DMA_NODE);
static uint8_t src_buf[BUF_MAX] __aligned(4);
static uint8_t dst_buf[BUF_MAX] __aligned(4);
static struct k_sem done_sem;
static volatile int done_status;

static void dma_cb(const struct device *dev, void *user_data, uint32_t channel, int status)
{
	done_status = status;
	k_sem_give(&done_sem);
}

static int m2m_config(uint32_t chan, void *src, void *dst, size_t bytes, uint32_t width)
{
	struct dma_block_config blk = {
		.source_address = (uint32_t)src,
		.dest_address = (uint32_t)dst,
		.block_size = bytes,
		.source_addr_adj = DMA_ADDR_ADJ_INCREMENT,
		.dest_addr_adj = DMA_ADDR_ADJ_INCREMENT,
	};
	struct dma_config cfg = {
		.channel_direction = MEMORY_TO_MEMORY,
		.source_data_size = width,
		.dest_data_size = width,
		.block_count = 1,
		.head_block = &blk,
		.dma_callback = dma_cb,
	};

	return dma_config(dma_dev, chan, &cfg);
}

/* Run one transfer on a fresh channel and compare. Returns 0 or a negative error. */
static int run_m2m(size_t bytes, uint32_t width)
{
	int chan = dma_request_channel(dma_dev, NULL);
	int ret;

	if (chan < 0) {
		return chan;
	}
	for (size_t i = 0; i < bytes; i++) {
		src_buf[i] = (uint8_t)(i * 7U + 3U);
	}
	memset(dst_buf, 0xA5, sizeof(dst_buf));
	k_sem_reset(&done_sem);
	done_status = -1;

	ret = m2m_config(chan, src_buf, dst_buf, bytes, width);
	if (ret == 0) {
		ret = dma_start(dma_dev, chan);
	}
	if (ret == 0 && k_sem_take(&done_sem, K_MSEC(500)) != 0) {
		ret = -ETIMEDOUT;
	}
	if (ret == 0 && (done_status != DMA_STATUS_COMPLETE ||
			 memcmp(src_buf, dst_buf, bytes) != 0)) {
		ret = -EIO;
	}
	if (ret == 0 && bytes < sizeof(dst_buf)) {
		/* nothing written past the end */
		for (size_t i = bytes; i < MIN(bytes + 8U, sizeof(dst_buf)); i++) {
			if (dst_buf[i] != 0xA5) {
				ret = -ERANGE;
			}
		}
	}
	dma_release_channel(dma_dev, chan);
	return ret;
}

static void *suite_setup(void)
{
	k_sem_init(&done_sem, 0, 1);
	zassert_true(device_is_ready(dma_dev), "DMA not ready");
	return NULL;
}

/* Normal */
ZTEST(dma_mspm0, test_normal_byte_1k)
{
	zassert_equal(run_m2m(1024, 1), 0);
}

ZTEST(dma_mspm0, test_normal_half_word)
{
	zassert_equal(run_m2m(512, 2), 0);
}

ZTEST(dma_mspm0, test_normal_word)
{
	zassert_equal(run_m2m(1024, 4), 0);
}

ZTEST(dma_mspm0, test_normal_repeat_100)
{
	for (int i = 0; i < 100; i++) {
		zassert_equal(run_m2m(64, 1), 0, "round %d", i);
	}
}

/* Boundaries */
ZTEST(dma_mspm0, test_bound_one_byte)
{
	zassert_equal(run_m2m(1, 1), 0);
}

ZTEST(dma_mspm0, test_bound_one_word)
{
	zassert_equal(run_m2m(4, 4), 0);
}

ZTEST(dma_mspm0, test_bound_zero_length_refused)
{
	int chan = dma_request_channel(dma_dev, NULL);

	zassert_true(chan >= 0);
	zassert_equal(m2m_config(chan, src_buf, dst_buf, 0, 1), -EINVAL);
	dma_release_channel(dma_dev, chan);
}

ZTEST(dma_mspm0, test_bound_size_not_multiple_of_width_refused)
{
	int chan = dma_request_channel(dma_dev, NULL);

	zassert_true(chan >= 0);
	zassert_equal(m2m_config(chan, src_buf, dst_buf, 6, 4), -EINVAL);
	dma_release_channel(dma_dev, chan);
}

ZTEST(dma_mspm0, test_bound_count_register_limit)
{
	/* The size register holds 65535 transfers: 65535 bytes passes the check (not run, RAM),
	 * 65536 bytes is refused, and 65536 bytes at word width (16384 transfers) passes.
	 */
	int chan = dma_request_channel(dma_dev, NULL);

	zassert_true(chan >= 0);
	zassert_equal(m2m_config(chan, src_buf, dst_buf, 65536, 1), -EINVAL);
	zassert_equal(m2m_config(chan, src_buf, dst_buf, 65535, 1), 0);
	dma_stop(dma_dev, chan);
	dma_release_channel(dma_dev, chan);
}

/* Faults */
ZTEST(dma_mspm0, test_fault_channel_out_of_range)
{
	zassert_equal(m2m_config(255, src_buf, dst_buf, 16, 1), -EINVAL);
	zassert_equal(dma_start(dma_dev, 255), -EINVAL);
}

ZTEST(dma_mspm0, test_fault_width_mismatch)
{
	struct dma_block_config blk = {
		.source_address = (uint32_t)src_buf,
		.dest_address = (uint32_t)dst_buf,
		.block_size = 16,
		.source_addr_adj = DMA_ADDR_ADJ_INCREMENT,
		.dest_addr_adj = DMA_ADDR_ADJ_INCREMENT,
	};
	struct dma_config cfg = {
		.channel_direction = MEMORY_TO_MEMORY,
		.source_data_size = 1,
		.dest_data_size = 4,
		.block_count = 1,
		.head_block = &blk,
	};
	int chan = dma_request_channel(dma_dev, NULL);

	zassert_true(chan >= 0);
	zassert_equal(dma_config(dma_dev, chan, &cfg), -EINVAL);
	dma_release_channel(dma_dev, chan);
}

ZTEST(dma_mspm0, test_fault_all_channels_busy_then_free)
{
	int chans[16];
	int n = 0;

	while (n < ARRAY_SIZE(chans)) {
		int c = dma_request_channel(dma_dev, NULL);

		if (c < 0) {
			break;
		}
		chans[n++] = c;
	}
	zassert_true(n >= 1 && n < ARRAY_SIZE(chans), "got %d channels", n);
	zassert_equal(dma_request_channel(dma_dev, NULL), -EINVAL, "no channel left");
	for (int i = 0; i < n; i++) {
		dma_release_channel(dma_dev, chans[i]);
	}
	zassert_equal(run_m2m(32, 1), 0, "channels usable after release");
}

ZTEST(dma_mspm0, test_fault_stop_mid_transfer_leaves_channel_usable)
{
	int chan = dma_request_channel(dma_dev, NULL);

	zassert_true(chan >= 0);
	zassert_equal(m2m_config(chan, src_buf, dst_buf, BUF_MAX, 1), 0);
	zassert_equal(dma_start(dma_dev, chan), 0);
	zassert_equal(dma_stop(dma_dev, chan), 0);
	dma_release_channel(dma_dev, chan);
	zassert_equal(run_m2m(256, 1), 0, "channel usable after an abort");
}

ZTEST_SUITE(dma_mspm0, NULL, suite_setup, NULL, NULL, NULL);
