/*
 * MCAN message RAM diagnosis, LP-AM13E230. No libcanard: SDK MCAN driver, internal loopback, one frame at a time through a chosen transmit element.
 * One image runs a table of configurations (transmit element count and mode, receive FIFO size, frame type, section start addresses) and prints, per
 * configuration, frames sent and returned per transmit element and the MCAN registers at the first loss. Console: UC4 at 115200.
 * Message RAM probe first: a counting pattern is written over the first 4096 bytes behind the MCAN base and read back.
 */
#include <string.h>
#include "device.h"
#include "ti_sdk_dl_config.h"
#define MCAN0_INST APP_MCAN_0_INST
#define CPU_MHZ (CPUCLK_FREQ_HZ / 1000000U)
#define FRAMES 64U
static void putc_(char c) { while (DL_UART_isTXFIFOFull(UART_0_INST)) {} DL_UART_transmitData(UART_0_INST, (uint8_t)c); }
static void pc(int c) { if (c == '\n') putc_('\r'); putc_((char)c); }
static void ps(const char* s) { while (*s) pc(*s++); }
static void pu(unsigned long v) { char b[12]; unsigned n = 0; do { b[n++] = (char)('0' + (unsigned)(v % 10UL)); v /= 10UL; } while (v); while (n) pc(b[--n]); }
static void px(unsigned long v) { ps("0x"); for (int i = 28; i >= 0; i -= 4) pc("0123456789abcdef"[(v >> i) & 15U]); }
static void kv(const char* k, unsigned long v) { ps(k); pc('='); pu(v); pc(' '); }
static void kx(const char* k, unsigned long v) { ps(k); pc('='); px(v); pc(' '); }
static void tick_init(void) { SysTick->LOAD = 0x00FFFFFFU; SysTick->VAL = 0U; SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk; }
static uint32_t tick_now(void) { return SysTick->VAL & 0x00FFFFFFU; }
static uint32_t tick_since(uint32_t t0) { return (t0 - tick_now()) & 0x00FFFFFFU; }

typedef struct { const char* name; unsigned mode; /* 0 TX FIFO, 1 TX queue, 2 dedicated buffers */ unsigned txn, rxn, fd, esz; /* esz: bytes per element incl. 8 header */
                 unsigned rxaddr, txaddr; } cfg_t;
/* Element size code for DL_MCAN_ELEM_SIZE_*: 16 -> 8 octets of data, 72 -> 64 octets. */
#define RXA(rxn, esz) 0U
static const cfg_t CFG[] = {
  /* name            mode txn rxn fd esz  rxaddr txaddr      layout: RX first, TX behind it (the port's layout) */
  {"fifo-4-4-fd",     0,  4,  4, 1, 72,    0,  288},
  {"fifo-5-5-fd",     0,  5,  5, 1, 72,    0,  360},
  {"fifo-6-6-fd",     0,  6,  6, 1, 72,    0,  432},
  {"fifo-7-7-fd",     0,  7,  7, 1, 72,    0,  504},
  {"fifo-8-8-fd",     0,  8,  8, 1, 72,    0,  576},
  {"fifo-16-16-fd",   0, 16, 16, 1, 72,    0, 1152},
  {"fifo-32-32-fd",   0, 32, 32, 1, 72,    0, 2304},
  {"fifo-8-4-fd",     0,  8,  4, 1, 72,    0,  288},   /* 8 TX, RX 4: TX ends at 288+576=864, inside 1024 */
  {"fifo-4-8-fd",     0,  4,  8, 1, 72,    0,  576},
  {"fifo-8-6-fd",     0,  8,  6, 1, 72,    0,  432},   /* 14 elements of 72 bytes = 1008 bytes: the most that fits in 1024 */
  {"fifo-6-8-fd",     0,  6,  8, 1, 72,    0,  576},
  {"queue-8-8-fd",    1,  8,  8, 1, 72,    0,  576},
  {"dedic-8-8-fd",    2,  8,  8, 1, 72,    0,  576},
  {"fifo-8-8-classic",0,  8,  8, 0, 72,    0,  576},
  {"fifo-8-8-8oct",   0,  8,  8, 0, 16,    0,  128},   /* 16-byte elements: RX 128 bytes, TX 128 bytes */
  {"fifo-16-16-8oct", 0, 16, 16, 0, 16,    0,  256},
  {"fifo-32-32-8oct", 0, 32, 32, 0, 16,    0,  512},
  {"fifo-8-8-fd-txfirst",0,8, 8, 1, 72,  576,    0},   /* same sizes, TX section first, RX behind it: the overflow lands on the RX FIFO */
  {"fifo-8-8-fd-gap", 0,  8,  8, 1, 72,  400,    0},   /* 8 TX at 0..576, RX at 400: overlap on purpose */
};
#define NCFG (sizeof CFG / sizeof CFG[0])
static const char* gName;

