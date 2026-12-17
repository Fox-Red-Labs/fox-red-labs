/*
 * CANopenNode driver for the TI AM13E230 MCAN controller (MCAN0), AM13 SDK DriverLib. Derived from the LP-MSPM0G3519 driver
 * (ports/canopennode/board/CO_driver.c); the receive and transmit logic is unchanged. Structure follows CANopenNode's
 * example/CO_driver_blank.c (Apache-2.0).
 *
 * Clock, pins and power come from SysConfig (board/canopen.syscfg); this file sets the MCAN clock divider, bit timing, message RAM and
 * internal loopback itself so the rates can change at run time. CAN clock: 100 MHz from the system PLL (CANCLK_FREQ_HZ), divider 1.
 * What differs from the MSPM0 driver: the generated header, the interrupt-source masks (DL_MCAN_INTR_SRC_*), the handler name,
 * the nominal prescaler (5, so the time quantum is 20 MHz as on the MSPM0 boards) and the explicit clock divider write.
 * Message RAM (bytes): standard filter at 0, extended filter at 8, receive FIFO 0 at 32 (32 elements), transmit FIFO after it (8 elements); elements are 16 bytes
 * (8 byte header + 8 data bytes). Standard identifiers only; extended frames are rejected by the controller.
 */
#include "ti_sdk_dl_config.h"
#include "301/CO_driver.h"

#define CAN_CLK_KHZ     (CANCLK_FREQ_HZ / 1000U)
#define TQ_KHZ          20000U /* nominal time quantum 20 MHz */
#define NOM_PRESC       (CAN_CLK_KHZ / TQ_KHZ)
#define RX_FIFO_ELEMS   32U
#define TX_FIFO_ELEMS   8U
#define RX_FIFO_ADDR    32U
#define TX_FIFO_ADDR    (RX_FIFO_ADDR + RX_FIFO_ELEMS * 16U)
#define MCAN_IRQS       (DL_MCAN_INTR_SRC_RX_FIFO0_NEW_MSG | DL_MCAN_INTR_SRC_RX_FIFO0_MSG_LOST | DL_MCAN_INTR_SRC_TRANS_COMPLETE | DL_MCAN_INTR_SRC_BUS_OFF_STATUS | DL_MCAN_INTR_SRC_ERR_PASSIVE)
#define MCAN0_INST      APP_MCAN_0_INST
#define MCAN0_INST_INT_IRQN MCAN0_INT_IRQn

static CO_CANmodule_t* gMod;
static volatile uint32_t gRxLost, gBusOff;
static uint32_t gNomKbps = 500, gDataKbps = 0;

/* ---- interrupt lock, counted ---- */
static volatile uint32_t gLockDepth;
static volatile uint32_t gLockPrimask;
void CO_irqLock(void) {
    uint32_t pm = __get_PRIMASK();
    __disable_irq();
    if (gLockDepth++ == 0U) gLockPrimask = pm;
}
void CO_irqUnlock(void) {
    if (--gLockDepth == 0U && gLockPrimask == 0U) __enable_irq();
}

/* ---- bit timing from a rate in kbit/s ---- */
/* nominal: prescaler NOM_PRESC (20 MHz time quantum), 87.5 % sample point; data: smallest prescaler that divides evenly */
static int calcTiming(uint32_t nomKbps, uint32_t dataKbps, DL_MCAN_BitTimingParams* t, uint32_t* tdco) {
    uint32_t n = TQ_KHZ / nomKbps; /* time quanta per bit */
    if (nomKbps == 0U || n < 8U || n > 80U || (n * nomKbps) != TQ_KHZ) return -1;
    uint32_t s2 = n / 8U; /* quanta after the sample point */
    t->nomRatePrescalar = NOM_PRESC - 1U; /* register value = prescaler - 1 */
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
    uint32_t e2 = d / 4U < 1U ? 1U : d / 4U; /* quanta after sample point, 75 to 80 % sample */
    if (e2 > 8U) e2 = 8U;
    t->dataRatePrescalar = p - 1U;
    t->dataTimeSeg2 = e2 - 1U;
    t->dataTimeSeg1 = d - 1U - e2 - 1U;
    t->dataSynchJumpWidth = e2 - 1U;
    *tdco = (p * (d - e2)) > 127U ? 127U : (p * (d - e2));
    return 0;
}

