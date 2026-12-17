/*
 * CANopenNode on the LAUNCHXL-F2800137: one image with a CANopen device (heartbeat producer, TPDO1, RPDO1, SDO server, emergency) and,
 * on the same stack, an SDO client, an NMT master and a heartbeat consumer for node 10. The chip's own CAN controller (DCAN) is in
 * internal loopback, so every frame the node sends comes back to it. At power-up the image runs its own checks, prints one line per
 * check on SCI-A (the probe's serial port, 115200 8N1) and ends with "CANOPEN CHECK: PASS" or "FAIL". No interrupts are used.
 *
 * printf note: on the C28x an int is 16 bits, so every argument passed to pf() is cast to unsigned long (%u) or long (%d) first.
 */
#include <limits.h>
#include <stdarg.h>
#include <string.h>
#include "CANopen.h"
#include "OD.h"
#include "CO_storageBlank.h"
#include "hw.h"

#define NODE_ID 10U
#define SDO_TIMEOUT_MS 1000U
#define CPU_MHZ 120UL

/* ------------------------------------------------------------------ time */
static uint32_t gLastCyc, gUs, gRem;
static uint32_t micros(void) {
    uint32_t now = hw_cycles();
    gRem += now - gLastCyc;         /* unsigned wrap is fine while this is called at least every 35 s */
    gLastCyc = now;
    gUs += gRem / CPU_MHZ;
    gRem %= CPU_MHZ;
    return gUs;
}
static uint32_t millis(void) { return micros() / 1000UL; }

/* ------------------------------------------------------------------ console */
static void putc_(char c) { hw_putc((int)c); }
static void puts_(const char* s) { while (*s) putc_(*s++); }
static void putu(uint32_t v, unsigned width, char pad, unsigned base) {
    char b[12]; unsigned n = 0;
    do { unsigned d = (unsigned)(v % base); b[n++] = (char)(d < 10 ? '0' + d : 'A' + d - 10); v /= base; } while (v);
    while (n < width) b[n++] = pad;
    while (n) putc_(b[--n]);
}
/* tiny printf: %u (unsigned long) %d (long) %x (unsigned long, upper case hex) %s %c, optional 0 and width */
static void pf(const char* f, ...) {
    va_list ap; va_start(ap, f);
    for (; *f; f++) {
        if (*f != '%') { if (*f == '\n') putc_('\r'); putc_(*f); continue; }
        f++;
        char pad = ' '; unsigned w = 0;
        if (*f == '0') { pad = '0'; f++; }
        while (*f >= '0' && *f <= '9') w = w * 10U + (unsigned)(*f++ - '0');
        switch (*f) {
            case 'u': putu(va_arg(ap, unsigned long), w, pad, 10); break;
            case 'd': { long v = va_arg(ap, long); if (v < 0) { putc_('-'); v = -v; } putu((unsigned long)v, w, pad, 10); break; }
            case 'x': putu(va_arg(ap, unsigned long), w, pad, 16); break;
            case 's': puts_(va_arg(ap, const char*)); break;
            case 'c': putc_((char)va_arg(ap, int)); break;
            default: putc_(*f); break;
        }
    }
    va_end(ap);
}
#define U(x) ((unsigned long)(x))
#define D(x) ((long)(x))

/* ------------------------------------------------------------------ frame trace (filled while the controller is polled) */
typedef struct { uint32_t cyc; uint16_t id; uint8_t dlc; uint8_t d[8]; } ev_t;
#define EVN 48U
static ev_t evq[EVN];
static uint32_t evh, evt, evDrop;
static bool_t gTrace = true;
static uint32_t cntBoot, cntHb, cntTpdo, cntEmcy;
static uint8_t hbLastState, lastEmcy[8];
static uint32_t hbCyc[24], hbN;      /* heartbeat arrival times (CPU cycles) */
static uint32_t tpdoVals[80], tpdoN; /* TPDO counter values seen on the bus */
static uint32_t tpdoCyc[80];

