/*
 * isotp-c (ISO 15765-2) on the LP-MSPM0G3519: two links in one image, MCAN internal loopback, classic CAN, standard identifiers.
 *   link A sends on 0x7A0 (data) and listens on 0x7B0 (flow control)
 *   link B listens on 0x7A0 and sends flow control on 0x7B0; it also answers a 100 byte message back to A (sent on 0x7B0)
 * Every frame comes back to the controller's receive FIFO and the loop hands it to the link that owns that identifier.
 * The console (UART0, 115200) takes commands from host/isotp_test.py.
 */
#include <string.h>
#include "ti_msp_dl_config.h"
#include "bsp.h"
#include "isotp.h"

#define ID_A 0x7A0U /* A -> B */
#define ID_B 0x7B0U /* B -> A */
#define BIG 4095U
#define SMALLBUF 128U

volatile uint8_t g_isotp_bs = 8;
volatile uint8_t g_isotp_stmin = 0;

/* ------------------------------------------------------------------ the three functions the library asks for */
static uint32_t gDebug;
void isotp_user_debug(const char* message, ...) { (void)message; gDebug++; }
uint32_t isotp_user_get_ms(void) { return bsp_millis(); }
static volatile uint32_t gSendWaits, gSendFail;
int isotp_user_send_can(const uint32_t arbitration_id, const uint8_t* data, const uint8_t size) {
    /* The library treats a refused frame as a fatal send error, so wait for room in the controller's 6 frame transmit FIFO. */
    uint32_t t0 = bsp_micros();
    while (!can_tx(arbitration_id, false, data, size, false)) {
        gSendWaits++;
        if (bsp_micros() - t0 > 20000U) { gSendFail++; return ISOTP_RET_ERROR; }
    }
    return ISOTP_RET_OK;
}

static IsoTpLink linkA, linkB;
static uint8_t aSend[BIG], bRecv[BIG], aRecv[SMALLBUF], bSend[SMALLBUF];
static uint8_t tmpOut[BIG], tmpRx[BIG]; /* test harness buffers, shared by all commands */

/* ------------------------------------------------------------------ test data and CRC-32 (the host recomputes both) */
static void gen(uint8_t* o, size_t n, uint32_t seed) {
    uint32_t x = seed * 2654435761U + 1U;
    for (size_t i = 0; i < n; i++) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; o[i] = (uint8_t)(x >> 11); }
}
static uint32_t crc32(const uint8_t* d, size_t n) {
    uint32_t c = 0xFFFFFFFFU;
    for (size_t i = 0; i < n; i++) { c ^= d[i]; for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320U & (0U - (c & 1U))); }
    return ~c;
}

/* ------------------------------------------------------------------ frame path and timing hooks */
#define MAXCF 600U
static uint32_t cfTs[MAXCF];
static uint16_t fcAt[MAXCF];
static uint32_t cfCount, fcCount, ffCount, ffTs, firstFcTs, lastFrameTs;
static volatile bool gSilentB;      /* B ignores everything (does not answer with flow control) */
static volatile uint32_t gDropCfAfter = 0xFFFFFFFFU; /* A's consecutive frames after this many are swallowed (sender goes quiet mid-transfer) */
static uint32_t gDropped;
static uint32_t gFrames, gFramesForB, gFramesForA;

static void handle(const can_frame_t* f) {
    gFrames++;
    if (f->ext || f->rtr || f->len == 0U) return;
    uint8_t type = f->data[0] >> 4;
    if (f->id == ID_A) {
        if (type == 1U) { cfCount = 0; fcCount = 0; ffCount++; ffTs = f->ts_us; firstFcTs = 0; }
        if (type == 2U) {
            if (cfCount < MAXCF) cfTs[cfCount] = f->ts_us;
            cfCount++;
            if (cfCount > gDropCfAfter) { gDropped++; return; }
        }
        lastFrameTs = f->ts_us;
        gFramesForB++;
        if (!gSilentB) { uint8_t d[8]; memcpy(d, f->data, f->len); isotp_on_can_message(&linkB, d, f->len); }
    } else if (f->id == ID_B) {
        if (type == 3U) { if (fcCount < MAXCF) fcAt[fcCount] = (uint16_t)cfCount; fcCount++; if (firstFcTs == 0U) firstFcTs = f->ts_us; }
        gFramesForA++;
        uint8_t d[8]; memcpy(d, f->data, f->len); isotp_on_can_message(&linkA, d, f->len);
    }
}
static void step(void) {
    can_frame_t f;
    while (can_rx_pop(&f)) handle(&f);
    isotp_poll(&linkA);
    isotp_poll(&linkB);
}