static int hwInit(uint32_t nomKbps, uint32_t dataKbps) {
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
    cp.filterConfig.anfs = 0; /* standard frames that match no filter go to FIFO 0 */
    cp.filterConfig.anfe = 2; /* extended frames are rejected */
    DL_MCAN_MsgRAMConfigParams mp = {0};
    mp.flssa = 0U; mp.lss = 1U; mp.flesa = 8U; mp.lse = 1U; /* one standard filter (accepts all), one extended filter (off) */
    mp.txStartAddr = TX_FIFO_ADDR; mp.txBufNum = 0; mp.txFIFOSize = TX_FIFO_ELEMS; mp.txBufMode = 0;
    mp.txBufElemSize = DL_MCAN_ELEM_SIZE_8BYTES;
    mp.rxFIFO0startAddr = RX_FIFO_ADDR; mp.rxFIFO0size = RX_FIFO_ELEMS; mp.rxFIFO0waterMark = 0; mp.rxFIFO0OpMode = 0;
    mp.rxFIFO0ElemSize = DL_MCAN_ELEM_SIZE_8BYTES;
    mp.rxBufElemSize = DL_MCAN_ELEM_SIZE_8BYTES; mp.rxFIFO1ElemSize = DL_MCAN_ELEM_SIZE_8BYTES;
    mp.rxBufStartAddr = TX_FIFO_ADDR + TX_FIFO_ELEMS * 16U; mp.rxFIFO1startAddr = mp.rxBufStartAddr;

    NVIC_DisableIRQ(MCAN0_INST_INT_IRQN);
    while (!DL_MCAN_isMemInitDone(MCAN0_INST)) {}
    DL_MCAN_setModuleClockDivider(MCAN0_INST, MCAN_CLKDIV_RATIO_DIV_BY_1_); /* the SysConfig output does not write the divider */
    DL_MCAN_setOpMode(MCAN0_INST, DL_MCAN_OPERATION_MODE_SW_INIT);
    while (DL_MCAN_getOpMode(MCAN0_INST) != DL_MCAN_OPERATION_MODE_SW_INIT) {}
    DL_MCAN_init(MCAN0_INST, &ip);
    DL_MCAN_config(MCAN0_INST, &cp);
    if (DL_MCAN_setBitTime(MCAN0_INST, &bt) != 0) return -3;
    if (DL_MCAN_msgRAMConfig(MCAN0_INST, &mp) != 0) return -4;
    DL_MCAN_StdMsgIDFilterElement sf = {0}; /* classic filter, ID 0 with mask 0 matches every standard identifier, store in FIFO 0 */
    sf.sfec = 1U; sf.sft = 2U; sf.sfid1 = 0U; sf.sfid2 = 0U;
    DL_MCAN_addStdMsgIDFilter(MCAN0_INST, 0U, &sf);
    DL_MCAN_ExtMsgIDFilterElement xf = {0};
    xf.efec = 0U; /* element disabled; extended frames are rejected by anfe */
    DL_MCAN_addExtMsgIDFilter(MCAN0_INST, 0U, &xf);
    DL_MCAN_setExtIDAndMask(MCAN0_INST, 0x1FFFFFFFU);
    DL_MCAN_lpbkModeEnable(MCAN0_INST, DL_MCAN_LPBK_MODE_INTERNAL, true);
    DL_MCAN_setOpMode(MCAN0_INST, DL_MCAN_OPERATION_MODE_NORMAL);
    while (DL_MCAN_getOpMode(MCAN0_INST) != DL_MCAN_OPERATION_MODE_NORMAL) {}
    for (uint32_t i = 0; i < TX_FIFO_ELEMS; i++) DL_MCAN_TXBufTransIntrEnable(MCAN0_INST, i, 1U);
    DL_MCAN_enableIntr(MCAN0_INST, MCAN_IRQS, 1U);
    DL_MCAN_selectIntrLine(MCAN0_INST, DL_MCAN_INTR_MASK_ALL, DL_MCAN_INTR_LINE_NUM_1);
    DL_MCAN_enableIntrLine(MCAN0_INST, DL_MCAN_INTR_LINE_NUM_1, 1U);
    DL_MCAN_clearInterruptStatus(MCAN0_INST, DL_MCAN_INTERRUPT_LINE1);
    DL_MCAN_enableInterrupt(MCAN0_INST, DL_MCAN_INTERRUPT_LINE1);
    NVIC_ClearPendingIRQ(MCAN0_INST_INT_IRQN);
    NVIC_EnableIRQ(MCAN0_INST_INT_IRQN);
    gNomKbps = nomKbps; gDataKbps = dataKbps;
    return 0;
}

