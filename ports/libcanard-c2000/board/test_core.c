/* libcanard v5 checks, one source for the Mac and the LAUNCHXL-F2800137 (see test_core.h).
 * Three nodes share one link: A (node-ID 11), B (22), D (33). Every frame a node sends comes back through the link and is given to the
 * other nodes (a node never gets its own frames, as on a real bus). Time is a counter the checks advance, so the Mac and the board
 * print the same text. Output: one line per check, "ok" or "FAIL", then FRM lines (frames) and a summary line. */
#include <string.h>
#include "canard.h"
#include "test_core.h"

typedef unsigned char u8; /* the library's octet type is unsigned char as well (byte_t); 16 bits wide on the C28x */

unsigned long (*plat_cycles)(void) = 0;
void (*plat_info)(void) = 0;

/* ------------------------------------------------------------------ text output (no printf: both builds print the same bytes) */
static void ps(const char* s) { while (*s) plat_putc(*s++); }
static void pu(unsigned long v) { char b[12]; unsigned n = 0; do { b[n++] = (char)('0' + (unsigned)(v % 10UL)); v /= 10UL; } while (v); while (n) plat_putc(b[--n]); }
static void phx(unsigned long v, unsigned digits) { while (digits) { digits--; plat_putc("0123456789ABCDEF"[(v >> (4U * digits)) & 15UL]); } }
static void pnl(void) { plat_putc('\n'); }
static void pbytes(const u8* d, unsigned n) { for (unsigned i = 0; i < n; i++) phx(d[i] & 0xFFU, 2); }
void test_puts(const char* s) { ps(s); } /* used by the platform files */

/* ------------------------------------------------------------------ test data, independent CRCs */
static void gen(u8* o, unsigned n, uint32_t seed) {
    uint32_t x = seed * 2654435761UL + 1UL;
    for (unsigned i = 0; i < n; i++) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; o[i] = (u8)((x >> 11) & 0xFFU); }
}
static uint32_t crc32(const u8* d, unsigned n) {
    uint32_t c = 0xFFFFFFFFUL;
    for (unsigned i = 0; i < n; i++) { c ^= (uint32_t)(d[i] & 0xFFU); for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320UL & (0UL - (c & 1UL))); }
    return ~c;
}
static unsigned crc16(const u8* d, unsigned n) { /* CRC-16/CCITT-FALSE, bit by bit: the Cyphal transfer CRC, not the library's table */
    unsigned c = 0xFFFFU;
    for (unsigned i = 0; i < n; i++) { c ^= (unsigned)(d[i] & 0xFFU) << 8; for (int k = 0; k < 8; k++) c = ((c & 0x8000U) ? (c << 1) ^ 0x1021U : (c << 1)) & 0xFFFFU; }
    return c;
}

/* ------------------------------------------------------------------ allocator: three pools of fixed blocks, one purpose per memory resource.
 * Upstream's o1heap is not in third-party, so this is the port's own. Block sizes are in chars (16-bit words on the C28x). */
enum { K_TXT, K_TXF, K_RXS, K_RXP, K_N };
static const char* const kName[K_N] = {"tx_transfer", "tx_frame", "rx_session", "rx_payload"};
#ifdef __TI_COMPILER_VERSION__
#define BLK_F 16U
#define BLK_M 96U
#define BLK_L 320U
#else
#define BLK_F 32U
#define BLK_M 256U
#define BLK_L 448U
#endif
#define N_F 64U
#define N_M 28U
#define N_L 4U
typedef union { unsigned long long al; u8 b[BLK_F]; } blkF_t;
typedef union { unsigned long long al; u8 b[BLK_M]; } blkM_t;
typedef union { unsigned long long al; u8 b[BLK_L]; } blkL_t;
static blkF_t poolF[N_F]; static blkM_t poolM[N_M]; static blkL_t poolL[N_L];
static u8 usedF[N_F], usedM[N_M], usedL[N_L];
typedef struct { unsigned inuse, peak, fails, allocs; unsigned limit; } kstat_t;
static kstat_t ks[K_N];
static unsigned gFailMask; /* bit k set: every allocation for purpose k fails */
static unsigned gTooBig;   /* requests larger than the biggest block: must stay 0 */

