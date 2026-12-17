/*
 * nanoMODBUS on the LP-AM13E230: one image with a Modbus RTU server (unit 0x11) and a client, self-checking, stock library source.
 * Transports (every check line names the one it used):
 *   uart : UC1 in internal loopback (DL_UART_enableLoopbackMode, set by the SysConfig code): the client's request octets go through the UC1
 *          transmitter and come back out of its receiver; the server reads them, writes the reply through the same transmitter and the client
 *          reads it from the same receiver. No wire. The two roles take turns (the client's read call runs the server first).
 *   pipe : the same glue with the UART left out: octets are copied into the same in-memory ring.
 * The console is UC4 (the probe's serial port). No interrupts. The time base is SysTick (24 bits down, CPU clock, no interrupt).
 */
#include <limits.h>
#include <stdarg.h>
#include <string.h>
#include "device.h"
#include "ti_sdk_dl_config.h"
#include "nanomodbus.h"
#include "vectors.h"

#define NCOIL 2000U
#define NREG 512U
#define CYC_PER_US (CPUCLK_FREQ_HZ / 1000000U)
/* baud actually made by the divisor SysConfig wrote: 16x oversampling, divisor = IBRD + FBRD/64 */
#define BUS_BAUD ((unsigned long)(((unsigned long long)UART_BUS_INST_FREQUENCY * 4ULL) / (UART_BUS_IBRD_100_MHZ_115200_BAUD * 64ULL + UART_BUS_FBRD_100_MHZ_115200_BAUD)))

/* ------------------------------------------------------------------ hardware */
static void putc_(char c) { while (DL_UART_isTXFIFOFull(UART_0_INST)) {} DL_UART_transmitData(UART_0_INST, (uint8_t)c); }
static void puts_(const char* s) { while (*s) putc_(*s++); }
static void tick_init(void) { SysTick->LOAD = 0x00FFFFFFU; SysTick->VAL = 0U; SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk; }
static uint32_t tick_now(void) { return SysTick->VAL & 0x00FFFFFFU; }
static uint32_t tick_since(uint32_t t0) { return (t0 - tick_now()) & 0x00FFFFFFU; }   /* cycles, valid below 83.9 ms at 200 MHz */

static unsigned long g_tx, g_rx, g_err;
static void bus_uart_init(void) { g_tx = g_rx = g_err = 0; }
/* Sends n octets through the UC1 transmitter, collects what its receiver gets (draining while sending), returns the count received. */
static unsigned uart_xfer(const uint8_t* tx, unsigned n, uint8_t* rx) {
    unsigned sent = 0, got = 0;
    uint32_t t0 = tick_now(), elapsed = 0;
    const uint32_t errmask = DL_UART_INTERRUPT_OVERRUN_ERROR | DL_UART_INTERRUPT_BREAK_ERROR | DL_UART_INTERRUPT_PARITY_ERROR | DL_UART_INTERRUPT_FRAMING_ERROR | DL_UART_INTERRUPT_NOISE_ERROR;
    while (got < n) {
        uint32_t e;
        if (sent < n && !DL_UART_isTXFIFOFull(UART_BUS_INST)) { DL_UART_transmitData(UART_BUS_INST, tx[sent]); sent++; }
        e = DL_UART_getRawInterruptStatus(UART_BUS_INST, errmask);
        if (e) { g_err++; DL_UART_clearInterruptStatus(UART_BUS_INST, e); }
        while (!DL_UART_isRXFIFOEmpty(UART_BUS_INST) && got < n) rx[got++] = DL_UART_receiveData(UART_BUS_INST);
        elapsed = tick_since(t0);
        if (elapsed > 12000000U) break;   /* 60 ms at 200 MHz, longer than the 22 ms a 255 octet frame takes: give up, the caller sees a short count */
    }
    g_tx += sent; g_rx += got;
    return got;
}

/* ------------------------------------------------------------------ console formatting */
static void putu(unsigned long v, unsigned width, char pad, unsigned base) {
    char b[12]; unsigned n = 0;
    do { unsigned d = (unsigned)(v % base); b[n++] = (char)(d < 10 ? '0' + d : 'A' + d - 10); v /= base; } while (v);
    while (n < width) b[n++] = pad;
    while (n) putc_(b[--n]);
}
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
            default: putc_(*f); break;
        }
    }
    va_end(ap);
}
#define U(x) ((unsigned long)(x))
#define D(x) ((long)(x))

