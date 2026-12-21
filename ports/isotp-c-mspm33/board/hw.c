/* Hardware layer for the isotp-c checks on the LP-MSPM33C321A; hw.h is ports/isotp-c-c2000/board/hw.h.
 * UC12 on PA10 and PA11 at 115200 baud, the core's cycle counter as the clock, CANFD0 in internal loopback with no CAN pin configured.
 * Classic CAN, 11-bit identifiers. Message RAM: 16 receive and 4 transmit elements of 16 bytes. Polled, no interrupts. */
#include <string.h>
#include "ti_msp_dl_config.h"
#include "hw.h"
#define RX_ELEMS 16U
#define TX_ELEMS 4U
#define ELEM_BYTES 16U                 /* 8 octets of header, 8 of data */
#define CAN_CLK 40000000UL

void hw_init(void)
{
    SYSCFG_DL_init();
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0U; DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}
void hw_putc(int c) { while (DL_UART_isTXFIFOFull(UART_0_INST)) {} DL_UART_transmitData(UART_0_INST, (uint8_t)c); }
unsigned long hw_cycles(void) { return DWT->CYCCNT; }
void hw_led(int on) { if (on) DL_GPIO_setPins(GPIO_LEDS_PORT, GPIO_LEDS_USER_LED_1_PIN); else DL_GPIO_clearPins(GPIO_LEDS_PORT, GPIO_LEDS_USER_LED_1_PIN); }

int hw_can_init(unsigned long bps)
{
    DL_MCAN_BitTimingParams bt = {0};  /* 20 time quanta a bit: 1 sync, 15 before and 4 after the sample point (80 %) */
    bt.nomRatePrescalar = CAN_CLK / (20UL * bps) - 1U; bt.nomTimeSeg1 = 14U; bt.nomTimeSeg2 = 3U; bt.nomSynchJumpWidth = 3U;
    bt.dataRatePrescalar = bt.nomRatePrescalar; bt.dataTimeSeg1 = 14U; bt.dataTimeSeg2 = 3U; bt.dataSynchJumpWidth = 3U;
    DL_MCAN_InitParams ip = {0};
    ip.wdcPreload = 255; ip.wkupReqEnable = true; ip.autoWkupEnable = true; ip.emulationEnable = true;
    DL_MCAN_ConfigParams cp = {0};
    cp.timeoutSelect = DL_MCAN_TIMEOUT_SELECT_CONT; cp.timeoutPreload = 65535;
    cp.filterConfig.rrfs = true; cp.filterConfig.rrfe = true;
    cp.filterConfig.anfs = 0;          /* standard frames go to receive FIFO 0 */
    cp.filterConfig.anfe = 2;          /* extended frames are rejected */
    DL_MCAN_MsgRAMConfigParams mp = {0};
    mp.rxFIFO0startAddr = 0U; mp.rxFIFO0size = RX_ELEMS; mp.txStartAddr = RX_ELEMS * ELEM_BYTES; mp.txFIFOSize = TX_ELEMS;
    mp.rxFIFO1startAddr = mp.rxBufStartAddr = mp.txStartAddr + TX_ELEMS * ELEM_BYTES;
    mp.txBufElemSize = mp.rxBufElemSize = mp.rxFIFO0ElemSize = mp.rxFIFO1ElemSize = DL_MCAN_ELEM_SIZE_8BYTES;

    NVIC_DisableIRQ(CANFD0_INT_IRQn);
    while (!DL_MCAN_isMemInitDone(CANFD0)) {}
    DL_MCAN_setOpMode(CANFD0, DL_MCAN_OPERATION_MODE_SW_INIT);
    while (DL_MCAN_getOpMode(CANFD0) != DL_MCAN_OPERATION_MODE_SW_INIT) {}
    DL_MCAN_init(CANFD0, &ip);
    DL_MCAN_config(CANFD0, &cp);
    if (DL_MCAN_setBitTime(CANFD0, &bt) != 0 || DL_MCAN_msgRAMConfig(CANFD0, &mp) != 0) return -1;
    DL_MCAN_lpbkModeEnable(CANFD0, DL_MCAN_LPBK_MODE_INTERNAL, true);
    DL_MCAN_setOpMode(CANFD0, DL_MCAN_OPERATION_MODE_NORMAL);
    while (DL_MCAN_getOpMode(CANFD0) != DL_MCAN_OPERATION_MODE_NORMAL) {}
    return 0;
}
int hw_can_tx_free(void) { DL_MCAN_TxFIFOStatus st; DL_MCAN_getTxFIFOQueStatus(CANFD0, &st); return st.freeLvl != 0U; }
void hw_can_send(unsigned long id, unsigned dlc, const unsigned char *data)
{
    static DL_MCAN_TxBufElement tx; DL_MCAN_TxFIFOStatus st; unsigned i;
    DL_MCAN_getTxFIFOQueStatus(CANFD0, &st);
    memset(&tx, 0, sizeof tx);
    tx.id = (uint32_t)id << 18; tx.dlc = dlc;      /* an 11-bit identifier sits in bits 18 to 28 of the element */
    for (i = 0; i < dlc; i++) tx.data[i] = data[i];
    DL_MCAN_writeMsgRam(CANFD0, DL_MCAN_MEM_TYPE_BUF, st.putIdx, &tx);
    DL_MCAN_TXBufAddReq(CANFD0, st.putIdx);
}
static unsigned fill(DL_MCAN_RxFIFOStatus *fs) { fs->num = DL_MCAN_RX_FIFO_NUM_0; DL_MCAN_getRxFIFOStatus(CANFD0, fs); return fs->fillLvl; }
int hw_can_pending(void) { DL_MCAN_RxFIFOStatus fs; return fill(&fs) != 0U; }
int hw_can_recv(unsigned long *id, unsigned *dlc, unsigned char *data)
{
    static DL_MCAN_RxBufElement e; DL_MCAN_RxFIFOStatus fs; unsigned i;
    if (fill(&fs) == 0U) return 0;
    DL_MCAN_readMsgRam(CANFD0, DL_MCAN_MEM_TYPE_FIFO, 0U, DL_MCAN_RX_FIFO_NUM_0, &e);
    DL_MCAN_writeRxFIFOAck(CANFD0, DL_MCAN_RX_FIFO_NUM_0, fs.getIdx);
    *id = e.xtd ? 0xFFFFFFFFUL : (e.id >> 18) & 0x7FFU; *dlc = e.dlc > 8U ? 8U : e.dlc;
    for (i = 0; i < *dlc; i++) data[i] = (unsigned char)e.data[i];
    return 1;
}
unsigned long hw_can_status(void) { DL_MCAN_ProtocolStatus ps; DL_MCAN_getProtocolStatus(CANFD0, &ps); return ps.lastErrCode; }
