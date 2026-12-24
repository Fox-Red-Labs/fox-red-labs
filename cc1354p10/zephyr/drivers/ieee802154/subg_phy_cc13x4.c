/*
 *  Copyright (c) 2017, Texas Instruments Incorporated
 *  All rights reserved.
 *
 *  Redistribution and use in source and binary forms, with or without
 *  modification, are permitted provided that the following conditions are met:
 *  1. Redistributions of source code must retain the above copyright
 *     notice, this list of conditions and the following disclaimer.
 *  2. Redistributions in binary form must reproduce the above copyright
 *     notice, this list of conditions and the following disclaimer in the
 *     documentation and/or other materials provided with the distribution.
 *  3. Neither the name of the copyright holder nor the
 *     names of its contributors may be used to endorse or promote products
 *     derived from this software without specific prior written permission.
 *
 *  THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 *  AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 *  IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 *  ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
 *  LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 *  CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 *  SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 *  INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 *  CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 *  ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 *  POSSIBILITY OF SUCH DAMAGE.
 */

/*
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Parts of this file come, by way of the OpenThread vendor radio file radio_subg.c, from
 * src/radio.c of TexasInstruments/ot-ti (thread-v1.4-ti-2.1). The notice above is TI's
 * and is kept as the licence requires. Modifications Copyright (c) 2026, rupolom.
 */

/*
 * S1G PHY core for CC13x4. See subg_phy_cc13x4.h. Where a comment names a
 * function of the OpenThread vendor radio file radio_subg.c, the code comes from there.
 */
#include <string.h>

#include <ti/drivers/rf/RF.h>
#include <ti/drivers/dpl/ClockP.h>
#include <ti/drivers/dpl/HwiP.h>

#include <ti/devices/DeviceFamily.h>
#include DeviceFamily_constructPath(driverlib/rf_common_cmd.h)
#include DeviceFamily_constructPath(driverlib/rf_data_entry.h)
#include DeviceFamily_constructPath(driverlib/rf_mailbox.h)
#include DeviceFamily_constructPath(driverlib/rf_prop_cmd.h)
#include DeviceFamily_constructPath(driverlib/rf_prop_mailbox.h)

#include "subg_phy_cc13x4.h"
#include "syscfg/ti_radio_config.h"

/* 802.15.4g PHR, as the RF core takes it from the buffer (little-endian 16 bits). */
#define PHR_LEN              2
#define PHR_DW               0x08 /* data whitening */
#define PHR_FCS_TYPE_2B      0x10 /* set = 2-byte FCS */
#define PHR_LEN_MSB_MASK     0x07
#define PHR_LEN_LSB_IDX      0
#define PHR_FLAGS_IDX        1
#define FCS_LEN_AIR          2
#define FCS_LEN_AIR_4B       4

/* Appended to each entry by the RF core: RSSI (1), timestamp (4), status (1). */
#define RX_APPENDED  6
#define RX_DATA_SIZE (1 + PHR_LEN + SUBG_PHY_MAX_PAYLOAD + RX_APPENDED)
/* radio_subg.c has 4 and stops RX after each good frame. This core receives continuously,
 * and 4 entries filled during a burst of frames sent 1 ms apart. */
#define RX_ENTRIES   8

#define DEFAULT_TX_POWER_DBM 10 /* stays clear of the VDDR boost levels */
#define CS_WINDOW_US         500
#define CS_TO_TX_GAP_US      100  /* SUBG_CS_TO_TX_GAP_US of radio_subg.c */

#define TONE_WHITEN_NONE   0
#define TONE_WHITEN_PRBS15 2
#define TONE_WORD_CW       0xFFFF
#define TONE_WORD_STREAM   0x0000

typedef struct {
	rfc_dataEntryGeneral_t hdr; /* hdr.data is the first data byte */
	uint8_t rest[RX_DATA_SIZE - 1];
} __attribute__((aligned(4))) rx_entry_t;