/* ------------------------------------------------------------------ check bookkeeping */
static unsigned nPass, nFail;
static const char* tr = "-";   /* transport name in every check line */
static void chk(const char* name, int ok) {
    if (ok) nPass++; else nFail++;
    pf("%s [%s] %s\n", ok ? "ok  " : "FAIL", tr, name);
}
static void chkv(const char* name, int ok, unsigned long a, unsigned long b) {
    if (ok) nPass++; else nFail++;
    pf("%s [%s] %s: got %x expected %x\n", ok ? "ok  " : "FAIL", tr, name, a, b);
}

/* ------------------------------------------------------------------ the data model (same formulas as host/gen_vectors.py) */
#define H0(i)  ((uint16_t)((0x1234U + (unsigned)(i) * 0x0407U) & 0xFFFFU))
#define IR0(i) ((uint16_t)((0xA5C3U + (unsigned)(i) * 0x1357U) & 0xFFFFU))
#define DI0(k) ((unsigned)(((k) % 3U == 0U) ^ ((k) % 5U == 1U)))
#define CO0(k) ((unsigned)(((k) % 4U) == 1U))
static nmbs_bitfield t_coil, t_di;
static uint16_t t_hold[NREG], t_in[NREG], t_file[128];
static void tables_init(void) {
    unsigned i;
    memset(t_coil, 0, sizeof(t_coil)); memset(t_di, 0, sizeof(t_di));
    for (i = 0; i < NCOIL; i++) { nmbs_bitfield_write(t_coil, i, CO0(i)); nmbs_bitfield_write(t_di, i, DI0(i)); }
    for (i = 0; i < NREG; i++) { t_hold[i] = H0(i); t_in[i] = IR0(i); }
    for (i = 0; i < 128U; i++) t_file[i] = (uint16_t)(0x5000U + i);
}

static nmbs_error cb_read_bits(const nmbs_bitfield src, uint16_t a, uint16_t q, nmbs_bitfield out) {
    unsigned k;
    if ((unsigned long)a + q > NCOIL) return NMBS_EXCEPTION_ILLEGAL_DATA_ADDRESS;
    for (k = 0; k < q; k++) nmbs_bitfield_write(out, k, nmbs_bitfield_read(src, a + k) ? 1U : 0U);
    return NMBS_ERROR_NONE;
}
static nmbs_error cb_read_coils(uint16_t a, uint16_t q, nmbs_bitfield out, uint8_t u, void* arg) { (void)u; (void)arg; return cb_read_bits(t_coil, a, q, out); }
static nmbs_error cb_read_di(uint16_t a, uint16_t q, nmbs_bitfield out, uint8_t u, void* arg) { (void)u; (void)arg; return cb_read_bits(t_di, a, q, out); }
static nmbs_error cb_read_hold(uint16_t a, uint16_t q, uint16_t* r, uint8_t u, void* arg) {
    unsigned k; (void)u; (void)arg;
    if ((unsigned long)a + q > NREG) return NMBS_EXCEPTION_ILLEGAL_DATA_ADDRESS;
    for (k = 0; k < q; k++) r[k] = t_hold[a + k];
    return NMBS_ERROR_NONE;
}
static nmbs_error cb_read_in(uint16_t a, uint16_t q, uint16_t* r, uint8_t u, void* arg) {
    unsigned k; (void)u; (void)arg;
    if ((unsigned long)a + q > NREG) return NMBS_EXCEPTION_ILLEGAL_DATA_ADDRESS;
    for (k = 0; k < q; k++) r[k] = t_in[a + k];
    return NMBS_ERROR_NONE;
}
static nmbs_error cb_write_coil(uint16_t a, bool v, uint8_t u, void* arg) {
    (void)u; (void)arg;
    if (a >= NCOIL) return NMBS_EXCEPTION_ILLEGAL_DATA_ADDRESS;
    nmbs_bitfield_write(t_coil, a, v ? 1U : 0U);
    return NMBS_ERROR_NONE;
}
static nmbs_error cb_write_reg(uint16_t a, uint16_t v, uint8_t u, void* arg) {
    (void)u; (void)arg;
    if (a >= NREG) return NMBS_EXCEPTION_ILLEGAL_DATA_ADDRESS;
    t_hold[a] = v;
    return NMBS_ERROR_NONE;
}
static nmbs_error cb_write_coils(uint16_t a, uint16_t q, const nmbs_bitfield c, uint8_t u, void* arg) {
    unsigned k; (void)u; (void)arg;
    if ((unsigned long)a + q > NCOIL) return NMBS_EXCEPTION_ILLEGAL_DATA_ADDRESS;
    for (k = 0; k < q; k++) nmbs_bitfield_write(t_coil, a + k, nmbs_bitfield_read(c, k) ? 1U : 0U);
    return NMBS_ERROR_NONE;
}
static nmbs_error cb_write_regs(uint16_t a, uint16_t q, const uint16_t* r, uint8_t u, void* arg) {
    unsigned k; (void)u; (void)arg;
    if ((unsigned long)a + q > NREG) return NMBS_EXCEPTION_ILLEGAL_DATA_ADDRESS;
    for (k = 0; k < q; k++) t_hold[a + k] = r[k];
    return NMBS_ERROR_NONE;
}
static nmbs_error cb_read_file(uint16_t file, uint16_t rec, uint16_t* r, uint16_t n, uint8_t u, void* arg) {
    unsigned k; (void)u; (void)arg;
    if (file != 4U || (unsigned long)rec + n > 128UL) return NMBS_EXCEPTION_ILLEGAL_DATA_ADDRESS;
    for (k = 0; k < n; k++) r[k] = t_file[rec + k];
    return NMBS_ERROR_NONE;
}
static nmbs_error cb_write_file(uint16_t file, uint16_t rec, const uint16_t* r, uint16_t n, uint8_t u, void* arg) {
    unsigned k; (void)u; (void)arg;
    if (file != 4U || (unsigned long)rec + n > 128UL) return NMBS_EXCEPTION_ILLEGAL_DATA_ADDRESS;
    for (k = 0; k < n; k++) t_file[rec + k] = r[k];
    return NMBS_ERROR_NONE;
}