/* ------------------------------------------------------------------ tests */
static uint32_t pr(const IsoTpLink* l) { return (uint32_t)(int32_t)l->send_protocol_result; }

/* gap statistics over the consecutive frames of the last transfer. Frames inside a block are separated by the sender's own timer
   (STmin); the first frame after a flow-control frame also waits for the FC to arrive, so those are counted apart. */
static void printGaps(uint32_t bs, uint32_t st) {
    uint32_t inN = 0, inMin = 0xFFFFFFFFU, inMax = 0, inViol = 0, edgeN = 0, edgeMin = 0xFFFFFFFFU, edgeMax = 0;
    uint64_t inSum = 0, edgeSum = 0;
    uint32_t n = cfCount < MAXCF ? cfCount : MAXCF;
    for (uint32_t k = 1; k < n; k++) { /* gap between CF k and CF k+1 (1-based) */
        uint32_t g = cfTs[k] - cfTs[k - 1U];
        bool inBlock = (bs == 0U) || (k % bs) != 0U;
        if (inBlock) { inN++; inSum += g; if (g < inMin) inMin = g; if (g > inMax) inMax = g; if (g < st * 1000U) inViol++; }
        else { edgeN++; edgeSum += g; if (g < edgeMin) edgeMin = g; if (g > edgeMax) edgeMax = g; }
    }
    uint32_t viol = 0, fcExp = 0;
    /* flow control frames: after each full block of bs frames, while data remains */
    uint32_t nfc = fcCount < MAXCF ? fcCount : MAXCF;
    for (uint32_t i = 1; i < nfc; i++) if (bs && (uint32_t)fcAt[i] - (uint32_t)fcAt[i - 1U] != bs) viol++;
    if (bs) fcExp = 1U + (cfCount > 0U ? (cfCount - 1U) / bs : 0U);
    pf("GAPS bs=%u st=%u cf=%u fc=%u fc_expected=%u block_violations=%u fc_first_at_cf=%u in_block_n=%u in_min_us=%u in_mean_us=%u in_max_us=%u in_below_stmin=%u edge_n=%u edge_min_us=%u edge_mean_us=%u edge_max_us=%u\n",
       bs, st, cfCount, fcCount, fcExp, viol, nfc ? (uint32_t)fcAt[0] : 0U, inN, inN ? inMin : 0U, inN ? (uint32_t)(inSum / inN) : 0U, inMax, inViol, edgeN, edgeN ? edgeMin : 0U, edgeN ? (uint32_t)(edgeSum / edgeN) : 0U, edgeMax);
}

