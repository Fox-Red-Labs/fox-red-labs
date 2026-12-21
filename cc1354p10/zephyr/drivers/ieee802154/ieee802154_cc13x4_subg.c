/*
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (c) 2026, rupolom
 *
 * Zephyr ieee802154 driver for the CC13x4 S1G radio (802.15.4g SUN FSK, 500 kbps),
 * on top of the PHY core subg_phy_cc13x4.c.
 *
 * For OpenThread through Zephyr's own glue (NET_L2_OPENTHREAD and
 * modules/openthread/platform/radio.c), at Thread 1.1 level:
 *  - address filter and immediate ACK in software, in the driver's RX thread
 *  - transmit waits for the ACK (radio.c wants IEEE802154_HW_TX_RX_ACK)
 *  - CCA as a separate call; backoff and retries stay in OpenThread's SubMac
 *  - energy scan by sampling RSSI
 * With OpenThread at Thread 1.2 or later (SUBG_MAC_2015 below) it also does what
 * radio_subg.c does for those versions, with the same OpenThread helpers
 * (utils/mac_frame.h): transmit security with the radio's own frame counter, enhanced
 * ACK (secured like the frame it answers), timed transmit, and timestamps on the radio
 * clock. That part depends on OpenThread; the rest of the driver does not.
 * With CONFIG_OPENTHREAD_CSL_RECEIVER (SUBG_CSL) it is also a CSL receiver: receive slots
 * on the radio clock with the receiver off in between, the CSL IE in enhanced ACKs to
 * the CSL peer and in its own 2015 frames, both sent at a fixed start time so the phase
 * in them is right.
 * Not here yet: link metrics IE in the enhanced ACK, the frame-pending source match table (frame pending is always set on
 * ACKs to MAC commands), radio power management.
 */

#define DT_DRV_COMPAT ti_cc13x4_ieee802154g

#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/net/ieee802154_radio.h>
#include <zephyr/net/net_if.h>
#include <zephyr/net/net_pkt.h>
#if defined(CONFIG_NET_L2_OPENTHREAD)
#include <zephyr/net/openthread.h>
#endif
#include <zephyr/sys/byteorder.h>

#include <inc/hw_memmap.h>
#include <inc/hw_fcfg1.h>
#include <inc/hw_types.h>
#include <inc/hw_vims.h>

#include "subg_phy_cc13x4.h"
#include "subg_ot_aes.h"
#include "subg_driver_stats.h"

#if defined(CONFIG_NET_L2_OPENTHREAD) && !defined(CONFIG_OPENTHREAD_THREAD_VERSION_1_1)
#define SUBG_MAC_2015 1
#include <openthread/platform/radio.h>
#include <utils/mac_frame.h>
#if defined(CONFIG_OPENTHREAD_PLATFORM_KEY_REF)
#include <psa/crypto.h>
#endif
#if defined(CONFIG_OPENTHREAD_CSL_RECEIVER)
#define SUBG_CSL 1
#include <zephyr/net/ieee802154_ie.h>
#endif
#endif

/* A frame whose content depends on its own air time (CSL phase) is started this long
 * after "now", so the phase can be written and the frame sealed for the real SFD time.
 * radio_subg.c uses 1500 us with TI's AES hardware; here AES-CCM* runs in software
 * (subg_ot_aes.c shortens it), so the default is longer. subg_stat shows the longest sealing time seen. */
#define SELF_TIMED_LEAD_US ((uint32_t)CONFIG_IEEE802154_CC13X4_SUBG_SELF_TIMED_LEAD_US)

/* Counters for testing ("subg_stat" in the shell); plain increments, read unlocked. */
#if defined(CONFIG_IEEE802154_CC13X4_SUBG_STATS)
static struct subg_driver_stats st; /* subg_driver_stats.h */
#define ST(x) (st.x++)
#else
#define ST(x)
#endif

struct subg_window {
	bool valid;
	uint64_t start_us; /* radio clock */
	uint64_t end_us;
};

LOG_MODULE_REGISTER(ieee802154_cc13x4_subg, CONFIG_IEEE802154_DRIVER_LOG_LEVEL);

#define FCS_LEN 2
#define ACK_LEN 3

#define FCF0_TYPE_MASK   0x07
#define FCF0_TYPE_BEACON 0x00
#define FCF0_TYPE_ACK    0x02
#define FCF0_TYPE_CMD    0x03
#define FCF0_FP          0x10
#define FCF0_AR          0x20
#define FCF0_PANID_COMP  0x40
#define FCF1_DST_MASK    0x0c
#define FCF1_DST_NONE    0x00
#define FCF1_DST_SHORT   0x08
#define FCF1_DST_EXT     0x0c
#define FCF1_VER_MASK    0x30
#define FCF1_VER_2015    0x20
#define FCF1_SRC_MASK    0xc0
#define FCF1_SRC_NONE    0x00
#define FCF1_SRC_EXT     0xc0

struct subg_data {
	struct net_if *iface;
	uint8_t mac[8];          /* EUI-64, big endian */

	struct k_mutex phy_lock; /* the PHY core is not re-entrant */
	struct k_sem rx_sem;     /* given from the RF driver's callback */
	struct k_sem ack_sem;    /* given by the RX thread when the awaited ACK arrives */
	atomic_t ack_wait;       /* 1 while tx() waits for an ACK */
	uint8_t ack_seq;
	bool ack_fp;             /* frame-pending bit of the ACK just received */

	uint16_t pan_id;
	uint16_t short_addr;
	uint8_t ext_addr[8];     /* little endian, as on air */
	bool promiscuous;
	bool started;            /* continuous receive wanted (start() .. stop()) */
	uint16_t channel;
	struct subg_window win, win_next; /* receive slots while not started; phy_lock */
	int8_t cca_threshold;

	ieee802154_event_cb_t event_handler;
	struct subg_phy_stats stats;

#if defined(SUBG_MAC_2015)
	struct k_mutex sec_lock; /* ctx: keys and the frame counter, used by three threads */
	otRadioContext ctx;
#if defined(CONFIG_OPENTHREAD_PLATFORM_KEY_REF)
	psa_key_id_t key_ids[3];
#endif
#endif
};

static struct subg_data subg_data = {
	.pan_id = 0xffff,
	.short_addr = 0xffff,
	.cca_threshold = CONFIG_IEEE802154_CC13X4_SUBG_CCA_THRESHOLD,
};