int CO_CAN_setRates(uint32_t nominalKbps, uint32_t dataKbps) { return hwInit(nominalKbps, dataKbps); }

/* ---- transmit into the hardware FIFO ---- */
static bool hwSend(uint32_t id, const uint8_t* data, uint8_t len, bool rtr, bool fd) {
    DL_MCAN_TxFIFOStatus st;
    DL_MCAN_getTxFIFOQueStatus(MCAN0_INST, &st);
    if (st.freeLvl == 0U) return false;
    DL_MCAN_TxBufElement tx = {0};
    tx.id = id << 18U; tx.rtr = rtr ? 1U : 0U; tx.xtd = 0U; tx.esi = 0U; tx.dlc = len;
    tx.fdf = fd ? 1U : 0U; tx.brs = fd ? 1U : 0U; tx.efc = 0U; tx.mm = 0U;
    for (uint8_t i = 0; i < len && i < 8U; i++) tx.data[i] = data[i];
    DL_MCAN_writeMsgRam(MCAN0_INST, DL_MCAN_MEM_TYPE_BUF, st.putIdx, &tx);
    DL_MCAN_TXBufAddReq(MCAN0_INST, st.putIdx);
    return true;
}

bool CO_CAN_sendRaw(uint32_t id, const uint8_t* data, uint8_t len, bool fd) {
    CO_irqLock();
    bool ok = hwSend(id, data, len, false, fd);
    CO_irqUnlock();
    return ok;
}

void CO_CANsetConfigurationMode(void* CANptr) { (void)CANptr; }

void CO_CANsetNormalMode(CO_CANmodule_t* CANmodule) { CANmodule->CANnormal = true; }

CO_ReturnError_t CO_CANmodule_init(CO_CANmodule_t* CANmodule, void* CANptr, CO_CANrx_t rxArray[], uint16_t rxSize,
                                   CO_CANtx_t txArray[], uint16_t txSize, uint16_t CANbitRate) {
    if (CANmodule == NULL || rxArray == NULL || txArray == NULL) return CO_ERROR_ILLEGAL_ARGUMENT;
    CANmodule->CANptr = CANptr;
    CANmodule->rxArray = rxArray;
    CANmodule->rxSize = rxSize;
    CANmodule->txArray = txArray;
    CANmodule->txSize = txSize;
    CANmodule->CANerrorStatus = 0;
    CANmodule->CANnormal = false;
    CANmodule->useCANrxFilters = false; /* the controller accepts every standard frame; matching is in software */
    CANmodule->bufferInhibitFlag = false;
    CANmodule->firstCANtxMessage = true;
    CANmodule->CANtxCount = 0U;
    CANmodule->errOld = 0U;
    for (uint16_t i = 0U; i < rxSize; i++) {
        rxArray[i].ident = 0U;
        rxArray[i].mask = 0xFFFFU;
        rxArray[i].object = NULL;
        rxArray[i].CANrx_callback = NULL;
    }
    for (uint16_t i = 0U; i < txSize; i++) txArray[i].bufferFull = false;
    gMod = CANmodule;
    if (hwInit(CANbitRate, 0U) != 0) return CO_ERROR_ILLEGAL_ARGUMENT;
    return CO_ERROR_NO;
}

void CO_CANmodule_disable(CO_CANmodule_t* CANmodule) {
    if (CANmodule != NULL) {
        NVIC_DisableIRQ(MCAN0_INST_INT_IRQN);
        DL_MCAN_setOpMode(MCAN0_INST, DL_MCAN_OPERATION_MODE_SW_INIT);
    }
}

CO_ReturnError_t CO_CANrxBufferInit(CO_CANmodule_t* CANmodule, uint16_t index, uint16_t ident, uint16_t mask, bool_t rtr,
                                    void* object, void (*CANrx_callback)(void* object, void* message)) {
    if ((CANmodule != NULL) && (object != NULL) && (CANrx_callback != NULL) && (index < CANmodule->rxSize)) {
        CO_CANrx_t* buffer = &CANmodule->rxArray[index];
        buffer->object = object;
        buffer->CANrx_callback = CANrx_callback;
        buffer->ident = ident & 0x07FFU;
        if (rtr) buffer->ident |= 0x0800U;
        buffer->mask = (mask & 0x07FFU) | 0x0800U;
        return CO_ERROR_NO;
    }
    return CO_ERROR_ILLEGAL_ARGUMENT;
}