/* xfer <len> <seed> [n]: A sends len bytes to B n times (seed, seed+1, ...); B's copy is compared with what was sent */
static void cmdXfer(const char* a) {
    uint32_t len = 0, seed = 0, n = 1, gaps = 0;
    bsp_parse_dec(&a, &len); bsp_parse_dec(&a, &seed); bsp_parse_dec(&a, &n); bsp_parse_dec(&a, &gaps);
    if (n == 0U) n = 1U;
    uint8_t* const out = tmpOut;
    uint32_t ok = 0, bad = 0, err = 0, sum = 0, mn = 0xFFFFFFFFU, mx = 0;
    for (uint32_t i = 0; i < n; i++) {
        gen(out, len, seed + i);
        linkB.receive_status = ISOTP_RECEIVE_STATUS_IDLE;
        uint32_t t0 = bsp_micros();
        int r = isotp_send(&linkA, out, (uint16_t)len);
        if (r != ISOTP_RET_OK) { pf("XFER %u send-failed r=%d\n", i, r); err++; continue; }
        uint32_t timeout = 20000000U;
        while (linkB.receive_status != ISOTP_RECEIVE_STATUS_FULL && linkA.send_status != ISOTP_SEND_STATUS_ERROR && bsp_micros() - t0 < timeout) step();
        uint32_t us = bsp_micros() - t0;
        uint16_t got = 0;
        uint8_t* const rx = tmpRx;
        if (isotp_receive(&linkB, rx, BIG, &got) != ISOTP_RET_OK) { pf("XFER %u no-data send_status=%u result=%d us=%u\n", i, linkA.send_status, linkA.send_protocol_result, us); err++; continue; }
        while (linkA.send_status == ISOTP_SEND_STATUS_INPROGRESS) step();
        gen(out, len, seed + i);
        bool same = got == len && memcmp(rx, out, len) == 0;
        if (n <= 4U || !same) pf("XFER %u len=%u got=%u crc=%08X us=%u %s\n", i, len, got, crc32(rx, got), us, same ? "ok" : "BAD");
        else if ((i & 15U) == 0U) pf("XFER %u len=%u got=%u crc=%08X us=%u ok\n", i, len, got, crc32(rx, got), us);
        if (same) ok++; else bad++;
        sum += us; if (us < mn) mn = us; if (us > mx) mx = us;
    }
    pf("XFERSUM len=%u n=%u ok=%u bad=%u err=%u bs=%u st=%u mean_us=%u min_us=%u max_us=%u\n", len, n, ok, bad, err, g_isotp_bs, g_isotp_stmin, ok ? sum / ok : 0U, mn, mx);
    if (gaps && len > 7U) printGaps(g_isotp_bs, g_isotp_stmin);
}

/* back <len> <seed>: B answers A (100 byte message the other way, on 0x7B0) */
static void cmdBack(const char* a) {
    uint32_t len = 0, seed = 0; bsp_parse_dec(&a, &len); bsp_parse_dec(&a, &seed);
    if (len > SMALLBUF) len = SMALLBUF;
    uint8_t out[SMALLBUF], rx[SMALLBUF]; uint16_t got = 0;
    gen(out, len, seed);
    linkA.receive_status = ISOTP_RECEIVE_STATUS_IDLE;
    uint32_t t0 = bsp_micros();
    int r = isotp_send(&linkB, out, (uint16_t)len);
    while (linkA.receive_status != ISOTP_RECEIVE_STATUS_FULL && bsp_micros() - t0 < 1000000U) step();
    uint32_t us = bsp_micros() - t0;
    int rr = isotp_receive(&linkA, rx, SMALLBUF, &got);
    while (linkB.send_status == ISOTP_SEND_STATUS_INPROGRESS && bsp_micros() - t0 < 1000000U) step();
    pf("BACK len=%u send=%d recv=%d got=%u crc=%08X us=%u %s\n", len, r, rr, got, crc32(rx, got), us, (rr == 0 && got == len && memcmp(rx, out, len) == 0) ? "ok" : "BAD");
}