static void* mem_alloc(const canard_mem_t m, const size_t size) {
    const unsigned k = (unsigned)(uintptr_t)m.context;
    if ((gFailMask & (1U << k)) != 0U || ks[k].inuse >= ks[k].limit) { ks[k].fails++; return NULL; }
    void* p = NULL;
    if (size <= BLK_F) { for (unsigned i = 0; i < N_F; i++) if (!usedF[i]) { usedF[i] = 1; p = &poolF[i]; break; } }
    else if (size <= BLK_M) { for (unsigned i = 0; i < N_M; i++) if (!usedM[i]) { usedM[i] = 1; p = &poolM[i]; break; } }
    else if (size <= BLK_L) { for (unsigned i = 0; i < N_L; i++) if (!usedL[i]) { usedL[i] = 1; p = &poolL[i]; break; } }
    else gTooBig++;
    if (p == NULL) { ks[k].fails++; return NULL; }
    ks[k].allocs++;
    if (++ks[k].inuse > ks[k].peak) ks[k].peak = ks[k].inuse;
    return p;
}
static void mem_free(const canard_mem_t m, const size_t size, void* const ptr) {
    (void)size;
    if (ptr == NULL) return;
    const unsigned k = (unsigned)(uintptr_t)m.context;
    if ((blkF_t*)ptr >= poolF && (blkF_t*)ptr < poolF + N_F) usedF[(blkF_t*)ptr - poolF] = 0;
    else if ((blkM_t*)ptr >= poolM && (blkM_t*)ptr < poolM + N_M) usedM[(blkM_t*)ptr - poolM] = 0;
    else if ((blkL_t*)ptr >= poolL && (blkL_t*)ptr < poolL + N_L) usedL[(blkL_t*)ptr - poolL] = 0;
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
static unsigned transientInuse(void) { return ks[K_TXT].inuse + ks[K_TXF].inuse + ks[K_RXP].inuse; }

/* ------------------------------------------------------------------ nodes, time, link plumbing */
#define NODE_A 11U
#define NODE_B 22U
#define NODE_D 33U
#define QCAP 64U
static canard_t nA, nB, nD;
static canard_t* const nodes[3] = {&nA, &nB, &nD};
static canard_us_t gNow = 1000000;
static canard_us_t vt_now(const canard_t* c) { (void)c; return gNow; }

typedef struct { uint32_t id; unsigned len; u8 d[8]; } fr_t;
#define FLOG_MAX 96U
static fr_t flog[FLOG_MAX];
static unsigned flogn;
static int gOrigin = -1;     /* index of the node whose frame is on the link (it does not get it back) */
static int gDiscard;         /* 1: frames still go through the link, but no node is given them (capture) */
static unsigned gBadTx;      /* frames the library handed over that were not classic CAN */
static unsigned long gIngested;

static int originOf(const canard_t* c) { for (int i = 0; i < 3; i++) if (nodes[i] == c) return i; return -1; }
static void flogAdd(uint32_t id, const u8* d, unsigned n) {
    if (flogn < FLOG_MAX) { flog[flogn].id = id; flog[flogn].len = n; for (unsigned i = 0; i < n; i++) flog[flogn].d[i] = d[i]; flogn++; }
}
static bool vt_tx(canard_t* c, void* uc, canard_us_t deadline, uint_least8_t iface, bool fd, uint32_t id, canard_bytes_t d) {
    (void)uc; (void)deadline; (void)iface;
    u8 buf[8];
    if (fd || d.size > 8U) { gBadTx++; return true; }
    for (size_t i = 0; i < d.size; i++) buf[i] = ((const u8*)d.data)[i];
    if (!link_tx(id, buf, (unsigned)d.size)) return false;
    gOrigin = originOf(c);
    flogAdd(id, buf, (unsigned)d.size);
    return true;
}
static const canard_vtable_t vt = {.now = vt_now, .tx = vt_tx, .filter = NULL};

static void drain(void) {
    uint32_t id; u8 d[8]; unsigned len;
    link_wait();
    while (link_rx(&id, d, &len)) {
        if (gDiscard) continue;
        for (int i = 0; i < 3; i++) {
            if (i == gOrigin) continue;
            u8 copy[8];
            for (unsigned k = 0; k < len; k++) copy[k] = d[k];
            (void)canard_ingest_frame(nodes[i], gNow, 0, id, (canard_bytes_t){len, copy});
            gIngested++;
        }
    }
}
/* every node sends what it has queued, one frame per turn, until all queues are empty */
static void pump(void) {
    for (unsigned guard = 0; guard < 2000U; guard++) {
        int any = 0;
        for (int i = 0; i < 3; i++) {
            if (canard_pending_ifaces(nodes[i]) != 0U) any = 1;
            canard_poll(nodes[i], 1U);
            drain();
        }
        if (!any) break;
    }
    drain();
}
static void send_raw(int origin, uint32_t id, const u8* d, unsigned n) { /* a frame made by hand goes through the same link */
    while (!link_tx(id, d, n)) drain();
    gOrigin = origin;
    flogAdd(id, d, n);
    drain();
}

/* ------------------------------------------------------------------ receive records */
#define LMAX 320U
typedef struct {
    unsigned long cnt; unsigned src, tid, prio, len; u8* d; unsigned dmax;
    unsigned* tids; unsigned tidn; /* transfer-ID log, only for the subscription that has a buffer for it */
    unsigned long srcCnt[2]; uint32_t srcCrc[2];
} rec_t;
enum { R_BIG, R_16, R_REQ, R_RESP, R_ANON, R_TID, R_TID0, R_OOO, R_PRIO, R_WRAP, R_INT, R_OOMS, R_OOMP, R_LIM, R_N };
static rec_t rec[R_N];
static canard_subscription_t sub[R_N];
static u8 bufBig[LMAX], bufSmall[R_N][64];
static unsigned tidLog[48];

static void onMsg(canard_subscription_t* s, canard_us_t ts, canard_prio_t pr, uint_least8_t src, uint_least8_t tid, canard_payload_t pl) {
    (void)ts;
    rec_t* r = (rec_t*)s->user_context;
    r->len = (unsigned)pl.view.size;
    for (unsigned i = 0; i < r->len && i < r->dmax; i++) r->d[i] = ((const u8*)pl.view.data)[i];
    r->src = src; r->tid = tid; r->prio = (unsigned)pr; r->cnt++;
    if (r->tids != NULL && r->tidn < 48U) r->tids[r->tidn++] = tid;
    { unsigned w = (src == NODE_D) ? 1U : 0U; r->srcCnt[w]++; if (r == &rec[R_INT] || r == &rec[R_LIM]) r->srcCrc[w] = crc32(r->d, r->len < r->dmax ? r->len : r->dmax); }
    if (pl.origin.data != NULL) s->owner->mem.rx_payload.vtable->free(s->owner->mem.rx_payload, pl.origin.size, pl.origin.data);
}
static const canard_subscription_vtable_t svMsg = {onMsg};

static void recClear(int i) { rec[i].cnt = 0; rec[i].len = 0; rec[i].tidn = 0; rec[i].srcCnt[0] = rec[i].srcCnt[1] = 0; rec[i].srcCrc[0] = rec[i].srcCrc[1] = 0; }
static canard_bytes_chain_t chain(const void* d, unsigned n) { return (canard_bytes_chain_t){.bytes = {n, d}, .next = NULL}; }
#define DL(ms) (gNow + (canard_us_t)(ms) * 1000)

/* ------------------------------------------------------------------ check bookkeeping */
static unsigned gPass, gFail, gLinkChecks;
static unsigned long gSnap;
static void begin(void) { gSnap = link_rcvd(); }
static void open_chk(const char* name, int ok) {
    int viaLink = link_rcvd() != gSnap;
    if (ok) gPass++; else gFail++;
    if (viaLink) gLinkChecks++;
    ps(ok ? "ok   " : "FAIL "); ps(name); ps(viaLink ? " [link]: " : " [cpu]: ");
}
static void kv(const char* k, unsigned long v) { ps(k); plat_putc('='); pu(v); plat_putc(' '); }
static void kx(const char* k, unsigned long v, unsigned w) { ps(k); ps("=0x"); phx(v, w); plat_putc(' '); }
static void flogReset(void) { flogn = 0; }
static void printFrames(const char* label, unsigned from, unsigned to) {
    for (unsigned i = from; i < to && i < flogn; i++) {
        ps("FRM "); ps(label); plat_putc(' '); pu(i); ps(" id=0x"); phx(flog[i].id, 8); ps(" len="); pu(flog[i].len); ps(" data="); pbytes(flog[i].d, flog[i].len); pnl();
    }
}

/* the frames of one transfer, checked against the Cyphal/CAN rules written out independently of the library */
static int verifyFrames(const u8* pl, unsigned n, unsigned tid, uint32_t expectId, unsigned* nfrOut, unsigned* crcOut) {
    int multi = n > 7U;
    unsigned total = multi ? n + 2U : n;
    unsigned nfr = multi ? (total + 6U) / 7U : 1U;
    unsigned crc = multi ? crc16(pl, n) : 0U;
    int ok = (flogn == nfr);
    *nfrOut = flogn; *crcOut = crc;
    for (unsigned i = 0; ok && i < nfr; i++) {
        unsigned chunk = (i + 1U < nfr) ? 7U : total - 7U * i;
        const fr_t* f = &flog[i];
        unsigned tail = (i == 0U ? 0x80U : 0U) | (i + 1U == nfr ? 0x40U : 0U) | ((i % 2U) == 0U ? 0x20U : 0U) | (tid & 31U);
        if (f->id != expectId || f->len != chunk + 1U || f->d[chunk] != tail) { ok = 0; break; }
        for (unsigned k = 0; k < chunk; k++) {
            unsigned pos = 7U * i + k;
            unsigned want = pos < n ? (unsigned)pl[pos] : (pos == n ? (crc >> 8) : (crc & 0xFFU));
            if (f->d[k] != want) { ok = 0; break; }
        }
    }
    return ok;
}

static unsigned tailOf(unsigned i) { return (i < flogn && flog[i].len > 0U) ? flog[i].d[flog[i].len - 1U] : 0U; }
static unsigned gTidBig;
static int publishBig(const u8* d, unsigned n, unsigned tid) {
    return canard_publish_13b(&nA, DL(5000), 1U, canard_prio_nominal, 1001U, (uint_least8_t)(tid & 31U), chain(d, n), NULL);
}

/* ------------------------------------------------------------------ the checks */
static void mkname(char* out, const char* prefix, unsigned n) {
    char r[6]; unsigned m = 0, k = 0;
    do { r[m++] = (char)('0' + n % 10U); n /= 10U; } while (n);
    while (*prefix) out[k++] = *prefix++;
    while (m) out[k++] = r[--m];
    out[k] = 0;
}
static void checkSizes(void) {
    static const unsigned sizes[5] = {1U, 7U, 8U, 63U, 300U};
    u8 pl[300];
    for (unsigned s = 0; s < 5U; s++) {
        unsigned n = sizes[s], tid = gTidBig++ & 31U, nfr, crc;
        char nm[24];
        gen(pl, n, 100U + n);
        flogReset();
        rec[R_BIG].cnt = 0;
        begin();
        int pubok = publishBig(pl, n, tid);
        pump();
        uint32_t eid = ((uint32_t)canard_prio_nominal << 26) | (3UL << 21) | (1001UL << 8) | NODE_A;
        int fok = pubok && verifyFrames(pl, n, tid, eid, &nfr, &crc);
        mkname(nm, "frames_", n);
        open_chk(nm, fok);
        kv("octets", n); kv("frames", flogn); kx("id", flogn ? flog[0].id : 0UL, 8); kv("tid", tid);
        kx("tail_first", tailOf(0), 2); kx("tail_last", tailOf(flogn - 1U), 2);
        if (n > 7U) kx("crc16", crc, 4); else ps("crc16=none");
        pnl();
        if (n <= 63U) printFrames(nm + 7, 0, flogn); else { printFrames(nm + 7, 0, 2); printFrames(nm + 7, flogn - 2U, flogn); }
        mkname(nm, "payload_", n);
        int pok = rec[R_BIG].cnt == 1U && rec[R_BIG].len == n && rec[R_BIG].src == NODE_A && rec[R_BIG].tid == tid && rec[R_BIG].prio == 4U && memcmp(rec[R_BIG].d, pl, n) == 0;
        open_chk(nm, pok);
        kv("octets", rec[R_BIG].len); kv("src", rec[R_BIG].src); kv("tid", rec[R_BIG].tid); kv("prio", rec[R_BIG].prio); kx("crc32", crc32(rec[R_BIG].d, rec[R_BIG].len), 8); pnl();
        /* the same transfer's frames and crc as one more check for the long message: the CRC straddles the last two frames */
        if (n == 300U) {
            u8 fb[44U * 8U]; unsigned m = 0;
            for (unsigned i = 0; i < flogn; i++) for (unsigned k = 0; k < flog[i].len; k++) fb[m++] = flog[i].d[k];
            open_chk("frames_300_stream", flogn == 44U && m == 346U);
            kv("frames", flogn); kv("stream_octets", m); kx("stream_crc32", crc32(fb, m), 8); pnl();
        }
    }
}

static void checkMsg16(void) {
    u8 pl[10]; unsigned nfr, crc = 0;
    gen(pl, 10, 16U);
    flogReset(); rec[R_16].cnt = 0; begin();
    int ok1 = canard_publish_16b(&nA, DL(5000), 1U, canard_prio_high, 40000U, 9U, chain(pl, 10), NULL);
    pump();
    uint32_t eid = ((uint32_t)canard_prio_high << 26) | (40000UL << 8) | (1UL << 7) | NODE_A;
    open_chk("msg16_frames", ok1 && verifyFrames(pl, 10, 9, eid, &nfr, &crc));
    kv("octets", 10); kv("frames", flogn); kx("id", flogn ? flog[0].id : 0UL, 8); kx("crc16", crc, 4); pnl();
    printFrames("msg16", 0, flogn);
    open_chk("msg16_payload", rec[R_16].cnt == 1U && rec[R_16].len == 10U && rec[R_16].src == NODE_A && rec[R_16].tid == 9U && rec[R_16].prio == 3U && memcmp(rec[R_16].d, pl, 10) == 0);
    kv("octets", rec[R_16].len); kv("src", rec[R_16].src); kv("tid", rec[R_16].tid); kv("prio", rec[R_16].prio); kx("crc32", crc32(rec[R_16].d, rec[R_16].len), 8); pnl();
}

static void checkService(void) {
    u8 rq[20], rs[30]; unsigned nfr, crc = 0;
    gen(rq, 20, 201U); gen(rs, 30, 202U);
    flogReset(); rec[R_REQ].cnt = 0; rec[R_RESP].cnt = 0; begin();
    int ok1 = canard_request(&nA, DL(5000), canard_prio_nominal, 100U, NODE_B, 7U, chain(rq, 20), NULL);
    pump();
    uint32_t eid = ((uint32_t)canard_prio_nominal << 26) | (1UL << 25) | (1UL << 24) | (100UL << 14) | ((uint32_t)NODE_B << 7) | NODE_A;
    open_chk("service_request_frames", ok1 && verifyFrames(rq, 20, 7, eid, &nfr, &crc));
    kv("octets", 20); kv("frames", flogn); kx("id", flogn ? flog[0].id : 0UL, 8); kx("crc16", crc, 4); pnl();
    printFrames("request", 0, flogn);
    open_chk("service_request_payload", rec[R_REQ].cnt == 1U && rec[R_REQ].len == 20U && rec[R_REQ].src == NODE_A && rec[R_REQ].tid == 7U && memcmp(rec[R_REQ].d, rq, 20) == 0);
    kv("octets", rec[R_REQ].len); kv("src", rec[R_REQ].src); kv("tid", rec[R_REQ].tid); kx("crc32", crc32(rec[R_REQ].d, rec[R_REQ].len), 8); pnl();
    flogReset(); begin();
    int ok2 = canard_respond(&nB, DL(5000), canard_prio_nominal, 100U, (uint_least8_t)rec[R_REQ].src, (uint_least8_t)rec[R_REQ].tid, chain(rs, 30), NULL);
    pump();
    eid = ((uint32_t)canard_prio_nominal << 26) | (1UL << 25) | (100UL << 14) | ((uint32_t)NODE_A << 7) | NODE_B;
    open_chk("service_response_frames", ok2 && verifyFrames(rs, 30, 7, eid, &nfr, &crc));
    kv("octets", 30); kv("frames", flogn); kx("id", flogn ? flog[0].id : 0UL, 8); kx("crc16", crc, 4); pnl();
    printFrames("response", 0, flogn);
    open_chk("service_response_payload", rec[R_RESP].cnt == 1U && rec[R_RESP].len == 30U && rec[R_RESP].src == NODE_B && rec[R_RESP].tid == 7U && memcmp(rec[R_RESP].d, rs, 30) == 0);
    kv("octets", rec[R_RESP].len); kv("src", rec[R_RESP].src); kv("tid", rec[R_RESP].tid); kx("crc32", crc32(rec[R_RESP].d, rec[R_RESP].len), 8); pnl();
}

static void checkAnonymous(void) {
    /* the library cannot send anonymous messages (canard.h line 71); frames made by hand go through the link and node B receives them */
    u8 f[8];
    uint32_t id = ((uint32_t)canard_prio_nominal << 26) | (1UL << 24) | (3UL << 21) | (1003UL << 8) | 0x35UL;
    f[0] = 0xDE; f[1] = 0xAD; f[2] = 0xBE; f[3] = 0xEF; f[4] = 0xE0U | 3U;
    flogReset(); rec[R_ANON].cnt = 0; begin();
    unsigned long rf0 = nB.err.rx_frame;
    send_raw(-1, id, f, 5);
    open_chk("anonymous_single_frame", rec[R_ANON].cnt == 1U && rec[R_ANON].src == CANARD_NODE_ID_ANONYMOUS && rec[R_ANON].len == 4U && rec[R_ANON].d[0] == 0xDEU && rec[R_ANON].d[3] == 0xEFU && rec[R_ANON].tid == 3U);
    kv("delivered", rec[R_ANON].cnt); kv("src", rec[R_ANON].src); kv("octets", rec[R_ANON].len); kv("tid", rec[R_ANON].tid); kx("id", id, 8); pnl();
    printFrames("anon", 0, flogn);
    /* an anonymous frame that starts a multi-frame transfer is not valid */
    f[4] = 0xA0U | 4U; /* SOT, not EOT */
    flogReset(); begin();
    send_raw(-1, id, f, 5);
    open_chk("anonymous_multiframe_refused", rec[R_ANON].cnt == 1U && (unsigned long)nB.err.rx_frame == rf0 + 1UL);
    kv("delivered", rec[R_ANON].cnt); kv("d_rx_frame", (unsigned long)(nB.err.rx_frame - rf0)); pnl();
}

static void checkFilter(void) {
    u8 pl[4] = {1, 2, 3, 4}; unsigned long c0, rf0;
    /* a subject nobody subscribed to */
    begin(); c0 = rec[R_BIG].cnt; rf0 = nB.err.rx_frame;
    int ok = canard_publish_13b(&nA, DL(5000), 1U, canard_prio_nominal, 1002U, 0U, chain(pl, 4), NULL);
    pump();
    open_chk("filter_unsubscribed_subject", ok && rec[R_BIG].cnt == c0);
    kv("publish", ok); kv("delivered", rec[R_BIG].cnt - c0); kv("d_rx_frame", (unsigned long)(nB.err.rx_frame - rf0)); pnl();
    /* a request for a service B does not serve, and a request for another node */
    begin(); c0 = rec[R_REQ].cnt;
    int ok1 = canard_request(&nA, DL(5000), canard_prio_nominal, 101U, NODE_B, 1U, chain(pl, 4), NULL);
    int ok2 = canard_request(&nA, DL(5000), canard_prio_nominal, 100U, NODE_D, 2U, chain(pl, 4), NULL);
    pump();
    open_chk("filter_service_and_destination", ok1 && ok2 && rec[R_REQ].cnt == c0);
    kv("publish", ok1 + ok2); kv("delivered", rec[R_REQ].cnt - c0); pnl();
    /* a message on subject 100 is not a request for service 100 */
    begin(); c0 = rec[R_REQ].cnt;
    ok = canard_publish_13b(&nA, DL(5000), 1U, canard_prio_nominal, 100U, 0U, chain(pl, 4), NULL);
    pump();
    open_chk("filter_message_is_not_service", ok && rec[R_REQ].cnt == c0);
    kv("delivered", rec[R_REQ].cnt - c0); pnl();
    /* unsubscribe, publish, subscribe again, publish */
    begin(); c0 = rec[R_BIG].cnt;
    canard_unsubscribe(&nB, &sub[R_BIG]);
    ok = publishBig(pl, 4, gTidBig++);
    pump();
    unsigned long c1 = rec[R_BIG].cnt;
    canard_subscription_t* sp = canard_subscribe_13b(&nB, &sub[R_BIG], 1001U, 300U, CANARD_DEFAULT_TRANSFER_ID_TIMEOUT_us, &svMsg);
    sub[R_BIG].user_context = &rec[R_BIG];
    ok = ok && sp != NULL && publishBig(pl, 4, gTidBig++);
    pump();
    open_chk("filter_unsubscribe_resubscribe", ok && c1 == c0 && rec[R_BIG].cnt == c0 + 1U);
    kv("delivered_unsubscribed", c1 - c0); kv("delivered_resubscribed", rec[R_BIG].cnt - c1); pnl();
}

static void checkTidTimeout(void) {
    u8 pl[3] = {9, 8, 7}; unsigned long c0;
    /* subject 1010: transfer-ID timeout 1 s */
    begin(); c0 = rec[R_TID].cnt;
    int ok = canard_publish_13b(&nA, DL(5000), 1U, canard_prio_nominal, 1010U, 5U, chain(pl, 3), NULL);
    pump();
    open_chk("tid_first_transfer_accepted", ok && rec[R_TID].cnt == c0 + 1U && rec[R_TID].tid == 5U);
    kv("delivered", rec[R_TID].cnt - c0); kv("tid", rec[R_TID].tid); pnl();
    gNow += 100000; c0 = rec[R_TID].cnt; begin();
    ok = canard_publish_13b(&nA, DL(5000), 1U, canard_prio_nominal, 1010U, 5U, chain(pl, 3), NULL);
    pump();
    open_chk("tid_repeat_within_timeout_rejected", ok && rec[R_TID].cnt == c0);
    kv("delivered", rec[R_TID].cnt - c0); kv("after_ms", 100); pnl();
    gNow += 1500000; c0 = rec[R_TID].cnt; begin();
    ok = canard_publish_13b(&nA, DL(5000), 1U, canard_prio_nominal, 1010U, 5U, chain(pl, 3), NULL);
    pump();
    open_chk("tid_repeat_after_timeout_accepted", ok && rec[R_TID].cnt == c0 + 1U);
    kv("delivered", rec[R_TID].cnt - c0); kv("after_ms", 1500); pnl();
    /* subject 1011: timeout 0, repeats are accepted */
    c0 = rec[R_TID0].cnt; begin();
    ok = canard_publish_13b(&nA, DL(5000), 1U, canard_prio_nominal, 1011U, 3U, chain(pl, 3), NULL);
    pump();
    gNow += 1000; /* the repeat is judged stale only if the clock has moved */
    ok = ok && canard_publish_13b(&nA, DL(5000), 1U, canard_prio_nominal, 1011U, 3U, chain(pl, 3), NULL);
    pump();
    open_chk("tid_timeout_zero_accepts_repeat", ok && rec[R_TID0].cnt == c0 + 2U);
    kv("delivered", rec[R_TID0].cnt - c0); kv("clock_step_us", 1000); pnl();
}

/* publish a 15-octet transfer on subject 1004 with the link capturing but not delivering; copy its three frames */
static fr_t cap[3];
static int captureOoo(unsigned tid, u8* pl) {
    gen(pl, 15, 400U + tid);
    flogReset(); gDiscard = 1;
    int ok = canard_publish_13b(&nA, DL(5000), 1U, canard_prio_nominal, 1004U, (uint_least8_t)tid, chain(pl, 15), NULL);
    pump();
    gDiscard = 0;
    for (unsigned i = 0; i < 3U && i < flogn; i++) cap[i] = flog[i];
    return ok && flogn == 3U;
}
static void replay(const unsigned* order, unsigned n, int corrupt1) {
    for (unsigned i = 0; i < n; i++) {
        fr_t f = cap[order[i]];
        if (corrupt1 && order[i] == 1U) f.d[2] ^= 0x10U;
        send_raw(0, f.id, f.d, f.len);
    }
}
static void checkOutOfOrder(void) {
    u8 pl[15]; unsigned long c0, t0, f0;
    static const unsigned oOrder[3] = {0, 2, 1}, oGood[3] = {0, 1, 2}, oDupF[4] = {0, 1, 1, 2}, oDupS[4] = {0, 0, 1, 2}, oNoStart[2] = {1, 2};
    int ok = captureOoo(8, pl);
    c0 = rec[R_OOO].cnt; t0 = nB.err.rx_transfer; f0 = nB.err.rx_frame; begin();
    replay(oOrder, 3, 0);
    open_chk("frames_out_of_order_rejected", ok && rec[R_OOO].cnt == c0);
    kv("delivered", rec[R_OOO].cnt - c0); kv("d_rx_transfer", (unsigned long)(nB.err.rx_transfer - t0)); kv("d_rx_frame", (unsigned long)(nB.err.rx_frame - f0)); pnl();
    ok = captureOoo(9, pl);
    c0 = rec[R_OOO].cnt; begin();
    replay(oGood, 3, 0);
    open_chk("frames_in_order_after_error_accepted", ok && rec[R_OOO].cnt == c0 + 1U && rec[R_OOO].tid == 9U && memcmp(rec[R_OOO].d, pl, 15) == 0);
    kv("delivered", rec[R_OOO].cnt - c0); kv("tid", rec[R_OOO].tid); kx("crc32", crc32(rec[R_OOO].d, rec[R_OOO].len), 8); pnl();
    ok = captureOoo(10, pl);
    c0 = rec[R_OOO].cnt; f0 = nB.err.rx_frame; begin();
    replay(oDupF, 4, 0);
    open_chk("duplicate_middle_frame_ignored", ok && rec[R_OOO].cnt == c0 + 1U && memcmp(rec[R_OOO].d, pl, 15) == 0);
    kv("delivered", rec[R_OOO].cnt - c0); kv("d_rx_frame", (unsigned long)(nB.err.rx_frame - f0)); kx("crc32", crc32(rec[R_OOO].d, rec[R_OOO].len), 8); pnl();
    ok = captureOoo(11, pl);
    c0 = rec[R_OOO].cnt; begin();
    replay(oDupS, 4, 0);
    open_chk("duplicate_start_frame_ignored", ok && rec[R_OOO].cnt == c0 + 1U && memcmp(rec[R_OOO].d, pl, 15) == 0);
    kv("delivered", rec[R_OOO].cnt - c0); kx("crc32", crc32(rec[R_OOO].d, rec[R_OOO].len), 8); pnl();
    ok = captureOoo(12, pl);
    c0 = rec[R_OOO].cnt; t0 = nB.err.rx_transfer; begin();
    replay(oGood, 3, 1);
    open_chk("transfer_crc_error_rejected", ok && rec[R_OOO].cnt == c0 && nB.err.rx_transfer == t0 + 1UL);
    kv("delivered", rec[R_OOO].cnt - c0); kv("d_rx_transfer", (unsigned long)(nB.err.rx_transfer - t0)); pnl();
    ok = captureOoo(13, pl);
    c0 = rec[R_OOO].cnt; begin();
    replay(oNoStart, 2, 0);
    open_chk("frames_without_start_ignored", ok && rec[R_OOO].cnt == c0);
    kv("delivered", rec[R_OOO].cnt - c0); pnl();
    ok = captureOoo(14, pl);
    c0 = rec[R_OOO].cnt; begin();
    replay(oGood, 3, 0);
    open_chk("clean_transfer_after_errors_accepted", ok && rec[R_OOO].cnt == c0 + 1U && memcmp(rec[R_OOO].d, pl, 15) == 0);
    kv("delivered", rec[R_OOO].cnt - c0); kv("tid", rec[R_OOO].tid); pnl();
}

static void checkPriority(void) {
    static const unsigned prio[6] = {6, 3, 4, 0, 4, 2};
    static const unsigned want[6] = {3, 5, 1, 2, 4, 0}; /* index into prio[], in the order they must leave */
    u8 m = 0; int ok = 1; unsigned order[6];
    flogReset(); gDiscard = 1; begin();
    for (unsigned i = 0; i < 6U; i++) { m = (u8)i; ok = ok && canard_publish_13b(&nA, DL(5000), 1U, (canard_prio_t)prio[i], 1020U, (uint_least8_t)i, chain(&m, 1), NULL); }
    pump();
    gDiscard = 0;
    ok = ok && flogn == 6U;
    for (unsigned i = 0; i < flogn && i < 6U; i++) { order[i] = flog[i].d[0]; if (order[i] != want[i]) ok = 0; if (((flog[i].id >> 26) & 7U) != prio[order[i] < 6U ? order[i] : 0U]) ok = 0; }
    open_chk("queue_priority_order", ok);
    ps("published=6 priorities=6,3,4,0,4,2 sent_order="); for (unsigned i = 0; i < flogn && i < 6U; i++) { pu(order[i]); if (i + 1U < flogn) plat_putc(','); } pnl();
    printFrames("prio", 0, flogn);
}

static void checkInterleave(void) {
    u8 pa[63], pd[63];
    gen(pa, 63, 701U); gen(pd, 63, 702U);
    recClear(R_INT); begin();
    int ok = canard_publish_13b(&nA, DL(5000), 1U, canard_prio_nominal, 1040U, 2U, chain(pa, 63), NULL)
          && canard_publish_13b(&nD, DL(5000), 1U, canard_prio_nominal, 1040U, 2U, chain(pd, 63), NULL);
    flogReset(); pump();
    int alt = 1; for (unsigned i = 0; i + 1U < flogn && i < 20U; i++) if ((flog[i].id & 0x7FU) == (flog[i + 1U].id & 0x7FU)) alt = 0;
    open_chk("two_publishers_interleaved", ok && alt && rec[R_INT].srcCnt[0] == 1U && rec[R_INT].srcCnt[1] == 1U && rec[R_INT].srcCrc[0] == crc32(pa, 63) && rec[R_INT].srcCrc[1] == crc32(pd, 63));
    kv("frames", flogn); kv("alternating", (unsigned long)alt); kv("delivered_a", rec[R_INT].srcCnt[0]); kv("delivered_d", rec[R_INT].srcCnt[1]); kx("crc32_a", rec[R_INT].srcCrc[0], 8); kx("crc32_d", rec[R_INT].srcCrc[1], 8); pnl();
}

static void checkWrap(void) {
    u8 pl[12]; int ok = 1;
    recClear(R_WRAP); begin();
    for (unsigned i = 0; i < 40U; i++) { gen(pl, 12, 800U + i); ok = ok && canard_publish_13b(&nA, DL(5000), 1U, canard_prio_nominal, 1030U, (uint_least8_t)(i & 31U), chain(pl, 12), NULL); pump(); }
    for (unsigned i = 0; i < 40U; i++) if (i >= rec[R_WRAP].tidn || rec[R_WRAP].tids[i] != (i & 31U)) ok = 0;
    open_chk("transfer_id_wraps_at_32", ok && rec[R_WRAP].cnt == 40U);
    kv("delivered", rec[R_WRAP].cnt); kv("tid_0", rec[R_WRAP].tids[0]); kv("tid_31", rec[R_WRAP].tids[31]); kv("tid_32", rec[R_WRAP].tids[32]); kv("tid_39", rec[R_WRAP].tids[39]); pnl();
}

static void checkOom(void) {
    u8 pl[63]; unsigned long o0, c0; unsigned base;
    gen(pl, 63, 900U);
    base = transientInuse();
    /* tx_frame allocation fails */
    begin(); o0 = nA.err.oom; gFailMask = 1U << K_TXF;
    int ok = canard_publish_13b(&nA, DL(5000), 1U, canard_prio_nominal, 1050U, 0U, chain(pl, 63), NULL);
    gFailMask = 0; pump();
    open_chk("oom_tx_frame_publish_refused", !ok && nA.err.oom == o0 + 1UL && transientInuse() == base);
    kv("publish", ok); kv("d_oom", (unsigned long)(nA.err.oom - o0)); kv("blocks_before", base); kv("blocks_after", transientInuse()); pnl();
    /* tx_transfer allocation fails */
    begin(); o0 = nA.err.oom; gFailMask = 1U << K_TXT;
    ok = canard_publish_13b(&nA, DL(5000), 1U, canard_prio_nominal, 1050U, 0U, chain(pl, 63), NULL);
    gFailMask = 0; pump();
    open_chk("oom_tx_transfer_publish_refused", !ok && nA.err.oom == o0 + 1UL && transientInuse() == base);
    kv("publish", ok); kv("d_oom", (unsigned long)(nA.err.oom - o0)); kv("blocks_after", transientInuse()); pnl();
    /* rx_session allocation fails for a new publisher (node D), then works */
    u8 one = 5; begin(); o0 = nB.err.oom; c0 = rec[R_OOMS].cnt; gFailMask = 1U << K_RXS;
    ok = canard_publish_13b(&nD, DL(5000), 1U, canard_prio_nominal, 1050U, 1U, chain(&one, 1), NULL);
    pump(); gFailMask = 0;
    unsigned long lost = rec[R_OOMS].cnt - c0;
    ok = ok && canard_publish_13b(&nD, DL(5000), 1U, canard_prio_nominal, 1050U, 2U, chain(&one, 1), NULL);
    pump();
    open_chk("oom_rx_session_transfer_lost_then_recovers", ok && lost == 0U && nB.err.oom == o0 + 1UL && rec[R_OOMS].cnt == c0 + 1U);
    kv("delivered_while_failing", lost); kv("d_oom", (unsigned long)(nB.err.oom - o0)); kv("delivered_after", rec[R_OOMS].cnt - c0); pnl();
    /* rx_payload allocation fails for a multi-frame transfer, then works */
    begin(); o0 = nB.err.oom; c0 = rec[R_OOMP].cnt; gFailMask = 1U << K_RXP;
    ok = canard_publish_13b(&nA, DL(5000), 1U, canard_prio_nominal, 1051U, 0U, chain(pl, 63), NULL);
    pump(); gFailMask = 0;
    lost = rec[R_OOMP].cnt - c0;
    unsigned long oomWhile = nB.err.oom - o0;
    ok = ok && canard_publish_13b(&nA, DL(5000), 1U, canard_prio_nominal, 1051U, 1U, chain(pl, 63), NULL);
    pump();
    open_chk("oom_rx_payload_transfer_lost_then_recovers", ok && lost == 0U && oomWhile >= 1UL && rec[R_OOMP].cnt == c0 + 1U && memcmp(rec[R_OOMP].d, pl, 63) == 0 && transientInuse() == base);
    kv("delivered_while_failing", lost); kv("d_oom", oomWhile); kv("delivered_after", rec[R_OOMP].cnt - c0); kv("blocks_after", transientInuse()); pnl();
    /* a pool that holds one receive buffer: two publishers send 63 octets at once, one transfer is lost */
    u8 pd[63]; gen(pd, 63, 901U);
    recClear(R_LIM); begin(); o0 = nB.err.oom; ks[K_RXP].limit = ks[K_RXP].inuse + 1U;
    ok = canard_publish_13b(&nA, DL(5000), 1U, canard_prio_nominal, 1052U, 0U, chain(pl, 63), NULL)
      && canard_publish_13b(&nD, DL(5000), 1U, canard_prio_nominal, 1052U, 0U, chain(pd, 63), NULL);
    pump(); ks[K_RXP].limit = 0xFFFFU;
    open_chk("oom_pool_exhausted_one_transfer_lost", ok && rec[R_LIM].cnt == 1U && nB.err.oom >= o0 + 1UL && transientInuse() == base);
    kv("delivered", rec[R_LIM].cnt); kv("from_a", rec[R_LIM].srcCnt[0]); kv("from_d", rec[R_LIM].srcCnt[1]); kv("d_oom", (unsigned long)(nB.err.oom - o0)); kv("blocks_after", transientInuse()); pnl();
}

static void checkQueue(void) {
    u8 pl[300]; gen(pl, 300, 950U);
    unsigned long s0 = nA.err.tx_sacrifice, c0 = nA.err.tx_capacity;
    flogReset(); gDiscard = 1; begin();
    int ok1 = canard_publish_13b(&nA, DL(5000), 1U, canard_prio_nominal, 1060U, 0U, chain(pl, 300), NULL);
    int ok2 = canard_publish_13b(&nA, DL(5000), 1U, canard_prio_nominal, 1060U, 1U, chain(pl, 300), NULL);
    unsigned qs = (unsigned)nA.tx.queue_size;
    pump(); gDiscard = 0;
    open_chk("tx_queue_full_oldest_transfer_dropped", ok1 && ok2 && nA.err.tx_sacrifice == s0 + 1UL && flogn == 44U && (flog[0].d[flog[0].len - 1U] & 31U) == 1U);
    kv("capacity_frames", QCAP); kv("queued_after_two_publishes", qs); kv("d_tx_sacrifice", (unsigned long)(nA.err.tx_sacrifice - s0)); kv("frames_sent", flogn); kv("tid_of_sent", flog[0].d[flog[0].len - 1U] & 31U); pnl();
    u8 big[500]; gen(big, 500, 951U);
    begin();
    int ok3 = canard_publish_13b(&nA, DL(5000), 1U, canard_prio_nominal, 1060U, 2U, chain(big, 500), NULL);
    pump();
    open_chk("tx_transfer_larger_than_queue_refused", !ok3 && nA.err.tx_capacity == c0 + 1UL);
    kv("octets", 500); kv("publish", ok3); kv("d_tx_capacity", (unsigned long)(nA.err.tx_capacity - c0)); pnl();
}

static void checkNodeId(void) {
    begin();
    int r128 = canard_set_node_id(&nA, 128U), r11 = canard_set_node_id(&nA, NODE_A);
    open_chk("node_id_range", !r128 && r11 && nA.node_id == NODE_A);
    kv("set_128", r128); kv("set_11", r11); kv("node_id", nA.node_id); pnl();
}

static void timing(void) {
    u8 pl[300]; unsigned long n = 0, sum = 0, mn = 0xFFFFFFFFUL, mx = 0; int bad = 0;
    if (plat_cycles == 0) return;
    gen(pl, 300, 123U);
    for (unsigned i = 0; i < 100U; i++) {
        unsigned long c0 = rec[R_BIG].cnt, t0, t1;
        t0 = plat_cycles();
        int ok = publishBig(pl, 300, gTidBig++);
        pump();
        t1 = plat_cycles();
        if (!ok || rec[R_BIG].cnt != c0 + 1U || memcmp(rec[R_BIG].d, pl, 300) != 0) { bad++; continue; }
        t1 -= t0; n++; sum += t1; if (t1 < mn) mn = t1; if (t1 > mx) mx = t1;
    }
    ps("TIME transfer_300_octets runs="); pu(n); ps(" bad="); pu((unsigned long)bad); ps(" mean_cycles="); pu(n ? sum / n : 0UL); ps(" min_cycles="); pu(mn); ps(" max_cycles="); pu(mx);
    ps(" frames_each=44"); pnl();
}

static void setup(void) {
    for (int i = 0; i < 3; i++) {
        canard_t* c = nodes[i];
        (void)canard_new(c, &vt, memSet(), 1U, QCAP, 0x1000UL + (unsigned long)i, 0U);
        c->tx.fd = false;
    }
    (void)canard_set_node_id(&nA, NODE_A); (void)canard_set_node_id(&nB, NODE_B); (void)canard_set_node_id(&nD, NODE_D);
    for (unsigned k = 0; k < K_N; k++) ks[k].limit = 0xFFFFU;
    const canard_us_t T = CANARD_DEFAULT_TRANSFER_ID_TIMEOUT_us;
    (void)canard_subscribe_13b(&nB, &sub[R_BIG], 1001U, 300U, T, &svMsg);
    (void)canard_subscribe_16b(&nB, &sub[R_16], 40000U, 64U, T, &svMsg);
    (void)canard_subscribe_request(&nB, &sub[R_REQ], 100U, 64U, T, &svMsg);
    (void)canard_subscribe_response(&nA, &sub[R_RESP], 100U, 64U, &svMsg);
    (void)canard_subscribe_13b(&nB, &sub[R_ANON], 1003U, 8U, T, &svMsg);
    (void)canard_subscribe_13b(&nB, &sub[R_TID], 1010U, 8U, 1000000, &svMsg);
    (void)canard_subscribe_13b(&nB, &sub[R_TID0], 1011U, 8U, 0, &svMsg);
    (void)canard_subscribe_13b(&nB, &sub[R_OOO], 1004U, 64U, T, &svMsg);
    (void)canard_subscribe_13b(&nB, &sub[R_PRIO], 1020U, 8U, T, &svMsg);
    (void)canard_subscribe_13b(&nB, &sub[R_WRAP], 1030U, 16U, T, &svMsg);
    (void)canard_subscribe_13b(&nB, &sub[R_INT], 1040U, 64U, T, &svMsg);
    (void)canard_subscribe_13b(&nB, &sub[R_OOMS], 1050U, 8U, T, &svMsg);
    (void)canard_subscribe_13b(&nB, &sub[R_OOMP], 1051U, 64U, T, &svMsg);
    (void)canard_subscribe_13b(&nB, &sub[R_LIM], 1052U, 64U, T, &svMsg);
    for (int i = 0; i < R_N; i++) {
        rec[i].d = (i == R_BIG) ? bufBig : bufSmall[i]; rec[i].dmax = (i == R_BIG) ? LMAX : 64U; rec[i].tids = (i == R_WRAP) ? tidLog : NULL;
        sub[i].user_context = &rec[i]; /* after subscribing: the call initialises the whole struct */
    }
}

int test_main(void) {
    static const char* const unused = "";
    (void)unused; (void)kName;
    ps("libcanard v"); pu(CANARD_VERSION_MAJOR); plat_putc('.'); pu(CANARD_VERSION_MINOR); ps(", classic CAN, 1 interface, queue "); pu(QCAP); ps(" frames"); pnl();
    if (plat_info) plat_info();
    setup();
    ps("--- messages, 1 to 300 octets"); pnl(); checkSizes();
    ps("--- 16-bit subject"); pnl(); checkMsg16();
    ps("--- service request and response"); pnl(); checkService();
    ps("--- anonymous"); pnl(); checkAnonymous();
    ps("--- subscription filtering"); pnl(); checkFilter();
    ps("--- transfer-ID timeout"); pnl(); checkTidTimeout();
    ps("--- bad frames"); pnl(); checkOutOfOrder();
    ps("--- queue and priority"); pnl(); checkPriority(); checkQueue();
    ps("--- several publishers, transfer-ID wrap"); pnl(); checkInterleave(); checkWrap();
    ps("--- out of memory"); pnl(); checkOom();
    ps("--- node-ID"); pnl(); checkNodeId();
    /* nothing may be left allocated except what the subscriptions hold; then destroy the nodes and everything must be back */
    unsigned long framesChecks = link_sent();
    timing();
    begin(); pump();
    unsigned tb = transientInuse(), sessions = ks[K_RXS].inuse;
    for (int i = 0; i < R_N; i++) canard_unsubscribe(sub[i].owner, &sub[i]);
    for (int i = 0; i < 3; i++) canard_destroy(nodes[i]);
    open_chk("no_blocks_left_after_destroy", tb == 0U && ks[K_TXT].inuse == 0U && ks[K_TXF].inuse == 0U && ks[K_RXS].inuse == 0U && ks[K_RXP].inuse == 0U && gTooBig == 0U && gBadTx == 0U);
    kv("transient_blocks_before_destroy", tb); kv("sessions_before_destroy", sessions); kv("tx_transfer", ks[K_TXT].inuse); kv("tx_frame", ks[K_TXF].inuse); kv("rx_session", ks[K_RXS].inuse); kv("rx_payload", ks[K_RXP].inuse); kv("oversize_requests", gTooBig); kv("non_classic_frames", gBadTx); pnl();
    begin();
    open_chk("no_frame_lost_in_the_link", link_lost() == 0UL && link_sent() == link_rcvd());
    kv("lost", link_lost()); pnl();
    ps("LINKSUM checks_with_frames_through_link="); pu(gLinkChecks); ps(" of "); pu(gPass + gFail); ps(" frames="); pu(framesChecks); pnl();
    ps("PEAK tx_transfer="); pu(ks[K_TXT].peak); ps(" tx_frame="); pu(ks[K_TXF].peak); ps(" rx_session="); pu(ks[K_RXS].peak); ps(" rx_payload="); pu(ks[K_RXP].peak); pnl();
    if (gFail == 0U) { ps("CANARD CHECK: PASS ("); pu(gPass); ps(" checks passed, 0 failed)"); }
    else { ps("CANARD CHECK: FAIL ("); pu(gPass); ps(" checks passed, "); pu(gFail); ps(" failed)"); }
    pnl();
    return (int)gFail;
}
