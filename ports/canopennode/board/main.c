/*
 * CANopenNode on the LP-MSPM0G3519: one image with a CANopen device (heartbeat producer, TPDO1 counter, SDO server) and, on the
 * same stack, an SDO client and heartbeat consumer for node 10. The MCAN controller is in internal loopback, so every frame the
 * node sends comes back to it. UART0 (the probe's serial port, 115200 8N1) prints one line per CAN event and takes commands.
 */
#include <stdarg.h>
#include <string.h>
#include "ti_msp_dl_config.h"
#include "CANopen.h"
#include "OD.h"
#include "CO_storageBlank.h"

#define NODE_ID 10U
#define SDO_TIMEOUT_MS 1000U

/* ------------------------------------------------------------------ time */
static volatile uint32_t gMs;
void SysTick_Handler(void) { (void)SysTick->CTRL; gMs++; }
static uint32_t micros(void) {
    uint32_t pm = __get_PRIMASK();
    __disable_irq();
    uint32_t ms = gMs, v = SysTick->VAL;
    if (SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) { ms++; v = SysTick->VAL; }
    if (pm == 0U) __enable_irq();
    return ms * 1000U + (31999U - v) / 32U;
}
static uint32_t millis(void) { return micros() / 1000U; }

/* ------------------------------------------------------------------ console */
#define RXQ 256U
static volatile uint8_t rxq[RXQ];
static volatile uint32_t rxh, rxt;
void UART_0_INST_IRQHandler(void) {
    if (DL_UART_Main_getPendingInterrupt(UART_0_INST) == DL_UART_MAIN_IIDX_RX) {
        while (!DL_UART_Main_isRXFIFOEmpty(UART_0_INST)) {
            uint8_t c = DL_UART_Main_receiveData(UART_0_INST);
            uint32_t n = (rxh + 1U) % RXQ;
            if (n != rxt) { rxq[rxh] = c; rxh = n; }
        }
    }
}
static void putc_(char c) { DL_UART_Main_transmitDataBlocking(UART_0_INST, (uint8_t)c); }
static void puts_(const char* s) { while (*s) putc_(*s++); }
static void putu(uint32_t v, unsigned width, char pad, unsigned base, bool upper) {
    char b[12]; unsigned n = 0;
    do { unsigned d = v % base; b[n++] = (char)(d < 10 ? '0' + d : (upper ? 'A' : 'a') + d - 10); v /= base; } while (v);
    while (n < width) b[n++] = pad;
    while (n) putc_(b[--n]);
}
/* tiny printf: %u %d %x %X %s %c with optional 0 and width; no floating point */
static void pf(const char* f, ...) {
    va_list ap; va_start(ap, f);
    for (; *f; f++) {
        if (*f != '%') { putc_(*f); continue; }
        f++;
        char pad = ' '; unsigned w = 0;
        if (*f == '0') { pad = '0'; f++; }
        while (*f >= '0' && *f <= '9') w = w * 10U + (unsigned)(*f++ - '0');
        switch (*f) {
            case 'u': putu(va_arg(ap, uint32_t), w, pad, 10, false); break;
            case 'd': { int32_t v = va_arg(ap, int32_t); if (v < 0) { putc_('-'); v = -v; } putu((uint32_t)v, w, pad, 10, false); break; }
            case 'x': putu(va_arg(ap, uint32_t), w, pad, 16, false); break;
            case 'X': putu(va_arg(ap, uint32_t), w, pad, 16, true); break;
            case 's': puts_(va_arg(ap, const char*)); break;
            case 'c': putc_((char)va_arg(ap, int)); break;
            default: putc_(*f); break;
        }
    }
    va_end(ap);
}

/* ------------------------------------------------------------------ CAN event trace (filled in the CAN interrupt) */
typedef struct { uint32_t ms; uint16_t id; uint8_t dlc, fd; uint8_t d[8]; } ev_t;
#define EVN 64U
static ev_t evq[EVN];
static volatile uint32_t evh, evt, evDrop;
static volatile uint32_t gLog = 1;

/* frame benchmark state */
#define BENCH_ID 0x7F0U
static volatile uint32_t bRx, bBad;