/* silent <1|2>: 1 = receiver B does not answer with flow control; 2 = sender A goes quiet after 3 consecutive frames */
static void cmdSilent(const char* a) {
    uint32_t v = 0; bsp_parse_dec(&a, &v);
    uint8_t* const out = tmpOut;
    gen(out, 200, 99U + v);
    linkB.receive_status = ISOTP_RECEIVE_STATUS_IDLE; linkB.receive_protocol_result = 0;
    linkA.send_status = ISOTP_SEND_STATUS_IDLE; linkA.send_protocol_result = 0;
    if (v == 1U) gSilentB = true; else gDropCfAfter = 3U;
    uint32_t t0 = bsp_micros();
    int r = isotp_send(&linkA, out, 200U);
    uint32_t doneUs = 0;
    if (v == 1U) {
        while (linkA.send_status == ISOTP_SEND_STATUS_INPROGRESS && bsp_micros() - t0 < 2000000U) step();
        doneUs = bsp_micros() - t0;
        pf("SILENT v=1 send=%d send_status=%u send_result=%d after_us=%u b_frames_ignored=%u\n", r, linkA.send_status, linkA.send_protocol_result, doneUs, gFramesForB);
    } else {
        while (linkB.receive_status == ISOTP_RECEIVE_STATUS_INPROGRESS || bsp_micros() - t0 < 5000U) { step(); if (bsp_micros() - t0 > 2000000U) break; }
        doneUs = bsp_micros() - t0;
        pf("SILENT v=2 send=%d receive_status=%u receive_result=%d after_us=%u cf_swallowed=%u\n", r, linkB.receive_status, linkB.receive_protocol_result, doneUs, gDropped);
    }
    gSilentB = false; gDropCfAfter = 0xFFFFFFFFU;
    linkA.send_status = ISOTP_SEND_STATUS_IDLE; /* the sender gave up (v=1) or is still waiting for a block (v=2): clear it for the next test */
    uint32_t w = bsp_millis(); while (bsp_millis() - w < 200U) step();
    linkB.receive_status = ISOTP_RECEIVE_STATUS_IDLE;
    /* a clean transfer afterwards */
    gen(out, 200, 5U);
    uint8_t* const rx = tmpRx; uint16_t got = 0;
    int r2 = isotp_send(&linkA, out, 200U);
    t0 = bsp_micros();
    while (linkB.receive_status != ISOTP_RECEIVE_STATUS_FULL && bsp_micros() - t0 < 1000000U) step();
    int rr = isotp_receive(&linkB, rx, BIG, &got);
    pf("SILENT v=%u next_clean_transfer send=%d recv=%d got=%u %s\n", v, r2, rr, got, (rr == 0 && got == 200U && memcmp(rx, out, 200U) == 0) ? "ok" : "BAD");
}

/* wrongsn <1|2>: raw frames from "A" straight onto the bus. 1: first frame of 20 bytes, then a consecutive frame numbered 2 instead of 1.
   2: first frame, consecutive frame 1, consecutive frame 1 again (a repeat). Then the same transfer sent correctly. */
static void cmdWrongSn(const char* a) {
    uint32_t v = 0; bsp_parse_dec(&a, &v);
    uint8_t d[20]; gen(d, 20, 31U);
    linkB.receive_status = ISOTP_RECEIVE_STATUS_IDLE; linkB.receive_protocol_result = 0;
    uint8_t ff[8] = {0x10, 20, d[0], d[1], d[2], d[3], d[4], d[5]};
    uint8_t cf1[8] = {0x21, d[6], d[7], d[8], d[9], d[10], d[11], d[12]};
    uint8_t cf2[8] = {0x22, d[13], d[14], d[15], d[16], d[17], d[18], d[19]};
    can_tx(ID_A, false, ff, 8, false);
    uint32_t w = bsp_millis(); while (bsp_millis() - w < 5U) step();
    if (v == 1U) can_tx(ID_A, false, cf2, 8, false);                         /* skips number 1 */
    else { can_tx(ID_A, false, cf1, 8, false); w = bsp_millis(); while (bsp_millis() - w < 5U) step(); can_tx(ID_A, false, cf1, 8, false); }
    w = bsp_millis(); while (bsp_millis() - w < 10U) step();
    uint16_t got = 0; uint8_t* const rx = tmpRx;
    int rr = isotp_receive(&linkB, rx, BIG, &got);
    pf("WRONGSN v=%u receive_result=%d receive_status=%u delivered=%u\n", v, linkB.receive_protocol_result, linkB.receive_status, rr == 0);
    /* the same 20 bytes, sent by the library */
    linkB.receive_status = ISOTP_RECEIVE_STATUS_IDLE;
    int r2 = isotp_send(&linkA, d, 20U);
    uint32_t t0 = bsp_micros();
    while (linkB.receive_status != ISOTP_RECEIVE_STATUS_FULL && bsp_micros() - t0 < 1000000U) step();
    rr = isotp_receive(&linkB, rx, BIG, &got);
    pf("WRONGSN v=%u next_clean_transfer send=%d recv=%d got=%u %s\n", v, r2, rr, got, (rr == 0 && got == 20U && memcmp(rx, d, 20U) == 0) ? "ok" : "BAD");
}

