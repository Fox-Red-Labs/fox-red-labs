/*
 * libcanard v5 on the LP-MSPM0G3519: two Cyphal/CAN node instances (A = node 11, B = node 22) in one image, on the MCAN controller in
 * internal loopback. Every frame either node sends comes back to the controller's receive FIFO and is fed to both instances, except
 * that an instance never gets a frame carrying its own node-ID as source (a real bus does not echo a node's own frames either).
 *
 *   node A publishes uavcan.node.Heartbeat.1.0 (subject 7509) once a second, a 300 byte message on subject 1001, and calls service 100
 *   node B subscribes to both, reassembles, and serves service 100; B also calls service 101, which A serves
 *
 * The console (UART0, 115200) takes commands from host/libcanard_test.py. Events print as one line each.
 */
#include <string.h>
#include "ti_msp_dl_config.h"
#include "bsp.h"
#include "canard.h"

#define NODE_A 11U
#define NODE_B 22U
#define SUBJ_HEARTBEAT 7509U
#define SUBJ_BIG 1001U
#define SUBJ_SMALL 1002U
#define SVC_AB 100U /* A calls, B serves */
#define SVC_BA 101U /* B calls, A serves */
#define BIG_LEN 300U
#define REQ_LEN 50U
#define RESP_LEN 100U
#define TX_QUEUE 64U

/* ------------------------------------------------------------------ allocator
   Two block sizes from static arrays; each canard_mem_t carries its purpose in .context so a purpose can be made to fail. */
enum { K_TXT, K_TXF, K_RXS, K_RXP, K_N };
static const char* const kName[K_N] = {"tx_transfer", "tx_frame", "rx_session", "rx_payload"};
#define SMALL_SZ 128U
#define SMALL_N 96U
#define LARGE_SZ 512U
#define LARGE_N 6U
static uint32_t smallPool[SMALL_N][SMALL_SZ / 4U];
static uint32_t largePool[LARGE_N][LARGE_SZ / 4U];
static uint8_t smallUsed[SMALL_N], largeUsed[LARGE_N];
typedef struct { uint32_t inuse, peak, fails, allocs, maxsize; } kstat_t;
static kstat_t ks[K_N];
static uint32_t gFailMask; /* bit k set: allocations for purpose k fail */

static void* mem_alloc(const canard_mem_t m, const size_t size) {
    const uint32_t k = (uint32_t)(uintptr_t)m.context;
    if (gFailMask & (1U << k)) { ks[k].fails++; return NULL; }
    void* p = NULL;
    if (size <= SMALL_SZ) {
        for (uint32_t i = 0; i < SMALL_N; i++) if (!smallUsed[i]) { smallUsed[i] = 1; p = smallPool[i]; break; }
    } else if (size <= LARGE_SZ) {
        for (uint32_t i = 0; i < LARGE_N; i++) if (!largeUsed[i]) { largeUsed[i] = 1; p = largePool[i]; break; }
    }
    if (p == NULL) { ks[k].fails++; return NULL; }
    ks[k].allocs++;
    if (++ks[k].inuse > ks[k].peak) ks[k].peak = ks[k].inuse;
    if (size > ks[k].maxsize) ks[k].maxsize = (uint32_t)size;
    return p;
}
static void mem_free(const canard_mem_t m, const size_t size, void* const ptr) {
    (void)size;
    if (ptr == NULL) return;
    const uint32_t k = (uint32_t)(uintptr_t)m.context;
    uint8_t* b = (uint8_t*)ptr;
    if (b >= (uint8_t*)smallPool && b < (uint8_t*)smallPool + sizeof smallPool) smallUsed[(size_t)(b - (uint8_t*)smallPool) / SMALL_SZ] = 0;
    else if (b >= (uint8_t*)largePool && b < (uint8_t*)largePool + sizeof largePool) largeUsed[(size_t)(b - (uint8_t*)largePool) / LARGE_SZ] = 0;
    ks[k].inuse--;
}
static const canard_mem_vtable_t memVt = {.free = mem_free, .alloc = mem_alloc};
static canard_mem_set_t memSet(void) {
    canard_mem_set_t s;
    s.tx_transfer = (canard_mem_t){&memVt, (void*)(uintptr_t)K_TXT};
    s.tx_frame = (canard_mem_t){&memVt, (void*)(uintptr_t)K_TXF};
    s.rx_session = (canard_mem_t){&memVt, (void*)(uintptr_t)K_RXS};
    s.rx_payload = (canard_mem_t){&memVt, (void*)(uintptr_t)K_RXP};
    s.rx_filters = (canard_mem_t){&memVt, (void*)(uintptr_t)K_RXP};
    return s;
}
static uint32_t transientInuse(void) { return ks[K_TXT].inuse + ks[K_TXF].inuse + ks[K_RXP].inuse; } /* blocks that must all be back in the pool when nothing is in flight */