static K_KERNEL_STACK_DEFINE(subg_rx_stack, CONFIG_IEEE802154_CC13X4_SUBG_RX_STACK_SIZE);
static struct k_thread subg_rx_thread;

/* While continuous receive is off: run the pending receive slot if its end is still
 * ahead, else the one queued behind it, else leave the receiver off (rxSchedule() of
 * radio_subg.c, SLEEP branch). Call with phy_lock held. */
static void subg_win_schedule(struct subg_data *d)
{
	uint64_t now;

	if (d->started || subg_phy_rx_running()) {
		return;
	}
	now = subg_phy_now_us();
	while (d->win.valid && d->win.end_us <= now) {
		d->win = d->win_next;
		d->win_next.valid = false;
	}
	if (d->win.valid && subg_phy_rx_window(d->win.start_us, d->win.end_us) != 0) {
		d->win.valid = false;
	}
}

static void subg_rx_notify(void)
{
	k_sem_give(&subg_data.rx_sem);
}

/* true when the frame is for us. Follows the PAN ID rules of 802.15.4-2006 and, for
 * version 2 frames, the PAN ID compression table of 802.15.4-2015. */
static bool subg_filter(const struct subg_data *d, const uint8_t *f, uint8_t len)
{
	uint8_t type = f[0] & FCF0_TYPE_MASK;
	uint8_t dst = f[1] & FCF1_DST_MASK;
	uint8_t src = f[1] & FCF1_SRC_MASK;
	bool comp = (f[0] & FCF0_PANID_COMP) != 0;
	bool dst_pan;
	uint8_t off = 3;

	if (len < 3) {
		return false;
	}
	if (dst == FCF1_DST_NONE) {
		/* Beacons, and nothing else without a destination (we are no PAN coordinator). */
		return type == FCF0_TYPE_BEACON;
	}

	if ((f[1] & FCF1_VER_MASK) == FCF1_VER_2015) {
		if (src == FCF1_SRC_NONE) {
			dst_pan = !comp;
		} else if (dst == FCF1_DST_EXT && src == FCF1_SRC_EXT) {
			dst_pan = !comp;
		} else {
			dst_pan = true;
		}
	} else {
		dst_pan = true;
	}

	if (dst_pan) {
		uint16_t pan;

		if (len < off + 2) {
			return false;
		}
		pan = sys_get_le16(&f[off]);
		off += 2;
		if (pan != d->pan_id && pan != 0xffff) {
			return false;
		}
	}

	if (dst == FCF1_DST_SHORT) {
		uint16_t a;

		if (len < off + 2) {
			return false;
		}
		a = sys_get_le16(&f[off]);
		return a == d->short_addr || a == 0xffff;
	}
	if (dst == FCF1_DST_EXT) {
		return len >= off + 8 && memcmp(&f[off], d->ext_addr, 8) == 0;
	}
	return false;
}

static uint8_t subg_lqi(int8_t rssi)
{
	int v = ((int)rssi + 100) * 4; /* -100 dBm -> 0, -36 dBm and above -> 255 */

	return (uint8_t)CLAMP(v, 0, 255);
}

static struct net_pkt *subg_make_pkt(struct subg_data *d, const struct subg_phy_frame *fr)
{
	static const uint8_t fcs[FCS_LEN]; /* radio.c counts the FCS in the length; value unused */
	struct net_pkt *pkt;

	pkt = net_pkt_rx_alloc_with_buffer(d->iface, fr->len + FCS_LEN, AF_UNSPEC, 0, K_NO_WAIT);
	if (pkt == NULL) {
		return NULL;
	}
	if (net_pkt_write(pkt, fr->payload, fr->len) < 0 || net_pkt_write(pkt, fcs, FCS_LEN) < 0) {
		net_pkt_unref(pkt);
		return NULL;
	}
	/* Back to the start: ieee802154_handle_ack() in Zephyr's OpenThread glue copies an
	 * ACK with net_pkt_read(), which reads from the cursor. Left at the end, the copy
	 * failed and OpenThread never saw an ACK's contents (seen on hardware: a sleepy
	 * child never acted on frame pending). */
	net_pkt_cursor_init(pkt);
	net_pkt_set_ieee802154_lqi(pkt, subg_lqi(fr->rssi));
	net_pkt_set_ieee802154_rssi_dbm(pkt, fr->rssi);
	return pkt;
}

#if defined(SUBG_MAC_2015)
/* otMacFrameProcessTxSfd(): key index, frame counter and AES-CCM* for a key ID mode 1
 * frame that is not secured yet, and the TX timestamp. sfd_us: end of the SFD on air. */
static int subg_process_tx(struct subg_data *d, otRadioFrame *frame, uint64_t sfd_us)
{
	otError err;
#if defined(CONFIG_IEEE802154_CC13X4_SUBG_STATS)
	uint64_t t0 = subg_phy_now_us();
#endif

	k_mutex_lock(&d->sec_lock, K_FOREVER);
	/* Nonce source in Mac::ExtAddress order: the reverse of what the filter call
	 * hands over (radio_subg.c and OpenThread's own platforms do the same). */
	sys_memcpy_swap(d->ctx.mExtAddress.m8, d->ext_addr, 8);
	d->ctx.mShortAddress = d->short_addr;
	err = otMacFrameProcessTxSfd(frame, sfd_us, &d->ctx);
	k_mutex_unlock(&d->sec_lock);
#if defined(CONFIG_IEEE802154_CC13X4_SUBG_STATS)
	t0 = subg_phy_now_us() - t0;
	if (otMacFrameIsSecurityEnabled(frame)) {
		st.seal_n++;
		st.seal_sum_us += (uint32_t)t0;
		st.seal_hist[t0 < 500 ? 0 : t0 < 1000 ? 1 : t0 < 2000 ? 2 : 3]++;
		if (t0 > st.seal_max_us) {
			st.seal_max_us = (uint32_t)t0;
			st.seal_max_len = frame->mLength;
		}
	}
#endif
	return err == OT_ERROR_NONE ? 0 : -EIO;
}

/* Enhanced ACK for a version 2015 frame, secured like that frame. Returns 0 when sent and
 * fills in what OpenThread wants to know about it. No ACK on any error (unknown key
 * index, no room): the peer retries. */
