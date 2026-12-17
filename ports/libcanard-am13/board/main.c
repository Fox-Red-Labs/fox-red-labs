/*
 * libcanard checks on the LP-AM13E230. The checks themselves are board/test_core.c, the file the Mac build uses too. This file is the board's frame link:
 * every frame libcanard hands over goes through the chip's CAN FD block (MCAN0, internal loopback: the transmitter feeds its own receiver inside the chip,
 * the pins carry nothing) and is read back from receive FIFO 0 before the library sees it. Frames are 29-bit identifiers, classic CAN (up to 8 octets) or
 * CAN FD with bit-rate switching (up to 64 octets). The console is UC4, the probe's serial port, 115200 baud. No interrupts, no RTOS.
 * Bit rates: 1 Mbit/s in the arbitration phase, 4 Mbit/s in the data phase of an FD frame with BRS (CAN clock 100 MHz from the system PLL).
 * Time base: SysTick, 24 bits, CPU clock (200 MHz).
 */
#include <stdarg.h>
#include <string.h>
#include "device.h"
#include "ti_sdk_dl_config.h"
#include "canard.h"
#include "test_core.h"

#define CYC_PER_US (CPUCLK_FREQ_HZ / 1000000U)
#define CAN_CLK_KHZ (CANCLK_FREQ_HZ / 1000U)
#define NOM_KBPS 1000U
#define DATA_KBPS 4000U
#define TQ_KHZ 20000U            /* nominal time quantum 20 MHz */
#define NOM_PRESC (CAN_CLK_KHZ / TQ_KHZ)
#define ELEM_BYTES 72U           /* 8 octets of header and 64 of data */
#ifndef RX_ELEMS
#define RX_ELEMS 4U
#endif
#ifndef TX_ELEMS
#define TX_ELEMS 4U
#endif
#define RX_ADDR 0U
#define TX_ADDR (RX_ADDR + RX_ELEMS * ELEM_BYTES)
#define MCAN0_INST APP_MCAN_0_INST

/* ------------------------------------------------------------------ console */
static void putc_(char c) { while (DL_UART_isTXFIFOFull(UART_0_INST)) {} DL_UART_transmitData(UART_0_INST, (uint8_t)c); }
void plat_putc(int c) { if (c == '\n') putc_('\r'); putc_((char)c); }
static void puts_(const char* s) { while (*s) plat_putc(*s++); }
static void putu(unsigned long v) { char b[12]; unsigned n = 0; do { b[n++] = (char)('0' + (unsigned)(v % 10UL)); v /= 10UL; } while (v); while (n) plat_putc(b[--n]); }
static void kvu(const char* k, unsigned long v) { puts_(k); plat_putc('='); putu(v); plat_putc(' '); }

void app_assert_fail(int line) { puts_("ASSERT canard.c line "); putu((unsigned long)line); plat_putc('\n'); for (;;) {} }

/* ------------------------------------------------------------------ time */
static void tick_init(void) { SysTick->LOAD = 0x00FFFFFFU; SysTick->VAL = 0U; SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk; }
static uint32_t tick_now(void) { return SysTick->VAL & 0x00FFFFFFU; }
static uint32_t tick_since(uint32_t t0) { return (t0 - tick_now()) & 0x00FFFFFFU; }   /* cycles, valid below 83.9 ms at 200 MHz */
static unsigned long cycles_up(void) { return (0U - tick_now()) & 0x00FFFFFFU; }       /* counts up, 24 bits */

