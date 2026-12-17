/* libcanard v5 checks, one source for the Mac and the LP-AM13E230 (see test_core.h).
 * The whole check list runs twice: with the classic CAN limit of 8 data octets per frame, then with the CAN FD limit of 64. Four checks only the
 * FD pass has follow its list. Three nodes share one link: A (node-ID 11), B (22), D (33). Every frame a node sends comes back through the link
 * and is given to the other nodes (a node never gets its own frames, as on a real bus). Time is a counter the checks advance, so the Mac and the
 * board print the same text. Output: one line per check, "ok" or "FAIL", then FRM lines (frames) and a summary line. */
#include <string.h>
#include "canard.h"
#include "test_core.h"

typedef unsigned char u8;

unsigned long (*plat_cycles)(void) = 0;
void (*plat_info)(void) = 0;

/* ------------------------------------------------------------------ text output (no printf: both builds print the same bytes) */
static void ps(const char* s) { while (*s) plat_putc(*s++); }
static void pu(unsigned long v) { char b[12]; unsigned n = 0; do { b[n++] = (char)('0' + (unsigned)(v % 10UL)); v /= 10UL; } while (v); while (n) plat_putc(b[--n]); }
static void phx(unsigned long v, unsigned digits) { while (digits) { digits--; plat_putc("0123456789ABCDEF"[(v >> (4U * digits)) & 15UL]); } }
static void pnl(void) { plat_putc('\n'); }
static void pbytes(const u8* d, unsigned n) { for (unsigned i = 0; i < n; i++) phx(d[i] & 0xFFU, 2); }
void test_puts(const char* s) { ps(s); }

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
 * Upstream's o1heap is not in third-party, so this is the port's own. Block sizes are in octets. */
enum { K_TXT, K_TXF, K_RXS, K_RXP, K_N };
#define BLK_F 64U
#define BLK_M 128U
#define BLK_L 448U
#define N_F 64U
#define N_M 48U
#define N_L 24U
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

/* ------------------------------------------------------------------ the two passes */
static unsigned gFd;                /* 0: classic CAN (8 octets per frame), 1: CAN FD (64 octets per frame) */
static unsigned gMtu = 8U, gQcap = 64U, gExt = 64U;
static const char* gMode = "classic";
static unsigned gNodeFd[3];         /* the mode each node was told to send in (the mixed check changes one) */
/* sizes that differ between the passes (every other check is the same text in both) */
static unsigned gOooN, gIntN, gOomN, gBigN;

/* ------------------------------------------------------------------ nodes, time, link plumbing */
#define NODE_A 11U
#define NODE_B 22U
#define NODE_D 33U
static canard_t nA, nB, nD;
static canard_t* const nodes[3] = {&nA, &nB, &nD};
static canard_us_t gNow = 1000000;
static canard_us_t vt_now(const canard_t* c) { (void)c; return gNow; }

typedef struct { uint32_t id; unsigned len, dlc, fd; u8 d[64]; } fr_t;
#define FLOG_MAX 96U
static fr_t flog[FLOG_MAX];
static unsigned flogn;
static int gOrigin = -1;     /* index of the node whose frame is on the link (it does not get it back) */
static int gDiscard;         /* 1: frames still go through the link, but no node is given them (capture) */
static unsigned gBadTx;      /* frames the library handed over with the wrong mode, size or length */
static unsigned long gIngested;
/* what the link was given last, and counters of what came back (one frame is in flight at a time) */
static uint32_t gLastId; static unsigned gLastLen, gLastFd; static u8 gLastD[64];
static unsigned long gBack, gBackFd, gBackBrs, gBackBad;
static unsigned dlcOf(unsigned len) { return (unsigned)canard_len_to_dlc[len]; }
static unsigned roundLen(unsigned n) { return (unsigned)canard_dlc_to_len[canard_len_to_dlc[n]]; }

static int originOf(const canard_t* c) { for (int i = 0; i < 3; i++) if (nodes[i] == c) return i; return -1; }
static void flogAdd(uint32_t id, const u8* d, unsigned n, unsigned fd) {
    if (flogn < FLOG_MAX) { flog[flogn].id = id; flog[flogn].len = n; flog[flogn].dlc = dlcOf(n); flog[flogn].fd = fd; for (unsigned i = 0; i < n; i++) flog[flogn].d[i] = d[i]; flogn++; }
}
static int sendLink(uint32_t id, const u8* d, unsigned n, unsigned fd) {
    if (!link_tx(id, d, n, (int)fd)) return 0;
    gLastId = id; gLastLen = n; gLastFd = fd; for (unsigned i = 0; i < n; i++) gLastD[i] = d[i];
    return 1;
}
static bool vt_tx(canard_t* c, void* uc, canard_us_t deadline, uint_least8_t iface, bool fd, uint32_t id, canard_bytes_t d) {
    (void)uc; (void)deadline; (void)iface;
    u8 buf[64];
    int o = originOf(c);
    if ((unsigned)(fd ? 1 : 0) != gNodeFd[o] || d.size > (gNodeFd[o] ? 64U : 8U) || roundLen((unsigned)d.size) != (unsigned)d.size) { gBadTx++; return true; }
    for (size_t i = 0; i < d.size; i++) buf[i] = ((const u8*)d.data)[i];
    if (!sendLink(id, buf, (unsigned)d.size, gNodeFd[o])) return false;
    gOrigin = o;
    flogAdd(id, buf, (unsigned)d.size, gNodeFd[o]);
    return true;
}
static const canard_vtable_t vt = {.now = vt_now, .tx = vt_tx, .filter = NULL};