static int bring_up(const cfg_t* c) {
    DL_MCAN_InitParams ip = {0};
    ip.fdMode = true; ip.brsEnable = true; ip.wdcPreload = 255; ip.wkupReqEnable = true; ip.autoWkupEnable = true; ip.emulationEnable = true;
    ip.tdcEnable = true; ip.tdcConfig.tdcf = 4; ip.tdcConfig.tdco = 19;
    DL_MCAN_ConfigParams cp = {0};
    cp.tsPrescalar = 15; cp.timeoutSelect = DL_MCAN_TIMEOUT_SELECT_CONT; cp.timeoutPreload = 65535;
    cp.filterConfig.rrfs = true; cp.filterConfig.rrfe = true; cp.filterConfig.anfs = 2; cp.filterConfig.anfe = 0;
    DL_MCAN_BitTimingParams bt = {0};
    bt.nomRatePrescalar = 4; bt.nomTimeSeg1 = 17; bt.nomTimeSeg2 = 2; bt.nomSynchJumpWidth = 2;
    bt.dataRatePrescalar = 0; bt.dataTimeSeg1 = 18; bt.dataTimeSeg2 = 6; bt.dataSynchJumpWidth = 6;
    uint32_t sz = (c->esz == 16U) ? DL_MCAN_ELEM_SIZE_8BYTES : DL_MCAN_ELEM_SIZE_64BYTES;
    DL_MCAN_MsgRAMConfigParams mp = {0};
    mp.txStartAddr = c->txaddr;
    if (c->mode == 2U) { mp.txBufNum = c->txn; mp.txFIFOSize = 0; } else { mp.txBufNum = 0; mp.txFIFOSize = c->txn; mp.txBufMode = (c->mode == 1U); }
    mp.txBufElemSize = sz;
    mp.rxFIFO0startAddr = c->rxaddr; mp.rxFIFO0size = c->rxn; mp.rxFIFO0ElemSize = sz;
    mp.rxBufElemSize = sz; mp.rxFIFO1ElemSize = sz;
    uint32_t tx_end = c->txaddr + c->txn * c->esz, rx_end = c->rxaddr + c->rxn * c->esz;
    mp.rxBufStartAddr = (tx_end > rx_end ? tx_end : rx_end); mp.rxFIFO1startAddr = mp.rxBufStartAddr;
    DL_MCAN_setOpMode(MCAN0_INST, DL_MCAN_OPERATION_MODE_SW_INIT);
    while (DL_MCAN_getOpMode(MCAN0_INST) != DL_MCAN_OPERATION_MODE_SW_INIT) {}
    DL_MCAN_init(MCAN0_INST, &ip);
    DL_MCAN_config(MCAN0_INST, &cp);
    if (DL_MCAN_setBitTime(MCAN0_INST, &bt) != 0) return -3;
    if (DL_MCAN_msgRAMConfig(MCAN0_INST, &mp) != 0) return -4;
    DL_MCAN_setExtIDAndMask(MCAN0_INST, 0x1FFFFFFFU);
    DL_MCAN_lpbkModeEnable(MCAN0_INST, DL_MCAN_LPBK_MODE_INTERNAL, true);
    DL_MCAN_setOpMode(MCAN0_INST, DL_MCAN_OPERATION_MODE_NORMAL);
    while (DL_MCAN_getOpMode(MCAN0_INST) != DL_MCAN_OPERATION_MODE_NORMAL) {}
    return 0;
}