/* ------------------------------------------------------------------ MCAN bit timing and message RAM */
static DL_MCAN_BitTimingParams gBt;
static uint32_t gTdco;
static int calcTiming(uint32_t nomKbps, uint32_t dataKbps, DL_MCAN_BitTimingParams* t, uint32_t* tdco) {
    uint32_t n = TQ_KHZ / nomKbps; /* time quanta per bit */
    if (nomKbps == 0U || n < 8U || n > 80U || (n * nomKbps) != TQ_KHZ) return -1;
    uint32_t s2 = n / 8U; /* quanta after the sample point */
    t->nomRatePrescalar = NOM_PRESC - 1U; /* register value = prescaler - 1 */
    t->nomTimeSeg2 = s2 - 1U;
    t->nomTimeSeg1 = n - 1U - s2 - 1U;
    t->nomSynchJumpWidth = (s2 > 16U ? 16U : s2) - 1U;
    uint32_t p, d = 0;
    for (p = 1U; p <= 32U; p++) {
        uint32_t q = CAN_CLK_KHZ / p;
        if (q % dataKbps == 0U && q / dataKbps >= 4U && q / dataKbps <= 32U) { d = q / dataKbps; break; }
    }
    if (d == 0U || d > 32U) return -2;
    uint32_t e2 = d / 4U < 1U ? 1U : d / 4U; /* quanta after the sample point, 75 to 80 % sample */
    if (e2 > 8U) e2 = 8U;
    t->dataRatePrescalar = p - 1U;
    t->dataTimeSeg2 = e2 - 1U;
    t->dataTimeSeg1 = d - 1U - e2 - 1U;
    t->dataSynchJumpWidth = e2 - 1U;
    *tdco = (p * (d - e2)) > 127U ? 127U : (p * (d - e2));
    return 0;
}