static int subg_send_enh_ack(struct subg_data *d, const struct subg_phy_frame *fr, bool fpb,
			     struct net_pkt *pkt)
{
	static uint8_t rx_psdu[SUBG_PHY_MAX_PAYLOAD + FCS_LEN];
	static uint8_t ack_psdu[SUBG_PHY_MAX_PAYLOAD + FCS_LEN];
	static otRadioIeInfo ie_info;
	otRadioFrame rx = {0};
	otRadioFrame ack = {0};
	uint8_t ie[OT_ACK_IE_MAX_SIZE];
	uint8_t ie_len = 0;
	bool csl = false;
	uint64_t start_us = 0;
	uint64_t sfd_us;
	int rc;

	memcpy(rx_psdu, fr->payload, fr->len);
	rx.mPsdu = rx_psdu;
	rx.mLength = fr->len + FCS_LEN;
	rx.mInfo.mRxInfo.mRssi = fr->rssi;
	rx.mInfo.mRxInfo.mLqi = subg_lqi(fr->rssi);

	ack.mPsdu = ack_psdu;
	ack.mInfo.mTxInfo.mIeInfo = &ie_info;
#if defined(SUBG_CSL)
	/* CSL IE (template; subg_process_tx() fills period and phase) when we are a CSL
	 * receiver and the frame comes from our CSL peer. */
	k_mutex_lock(&d->sec_lock, K_FOREVER);
	if (d->ctx.mCslPeriod > 0 && otMacFrameSrcAddrMatchCslReceiverPeer(&rx, &d->ctx)) {
		ie_len = otMacFrameGenerateCslIeTemplate(ie);
		csl = true;
	}
	k_mutex_unlock(&d->sec_lock);
#endif
	if (otMacFrameGenerateEnhAck(&rx, fpb, ie, ie_len, &ack) != OT_ERROR_NONE) {
		ST(enh_gen);
		return -EIO;
	}
	if (csl) {
		ST(enh_csl);
	}
	/* The peer takes the CSL phase relative to the SFD of this ACK, so an ACK with a
	 * CSL IE starts at a time fixed before the phase is written; if that start is
	 * missed nothing is sent and the peer retries (see sendAck() in radio_subg.c). */
	if (csl) {
		start_us = subg_phy_now_us() + SELF_TIMED_LEAD_US;
		sfd_us = start_us + SUBG_PHY_TX_START_TO_AIR_US + SUBG_PHY_SHR_US;
	} else {
		sfd_us = subg_phy_now_us() + SUBG_PHY_TX_START_TO_AIR_US + SUBG_PHY_SHR_US;
	}
	if (subg_process_tx(d, &ack, sfd_us) != 0) {
		ST(enh_sec);
		return -EIO;
	}
	if (ack.mLength <= FCS_LEN || ack.mLength - FCS_LEN > SUBG_PHY_MAX_PAYLOAD) {
		return -EIO;
	}

	k_mutex_lock(&d->phy_lock, K_FOREVER);
	if (csl) {
		rc = subg_phy_tx_at(ack.mPsdu, (uint8_t)(ack.mLength - FCS_LEN), start_us, false, 0,
				    false);
	} else {
		rc = subg_phy_tx(ack.mPsdu, (uint8_t)(ack.mLength - FCS_LEN), false);
	}
	k_mutex_unlock(&d->phy_lock);
	if (rc != 0) {
		ST(enh_late);
		return -EIO;
	}

	if (otMacFrameIsSecurityEnabled(&ack)) {
		net_pkt_set_ieee802154_ack_seb(pkt, true);
		net_pkt_set_ieee802154_ack_fc(pkt, otMacFrameGetFrameCounter(&ack));
		net_pkt_set_ieee802154_ack_keyid(pkt, otMacFrameGetKeyId(&ack));
	}
	return 0;
}

static int subg_set_keys(struct subg_data *d, const struct ieee802154_key *keys)
{
	otMacKeyMaterial *slots[3] = {&d->ctx.mPrevKey, &d->ctx.mCurrKey, &d->ctx.mNextKey};
	int rc = 0;

	k_mutex_lock(&d->sec_lock, K_FOREVER);
#if defined(CONFIG_OPENTHREAD_PLATFORM_KEY_REF)
	for (int i = 0; i < 3; i++) {
		if (d->key_ids[i] != 0) {
			subg_ot_aes_key_del(d->key_ids[i]);
			(void)psa_destroy_key(d->key_ids[i]);
			d->key_ids[i] = 0;
		}
	}
#endif
	if (keys == NULL || keys[0].key_value == NULL) {
		d->ctx.mKeyId = 0;
		goto out;
	}
	for (int i = 0; i < 3; i++) {
		if (keys[i].key_value == NULL || keys[i].key_id == NULL) {
			rc = -EINVAL;
			goto out;
		}
#if defined(CONFIG_OPENTHREAD_PLATFORM_KEY_REF)
		{
			/* OpenThread's AES-CCM* takes key references in this build: put the
			 * raw key Zephyr's glue hands over back into a volatile PSA key. */
			psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;

			psa_set_key_type(&attr, PSA_KEY_TYPE_AES);
			psa_set_key_bits(&attr, 128);
			psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_ENCRYPT);
			psa_set_key_algorithm(&attr, PSA_ALG_ECB_NO_PADDING);
			if (psa_import_key(&attr, keys[i].key_value, 16, &d->key_ids[i]) !=
			    PSA_SUCCESS) {
				rc = -EIO;
				goto out;
			}
			subg_ot_aes_key_add(d->key_ids[i], keys[i].key_value);
			slots[i]->mKeyMaterial.mKeyRef = d->key_ids[i];
		}
#else
		memcpy(slots[i]->mKeyMaterial.mKey.m8, keys[i].key_value, 16);
#endif
	}
	/* The counter is not touched on a key change, for the reason given at
	 * otPlatRadioSetMacKey() in radio_subg.c; the old one carries on for ACKs to frames
	 * still sent with the previous key. */
	if (*keys[1].key_id != d->ctx.mKeyId) {
		d->ctx.mPrevMacFrameCounter = d->ctx.mMacFrameCounter;
	}
	d->ctx.mKeyId = *keys[1].key_id;
#if defined(CONFIG_OPENTHREAD_PLATFORM_KEY_REF)
	d->ctx.mKeyType = OT_KEY_TYPE_KEY_REF;
#else
	d->ctx.mKeyType = OT_KEY_TYPE_LITERAL_KEY;
#endif
out:
	k_mutex_unlock(&d->sec_lock);
	return rc;
}
#endif /* SUBG_MAC_2015 */