/* ------------------------------------------------------------------ the bus: one ring, two roles taking turns */
#define RING 640U
static uint8_t ring[RING];
static unsigned rh, rn;               /* head index, octets held */
static int g_uart;                    /* 1: octets go through UC1, 0: straight into the ring */
static int g_pending;                 /* the client wrote, the server has not looked yet */
static nmbs_t cli, srv;
static nmbs_error g_srv_err;
#define ROLE_CLIENT 1
#define ROLE_SERVER 2

static void ring_push(uint8_t b) { if (rn < RING) { ring[(rh + rn) % RING] = b; rn++; } }
static void pump_server(void) { g_pending = 0; g_srv_err = nmbs_server_poll(&srv); }

static int32_t bus_write(const uint8_t* buf, uint16_t count, int32_t to, void* arg) {
    static uint8_t rx[300];
    unsigned i, got;
    (void)to;
    if (g_uart) {
        got = uart_xfer(buf, count, rx);
        for (i = 0; i < got; i++) ring_push(rx[i]);
    } else {
        for (i = 0; i < count; i++) ring_push(buf[i]);
    }
    if ((unsigned long)arg == ROLE_CLIENT) g_pending = 1;
    return (int32_t)count;
}
static int32_t bus_read(uint8_t* buf, uint16_t count, int32_t to, void* arg) {
    uint16_t n = 0;
    if ((unsigned long)arg == ROLE_CLIENT && g_pending) pump_server();
    while (n < count && rn > 0U) { buf[n++] = ring[rh]; rh = (rh + 1U) % RING; rn--; }
    if (n < count && to > 0) {            /* nothing more is coming; wait the timeout out the way a real port would */
        int32_t ms;
        for (ms = 0; ms < to; ms++) { uint32_t t0 = tick_now(); while (tick_since(t0) < 1000U * CYC_PER_US) {} }
    }
    return (int32_t)n;
}
static void bus_flush_client(nmbs_t* nm, void* arg) {
    (void)nm; (void)arg;
    if (g_pending) pump_server();
    rn = 0; rh = 0;
}
static void bus_clear(void) { rn = 0; rh = 0; g_pending = 0; }