CO_CANtx_t* CO_CANtxBufferInit(CO_CANmodule_t* CANmodule, uint16_t index, uint16_t ident, bool_t rtr, uint8_t noOfBytes,
                               bool_t syncFlag) {
    CO_CANtx_t* buffer = NULL;
    if ((CANmodule != NULL) && (index < CANmodule->txSize)) {
        buffer = &CANmodule->txArray[index];
        buffer->ident = ((uint32_t)ident & 0x07FFU) | ((uint32_t)(((uint32_t)noOfBytes & 0xFU) << 11U)) | ((uint32_t)(rtr ? 0x8000U : 0U));
        buffer->DLC = noOfBytes;
        buffer->bufferFull = false;
        buffer->syncFlag = syncFlag;
    }
    return buffer;
}

static void sendBuffer(CO_CANtx_t* b) {
    (void)hwSend(b->ident & 0x7FFU, b->data, (uint8_t)((b->ident >> 11) & 0xFU), (b->ident & 0x8000U) != 0U, false);
}

CO_ReturnError_t CO_CANsend(CO_CANmodule_t* CANmodule, CO_CANtx_t* buffer) {
    CO_ReturnError_t err = CO_ERROR_NO;
    if (buffer->bufferFull) {
        if (!CANmodule->firstCANtxMessage) CANmodule->CANerrorStatus |= CO_CAN_ERRTX_OVERFLOW;
        err = CO_ERROR_TX_OVERFLOW;
    }
    CO_LOCK_CAN_SEND(CANmodule);
    DL_MCAN_TxFIFOStatus st;
    DL_MCAN_getTxFIFOQueStatus(MCAN0_INST, &st);
    if (st.freeLvl > 0U && CANmodule->CANtxCount == 0U) {
        CANmodule->bufferInhibitFlag = buffer->syncFlag;
        sendBuffer(buffer);
    } else {
        buffer->bufferFull = true;
        CANmodule->CANtxCount++;
    }
    CO_UNLOCK_CAN_SEND(CANmodule);
    return err;
}

void CO_CANclearPendingSyncPDOs(CO_CANmodule_t* CANmodule) {
    uint32_t tpdoDeleted = 0U;
    CO_LOCK_CAN_SEND(CANmodule);
    /* a frame already in the hardware FIFO cannot be pulled back here; only the software queue is cleared */
    if (CANmodule->CANtxCount != 0U) {
        CO_CANtx_t* buffer = &CANmodule->txArray[0];
        for (uint16_t i = CANmodule->txSize; i > 0U; i--) {
            if (buffer->bufferFull && buffer->syncFlag) {
                buffer->bufferFull = false;
                CANmodule->CANtxCount--;
                tpdoDeleted = 2U;
            }
            buffer++;
        }
    }
    CO_UNLOCK_CAN_SEND(CANmodule);
    if (tpdoDeleted != 0U) CANmodule->CANerrorStatus |= CO_CAN_ERRTX_PDO_LATE;
}

void CO_CANmodule_process(CO_CANmodule_t* CANmodule) {
    DL_MCAN_ErrCntStatus ec;
    DL_MCAN_getErrCounters(MCAN0_INST, &ec);
    uint32_t txErrors = ec.transErrLogCnt, rxErrors = ec.recErrCnt, overflow = gRxLost;
    if (gBusOff) txErrors = 256U;
    uint32_t err = (txErrors << 16) | (rxErrors << 8) | (overflow & 0xFFU);
    if (CANmodule->errOld != err) {
        uint16_t status = CANmodule->CANerrorStatus;
        CANmodule->errOld = err;
        if (txErrors >= 256U) {
            status |= CO_CAN_ERRTX_BUS_OFF;
        } else {
            status &= 0xFFFF ^ (CO_CAN_ERRTX_BUS_OFF | CO_CAN_ERRRX_WARNING | CO_CAN_ERRRX_PASSIVE | CO_CAN_ERRTX_WARNING | CO_CAN_ERRTX_PASSIVE);
            if (rxErrors >= 128U) status |= CO_CAN_ERRRX_WARNING | CO_CAN_ERRRX_PASSIVE;
            else if (rxErrors >= 96U) status |= CO_CAN_ERRRX_WARNING;
            if (txErrors >= 128U) status |= CO_CAN_ERRTX_WARNING | CO_CAN_ERRTX_PASSIVE;
            else if (txErrors >= 96U) status |= CO_CAN_ERRTX_WARNING;
            if ((status & CO_CAN_ERRTX_PASSIVE) == 0) status &= 0xFFFF ^ CO_CAN_ERRTX_OVERFLOW;
        }
        if (overflow != 0U) status |= CO_CAN_ERRRX_OVERFLOW;
        CANmodule->CANerrorStatus = status;
    }
}