static void regs(void) {
    MCAN_MCAN_Regs* r = &MCAN0_INST->MCANSS.MCAN;
    ps("  REGS "); kx("TXBRP", r->MCAN_TXBRP); kx("TXBTO", r->MCAN_TXBTO); kx("TXBCF", r->MCAN_TXBCF); kx("TXFQS", r->MCAN_TXFQS); kx("RXF0S", r->MCAN_RXF0S);
    kx("IR", r->MCAN_IR); kx("PSR", r->MCAN_PSR); kx("ECR", r->MCAN_ECR); kx("TXBC", r->MCAN_TXBC); kx("RXF0C", r->MCAN_RXF0C); kx("RXBC", r->MCAN_RXBC);
    kx("TXESC", r->MCAN_TXESC); kx("RXESC", r->MCAN_RXESC); kx("NDAT1", r->MCAN_NDAT1); kx("TXEFS", r->MCAN_TXEFS); pc('\n');
}

static void run(const cfg_t* c) {
    gName = c->name;
#ifndef RUN_BEYOND
    if (c->txaddr + c->txn * c->esz > 1152U || c->rxaddr + c->rxn * c->esz > 1152U) { ps("SKIP "); ps(c->name); ps(" (a section ends beyond byte 1152; build with -DRUN_BEYOND)\n"); return; }
#endif
    ps("CFG "); ps(c->name); ps(" mode="); ps(c->mode == 0 ? "txfifo" : c->mode == 1 ? "txqueue" : "dedicated"); pc(' ');
    kv("txn", c->txn); kv("rxn", c->rxn); kv("fd", c->fd); kv("esz", c->esz); kv("rx_start", c->rxaddr); kv("rx_end", c->rxaddr + c->rxn * c->esz);
    kv("tx_start", c->txaddr); kv("tx_end", c->txaddr + c->txn * c->esz); pc('\n');
    int r = bring_up(c);
    if (r != 0) { ps("  INIT FAILED "); pu((unsigned long)-r); pc('\n'); return; }
    unsigned sent[64] = {0}, got[64] = {0}; unsigned bad = 0, lost = 0, stuck = 0, first = 1;
    static DL_MCAN_TxBufElement tx; static DL_MCAN_RxBufElement e;
    for (unsigned n = 0; n < FRAMES; n++) {
        unsigned idx;
        if (c->mode == 2U) idx = n % c->txn;
        else { DL_MCAN_TxFIFOStatus st; DL_MCAN_getTxFIFOQueStatus(MCAN0_INST, &st); if (st.freeLvl == 0U) { stuck++; break; } idx = st.putIdx; }
        memset(&tx, 0, sizeof tx);
        tx.id = 0x100U + n; tx.xtd = 1U; tx.fdf = c->fd ? 1U : 0U; tx.brs = c->fd ? 1U : 0U;
        tx.dlc = (c->esz == 16U) ? 8U : (c->fd ? 15U : 8U);   /* 8 octets, or 64 octets for FD */
        unsigned len = (tx.dlc == 15U) ? 64U : 8U;
        for (unsigned i = 0; i < len; i++) tx.data[i] = (uint8_t)(n + i);
        DL_MCAN_writeMsgRam(MCAN0_INST, DL_MCAN_MEM_TYPE_BUF, idx, &tx);
        DL_MCAN_TXBufAddReq(MCAN0_INST, idx);
        sent[idx]++;
        uint32_t t0 = tick_now(); int ok = 0;
        while (tick_since(t0) < 20000U * CPU_MHZ) {
            DL_MCAN_RxFIFOStatus fs; fs.num = DL_MCAN_RX_FIFO_NUM_0; DL_MCAN_getRxFIFOStatus(MCAN0_INST, &fs);
            if (fs.fillLvl) {
                memset(&e, 0, sizeof e);
                DL_MCAN_readMsgRam(MCAN0_INST, DL_MCAN_MEM_TYPE_FIFO, 0U, DL_MCAN_RX_FIFO_NUM_0, &e);
                DL_MCAN_writeRxFIFOAck(MCAN0_INST, DL_MCAN_RX_FIFO_NUM_0, fs.getIdx);
                int good = (e.id == 0x100U + n);
                for (unsigned i = 0; good && i < len; i++) if (e.data[i] != (uint8_t)(n + i)) good = 0;
                if (good) { got[idx]++; ok = 1; } else { bad++; ps("  BAD frame="); pu(n); ps(" elem="); pu(idx); ps(" id="); px(e.id); ps(" d0="); pu(e.data[0]); pc('\n'); regs(); }
                break;
            }
        }
        if (!ok) {
            lost++;
            if (first) { first = 0; ps("  LOST frame="); pu(n); ps(" element="); pu(idx); pc('\n'); regs(); }
            MCAN0_INST->MCANSS.MCAN.MCAN_TXBCR = 0xFFFFFFFFU;   /* cancel what is left so the next frame starts clean */
            for (volatile unsigned w = 0; w < 20000U; w++) {}
        }
    }
    ps("RES "); ps(c->name); pc(' '); kv("frames", FRAMES); kv("lost", lost); kv("bad", bad); kv("stuck", stuck); pc('\n');
    ps("  PER-ELEMENT sent/got:"); for (unsigned i = 0; i < c->txn && i < 64U; i++) { pc(' '); pu(i); pc('='); pu(sent[i]); pc('/'); pu(got[i]); } pc('\n');
}