/* ------------------------------------------------------------------ nodes */
static canard_t nodeA, nodeB;
static bool gFd;
static bool gLog = true;

static canard_us_t vt_now(const canard_t* c) { (void)c; return (canard_us_t)bsp_micros64(); }
static bool vt_tx(canard_t* c, void* uc, canard_us_t deadline, uint_least8_t iface, bool fd, uint32_t id, canard_bytes_t d) {
    (void)c; (void)uc; (void)deadline; (void)iface;
    return can_tx(id, true, (const uint8_t*)d.data, (uint8_t)d.size, fd);
}
static const canard_vtable_t vt = {.now = vt_now, .tx = vt_tx, .filter = NULL};

static void releasePayload(canard_subscription_t* s, canard_payload_t pl) {
    if (pl.origin.data != NULL) s->owner->mem.rx_payload.vtable->free(s->owner->mem.rx_payload, pl.origin.size, pl.origin.data);
}
static canard_bytes_chain_t chain(const void* d, size_t n) { return (canard_bytes_chain_t){.bytes = {n, d}, .next = NULL}; }

/* ------------------------------------------------------------------ test data and CRC-32 (for the host to cross-check) */
static void gen(uint8_t* o, size_t n, uint32_t seed) {
    uint32_t x = seed * 2654435761U + 1U;
    for (size_t i = 0; i < n; i++) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; o[i] = (uint8_t)(x >> 11); }
}
static uint32_t crc32(const uint8_t* d, size_t n) {
    uint32_t c = 0xFFFFFFFFU;
    for (size_t i = 0; i < n; i++) { c ^= d[i]; for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320U & (0U - (c & 1U))); }
    return ~c;
}

/* ------------------------------------------------------------------ subscriptions */
static canard_subscription_t subHb, subBig, subSmall, subReqB, subRespA, subReqA, subRespB;

static struct { volatile uint32_t cnt, uptime, tid, tsMs; uint8_t health, mode, vssc, src; } hb;
static void onHeartbeat(canard_subscription_t* s, canard_us_t ts, canard_prio_t pr, uint_least8_t src, uint_least8_t tid, canard_payload_t pl) {
    (void)pr;
    if (pl.view.size >= 7U) {
        const uint8_t* d = (const uint8_t*)pl.view.data;
        hb.uptime = (uint32_t)d[0] | ((uint32_t)d[1] << 8) | ((uint32_t)d[2] << 16) | ((uint32_t)d[3] << 24);
        hb.health = d[4] & 3U; hb.mode = d[5] & 7U; hb.vssc = d[6];
        hb.tid = tid; hb.src = src; hb.tsMs = (uint32_t)(ts / 1000); hb.cnt++;
        if (gLog) pf("HB t=%u src=%u tid=%u up=%u health=%u mode=%u vssc=%u\n", hb.tsMs, src, tid, hb.uptime, hb.health, hb.mode, hb.vssc);
    }
    releasePayload(s, pl);
}