/* RAM copies of the generated (const) commands. */
static rfc_CMD_PROP_RADIO_DIV_SETUP_PA_t s_setup_cmd;
static rfc_CMD_FS_t s_fs_cmd;
static rfc_CMD_PROP_RX_ADV_t s_rx_cmd;
static rfc_CMD_PROP_TX_ADV_t s_tx_cmd;
static rfc_CMD_PROP_CS_t s_cs_cmd;
static rfc_CMD_TX_TEST_t s_tone_cmd;
static rfc_propRxOutput_t s_rx_out;

static dataQueue_t s_rx_queue;
static rx_entry_t s_rx_entries[RX_ENTRIES];
static uint8_t s_rx_next;

static RF_Object s_rf_object;
static RF_Handle s_rf;
static RF_CmdHandle s_rx_handle = RF_ALLOC_ERROR;
static RF_CmdHandle s_tone_handle = RF_ALLOC_ERROR;
static volatile bool s_rx_running;
static bool s_rx_wanted;
static bool s_tone_on;
static bool s_tuned;
static int8_t s_tx_power = DEFAULT_TX_POWER_DBM;
static uint16_t s_last_status;
static uint8_t s_tx_air[PHR_LEN + SUBG_PHY_MAX_PAYLOAD];
static subg_phy_rx_notify_t s_notify;
static struct subg_phy_stats s_stats;

/* rxQueueInit() */
static void rx_queue_init(void)
{
	for (uint8_t i = 0; i < RX_ENTRIES; i++) {
		rfc_dataEntryGeneral_t *e = &s_rx_entries[i].hdr;

		memset(&s_rx_entries[i], 0, sizeof(s_rx_entries[i]));
		e->pNextEntry = (uint8_t *)&s_rx_entries[(i + 1) % RX_ENTRIES];
		e->status = DATA_ENTRY_PENDING;
		e->config.type = DATA_ENTRY_TYPE_GEN;
		e->config.lenSz = 1;
		e->length = RX_DATA_SIZE;
	}
	s_rx_queue.pCurrEntry = (uint8_t *)&s_rx_entries[0];
	s_rx_queue.pLastEntry = NULL; /* circular */
	s_rx_next = 0;
}

/* rxCallback() */
static void rx_callback(RF_Handle h, RF_CmdHandle ch, RF_EventMask events)
{
	(void)h;
	(void)ch;

	if (events & (RF_EventLastCmdDone | RF_EventCmdAborted | RF_EventCmdStopped |
		      RF_EventCmdCancelled | RF_EventCmdPreempted)) {
		s_rx_running = false;
	}
	if ((events & (RF_EventRxEntryDone | RF_EventLastCmdDone)) && s_notify != NULL) {
		s_notify();
	}
}

/* rxPost() + rxStart(), continuous only. Never behind a test carrier: the receive command
 * would start when the carrier is stopped, and the CMD_FS that follows would wait for its
 * end, which never comes. subg_phy_tone() starts receive again itself. */
static void rx_post(void)
{
	if (s_rx_running || s_rf == NULL || !s_tuned || s_tone_on) {
		return;
	}
	s_rx_cmd.status = IDLE;
	s_rx_cmd.startTrigger.triggerType = TRIG_NOW;
	s_rx_cmd.endTrigger.triggerType = TRIG_NEVER;
	s_rx_running = true; /* before the post: the callback may run first */
	s_rx_handle = RF_postCmd(s_rf, (RF_Op *)&s_rx_cmd, RF_PriorityNormal, rx_callback,
				 RF_EventRxEntryDone);
	if (s_rx_handle < 0) {
		s_rx_running = false;
	}
}

/* rxStartWindow(): both triggers absolute and pastTrig = 1, so a start that has passed
 * starts at once and the end stays where the MAC put it. A frame being received when
 * the end trigger fires is finished first (endType 0 in the generated settings). */
static void rx_post_window(uint32_t start_rat, uint32_t end_rat)
{
	if (s_rx_running || s_rf == NULL || !s_tuned) {
		return;
	}
	s_rx_cmd.status = IDLE;
	s_rx_cmd.startTrigger.triggerType = TRIG_ABSTIME;
	s_rx_cmd.startTrigger.pastTrig = 1;
	s_rx_cmd.startTime = start_rat;
	s_rx_cmd.endTrigger.triggerType = TRIG_ABSTIME;
	s_rx_cmd.endTrigger.pastTrig = 1;
	s_rx_cmd.endTime = end_rat;
	s_rx_running = true;
	s_rx_handle = RF_postCmd(s_rf, (RF_Op *)&s_rx_cmd, RF_PriorityNormal, rx_callback,
				 RF_EventRxEntryDone);
	if (s_rx_handle < 0) {
		s_rx_running = false;
	}
}