bool app_canRxHook(uint32_t id, uint8_t dlc, const uint8_t* d) {
    uint32_t cyc = hw_cycles();
    if (id == 0x700U + NODE_ID && dlc == 1U) {
        if (d[0] == 0U) cntBoot++;
        else { cntHb++; hbLastState = d[0]; if (hbN < 24U) hbCyc[hbN++] = cyc; }
    } else if (id == 0x180U + NODE_ID && dlc == 4U) {
        cntTpdo++;
        if (tpdoN < 80U) { tpdoVals[tpdoN] = CO_getUint32(d); tpdoCyc[tpdoN] = cyc; tpdoN++; }
    } else if (id == 0x80U + NODE_ID && dlc == 8U) {
        cntEmcy++;
        for (uint8_t i = 0; i < 8U; i++) lastEmcy[i] = d[i];
    }
    if (gTrace) {
        uint32_t n = (evh + 1U) % EVN;
        if (n == evt) { evDrop++; }
        else {
            ev_t* e = &evq[evh];
            e->cyc = cyc; e->id = (uint16_t)id; e->dlc = dlc;
            for (uint8_t i = 0; i < 8U; i++) e->d[i] = (i < dlc) ? d[i] : 0U;
            evh = n;
        }
    }
    return false;
}

/* ------------------------------------------------------------------ CANopen glue */
static CO_t* CO;
static volatile CO_NMT_reset_cmd_t gReset = CO_RESET_NOT;
static uint32_t lastUs;
static OD_extension_t ext2000;

static void coStep(void) {
    CO_CANpoll(CO->CANmodule);
    uint32_t now = micros();
    uint32_t dt = now - lastUs;
    lastUs = now;
    if (CO->CANmodule->CANnormal) {
        CO_NMT_reset_cmd_t r = CO_process(CO, false, dt, NULL);
        if (r != CO_RESET_NOT) gReset = r;
        CO_process_RPDO(CO, false, dt, NULL);
        CO_process_TPDO(CO, false, dt, NULL);
    }
}
static void runMs(uint32_t ms) { uint32_t t0 = millis(); while (millis() - t0 < ms) coStep(); }

/* One SDO transfer, blocking; the stack keeps running while it waits. Returns 0 on success, else the abort code (or 1, 2, 3 for local failure). */
static uint32_t sdoRead(uint16_t idx, uint8_t sub, uint8_t* buf, size_t cap, size_t* len) {
    CO_SDOclient_t* c = CO->SDOclient;
    CO_SDO_abortCode_t code = CO_SDO_AB_NONE;
    size_t ind = 0, tr = 0;
    *len = 0;
    if (CO_SDOclientUploadInitiate(c, idx, sub, SDO_TIMEOUT_MS, false) != CO_SDO_RT_ok_communicationEnd) return 1U;
    CO_SDO_return_t r;
    uint32_t t0 = millis();
    do {
        coStep();
        r = CO_SDOclientUpload(c, 0, false, &code, &ind, &tr, NULL);
        if (millis() - t0 > 2000U) { CO_SDOclientClose(c); return 2U; }
    } while (r > 0);
    if (r == CO_SDO_RT_ok_communicationEnd) *len = CO_SDOclientUploadBufRead(c, buf, cap);
    CO_SDOclientClose(c);
    return r == CO_SDO_RT_ok_communicationEnd ? 0U : (uint32_t)code;
}
static uint32_t sdoWrite(uint16_t idx, uint8_t sub, const uint8_t* buf, size_t len) {
    CO_SDOclient_t* c = CO->SDOclient;
    CO_SDO_abortCode_t code = CO_SDO_AB_NONE;
    size_t tr = 0;
    if (CO_SDOclientDownloadInitiate(c, idx, sub, len, SDO_TIMEOUT_MS, false) != CO_SDO_RT_ok_communicationEnd) return 1U;
    if (CO_SDOclientDownloadBufWrite(c, buf, len) != len) { CO_SDOclientClose(c); return 3U; }
    CO_SDO_return_t r;
    uint32_t t0 = millis();
    do {
        coStep();
        r = CO_SDOclientDownload(c, 0, false, false, &code, &tr, NULL);
        if (millis() - t0 > 2000U) { CO_SDOclientClose(c); return 2U; }
    } while (r > 0);
    CO_SDOclientClose(c);
    return r == CO_SDO_RT_ok_communicationEnd ? 0U : (uint32_t)code;
}

