/*
 * Board layer for the CAN transport ports on the LP-MSPM0G3519. See bsp.h.
 *
 * The MCAN set-up follows ports/canopennode/board/CO_driver.c (itself written around TI's mcan_loopback example), with the changes
 * these ports need: 64 byte elements for CAN FD frames, extended identifiers accepted, a software ring behind the receive interrupt.
 * Clock, pins and power come from SysConfig (can_loopback.syscfg). CAN clock: 40 MHz crystal.
 * Message RAM (bytes, elements are 72 bytes: 8 byte header + 64 data): standard filter list at 0, extended filter list at 8,
 * receive FIFO 0 at 32 (7 elements), transmit FIFO after it (6 elements), ending at byte 968: the message RAM is 1,024 bytes
 * and addresses wrap at its end, which showed as repeating bytes in 64 byte frames when the layout ran past it. Both filter lists hold one accept-all element at their own
 * addresses: DL_MCAN_msgRAMConfig leaves the filter registers alone when a list size is 0, so the lists must not share an address with
 * the FIFOs (that clash cost ports/canopennode about 40 minutes).
 */
#include <stdarg.h>
#include <string.h>
#include "ti_msp_dl_config.h"
#include "bsp.h"

#define CAN_CLK_KHZ   40000U
#define ELEM_BYTES    72U
#define RX_FIFO_ELEMS 7U
#define TX_FIFO_ELEMS 6U
#define RX_FIFO_ADDR  32U
#define TX_FIFO_ADDR  (RX_FIFO_ADDR + RX_FIFO_ELEMS * ELEM_BYTES)
#define RING          48U
#define MCAN_IRQS     (DL_MCAN_INTERRUPT_RF0N | DL_MCAN_INTERRUPT_RF0L | DL_MCAN_INTERRUPT_BO | DL_MCAN_INTERRUPT_EP)

/* ------------------------------------------------------------------ time */
static volatile uint32_t gMs;
void SysTick_Handler(void) { gMs++; }
/* Milliseconds from the tick counter plus the position inside the current tick. The SysTick interrupt may be pending but not yet run
   (this is called with interrupts off, and from interrupts of higher priority): the pending bit tells, and unlike the counter's
   COUNTFLAG it is not cleared by looking at it, so two readers in a row never see time step back. */
static void timeParts(uint32_t* ms, uint32_t* elapsedTicks) {
    uint32_t pm = __get_PRIMASK();
    __disable_irq();
    uint32_t m = gMs, a, b, pend;
    do {
        a = SysTick->VAL;
        pend = (SCB->ICSR & SCB_ICSR_PENDSTSET_Msk) ? 1U : 0U;
        b = SysTick->VAL;
    } while (b > a); /* the counter wrapped between the two reads: look again */
    if (pm == 0U) __enable_irq();
    *ms = m + pend;
    *elapsedTicks = 31999U - b;
}
uint32_t bsp_micros(void) {
    uint32_t ms, t;
    timeParts(&ms, &t);
    return ms * 1000U + t / 32U;
}
uint32_t bsp_millis(void) { return gMs; }
uint64_t bsp_micros64(void) {
    uint32_t ms, t;
    timeParts(&ms, &t);
    return (uint64_t)ms * 1000ULL + t / 32U;
}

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
void bsp_putc(char c) { DL_UART_Main_transmitDataBlocking(UART_0_INST, (uint8_t)c); }
static void puts_(const char* s) { while (*s) bsp_putc(*s++); }
static void putu(uint32_t v, unsigned width, char pad, unsigned base, bool upper) {
    char b[12]; unsigned n = 0;
    do { unsigned d = v % base; b[n++] = (char)(d < 10 ? '0' + d : (upper ? 'A' : 'a') + d - 10); v /= base; } while (v);
    while (n < width) b[n++] = pad;
    while (n) bsp_putc(b[--n]);
}
void pf(const char* f, ...) {
    va_list ap; va_start(ap, f);
    for (; *f; f++) {
        if (*f != '%') { bsp_putc(*f); continue; }
        f++;
        char pad = ' '; unsigned w = 0;
        if (*f == '0') { pad = '0'; f++; }
        while (*f >= '0' && *f <= '9') w = w * 10U + (unsigned)(*f++ - '0');
        switch (*f) {
            case 'u': putu(va_arg(ap, uint32_t), w, pad, 10, false); break;
            case 'd': { int32_t v = va_arg(ap, int32_t); if (v < 0) { bsp_putc('-'); v = -v; } putu((uint32_t)v, w, pad, 10, false); break; }
            case 'x': putu(va_arg(ap, uint32_t), w, pad, 16, false); break;
            case 'X': putu(va_arg(ap, uint32_t), w, pad, 16, true); break;
            case 's': puts_(va_arg(ap, const char*)); break;
            case 'c': bsp_putc((char)va_arg(ap, int)); break;
            default: bsp_putc(*f); break;
        }
    }
    va_end(ap);
}
static uint32_t hexv(char c) { return c >= '0' && c <= '9' ? (uint32_t)(c - '0') : c >= 'a' && c <= 'f' ? (uint32_t)(c - 'a' + 10) : c >= 'A' && c <= 'F' ? (uint32_t)(c - 'A' + 10) : 99U; }
bool bsp_parse_hex(const char** p, uint32_t* out) {
    const char* s = *p; while (*s == ' ') s++;
    uint32_t v = 0; bool any = false;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    while (hexv(*s) < 16U) { v = v * 16U + hexv(*s++); any = true; }
    *p = s; *out = v; return any;
}
bool bsp_parse_dec(const char** p, uint32_t* out) {
    const char* s = *p; while (*s == ' ') s++;
    uint32_t v = 0; bool any = false;
    while (*s >= '0' && *s <= '9') { v = v * 10U + (uint32_t)(*s++ - '0'); any = true; }
    *p = s; *out = v; return any;
}
void bsp_poll_console(void) {
    static char line[160]; static uint32_t n;
    while (rxt != rxh) {
        char c = (char)rxq[rxt]; rxt = (rxt + 1U) % RXQ;
        if (c == '\r') continue;
        if (c == '\n') { line[n] = 0; n = 0; app_command(line); }
        else if (n < sizeof line - 1U) line[n++] = c;
    }
}