static struct { volatile uint32_t cnt; size_t len; uint8_t tid, src; uint32_t tsUs; uint8_t buf[BIG_LEN + 20U]; } big;
static void onBig(canard_subscription_t* s, canard_us_t ts, canard_prio_t pr, uint_least8_t src, uint_least8_t tid, canard_payload_t pl) {
    (void)pr;
    big.len = pl.view.size > sizeof big.buf ? sizeof big.buf : pl.view.size;
    memcpy(big.buf, pl.view.data, big.len);
    big.tid = tid; big.src = src; big.tsUs = (uint32_t)ts; big.cnt++;
    releasePayload(s, pl);
}
static struct { volatile uint32_t cnt; size_t len; } small;
static void onSmall(canard_subscription_t* s, canard_us_t ts, canard_prio_t pr, uint_least8_t src, uint_least8_t tid, canard_payload_t pl) {
    (void)ts; (void)pr; (void)src; (void)tid;
    small.len = pl.view.size; small.cnt++;
    releasePayload(s, pl);
}

/* service side: the callback only stores the request; the response is sent from the main loop (the library forbids publishing inside a callback) */
typedef struct { canard_t* node; uint16_t svc; volatile bool pending; uint8_t client, tid; size_t len; uint8_t req[REQ_LEN + 8U]; volatile uint32_t served; } server_t;
typedef struct { volatile bool done; size_t len; uint8_t tid, src; uint8_t buf[RESP_LEN + 8U]; } client_t;
static server_t srvB = {.node = &nodeB, .svc = SVC_AB}, srvA = {.node = &nodeA, .svc = SVC_BA};
static client_t cliA, cliB; /* A waits for a response of service 100, B for service 101 */
static uint32_t gReqDrop;
static void onRequest(canard_subscription_t* s, canard_us_t ts, canard_prio_t pr, uint_least8_t src, uint_least8_t tid, canard_payload_t pl) {
    (void)ts; (void)pr;
    server_t* sv = (server_t*)s->user_context;
    if (sv->pending) gReqDrop++;
    else {
        sv->len = pl.view.size > sizeof sv->req ? sizeof sv->req : pl.view.size;
        memcpy(sv->req, pl.view.data, sv->len);
        sv->client = src; sv->tid = tid; sv->pending = true;
    }
    releasePayload(s, pl);
}
static void onResponse(canard_subscription_t* s, canard_us_t ts, canard_prio_t pr, uint_least8_t src, uint_least8_t tid, canard_payload_t pl) {
    (void)ts; (void)pr;
    client_t* c = (client_t*)s->user_context;
    c->len = pl.view.size > sizeof c->buf ? sizeof c->buf : pl.view.size;
    memcpy(c->buf, pl.view.data, c->len);
    c->tid = tid; c->src = src; c->done = true;
    releasePayload(s, pl);
}
static const canard_subscription_vtable_t svHb = {onHeartbeat}, svBig = {onBig}, svSmall = {onSmall}, svReq = {onRequest}, svResp = {onResponse};

static void respFor(const uint8_t* req, size_t rl, uint8_t* out) {
    for (size_t i = 0; i < RESP_LEN; i++) out[i] = (uint8_t)(req[i % rl] ^ (uint8_t)(i * 7U + 0x5AU));
}

/* ------------------------------------------------------------------ frame path: controller -> both instances */
static volatile uint32_t gCorruptMode;  /* 0 off; 1 flip a payload bit of the 2nd frame; 2 flip a transfer-CRC byte of the last frame; 3 flip the toggle bit of the 2nd frame */
static volatile uint32_t gCorruptDone, gBigFramesSeen;
static volatile bool gDump;
static uint8_t dumpBuf[768];
static uint32_t dumpLen;
static uint32_t gFramesIn, gFramesDropSelf;