/* rxStop(): RF_pendCmd returns only after the command's callback has run. */
static void rx_halt(void)
{
	if (s_rx_running && s_rx_handle >= 0) {
		(void)RF_cancelCmd(s_rf, s_rx_handle, 0 /* abort */);
		(void)RF_pendCmd(s_rf, s_rx_handle, 0);
	}
	s_rx_running = false;
}

static void tone_halt(void)
{
	if (s_tone_on && s_tone_handle >= 0) {
		(void)RF_cancelCmd(s_rf, s_tone_handle, 0 /* abort */);
		(void)RF_pendCmd(s_rf, s_tone_handle, 0);
	}
	s_tone_on = false;
	s_tone_handle = RF_ALLOC_ERROR;
}

/* setChannelCmd() + SUBG_RUN_FS() */
static int run_fs(void)
{
	s_fs_cmd.status = IDLE;
	(void)RF_runCmd(s_rf, (RF_Op *)&s_fs_cmd, RF_PriorityNormal, NULL, 0);
	s_last_status = s_fs_cmd.status;
	return (s_fs_cmd.status == DONE_OK) ? 0 : -5;
}

int subg_phy_open(subg_phy_rx_notify_t notify)
{
	RF_Params params;

	if (s_rf != NULL) {
		return 0;
	}

	/* platformRadioInit() */
	memcpy(&s_setup_cmd, &RF_cmdPropRadioDivSetup, sizeof(s_setup_cmd));
	memcpy(&s_fs_cmd, &RF_cmdFs, sizeof(s_fs_cmd));
	memcpy(&s_rx_cmd, &RF_cmdPropRxAdv, sizeof(s_rx_cmd));
	memcpy(&s_tx_cmd, &RF_cmdPropTxAdv, sizeof(s_tx_cmd));
	memcpy(&s_cs_cmd, &RF_cmdPropCs, sizeof(s_cs_cmd));
	rx_queue_init();

	/* RX: strip the CRC, keep the PHR, drop CRC errors. Unlike radio_subg.c this core
	 * keeps receiving after a good frame (bRepeatOk = 1): the layer above decides when
	 * to stop and sends any ACK. */
	s_rx_cmd.pQueue = &s_rx_queue;
	s_rx_cmd.pOutput = (uint8_t *)&s_rx_out;
	s_rx_cmd.pktConf.bRepeatOk = 1;
	s_rx_cmd.pktConf.bRepeatNok = 1;
	s_rx_cmd.rxConf.bAutoFlushIgnored = 1;
	s_rx_cmd.rxConf.bAutoFlushCrcErr = 1;
	s_rx_cmd.rxConf.bIncludeHdr = 1;
	s_rx_cmd.rxConf.bIncludeCrc = 0;
	s_rx_cmd.rxConf.bAppendRssi = 1;
	s_rx_cmd.rxConf.bAppendTimestamp = 1;
	s_rx_cmd.rxConf.bAppendStatus = 1;
	/* 11-bit PHR length maximum: with 125 the core dropped every frame from a peer as
	 * "illegal length" (seen on hardware). A frame too long for an entry ends receive
	 * with "buffer full" (rx_buf_full counts it); rx_read then starts it again. */
	s_rx_cmd.maxPktLen = 0x7FF;
	s_rx_cmd.endTrigger.triggerType = TRIG_NEVER;

	/* TX: start now; the RF core appends the CRC (whitenMode 7 = 802.15.4g). */
	s_tx_cmd.startTrigger.triggerType = TRIG_NOW;
	s_tx_cmd.pktConf.bUseCrc = 1;

	/* CS: RSSI only; end on busy or idle; a timeout counts as busy. */
	s_cs_cmd.csConf.bEnaRssi = 1;
	s_cs_cmd.csConf.bEnaCorr = 0;
	s_cs_cmd.csConf.operation = 0;
	s_cs_cmd.csConf.busyOp = 1;
	s_cs_cmd.csConf.idleOp = 1;
	s_cs_cmd.csConf.timeoutRes = 0;
	s_cs_cmd.numRssiIdle = 3;
	s_cs_cmd.numRssiBusy = 1;
	s_cs_cmd.csEndTrigger.triggerType = TRIG_REL_START;
	s_cs_cmd.csEndTime = RF_convertUsToRatTicks(CS_WINDOW_US);
	s_cs_cmd.pNextOp = NULL;

	memset(&s_stats, 0, sizeof(s_stats));
	memset(&s_rx_out, 0, sizeof(s_rx_out));
	s_notify = notify;
	s_tuned = false;
	s_rx_wanted = false;

	/* otPlatRadioEnable() */
	RF_Params_init(&params);
	s_rf = RF_open(&s_rf_object, &RF_prop, (RF_RadioSetup *)&s_setup_cmd, &params);
	if (s_rf == NULL) {
		return -5;
	}
	(void)subg_phy_set_tx_power(s_tx_power);
	return 0;
}