/* ------------------------------------------------------------------ checks */
static unsigned passes, fails;
static void check(const char* name, bool_t ok, const char* detail) {
    if (ok) passes++; else fails++;
    pf("%s %s", ok ? "ok  " : "FAIL", name);
    if (detail && *detail) pf(": %s", detail);
    pf("\n");
}
static char detail[96];
static char* dpf(const char* fmt, unsigned long a, unsigned long b, unsigned long c, unsigned long d) {
    /* small formatter into 'detail': %u of a, b, c, d in order (all unsigned long) */
    char* o = detail; unsigned long v[4]; v[0] = a; v[1] = b; v[2] = c; v[3] = d; unsigned k = 0;
    for (; *fmt && o < detail + sizeof detail - 12; fmt++) {
        if (*fmt != '%') { *o++ = *fmt; continue; }
        fmt++;
        unsigned long x = v[k++ & 3U]; char t[12]; unsigned n = 0;
        unsigned base = (*fmt == 'x') ? 16U : 10U;
        do { unsigned dd = (unsigned)(x % base); t[n++] = (char)(dd < 10 ? '0' + dd : 'A' + dd - 10); x /= base; } while (x);
        while (n) *o++ = t[--n];
    }
    *o = 0;
    return detail;
}

static uint32_t rnd = 12345U;
static uint32_t rnd32(void) { rnd = rnd * 1664525UL + 1013904223UL; return rnd; }

static uint32_t stat_n, stat_sum, stat_min = 0xFFFFFFFFUL, stat_max;
static void statAdd(uint32_t us) { stat_n++; stat_sum += us; if (us < stat_min) stat_min = us; if (us > stat_max) stat_max = us; }
static void statReset(void) { stat_n = 0; stat_sum = 0; stat_min = 0xFFFFFFFFUL; stat_max = 0; }

static void flushTrace(void) {
    while (evt != evh) {
        ev_t e = evq[evt]; evt = (evt + 1U) % EVN;
        pf("FRAME %u id=%x dlc=%u data=", U(e.cyc / 120000UL), U(e.id), U(e.dlc));
        for (uint8_t i = 0; i < e.dlc; i++) pf("%x:", U(e.d[i]));
        pf("\n");
    }
}