/* oversize: a 4095 byte message into a receiver whose buffer is smaller must be refused with a flow-control overflow */
static void cmdOverflow(void) {
    uint16_t save = linkB.receive_buf_size;
    uint8_t* const out = tmpOut; gen(out, 1000, 8U);
    linkB.receive_buf_size = 500; linkB.receive_status = ISOTP_RECEIVE_STATUS_IDLE; linkB.receive_protocol_result = 0;
    int r = isotp_send(&linkA, out, 1000U);
    uint32_t t0 = bsp_micros();
    while (linkA.send_status == ISOTP_SEND_STATUS_INPROGRESS && bsp_micros() - t0 < 500000U) step();
    pf("OVERFLOW send=%d send_status=%u send_result=%d receive_result=%d us=%u\n", r, linkA.send_status, linkA.send_protocol_result, linkB.receive_protocol_result, bsp_micros() - t0);
    linkB.receive_buf_size = save; linkA.send_status = ISOTP_SEND_STATUS_IDLE;
    uint32_t w = bsp_millis(); while (bsp_millis() - w < 300U) step();
    linkB.receive_status = ISOTP_RECEIVE_STATUS_IDLE; linkA.send_status = ISOTP_SEND_STATUS_IDLE;
}

static void cmdStat(void) {
    pf("STAT frames=%u for_a=%u for_b=%u rx_lost=%u rx_ring_peak=%u send_waits=%u send_fail=%u debug_msgs=%u bs=%u st=%u\n", gFrames, gFramesForA, gFramesForB, can_rx_lost(), can_rx_peak(), gSendWaits, gSendFail, gDebug, g_isotp_bs, g_isotp_stmin);
}

void app_command(char* line) {
    if (!strncmp(line, "ping", 4)) pf("PONG t=%u\n", bsp_millis());
    else if (!strncmp(line, "cfg ", 4)) {
        const char* a = line + 4; uint32_t bs = 8, st = 0; bsp_parse_dec(&a, &bs); bsp_parse_dec(&a, &st);
        g_isotp_bs = (uint8_t)bs; g_isotp_stmin = (uint8_t)(st > 127U ? 127U : st);
        pf("CFG bs=%u st=%u\n", g_isotp_bs, g_isotp_stmin);
    }
    else if (!strncmp(line, "rate ", 5)) {
        const char* a = line + 5; uint32_t k = 1000; bsp_parse_dec(&a, &k);
        pf("RATE kbps=%u r=%d\n", k, can_init(k, 0));
    }
    else if (!strncmp(line, "xfer ", 5)) cmdXfer(line + 5);
    else if (!strncmp(line, "back ", 5)) cmdBack(line + 5);
    else if (!strncmp(line, "silent ", 7)) cmdSilent(line + 7);
    else if (!strncmp(line, "wrongsn ", 8)) cmdWrongSn(line + 8);
    else if (!strncmp(line, "overflow", 8)) cmdOverflow();
    else if (!strncmp(line, "stat", 4)) cmdStat();
    else if (!strncmp(line, "reboot", 6)) { pf("REBOOT\n"); DL_SYSCTL_resetDevice(DL_SYSCTL_RESET_SYSRST); }
    else if (!strncmp(line, "help", 4)) pf("CMDS ping cfg <bs> <stmin ms> rate <kbps> xfer <len> <seed> [n] [gaps] back <len> <seed> silent <1|2> wrongsn <1|2> overflow stat reboot\n");
    else if (line[0]) pf("ERR unknown command\n");
}

int main(void) {
    bsp_init();
    pf("\nisotp-c on LP-MSPM0G3519, MCAN internal loopback\n");
    if (can_init(1000, 0) != 0) { pf("FAIL can_init\n"); for (;;) {} }
    isotp_init_link(&linkA, ID_A, aSend, BIG, aRecv, SMALLBUF);
    isotp_init_link(&linkB, ID_B, bSend, SMALLBUF, bRecv, BIG);
    pf("READY t=%u linkA_send=0x%03X linkB_send=0x%03X bs=%u st=%u link_struct_bytes=%u\n", bsp_millis(), ID_A, ID_B, g_isotp_bs, g_isotp_stmin, (uint32_t)sizeof(IsoTpLink));
    for (;;) { step(); bsp_poll_console(); }
}