/* One raw frame: client side writes it, server is polled, everything the server answered is returned in rsp. */
static unsigned raw_xfer(const uint8_t* req, unsigned n, uint8_t* rsp) {
    unsigned m = 0;
    bus_clear();
    bus_write(req, (uint16_t)n, 0, (void*)ROLE_CLIENT);
    pump_server();
    while (rn > 0U) { rsp[m++] = ring[rh]; rh = (rh + 1U) % RING; rn--; }
    return m;
}
static uint8_t rspbuf[300];
static int same(const uint8_t* a, const uint8_t* b, unsigned n) { unsigned i; for (i = 0; i < n; i++) if (a[i] != b[i]) return 0; return 1; }
static unsigned first_diff(const uint8_t* a, const uint8_t* b, unsigned n) { unsigned i; for (i = 0; i < n; i++) if (a[i] != b[i]) return i; return n; }

/* ------------------------------------------------------------------ checks */
static nmbs_bitfield bfA, bfB;
static uint16_t regA[256], regB[256];
static int bits_equal(const nmbs_bitfield a, const nmbs_bitfield b, unsigned n) {
    unsigned k; for (k = 0; k < n; k++) if (nmbs_bitfield_read(a, k) != nmbs_bitfield_read(b, k)) return 0; return 1;
}
static int regs_equal(const uint16_t* a, const uint16_t* b, unsigned n) { unsigned k; for (k = 0; k < n; k++) if (a[k] != b[k]) return 0; return 1; }

static void run_vectors(void) {
    unsigned i, m;
    for (i = 0; i < VEC_COUNT; i++) {
        m = raw_xfer(vec[i].req, vec[i].reqn, rspbuf);
        if (m == vec[i].rspn && same(rspbuf, vec[i].rsp, m)) chk(vec[i].name, 1);
        else {
            unsigned d = first_diff(rspbuf, vec[i].rsp, m < vec[i].rspn ? m : vec[i].rspn);
            chk(vec[i].name, 0);
            pf("     reply %u octets, expected %u, first difference at octet %u: %x vs %x, srv error %d\n", U(m), U(vec[i].rspn), U(d),
               U(d < m ? rspbuf[d] : 0xFFFFU), U(d < vec[i].rspn ? vec[i].rsp[d] : 0xFFFFU), D(g_srv_err));
        }
    }
}

