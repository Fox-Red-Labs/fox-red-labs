/* SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026 Fox Red Labs. All rights reserved. BSD-3-Clause.
 *
 * The light box's radio task (see lightbox_radio.h). The set-up sequence and the transmit and receive commands follow
 * mspm0g5187/radio/radio_tx.c (sent 21,658 of 21,658 packets) and radio_lab.c (received and answered pings from an MSPM0
 * host). A send is a chained transmit-then-receive pair: the transmit command in slot 2
 * starts the receive command in slot 1 on the radio itself, so the node is listening again at once.
 * Not run on this chip or with this task: see README.md.
 */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "host/trx_host.h"
#include "rcl_settings_2gfsk50kbps.h"
#include "hal_bare.h"
#include "lightbox_radio.h"

#define TX_SLOT 0u
#define RX_SLOT 1u
#define TXW_SLOT 2u            /* transmit that chains to RX_SLOT */
#define TX_STREAM 0u
#define RX_STREAM 1u
#define RF_CONFIG_ID 1u
#define FREQ_KHZ 915000u
#define TX_DBM (10)             /* 10 dBm since the 2026-11-30 image (at -5 the gateway heard the box at the front door at -89 dBm); in the profile's table */
#define RX_WINDOW_US 250000u
#define STEP_MS 3000u          /* set-up waits */
#define IO_MS 200u             /* store and send waits */
#define QN 8u
#define RXN 4u
#define RESTART_AFTER_FAILS 3u
#define RESTART_MIN_MS 30000u

static volatile uint32_t ev;
static volatile uint8_t last_err, last_cmd_status, tx_done, rx_open;
static volatile uint32_t rx_started;
static TRX_Host_Handle h;
static TRX_Request_CommandStore cmd_tx, cmd_rx;
static uint8_t rxbuf[1 + 255 + 1 + 4];
static uint8_t txpkt[1 + 64];
static lbr_rx_fn rx_fn;
static int state = LBR_ABSENT;
static uint32_t n_sent, n_failed, n_received, n_restarts, fails_in_a_row, last_restart_ms;

static struct { uint8_t len; uint8_t d[LBR_RX_MAX]; int8_t rssi; } ring[RXN];
static volatile uint8_t rhead, rtail;
static struct { uint8_t len; uint8_t d[LBR_RX_MAX]; uint32_t due; } q[QN];
static uint8_t qn;

static void cb(TRX_Host_Handle hh, uintptr_t cfg, TRX_Request *req, uint64_t e, uintptr_t arg)
{
    (void)hh; (void)cfg; (void)arg;
    if ((e & TRX_EventLastStatusError) && req) { last_err = ((TRX_Request_LastStatus *)req)->status; }
    if ((e & TRX_EventCmdStatus) && req) {
        TRX_Request_CommandStatus *s = (TRX_Request_CommandStatus *)req;
        if (s->command_id == TRX_RadioCommand_Receive) { rx_open = 0; }
        else if (s->command_id == TRX_RadioCommand_Transmit) { last_cmd_status = s->status; tx_done = 1; }
    }
    ev |= (uint32_t)e;
}

static void rx_stream_cb(TRX_Host_Handle hh, uintptr_t data, TRX_Request *req, uint64_t e, uintptr_t arg)
{
    (void)hh; (void)req; (void)arg;
    if (!(e & TRX_EventFinalStreamStoreReceived) || !data) { return; }
    const uint8_t *d = (const uint8_t *)data;      /* length byte, payload, RSSI, 4-byte time stamp */
    uint8_t len = d[0];
    if (len == 0u || len > LBR_RX_MAX || (uint8_t)(rhead - rtail) >= RXN) { return; }
    uint8_t i = rhead % RXN;
    ring[i].len = len; memcpy(ring[i].d, d + 1, len); ring[i].rssi = (int8_t)d[1 + len];
    rhead++;
}