static void evPush(uint32_t id, uint8_t dlc, const uint8_t* d, bool fd) {
    uint32_t n = (evh + 1U) % EVN;
    if (n == evt) { evDrop++; return; }
    ev_t* e = &evq[evh];
    e->ms = gMs; e->id = (uint16_t)id; e->dlc = dlc; e->fd = fd;
    for (uint8_t i = 0; i < 8U; i++) e->d[i] = (i < dlc) ? d[i] : 0U;
    evh = n;
}
bool app_canRxHook(uint32_t id, uint8_t dlc, const uint8_t* d, bool fd, bool rtr) {
    (void)rtr;
    if (id == BENCH_ID) {
        uint32_t seq = (uint32_t)d[0] | ((uint32_t)d[1] << 8) | ((uint32_t)d[2] << 16) | ((uint32_t)d[3] << 24);
        bool ok = seq == bRx && (dlc < 8U || (d[4] == (uint8_t)~d[0] && d[7] == (uint8_t)~d[3]));
        if (!ok) bBad++;
        bRx++;
        return true;
    }
    if (gLog) evPush(id, dlc, d, fd);
    return false;
}
static void evFlush(void) {
    while (evt != evh) {
        ev_t e = evq[evt];
        evt = (evt + 1U) % EVN;
        uint32_t id = e.id;
        if (id >= 0x700U && id <= 0x77FU && e.dlc == 1U) {
            if (e.d[0] == 0U) pf("BOOT t=%u node=%u\n", e.ms, id - 0x700U);
            else pf("HB t=%u node=%u s=%u\n", e.ms, id - 0x700U, e.d[0]);
        } else if (id >= 0x180U && id <= 0x1FFU) {
            uint32_t v = (uint32_t)e.d[0] | ((uint32_t)e.d[1] << 8) | ((uint32_t)e.d[2] << 16) | ((uint32_t)e.d[3] << 24);
            pf("TPDO t=%u node=%u n=%u\n", e.ms, id - 0x180U, v);
        } else if (id == 0U) {
            pf("NMT t=%u cmd=%u node=%u\n", e.ms, e.d[0], e.d[1]);
        } else if (id >= 0x80U && id <= 0xFFU) {
            pf("EMCY t=%u node=%u code=%02X%02X reg=%02X\n", e.ms, id - 0x80U, e.d[1], e.d[0], e.d[2]);
        } else if (gLog >= 2U) {
            pf("CAN t=%u id=%03X dlc=%u data=", e.ms, id, e.dlc);
            for (uint8_t i = 0; i < e.dlc; i++) pf("%02X", e.d[i]);
            putc_('\n');
        }
    }
    static uint32_t dropReported;
    if (evDrop != dropReported) { pf("EVLOST n=%u\n", evDrop - dropReported); dropReported = evDrop; }
}

/* ------------------------------------------------------------------ CANopen glue */
static CO_t* CO;
static volatile CO_NMT_reset_cmd_t gReset = CO_RESET_NOT;
static uint32_t lastUs;
static OD_extension_t ext2000;
static uint32_t tpdoPeriodMs;       /* 0: no TPDO events */
static uint32_t tpdoNextMs;