/* ------------------------------------------------------------------ CAN */
static const uint8_t dlcLen[16] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 12, 16, 20, 24, 32, 48, 64};
static uint8_t lenToDlc(uint8_t len) {
    for (uint8_t i = 0; i < 16U; i++) if (dlcLen[i] >= len) return i;
    return 15U;
}
static can_frame_t ring[RING];
static volatile uint32_t ringH, ringT, gLost, gPeak;

/* bit timing from a rate in kbit/s: nominal prescaler 2 (20 MHz time quantum), 87.5 % sample point;
   data phase: smallest prescaler that divides evenly into 4 to 32 quanta, about 75 to 80 % sample point */
static int calcTiming(uint32_t nomKbps, uint32_t dataKbps, DL_MCAN_BitTimingParams* t, uint32_t* tdco) {
    uint32_t n = (CAN_CLK_KHZ / 2U) / nomKbps;
    if (nomKbps == 0U || n < 8U || n > 80U || (n * nomKbps * 2U) != CAN_CLK_KHZ) return -1;
    uint32_t s2 = n / 8U;
    t->nomRatePrescalar = 1U;
    t->nomTimeSeg2 = s2 - 1U;
    t->nomTimeSeg1 = n - 1U - s2 - 1U;
    t->nomSynchJumpWidth = (s2 > 16U ? 16U : s2) - 1U;
    if (dataKbps == 0U) dataKbps = nomKbps;
    uint32_t p, d = 0;
    for (p = 1U; p <= 32U; p++) {
        uint32_t q = CAN_CLK_KHZ / p;
        if (q % dataKbps == 0U && q / dataKbps >= 4U && q / dataKbps <= 32U) { d = q / dataKbps; break; }
    }
    if (d == 0U || d > 32U) return -2;
    uint32_t e2 = d / 4U < 1U ? 1U : d / 4U;
    if (e2 > 8U) e2 = 8U;
    t->dataRatePrescalar = p - 1U;
    t->dataTimeSeg2 = e2 - 1U;
    t->dataTimeSeg1 = d - 1U - e2 - 1U;
    t->dataSynchJumpWidth = e2 - 1U;
    *tdco = (p * (d - e2)) > 127U ? 127U : (p * (d - e2));
    return 0;
}

static bool gBrs;