static void subg_rx_frame(struct subg_data *d, const struct subg_phy_frame *fr)
{
	const uint8_t *f = fr->payload;
	struct net_pkt *pkt;
	bool fpb = false;

	ST(phy_frames);
	if (fr->len < ACK_LEN) {
		ST(drop_short);
		return;
	}

	if ((f[0] & FCF0_TYPE_MASK) == FCF0_TYPE_ACK) {
		bool enh = IS_ENABLED(SUBG_MAC_2015) && (f[1] & FCF1_VER_MASK) == FCF1_VER_2015;

		if ((fr->len == ACK_LEN || enh) && atomic_get(&d->ack_wait) && f[2] == d->ack_seq) {
			pkt = subg_make_pkt(d, fr);
			if (pkt != NULL) {
				(void)ieee802154_handle_ack(d->iface, pkt);
				net_pkt_unref(pkt);
			}
			d->ack_fp = (f[0] & FCF0_FP) != 0;
			atomic_set(&d->ack_wait, 0);
			k_sem_give(&d->ack_sem);
		} else {
			ST(rx_ack_other);
		}
		return;
	}

	if (!d->promiscuous && !subg_filter(d, f, fr->len)) {
#if defined(CONFIG_IEEE802154_CC13X4_SUBG_STATS)
		st.drop_filter++;
		st.last_drop[0] = f[0];
		st.last_drop[1] = f[1];
		st.last_drop[2] = f[2];
		st.last_drop[3] = fr->len;
#endif
		return;
	}

	bool want_ack = (f[0] & FCF0_AR) && !d->promiscuous &&
			(f[1] & FCF1_DST_MASK) != FCF1_DST_NONE;
	bool v2015 = (f[1] & FCF1_VER_MASK) == FCF1_VER_2015;

	/* No source match table yet: say "frame pending" to every MAC command, so a
	 * polling child stays awake for its data. */
	fpb = want_ack && (f[0] & FCF0_TYPE_MASK) == FCF0_TYPE_CMD;

	pkt = subg_make_pkt(d, fr);
	if (pkt == NULL) {
		/* No ACK either: the peer retries, and by then there may be a buffer. */
		LOG_WRN("no RX packet buffer");
		ST(drop_nobuf);
		return;
	}
#if defined(CONFIG_NET_PKT_TIMESTAMP)
	/* The RAT capture is taken at sync found, the end of the SFD. */
	net_pkt_set_timestamp_ns(pkt, (net_time_t)subg_phy_rat_to_us(fr->rat) * NSEC_PER_USEC);
#endif

	if (want_ack && !v2015) {
		/* Immediate ACK. */
		uint8_t ack[ACK_LEN];

		ack[0] = FCF0_TYPE_ACK | (fpb ? FCF0_FP : 0);
		ack[1] = 0;
		ack[2] = f[2];
		k_mutex_lock(&d->phy_lock, K_FOREVER);
		(void)subg_phy_tx(ack, ACK_LEN, false);
		k_mutex_unlock(&d->phy_lock);
		ST(imm_ack);
	} else if (want_ack) {
#if defined(SUBG_MAC_2015)
		if (subg_send_enh_ack(d, fr, fpb, pkt) != 0) {
			fpb = false;
			ST(enh_ack_fail);
		} else {
			ST(enh_ack);
		}
#else
		fpb = false; /* a Thread 1.1 build has nothing to answer a 2015 frame with */
#endif
	}

	net_pkt_set_ieee802154_ack_fpb(pkt, fpb);
	ST(delivered);
	if (net_recv_data(d->iface, pkt) < 0) {
		net_pkt_unref(pkt);
	}
}

static void subg_rx_thread_fn(void *p1, void *p2, void *p3)
{
	struct subg_data *d = p1;
	static struct subg_phy_frame fr;

	ARG_UNUSED(p2);
	ARG_UNUSED(p3);

	for (;;) {
		bool got;

		k_sem_take(&d->rx_sem, K_FOREVER);
		do {
			k_mutex_lock(&d->phy_lock, K_FOREVER);
			got = subg_phy_rx_read(&fr);
			if (!got) {
				subg_win_schedule(d); /* a receive slot may just have ended */
			}
			k_mutex_unlock(&d->phy_lock);
			if (got) {
				subg_rx_frame(d, &fr);
			}
		} while (got);
	}
}

static enum ieee802154_hw_caps subg_get_capabilities(const struct device *dev)
{
	ARG_UNUSED(dev);

	return IEEE802154_HW_FCS | IEEE802154_HW_FILTER | IEEE802154_HW_TX_RX_ACK |
	       IEEE802154_HW_RX_TX_ACK | IEEE802154_HW_ENERGY_SCAN | IEEE802154_HW_PROMISC
#if defined(SUBG_MAC_2015)
	       | IEEE802154_HW_TX_SEC
#if defined(SUBG_CSL)
	       | IEEE802154_HW_RXTIME
#endif
#if defined(CONFIG_NET_PKT_TXTIME)
	       | IEEE802154_HW_TXTIME
#endif
#endif
		;
}

static int subg_cca(const struct device *dev)
{
	struct subg_data *d = dev->data;
	bool clear;

	k_mutex_lock(&d->phy_lock, K_FOREVER);
	clear = subg_phy_channel_clear(d->cca_threshold);
	k_mutex_unlock(&d->phy_lock);
	return clear ? 0 : -EBUSY;
}

static int subg_set_channel(const struct device *dev, uint16_t channel)
{
	struct subg_data *d = dev->data;
	int rc;

	if (channel > SUBG_PHY_CHANNEL_MAX) {
		return -EINVAL;
	}
	k_mutex_lock(&d->phy_lock, K_FOREVER);
	if (channel == d->channel) {
		rc = 0; /* a retune would cut a running receive slot */
	} else {
		rc = subg_phy_set_channel((uint8_t)channel);
		if (rc == 0) {
			d->channel = channel;
			subg_win_schedule(d);
		}
	}
	k_mutex_unlock(&d->phy_lock);
	return rc == 0 ? 0 : -EIO;
}

static int subg_filter_set(const struct device *dev, bool set, enum ieee802154_filter_type type,
			   const struct ieee802154_filter *filter)
{
	struct subg_data *d = dev->data;

	if (!set) {
		return -ENOTSUP;
	}
	switch (type) {
	case IEEE802154_FILTER_TYPE_IEEE_ADDR:
		memcpy(d->ext_addr, filter->ieee_addr, 8);
		return 0;
	case IEEE802154_FILTER_TYPE_SHORT_ADDR:
		d->short_addr = filter->short_addr;
		return 0;
	case IEEE802154_FILTER_TYPE_PAN_ID:
		d->pan_id = filter->pan_id;
		return 0;
	default:
		return -ENOTSUP;
	}
}

