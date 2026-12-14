/* LP-MSPM0G5187 analog-accelerometer capture build: BOOSTXL-EDUMKII KXTC9-2050 on J3 pins 23, 24, 25 (X = PB14 = A0_21, Y = PB15 = A0_20, Z = PB16 = A0_19).
 * Command 'ANA <seconds 1..60> <record>' on the console (921600 8N1) streams one record: HEADER frame (kind 5), sample frames (type 3, 100 Hz, 10 samples
 * each, values in mg with the nominal zero-g 2048 counts, ADC reference VDDA so counts per g = 0.2 x 4096 = 819.2 because the sensor is ratiometric to Vdd:
 * 660 mV/g at 3.3 V, KXTC9-2050 data sheet Rev. 2 Table 1), a '$FD' line from the core at every gate event, an EVENT frame, an END frame.
 * mg = (counts - 2048) x 625 / 512 (1000 / 819.2 = 1.2207). Frame layout: dd_capture.h. Bench only. */
#include <string.h>
#include "ti_msp_dl_config.h"
#include "dd_hal.h"
#include "dd_capture.h"
#include "dd_gate_samples.h"
#define FW_ID 0xA11A0001u
static void put_frame(uint8_t type, const uint8_t *pl, uint16_t n) { uint8_t b[300]; size_t k = ddc_frame(b, type, pl, n); dd_hal_uart_write((const char *)b, (uint32_t)k); }
static void le(uint8_t *p, uint32_t v, int n) { for (int i = 0; i < n; i++) p[i] = (uint8_t)(v >> (8 * i)); }
static int adc_read(int32_t mg[3]) {
    DL_ADC12_enableConversions(ADC12_0_INST); DL_ADC12_startConversion(ADC12_0_INST);
    uint32_t guard = 200000u;
    while (!DL_ADC12_getRawInterruptStatus(ADC12_0_INST, DL_ADC12_INTERRUPT_MEM2_RESULT_LOADED) && --guard) {}
    DL_ADC12_clearInterruptStatus(ADC12_0_INST, DL_ADC12_INTERRUPT_MEM2_RESULT_LOADED);
    if (!guard) return -1;
    for (int i = 0; i < 3; i++) { int32_t c = (int32_t)DL_ADC12_getMemResult(ADC12_0_INST, (DL_ADC12_MEM_IDX)i); mg[i] = ((c - 2048) * 625 + (c >= 2048 ? 256 : -256)) / 512; }
    return 0;
}
static void run(uint32_t seconds, uint32_t rec) {
    static ddg_t g; uint8_t pl[80]; int16_t buf[10][3]; uint32_t nb = 0, seq = 0, total = 0, fdn = 0, ad_err = 0; uint8_t fl = 0;
    ddg_init(&g, DD_HEIGHT_DEFAULT_X10);
    memset(pl, 0, 26); pl[0] = 1; le(pl + 1, rec, 4); pl[5] = 5; le(pl + 6, DD_HEIGHT_DEFAULT_X10, 2); le(pl + 8, 0, 2); le(pl + 10, DDG_RATE_HZ, 2);
    le(pl + 12, 0, 2); le(pl + 14, 2, 2); le(pl + 16, 0, 2); le(pl + 18, 1, 2); le(pl + 20, DD_HEIGHT_DEFAULT_X10, 2); le(pl + 22, FW_ID, 4);
    put_frame(1, pl, 26);
    uint32_t t0 = dd_hal_ms(), n = seconds * DDG_RATE_HZ, t0_us = 0;
    for (uint32_t i = 0; i < n; i++) {
        while ((dd_hal_ms() - t0) < i * 10u) {}
        int32_t mg[3]; if (adc_read(mg)) { ad_err++; mg[0] = mg[1] = mg[2] = 0; }
        if (nb == 0) t0_us = i * 10000u;
        for (int k = 0; k < 3; k++) { int32_t v = mg[k] > 32000 ? 32000 : mg[k] < -32000 ? -32000 : mg[k]; buf[nb][k] = (int16_t)v; if (v >= 2000 || v <= -2000) fl |= 1; }
        nb++; total++;
        int ne = ddg_sample(&g, i * 10u, mg[0], mg[1], mg[2]);
        (void)ne;
        if (nb == 10) { le(pl, seq++, 4); le(pl + 4, t0_us, 4); pl[8] = 10; pl[9] = fl; for (int s = 0; s < 10; s++) for (int k = 0; k < 3; k++) le(pl + 10 + 6 * s + 2 * k, (uint16_t)buf[s][k], 2); put_frame(3, pl, 70); nb = 0; fl = 0; }
        while (fdn < g.n_ev) { dd_event_t e; memset(&e, 0, sizeof e); e.event_id = g.ev[fdn].event_id; e.drop_count = g.ev[fdn].drop_count; e.confidence = g.ev[fdn].confidence; e.freefall_ms = g.ev[fdn].freefall_ms; e.peak_g = g.ev[fdn].peak_g; e.flags = (uint8_t)(g.ev[fdn].cls << 4); char ln[140]; size_t m = dd_format_fd(&e, (uint16_t)fdn, ln, sizeof ln); dd_hal_uart_write(ln, (uint32_t)m); fdn++; }
    }
    uint32_t t_ev = 0; uint8_t said = 0; uint16_t ff = 0, pk = 0; int pick = -1;
    for (uint8_t k = 0; k < g.n_ev; k++) if (g.ev[k].cls == DD_CLASS_DROP) { pick = k; break; }
    if (pick < 0 && g.n_ev) pick = 0;
    if (pick >= 0) { t_ev = g.ev[pick].t_ms; said = g.ev[pick].cls == DD_CLASS_DROP ? 2 : 1; ff = g.ev[pick].freefall_ms; pk = (uint16_t)(g.ev[pick].peak_g * 10u); }
    le(pl, t_ev, 4); pl[4] = said; le(pl + 5, ff, 2); le(pl + 7, pk, 2); put_frame(4, pl, 9);
    le(pl, rec, 4); le(pl + 4, 0, 4); le(pl + 8, total, 4); put_frame(5, pl, 12);
    char m[64]; int q = 0; const char *s = "DDANA DONE adc_err="; while (*s) m[q++] = *s++; m[q++] = (char)('0' + (ad_err > 9 ? 9 : ad_err)); m[q++] = '\n'; dd_hal_uart_write(m, (uint32_t)q);
}
int main(void) {
    char l[40]; uint32_t n = 0; dd_hal_init(); dd_hal_uart_write("DDANA READY 921600\n", 19);
    for (;;) {
        int c = dd_hal_uart_read(); if (c < 0) continue;
        if (c != '\n') { if (n < sizeof l - 1) l[n++] = (char)c; continue; }
        l[n] = 0; n = 0;
        if (strncmp(l, "ANA ", 4) == 0) {
            uint32_t v[2] = { 0, 0 }; int i = 0; const char *p = l + 4;
            while (i < 2) { while (*p == ' ') p++; if (*p < '0' || *p > '9') break; while (*p >= '0' && *p <= '9') v[i] = v[i] * 10u + (uint32_t)(*p++ - '0'); i++; }
            if (i == 2 && v[0] >= 1 && v[0] <= 60) run(v[0], v[1]); else dd_hal_uart_write("ERR ARGS\n", 9);
        }
    }
}