void subg_phy_close(void)
{
	if (s_rf == NULL) {
		return;
	}
	tone_halt();
	rx_halt();
	RF_close(s_rf);
	s_rf = NULL;
	s_rx_wanted = false;
	s_tuned = false;
}

int subg_phy_set_channel(uint8_t channel)
{
	uint32_t khz;
	int rc;

	if (s_rf == NULL) {
		return -1;
	}
	if (channel > SUBG_PHY_CHANNEL_MAX || s_tone_on) {
		return -2;
	}
	rx_halt();
	khz = SUBG_PHY_CHANNEL_BASE_KHZ + (uint32_t)channel * SUBG_PHY_CHANNEL_SPACING_KHZ;
	s_fs_cmd.frequency = (uint16_t)(khz / 1000U);
	s_fs_cmd.fractFreq = (uint16_t)(((khz % 1000U) * 65536U) / 1000U);
	rc = run_fs();
	s_tuned = (rc == 0);
	if (s_rx_wanted) {
		rx_post();
	}
	return rc;
}

/* applyTxPower(), without the per-channel caps (those belong to the layer above, not the PHY). */
int subg_phy_set_tx_power(int8_t dbm)
{
	RF_TxPowerTable_Value v;

	if (s_rf == NULL) {
		return -1;
	}
	/* The table entry at or below the request; none below the lowest entry. */
	v = RF_TxPowerTable_findValue(RF_txPowerTable, dbm);
	if (v.rawValue == RF_TxPowerTable_INVALID_VALUE) {
		return -2;
	}
	if (RF_setTxPower(s_rf, v) != RF_StatSuccess) {
		return -5;
	}
	s_tx_power = RF_TxPowerTable_findPowerLevel(RF_txPowerTable, v); /* what was set */
	return 0;
}

int8_t subg_phy_get_tx_power(void)
{
	return s_tx_power;
}

int subg_phy_rx_start(void)
{
	if (s_rf == NULL) {
		return -1;
	}
	if (!s_tuned || s_tone_on) {
		return -2;
	}
	s_rx_wanted = true;
	rx_post();
	return s_rx_running ? 0 : -5;
}

void subg_phy_rx_stop(void)
{
	s_rx_wanted = false;
	if (s_rf != NULL) {
		rx_halt();
	}
}

int subg_phy_rx_window(uint64_t start_us, uint64_t end_us)
{
	if (s_rf == NULL) {
		return -1;
	}
	if (!s_tuned || s_tone_on || end_us <= start_us) {
		return -2;
	}
	s_rx_wanted = false; /* a window is not restarted when it ends */
	rx_halt();
	rx_post_window((uint32_t)(start_us * SUBG_PHY_RAT_PER_US),
		       (uint32_t)(end_us * SUBG_PHY_RAT_PER_US));
	return s_rx_running ? 0 : -5;
}

bool subg_phy_ready(void)
{
	return s_rf != NULL && s_tuned && !s_tone_on;
}

bool subg_phy_rx_running(void)
{
	return s_rx_running;
}