static int subg_set_txpower(const struct device *dev, int16_t dbm)
{
	struct subg_data *d = dev->data;
	int rc;

	k_mutex_lock(&d->phy_lock, K_FOREVER);
	rc = subg_phy_set_tx_power((int8_t)CLAMP(dbm, -128, 127));
	k_mutex_unlock(&d->phy_lock);
	return rc == 0 ? 0 : -EIO;
}

static int subg_tx(const struct device *dev, enum ieee802154_tx_mode mode, struct net_pkt *pkt,
		   struct net_buf *frag)
{
	struct subg_data *d = dev->data;
	bool timed = false;
	uint64_t sfd_us = 0;
	bool want_ack;
	int rc;

	switch (mode) {
	case IEEE802154_TX_MODE_DIRECT:
	case IEEE802154_TX_MODE_CCA:
		break;
#if defined(SUBG_MAC_2015) && defined(CONFIG_NET_PKT_TXTIME)
	case IEEE802154_TX_MODE_TXTIME:
	case IEEE802154_TX_MODE_TXTIME_CCA: {
		/* The packet's time is when the end of the SFD is on air. Only its low
		 * 32 bits of microseconds are on the radio clock (Zephyr's glue fills the
		 * upper bits from the system clock), so place it relative to radio "now". */
		uint64_t now = subg_phy_now_us();
		uint32_t sfd32 = (uint32_t)(net_pkt_timestamp_ns(pkt) / NSEC_PER_USEC);

		sfd_us = (uint64_t)((int64_t)now + (int32_t)(sfd32 - (uint32_t)now));
		timed = true;
		break;
	}
#endif
	default:
		return -ENOTSUP;
	}
	if (frag->len < ACK_LEN || frag->len > SUBG_PHY_MAX_PAYLOAD) {
		return -EINVAL;
	}

	if (mode == IEEE802154_TX_MODE_CCA && subg_cca(dev) != 0) {
		ST(cca_busy);
		return -EBUSY;
	}
	ST(tx);

#if defined(SUBG_MAC_2015)
	{
		/* Security after CCA, so a busy channel burns no frame counter. A retry
		 * comes back already secured and is left alone. */
		static otRadioIeInfo ie_info;
		otRadioFrame f = {0};

		f.mPsdu = frag->data;
		f.mLength = frag->len + FCS_LEN;
		f.mInfo.mTxInfo.mIeInfo = &ie_info;
		f.mInfo.mTxInfo.mIsSecurityProcessed = net_pkt_ieee802154_frame_secured(pkt);
		f.mInfo.mTxInfo.mIsHeaderUpdated = net_pkt_ieee802154_mac_hdr_rdy(pkt);
#if defined(SUBG_CSL)
		/* Our own 2015 frames may carry a CSL IE with our phase: start them at a
		 * known time, like a CSL enhanced ACK. Not a secured retry, whose IE is
		 * frozen. A late start is still sent. */
		if (!timed && d->ctx.mCslPeriod > 0 &&
		    (frag->data[1] & FCF1_VER_MASK) == FCF1_VER_2015 &&
		    !f.mInfo.mTxInfo.mIsSecurityProcessed) {
			sfd_us = subg_phy_now_us() + SELF_TIMED_LEAD_US + SUBG_PHY_TX_START_TO_AIR_US +
				 SUBG_PHY_SHR_US;
			timed = true;
		}
#endif
		if (!timed) {
			sfd_us = subg_phy_now_us() + SUBG_PHY_TX_START_TO_AIR_US + SUBG_PHY_SHR_US;
		}
		if (subg_process_tx(d, &f, sfd_us) != 0) {
			return -EIO;
		}
		net_pkt_set_ieee802154_frame_secured(pkt, f.mInfo.mTxInfo.mIsSecurityProcessed);
		net_pkt_set_ieee802154_mac_hdr_rdy(pkt, f.mInfo.mTxInfo.mIsHeaderUpdated);
	}
#endif

	want_ack = (frag->data[0] & FCF0_AR) != 0;
	if (want_ack) {
		d->ack_seq = frag->data[2];
		d->ack_fp = false;
		k_sem_reset(&d->ack_sem);
		atomic_set(&d->ack_wait, 1);
	}

	k_mutex_lock(&d->phy_lock, K_FOREVER);
	if (d->event_handler != NULL) {
		d->event_handler(dev, IEEE802154_EVENT_TX_STARTED, (void *)frag);
	}
	if (timed) {
		ST(tx_timed);
	}
	if (want_ack && !d->started) {
		ST(tx_rxoff);
		/* Sent while the receiver is off (a sleepy device): keep it on for the ACK. */
		(void)subg_phy_rx_start();
	}
	if (timed) {
		rc = subg_phy_tx_at(frag->data, (uint8_t)frag->len,
				    sfd_us - SUBG_PHY_SHR_US - SUBG_PHY_TX_START_TO_AIR_US,
				    mode == IEEE802154_TX_MODE_TXTIME_CCA, d->cca_threshold, true);
	} else {
		rc = subg_phy_tx(frag->data, (uint8_t)frag->len, false);
	}
	k_mutex_unlock(&d->phy_lock);
	rc = (rc == 0) ? 0 : (rc == -16) ? -EBUSY : -EIO;

	if (rc != 0) {
		ST(tx_fail);
	}
	if (rc == 0 && want_ack) {
		if (k_sem_take(&d->ack_sem, K_MSEC(CONFIG_IEEE802154_CC13X4_SUBG_ACK_TIMEOUT_MS)) !=
		    0) {
			rc = -ENOMSG;
			ST(ack_none);
		} else {
			ST(ack_ok);
			if (d->ack_fp) {
				ST(ack_fp);
			}
		}
	}
	atomic_set(&d->ack_wait, 0);

	/* Receiver back to where it was: off, or the pending receive slot (the transmit
	 * cut a running one short). Not when the ACK announced a frame (a data poll): the
	 * parent sends it within a millisecond or two, before OpenThread's own receive
	 * request gets here (Zephyr's glue claims "sleep to transmit", so OpenThread sent
	 * the poll with the receiver off). Left on, as radio_subg.c does; OpenThread ends
	 * the wait with stop(). Seen on hardware: without this a sleepy child heard none
	 * of the frames it polled for. */
	k_mutex_lock(&d->phy_lock, K_FOREVER);
	if (!d->started && !(rc == 0 && want_ack && d->ack_fp)) {
		subg_phy_rx_stop();
		subg_win_schedule(d);
	} else if (!d->started) {
		ST(kept_on);
	}
	k_mutex_unlock(&d->phy_lock);
	return rc;
}