static void coStep(void) {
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
static void onNmtChanged(CO_NMT_internalState_t s) { uint8_t d = (uint8_t)s; pf("STATE t=%u s=%u\n", gMs, d); }
static void onHbStarted(uint8_t node, uint8_t idx, void* o) { (void)idx; (void)o; pf("HBCONS t=%u node=%u started\n", gMs, node); }
static void onHbTimeout(uint8_t node, uint8_t idx, void* o) { (void)idx; (void)o; pf("HBCONS t=%u node=%u timeout\n", gMs, node); }

/* One SDO transfer, blocking; the stack keeps running while it waits. Returns 0 on success, else the abort code (or 1 for local failure). */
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
    (void)ind;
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

/* ------------------------------------------------------------------ commands */
static uint32_t hexv(char c) { return c >= '0' && c <= '9' ? (uint32_t)(c - '0') : c >= 'a' && c <= 'f' ? (uint32_t)(c - 'a' + 10) : c >= 'A' && c <= 'F' ? (uint32_t)(c - 'A' + 10) : 99U; }
static bool parseHex(const char** p, uint32_t* out) {
    const char* s = *p; while (*s == ' ') s++;
    uint32_t v = 0; bool any = false;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    while (hexv(*s) < 16U) { v = v * 16U + hexv(*s++); any = true; }
    *p = s; *out = v; return any;
}
static bool parseDec(const char** p, uint32_t* out) {
    const char* s = *p; while (*s == ' ') s++;
    uint32_t v = 0; bool any = false;
    while (*s >= '0' && *s <= '9') { v = v * 10U + (uint32_t)(*s++ - '0'); any = true; }
    *p = s; *out = v; return any;
}
static void nmtCommand(const char* a) {
    CO_NMT_command_t cmd;
    if (!strncmp(a, "start", 5)) cmd = CO_NMT_ENTER_OPERATIONAL;
    else if (!strncmp(a, "stop", 4)) cmd = CO_NMT_ENTER_STOPPED;
    else if (!strncmp(a, "pre", 3)) cmd = CO_NMT_ENTER_PRE_OPERATIONAL;
    else if (!strncmp(a, "rnode", 5)) cmd = CO_NMT_RESET_NODE;
    else if (!strncmp(a, "rcomm", 5)) cmd = CO_NMT_RESET_COMMUNICATION;
    else { pf("ERR nmt start|stop|pre|rcomm|rnode\n"); return; }
    CO_ReturnError_t e = CO_NMT_sendCommand(CO->NMT, cmd, NODE_ID);
    pf("NMTCMD cmd=%u err=%d\n", (uint32_t)cmd, (int32_t)e);
}
static void cmdRead(const char* a) {
    uint32_t idx, sub;
    if (!parseHex(&a, &idx) || !parseHex(&a, &sub)) { pf("ERR rd <index hex> <sub hex>\n"); return; }
    static uint8_t buf[256]; size_t n;
    uint32_t t0 = micros();
    uint32_t ab = sdoRead((uint16_t)idx, (uint8_t)sub, buf, sizeof buf, &n);
    uint32_t us = micros() - t0;
    if (ab) { pf("ABORT %04X %02X code=%08X us=%u\n", idx, sub, ab, us); return; }
    pf("RD %04X %02X len=%u us=%u data=", idx, sub, (uint32_t)n, us);
    for (size_t i = 0; i < n; i++) pf("%02X", buf[i]);
    putc_('\n');
}
static void cmdWrite(const char* a) {
    uint32_t idx, sub;
    if (!parseHex(&a, &idx) || !parseHex(&a, &sub)) { pf("ERR wr <index hex> <sub hex> <data hex>\n"); return; }
    while (*a == ' ') a++;
    static uint8_t buf[256]; size_t n = 0;
    while (hexv(a[0]) < 16U && hexv(a[1]) < 16U && n < sizeof buf) { buf[n++] = (uint8_t)(hexv(a[0]) * 16U + hexv(a[1])); a += 2; }
    uint32_t t0 = micros();
    uint32_t ab = sdoWrite((uint16_t)idx, (uint8_t)sub, buf, n);
    uint32_t us = micros() - t0;
    if (ab) pf("ABORT %04X %02X code=%08X us=%u\n", idx, sub, ab, us);
    else pf("WR %04X %02X len=%u us=%u ok\n", idx, sub, (uint32_t)n, us);
}
/* rtt r|w <n>: n expedited SDO transfers of 0x2003:0, round-trip time of each in microseconds */
static void cmdRtt(const char* a) {
    while (*a == ' ') a++;
    char op = *a++; uint32_t n;
    if ((op != 'r' && op != 'w') || !parseDec(&a, &n) || n == 0U) { pf("ERR rtt r|w <n>\n"); return; }
    uint32_t mn = 0xFFFFFFFFU, mx = 0, sum = 0, err = 0; uint8_t b[4]; size_t l;
    uint32_t saved = gLog; gLog = 0;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t t0 = micros(), ab;
        if (op == 'r') ab = sdoRead(0x2003, 0, b, 4, &l);
        else { b[0] = (uint8_t)i; b[1] = (uint8_t)(i >> 8); b[2] = 0x5A; b[3] = 0xA5; ab = sdoWrite(0x2003, 0, b, 4); }
        uint32_t us = micros() - t0;
        if (ab) { err++; continue; }
        if (us < mn) mn = us;
        if (us > mx) mx = us;
        sum += us;
    }
    gLog = saved; evt = evh;
    pf("RTT op=%c n=%u err=%u min=%u mean=%u max=%u\n", op, n, err, mn, (n - err) ? sum / (n - err) : 0U, mx);
}
/* bench <nominal kbit/s> <data kbit/s, 0 = classic> <frames> [len]: raw 8 byte frames, back to back, counted on the way back */
static void cmdBench(const char* a) {
    uint32_t nom, dat, n, len = 8;
    if (!parseDec(&a, &nom) || !parseDec(&a, &dat) || !parseDec(&a, &n) || n == 0U) { pf("ERR bench <nom kbps> <data kbps> <frames> [len]\n"); return; }
    parseDec(&a, &len); if (len > 8U) len = 8U;
    uint32_t saved = gLog; gLog = 0;
    if (CO_CAN_setRates(nom, dat) != 0) { pf("BENCH nom=%u data=%u refused\n", nom, dat); gLog = saved; return; }
    bRx = 0; bBad = 0;
    bool fd = dat != 0U;
    uint32_t t0 = micros(), sent = 0, timeout = 0;
    uint8_t d[8];
    while (sent < n && !timeout) {
        d[0] = (uint8_t)sent; d[1] = (uint8_t)(sent >> 8); d[2] = (uint8_t)(sent >> 16); d[3] = (uint8_t)(sent >> 24);
        d[4] = (uint8_t)~d[0]; d[5] = 0x55; d[6] = 0xAA; d[7] = (uint8_t)~d[3];
        if (CO_CAN_sendRaw(BENCH_ID, d, (uint8_t)len, fd)) sent++;
        else if (micros() - t0 > 5000000U) timeout = 1;
    }
    while (bRx < sent && micros() - t0 < 6000000U) {}
    uint32_t us = micros() - t0;
    pf("BENCH nom=%u data=%u fd=%u len=%u sent=%u rx=%u bad=%u us=%u fps=%u\n", nom, dat, (uint32_t)fd, len, sent, bRx, bBad, us, us ? (uint32_t)(((uint64_t)bRx * 1000000ULL) / us) : 0U);
    CO_CAN_setRates(500, 0);
    gLog = saved; evt = evh;
    lastUs = micros();
}
static void cmdInfo(void) {
    pf("INFO node=%u t=%u nmt=%u hbcons=%u counter=%u rate=%u log=%u evlost=%u\n", NODE_ID, millis(), (uint32_t)CO_NMT_getInternalState(CO->NMT),
       (uint32_t)CO_HBconsumer_getState(CO->HBcons, 0), OD_RAM.x2000_counter, tpdoPeriodMs, gLog, evDrop);
}
static void command(char* line) {
    if (!strncmp(line, "ping", 4)) pf("PONG t=%u\n", millis());
    else if (!strncmp(line, "info", 4)) cmdInfo();
    else if (!strncmp(line, "log ", 4)) { gLog = (uint32_t)(line[4] - '0'); pf("LOG %u\n", gLog); }
    else if (!strncmp(line, "nmt ", 4)) nmtCommand(line + 4);
    else if (!strncmp(line, "rd ", 3)) cmdRead(line + 3);
    else if (!strncmp(line, "wr ", 3)) cmdWrite(line + 3);
    else if (!strncmp(line, "rtt ", 4)) cmdRtt(line + 4);
    else if (!strncmp(line, "bench ", 6)) cmdBench(line + 6);
    else if (!strncmp(line, "rate ", 5)) {
        const char* a = line + 5; uint32_t v;
        if (parseDec(&a, &v)) { tpdoPeriodMs = v; tpdoNextMs = millis() + v; pf("RATE ms=%u\n", v); } else pf("ERR rate <ms>\n");
    }
    else if (!strncmp(line, "raw ", 4)) {
        const char* a = line + 4; uint32_t id; uint8_t d[8]; uint8_t n = 0;
        if (!parseHex(&a, &id)) { pf("ERR raw <id hex> <data hex>\n"); return; }
        while (*a == ' ') a++;
        while (hexv(a[0]) < 16U && hexv(a[1]) < 16U && n < 8U) { d[n++] = (uint8_t)(hexv(a[0]) * 16U + hexv(a[1])); a += 2; }
        pf("RAW id=%03X n=%u ok=%u\n", id, n, (uint32_t)CO_CAN_sendRaw(id, d, n, false));
    }
    else if (!strncmp(line, "reboot", 6)) { pf("REBOOT\n"); DL_SYSCTL_resetDevice(DL_SYSCTL_RESET_SYSRST); }
    else if (!strncmp(line, "help", 4)) pf("CMDS ping info log <0-2> nmt start|stop|pre|rcomm|rnode rd <idx> <sub> wr <idx> <sub> <hex> rtt r|w <n> bench <nom> <data> <n> rate <ms> reboot\n");
    else if (line[0]) pf("ERR unknown command\n");
}
static void pollConsole(void) {
    static char line[560]; static uint32_t n;
    while (rxt != rxh) {
        char c = (char)rxq[rxt]; rxt = (rxt + 1U) % RXQ;
        if (c == '\r') continue;
        if (c == '\n') { line[n] = 0; n = 0; command(line); }
        else if (n < sizeof line - 1U) line[n++] = c;
    }
}