static void drain(void) {
    uint32_t id; u8 d[64]; unsigned len, dlc; int fdf, brs;
    link_wait();
    while (link_rx(&id, d, &len, &dlc, &fdf, &brs)) {
        int bad = (id != gLastId || len != gLastLen || dlc != dlcOf(gLastLen) || (unsigned)fdf != gLastFd || (unsigned)brs != gLastFd);
        for (unsigned k = 0; k < len && k < 64U; k++) if (d[k] != gLastD[k]) bad = 1;
        gBack++; if (fdf) gBackFd++; if (brs) gBackBrs++; if (bad) gBackBad++;
        if (gDiscard) continue;
        for (int i = 0; i < 3; i++) {
            if (i == gOrigin) continue;
            u8 copy[64];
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
static void send_raw(int origin, uint32_t id, const u8* d, unsigned n, unsigned fd) { /* a frame made by hand goes through the same link */
    while (!sendLink(id, d, n, fd)) drain();
    gOrigin = origin;
    flogAdd(id, d, n, fd);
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
static u8 bufBig[LMAX], bufSmall[R_N][256];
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
static unsigned gPass, gFail, gLinkChecks, gSuitePass, gSuiteFail, gSuiteLink;
static unsigned long gSnap;
static void begin(void) { gSnap = link_rcvd(); }
static void open_chk(const char* name, int ok) {
    int viaLink = link_rcvd() != gSnap;
    if (ok) { gPass++; gSuitePass++; } else { gFail++; gSuiteFail++; }
    if (viaLink) { gLinkChecks++; gSuiteLink++; }
    ps(ok ? "ok   " : "FAIL "); ps(gMode); plat_putc('/'); ps(name); ps(viaLink ? " [link]: " : " [cpu]: ");
}
static void kv(const char* k, unsigned long v) { ps(k); plat_putc('='); pu(v); plat_putc(' '); }
static void kx(const char* k, unsigned long v, unsigned w) { ps(k); ps("=0x"); phx(v, w); plat_putc(' '); }
static void flogReset(void) { flogn = 0; }
static void printFrames(const char* label, unsigned from, unsigned to) {
    for (unsigned i = from; i < to && i < flogn; i++) {
        ps("FRM "); ps(label); plat_putc(' '); pu(i); ps(" id=0x"); phx(flog[i].id, 8); ps(" len="); pu(flog[i].len); ps(" dlc="); pu(flog[i].dlc);
        ps(" fd="); pu(flog[i].fd); ps(" data="); pbytes(flog[i].d, flog[i].len); pnl();
    }
}

/* The frames of one transfer written out from the Cyphal/CAN rules, independent of the library: the stream is the payload, then zero padding
 * (last frame only, up to the next valid frame length), then the CRC-16 over payload and padding; each frame has the tail byte last. */
typedef struct { unsigned nfr, len[48], pad, stream, crc; } ref_t;
static void refModel(unsigned n, ref_t* r) {
    unsigned c = gMtu - 1U;
    r->crc = 0;
    if (n < gMtu) { r->nfr = 1; r->len[0] = roundLen(n + 1U); r->pad = r->len[0] - 1U - n; r->stream = n + r->pad; return; }
    unsigned total = n + 2U, off = 0, i = 0;
    r->pad = 0;
    while (off < total) {
        unsigned rem = total - off;
        if (rem < c) { r->len[i] = roundLen(rem + 1U); r->pad = r->len[i] - 1U - rem; off = total; }
        else { r->len[i] = gMtu; off += c; }
        i++;
    }
    r->nfr = i; r->stream = n + r->pad + 2U;
}
static unsigned streamByte(const u8* pl, unsigned n, const ref_t* r, unsigned p) { /* octet p of the stream */
    if (p < n) return pl[p];
    if (p < n + r->pad) return 0U;
    return (p == n + r->pad) ? (r->crc >> 8) : (r->crc & 0xFFU);
}
static int verifyFrames(const u8* pl, unsigned n, unsigned tid, uint32_t expectId, unsigned fd, unsigned* nfrOut, unsigned* crcOut, unsigned* padOut) {
    ref_t r; refModel(n, &r);
    int multi = n >= gMtu;
    if (multi) { u8 tmp[320]; for (unsigned i = 0; i < n; i++) tmp[i] = pl[i]; for (unsigned i = 0; i < r.pad; i++) tmp[n + i] = 0; r.crc = crc16(tmp, n + r.pad); }
    int ok = (flogn == r.nfr);
    *nfrOut = flogn; *crcOut = r.crc; *padOut = r.pad;
    unsigned off = 0;
    for (unsigned i = 0; ok && i < r.nfr; i++) {
        const fr_t* f = &flog[i];
        unsigned chunk = r.len[i] - 1U;
        unsigned tail = (i == 0U ? 0x80U : 0U) | (i + 1U == r.nfr ? 0x40U : 0U) | ((i % 2U) == 0U ? 0x20U : 0U) | (tid & 31U);
        if (f->id != expectId || f->len != r.len[i] || f->dlc != dlcOf(r.len[i]) || f->fd != fd || f->d[chunk] != tail) { ok = 0; break; }
        for (unsigned k = 0; k < chunk; k++) if (f->d[k] != streamByte(pl, n, &r, off + k)) { ok = 0; break; }
        off += chunk;
    }
    if (ok && off != r.stream) ok = 0;
    return ok;
}
/* what the receiver must hand over: the payload, then the padding (zeros) the sender added */
static int payloadEq(const u8* got, unsigned gotLen, const u8* pl, unsigned n) {
    ref_t r; refModel(n, &r);
    if (gotLen != n + r.pad) return 0;
    for (unsigned i = 0; i < n; i++) if (got[i] != pl[i]) return 0;
    for (unsigned i = n; i < gotLen; i++) if (got[i] != 0U) return 0;
    return 1;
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
        unsigned n = sizes[s], tid = gTidBig++ & 31U, nfr = 0, crc = 0, pad = 0;
        char nm[24];
        gen(pl, n, 100U + n);
        flogReset();
        rec[R_BIG].cnt = 0;
        begin();
        int pubok = publishBig(pl, n, tid);
        pump();
        uint32_t eid = ((uint32_t)canard_prio_nominal << 26) | (3UL << 21) | (1001UL << 8) | NODE_A;
        int fok = pubok && verifyFrames(pl, n, tid, eid, gFd, &nfr, &crc, &pad);
        mkname(nm, "frames_", n);
        open_chk(nm, fok);
        kv("octets", n); kv("frames", flogn); kx("id", flogn ? flog[0].id : 0UL, 8); kv("tid", tid); kv("pad", pad);
        kx("tail_first", tailOf(0), 2); kx("tail_last", tailOf(flogn - 1U), 2);
        if (n >= gMtu) kx("crc16", crc, 4); else ps("crc16=none");
        pnl();
        if (n <= 63U || flogn <= 6U) printFrames(nm + 7, 0, flogn); else { printFrames(nm + 7, 0, 2); printFrames(nm + 7, flogn - 2U, flogn); }
        mkname(nm, "payload_", n);
        int pok = rec[R_BIG].cnt == 1U && rec[R_BIG].src == NODE_A && rec[R_BIG].tid == tid && rec[R_BIG].prio == 4U && payloadEq(rec[R_BIG].d, rec[R_BIG].len, pl, n);
        open_chk(nm, pok);
        kv("octets", rec[R_BIG].len); kv("src", rec[R_BIG].src); kv("tid", rec[R_BIG].tid); kv("prio", rec[R_BIG].prio); kx("crc32", crc32(rec[R_BIG].d, rec[R_BIG].len), 8); pnl();
        /* the same transfer's frames and crc as one more check for the long message: the CRC straddles the last two frames or sits in the last */
        if (n == 300U) {
            u8 fb[44U * 8U]; unsigned m = 0; ref_t r; refModel(n, &r);
            for (unsigned i = 0; i < flogn; i++) for (unsigned k = 0; k < flog[i].len; k++) fb[m++] = flog[i].d[k];
            open_chk("frames_300_stream", flogn == r.nfr && m == r.stream + r.nfr);
            kv("frames", flogn); kv("stream_octets", m); kx("stream_crc32", crc32(fb, m), 8); pnl();
        }
    }
}

/* sizes at the edges of the frame split: the transfer CRC sitting in the last frame, straddling the last two, and the last-frame padding */
static void checkEdges(void) {
    static const unsigned cl[7] = {7U, 8U, 13U, 14U, 15U, 16U, 300U};
    static const unsigned fdl[7] = {63U, 64U, 124U, 125U, 126U, 127U, 189U};
    const unsigned* L = gFd ? fdl : cl;
    int ok = 1; u8 pl[320]; unsigned info[7][3];
    begin();
    for (unsigned s = 0; s < 7U; s++) {
        unsigned n = L[s], tid = gTidBig++ & 31U, nfr = 0, crc = 0, pad = 0;
        gen(pl, n, 500U + n);
        flogReset(); rec[R_BIG].cnt = 0;
        int pub = publishBig(pl, n, tid);
        pump();
        uint32_t eid = ((uint32_t)canard_prio_nominal << 26) | (3UL << 21) | (1001UL << 8) | NODE_A;
        int f = pub && verifyFrames(pl, n, tid, eid, gFd, &nfr, &crc, &pad) && rec[R_BIG].cnt == 1U && payloadEq(rec[R_BIG].d, rec[R_BIG].len, pl, n);
        info[s][0] = flogn; info[s][1] = flogn ? flog[flogn - 1U].len : 0U; info[s][2] = pad;
        if (!f) ok = 0;
    }
    open_chk("size_edges", ok);
    for (unsigned s = 0; s < 7U; s++) { pu(L[s]); plat_putc(':'); pu(info[s][0]); plat_putc('/'); pu(info[s][1]); plat_putc('/'); pu(info[s][2]); plat_putc(' '); }
    ps("(octets:frames/last_frame_len/pad)"); pnl();
}

static void checkMsg16(void) {
    u8 pl[10]; unsigned nfr, crc = 0, pad = 0;
    gen(pl, 10, 16U);
    flogReset(); rec[R_16].cnt = 0; begin();
    int ok1 = canard_publish_16b(&nA, DL(5000), 1U, canard_prio_high, 40000U, 9U, chain(pl, 10), NULL);
    pump();
    uint32_t eid = ((uint32_t)canard_prio_high << 26) | (40000UL << 8) | (1UL << 7) | NODE_A;
    open_chk("msg16_frames", ok1 && verifyFrames(pl, 10, 9, eid, gFd, &nfr, &crc, &pad));
    kv("octets", 10); kv("frames", flogn); kx("id", flogn ? flog[0].id : 0UL, 8); kx("crc16", crc, 4); pnl();
    printFrames("msg16", 0, flogn);
    open_chk("msg16_payload", rec[R_16].cnt == 1U && rec[R_16].src == NODE_A && rec[R_16].tid == 9U && rec[R_16].prio == 3U && payloadEq(rec[R_16].d, rec[R_16].len, pl, 10));
    kv("octets", rec[R_16].len); kv("src", rec[R_16].src); kv("tid", rec[R_16].tid); kv("prio", rec[R_16].prio); kx("crc32", crc32(rec[R_16].d, rec[R_16].len), 8); pnl();
}

static void checkService(void) {
    u8 rq[20], rs[30]; unsigned nfr, crc = 0, pad = 0;
    gen(rq, 20, 201U); gen(rs, 30, 202U);
    flogReset(); rec[R_REQ].cnt = 0; rec[R_RESP].cnt = 0; begin();
    int ok1 = canard_request(&nA, DL(5000), canard_prio_nominal, 100U, NODE_B, 7U, chain(rq, 20), NULL);
    pump();
    uint32_t eid = ((uint32_t)canard_prio_nominal << 26) | (1UL << 25) | (1UL << 24) | (100UL << 14) | ((uint32_t)NODE_B << 7) | NODE_A;
    open_chk("service_request_frames", ok1 && verifyFrames(rq, 20, 7, eid, gFd, &nfr, &crc, &pad));
    kv("octets", 20); kv("frames", flogn); kx("id", flogn ? flog[0].id : 0UL, 8); kx("crc16", crc, 4); pnl();
    printFrames("request", 0, flogn);
    open_chk("service_request_payload", rec[R_REQ].cnt == 1U && rec[R_REQ].src == NODE_A && rec[R_REQ].tid == 7U && payloadEq(rec[R_REQ].d, rec[R_REQ].len, rq, 20));
    kv("octets", rec[R_REQ].len); kv("src", rec[R_REQ].src); kv("tid", rec[R_REQ].tid); kx("crc32", crc32(rec[R_REQ].d, rec[R_REQ].len), 8); pnl();
    flogReset(); begin();
    int ok2 = canard_respond(&nB, DL(5000), canard_prio_nominal, 100U, (uint_least8_t)rec[R_REQ].src, (uint_least8_t)rec[R_REQ].tid, chain(rs, 30), NULL);
    pump();
    eid = ((uint32_t)canard_prio_nominal << 26) | (1UL << 25) | (100UL << 14) | ((uint32_t)NODE_A << 7) | NODE_B;
    open_chk("service_response_frames", ok2 && verifyFrames(rs, 30, 7, eid, gFd, &nfr, &crc, &pad));
    kv("octets", 30); kv("frames", flogn); kx("id", flogn ? flog[0].id : 0UL, 8); kx("crc16", crc, 4); pnl();
    printFrames("response", 0, flogn);
    open_chk("service_response_payload", rec[R_RESP].cnt == 1U && rec[R_RESP].src == NODE_B && rec[R_RESP].tid == 7U && payloadEq(rec[R_RESP].d, rec[R_RESP].len, rs, 30));
    kv("octets", rec[R_RESP].len); kv("src", rec[R_RESP].src); kv("tid", rec[R_RESP].tid); kx("crc32", crc32(rec[R_RESP].d, rec[R_RESP].len), 8); pnl();
}

static void checkAnonymous(void) {
    /* the library cannot send anonymous messages (canard.h line 71); frames made by hand go through the link and node B receives them */
    u8 f[8];
    uint32_t id = ((uint32_t)canard_prio_nominal << 26) | (1UL << 24) | (3UL << 21) | (1003UL << 8) | 0x35UL;
    f[0] = 0xDE; f[1] = 0xAD; f[2] = 0xBE; f[3] = 0xEF; f[4] = 0xE0U | 3U;
    flogReset(); rec[R_ANON].cnt = 0; begin();
    unsigned long rf0 = nB.err.rx_frame;
    send_raw(-1, id, f, 5, gFd);
    open_chk("anonymous_single_frame", rec[R_ANON].cnt == 1U && rec[R_ANON].src == CANARD_NODE_ID_ANONYMOUS && rec[R_ANON].len == 4U && rec[R_ANON].d[0] == 0xDEU && rec[R_ANON].d[3] == 0xEFU && rec[R_ANON].tid == 3U);
    kv("delivered", rec[R_ANON].cnt); kv("src", rec[R_ANON].src); kv("octets", rec[R_ANON].len); kv("tid", rec[R_ANON].tid); kx("id", id, 8); pnl();
    printFrames("anon", 0, flogn);
    /* an anonymous frame that starts a multi-frame transfer is not valid */
    f[4] = 0xA0U | 4U; /* SOT, not EOT */
    flogReset(); begin();
    send_raw(-1, id, f, 5, gFd);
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
    canard_subscription_t* sp = canard_subscribe_13b(&nB, &sub[R_BIG], 1001U, 320U, CANARD_DEFAULT_TRANSFER_ID_TIMEOUT_us, &svMsg);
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

/* publish a multi-frame transfer of gOooN octets on subject 1004 with the link capturing but not delivering; copy its three frames */
static fr_t cap[3];
static int captureOoo(unsigned tid, u8* pl) {
    gen(pl, gOooN, 400U + tid);
    flogReset(); gDiscard = 1;
    int ok = canard_publish_13b(&nA, DL(5000), 1U, canard_prio_nominal, 1004U, (uint_least8_t)tid, chain(pl, gOooN), NULL);
    pump();
    gDiscard = 0;
    for (unsigned i = 0; i < 3U && i < flogn; i++) cap[i] = flog[i];
    return ok && flogn == 3U;
}
static void replay(const unsigned* order, unsigned n, int corrupt1) {
    for (unsigned i = 0; i < n; i++) {
        fr_t f = cap[order[i]];
        if (corrupt1 && order[i] == 1U) f.d[2] ^= 0x10U;
        send_raw(0, f.id, f.d, f.len, f.fd);
    }
}
static void checkOutOfOrder(void) {
    u8 pl[320]; unsigned long c0, t0, f0;
    static const unsigned oOrder[3] = {0, 2, 1}, oGood[3] = {0, 1, 2}, oDupF[4] = {0, 1, 1, 2}, oDupS[4] = {0, 0, 1, 2}, oNoStart[2] = {1, 2};
    int ok = captureOoo(8, pl);
    c0 = rec[R_OOO].cnt; t0 = nB.err.rx_transfer; f0 = nB.err.rx_frame; begin();
    replay(oOrder, 3, 0);
    open_chk("frames_out_of_order_rejected", ok && rec[R_OOO].cnt == c0);
    kv("delivered", rec[R_OOO].cnt - c0); kv("d_rx_transfer", (unsigned long)(nB.err.rx_transfer - t0)); kv("d_rx_frame", (unsigned long)(nB.err.rx_frame - f0)); pnl();
    ok = captureOoo(9, pl);
    c0 = rec[R_OOO].cnt; begin();
    replay(oGood, 3, 0);
    open_chk("frames_in_order_after_error_accepted", ok && rec[R_OOO].cnt == c0 + 1U && rec[R_OOO].tid == 9U && payloadEq(rec[R_OOO].d, rec[R_OOO].len, pl, gOooN));
    kv("delivered", rec[R_OOO].cnt - c0); kv("tid", rec[R_OOO].tid); kv("octets", rec[R_OOO].len); kx("crc32", crc32(rec[R_OOO].d, rec[R_OOO].len), 8); pnl();
    ok = captureOoo(10, pl);
    c0 = rec[R_OOO].cnt; f0 = nB.err.rx_frame; begin();
    replay(oDupF, 4, 0);
    open_chk("duplicate_middle_frame_ignored", ok && rec[R_OOO].cnt == c0 + 1U && payloadEq(rec[R_OOO].d, rec[R_OOO].len, pl, gOooN));
    kv("delivered", rec[R_OOO].cnt - c0); kv("d_rx_frame", (unsigned long)(nB.err.rx_frame - f0)); kx("crc32", crc32(rec[R_OOO].d, rec[R_OOO].len), 8); pnl();
    ok = captureOoo(11, pl);
    c0 = rec[R_OOO].cnt; begin();
    replay(oDupS, 4, 0);
    open_chk("duplicate_start_frame_ignored", ok && rec[R_OOO].cnt == c0 + 1U && payloadEq(rec[R_OOO].d, rec[R_OOO].len, pl, gOooN));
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
    open_chk("clean_transfer_after_errors_accepted", ok && rec[R_OOO].cnt == c0 + 1U && payloadEq(rec[R_OOO].d, rec[R_OOO].len, pl, gOooN));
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
    u8 pa[256], pd[256];
    gen(pa, gIntN, 701U); gen(pd, gIntN, 702U);
    recClear(R_INT); begin();
    int ok = canard_publish_13b(&nA, DL(5000), 1U, canard_prio_nominal, 1040U, 2U, chain(pa, gIntN), NULL)
          && canard_publish_13b(&nD, DL(5000), 1U, canard_prio_nominal, 1040U, 2U, chain(pd, gIntN), NULL);
    flogReset(); pump();
    int alt = 1; for (unsigned i = 0; i + 1U < flogn && i < 20U; i++) if ((flog[i].id & 0x7FU) == (flog[i + 1U].id & 0x7FU)) alt = 0;
    ref_t r; refModel(gIntN, &r);
    u8 ea[256], ed[256]; for (unsigned i = 0; i < gIntN + r.pad; i++) { ea[i] = i < gIntN ? pa[i] : 0; ed[i] = i < gIntN ? pd[i] : 0; }
    open_chk("two_publishers_interleaved", ok && alt && rec[R_INT].srcCnt[0] == 1U && rec[R_INT].srcCnt[1] == 1U && rec[R_INT].srcCrc[0] == crc32(ea, gIntN + r.pad) && rec[R_INT].srcCrc[1] == crc32(ed, gIntN + r.pad));
    kv("octets", gIntN); kv("frames", flogn); kv("alternating", (unsigned long)alt); kv("delivered_a", rec[R_INT].srcCnt[0]); kv("delivered_d", rec[R_INT].srcCnt[1]); kx("crc32_a", rec[R_INT].srcCrc[0], 8); kx("crc32_d", rec[R_INT].srcCrc[1], 8); pnl();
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
    u8 pl[256]; unsigned long o0, c0; unsigned base;
    gen(pl, gOomN, 900U);
    base = transientInuse();
    /* tx_frame allocation fails */
    begin(); o0 = nA.err.oom; gFailMask = 1U << K_TXF;
    int ok = canard_publish_13b(&nA, DL(5000), 1U, canard_prio_nominal, 1050U, 0U, chain(pl, gOomN), NULL);
    gFailMask = 0; pump();
    open_chk("oom_tx_frame_publish_refused", !ok && nA.err.oom == o0 + 1UL && transientInuse() == base);
    kv("publish", ok); kv("d_oom", (unsigned long)(nA.err.oom - o0)); kv("blocks_before", base); kv("blocks_after", transientInuse()); pnl();
    /* tx_transfer allocation fails */
    begin(); o0 = nA.err.oom; gFailMask = 1U << K_TXT;
    ok = canard_publish_13b(&nA, DL(5000), 1U, canard_prio_nominal, 1050U, 0U, chain(pl, gOomN), NULL);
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
    ok = canard_publish_13b(&nA, DL(5000), 1U, canard_prio_nominal, 1051U, 0U, chain(pl, gOomN), NULL);
    pump(); gFailMask = 0;
    lost = rec[R_OOMP].cnt - c0;
    unsigned long oomWhile = nB.err.oom - o0;
    ok = ok && canard_publish_13b(&nA, DL(5000), 1U, canard_prio_nominal, 1051U, 1U, chain(pl, gOomN), NULL);
    pump();
    open_chk("oom_rx_payload_transfer_lost_then_recovers", ok && lost == 0U && oomWhile >= 1UL && rec[R_OOMP].cnt == c0 + 1U && payloadEq(rec[R_OOMP].d, rec[R_OOMP].len, pl, gOomN) && transientInuse() == base);
    kv("octets", gOomN); kv("delivered_while_failing", lost); kv("d_oom", oomWhile); kv("delivered_after", rec[R_OOMP].cnt - c0); kv("blocks_after", transientInuse()); pnl();
    /* a pool that holds one receive buffer: two publishers send at once, one transfer is lost */
    u8 pd[256]; gen(pd, gOomN, 901U);
    recClear(R_LIM); begin(); o0 = nB.err.oom; ks[K_RXP].limit = ks[K_RXP].inuse + 1U;
    ok = canard_publish_13b(&nA, DL(5000), 1U, canard_prio_nominal, 1052U, 0U, chain(pl, gOomN), NULL)
      && canard_publish_13b(&nD, DL(5000), 1U, canard_prio_nominal, 1052U, 0U, chain(pd, gOomN), NULL);
    pump(); ks[K_RXP].limit = 0xFFFFU;
    open_chk("oom_pool_exhausted_one_transfer_lost", ok && rec[R_LIM].cnt == 1U && nB.err.oom >= o0 + 1UL && transientInuse() == base);
    kv("delivered", rec[R_LIM].cnt); kv("from_a", rec[R_LIM].srcCnt[0]); kv("from_d", rec[R_LIM].srcCnt[1]); kv("d_oom", (unsigned long)(nB.err.oom - o0)); kv("blocks_after", transientInuse()); pnl();
}

static void checkQueue(void) {
    u8 pl[300]; gen(pl, 300, 950U);
    unsigned long s0 = nA.err.tx_sacrifice, c0 = nA.err.tx_capacity;
    ref_t r; refModel(300, &r);
    flogReset(); gDiscard = 1; begin();
    int ok1 = canard_publish_13b(&nA, DL(5000), 1U, canard_prio_nominal, 1060U, 0U, chain(pl, 300), NULL);
    int ok2 = canard_publish_13b(&nA, DL(5000), 1U, canard_prio_nominal, 1060U, 1U, chain(pl, 300), NULL);
    unsigned qs = (unsigned)nA.tx.queue_size;
    pump(); gDiscard = 0;
    open_chk("tx_queue_full_oldest_transfer_dropped", ok1 && ok2 && nA.err.tx_sacrifice == s0 + 1UL && flogn == r.nfr && (flog[0].d[flog[0].len - 1U] & 31U) == 1U);
    kv("capacity_frames", gQcap); kv("queued_after_two_publishes", qs); kv("d_tx_sacrifice", (unsigned long)(nA.err.tx_sacrifice - s0)); kv("frames_sent", flogn); kv("tid_of_sent", flog[0].d[flog[0].len - 1U] & 31U); pnl();
    u8 big[600]; gen(big, gBigN, 951U);
    begin();
    int ok3 = canard_publish_13b(&nA, DL(5000), 1U, canard_prio_nominal, 1060U, 2U, chain(big, gBigN), NULL);
    pump();
    open_chk("tx_transfer_larger_than_queue_refused", !ok3 && nA.err.tx_capacity == c0 + 1UL);
    kv("octets", gBigN); kv("publish", ok3); kv("d_tx_capacity", (unsigned long)(nA.err.tx_capacity - c0)); pnl();
}

static void checkNodeId(void) {
    begin();
    int r128 = canard_set_node_id(&nA, 128U), r11 = canard_set_node_id(&nA, NODE_A);
    open_chk("node_id_range", !r128 && r11 && nA.node_id == NODE_A);
    kv("set_128", r128); kv("set_11", r11); kv("node_id", nA.node_id); pnl();
}

/* FD pass only: single-frame transfers whose frame length is not a valid length without padding, and a classic-CAN node on an FD bus */
static void checkFdPadding(void) {
    static const unsigned ns[9] = {8U, 10U, 11U, 15U, 19U, 23U, 31U, 47U, 63U};
    int ok = 1; unsigned lens[9], dlcs[9]; u8 pl[64];
    begin();
    for (unsigned s = 0; s < 9U; s++) {
        unsigned n = ns[s], tid = gTidBig++ & 31U, nfr = 0, crc = 0, pad = 0;
        gen(pl, n, 600U + n);
        flogReset(); rec[R_BIG].cnt = 0;
        int pub = publishBig(pl, n, tid);
        pump();
        uint32_t eid = ((uint32_t)canard_prio_nominal << 26) | (3UL << 21) | (1001UL << 8) | NODE_A;
        int f = pub && verifyFrames(pl, n, tid, eid, 1U, &nfr, &crc, &pad) && flogn == 1U && flog[0].len == roundLen(n + 1U)
             && rec[R_BIG].cnt == 1U && payloadEq(rec[R_BIG].d, rec[R_BIG].len, pl, n) && rec[R_BIG].len == flog[0].len - 1U;
        lens[s] = flogn ? flog[0].len : 0U; dlcs[s] = flogn ? flog[0].dlc : 0U;
        if (!f) ok = 0;
    }
    open_chk("fd_single_frame_padding_and_dlc", ok);
    for (unsigned s = 0; s < 9U; s++) { pu(ns[s]); plat_putc(':'); pu(lens[s]); plat_putc('/'); pu(dlcs[s]); plat_putc(' '); }
    ps("(octets:frame_len/dlc)"); pnl();
}
static void checkMixed(void) {
    u8 p20[20], q20[20]; unsigned nfr = 0, crc = 0, pad = 0;
    gen(p20, 20, 31U); gen(q20, 20, 32U);
    /* node D sends classic CAN frames (8 octets at most), node A sends one FD frame; node B receives both */
    gNodeFd[2] = 0U; nD.tx.fd = false;
    flogReset(); rec[R_BIG].cnt = 0; begin();
    int ok1 = canard_publish_13b(&nD, DL(5000), 1U, canard_prio_nominal, 1001U, 21U, chain(p20, 20), NULL);
    pump();
    uint32_t eid = ((uint32_t)canard_prio_nominal << 26) | (3UL << 21) | (1001UL << 8) | NODE_D;
    unsigned gm = gMtu, gf = gFd; gMtu = 8U; gFd = 0U;
    int fD = ok1 && verifyFrames(p20, 20, 21, eid, 0U, &nfr, &crc, &pad) && rec[R_BIG].cnt == 1U && rec[R_BIG].src == NODE_D && payloadEq(rec[R_BIG].d, rec[R_BIG].len, p20, 20);
    unsigned nD_frames = flogn;
    gMtu = gm; gFd = gf;
    flogReset(); rec[R_BIG].cnt = 0;
    unsigned tidA = gTidBig++ & 31U; /* a transfer-ID the receiver has not just seen from this sender */
    int ok2 = canard_publish_13b(&nA, DL(5000), 1U, canard_prio_nominal, 1001U, (uint_least8_t)tidA, chain(q20, 20), NULL);
    pump();
    eid = ((uint32_t)canard_prio_nominal << 26) | (3UL << 21) | (1001UL << 8) | NODE_A;
    int fA = ok2 && verifyFrames(q20, 20, tidA, eid, 1U, &nfr, &crc, &pad) && rec[R_BIG].cnt == 1U && rec[R_BIG].src == NODE_A && payloadEq(rec[R_BIG].d, rec[R_BIG].len, q20, 20);
    gNodeFd[2] = 1U; nD.tx.fd = true;
    open_chk("fd_bus_with_a_classic_sender", fD && fA);
    kv("classic_sender_frames", nD_frames); kv("fd_sender_frames", flogn); kv("fd_frame_len", flogn ? flog[0].len : 0UL); kv("fd_frame_dlc", flogn ? flog[0].dlc : 0UL); pnl();
}

static void checkLinkFlags(void) {
    begin();
    open_chk("frames_came_back_equal_with_same_format", gBackBad == 0UL && gBack == link_sent() && (gFd ? gBackFd == gBackBrs && gBackFd > 0UL : gBackFd == 0UL && gBackBrs == 0UL));
    kv("frames_back", gBack); kv("fdf_set", gBackFd); kv("brs_set", gBackBrs); kv("unequal", gBackBad); pnl();
}

static void timing(void) {
    u8 pl[300]; unsigned long n = 0, sum = 0, mn = 0xFFFFFFFFUL, mx = 0; int bad = 0; ref_t r;
    if (plat_cycles == 0) return;
    refModel(300, &r);
    gen(pl, 300, 123U);
    for (unsigned i = 0; i < 100U; i++) {
        unsigned long c0 = rec[R_BIG].cnt, t0, t1;
        t0 = plat_cycles();
        int ok = publishBig(pl, 300, gTidBig++);
        pump();
        t1 = plat_cycles();
        if (!ok || rec[R_BIG].cnt != c0 + 1U || !payloadEq(rec[R_BIG].d, rec[R_BIG].len, pl, 300)) { bad++; continue; }
        t1 = (t1 - t0) & 0x00FFFFFFUL; n++; sum += t1; if (t1 < mn) mn = t1; if (t1 > mx) mx = t1;
    }
    ps("TIME "); ps(gMode); ps(" transfer_300_octets runs="); pu(n); ps(" bad="); pu((unsigned long)bad); ps(" mean_cycles="); pu(n ? sum / n : 0UL); ps(" min_cycles="); pu(mn); ps(" max_cycles="); pu(mx);
    ps(" frames_each="); pu(r.nfr); pnl();
}

static void setup(void) {
    gMode = gFd ? "fd" : "classic";
    gMtu = gFd ? 64U : 8U; gQcap = gFd ? 8U : 64U; gExt = gFd ? 256U : 64U;
    gOooN = gFd ? 140U : 15U; gIntN = gFd ? 200U : 63U; gOomN = gFd ? 200U : 63U; gBigN = gFd ? 600U : 500U;
    for (int i = 0; i < 3; i++) gNodeFd[i] = gFd;
    memset(ks, 0, sizeof ks); gFailMask = 0; gTooBig = 0; gBadTx = 0; gTidBig = 0; flogn = 0; gDiscard = 0; gOrigin = -1;
    gSuitePass = gSuiteFail = gSuiteLink = 0;
    for (int i = 0; i < 3; i++) {
        canard_t* c = nodes[i];
        (void)canard_new(c, &vt, memSet(), 1U, gQcap, 0x1000UL + (unsigned long)i, 0U);
        c->tx.fd = gFd ? true : false;
    }
    (void)canard_set_node_id(&nA, NODE_A); (void)canard_set_node_id(&nB, NODE_B); (void)canard_set_node_id(&nD, NODE_D);
    for (unsigned k = 0; k < K_N; k++) ks[k].limit = 0xFFFFU;
    const canard_us_t T = CANARD_DEFAULT_TRANSFER_ID_TIMEOUT_us;
    (void)canard_subscribe_13b(&nB, &sub[R_BIG], 1001U, 320U, T, &svMsg);
    (void)canard_subscribe_16b(&nB, &sub[R_16], 40000U, 64U, T, &svMsg);
    (void)canard_subscribe_request(&nB, &sub[R_REQ], 100U, 64U, T, &svMsg);
    (void)canard_subscribe_response(&nA, &sub[R_RESP], 100U, 64U, &svMsg);
    (void)canard_subscribe_13b(&nB, &sub[R_ANON], 1003U, 8U, T, &svMsg);
    (void)canard_subscribe_13b(&nB, &sub[R_TID], 1010U, 8U, 1000000, &svMsg);
    (void)canard_subscribe_13b(&nB, &sub[R_TID0], 1011U, 8U, 0, &svMsg);
    (void)canard_subscribe_13b(&nB, &sub[R_OOO], 1004U, gExt, T, &svMsg);
    (void)canard_subscribe_13b(&nB, &sub[R_PRIO], 1020U, 8U, T, &svMsg);
    (void)canard_subscribe_13b(&nB, &sub[R_WRAP], 1030U, 16U, T, &svMsg);
    (void)canard_subscribe_13b(&nB, &sub[R_INT], 1040U, gExt, T, &svMsg);
    (void)canard_subscribe_13b(&nB, &sub[R_OOMS], 1050U, 8U, T, &svMsg);
    (void)canard_subscribe_13b(&nB, &sub[R_OOMP], 1051U, gExt, T, &svMsg);
    (void)canard_subscribe_13b(&nB, &sub[R_LIM], 1052U, gExt, T, &svMsg);
    for (int i = 0; i < R_N; i++) {
        memset(&rec[i], 0, sizeof rec[i]);
        rec[i].d = (i == R_BIG) ? bufBig : bufSmall[i]; rec[i].dmax = (i == R_BIG) ? LMAX : (i == R_OOO || i == R_INT || i == R_OOMP || i == R_LIM) ? gExt : 64U; rec[i].tids = (i == R_WRAP) ? tidLog : NULL;
        sub[i].user_context = &rec[i]; /* after subscribing: the call initialises the whole struct */
    }
}

static unsigned long gFramesAll;
static void suite(unsigned fd) {
    gFd = fd;
    setup();
    ps("=== "); ps(gMode); ps(" pass: "); pu(gMtu); ps(" octets per frame, fd flag "); pu(gFd); ps(", queue "); pu(gQcap); ps(" frames"); pnl();
    ps("--- messages, 1 to 300 octets"); pnl(); checkSizes(); checkEdges();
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
    if (gFd) { ps("--- FD only"); pnl(); checkFdPadding(); checkMixed(); }
    /* nothing may be left allocated except what the subscriptions hold; then destroy the nodes and everything must be back */
    unsigned long framesChecks = link_sent();
    gFramesAll = framesChecks;
    timing();
    begin(); pump();
    unsigned tb = transientInuse(), sessions = ks[K_RXS].inuse;
    for (int i = 0; i < R_N; i++) canard_unsubscribe(sub[i].owner, &sub[i]);
    for (int i = 0; i < 3; i++) canard_destroy(nodes[i]);
    open_chk("no_blocks_left_after_destroy", tb == 0U && ks[K_TXT].inuse == 0U && ks[K_TXF].inuse == 0U && ks[K_RXS].inuse == 0U && ks[K_RXP].inuse == 0U && gTooBig == 0U && gBadTx == 0U);
    kv("transient_blocks_before_destroy", tb); kv("sessions_before_destroy", sessions); kv("tx_transfer", ks[K_TXT].inuse); kv("tx_frame", ks[K_TXF].inuse); kv("rx_session", ks[K_RXS].inuse); kv("rx_payload", ks[K_RXP].inuse); kv("oversize_requests", gTooBig); kv("wrong_mode_frames", gBadTx); pnl();
    begin();
    open_chk("no_frame_lost_in_the_link", link_lost() == 0UL && link_sent() == link_rcvd());
    kv("lost", link_lost()); pnl();
    checkLinkFlags();
    ps("LINKSUM "); ps(gMode); ps(" checks_with_frames_through_link="); pu(gSuiteLink); ps(" of "); pu(gSuitePass + gSuiteFail); ps(" frames="); pu(framesChecks); pnl();
    ps("PEAK "); ps(gMode); ps(" tx_transfer="); pu(ks[K_TXT].peak); ps(" tx_frame="); pu(ks[K_TXF].peak); ps(" rx_session="); pu(ks[K_RXS].peak); ps(" rx_payload="); pu(ks[K_RXP].peak); pnl();
    ps("SUITE "); ps(gMode); ps(" passed="); pu(gSuitePass); ps(" failed="); pu(gSuiteFail); pnl();
}

int test_main(void) {
    ps("libcanard v"); pu(CANARD_VERSION_MAJOR); plat_putc('.'); pu(CANARD_VERSION_MINOR); ps(", 1 interface, classic CAN (8 octets) then CAN FD (64 octets)"); pnl();
    if (plat_info) plat_info();
    suite(0U);
    suite(1U);
    if (gFail == 0U) { ps("CANARD CHECK: PASS ("); pu(gPass); ps(" checks passed, 0 failed)"); }
    else { ps("CANARD CHECK: FAIL ("); pu(gPass); ps(" checks passed, "); pu(gFail); ps(" failed)"); }
    pnl();
    return (int)gFail;
}