static void feed(canard_t* n, const can_frame_t* f) {
    if ((f->id & 0x7FU) == n->node_id) { gFramesDropSelf++; return; }
    uint8_t buf[64];
    memcpy(buf, f->data, f->len);
    uint32_t len = f->len;
    if (n == &nodeB && gCorruptMode != 0U && ((f->id >> 8) & 0x1FFFU) == SUBJ_BIG && ((f->id >> 25) & 1U) == 0U /* message */ && ((f->id >> 7) & 1U) == 0U) {
        const bool last = (buf[len - 1U] & 0x40U) != 0U;
        gBigFramesSeen++;
        if (gCorruptMode == 1U && gBigFramesSeen == 2U) { buf[3] ^= 0x10U; gCorruptDone++; }
        else if (gCorruptMode == 2U && last && len >= 2U) { buf[len - 2U] ^= 0x01U; gCorruptDone++; } /* low byte of the transfer CRC: in the last frame, just before the tail byte */
        else if (gCorruptMode == 3U && gBigFramesSeen == 2U) { buf[len - 1U] ^= 0x20U; gCorruptDone++; }
    }
    const canard_us_t ts = (canard_us_t)bsp_micros64() - (canard_us_t)(uint32_t)(bsp_micros() - f->ts_us); /* 64 bit arrival time */
    (void)canard_ingest_frame(n, ts, 0, f->id, (canard_bytes_t){len, buf});
}

static uint32_t gHbNextMs, gHbTid, gHbOn = 1;
static uint32_t gBigTid; /* transfer-ID of the next subject 1001 transfer; counts on, wraps at 32 in the frame tail */
static bool publishBig(const void* d, size_t n, uint32_t* tidOut) {
    uint32_t tid = gBigTid++ & 31U;
    if (tidOut) *tidOut = tid;
    return canard_publish_13b(&nodeA, (canard_us_t)bsp_micros64() + 2000000, 1U, canard_prio_nominal, SUBJ_BIG, (uint8_t)tid, chain(d, n), NULL);
}
static void publishHeartbeat(void) {
    uint32_t up = bsp_millis() / 1000U;
    uint8_t d[7] = {(uint8_t)up, (uint8_t)(up >> 8), (uint8_t)(up >> 16), (uint8_t)(up >> 24), 0 /* health nominal */, 0 /* mode operational */, 0};
    if (canard_publish_13b(&nodeA, (canard_us_t)bsp_micros64() + 1000000, 1U, canard_prio_nominal, SUBJ_HEARTBEAT, (uint8_t)(gHbTid & 31U), chain(d, sizeof d), NULL)) gHbTid++;
}

static void step(void) {
    can_frame_t f;
    while (can_rx_pop(&f)) {
        gFramesIn++;
        if (!f.ext || f.rtr) continue;
        if (gDump && ((f.id >> 8) & 0x1FFFU) == SUBJ_BIG && (f.id & 0x7FU) == NODE_A && dumpLen + 5U + f.len <= sizeof dumpBuf) {
            dumpBuf[dumpLen++] = f.len;
            memcpy(&dumpBuf[dumpLen], &f.id, 4); dumpLen += 4U;
            memcpy(&dumpBuf[dumpLen], f.data, f.len); dumpLen += f.len;
        }
        feed(&nodeA, &f);
        feed(&nodeB, &f);
    }
    server_t* sv[2] = {&srvA, &srvB};
    for (int i = 0; i < 2; i++) {
        if (sv[i]->pending) {
            uint8_t out[RESP_LEN];
            respFor(sv[i]->req, REQ_LEN, out); /* the request type is 50 bytes; CAN FD pads a frame to a valid length */
            if (canard_respond(sv[i]->node, (canard_us_t)bsp_micros64() + 1000000, canard_prio_nominal, sv[i]->svc, sv[i]->client, sv[i]->tid, chain(out, RESP_LEN), NULL)) {
                sv[i]->pending = false; sv[i]->served++;
            }
        }
    }
    if (gHbOn && (int32_t)(bsp_millis() - gHbNextMs) >= 0) { gHbNextMs += 1000U; publishHeartbeat(); }
    const uint8_t ready = can_tx_free() > 0U ? 1U : 0U;
    canard_poll(&nodeA, ready);
    canard_poll(&nodeB, can_tx_free() > 0U ? 1U : 0U);
}
static void spin(uint32_t ms) { uint32_t t = bsp_millis(); while (bsp_millis() - t < ms) step(); }

static void setMode(bool fd) {
    gFd = fd;
    int r = fd ? can_init(1000, 5000) : can_init(1000, 0);
    nodeA.tx.fd = fd; nodeB.tx.fd = fd;
    pf("MODE %s nominal=1000 data=%u r=%d\n", fd ? "fd" : "classic", fd ? 5000U : 1000U, r);
}