static void run_client_checks(void) {
    unsigned k, ok;
    nmbs_error e;
    uint8_t req[8], rsp[40];
    static const uint16_t pat[10] = {0x0100U, 0xFFFFU, 0x8000U, 0x00FFU, 0xFF00U, 0x1234U, 0xABCDU, 0x0001U, 0x7FFFU, 0x0000U};

    /* state left by the write vectors (server tables inspected directly) */
    ok = (t_hold[32] == 0xBEEFU) && (t_hold[48] == 0xFF00U) && (t_hold[49] == 0x00FFU) && nmbs_bitfield_read(t_coil, 172) &&
         nmbs_bitfield_read(t_coil, 19) && !nmbs_bitfield_read(t_coil, 20) && nmbs_bitfield_read(t_coil, 21) && nmbs_bitfield_read(t_coil, 22) &&
         !nmbs_bitfield_read(t_coil, 23) && !nmbs_bitfield_read(t_coil, 24) && nmbs_bitfield_read(t_coil, 25) && nmbs_bitfield_read(t_coil, 26) &&
         nmbs_bitfield_read(t_coil, 27) && !nmbs_bitfield_read(t_coil, 28);
    chk("tables hold what the write frames (05, 06, 15, 16) carried", ok);

    e = nmbs_write_single_coil(&cli, 3, true);                         chkv("05 client write coil 3 on", e == NMBS_ERROR_NONE, U(e), 0);
    e = nmbs_read_coils(&cli, 0, 8, bfA);
    chkv("01 client read coils 0..7 = 0x2A", e == NMBS_ERROR_NONE && bfA[0] == 0x2AU, U(bfA[0]), 0x2A);
    memset(bfA, 0, sizeof(bfA)); bfA[0] = 0xA5U; bfA[1] = 0xFFU; bfA[2] = 0x0AU;
    e = nmbs_write_multiple_coils(&cli, 40, 20, bfA);                  chkv("15 client write 20 coils from 40 (A5 FF 0A)", e == NMBS_ERROR_NONE, U(e), 0);
    memset(bfB, 0, sizeof(bfB));
    e = nmbs_read_coils(&cli, 40, 20, bfB);
    chkv("01 client read 20 coils back equal", e == NMBS_ERROR_NONE && bfB[0] == 0xA5U && bfB[1] == 0xFFU && bfB[2] == 0x0AU, U(bfB[0]) << 16 | U(bfB[1]) << 8 | U(bfB[2]), 0xA5FF0A);
    e = nmbs_write_single_coil(&cli, 1500, true);
    chkv("05 client write coil 1500 (address above 255)", e == NMBS_ERROR_NONE && nmbs_bitfield_read(t_coil, 1500), U(e), 0);
    {   unsigned expb = 0;
        for (k = 0; k < 8U; k++) expb |= (k == 4U ? 1U : CO0(1496U + k)) << k;
        e = nmbs_read_coils(&cli, 1496, 8, bfB);
        chkv("01 client read coils 1496..1503, coil 1500 is set", e == NMBS_ERROR_NONE && bfB[0] == expb, U(bfB[0]), U(expb));
    }
    e = nmbs_read_discrete_inputs(&cli, 0, 24, bfB);
    ok = (e == NMBS_ERROR_NONE); for (k = 0; k < 24U; k++) if (nmbs_bitfield_read(bfB, k) != DI0(k)) ok = 0;
    chk("02 client read 24 discrete inputs equal the table", ok);
    e = nmbs_write_single_register(&cli, 5, 0xBEEFU);                 chkv("06 client write register 5 = 0xBEEF", e == NMBS_ERROR_NONE, U(e), 0);
    e = nmbs_read_holding_registers(&cli, 5, 1, regB);
    chkv("03 client read register 5 back", e == NMBS_ERROR_NONE && regB[0] == 0xBEEFU, U(regB[0]), 0xBEEF);
    e = nmbs_write_single_register(&cli, 300, 0xFFFFU);
    e = (e == NMBS_ERROR_NONE) ? nmbs_read_holding_registers(&cli, 300, 1, regB) : e;
    chkv("06 and 03 register 300 (address above 255) = 0xFFFF, the largest 16-bit value", e == NMBS_ERROR_NONE && regB[0] == 0xFFFFU, U(regB[0]), 0xFFFF);
    {   static const uint16_t big[2] = {0x1234U, 0x5678U};   /* 0x12345678 = 305,419,896, above 65,535, as two registers high word first */
        unsigned long v;
        e = nmbs_write_multiple_registers(&cli, 400, 2, big);
        e = (e == NMBS_ERROR_NONE) ? nmbs_read_holding_registers(&cli, 400, 2, regB) : e;
        v = ((unsigned long)regB[0] << 16) | regB[1];
        chkv("16 and 03 a 32-bit value 0x12345678 in registers 400 and 401 (above 65,535)", e == NMBS_ERROR_NONE && v == 0x12345678UL && v > 65535UL, v, 0x12345678UL);
    }
    e = nmbs_write_multiple_registers(&cli, 60, 10, pat);             chkv("16 client write 10 registers from 60 (0100 FFFF 8000 00FF FF00 ...)", e == NMBS_ERROR_NONE, U(e), 0);
    memset(regB, 0, sizeof(regB));
    e = nmbs_read_holding_registers(&cli, 60, 10, regB);
    chk("03 client read the 10 registers back equal", e == NMBS_ERROR_NONE && regs_equal(regB, pat, 10));
    e = nmbs_read_input_registers(&cli, 0, 8, regB);
    ok = (e == NMBS_ERROR_NONE); for (k = 0; k < 8U; k++) if (regB[k] != IR0(k)) ok = 0;
    chk("04 client read 8 input registers equal the table", ok);
    {   static const uint16_t w3[3] = {0x0A0BU, 0xF0F1U, 0x00AAU};
        e = nmbs_read_write_registers(&cli, 62, 4, regB, 100, 3, w3);
        chk("23 client read 4 registers from 62 and write 3 at 100", e == NMBS_ERROR_NONE && regs_equal(regB, pat + 2, 4) &&
            t_hold[100] == 0x0A0BU && t_hold[101] == 0xF0F1U && t_hold[102] == 0x00AAU);
        e = nmbs_write_file_record(&cli, 4, 7, pat, 6);
        chk("21 client write file record (file 4, record 7, 6 words)", e == NMBS_ERROR_NONE && regs_equal(&t_file[7], pat, 6));
        memset(regB, 0, sizeof(regB));
        e = nmbs_read_file_record(&cli, 4, 7, regB, 6);
        chk("20 client read the file record back equal", e == NMBS_ERROR_NONE && regs_equal(regB, pat, 6));
    }
    e = nmbs_read_holding_registers(&cli, 4000, 1, regB);
    chkv("03 at address 4000: exception 2 reaches the client", e == NMBS_EXCEPTION_ILLEGAL_DATA_ADDRESS, U(e), 2);
    e = nmbs_write_single_register(&cli, 600, 1);
    chkv("06 at address 600 (past the 512 registers): exception 2 reaches the client", e == NMBS_EXCEPTION_ILLEGAL_DATA_ADDRESS, U(e), 2);
    e = nmbs_read_holding_registers(&cli, 0, 126, regB);
    chkv("03 client refuses quantity 126 (invalid argument)", e == NMBS_ERROR_INVALID_ARGUMENT, U(e) & 0xFFU, U(NMBS_ERROR_INVALID_ARGUMENT) & 0xFFU);

    /* bad CRC: the server must not answer */
    memcpy(req, vec[0].req, vec[0].reqn); req[vec[0].reqn - 1U] ^= 0x01U;
    k = raw_xfer(req, vec[0].reqn, rsp);
    chkv("bad CRC: the server reports a CRC error and sends no reply", g_srv_err == NMBS_ERROR_CRC && k == 0U, U(k), 0);
    /* a frame for another unit: ignored, no reply */
    memcpy(req, vec[0].req, vec[0].reqn); req[0] = 0x12U;
    {   unsigned c = 0xFFFFU, i, j;   /* recompute the CRC for unit 0x12 with this file's own loop (independent of the library) */
        for (i = 0; i < vec[0].reqn - 2U; i++) { c ^= req[i]; for (j = 0; j < 8U; j++) c = (c & 1U) ? ((c >> 1) ^ 0xA001U) : (c >> 1); }
        req[vec[0].reqn - 2U] = (uint8_t)(c & 0xFFU); req[vec[0].reqn - 1U] = (uint8_t)((c >> 8) & 0xFFU);
    }
    k = raw_xfer(req, vec[0].reqn, rsp);
    chkv("unit 0x12 frame (server is 0x11): ignored, no reply", k == 0U, U(k), 0);
    pf("     server poll returned %d for the frame meant for another unit\n", D(g_srv_err));
    /* broadcast */
    nmbs_set_destination_rtu_address(&cli, 0);
    t_hold[70] = 0;
    bus_clear();
    e = nmbs_write_single_register(&cli, 70, 0x4321U);
    pump_server();
    k = rn;
    chk("broadcast (unit 0) write register 70: applied, no reply", e == NMBS_ERROR_NONE && t_hold[70] == 0x4321U && k == 0U);
    nmbs_set_destination_rtu_address(&cli, 0x11);
    /* timeout: a request for a unit that does not exist; the client waits its 50 ms read timeout and reports NMBS_ERROR_TIMEOUT */
    {   uint32_t t0; unsigned long us;
        nmbs_set_destination_rtu_address(&cli, 0x22);
        t0 = tick_now();
        e = nmbs_read_holding_registers(&cli, 0, 1, regB);
        us = tick_since(t0) / CYC_PER_US;
        nmbs_set_destination_rtu_address(&cli, 0x11);
        pf("NUM timeout_%s_us=%u\n", tr, U(us));
        chkv("request for absent unit 0x22: the client reports NMBS_ERROR_TIMEOUT after its 50 ms read timeout", e == NMBS_ERROR_TIMEOUT && us >= 50000UL && us < 52000UL, U(e) & 0xFFU, U(NMBS_ERROR_TIMEOUT) & 0xFFU);
    }

    /* maximum counts */
    e = nmbs_read_coils(&cli, 0, 2000, bfB);
    chk("01 read 2000 coils (maximum), every bit equals the table", e == NMBS_ERROR_NONE && bits_equal(bfB, t_coil, 2000));
    e = nmbs_read_discrete_inputs(&cli, 0, 2000, bfB);
    chk("02 read 2000 discrete inputs (maximum), every bit equals the table", e == NMBS_ERROR_NONE && bits_equal(bfB, t_di, 2000));
    e = nmbs_read_holding_registers(&cli, 0, 125, regB);
    chk("03 read 125 holding registers (maximum), all equal the table", e == NMBS_ERROR_NONE && regs_equal(regB, t_hold, 125));
    e = nmbs_read_input_registers(&cli, 0, 125, regB);
    chk("04 read 125 input registers (maximum), all equal the table", e == NMBS_ERROR_NONE && regs_equal(regB, t_in, 125));
    for (k = 0; k < 1968U; k++) nmbs_bitfield_write(bfA, k, ((k * 7U + 1U) % 3U) ? 1U : 0U);
    e = nmbs_write_multiple_coils(&cli, 8, 1968, bfA);
    ok = (e == NMBS_ERROR_NONE); for (k = 0; k < 1968U; k++) if (nmbs_bitfield_read(t_coil, 8 + k) != nmbs_bitfield_read(bfA, k)) ok = 0;
    chkv("15 write 1968 coils (maximum), every bit lands in the table", ok, U(e), 0);
    for (k = 0; k < 123U; k++) regA[k] = (uint16_t)(0x0101U * (k + 1U) ^ 0xA55AU);
    e = nmbs_write_multiple_registers(&cli, 0, 123, regA);
    chkv("16 write 123 registers (maximum), all land in the table", e == NMBS_ERROR_NONE && regs_equal(t_hold, regA, 123), U(e), 0);
    memset(regB, 0, sizeof(regB));
    e = nmbs_read_holding_registers(&cli, 0, 123, regB);
    chk("03 read the 123 registers back equal", e == NMBS_ERROR_NONE && regs_equal(regB, regA, 123));
}