/* ------------------------------------------------------------------ main */
int main(void) {
    SYSCFG_DL_init();
    SysTick_Config(32000U);
    NVIC_EnableIRQ(UART_0_INST_INT_IRQN);
    pf("\nCANopenNode v%u.%u on LP-MSPM0G3519, MCAN internal loopback\n", (uint32_t)CO_VERSION_MAJOR, (uint32_t)CO_VERSION_MINOR);

    uint32_t heapUsed = 0;
    CO = CO_new(NULL, &heapUsed);
    if (CO == NULL) { pf("FAIL CO_new\n"); for (;;) {} }
    CO_storage_t storage;
    CO_storage_entry_t entries[] = {{.addr = &OD_PERSIST_COMM, .len = sizeof(OD_PERSIST_COMM), .subIndexOD = 2, .attr = CO_storage_cmd | CO_storage_restore, .addrNV = NULL}};
    uint32_t storageErr = 0;
    CO_storageBlank_init(&storage, CO->CANmodule, OD_ENTRY_H1010_storeParameters, OD_ENTRY_H1011_restoreDefaultParameters, entries, 1, &storageErr);
    ext2000.object = NULL; ext2000.read = OD_readOriginal; ext2000.write = OD_writeOriginal;
    OD_extension_init(OD_ENTRY_H2000, &ext2000);

    for (;;) {
        gReset = CO_RESET_NOT;
        CO->CANmodule->CANnormal = false;
        CO_CANmodule_disable(CO->CANmodule);
        CO_ReturnError_t err = CO_CANinit(CO, NULL, 500);
        if (err != CO_ERROR_NO) { pf("FAIL CO_CANinit %d\n", (int32_t)err); for (;;) {} }
        uint32_t errInfo = 0;
        err = CO_CANopenInit(CO, NULL, NULL, OD, NULL, CO_NMT_STARTUP_TO_OPERATIONAL | CO_NMT_ERR_ON_ERR_REG | CO_ERR_REG_GENERIC_ERR | CO_ERR_REG_COMMUNICATION,
                             500, 1000, 500, false, NODE_ID, &errInfo);
        if (err != CO_ERROR_NO) { pf("FAIL CO_CANopenInit %d info=%X\n", (int32_t)err, errInfo); for (;;) {} }
        err = CO_CANopenInitPDO(CO, CO->em, OD, NODE_ID, &errInfo);
        if (err != CO_ERROR_NO) { pf("FAIL CO_CANopenInitPDO %d info=%X\n", (int32_t)err, errInfo); for (;;) {} }
        if (CO_SDOclient_setup(CO->SDOclient, 0x600U + NODE_ID, 0x580U + NODE_ID, NODE_ID) != CO_SDO_RT_ok_communicationEnd) { pf("FAIL SDO client setup\n"); for (;;) {} }
        CO_NMT_initCallbackChanged(CO->NMT, onNmtChanged);
        CO_HBconsumer_initCallbackHeartbeatStarted(CO->HBcons, 0, NULL, onHbStarted);
        CO_HBconsumer_initCallbackTimeout(CO->HBcons, 0, NULL, onHbTimeout);
        CO_CANsetNormalMode(CO->CANmodule);
        lastUs = micros();
        pf("READY t=%u node=%u hb_ms=%u tpdo=0x%03X bytes_obj=%u\n", millis(), NODE_ID, OD_PERSIST_COMM.x1017_producerHeartbeatTime, 0x180U + NODE_ID, heapUsed);

        while (gReset == CO_RESET_NOT) {
            coStep();
            if (tpdoPeriodMs != 0U && (int32_t)(millis() - tpdoNextMs) >= 0) {
                tpdoNextMs += tpdoPeriodMs;
                if ((int32_t)(millis() - tpdoNextMs) >= 0) tpdoNextMs = millis() + tpdoPeriodMs;
                if (CO_NMT_getInternalState(CO->NMT) == CO_NMT_OPERATIONAL) {
                    OD_set_u32(OD_ENTRY_H2000, 0, OD_RAM.x2000_counter + 1U, false);
                    OD_requestTPDO(OD_ENTRY_H2000, 0); /* event driven TPDO1 sends the new value */
                    DL_GPIO_togglePins(GPIO_LEDS_PORT, GPIO_LEDS_USER_LED_1_PIN);
                }
            }
            pollConsole();
            evFlush();
        }
        if (gReset == CO_RESET_APP) DL_SYSCTL_resetDevice(DL_SYSCTL_RESET_SYSRST);
        if (gReset == CO_RESET_QUIT) for (;;) {}
        pf("COMMRESET t=%u\n", millis());
    }
}