/* ------------------------------------------------------------------ tests */
static void cmdMf(const char* a) {
    uint32_t n = 0, seed = 0, dump = 0;
    bsp_parse_dec(&a, &n); bsp_parse_dec(&a, &seed); bsp_parse_dec(&a, &dump);
    uint8_t src[BIG_LEN];
    uint32_t ok = 0, bad = 0, lost = 0, sum = 0, mn = 0xFFFFFFFFU, mx = 0;
    bool prevLog = gLog; gLog = false;
    for (uint32_t i = 0; i < n; i++) {
        gen(src, BIG_LEN, seed + i);
        uint32_t tid, c0 = big.cnt;
        gDump = dump && i < 2U;
        uint32_t t0 = bsp_micros();
        if (!publishBig(src, BIG_LEN, &tid)) { pf("MF %u publish-failed\n", i); lost++; continue; }
        while (big.cnt == c0 && bsp_micros() - t0 < 1000000U) step();
        uint32_t us = bsp_micros() - t0;
        gDump = false;
        for (uint32_t o = 0; o < dumpLen;) { /* raw frames of this transfer, printed after it so the console does not slow the bus side */
            uint32_t id; memcpy(&id, &dumpBuf[o + 1U], 4);
            pf("F %08X %u ", id, dumpBuf[o]);
            for (uint8_t j = 0; j < dumpBuf[o]; j++) pf("%02X", dumpBuf[o + 5U + j]);
            pf("\n");
            o += 5U + dumpBuf[o];
        }
        dumpLen = 0;
        if (big.cnt == c0) { pf("MF %u timeout\n", i); lost++; continue; }
        bool same = big.len == BIG_LEN && memcmp(big.buf, src, BIG_LEN) == 0 && big.tid == tid && big.src == NODE_A;
        pf("MF %u tid=%u rtid=%u len=%u crc=%08X us=%u %s\n", i, tid, big.tid, big.len, crc32(big.buf, big.len), us, same ? "ok" : "BAD");
        if (same) ok++; else bad++;
        sum += us; if (us < mn) mn = us; if (us > mx) mx = us;
    }
    pf("MFSUM mode=%s n=%u ok=%u bad=%u lost=%u mean_us=%u min_us=%u max_us=%u frames=%s oom=%u rx_frame=%u rx_transfer=%u\n", gFd ? "fd" : "classic", n, ok, bad, lost,
       ok ? sum / ok : 0U, mn, mx, gFd ? "63" : "7", (uint32_t)nodeB.err.oom, (uint32_t)nodeB.err.rx_frame, (uint32_t)nodeB.err.rx_transfer);
    gLog = prevLog;
}

static void cmdSvc(const char* a) {
    uint32_t n = 0; bsp_parse_dec(&a, &n);
    uint8_t req[REQ_LEN], exp[RESP_LEN];
    uint32_t okAB = 0, okBA = 0, sumAB = 0, sumBA = 0, fail = 0;
    bool prevLog = gLog; gLog = false;
    for (uint32_t k = 0; k < n; k++) {
        for (int dir = 0; dir < 2; dir++) {
            canard_t* cl = dir == 0 ? &nodeA : &nodeB;
            client_t* c = dir == 0 ? &cliA : &cliB;
            uint16_t svc = dir == 0 ? SVC_AB : SVC_BA;
            uint8_t server = dir == 0 ? NODE_B : NODE_A, me = dir == 0 ? NODE_A : NODE_B;
            (void)me;
            gen(req, REQ_LEN, 5000U + k * 2U + (uint32_t)dir);
            respFor(req, REQ_LEN, exp);
            c->done = false;
            uint32_t t0 = bsp_micros();
            if (!canard_request(cl, (canard_us_t)bsp_micros64() + 2000000, canard_prio_nominal, svc, server, (uint8_t)(k & 31U), chain(req, REQ_LEN), NULL)) { fail++; pf("SVC %u dir=%u request-failed\n", k, dir); continue; }
            while (!c->done && bsp_micros() - t0 < 1000000U) step();
            uint32_t us = bsp_micros() - t0;
            bool good = c->done && c->len == RESP_LEN && memcmp(c->buf, exp, RESP_LEN) == 0 && c->tid == (k & 31U) && c->src == server;
            if (!good) { fail++; pf("SVC %u dir=%u BAD done=%u len=%u tid=%u\n", k, dir, c->done, c->len, c->tid); continue; }
            if (dir == 0) { okAB++; sumAB += us; } else { okBA++; sumBA += us; }
        }
    }
    pf("SVCSUM mode=%s n=%u ok_ab=%u ok_ba=%u fail=%u mean_us_ab=%u mean_us_ba=%u req_len=%u resp_len=%u\n", gFd ? "fd" : "classic", n, okAB, okBA, fail,
       okAB ? sumAB / okAB : 0U, okBA ? sumBA / okBA : 0U, REQ_LEN, RESP_LEN);
    gLog = prevLog;
}