/* One received frame: tell the application, then match it against the stack's receive buffers */
static void dispatch(CO_CANmodule_t* m, const DL_MCAN_RxBufElement* e) {
    if (e->xtd) return;
    uint32_t id = (e->id >> 18U) & 0x7FFU;
    uint8_t dlc = (uint8_t)e->dlc;
    bool fd = e->fdf != 0U, rtr = e->rtr != 0U;
    if (app_canRxHook(id, dlc, e->data, fd, rtr)) return;
    if (fd || dlc > 8U) return; /* CANopenNode v4.1 handles classic frames only */
    CO_CANrxMsg_t msg;
    msg.ident = id | (rtr ? 0x0800U : 0U);
    msg.DLC = dlc;
    for (uint8_t i = 0; i < dlc; i++) msg.data[i] = e->data[i];
    CO_CANrx_t* buffer = &m->rxArray[0];
    for (uint16_t i = m->rxSize; i > 0U; i--, buffer++) {
        if (((msg.ident ^ buffer->ident) & buffer->mask) == 0U) {
            if (buffer->CANrx_callback != NULL) buffer->CANrx_callback(buffer->object, (void*)&msg);
            break;
        }
    }
}

void CO_CANinterrupt(CO_CANmodule_t* CANmodule) {
    uint32_t ir = DL_MCAN_getIntrStatus(MCAN0_INST) & MCAN_IRQS;
    DL_MCAN_clearIntrStatus(MCAN0_INST, ir, DL_MCAN_INTR_SRC_MCAN_LINE_1);
    if (ir & DL_MCAN_INTR_SRC_RX_FIFO0_MSG_LOST) gRxLost++;
    if (ir & DL_MCAN_INTR_SRC_BUS_OFF_STATUS) gBusOff = 1U;
    for (;;) {
        DL_MCAN_RxFIFOStatus fs;
        fs.num = DL_MCAN_RX_FIFO_NUM_0;
        DL_MCAN_getRxFIFOStatus(MCAN0_INST, &fs);
        if (fs.fillLvl == 0U) break;
        DL_MCAN_RxBufElement e;
        DL_MCAN_readMsgRam(MCAN0_INST, DL_MCAN_MEM_TYPE_FIFO, 0U, DL_MCAN_RX_FIFO_NUM_0, &e);
        DL_MCAN_writeRxFIFOAck(MCAN0_INST, DL_MCAN_RX_FIFO_NUM_0, fs.getIdx);
        dispatch(CANmodule, &e);
    }
    if (ir & DL_MCAN_INTR_SRC_TRANS_COMPLETE) {
        CANmodule->firstCANtxMessage = false;
        CANmodule->bufferInhibitFlag = false;
        /* move queued stack frames into the hardware FIFO while it has room */
        while (CANmodule->CANtxCount > 0U) {
            DL_MCAN_TxFIFOStatus st;
            DL_MCAN_getTxFIFOQueStatus(MCAN0_INST, &st);
            if (st.freeLvl == 0U) break;
            CO_CANtx_t* b = &CANmodule->txArray[0];
            uint16_t i;
            for (i = CANmodule->txSize; i > 0U; i--, b++) {
                if (b->bufferFull) {
                    b->bufferFull = false;
                    CANmodule->CANtxCount--;
                    CANmodule->bufferInhibitFlag = b->syncFlag;
                    sendBuffer(b);
                    break;
                }
            }
            if (i == 0U) { CANmodule->CANtxCount = 0U; break; }
        }
    }
}

void MCAN0_IRQHandler(void) {
    switch (DL_MCAN_getPendingInterrupt(MCAN0_INST)) {
        case DL_MCAN_IIDX_LINE1:
            if (gMod != NULL) CO_CANinterrupt(gMod);
            break;
        default:
            break;
    }
}