/* processRx(), the part below the MAC */
bool subg_phy_rx_read(struct subg_phy_frame *frame)
{
	for (;;) {
		rx_entry_t *entry = &s_rx_entries[s_rx_next];
		uint8_t *data = &entry->hdr.data;
		uint8_t elem_len;
		uint16_t phr_len, payload;
		uint8_t flags;
		bool ok;

		if (entry->hdr.status != DATA_ENTRY_FINISHED) {
			/* RX ends on its own only on an error (buffer full): start it again. */
			if (s_rx_wanted && !s_rx_running) {
				rx_post();
			}
			return false;
		}

		elem_len = data[0];
		flags = data[1 + PHR_FLAGS_IDX];
		phr_len = ((uint16_t)(flags & PHR_LEN_MSB_MASK) << 8) | data[1 + PHR_LEN_LSB_IDX];
		payload = (elem_len >= PHR_LEN + RX_APPENDED) ? (elem_len - PHR_LEN - RX_APPENDED)
							       : 0;
		frame->fcs_len = (flags & PHR_FCS_TYPE_2B) ? FCS_LEN_AIR : FCS_LEN_AIR_4B;
		/* The PHR must agree with what was received, for either FCS size. */
		ok = (phr_len == payload + frame->fcs_len) && payload != 0 &&
		     payload <= SUBG_PHY_MAX_PAYLOAD;
		if (ok) {
			memcpy(frame->payload, &data[1 + PHR_LEN], payload);
			frame->len = (uint8_t)payload;
			frame->rssi = (int8_t)data[1 + PHR_LEN + payload];
			memcpy(&frame->rat, &data[1 + PHR_LEN + payload + 1], sizeof(frame->rat));
		}

		/* Free the entry before handing the frame up. */
		entry->hdr.status = DATA_ENTRY_PENDING;
		s_rx_next = (s_rx_next + 1) % RX_ENTRIES;

		if (ok) {
			s_stats.sw_delivered++;
			return true;
		}
		s_stats.sw_parse_err++;
	}
}

/* csCmdSetup() + channelIsClear(): busy = result TRUE, idle = PROP_DONE_IDLE. */
static bool cs_clear(int8_t threshold_dbm)
{
	s_cs_cmd.status = IDLE;
	s_cs_cmd.rssiThr = threshold_dbm;
	s_cs_cmd.startTrigger.triggerType = TRIG_NOW;
	s_cs_cmd.startTrigger.pastTrig = 1;
	s_cs_cmd.pNextOp = NULL;
	s_cs_cmd.condition.rule = COND_NEVER;
	(void)RF_runCmd(s_rf, (RF_Op *)&s_cs_cmd, RF_PriorityNormal, NULL, 0);
	s_last_status = s_cs_cmd.status;
	return (s_cs_cmd.status == PROP_DONE_IDLE);
}

bool subg_phy_channel_clear(int8_t threshold_dbm)
{
	bool clear;

	if (s_rf == NULL || !s_tuned || s_tone_on) {
		return false;
	}
	rx_halt();
	clear = cs_clear(threshold_dbm);
	if (s_rx_wanted) {
		rx_post();
	}
	return clear;
}