int can_init(uint32_t nomKbps, uint32_t dataKbps) {
    DL_MCAN_BitTimingParams bt;
    uint32_t tdco;
    int r = calcTiming(nomKbps, dataKbps, &bt, &tdco);
    if (r != 0) return r;
    DL_MCAN_InitParams ip = {0};
    ip.fdMode = true; ip.brsEnable = true; ip.wdcPreload = 255;
    ip.wkupReqEnable = true; ip.autoWkupEnable = true; ip.emulationEnable = true;
    ip.tdcEnable = true; ip.tdcConfig.tdcf = 4; ip.tdcConfig.tdco = tdco;
    DL_MCAN_ConfigParams cp = {0};
    cp.tsPrescalar = 15; cp.timeoutSelect = DL_MCAN_TIMEOUT_SELECT_CONT; cp.timeoutPreload = 65535;
    cp.filterConfig.rrfs = true; cp.filterConfig.rrfe = true;
    cp.filterConfig.anfs = 0; /* frames that match no filter go to FIFO 0 */
    cp.filterConfig.anfe = 0;
    DL_MCAN_MsgRAMConfigParams mp = {0};
    mp.flssa = 0U; mp.lss = 1U; mp.flesa = 8U; mp.lse = 1U;
    mp.txStartAddr = TX_FIFO_ADDR; mp.txBufNum = 0; mp.txFIFOSize = TX_FIFO_ELEMS; mp.txBufMode = 0;
    mp.txBufElemSize = DL_MCAN_ELEM_SIZE_64BYTES;
    mp.rxFIFO0startAddr = RX_FIFO_ADDR; mp.rxFIFO0size = RX_FIFO_ELEMS; mp.rxFIFO0waterMark = 0; mp.rxFIFO0OpMode = 0;
    mp.rxFIFO0ElemSize = DL_MCAN_ELEM_SIZE_64BYTES;
    mp.rxBufElemSize = DL_MCAN_ELEM_SIZE_64BYTES; mp.rxFIFO1ElemSize = DL_MCAN_ELEM_SIZE_64BYTES;
    mp.rxBufStartAddr = TX_FIFO_ADDR + TX_FIFO_ELEMS * ELEM_BYTES; mp.rxFIFO1startAddr = mp.rxBufStartAddr;

    NVIC_DisableIRQ(MCAN0_INST_INT_IRQN);
    while (!DL_MCAN_isMemInitDone(MCAN0_INST)) {}
    DL_MCAN_setOpMode(MCAN0_INST, DL_MCAN_OPERATION_MODE_SW_INIT);
    while (DL_MCAN_getOpMode(MCAN0_INST) != DL_MCAN_OPERATION_MODE_SW_INIT) {}
    DL_MCAN_init(MCAN0_INST, &ip);
    DL_MCAN_config(MCAN0_INST, &cp);
    if (DL_MCAN_setBitTime(MCAN0_INST, &bt) != 0) return -3;
    DL_MCAN_msgRAMConfig(MCAN0_INST, &mp);
    DL_MCAN_StdMsgIDFilterElement sf = {0}; /* classic filter, mask 0: matches every standard identifier, store in FIFO 0 */
    sf.sfec = 1U; sf.sft = 2U; sf.sfid1 = 0U; sf.sfid2 = 0U;
    DL_MCAN_addStdMsgIDFilter(MCAN0_INST, 0U, &sf);
    DL_MCAN_ExtMsgIDFilterElement xf = {0};
    xf.efec = 1U; xf.eft = 2U; xf.efid1 = 0U; xf.efid2 = 0U;
    DL_MCAN_addExtMsgIDFilter(MCAN0_INST, 0U, &xf);
    DL_MCAN_setExtIDAndMask(MCAN0_INST, 0x1FFFFFFFU);
    DL_MCAN_lpbkModeEnable(MCAN0_INST, DL_MCAN_LPBK_MODE_INTERNAL, true);
    DL_MCAN_setOpMode(MCAN0_INST, DL_MCAN_OPERATION_MODE_NORMAL);
    while (DL_MCAN_getOpMode(MCAN0_INST) != DL_MCAN_OPERATION_MODE_NORMAL) {}
    DL_MCAN_enableIntr(MCAN0_INST, MCAN_IRQS, 1U);
    DL_MCAN_selectIntrLine(MCAN0_INST, DL_MCAN_INTR_MASK_ALL, DL_MCAN_INTR_LINE_NUM_1);
    DL_MCAN_enableIntrLine(MCAN0_INST, DL_MCAN_INTR_LINE_NUM_1, 1U);
    DL_MCAN_clearInterruptStatus(MCAN0_INST, DL_MCAN_MSP_INTERRUPT_LINE1);
    DL_MCAN_enableInterrupt(MCAN0_INST, DL_MCAN_MSP_INTERRUPT_LINE1);
    NVIC_ClearPendingIRQ(MCAN0_INST_INT_IRQN);
    NVIC_EnableIRQ(MCAN0_INST_INT_IRQN);
    gBrs = dataKbps != 0U && dataKbps != nomKbps;
    ringH = ringT = 0U;
    return 0;
}