static int subg_start(const struct device *dev)
{
	struct subg_data *d = dev->data;
	int rc;

	k_mutex_lock(&d->phy_lock, K_FOREVER);
	d->win.valid = false;
	d->win_next.valid = false;
	rc = subg_phy_rx_start();
	d->started = (rc == 0);
	k_mutex_unlock(&d->phy_lock);
	ST(start);
	if (rc != 0) {
		ST(start_fail);
	}
	return rc == 0 ? 0 : -EIO;
}

static int subg_stop(const struct device *dev)
{
	struct subg_data *d = dev->data;

	/* Also drops pending receive slots, as otPlatRadioSleep() does in radio_subg.c. */
	ST(stop);
	k_mutex_lock(&d->phy_lock, K_FOREVER);
	d->started = false;
	d->win.valid = false;
	d->win_next.valid = false;
	subg_phy_rx_stop();
	k_mutex_unlock(&d->phy_lock);
	return 0;
}

/* Blocks for the scan time, sampling once a millisecond, then calls back. */
static int subg_ed_scan(const struct device *dev, uint16_t duration_ms,
			energy_scan_done_cb_t done_cb)
{
	struct subg_data *d = dev->data;
	int8_t max = -128;
	bool have = false;

	k_mutex_lock(&d->phy_lock, K_FOREVER);
	if (subg_phy_rx_start() != 0) {
		k_mutex_unlock(&d->phy_lock);
		return -EIO;
	}
	k_mutex_unlock(&d->phy_lock);

	for (uint16_t i = 0; i <= duration_ms; i++) {
		int8_t r;

		k_mutex_lock(&d->phy_lock, K_FOREVER);
		r = subg_phy_rssi();
		k_mutex_unlock(&d->phy_lock);
		if (r != SUBG_PHY_INVALID_RSSI) {
			max = MAX(max, r);
			have = true;
		}
		k_msleep(1);
	}

	if (!d->started) {
		(void)subg_stop(dev);
	}
	if (done_cb != NULL) {
		done_cb(dev, have ? max : SHRT_MAX);
	}
	return 0;
}

static int subg_configure(const struct device *dev, enum ieee802154_config_type type,
			  const struct ieee802154_config *config)
{
	struct subg_data *d = dev->data;

	switch (type) {
	case IEEE802154_CONFIG_EVENT_HANDLER:
		d->event_handler = config->event_handler;
		return 0;
	case IEEE802154_CONFIG_PROMISCUOUS:
		d->promiscuous = config->promiscuous;
		return 0;
	case IEEE802154_CONFIG_AUTO_ACK_FPB:
		return 0; /* fixed policy, see subg_rx_frame() */
	case IEEE802154_CONFIG_ACK_FPB:
		/* Clearing "all" is accepted; there is no table to add to, which makes
		 * OpenThread fall back to "always pending". */
		return (config->ack_fpb.enabled) ? -ENOMEM : 0;
#if defined(SUBG_MAC_2015)
	case IEEE802154_CONFIG_MAC_KEYS:
		return subg_set_keys(d, config->mac_keys);
	case IEEE802154_CONFIG_FRAME_COUNTER:
		k_mutex_lock(&d->sec_lock, K_FOREVER);
		d->ctx.mMacFrameCounter = config->frame_counter;
		k_mutex_unlock(&d->sec_lock);
		return 0;
	case IEEE802154_CONFIG_FRAME_COUNTER_IF_LARGER:
		k_mutex_lock(&d->sec_lock, K_FOREVER);
		if (config->frame_counter > d->ctx.mMacFrameCounter) {
			d->ctx.mMacFrameCounter = config->frame_counter;
		}
		k_mutex_unlock(&d->sec_lock);
		return 0;
#endif
#if defined(SUBG_CSL)
	case IEEE802154_CONFIG_CSL_PERIOD:
		k_mutex_lock(&d->sec_lock, K_FOREVER);
		d->ctx.mCslPeriod = (uint16_t)config->csl_period;
		k_mutex_unlock(&d->sec_lock);
		return 0;
	case IEEE802154_CONFIG_EXPECTED_RX_TIME:
		/* Handed over as "end of SFD"; OpenThread's phase arithmetic wants the
		 * sample time at the first symbol of the MAC header, one PHR later. Only
		 * the low 32 bits of microseconds are on the radio clock. */
		k_mutex_lock(&d->sec_lock, K_FOREVER);
		d->ctx.mCslSampleTime =
			(uint32_t)(config->expected_rx_time / NSEC_PER_USEC) + SUBG_PHY_PHR_US;
		k_mutex_unlock(&d->sec_lock);
		return 0;
	case IEEE802154_CONFIG_ENH_ACK_HEADER_IE: {
		int rc = 0;

		k_mutex_lock(&d->sec_lock, K_FOREVER);
		if (config->ack_ie.purge_ie || config->ack_ie.header_ie == NULL) {
			d->ctx.mCslShortAddress = 0xfffe;
			memset(&d->ctx.mCslExtAddress, 0, sizeof(d->ctx.mCslExtAddress));
		} else if (ieee802154_header_ie_get_element_id(config->ack_ie.header_ie) ==
			   IEEE802154_HEADER_IE_ELEMENT_ID_CSL_IE) {
			/* The CSL peer; the IE itself is built per ACK. */
			d->ctx.mCslShortAddress = config->ack_ie.short_addr;
			if (config->ack_ie.ext_addr != NULL) {
				memcpy(d->ctx.mCslExtAddress.m8, config->ack_ie.ext_addr, 8);
			} else {
				memset(&d->ctx.mCslExtAddress, 0, sizeof(d->ctx.mCslExtAddress));
			}
		} else {
			rc = -ENOTSUP; /* link metrics IE: not yet */
		}
		k_mutex_unlock(&d->sec_lock);
		return rc;
	}
	case IEEE802154_CONFIG_RX_SLOT: {
		struct subg_window w;
		uint64_t now;
		uint32_t start32;
		int rc = 0;

		if (config->rx_slot.channel > SUBG_PHY_CHANNEL_MAX) {
			return -EINVAL;
		}
		k_mutex_lock(&d->phy_lock, K_FOREVER);
		now = subg_phy_now_us();
		if (config->rx_slot.duration <= 0) {
			d->win.valid = false;
			d->win_next.valid = false;
			if (!d->started) {
				subg_phy_rx_stop();
			}
			k_mutex_unlock(&d->phy_lock);
			return 0;
		}
		/* Receiver ready for the first SHR symbol at the start; off at start +
		 * duration unless a frame is being received. A start already passed is
		 * fine; a slot that is over is not. */
		start32 = (uint32_t)(config->rx_slot.start / NSEC_PER_USEC);
		w.start_us = (uint64_t)((int64_t)now + (int32_t)(start32 - (uint32_t)now));
		w.end_us = w.start_us + (uint64_t)(config->rx_slot.duration / NSEC_PER_USEC);
		w.start_us -= SUBG_PHY_RX_START_LATENCY_US;
		w.valid = true;
		ST(slot);
		if (w.end_us <= now) {
			k_mutex_unlock(&d->phy_lock);
			ST(slot_late);
			return -EIO;
		}
		if (config->rx_slot.channel != d->channel) {
			subg_phy_rx_stop();
			if (subg_phy_set_channel(config->rx_slot.channel) != 0) {
				k_mutex_unlock(&d->phy_lock);
				return -EIO;
			}
			d->channel = config->rx_slot.channel;
		}
		if (d->started) {
			/* The MAC asks for slots only when it no longer wants continuous
			 * receive: leave it. */
			subg_phy_rx_stop();
			d->started = false;
			d->win = w;
			d->win_next.valid = false;
		} else if (subg_phy_rx_running() && d->win.valid && now >= d->win.start_us) {
			d->win_next = w; /* the running slot must not be touched */
		} else {
			subg_phy_rx_stop();
			d->win = w;
			d->win_next.valid = false;
		}
		subg_win_schedule(d);
		k_mutex_unlock(&d->phy_lock);
		return rc;
	}
#endif
	default:
		return -ENOTSUP;
	}
}