/* corrupt <1|2|3>: one multi-frame transfer with a frame damaged on its way into node B, then a clean one */
static void cmdCorrupt(const char* a) {
    uint32_t v = 0; bsp_parse_dec(&a, &v);
    uint8_t src[BIG_LEN]; gen(src, BIG_LEN, 777U + v);
    bool prevLog = gLog; gLog = false;
    spin(50);
    uint32_t c0 = big.cnt, rt0 = (uint32_t)nodeB.err.rx_transfer, rf0 = (uint32_t)nodeB.err.rx_frame;
    gCorruptMode = v; gCorruptDone = 0; gBigFramesSeen = 0;
    publishBig(src, BIG_LEN, NULL);
    spin(300);
    gCorruptMode = 0;
    uint32_t delivered = big.cnt - c0, drt = (uint32_t)nodeB.err.rx_transfer - rt0, drf = (uint32_t)nodeB.err.rx_frame - rf0;
    uint32_t c1 = big.cnt;
    publishBig(src, BIG_LEN, NULL);
    spin(300);
    bool rec = big.cnt == c1 + 1U && memcmp(big.buf, src, BIG_LEN) == 0 && big.len == BIG_LEN;
    pf("CORRUPT v=%u frames_changed=%u delivered=%u d_rx_transfer=%u d_rx_frame=%u next_clean_ok=%u\n", v, gCorruptDone, delivered, drt, drf, rec);
    gLog = prevLog;
}