static bool wait_ev(uint32_t mask, uint32_t timeout_ms)
{
    uint32_t t0 = lb_millis();
    while (!(ev & (mask | TRX_EventLastStatusError)) && (uint32_t)(lb_millis() - t0) < timeout_ms) { }
    bool ok = (ev & mask) && !(ev & TRX_EventLastStatusError);
    ev = 0;
    return ok;
}

/* the chained transmit, stored once; the receive command is stored again before every window (a command that has run is not idle) */
static bool store_tx_cmd(void)
{
    memset(&cmd_tx, 0, sizeof cmd_tx);
    cmd_tx.slot = TXW_SLOT; cmd_tx.cmd_id = TRX_RadioCommand_Transmit;
    cmd_tx.trigger = Command_Trigger_Immediate; cmd_tx.conflict_policy = TRX_ConflictPolicy_AlwaysInterrupt; cmd_tx.allow_delay = false;
    cmd_tx.enable_on_true = 1; cmd_tx.slot_on_true = RX_SLOT; cmd_tx.enable_on_false = 1; cmd_tx.slot_on_false = RX_SLOT;
    cmd_tx.chain_trigger = Command_Trigger_Immediate;
    cmd_tx.params.tx.phy0.config_id = RF_CONFIG_ID;
    cmd_tx.params.tx.phy0.option_mask = TRX_PHY_FEATURE_WHITENING_DISABLED_2GFSK50KBPS;
    cmd_tx.params.tx.pa = TRX_TxPa_Low;                      /* the low amplifier covers -30 to +14 dBm */
    cmd_tx.params.tx.stream_id = TX_STREAM;
    cmd_tx.params.tx.frequency = FREQ_KHZ; cmd_tx.params.tx.modem = TRX_RadioCommand_Modem_FSK;
    cmd_tx.params.tx.power.fraction = 0; cmd_tx.params.tx.power.dBm = TX_DBM;   /* -5 is in the profile's table */
    TRX_Host_storeCmds(h, &cmd_tx, 1u, NULL, cb, TRX_EventCmdStatus | TRX_EventCmdStoreComplete | TRX_EventCmdSubmitComplete);
    return wait_ev(TRX_EventCmdStoreComplete, IO_MS);
}
static bool store_rx_cmd(void)
{
    memset(&cmd_rx, 0, sizeof cmd_rx);
    cmd_rx.slot = RX_SLOT; cmd_rx.cmd_id = TRX_RadioCommand_Receive; cmd_rx.trigger = Command_Trigger_Immediate;
    cmd_rx.conflict_policy = TRX_ConflictPolicy_AlwaysInterrupt;
    cmd_rx.params.rx.phy0.config_id = RF_CONFIG_ID; cmd_rx.params.rx.phy0.option_mask = TRX_PHY_FEATURE_WHITENING_DISABLED_2GFSK50KBPS;
    cmd_rx.params.rx.stream_id = RX_STREAM;
    cmd_rx.params.rx.frequency = FREQ_KHZ; cmd_rx.params.rx.modem = TRX_RadioCommand_Modem_FSK;
    cmd_rx.params.rx.timeout = RX_WINDOW_US; cmd_rx.params.rx.repeat = 0; cmd_rx.params.rx.search_strategy = 0;
    TRX_Host_storeCmds(h, &cmd_rx, 1u, NULL, cb, TRX_EventCmdStatus | TRX_EventCmdStoreComplete | TRX_EventCmdSubmitComplete);
    return wait_ev(TRX_EventCmdStoreComplete, IO_MS);
}

/* Is something there? Reset, wait, chip select: a CC1407P pulls POCI low when it is ready. With nothing wired POCI reads high (pull-up). */
static bool radio_present(void)
{
    hb_cs(false);
    hb_reset(true); hb_delay_us(2000u); hb_reset(false);
    hb_delay_us(100000u);
    hb_cs(true);
    uint32_t t0 = lb_millis();
    while (hb_poci_high() && (uint32_t)(lb_millis() - t0) < 50u) { }
    bool ok = !hb_poci_high();
    hb_cs(false);
    return ok;
}