static void ram_probe(void) {
    volatile uint32_t* m = (volatile uint32_t*)(uintptr_t)MCAN0_BASE;
    DL_MCAN_setOpMode(MCAN0_INST, DL_MCAN_OPERATION_MODE_SW_INIT);
    while (DL_MCAN_getOpMode(MCAN0_INST) != DL_MCAN_OPERATION_MODE_SW_INIT) {}
    /* walk up in 64-byte steps; print the offset before touching it, so a bus fault leaves the offset of the first word that is not RAM as the last line */
    unsigned bad = 0;
    for (unsigned off = 0; off < 2048U; off += 64U) {
        ps("PROBE off="); pu(off); pc('\n');
        while (!DL_UART_isTXFIFOEmpty(UART_0_INST) || DL_UART_isBusy(UART_0_INST)) {}
        for (unsigned w = off / 4U; w < off / 4U + 16U; w++) m[w] = 0xA5000000U | w;
        for (unsigned w = off / 4U; w < off / 4U + 16U; w++) if (m[w] != (0xA5000000U | w)) bad++;
    }
    ps("RAMPROBE tested_bytes=2048 "); kv("readback_bad_words", bad); pc('\n');
}

int main(void) {
    Device_Init();
    SYSCFG_DL_init();
    tick_init();
    ps("\n\nMCAN message RAM diagnosis, LP-AM13E230\n");
    NVIC_DisableIRQ(MCAN0_INT_IRQn);
    while (!DL_MCAN_isMemInitDone(MCAN0_INST)) {}
    DL_MCAN_setModuleClockDivider(MCAN0_INST, MCAN_CLKDIV_RATIO_DIV_BY_1_);
    ram_probe();
    for (unsigned i = 0; i < NCFG; i++) run(&CFG[i]);
    ps("DONE\n");
    for (;;) { if (!DL_UART_isRXFIFOEmpty(UART_0_INST) && DL_UART_receiveData(UART_0_INST) == 'R') { ps("REBOOT\n"); while (!DL_UART_isTXFIFOEmpty(UART_0_INST) || DL_UART_isBusy(UART_0_INST)) {} DL_SYSCTL_resetDevice(DL_SYSCTL_RESET_SYS); } }
}