/* oom <1..5> */
static void cmdOom(const char* a) {
    uint32_t v = 0; bsp_parse_dec(&a, &v);
    uint8_t src[BIG_LEN]; gen(src, BIG_LEN, 4242U + v);
    bool prevLog = gLog; gLog = false;
    gHbOn = 0; spin(100);
    uint32_t base = transientInuse(), sess0 = ks[K_RXS].inuse;
    uint64_t oom0 = nodeA.err.oom + nodeB.err.oom, cap0 = nodeA.err.tx_capacity, sac0 = nodeA.err.tx_sacrifice;
    uint32_t delivered = 0, pubOk = 0, extra = 0, c0;
    if (v == 1U || v == 4U) { /* publish with tx_frame (1) or tx_transfer (4) allocation failing */
        gFailMask = v == 1U ? (1U << K_TXF) : (1U << K_TXT);
        pubOk = publishBig(src, BIG_LEN, NULL);
        c0 = big.cnt; spin(100); delivered = big.cnt - c0;
        gFailMask = 0;
        c0 = big.cnt;
        extra = publishBig(src, BIG_LEN, NULL);
        spin(300);
        extra = extra && big.cnt == c0 + 1U && memcmp(big.buf, src, BIG_LEN) == 0;
    } else if (v == 2U) { /* receive payload buffer allocation fails in node B */
        gFailMask = 1U << K_RXP; c0 = big.cnt;
        pubOk = publishBig(src, BIG_LEN, NULL);
        spin(300); delivered = big.cnt - c0;
        gFailMask = 0; c0 = big.cnt;
        extra = publishBig(src, BIG_LEN, NULL);
        spin(300);
        extra = extra && big.cnt == c0 + 1U && memcmp(big.buf, src, BIG_LEN) == 0;
    } else if (v == 3U) { /* a first transfer from a new publisher needs a receive session: make that fail */
        gFailMask = 1U << K_RXS; c0 = small.cnt;
        pubOk = canard_publish_13b(&nodeA, (canard_us_t)bsp_micros64() + 2000000, 1U, canard_prio_nominal, SUBJ_SMALL, 0U, chain(src, 4), NULL);
        spin(100); delivered = small.cnt - c0;
        gFailMask = 0; c0 = small.cnt;
        extra = canard_publish_13b(&nodeA, (canard_us_t)bsp_micros64() + 2000000, 1U, canard_prio_nominal, SUBJ_SMALL, 1U, chain(src, 4), NULL);
        spin(100); extra = extra && small.cnt == c0 + 1U;
    } else if (v == 5U) { /* more transfers than the 64 frame queue holds, sent without servicing the bus */
        uint32_t accepted = 0, refused = 0;
        for (uint32_t i = 0; i < 20U; i++) { if (publishBig(src, BIG_LEN, NULL)) accepted++; else refused++; }
        pubOk = accepted; extra = refused;
        c0 = big.cnt; spin(1500); delivered = big.cnt - c0;
    }
    spin(300);
    pf("OOM v=%u publish_ok=%u delivered=%u recovered_or_refused=%u d_oom=%u d_tx_capacity=%u d_tx_sacrifice=%u transient_before=%u transient_after=%u sessions_before=%u sessions_after=%u\n", v, pubOk, delivered, extra,
       (uint32_t)(nodeA.err.oom + nodeB.err.oom - oom0), (uint32_t)(nodeA.err.tx_capacity - cap0), (uint32_t)(nodeA.err.tx_sacrifice - sac0), base, transientInuse(), sess0, ks[K_RXS].inuse);
    gHbOn = 1; gHbNextMs = bsp_millis() + 1000U;
    gLog = prevLog;
}

static void cmdStat(void) {
    pf("STAT mode=%s frames_in=%u self_dropped=%u rx_lost=%u rx_ring_peak=%u hb_cnt=%u hb_sent=%u\n", gFd ? "fd" : "classic", gFramesIn, gFramesDropSelf, can_rx_lost(), can_rx_peak(), hb.cnt, gHbTid);
    for (uint32_t k = 0; k < K_N; k++) pf("MEM %s inuse=%u peak=%u allocs=%u fails=%u maxsize=%u\n", kName[k], ks[k].inuse, ks[k].peak, ks[k].allocs, ks[k].fails, ks[k].maxsize);
    pf("ERR A oom=%u tx_capacity=%u tx_sacrifice=%u tx_expiration=%u rx_frame=%u rx_transfer=%u collision=%u | B oom=%u tx_capacity=%u rx_frame=%u rx_transfer=%u collision=%u\n",
       (uint32_t)nodeA.err.oom, (uint32_t)nodeA.err.tx_capacity, (uint32_t)nodeA.err.tx_sacrifice, (uint32_t)nodeA.err.tx_expiration, (uint32_t)nodeA.err.rx_frame, (uint32_t)nodeA.err.rx_transfer, (uint32_t)nodeA.err.collision,
       (uint32_t)nodeB.err.oom, (uint32_t)nodeB.err.tx_capacity, (uint32_t)nodeB.err.rx_frame, (uint32_t)nodeB.err.rx_transfer, (uint32_t)nodeB.err.collision);
    pf("SVCSTAT served_a=%u served_b=%u req_dropped=%u\n", srvA.served, srvB.served, gReqDrop);
    pf("NODES a=%u b=%u queue=%u/%u\n", nodeA.node_id, nodeB.node_id, (uint32_t)nodeA.tx.queue_size, (uint32_t)nodeA.tx.queue_capacity);
}