/* buildAirFrame() + txCmdSetup() + the blocking part of otPlatRadioTransmit() */
static int tx_common(const uint8_t *payload, uint8_t len, bool cca, int8_t cca_thr, bool timed,
		     uint32_t start_rat, bool late_ok)
{
	uint16_t phr_len = (uint16_t)len + FCS_LEN_AIR;
	int rc = 0;

	if (s_rf == NULL) {
		return -1;
	}
	if (len == 0 || len > SUBG_PHY_MAX_PAYLOAD || !s_tuned || s_tone_on) {
		return -2;
	}

	rx_halt();

	if (cca && !timed && !cs_clear(cca_thr)) {
		rc = -16; /* busy */
	} else {
		/* Byte 0 = length bits 7..0, byte 1 = flags + length bits 10..8. Stored
		 * the other way round the peer drops every frame (seen on hardware). */
		s_tx_air[PHR_LEN_LSB_IDX] = (uint8_t)(phr_len & 0xFF);
		s_tx_air[PHR_FLAGS_IDX] =
			PHR_DW | PHR_FCS_TYPE_2B | ((phr_len >> 8) & PHR_LEN_MSB_MASK);
		memcpy(&s_tx_air[PHR_LEN], payload, len);

		s_tx_cmd.status = IDLE;
		s_tx_cmd.pNextOp = NULL;
		s_tx_cmd.condition.rule = COND_NEVER;
		s_tx_cmd.pktLen = PHR_LEN + len;
		s_tx_cmd.pPkt = s_tx_air;
		/* late_ok (pastTrig = 1): a start that has just passed is still sent, as
		 * radio_subg.c does for data frames (a little late still lands in a CSL
		 * receive window). Without it a missed start sends nothing. */
		s_tx_cmd.startTrigger.triggerType = timed ? TRIG_ABSTIME : TRIG_NOW;
		s_tx_cmd.startTrigger.pastTrig = (!timed || late_ok) ? 1 : 0;
		s_tx_cmd.startTime = timed ? start_rat : 0;
		if (timed && cca) {
			/* Carrier sense in the window that ends just before the start time,
			 * chained to the TX: busy stops the chain (csCmdSetup() with a next
			 * op in radio_subg.c). */
			s_cs_cmd.status = IDLE;
			s_cs_cmd.rssiThr = cca_thr;
			s_cs_cmd.startTrigger.triggerType = TRIG_ABSTIME;
			s_cs_cmd.startTrigger.pastTrig = 1;
			s_cs_cmd.startTime =
				start_rat - (CS_WINDOW_US + CS_TO_TX_GAP_US) * SUBG_PHY_RAT_PER_US;
			s_cs_cmd.pNextOp = (rfc_radioOp_t *)&s_tx_cmd;
			s_cs_cmd.condition.rule = COND_STOP_ON_TRUE;
			(void)RF_runCmd(s_rf, (RF_Op *)&s_cs_cmd, RF_PriorityNormal, NULL, 0);
			s_cs_cmd.pNextOp = NULL;
			s_cs_cmd.condition.rule = COND_NEVER;
			if (s_cs_cmd.status != PROP_DONE_IDLE) {
				s_last_status = s_cs_cmd.status;
				rc = -16;
			} else {
				s_last_status = s_tx_cmd.status;
				rc = (s_tx_cmd.status == PROP_DONE_OK) ? 0 : -5;
			}
		} else {
			(void)RF_runCmd(s_rf, (RF_Op *)&s_tx_cmd, RF_PriorityNormal, NULL, 0);
			s_last_status = s_tx_cmd.status;
			rc = (s_tx_cmd.status == PROP_DONE_OK) ? 0 : -5;
		}
	}

	if (rc == 0) {
		s_stats.tx_ok++;
	} else {
		s_stats.tx_fail++;
	}
	if (s_rx_wanted) {
		rx_post();
	}
	return rc;
}

int subg_phy_tx(const uint8_t *payload, uint8_t len, bool cca)
{
	return tx_common(payload, len, cca, -80, false, 0, true);
}

int subg_phy_tx_at(const uint8_t *payload, uint8_t len, uint64_t start_us, bool cca,
		   int8_t cca_threshold_dbm, bool late_ok)
{
	return tx_common(payload, len, cca, cca_threshold_dbm, true,
			 (uint32_t)(start_us * SUBG_PHY_RAT_PER_US), late_ok);
}

/* ratNow64() of radio_subg.c: the 32-bit RAT (4 MHz, wraps every 17.9 minutes) extended to
 * 64 bits, with the system tick counting the wraps between two calls. The low 32 bits
 * always equal the RAT. */
static uint64_t rat_now64(void)
{
	static bool init;
	static uint64_t rat64;
	static uint32_t rat_last, tick_last;
	uintptr_t key = HwiP_disable();
	uint32_t rat = RF_getCurrentTime();
	uint32_t ticks = ClockP_getSystemTicks();
	uint64_t now;

	if (!init) {
		rat64 = rat;
		init = true;
	} else {
		int32_t d_rat = (int32_t)(rat - rat_last);
		uint64_t elapsed = (uint64_t)(uint32_t)(ticks - tick_last) *
				   ClockP_getSystemTickPeriod() * SUBG_PHY_RAT_PER_US;
		int64_t wraps = ((int64_t)elapsed - d_rat + ((int64_t)1 << 31)) >> 32;

		rat64 += (uint64_t)((int64_t)d_rat + wraps * ((int64_t)1 << 32));
	}
	rat_last = rat;
	tick_last = ticks;
	now = rat64;
	HwiP_restore(key);
	return now;
}