static void run_timing(unsigned long wire_us10) {
    unsigned i, bad = 0;
    unsigned long mn = 0xFFFFFFFFUL, mx = 0, sum = 0, dt;
    uint32_t t0;
    nmbs_error e = NMBS_ERROR_NONE;
    for (i = 0; i < 1000U; i++) {
        memset(regB, 0xFF, 10 * sizeof(uint16_t));
        t0 = tick_now();
        e = nmbs_read_holding_registers(&cli, 0, 10, regB);
        dt = tick_since(t0);
        if (e != NMBS_ERROR_NONE || !regs_equal(regB, t_hold, 10)) bad++;
        if (dt < mn) mn = dt;
        if (dt > mx) mx = dt;
        sum += dt;
    }
    /* cycles to microseconds with one decimal: cycles / (CYC_PER_US / 10) is tenths of a microsecond */
    pf("TIME %s transactions=1000 read 10 holding registers: min_us=%u.%u mean_us=%u.%u max_us=%u.%u (SysTick cycles/%u)\n", tr,
       U(mn / CYC_PER_US), U((mn % CYC_PER_US) / (CYC_PER_US / 10U)), U(sum / 1000UL / CYC_PER_US), U((sum / 1000UL % CYC_PER_US) / (CYC_PER_US / 10U)),
       U(mx / CYC_PER_US), U((mx % CYC_PER_US) / (CYC_PER_US / 10U)), U(CYC_PER_US));
    pf("NUM rt_%s_min_us10=%u rt_%s_mean_us10=%u rt_%s_max_us10=%u\n", tr, U(mn / (CYC_PER_US / 10U)), tr, U(sum / 1000UL / (CYC_PER_US / 10U)), tr, U(mx / (CYC_PER_US / 10U)));
    chkv("1000 transactions, every reply correct", bad == 0U, U(bad), 0);
    if (g_uart) chkv("shortest round trip is not below the wire time of 33 octets at the UART baud rate (0.1 us units)", mn / (CYC_PER_US / 10U) >= wire_us10, mn / (CYC_PER_US / 10U), wire_us10);
    else chk("pipe round trip is below 1 ms", mx / CYC_PER_US < 1000UL);
}