#if defined(SUBG_CSL)
static uint8_t subg_get_sch_acc(const struct device *dev)
{
	ARG_UNUSED(dev);

	return CONFIG_IEEE802154_CC13X4_SUBG_CSL_ACCURACY_PPM;
}
#endif

#if defined(SUBG_MAC_2015)
static net_time_t subg_get_time(const struct device *dev)
{
	ARG_UNUSED(dev);

	return (net_time_t)subg_phy_now_us() * NSEC_PER_USEC;
}
#endif

static int subg_attr_get(const struct device *dev, enum ieee802154_attr attr,
			 struct ieee802154_attr_value *value)
{
	ARG_UNUSED(dev);
	ARG_UNUSED(attr);
	ARG_UNUSED(value);

	/* OpenThread takes page 23 and the channel mask from its own configuration. */
	return -ENOENT;
}

static void subg_iface_init(struct net_if *iface)
{
	const struct device *dev = net_if_get_device(iface);
	struct subg_data *d = dev->data;

	d->iface = iface;
	net_if_set_link_addr(iface, d->mac, sizeof(d->mac), NET_LINK_IEEE802154);
	ieee802154_init(iface);
}

static int subg_init(const struct device *dev)
{
	struct subg_data *d = dev->data;
	uint32_t lo = HWREG(FCFG1_BASE + FCFG1_O_MAC_15_4_0);
	uint32_t hi = HWREG(FCFG1_BASE + FCFG1_O_MAC_15_4_1);

	sys_put_be32(hi, &d->mac[0]);
	sys_put_be32(lo, &d->mac[4]);
	sys_memcpy_swap(d->ext_addr, d->mac, 8);

	k_mutex_init(&d->phy_lock);
#if defined(SUBG_MAC_2015)
	k_mutex_init(&d->sec_lock);
#endif
	k_sem_init(&d->rx_sem, 0, 1);
	k_sem_init(&d->ack_sem, 0, 1);

	if (subg_phy_open(subg_rx_notify) != 0) {
		LOG_ERR("radio open failed");
		return -EIO;
	}
	(void)subg_phy_set_channel(CONFIG_IEEE802154_CC13X4_SUBG_DEFAULT_CHANNEL);
	d->channel = CONFIG_IEEE802154_CC13X4_SUBG_DEFAULT_CHANNEL;
#if defined(SUBG_MAC_2015)
	d->ctx.mCslShortAddress = 0xfffe;
#endif

	k_thread_create(&subg_rx_thread, subg_rx_stack, K_KERNEL_STACK_SIZEOF(subg_rx_stack),
			subg_rx_thread_fn, d, NULL, NULL,
			K_PRIO_COOP(CONFIG_IEEE802154_CC13X4_SUBG_RX_THREAD_PRIO), 0, K_NO_WAIT);
	k_thread_name_set(&subg_rx_thread, "subg_rx");
	return 0;
}

#if defined(CONFIG_IEEE802154_CC13X4_SUBG_STATS)
#include <zephyr/shell/shell.h>

int subg_driver_get_stats(struct subg_driver_stats *out)
{
	if (out == NULL) {
		return -EINVAL;
	}
	*out = st;
	return 0;
}

void subg_driver_reset_stats(void)
{
	memset(&st, 0, sizeof(st));
}

