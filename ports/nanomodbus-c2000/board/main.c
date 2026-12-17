/*
 * nanoMODBUS on the LAUNCHXL-F2800137: one image with a Modbus RTU server (unit 0x11) and a client. Self-checking.
 * Transports (every check names the one it used):
 *   sci  : SCI-B in internal loopback (SCICCR LOOPBKENA) at 115200 8N1. The client's request octets go through the SCI-B transmitter and come back
 *          out of its receiver; the server reads them, writes the reply through the same transmitter and the client reads it from the same receiver.
 *          No pin, no wire, no transceiver. The two roles take turns (the client's read call runs the server first), so one SCI carries both directions.
 *   pipe : the same glue with the UART left out: octets are copied into the same in-memory ring.
 * The console is SCI-A (the probe's serial port). No interrupts.
 * printf note: on the C28x an int is 16 bits, so every argument passed to pf() is cast to unsigned long (%u) or long (%d) first.
 */
#include <limits.h>
#include <stdarg.h>
#include <string.h>
#include "nanomodbus.h"
#include "hw.h"
#include "vectors.h"

#define CPU_MHZ 120UL
#define BAUD 115200UL
#define NCOIL 2000U
#define NREG 256U

/* ------------------------------------------------------------------ console */
static void putc_(char c) { hw_putc((int)c); }
static void puts_(const char* s) { while (*s) putc_(*s++); }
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
            case 'c': putc_((char)va_arg(ap, int)); break;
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
static unsigned int ring[RING];
static unsigned rh, rn;               /* head index, octets held */
static int g_sci;                     /* 1: octets go through SCI-B, 0: straight into the ring */
static int g_pending;                 /* the client wrote, the server has not looked yet */
static nmbs_t cli, srv;
static nmbs_error g_srv_err;
static unsigned long wire_tx_bytes;
#define ROLE_CLIENT 1
#define ROLE_SERVER 2

static void ring_push(unsigned int b) { if (rn < RING) { ring[(rh + rn) % RING] = b & 0xFFU; rn++; } }
static void pump_server(void) { g_pending = 0; g_srv_err = nmbs_server_poll(&srv); }

static int32_t bus_write(const uint8_t* buf, uint16_t count, int32_t to, void* arg) {
    static unsigned int tx[300], rx[300];
    unsigned i, got;
    (void)to;
    for (i = 0; i < count; i++) tx[i] = (unsigned int)buf[i] & 0xFFU;   /* mask: the stack's octet is a 16-bit word */
    if (g_sci) {
        got = hw_sci_xfer(tx, count, rx);
        for (i = 0; i < got; i++) ring_push(rx[i]);
        wire_tx_bytes += count;
    } else {
        for (i = 0; i < count; i++) ring_push(tx[i]);
    }
    if ((unsigned long)arg == ROLE_CLIENT) g_pending = 1;
    return (int32_t)count;
}
static int32_t bus_read(uint8_t* buf, uint16_t count, int32_t to, void* arg) {
    uint16_t n = 0;
    (void)to;
    if ((unsigned long)arg == ROLE_CLIENT && g_pending) pump_server();
    while (n < count && rn > 0U) { buf[n++] = (uint8_t)ring[rh]; rh = (rh + 1U) % RING; rn--; }
    return (int32_t)n;
}
static void bus_flush_client(nmbs_t* nm, void* arg) {
    (void)nm; (void)arg;
    if (g_pending) pump_server();
    rn = 0; rh = 0;
}
static void bus_clear(void) { rn = 0; rh = 0; g_pending = 0; }

/* One raw frame: client side writes it, server is polled, everything the server answered is returned in rsp. */
static unsigned raw_xfer(const unsigned int* req, unsigned n, unsigned int* rsp) {
    static uint8_t b[300];
    unsigned i, m = 0;
    bus_clear();
    for (i = 0; i < n; i++) b[i] = (uint8_t)req[i];
    bus_write(b, (uint16_t)n, 0, (void*)ROLE_CLIENT);
    pump_server();
    while (rn > 0U) { rsp[m++] = ring[rh]; rh = (rh + 1U) % RING; rn--; }
    return m;
}
static unsigned int rspbuf[300];
static int same(const unsigned int* a, const unsigned int* b, unsigned n) { unsigned i; for (i = 0; i < n; i++) if (a[i] != b[i]) return 0; return 1; }
static unsigned first_diff(const unsigned int* a, const unsigned int* b, unsigned n) { unsigned i; for (i = 0; i < n; i++) if (a[i] != b[i]) return i; return n; }