static int mcan_init(void) {
    uint32_t tdco;
    DL_MCAN_BitTimingParams bt;
    if (calcTiming(NOM_KBPS, DATA_KBPS, &bt, &tdco) != 0) return -1;
    gBt = bt; gTdco = tdco;
    DL_MCAN_InitParams ip = {0};
    ip.fdMode = true; ip.brsEnable = true; ip.wdcPreload = 255;
    ip.wkupReqEnable = true; ip.autoWkupEnable = true; ip.emulationEnable = true;
    ip.tdcEnable = true; ip.tdcConfig.tdcf = 4; ip.tdcConfig.tdco = tdco;
    DL_MCAN_ConfigParams cp = {0};
    cp.tsPrescalar = 15; cp.timeoutSelect = DL_MCAN_TIMEOUT_SELECT_CONT; cp.timeoutPreload = 65535;
    cp.filterConfig.rrfs = true; cp.filterConfig.rrfe = true;
    cp.filterConfig.anfs = 2; /* standard frames that match no filter are rejected */
    cp.filterConfig.anfe = 0; /* extended frames that match no filter go to receive FIFO 0 */
    DL_MCAN_MsgRAMConfigParams mp = {0};
    mp.flssa = 0U; mp.lss = 0U; mp.flesa = 0U; mp.lse = 0U; /* no filter elements */
    mp.txStartAddr = TX_ADDR; mp.txBufNum = 0; mp.txFIFOSize = TX_ELEMS; mp.txBufMode = 0;
    mp.txBufElemSize = DL_MCAN_ELEM_SIZE_64BYTES;
    mp.rxFIFO0startAddr = RX_ADDR; mp.rxFIFO0size = RX_ELEMS; mp.rxFIFO0waterMark = 0; mp.rxFIFO0OpMode = 0;
    mp.rxFIFO0ElemSize = DL_MCAN_ELEM_SIZE_64BYTES;
    mp.rxBufElemSize = DL_MCAN_ELEM_SIZE_64BYTES; mp.rxFIFO1ElemSize = DL_MCAN_ELEM_SIZE_64BYTES;
    mp.rxBufStartAddr = TX_ADDR + TX_ELEMS * ELEM_BYTES; mp.rxFIFO1startAddr = mp.rxBufStartAddr;

    NVIC_DisableIRQ(MCAN0_INT_IRQn);
    while (!DL_MCAN_isMemInitDone(MCAN0_INST)) {}
    DL_MCAN_setModuleClockDivider(MCAN0_INST, MCAN_CLKDIV_RATIO_DIV_BY_1_); /* the SysConfig output does not write the divider */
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

/* ------------------------------------------------------------------ the frame link */
static unsigned long gSent, gRcvd, gLost;
static unsigned rx_ready(void) { DL_MCAN_RxFIFOStatus fs; fs.num = DL_MCAN_RX_FIFO_NUM_0; DL_MCAN_getRxFIFOStatus(MCAN0_INST, &fs); return fs.fillLvl; }

/* put one frame in the transmit FIFO; brs is set separately so a check can send an FD frame without bit-rate switching */
static int hw_send(uint32_t id, const unsigned char* d, unsigned len, int fd, int brs) {
    DL_MCAN_TxFIFOStatus st;
    DL_MCAN_getTxFIFOQueStatus(MCAN0_INST, &st);
    if (st.freeLvl == 0U) return 0;
    static DL_MCAN_TxBufElement tx;
    memset(&tx, 0, sizeof tx);
    tx.id = id; tx.xtd = 1U; tx.dlc = canard_len_to_dlc[len]; tx.fdf = fd ? 1U : 0U; tx.brs = brs ? 1U : 0U;
    for (unsigned i = 0; i < len; i++) tx.data[i] = d[i];
    DL_MCAN_writeMsgRam(MCAN0_INST, DL_MCAN_MEM_TYPE_BUF, st.putIdx, &tx);
    DL_MCAN_TXBufAddReq(MCAN0_INST, st.putIdx);
    return 1;
}
static int hw_recv(uint32_t* id, unsigned char* d, unsigned* len, unsigned* dlc, int* fdf, int* brs) {
    if (rx_ready() == 0U) return 0;
    DL_MCAN_RxFIFOStatus fs; fs.num = DL_MCAN_RX_FIFO_NUM_0; DL_MCAN_getRxFIFOStatus(MCAN0_INST, &fs);
    static DL_MCAN_RxBufElement e;
    DL_MCAN_readMsgRam(MCAN0_INST, DL_MCAN_MEM_TYPE_FIFO, 0U, DL_MCAN_RX_FIFO_NUM_0, &e);
    DL_MCAN_writeRxFIFOAck(MCAN0_INST, DL_MCAN_RX_FIFO_NUM_0, fs.getIdx);
    *id = e.id & 0x1FFFFFFFU; *dlc = e.dlc; *len = canard_dlc_to_len[e.dlc & 15U]; *fdf = e.fdf ? 1 : 0; *brs = e.brs ? 1 : 0;
    if (e.xtd == 0U) *id |= 0x80000000U; /* a standard frame would show here as a different identifier and fail the check */
    for (unsigned i = 0; i < *len; i++) d[i] = (unsigned char)e.data[i];
    return 1;
}

int link_tx(uint32_t id, const unsigned char* d, unsigned len, int fd) {
    if (gSent != gRcvd + gLost) return 0;   /* the previous frame has not come back yet */
    if (!hw_send(id, d, len, fd, fd)) return 0;
    gSent++;
    return 1;
}
int link_rx(uint32_t* id, unsigned char* d, unsigned* len, unsigned* dlc, int* fdf, int* brs) {
    if (!hw_recv(id, d, len, dlc, fdf, brs)) return 0;
    gRcvd++;
    return 1;
}
void link_wait(void) {
    if (gSent == gRcvd + gLost) return;
    uint32_t t0 = tick_now();
    while (rx_ready() == 0U) {
        if (tick_since(t0) > 20U * 1000U * CYC_PER_US) { gLost++; return; } /* 20 ms: a 64-octet frame at 1 Mbit/s takes 0.2 ms, so the frame is lost */
    }
}
unsigned long link_sent(void) { return gSent; }
unsigned long link_rcvd(void) { return gRcvd; }
unsigned long link_lost(void) { return gLost; }

static void info(void) {
    DL_MCAN_BitTimingParams b; DL_MCAN_getBitTime(MCAN0_INST, &b);
    puts_("INFO board cpu_hz="); putu(CPUCLK_FREQ_HZ); puts_(" can_clk_hz="); putu(CANCLK_FREQ_HZ); puts_(" sizeof(char)="); putu(sizeof(char));
    puts_(" sizeof(void*)="); putu(sizeof(void*)); puts_(" sizeof(canard_t)="); putu(sizeof(canard_t)); puts_(" sizeof(canard_subscription_t)="); putu(sizeof(canard_subscription_t)); plat_putc('\n');
    puts_("INFO mcan loopback=internal nominal_kbps="); putu(NOM_KBPS); puts_(" data_kbps="); putu(DATA_KBPS);
    puts_(" nom_prescaler="); putu(b.nomRatePrescalar + 1U); puts_(" nom_tseg1="); putu(b.nomTimeSeg1 + 1U); puts_(" nom_tseg2="); putu(b.nomTimeSeg2 + 1U);
    puts_(" data_prescaler="); putu(b.dataRatePrescalar + 1U); puts_(" data_tseg1="); putu(b.dataTimeSeg1 + 1U); puts_(" data_tseg2="); putu(b.dataTimeSeg2 + 1U);
    puts_(" tdco="); putu(gTdco); plat_putc('\n');
}

/* ------------------------------------------------------------------ board-only measurement: what bit-rate switching does to a frame's time */
/* One 64-octet FD frame sent alone, timed from the write of the transmit request to the frame appearing in the receive FIFO. brs 0: whole frame at
 * the arbitration rate; brs 1: data phase at the data rate. The wire time of the frame is computed from its bit count (no stuff bits counted). */
static void brs_time(void) {
    static unsigned char pl[64], d[64];
    for (unsigned i = 0; i < 64U; i++) pl[i] = (unsigned char)(i * 3U + 1U);
    for (int brs = 0; brs <= 1; brs++) {
        unsigned long sum = 0, mn = 0xFFFFFFFFUL, mx = 0; unsigned n = 0, bad = 0;
        for (unsigned r = 0; r < 20U; r++) {
            uint32_t rid; unsigned rl, rdlc; int rf, rb;
            uint32_t t0 = tick_now(), t1 = 0; int got = 0;
            if (!hw_send(0x1063E90BU, pl, 64U, 1, brs)) { bad++; continue; }
            while (tick_since(t0) < 20U * 1000U * CYC_PER_US) { if (rx_ready()) { t1 = tick_since(t0); got = 1; break; } }
            if (!got) { bad++; continue; }
            if (!hw_recv(&rid, d, &rl, &rdlc, &rf, &rb) || rid != 0x1063E90BU || rl != 64U || rf != 1 || rb != brs || memcmp(d, pl, 64) != 0) { bad++; continue; }
            n++; sum += t1; if (t1 < mn) mn = t1; if (t1 > mx) mx = t1;
        }
        /* Bit count of an FD frame with a 29-bit identifier and 64 octets, stuff bits not counted. Arbitration rate: SOF, base ID, SRR, IDE, extended ID, r1, FDF, res, BRS = 36 bits,
         * then ACK slot, ACK delimiter and 7 EOF bits = 9, in all 45. Data rate: ESI 1, DLC 4, data 512, stuff count 4, CRC 21, about 7 fixed stuff bits, CRC delimiter 1 = 550 bits.
         * Without BRS all 595 bits run at the arbitration rate. Interframe space is not included: the frame is in the receive FIFO before it. */
        unsigned nomBits = 45U, dataBits = 550U;
        unsigned long wire_x10 = brs ? ((unsigned long)nomBits * 10000UL / NOM_KBPS + (unsigned long)dataBits * 10000UL / DATA_KBPS) : ((unsigned long)(nomBits + dataBits) * 10000UL / NOM_KBPS);
        puts_("BRSTIME fd_64_octets brs="); putu((unsigned long)brs); plat_putc(' '); kvu("runs", n); kvu("bad", bad); kvu("mean_cycles", n ? sum / n : 0UL); kvu("min_cycles", mn); kvu("max_cycles", mx);
        kvu("mean_us_x10", n ? (sum / n) * 10UL / CYC_PER_US : 0UL); kvu("wire_us_x10_no_stuff_bits", wire_x10); plat_putc('\n');
    }
}

#ifdef DIAG
static void diag(void) {
    static unsigned char pl[8] = {1,2,3,4,5,6,7,8}, d[64];
    for (unsigned r = 0; r < 24U; r++) {
        DL_MCAN_TxFIFOStatus st; DL_MCAN_getTxFIFOQueStatus(MCAN0_INST, &st);
        DL_MCAN_RxFIFOStatus fs; fs.num = DL_MCAN_RX_FIFO_NUM_0; DL_MCAN_getRxFIFOStatus(MCAN0_INST, &fs);
        puts_("D r="); putu(r); puts_(" put="); putu(st.putIdx); puts_(" get="); putu(st.getIdx); puts_(" free="); putu(st.freeLvl); puts_(" rxfill="); putu(fs.fillLvl); puts_(" rxget="); putu(fs.getIdx); puts_(" rxput="); putu(fs.putIdx);
        uint32_t t0 = tick_now(); int ok = hw_send(0x1063E90BU, pl, 8U, 0, 0); int got = 0;
        while (tick_since(t0) < 5U * 1000U * CYC_PER_US) { if (rx_ready()) { got = 1; break; } }
        puts_(" sent="); putu(ok); puts_(" got="); putu(got); puts_(" ir=0x"); putu(DL_MCAN_getIntrStatus(MCAN0_INST)); 
        DL_MCAN_ProtocolStatus ps; DL_MCAN_getProtocolStatus(MCAN0_INST, &ps); puts_(" lec="); putu(ps.lastErrCode); puts_(" act="); putu(ps.act);
        DL_MCAN_ErrCntStatus ec; DL_MCAN_getErrCounters(MCAN0_INST, &ec); puts_(" tec="); putu(ec.transErrLogCnt); puts_(" rec="); putu(ec.recErrCnt);
        if (got) { uint32_t id; unsigned l, dl; int f, b; (void)hw_recv(&id, d, &l, &dl, &f, &b); puts_(" id=0x"); putu(id); puts_(" len="); putu(l); puts_(" d0="); putu(d[0]); }
        plat_putc('\n');
    }
}
#endif
int main(void) {
    Device_Init();
    SYSCFG_DL_init();
    tick_init();
    plat_cycles = cycles_up;
    plat_info = info;
    puts_("\n\nlibcanard on LP-AM13E230, MCAN0 internal loopback\n");
    int r = mcan_init();
    if (r != 0) { puts_("MCAN INIT FAILED "); putu((unsigned long)(-r)); plat_putc('\n'); }
#ifdef DIAG
    diag();
#endif
    int failed = test_main();
    brs_time();
    (void)failed;
    /* idle: LED toggles and "IDLE t=n" prints once a second; the byte 'R' on the console makes the chip reset itself (a system reset, no flash write) */
    for (unsigned i = 0;; i++) {
        for (unsigned s = 0; s < 1000U; s++) {
            uint32_t t0 = tick_now();
            while (tick_since(t0) < 1000U * CYC_PER_US) {
                if (!DL_UART_isRXFIFOEmpty(UART_0_INST) && DL_UART_receiveData(UART_0_INST) == 'R') {
                    puts_("REBOOT\n");
                    while (!DL_UART_isTXFIFOEmpty(UART_0_INST) || DL_UART_isBusy(UART_0_INST)) {}
                    DL_SYSCTL_resetDevice(DL_SYSCTL_RESET_SYS);
                }
            }
        }
        DL_GPIO_togglePins(GPIO_LED_PORT, GPIO_LED_LED4_PIN);
        puts_("IDLE t="); putu(i + 1U); plat_putc('\n');
    }
}