static int subg_cmd_stat(const struct shell *sh, size_t argc, char **argv)
{
	struct subg_data *d = &subg_data;

	if (argc > 1 && strcmp(argv[1], "reset") == 0) {
		subg_driver_reset_stats();
		return 0;
	}
	if (argc > 1 && strcmp(argv[1], "cpu") == 0) {
		/* How fast code runs here: a plain loop, the flash cache state, and AES
		 * blocks with and without the key look-up of subg_ot_aes.c. */
		volatile uint32_t v = 0;
		uint64_t t = subg_phy_now_us();

		for (uint32_t i = 0; i < 1000000U; i++) {
			v++;
		}
		t = subg_phy_now_us() - t;
		shell_print(sh, "loop: 1000000 increments in %u us; vims stat %08x ctl %08x",
			    (uint32_t)t, (uint32_t)HWREG(VIMS_BASE + VIMS_O_STAT),
			    (uint32_t)HWREG(VIMS_BASE + VIMS_O_CTL));
#if defined(CONFIG_SUBG_OT_AES_FAST)
		{
			uint32_t raw_us, lookup_us;

			subg_ot_aes_bench(&raw_us, &lookup_us);
			shell_print(sh, "aes: 100 blocks %u us; 100 blocks with key look-up %u us",
				    raw_us, lookup_us);
		}
#endif
		return 0;
	}
	shell_print(sh, "now: started %d phy_rx %d channel %u pan %04x short %04x", d->started,
		    subg_phy_rx_running(), d->channel, d->pan_id, d->short_addr);
	shell_print(sh, "calls: start %u (fail %u) stop %u slot %u (late %u)", st.start,
		    st.start_fail, st.stop, st.slot, st.slot_late);
	shell_print(sh, "tx: %u rx_off %u timed %u fail %u cca_busy %u", st.tx, st.tx_rxoff,
		    st.tx_timed, st.tx_fail, st.cca_busy);
	shell_print(sh, "tx ack: ok %u with_fp %u none %u kept_on %u", st.ack_ok, st.ack_fp,
		    st.ack_none, st.kept_on);
	shell_print(sh, "rx: phy %u short %u other_ack %u filter %u nobuf %u delivered %u",
		    st.phy_frames, st.drop_short, st.rx_ack_other, st.drop_filter, st.drop_nobuf,
		    st.delivered);
	shell_print(sh, "rx ack sent: imm %u enh %u enh_fail %u", st.imm_ack, st.enh_ack,
		    st.enh_ack_fail);
	shell_print(sh, "enh ack: csl %u fail_gen %u fail_sec %u fail_late %u; seal max %u us, lead %u us",
		    st.enh_csl, st.enh_gen, st.enh_sec, st.enh_late, st.seal_max_us,
		    SELF_TIMED_LEAD_US);
#if defined(CONFIG_SUBG_OT_AES_FAST)
	{
		uint32_t fast, slow, full;

		subg_ot_aes_counts(&fast, &slow, &full);
		shell_print(sh, "aes blocks: fast %u slow %u; keys not kept %u", fast, slow, full);
	}
#endif
	shell_print(sh, "seal: n %u avg %u us, max at len %u; <500 %u <1000 %u <2000 %u >=2000 %u",
		    st.seal_n, st.seal_n ? st.seal_sum_us / st.seal_n : 0, st.seal_max_len,
		    st.seal_hist[0], st.seal_hist[1], st.seal_hist[2], st.seal_hist[3]);
	shell_print(sh, "last filtered: fcf %02x %02x seq %02x len %u", st.last_drop[0],
		    st.last_drop[1], st.last_drop[2], st.last_drop[3]);
	return 0;
}
SHELL_CMD_ARG_REGISTER(subg_stat, NULL, "sub-GHz driver counters; 'subg_stat reset' clears; 'subg_stat cpu' times code",
		       subg_cmd_stat, 1, 1);

#if defined(CONFIG_IEEE802154_CC13X4_SUBG_RX_GATE)
/* Test aid: take the radio away for off_ms in every period_ms, as a visit to another
 * channel or band would. Receive is stopped and the PHY lock is held for the off time,
 * so transmits wait too. Off unless set from the shell. */
static uint32_t gate_off_ms, gate_period_ms, gate_count;
#define SUBG_GATE_PERIOD_MAX_MS 60000U

static void subg_gate_thread(void *a, void *b, void *c)
{
	struct subg_data *d = &subg_data;

	ARG_UNUSED(a);
	ARG_UNUSED(b);
	ARG_UNUSED(c);
	for (;;) {
		uint32_t off = gate_off_ms, period = gate_period_ms;

		if (off == 0U || off >= period) {
			k_msleep(100);
			continue;
		}
		k_mutex_lock(&d->phy_lock, K_FOREVER);
		if (d->started) {
			subg_phy_rx_stop();
			k_msleep(off);
			(void)subg_phy_rx_start();
			gate_count++;
		}
		k_mutex_unlock(&d->phy_lock);
		k_msleep(period - off);
	}
}
K_THREAD_DEFINE(subg_gate_tid, 1024, subg_gate_thread, NULL, NULL, NULL, K_PRIO_PREEMPT(5), 0, 0);

static int subg_cmd_gate(const struct shell *sh, size_t argc, char **argv)
{
	if (argc == 3) {
		int err = 0;
		unsigned long off = shell_strtoul(argv[1], 10, &err);
		unsigned long period = shell_strtoul(argv[2], 10, &err);

		/* 0 0 stops; otherwise off must be shorter than the period */
		if (err != 0 || period > SUBG_GATE_PERIOD_MAX_MS ||
		    (off >= period && !(off == 0UL && period == 0UL))) {
			shell_error(sh, "need <off ms> shorter than <period ms>, period up to %u; 0 0 stops",
				    SUBG_GATE_PERIOD_MAX_MS);
			return -EINVAL;
		}
		gate_off_ms = 0U; /* stop the gate while the pair changes */
		gate_period_ms = (uint32_t)period;
		gate_off_ms = (uint32_t)off;
		gate_count = 0U;
	} else if (argc != 1) {
		shell_error(sh, "two values, or none to show the setting");
		return -EINVAL;
	}
	shell_print(sh, "gate: off %u ms in every %u ms, %u gates", gate_off_ms, gate_period_ms,
		    gate_count);
	return 0;
}
SHELL_CMD_ARG_REGISTER(subg_gate, NULL, "receive gate: 'subg_gate <off ms> <period ms>', 0 0 stops",
		       subg_cmd_gate, 1, 2);
#endif
#endif

static const struct ieee802154_radio_api subg_radio_api = {
	.iface_api.init = subg_iface_init,
	.get_capabilities = subg_get_capabilities,
	.cca = subg_cca,
	.set_channel = subg_set_channel,
	.filter = subg_filter_set,
	.set_txpower = subg_set_txpower,
	.tx = subg_tx,
	.start = subg_start,
	.stop = subg_stop,
	.ed_scan = subg_ed_scan,
	.configure = subg_configure,
	.attr_get = subg_attr_get,
#if defined(SUBG_MAC_2015)
	.get_time = subg_get_time,
#endif
#if defined(SUBG_CSL)
	.get_sch_acc = subg_get_sch_acc,
#endif
};

#if defined(CONFIG_NET_L2_OPENTHREAD)
NET_DEVICE_DT_INST_DEFINE(0, subg_init, NULL, &subg_data, NULL,
			  CONFIG_IEEE802154_CC13X4_SUBG_INIT_PRIO, &subg_radio_api, OPENTHREAD_L2,
			  NET_L2_GET_CTX_TYPE(OPENTHREAD_L2), 1280);
#else
DEVICE_DT_INST_DEFINE(0, subg_init, NULL, &subg_data, NULL, POST_KERNEL,
		      CONFIG_IEEE802154_CC13X4_SUBG_INIT_PRIO, &subg_radio_api);
#endif