/* ------------------------------------------------------------------ checks */
static nmbs_bitfield bfA, bfB;
static uint16_t regA[256], regB[256];
static int bits_equal(const nmbs_bitfield a, const nmbs_bitfield b, unsigned n) {
    unsigned k; for (k = 0; k < n; k++) if (nmbs_bitfield_read(a, k) != nmbs_bitfield_read(b, k)) return 0; return 1;
}
static int regs_equal(const uint16_t* a, const uint16_t* b, unsigned n) { unsigned k; for (k = 0; k < n; k++) if (a[k] != b[k]) return 0; return 1; }

static void run_vectors(void) {
    unsigned i, m;
    char name[64];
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
    (void)name;
}

static void run_client_checks(void) {
    unsigned k, ok;
    nmbs_error e;
    unsigned int req[8], rsp[40];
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
    e = nmbs_read_discrete_inputs(&cli, 0, 24, bfB);
    ok = (e == NMBS_ERROR_NONE); for (k = 0; k < 24U; k++) if (nmbs_bitfield_read(bfB, k) != DI0(k)) ok = 0;
    chk("02 client read 24 discrete inputs equal the table", ok);
    e = nmbs_write_single_register(&cli, 5, 0xBEEFU);                 chkv("06 client write register 5 = 0xBEEF", e == NMBS_ERROR_NONE, U(e), 0);
    e = nmbs_read_holding_registers(&cli, 5, 1, regB);
    chkv("03 client read register 5 back", e == NMBS_ERROR_NONE && regB[0] == 0xBEEFU, U(regB[0]), 0xBEEF);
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
    e = nmbs_read_holding_registers(&cli, 0, 126, regB);
    chkv("03 client refuses quantity 126 (invalid argument)", e == NMBS_ERROR_INVALID_ARGUMENT, U(e) & 0xFFU, U(NMBS_ERROR_INVALID_ARGUMENT) & 0xFFU);

    /* bad CRC: the server must not answer */
    memcpy(req, vec[0].req, vec[0].reqn * sizeof(unsigned int)); req[vec[0].reqn - 1U] ^= 0x01U;
    k = raw_xfer(req, vec[0].reqn, rsp);
    chkv("bad CRC: the server reports a CRC error and sends no reply", g_srv_err == NMBS_ERROR_CRC && k == 0U, U(k), 0);
    /* a frame for another unit: ignored, no reply, no error */
    memcpy(req, vec[0].req, vec[0].reqn * sizeof(unsigned int)); req[0] = 0x12U;
    {   unsigned int c = 0xFFFFU, i, j;   /* recompute the CRC for unit 0x12 with this file's own loop (independent of the library) */
        for (i = 0; i < vec[0].reqn - 2U; i++) { c ^= req[i]; for (j = 0; j < 8U; j++) c = (c & 1U) ? ((c >> 1) ^ 0xA001U) : (c >> 1); }
        req[vec[0].reqn - 2U] = c & 0xFFU; req[vec[0].reqn - 1U] = (c >> 8) & 0xFFU;
    }
    k = raw_xfer(req, vec[0].reqn, rsp);
    chkv("unit 0x12 frame (server is 0x11): ignored, no reply (octets sent back; server poll gave the error in the next line)", k == 0U, U(k), 0);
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
        t0 = (uint32_t)hw_cycles();
        e = nmbs_read_holding_registers(&cli, 0, 10, regB);
        dt = (uint32_t)hw_cycles() - t0;
        if (e != NMBS_ERROR_NONE || !regs_equal(regB, t_hold, 10)) bad++;
        if (dt < mn) mn = dt;
        if (dt > mx) mx = dt;
        sum += dt;
    }
    pf("TIME %s transactions=1000 read 10 holding registers: min_us=%u.%u mean_us=%u.%u max_us=%u.%u (timer cycles/120)\n", tr,
       U(mn / 120UL), U((mn % 120UL) / 12UL), U(sum / 1000UL / 120UL), U((sum / 1000UL % 120UL) / 12UL), U(mx / 120UL), U((mx % 120UL) / 12UL));
    pf("NUM rt_%s_min_us10=%u rt_%s_mean_us10=%u rt_%s_max_us10=%u\n", tr, U(mn / 12UL), tr, U(sum / 1000UL / 12UL), tr, U(mx / 12UL));
    chkv("1000 transactions, every reply correct", bad == 0U, U(bad), 0);
    if (g_sci) chkv("shortest round trip is not below the wire time of 33 octets at the SCI-B baud rate (0.1 us units)", mn / 12UL >= wire_us10, mn / 12UL, wire_us10);
    else chk("pipe round trip is below 1 ms", mx / 120UL < 1000UL);
}