uint64_t subg_phy_now_us(void)
{
	return rat_now64() / SUBG_PHY_RAT_PER_US;
}

/* A RAT capture near now (a received frame's timestamp) as 64-bit radio time. */
uint64_t subg_phy_rat_to_us(uint32_t rat)
{
	uint64_t now = rat_now64();

	return (uint64_t)((int64_t)now + (int32_t)(rat - (uint32_t)now)) / SUBG_PHY_RAT_PER_US;
}

/* otPlatRadioGetRssi() */
int8_t subg_phy_rssi(void)
{
	int8_t rssi;

	if (s_rf == NULL || !s_rx_running) {
		return SUBG_PHY_INVALID_RSSI;
	}
	rssi = RF_getRssi(s_rf);
	return (rssi == RF_GET_RSSI_ERROR_VAL) ? SUBG_PHY_INVALID_RSSI : rssi;
}

/* otPlatDiagRadioToneStart() / otPlatDiagRadioToneStop() */
int subg_phy_tone(bool on, bool modulated)
{
	if (s_rf == NULL) {
		return -1;
	}
	if (!on) {
		if (s_tone_on) {
			tone_halt();
			/* toneRestoreState(): program the synth again before anything else
			 * uses the radio. Without it, on hardware, every
			 * frame sent after a tone had status DONE_OK but the peer saw no
			 * sync at all. */
			(void)run_fs();
			if (s_rx_wanted) {
				rx_post();
			}
		}
		return 0;
	}
	if (s_tone_on || !s_tuned) {
		return -2;
	}

	rx_halt();
	(void)run_fs(); /* toneRetune(): the synth again on the tuned channel */

	memcpy(&s_tone_cmd, &RF_cmdTxTest, sizeof(s_tone_cmd));
	s_tone_cmd.status = IDLE;
	s_tone_cmd.pNextOp = NULL;
	s_tone_cmd.startTrigger.triggerType = TRIG_NOW;
	s_tone_cmd.startTrigger.pastTrig = 1;
	s_tone_cmd.condition.rule = COND_NEVER;
	s_tone_cmd.endTrigger.triggerType = TRIG_NEVER; /* until tone(false) aborts it */
	s_tone_cmd.config.bFsOff = 0;
	if (modulated) {
		s_tone_cmd.config.bUseCw = 0;
		s_tone_cmd.config.whitenMode = TONE_WHITEN_PRBS15;
		s_tone_cmd.txWord = TONE_WORD_STREAM;
	} else {
		s_tone_cmd.config.bUseCw = 1;
		s_tone_cmd.config.whitenMode = TONE_WHITEN_NONE;
		s_tone_cmd.txWord = TONE_WORD_CW;
	}
	s_tone_handle = RF_postCmd(s_rf, (RF_Op *)&s_tone_cmd, RF_PriorityNormal, NULL, 0);
	if (s_tone_handle < 0) {
		s_tone_handle = RF_ALLOC_ERROR;
		if (s_rx_wanted) {
			rx_post();
		}
		return -5;
	}
	s_tone_on = true;
	return 0;
}

void subg_phy_get_stats(struct subg_phy_stats *stats)
{
	s_stats.rx_ok = s_rx_out.nRxOk;
	s_stats.rx_nok = s_rx_out.nRxNok;
	s_stats.rx_ignored = s_rx_out.nRxIgnored;
	s_stats.rx_stopped = s_rx_out.nRxStopped;
	s_stats.rx_buf_full = s_rx_out.nRxBufFull;
	s_stats.last_rssi = s_rx_out.lastRssi;
	*stats = s_stats;
}

uint16_t subg_phy_last_status(void)
{
	return s_last_status;
}