int main(void) {
    unsigned i;
    Device_Init();
    SYSCFG_DL_init();
    tick_init();
    bus_uart_init();
    pf("\n\nnanoMODBUS on LP-AM13E230, server unit 0x%x, client in the same image\n", U(VEC_UNIT));
    pf("READY CHAR_BIT=%u sizeof(nmbs_t)=%u sizeof(int)=%u cpu_hz=%u bus_baud=%u console_baud=%u loopback=%u\n", U(CHAR_BIT), U(sizeof(nmbs_t)), U(sizeof(int)),
       U(CPUCLK_FREQ_HZ), U(BUS_BAUD), U(UART_0_BAUD_RATE), U(DL_UART_isLoopbackModeEnabled(UART_BUS_INST) ? 1 : 0));
    tr = "chip";
    chkv("8-bit char: CHAR_BIT is 8 and (uint8_t)0x1FF is 0xFF", CHAR_BIT == 8 && (unsigned)(uint8_t)0x1FFU == 0xFFU, U(CHAR_BIT), 8);
    chk("UC1 loopback bit (LBE) is set in the UART control register", DL_UART_isLoopbackModeEnabled(UART_BUS_INST));
    {   unsigned v, j;
        static uint8_t cb[16];
        for (v = 0; v < sizeof(crcvec) / sizeof(crcvec[0]); v++) {
            uint16_t c;
            char nm[40] = "CRC known answer ";
            nm[17] = (char)('0' + v); nm[18] = 0;
            for (j = 0; j < crcvec[v].n; j++) cb[j] = crcvec[v].d[j];
            c = nmbs_crc_calc(cb, crcvec[v].n, NULL);
            chkv(nm, c == (uint16_t)(((crcvec[v].crc & 0xFFU) << 8) | (crcvec[v].crc >> 8)), U(c), U(crcvec[v].crc));
        }
    }
    {   nmbs_platform_conf pc; nmbs_callbacks cb; nmbs_error e;
        nmbs_platform_conf_create(&pc);
        pc.transport = NMBS_TRANSPORT_RTU; pc.read = bus_read; pc.write = bus_write; pc.flush = bus_flush_client; pc.arg = (void*)ROLE_CLIENT;
        e = nmbs_client_create(&cli, &pc);
        nmbs_set_destination_rtu_address(&cli, (uint8_t)VEC_UNIT);
        nmbs_set_read_timeout(&cli, 50); nmbs_set_byte_timeout(&cli, 20);
        chkv("client created", e == NMBS_ERROR_NONE, U(e), 0);
        nmbs_platform_conf_create(&pc);
        pc.transport = NMBS_TRANSPORT_RTU; pc.read = bus_read; pc.write = bus_write; pc.arg = (void*)ROLE_SERVER;   /* default flush: reads the ring dry */
        nmbs_callbacks_create(&cb);
        cb.read_coils = cb_read_coils; cb.read_discrete_inputs = cb_read_di; cb.read_holding_registers = cb_read_hold; cb.read_input_registers = cb_read_in;
        cb.write_single_coil = cb_write_coil; cb.write_single_register = cb_write_reg; cb.write_multiple_coils = cb_write_coils; cb.write_multiple_registers = cb_write_regs;
        cb.read_file_record = cb_read_file; cb.write_file_record = cb_write_file;
        e = nmbs_server_create(&srv, (uint8_t)VEC_UNIT, &pc, &cb);
        nmbs_set_read_timeout(&srv, 0); nmbs_set_byte_timeout(&srv, 0);
        chkv("server created", e == NMBS_ERROR_NONE, U(e), 0);
    }
    for (i = 0; i < 2U; i++) {
        g_uart = (i == 0U);
        tr = g_uart ? "uart" : "pipe";
        tables_init();
        bus_clear();
        pf("--- transport %s%s\n", tr, g_uart ? ": UC1 internal loopback, 115200 8N1" : ": in-memory ring");
        run_vectors();
        run_client_checks();
        run_timing(g_uart ? (unsigned long)(3300000000ULL / BUS_BAUD) : 0UL);   /* 330 bits in units of 0.1 us */
        if (g_uart) {
            chkv("UC1 carried every octet: transmitted equals received, no receiver error", g_tx == g_rx && g_err == 0UL, g_rx, g_tx);
            pf("NUM uart_octets=%u uart_rx_errors=%u\n", U(g_rx), U(g_err));
        }
    }
    pf("MODBUS CHECK: %s (%u checks passed, %u failed)\n", nFail == 0U ? "PASS" : "FAIL", U(nPass), U(nFail));
    /* idle: LED toggles and "IDLE t=n" prints once a second; the byte 'R' on the console makes the chip reset itself (a system reset, no flash write) */
    for (i = 0;; i++) {
        unsigned s;
        for (s = 0; s < 1000U; s++) {
            uint32_t t0 = tick_now();
            while (tick_since(t0) < 1000U * CYC_PER_US) {
                if (!DL_UART_isRXFIFOEmpty(UART_0_INST) && DL_UART_receiveData(UART_0_INST) == 'R') {
                    pf("REBOOT\n");
                    while (!DL_UART_isTXFIFOEmpty(UART_0_INST) || DL_UART_isBusy(UART_0_INST)) {}
                    DL_SYSCTL_resetDevice(DL_SYSCTL_RESET_SYS);
                }
            }
        }
        DL_GPIO_togglePins(GPIO_LED_PORT, GPIO_LED_LED4_PIN);
        pf("IDLE t=%u\n", U(i + 1U));
    }
}