int main(void) {
    unsigned i;
    hw_init();
    hw_sci_init(BAUD);
    pf("\n\nnanoMODBUS on LAUNCHXL-F2800137, server unit 0x%x, client in the same image\n", U(VEC_UNIT));
    pf("READY CHAR_BIT=%u sizeof(nmbs_t)=%u words sizeof(uint16_t)=%u sizeof(int)=%u sci_b_baud=%u\n", U(CHAR_BIT), U(sizeof(nmbs_t)), U(sizeof(uint16_t)),
       U(sizeof(int)), U(hw_sci_baud_actual()));
    tr = "chip";
    chkv("16-bit char: CHAR_BIT is 16 and (uint8_t)0x1FF keeps 16 bits", CHAR_BIT == 16 && (unsigned)(uint8_t)0x1FFU == 0x1FFU, U(CHAR_BIT), 16);
    {   /* wire check of the library CRC against frames computed on the Mac */
        unsigned v, j;
        static uint8_t cb[16];
        for (v = 0; v < sizeof(crcvec) / sizeof(crcvec[0]); v++) {
            uint16_t c;
            char nm[40] = "CRC known answer ";
            nm[17] = (char)('0' + v); nm[18] = 0;
            for (j = 0; j < crcvec[v].n; j++) cb[j] = (uint8_t)crcvec[v].d[j];
            c = nmbs_crc_calc(cb, crcvec[v].n, NULL);
            chkv(nm, c == (uint16_t)(((crcvec[v].crc & 0xFFU) << 8) | (crcvec[v].crc >> 8)), U(c), U(crcvec[v].crc));
        }
    }
    {   nmbs_platform_conf pc; nmbs_callbacks cb; nmbs_error e;
        nmbs_platform_conf_create(&pc);
        pc.transport = NMBS_TRANSPORT_RTU; pc.read = bus_read; pc.write = bus_write; pc.flush = bus_flush_client; pc.arg = (void*)ROLE_CLIENT;
        e = nmbs_client_create(&cli, &pc);
        nmbs_set_destination_rtu_address(&cli, (uint8_t)VEC_UNIT);
        nmbs_set_read_timeout(&cli, 0); nmbs_set_byte_timeout(&cli, 0);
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
        g_sci = (i == 0U);
        tr = g_sci ? "sci" : "pipe";
        tables_init();
        bus_clear();
        pf("--- transport %s%s\n", tr, g_sci ? ": SCI-B internal loopback, 115200 8N1" : ": in-memory ring");
        run_vectors();
        run_client_checks();
        run_timing(g_sci ? 3300000000UL / hw_sci_baud_actual() : 0UL);   /* 330 bits in units of 0.1 us */
        if (g_sci) {
            chkv("SCI-B carried every octet: transmitted equals received, no receiver error", hw_sci_tx_total() == hw_sci_rx_total() && hw_sci_rx_errors() == 0UL,
                 hw_sci_rx_total(), hw_sci_tx_total());
            pf("NUM sci_octets=%u sci_rx_errors=%u\n", hw_sci_rx_total(), hw_sci_rx_errors());
        }
    }
    pf("MODBUS CHECK: %s (%u checks passed, %u failed)\n", nFail == 0U ? "PASS" : "FAIL", U(nPass), U(nFail));
    for (i = 0;; i++) {
        unsigned long t = hw_cycles(); while (hw_cycles() - t < 120000000UL) {}
        hw_led(i & 1U);
        pf("IDLE t=%u\n", U(i + 1U));
    }
}