void app_command(char* line) {
    if (!strncmp(line, "ping", 4)) pf("PONG t=%u\n", bsp_millis());
    else if (!strncmp(line, "mode ", 5)) { setMode(line[5] == 'f'); gHbNextMs = bsp_millis() + 1000U; }
    else if (!strncmp(line, "log ", 4)) { gLog = line[4] == '1'; pf("LOG %u\n", (uint32_t)gLog); }
    else if (!strncmp(line, "hb ", 3)) { gHbOn = line[3] == '1'; gHbNextMs = bsp_millis() + 1000U; pf("HBPUB %u\n", gHbOn); }
    else if (!strncmp(line, "mf ", 3)) cmdMf(line + 3);
    else if (!strncmp(line, "svc ", 4)) cmdSvc(line + 4);
    else if (!strncmp(line, "corrupt ", 8)) cmdCorrupt(line + 8);
    else if (!strncmp(line, "oom ", 4)) cmdOom(line + 4);
    else if (!strncmp(line, "stat", 4)) cmdStat();
    else if (!strncmp(line, "reboot", 6)) { pf("REBOOT\n"); DL_SYSCTL_resetDevice(DL_SYSCTL_RESET_SYSRST); }
    else if (!strncmp(line, "help", 4)) pf("CMDS ping mode classic|fd log 0|1 hb 0|1 mf <n> <seed> [dump] svc <n> corrupt <1-3> oom <1-5> stat reboot\n");
    else if (line[0]) pf("ERR unknown command\n");
}

int main(void) {
    bsp_init();
    pf("\nlibcanard v%u.%u on LP-MSPM0G3519, MCAN internal loopback\n", (uint32_t)CANARD_VERSION_MAJOR, (uint32_t)CANARD_VERSION_MINOR);
    if (can_init(1000, 0) != 0) { pf("FAIL can_init\n"); for (;;) {} }
    bool ok = canard_new(&nodeA, &vt, memSet(), 1U, TX_QUEUE, 0x11111111ULL, 0U) && canard_new(&nodeB, &vt, memSet(), 1U, TX_QUEUE, 0x22222222ULL, 0U);
    if (!ok || !canard_set_node_id(&nodeA, NODE_A) || !canard_set_node_id(&nodeB, NODE_B)) { pf("FAIL canard_new\n"); for (;;) {} }
    nodeA.tx.fd = false; nodeB.tx.fd = false;
    srvA.node = &nodeA; srvB.node = &nodeB;
    ok = canard_subscribe_13b(&nodeB, &subHb, SUBJ_HEARTBEAT, 7U, CANARD_DEFAULT_TRANSFER_ID_TIMEOUT_us, &svHb) != NULL
      && canard_subscribe_13b(&nodeB, &subBig, SUBJ_BIG, BIG_LEN, CANARD_DEFAULT_TRANSFER_ID_TIMEOUT_us, &svBig) != NULL
      && canard_subscribe_13b(&nodeB, &subSmall, SUBJ_SMALL, 8U, CANARD_DEFAULT_TRANSFER_ID_TIMEOUT_us, &svSmall) != NULL
      && canard_subscribe_request(&nodeB, &subReqB, SVC_AB, REQ_LEN, CANARD_DEFAULT_TRANSFER_ID_TIMEOUT_us, &svReq) != NULL
      && canard_subscribe_response(&nodeA, &subRespA, SVC_AB, RESP_LEN, &svResp) != NULL
      && canard_subscribe_request(&nodeA, &subReqA, SVC_BA, REQ_LEN, CANARD_DEFAULT_TRANSFER_ID_TIMEOUT_us, &svReq) != NULL
      && canard_subscribe_response(&nodeB, &subRespB, SVC_BA, RESP_LEN, &svResp) != NULL;
    subReqB.user_context = &srvB; subReqA.user_context = &srvA; subRespA.user_context = &cliA; subRespB.user_context = &cliB; /* set after subscribing: the call initialises the whole struct */
    if (!ok) { pf("FAIL subscribe\n"); for (;;) {} }
    gHbNextMs = bsp_millis() + 1000U;
    pf("READY t=%u nodeA=%u nodeB=%u mode=classic\n", bsp_millis(), NODE_A, NODE_B);
    for (;;) { step(); bsp_poll_console(); }
}

void app_assert_fail(int line) {
    pf("ASSERT canard.c line %u\n", (uint32_t)line);
    for (;;) {}
}