volatile uint8_t lb_up_step;   /* the set-up step reached, read over the probe: 1 open .. 7 done */
static bool radio_up(void)
{
    lb_up_step = 1;
    TRX_Host_Params p = { .bitRate = 1000000u, .generalCb = cb, .arg = 0 };
    h = TRX_Host_open(&p);
    if (!h) { return false; }
    ev = 0;
    lb_up_step = 2;
    TRX_Host_eraseNv(h, cb);
    if (!wait_ev(TRX_EventNvEraseComplete, STEP_MS)) { return false; }
    TRX_DeviceConfigData dc = {
        .dioConfig = { .dio0 = DIO0_UNCHANGED, .dio2 = DIO2_HIGH_PA, .dio3 = DIO3_LOW_PA_AND_LNA,
                       .dio4 = DIO4_UNCHANGED, .dio5 = DIO5_UNCHANGED, .dio6 = DIO6_UNCHANGED },
        .clockConfig = TRX_ClockConfig_XOSC,
        .powerMode = { .dwellTimeUs = 0u, .powerPolicy = (TRX_PowerPolicy)0 },
        .rfMode = TRX_RfMode_PropFSK,
    };
    lb_up_step = 3;
    TRX_Host_storeDeviceConfig(h, dc, cb);
    if (!wait_ev(TRX_EventDeviceConfigStoreComplete, STEP_MS)) { return false; }
    lb_up_step = 4;
    TRX_Host_storeConfig(h, TRX_CONFIG_ID_FRONTEND, (uint8_t *)LRF_frontendRegConfig_2gfsk50kbps,
        (uint16_t)LRF_frontendRegConfig_2gfsk50kbps_byteCount, 0xFEFEFEFEu, true, cb,
        TRX_EventConfigStoreComplete | TRX_EventConfigPersistComplete);
    if (!wait_ev(TRX_EventConfigStoreComplete, STEP_MS)) { return false; }
    TRX_Host_persistConfig(h, TRX_CONFIG_ID_FRONTEND);
    if (!wait_ev(TRX_EventConfigPersistComplete, STEP_MS)) { return false; }
    lb_up_step = 5;
    TRX_Host_storeConfig(h, RF_CONFIG_ID, (uint8_t *)LRF_mainRegConfig_2gfsk50kbps,
        (uint16_t)LRF_mainRegConfig_2gfsk50kbps_byteCount, 0xF000000Du, false, cb,
        TRX_EventConfigStoreComplete | TRX_EventConfigPersistComplete);
    if (!wait_ev(TRX_EventConfigStoreComplete, STEP_MS)) { return false; }
    TRX_Host_persistConfig(h, RF_CONFIG_ID);
    if (!wait_ev(TRX_EventConfigPersistComplete, STEP_MS)) { return false; }
    lb_up_step = 6;
    TRX_Host_registerRxStream(h, RX_STREAM, rxbuf, sizeof rxbuf, rx_stream_cb, TRX_EventFinalStreamStoreReceived | TRX_EventStreamStoreOverflow);
    rx_open = 0; tx_done = 0; rhead = rtail = 0;
    return store_tx_cmd();
}

int lbr_init(lbr_rx_fn rx)
{
    rx_fn = rx;
    if (!radio_present()) { state = LBR_ABSENT; return state; }
    state = radio_up() ? LBR_UP : LBR_FAILED;
    return state;
}
int lbr_state(void) { return state; }

int lbr_send(const uint8_t *pkt, unsigned n, uint32_t delay_ms)
{
    if (state != LBR_UP || n == 0u || n > LBR_RX_MAX || qn >= QN) { return -1; }
    q[qn].len = (uint8_t)n; memcpy(q[qn].d, pkt, n); q[qn].due = lb_millis() + delay_ms; qn++;
    return 0;
}