static void runChecks(void) {
    uint8_t buf[256]; size_t n; uint32_t ab;

    /* 1. what a 16-bit char does here */
    {
        uint8_t o[4] = {0x78, 0x56, 0x34, 0x12}, p[4];
        bool_t ok = (CHAR_BIT == 16) && (sizeof(uint32_t) == 2) && (sizeof(uint16_t) == 1) && CO_getUint32(o) == 0x12345678UL
                    && CO_getUint16(o) == 0x5678U && CO_setUint32(p, 0xA1B2C3D4UL) == 4U && p[0] == 0xD4U && p[1] == 0xC3U && p[2] == 0xB2U && p[3] == 0xA1U;
        check("16-bit char: CHAR_BIT 16, sizeof(uint32_t) 2 words, octet get/set helpers give little-endian octets", ok,
              dpf("CHAR_BIT=%u sizeof(uint32_t)=%u sizeof(OD value)=%u", CHAR_BIT, sizeof(uint32_t), sizeof(OD_RAM.x2000_counter), 0));
    }
    /* 2. boot-up and state */
    runMs(300);
    flushTrace();
    {
        unsigned tec, rec; hw_can_errcnt(&tec, &rec);
        pf("DIAG errreg=%x canerr=%x es=%x tec=%u rec=%u bits=", U(CO->em->errorRegister ? *CO->em->errorRegister : 0), U(CO->CANmodule->CANerrorStatus), U(hw_can_status()), U(tec), U(rec));
        for (uint8_t i = 0; i < CO_CONFIG_EM_ERR_STATUS_BITS_COUNT / 8U; i++) pf("%x:", U(CO->em->errorStatusBits[i]));
        pf("\n");
    }
    check("boot-up message (id 0x70A, one octet, value 0) seen on the bus", cntBoot == 1U, dpf("%u boot-up frame(s)", cntBoot, 0, 0, 0));
    check("node is operational after boot (startup to operational)", CO_NMT_getInternalState(CO->NMT) == CO_NMT_OPERATIONAL,
          dpf("NMT state %u", (unsigned long)CO_NMT_getInternalState(CO->NMT), 0, 0, 0));
    /* 3. heartbeat period on the board's own clock */
    hbN = 0;
    runMs(2400);
    if (hbN >= 8U) {
        uint32_t span = hbCyc[hbN - 1U] - hbCyc[0];
        uint32_t ms10 = (span / (hbN - 1U)) / 12000UL; /* tenths of a millisecond */
        check("heartbeat period 250 ms, mean of the intervals between heartbeats on the CPU clock", ms10 >= 2480U && ms10 <= 2520U && hbLastState == 5U,
              dpf("%u heartbeats, mean %u.%u ms, state %u", hbN, ms10 / 10U, ms10 % 10U, hbLastState));
        pf("NUM hb_period_tenth_ms=%u\n", U(ms10));
    } else check("heartbeat period", false, dpf("only %u heartbeats", hbN, 0, 0, 0));
    check("heartbeat consumer sees node 10 active", CO_HBconsumer_getState(CO->HBcons, 0) == CO_HBconsumer_ACTIVE,
          dpf("consumer state %u", (unsigned long)CO_HBconsumer_getState(CO->HBcons, 0), 0, 0, 0));
    /* 4. NMT master commands to ourselves */
    (void)CO_NMT_sendCommand(CO->NMT, CO_NMT_ENTER_STOPPED, NODE_ID); runMs(30);
    {
        CO_NMT_internalState_t s = CO_NMT_getInternalState(CO->NMT);
        check("NMT command stop: node state 4 (stopped)", s == CO_NMT_STOPPED, dpf("state %u", (unsigned long)s, 0, 0, 0));
    }
    (void)CO_NMT_sendCommand(CO->NMT, CO_NMT_ENTER_PRE_OPERATIONAL, NODE_ID); runMs(30);
    {
        CO_NMT_internalState_t s = CO_NMT_getInternalState(CO->NMT);
        check("NMT command pre-operational: node state 127", s == CO_NMT_PRE_OPERATIONAL, dpf("state %u", (unsigned long)s, 0, 0, 0));
    }
    (void)CO_NMT_sendCommand(CO->NMT, CO_NMT_ENTER_OPERATIONAL, NODE_ID); runMs(30);
    {
        CO_NMT_internalState_t s = CO_NMT_getInternalState(CO->NMT);
        check("NMT command start: node state 5 (operational)", s == CO_NMT_OPERATIONAL, dpf("state %u", (unsigned long)s, 0, 0, 0));
    }
    flushTrace();
    gTrace = false;
    /* 5. SDO expedited: 1,000 write+read pairs of random u8, u16, u32 values, every value compared */
    {
        uint32_t bad = 0, errs = 0, w;
        statReset();
        uint32_t rdStat[4] = {0,0,0,0};
        for (uint32_t i = 0; i < 1000U; i++) {
            uint32_t v = rnd32();
            uint16_t idx = (uint16_t)(0x2001U + (i % 3U));
            size_t len = (i % 3U == 0U) ? 1U : (i % 3U == 1U) ? 2U : 4U;
            uint8_t wb[4], rb[4]; size_t rl;
            if (len == 1U) v &= 0xFFU; else if (len == 2U) v &= 0xFFFFU;
            for (size_t k = 0; k < len; k++) wb[k] = (uint8_t)((v >> (8U * k)) & 0xFFU);
            uint32_t t0 = micros();
            w = sdoWrite(idx, 0, wb, len);
            uint32_t t1 = micros();
            ab = sdoRead(idx, 0, rb, 4, &rl);
            uint32_t t2 = micros();
            if (w != 0U || ab != 0U) { errs++; continue; }
            statAdd(t2 - t1); rdStat[0] += t1 - t0; rdStat[1]++;
            if (rl != len) { bad++; continue; }
            for (size_t k = 0; k < len; k++) if (rb[k] != wb[k]) { bad++; break; }
        }
        (void)rdStat[2]; (void)rdStat[3];
        check("1000 SDO expedited write+read pairs (u8, u16, u32), every value compared", bad == 0U && errs == 0U,
              dpf("%u of 1000 pairs match, %u transfer errors", 1000U - bad - errs, errs, 0, 0));
        pf("NUM sdo_read_us mean=%u min=%u max=%u n=%u\n", U(stat_n ? stat_sum / stat_n : 0), U(stat_min), U(stat_max), U(stat_n));
        pf("NUM sdo_write_us mean=%u n=%u\n", U(rdStat[1] ? rdStat[0] / rdStat[1] : 0), U(rdStat[1]));
        /* the value in OD_RAM is the last one written; read it natively too */
    }
    ab = sdoRead(0x1017, 0, buf, sizeof buf, &n);
    check("SDO read of 0x1017 (producer heartbeat time, u16 stored natively) returns 250", ab == 0U && n == 2U && CO_getUint16(buf) == 250U,
          dpf("abort %x len %u value %u", ab, n, n == 2U ? CO_getUint16(buf) : 0UL, 0));
    ab = sdoRead(0x1016, 1, buf, sizeof buf, &n);
    check("SDO read of 0x1016:1 (consumer heartbeat time, u32) returns 0x000A03E8", ab == 0U && n == 4U && CO_getUint32(buf) == 0x000A03E8UL,
          dpf("abort %x len %u value %x", ab, n, n == 4U ? CO_getUint32(buf) : 0UL, 0));
    {   /* a write that goes through the stack's own write function for 0x1017 (it decodes the u16 with CO_getUint16) */
        uint8_t w[2] = {0xF4, 0x01}; /* 500 ms */
        uint32_t w1 = sdoWrite(0x1017, 0, w, 2);
        uint32_t r1 = sdoRead(0x1017, 0, buf, sizeof buf, &n);
        bool_t ok = w1 == 0U && r1 == 0U && n == 2U && CO_getUint16(buf) == 500U && OD_PERSIST_COMM.x1017_producerHeartbeatTime == 500U;
        w[0] = 0xFA; w[1] = 0x00;
        (void)sdoWrite(0x1017, 0, w, 2);
        check("SDO write of 0x1017 to 500 ms is accepted and read back; restored to 250 ms", ok && OD_PERSIST_COMM.x1017_producerHeartbeatTime == 250U,
              dpf("write abort %x, read abort %x, value %u", w1, r1, ok ? 500UL : 0UL, 0));
    }
    /* 6. segmented SDO, 200 octets */
    {
        uint8_t blob[200], back[200]; size_t rl = 0;
        for (size_t i = 0; i < 200U; i++) blob[i] = (uint8_t)((rnd32() >> 8) & 0xFFU); /* a bare (uint8_t) cast keeps 16 bits here */
        uint32_t t0 = micros();
        uint32_t w = sdoWrite(0x2010, 0, blob, 200);
        uint32_t t1 = micros();
        ab = sdoRead(0x2010, 0, back, sizeof back, &rl);
        uint32_t t2 = micros();
        bool_t eq = (rl == 200U);
        for (size_t i = 0; eq && i < 200U; i++) if (back[i] != blob[i]) eq = false;
        check("segmented SDO, 200 octet object written and read back, octet for octet", w == 0U && ab == 0U && eq,
              dpf("write %u us, read %u us, abort %x, read length %u", t1 - t0, t2 - t1, w | ab, rl));
        pf("NUM sdo_seg200_us write=%u read=%u\n", U(t1 - t0), U(t2 - t1));
    }
    /* 7. aborts */
    ab = sdoRead(0x5555, 0, buf, sizeof buf, &n);
    check("read of missing object 0x5555 aborts with 0x06020000", ab == 0x06020000UL, dpf("abort %x", ab, 0, 0, 0));
    ab = sdoRead(0x2001, 5, buf, sizeof buf, &n);
    check("read of missing sub-index 0x2001:5 aborts with 0x06090011", ab == 0x06090011UL, dpf("abort %x", ab, 0, 0, 0));
    { uint8_t one[4] = {1, 2, 3, 4}; ab = sdoWrite(0x1000, 0, one, 4); }
    check("write to read-only 0x1000 aborts with 0x06010002", ab == 0x06010002UL, dpf("abort %x", ab, 0, 0, 0));
    /* 8. TPDO1 and RPDO1 round trip: 2 s at 50 ms, counter in 0x2000 goes out as 0x18A and comes back into 0x2004 */
    {
        uint32_t period = 50U, secs = 2000U, last2004 = OD_RAM.x2004_rpdoTarget, seen = 0, ok = 0, base = OD_RAM.x2000_counter;
        uint32_t seq[48];
        tpdoN = 0; cntTpdo = 0;
        uint32_t t0 = millis(), next = t0 + period;
        while (millis() - t0 < secs) {
            coStep();
            if ((int32_t)(millis() - next) >= 0) {
                next += period;
                OD_set_u32(OD_ENTRY_H2000, 0, OD_RAM.x2000_counter + 1U, false);
                OD_requestTPDO(OD_ENTRY_H2000, 0);
            }
            if (OD_RAM.x2004_rpdoTarget != last2004) { last2004 = OD_RAM.x2004_rpdoTarget; if (seen < 48U) seq[seen] = last2004; seen++; }
        }
        runMs(20);
        if (OD_RAM.x2004_rpdoTarget != last2004) { last2004 = OD_RAM.x2004_rpdoTarget; if (seen < 48U) seq[seen] = last2004; seen++; }
        bool_t contig = tpdoN > 1U;
        for (uint32_t i = 0; i < tpdoN; i++) if (tpdoVals[i] != base + 1U + i) contig = false;
        for (uint32_t i = 0; i < seen && i < 48U; i++) if (seq[i] == base + 1U + i) ok++;
        uint32_t brd = tpdoN > 1U ? ((tpdoCyc[tpdoN - 1U] - tpdoCyc[0]) / (tpdoN - 1U)) / 120UL : 0; /* us */
        check("TPDO count at 50 ms for 2 s: 38 to 42 frames, counter values consecutive", tpdoN >= 38U && tpdoN <= 42U && contig,
              dpf("%u TPDOs, values %u..%u, mean period %u us", tpdoN, tpdoN ? tpdoVals[0] : 0UL, tpdoN ? tpdoVals[tpdoN - 1U] : 0UL, brd));
        check("PDO round trip: RPDO1 (0x18A) delivers every TPDO value into 0x2004, in order", seen == tpdoN && ok == seen && seen > 0U && OD_RAM.x2004_rpdoTarget == OD_RAM.x2000_counter,
              dpf("%u of %u values arrived in order, 0x2004=%u", ok, tpdoN, OD_RAM.x2004_rpdoTarget, 0));
        ab = sdoRead(0x2000, 0, buf, sizeof buf, &n);
        check("SDO read of 0x2000 (counter, u32) equals the variable the TPDO sent", ab == 0U && n == 4U && CO_getUint32(buf) == OD_RAM.x2000_counter,
              dpf("SDO %u, variable %u", n == 4U ? CO_getUint32(buf) : 0UL, OD_RAM.x2000_counter, 0, 0));
    }
    /* 9. emergency */
    cntEmcy = 0;
    CO_errorReport(CO->em, CO_EM_GENERIC_ERROR, CO_EMC_GENERIC, 0x12345678UL);
    runMs(100);
    {
        uint16_t code = CO_getUint16(&lastEmcy[0]);
        uint32_t info = CO_getUint32(&lastEmcy[4]);
        check("emergency frame 0x08A: error code 0x1000, register bit 0, info 0x12345678", cntEmcy == 1U && code == 0x1000U && (lastEmcy[2] & 1U) && info == 0x12345678UL,
              dpf("code %x reg %x bit %x info %x", code, lastEmcy[2], lastEmcy[3], info));
    }
    ab = sdoRead(0x1001, 0, buf, sizeof buf, &n);
    check("SDO read of error register 0x1001 shows the generic bit", ab == 0U && n == 1U && (buf[0] & 1U), dpf("abort %x value %x", ab, n ? buf[0] : 0, 0, 0));
    ab = sdoRead(0x1003, 0, buf, sizeof buf, &n);
    {
        uint8_t cnt = (ab == 0U && n == 1U) ? buf[0] : 0;
        uint32_t ab2 = sdoRead(0x1003, 1, buf, sizeof buf, &n);
        check("pre-defined error field 0x1003 holds one entry with code 0x1000", ab == 0U && ab2 == 0U && cnt == 1U && n == 4U && (CO_getUint32(buf) & 0xFFFFUL) == 0x1000UL,
              dpf("count %u entry %x", cnt, ab2 == 0U && n == 4U ? CO_getUint32(buf) : 0UL, 0, 0));
    }
    cntEmcy = 0;
    CO_errorReset(CO->em, CO_EM_GENERIC_ERROR, 0);
    runMs(100);
    check("error reset sends an emergency frame with error code 0 and register 0", cntEmcy == 1U && CO_getUint16(&lastEmcy[0]) == 0U && lastEmcy[2] == 0U,
          dpf("%u frame(s), code %x reg %x", cntEmcy, CO_getUint16(&lastEmcy[0]), lastEmcy[2], 0));
}