uint32_t can_tx_free(void) {
    DL_MCAN_TxFIFOStatus st;
    DL_MCAN_getTxFIFOQueStatus(MCAN0_INST, &st);
    return st.freeLvl;
}

bool can_tx(uint32_t id, bool ext, const uint8_t* data, uint8_t len, bool fd) {
    DL_MCAN_TxFIFOStatus st;
    DL_MCAN_getTxFIFOQueStatus(MCAN0_INST, &st);
    if (st.freeLvl == 0U) return false;
    DL_MCAN_TxBufElement tx = {0};
    tx.id = ext ? (id & 0x1FFFFFFFU) : (id << 18U);
    tx.rtr = 0U; tx.xtd = ext ? 1U : 0U; tx.esi = 0U;
    tx.dlc = fd ? lenToDlc(len) : (len > 8U ? 8U : len);
    tx.fdf = fd ? 1U : 0U; tx.brs = (fd && gBrs) ? 1U : 0U; tx.efc = 0U; tx.mm = 0U;
    uint8_t n = fd ? dlcLen[tx.dlc] : (uint8_t)tx.dlc;
    for (uint8_t i = 0; i < n; i++) tx.data[i] = (i < len) ? data[i] : 0U;
    DL_MCAN_writeMsgRam(MCAN0_INST, DL_MCAN_MEM_TYPE_BUF, st.putIdx, &tx);
    DL_MCAN_TXBufAddReq(MCAN0_INST, st.putIdx);
    return true;
}

bool can_rx_pop(can_frame_t* out) {
    if (ringT == ringH) return false;
    *out = ring[ringT];
    ringT = (ringT + 1U) % RING;
    return true;
}
uint32_t can_rx_lost(void) { return gLost; }
uint32_t can_rx_peak(void) { return gPeak; }

void MCAN0_INST_IRQHandler(void) {
    if (DL_MCAN_getPendingInterrupt(MCAN0_INST) != DL_MCAN_IIDX_LINE1) return;
    uint32_t ir = DL_MCAN_getIntrStatus(MCAN0_INST);
    DL_MCAN_clearIntrStatus(MCAN0_INST, ir, DL_MCAN_INTR_SRC_MCAN_LINE_1);
    if (ir & DL_MCAN_INTERRUPT_RF0L) gLost++;
    for (;;) {
        DL_MCAN_RxFIFOStatus fs;
        fs.num = DL_MCAN_RX_FIFO_NUM_0;
        DL_MCAN_getRxFIFOStatus(MCAN0_INST, &fs);
        if (fs.fillLvl == 0U) break;
        DL_MCAN_RxBufElement e;
        DL_MCAN_readMsgRam(MCAN0_INST, DL_MCAN_MEM_TYPE_FIFO, 0U, DL_MCAN_RX_FIFO_NUM_0, &e);
        DL_MCAN_writeRxFIFOAck(MCAN0_INST, DL_MCAN_RX_FIFO_NUM_0, fs.getIdx);
        uint32_t n = (ringH + 1U) % RING;
        if (n == ringT) { gLost++; continue; }
        can_frame_t* f = &ring[ringH];
        f->ext = e.xtd ? 1U : 0U;
        f->id = e.xtd ? (e.id & 0x1FFFFFFFU) : ((e.id >> 18U) & 0x7FFU);
        f->fd = e.fdf ? 1U : 0U;
        f->rtr = e.rtr ? 1U : 0U;
        f->len = e.fdf ? dlcLen[e.dlc & 15U] : (uint8_t)(e.dlc > 8U ? 8U : e.dlc);
        f->ts_us = bsp_micros();
        memcpy(f->data, e.data, f->len);
        ringH = n;
        uint32_t fill = (ringH + RING - ringT) % RING;
        if (fill > gPeak) gPeak = fill;
    }
}

void bsp_init(void) {
    SYSCFG_DL_init();
    SysTick_Config(32000U);
    NVIC_SetPriority(SysTick_IRQn, 0); /* same level as the MCAN and UART interrupts, so they cannot cut into the tick handler between its entry and the increment */
    NVIC_EnableIRQ(UART_0_INST_INT_IRQN);
}