static bool send_now(const uint8_t *pkt, unsigned n)
{
    txpkt[0] = (uint8_t)n; memcpy(txpkt + 1, pkt, n);
    if (!store_rx_cmd()) { return false; }
    ev = 0;
    TRX_Host_storeStream(h, TX_STREAM, txpkt, (uint16_t)(1u + n), Stream_Retention_Flush_Streaming, cb, TRX_EventStreamStoreComplete);
    if (!wait_ev(TRX_EventStreamStoreComplete, IO_MS)) { return false; }
    tx_done = 0; last_cmd_status = 0xFFu;
    TRX_Host_submitCmd(h, TXW_SLOT);
    uint32_t t0 = lb_millis();
    while (!tx_done && !(ev & TRX_EventLastStatusError) && (uint32_t)(lb_millis() - t0) < IO_MS) { }
    ev = 0;
    bool ok = tx_done && last_cmd_status == TRX_CommandStatus_Finished;
    if (ok) { rx_open = 1; rx_started = lb_millis(); }   /* the chained receive window is now open */
    return ok;
}

static void restart(void)
{
    n_restarts++; last_restart_ms = lb_millis(); fails_in_a_row = 0;
    TRX_Host_close(h);
    h = NULL;
    if (!radio_present() || !radio_up()) { state = LBR_FAILED; } else { state = LBR_UP; }
}

void lbr_poll(void)
{
    if (state == LBR_ABSENT) { return; }
    uint32_t now = lb_millis();
    if (state == LBR_FAILED) {                                   /* try again every 30 s */
        if ((uint32_t)(now - last_restart_ms) >= RESTART_MIN_MS) { restart(); }
        return;
    }
    while (rtail != rhead) {
        uint8_t i = rtail % RXN; uint8_t buf[LBR_RX_MAX]; uint8_t len = ring[i].len; int8_t rssi = ring[i].rssi;
        memcpy(buf, ring[i].d, len);
        rtail++;
        n_received++;
        if (rx_fn) { rx_fn(buf, len, rssi); }
    }
    if (rx_open && (uint32_t)(now - rx_started) > RX_WINDOW_US / 1000u + 150u) { rx_open = 0; }   /* the end-of-window report never came */
    bool send_due = false;
    for (uint8_t i = 0; i < qn; i++) { if ((int32_t)(now - q[i].due) >= 0) { send_due = true; } }
    /* A send stores a new receive command in RX_SLOT; while a window still runs there the radio answers INVALID_STATE
     * (every status send failed this way, 2026-11-29). So a due send waits for the running window to end and no new
     * window opens before it. */
    if (send_due && rx_open) { return; }
    for (uint8_t i = 0; i < qn; i++) {
        if ((int32_t)(now - q[i].due) < 0) { continue; }
        uint8_t pkt[LBR_RX_MAX]; uint8_t len = q[i].len;
        memcpy(pkt, q[i].d, len);
        for (uint8_t k = i; k + 1u < qn; k++) { q[k] = q[k + 1u]; }
        qn--;
        if (send_now(pkt, len)) { n_sent++; fails_in_a_row = 0; }
        else {
            n_failed++;
            if (++fails_in_a_row >= RESTART_AFTER_FAILS && (uint32_t)(now - last_restart_ms) >= RESTART_MIN_MS) { restart(); }
        }
        return;                                                  /* one send a turn: the rest of the loop runs between sends */
    }
    if (rx_open && (uint32_t)(now - rx_started) > RX_WINDOW_US / 1000u + 150u) { rx_open = 0; }   /* the end-of-window report never came */
    if (!rx_open) {
        if (store_rx_cmd()) { TRX_Host_submitCmd(h, RX_SLOT); rx_open = 1; rx_started = lb_millis(); }
        else { n_failed++; }
    }
}

void lbr_stats(uint32_t *sent, uint32_t *failed, uint32_t *received, uint32_t *restarts)
{
    *sent = n_sent; *failed = n_failed; *received = n_received; *restarts = n_restarts;
}