/* ------------------------------------------------------------------ main */
int main(void) {
    hw_init();
    gLastCyc = hw_cycles();
    for (volatile unsigned long i = 0; i < 3000000UL; i++) {} /* give the Mac's serial port a moment after reset */
    pf("\nCANopenNode v%u.%u on LAUNCHXL-F2800137, DCAN internal loopback\n", U(CO_VERSION_MAJOR), U(CO_VERSION_MINOR));

    uint32_t heapUsed = 0;
    CO = CO_new(NULL, &heapUsed);
    if (CO == NULL) { pf("FAIL CO_new\n"); for (;;) {} }
    CO_storage_t storage;
    CO_storage_entry_t entries[] = {{.addr = &OD_PERSIST_COMM, .len = sizeof(OD_PERSIST_COMM), .subIndexOD = 2, .attr = CO_storage_cmd | CO_storage_restore, .addrNV = NULL}};
    uint32_t storageErr = 0;
    CO_storageBlank_init(&storage, CO->CANmodule, OD_ENTRY_H1010_storeParameters, OD_ENTRY_H1011_restoreDefaultParameters, entries, 1, &storageErr);
    ext2000.object = NULL; ext2000.read = OD_readOriginal; ext2000.write = OD_writeOriginal;
    OD_extension_init(OD_ENTRY_H2000, &ext2000);

    CO->CANmodule->CANnormal = false;
    CO_CANmodule_disable(CO->CANmodule);
    CO_ReturnError_t err = CO_CANinit(CO, NULL, 500);
    if (err != CO_ERROR_NO) { pf("FAIL CO_CANinit %d\n", D(err)); for (;;) {} }
    uint32_t errInfo = 0;
    err = CO_CANopenInit(CO, NULL, NULL, OD, NULL, CO_NMT_STARTUP_TO_OPERATIONAL | CO_NMT_ERR_ON_ERR_REG | CO_ERR_REG_GENERIC_ERR | CO_ERR_REG_COMMUNICATION,
                         500, 1000, 500, false, NODE_ID, &errInfo);
    if (err != CO_ERROR_NO) { pf("FAIL CO_CANopenInit %d info=%x\n", D(err), U(errInfo)); for (;;) {} }
    err = CO_CANopenInitPDO(CO, CO->em, OD, NODE_ID, &errInfo);
    if (err != CO_ERROR_NO) { pf("FAIL CO_CANopenInitPDO %d info=%x\n", D(err), U(errInfo)); for (;;) {} }
    if (CO_SDOclient_setup(CO->SDOclient, 0x600U + NODE_ID, 0x580U + NODE_ID, NODE_ID) != CO_SDO_RT_ok_communicationEnd) { pf("FAIL SDO client setup\n"); for (;;) {} }
    CO_CANsetNormalMode(CO->CANmodule);
    lastUs = micros();
    pf("READY node=%u hb_ms=%u tpdo=0x%x octets_in_stack_objects=%u\n", U(NODE_ID), U(OD_PERSIST_COMM.x1017_producerHeartbeatTime), U(0x180U + NODE_ID), U(heapUsed));

    runChecks();

    pf("CANOPEN CHECK: %s  (%u checks passed, %u failed)\n", fails == 0U ? "PASS" : "FAIL", U(passes), U(fails));
    if (fails == 0U) hw_led(1);
    uint32_t nextIdle = millis() + 2000U;
    for (;;) {
        coStep();
        if ((int32_t)(millis() - nextIdle) >= 0) { nextIdle += 2000U; pf("IDLE t=%u hb=%u nmt=%u\n", U(millis()), U(cntHb), U(CO_NMT_getInternalState(CO->NMT))); }
    }
}
