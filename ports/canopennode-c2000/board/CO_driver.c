/*
 * CANopenNode driver for the TI TMS320F2800137 classic CAN controller (DCAN), polled, internal loopback.
 * Structure follows CANopenNode's example/CO_driver_blank.c (Apache-2.0). The controller is reached only through hw.h.
 *
 * Receive: the controller's message objects accept every standard identifier; matching against the stack's receive buffers is in
 * software (same as the MSPM0G3519 port). Transmit: one hardware mailbox, so frames leave in the order they were written;
 * the stack's own buffers queue the rest and CO_CANpoll() moves them in when the mailbox is free.
 */
#include <string.h>
#include "301/CO_driver.h"
#include "hw.h"

static CO_CANmodule_t* gMod;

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
    if (hw_can_init(CANbitRate) != 0) return CO_ERROR_ILLEGAL_ARGUMENT;
    return CO_ERROR_NO;
}

void CO_CANmodule_disable(CO_CANmodule_t* CANmodule) {
    if (CANmodule != NULL) hw_can_stop();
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

/* The controller has one transmit mailbox, so a small first-in first-out ring sits in front of it. The stack hands over a frame and may
 * reuse its buffer at once (a heartbeat on a state change right behind a periodic one); only a full ring makes the stack queue. */
#define TXQ 16U
typedef struct { uint32_t ident; unsigned int d[8]; } txq_t;
static txq_t txq[TXQ];
static unsigned int txqHead, txqTail;
static bool txqPush(const CO_CANtx_t* b) {
    unsigned int n = (txqHead + 1U) % TXQ;
    if (n == txqTail) return false;
    txqHead = n;
    txq_t* e = &txq[(txqHead + TXQ - 1U) % TXQ];
    e->ident = b->ident;
    for (unsigned int i = 0; i < 8U; i++) e->d[i] = (unsigned int)(b->data[i] & 0xFFU);
    return true;
}
static void txqPump(void) {
    while (txqTail != txqHead && hw_can_tx_free()) {
        txq_t* e = &txq[txqTail];
        txqTail = (txqTail + 1U) % TXQ;
        hw_can_send((unsigned long)(e->ident & 0x7FFU), (unsigned int)((e->ident >> 11) & 0xFU), e->d, (e->ident & 0x8000U) != 0U);
    }
}
static bool sendBuffer(CO_CANtx_t* b) {
    if (!txqPush(b)) return false;
    txqPump();
    return true;
}

CO_ReturnError_t CO_CANsend(CO_CANmodule_t* CANmodule, CO_CANtx_t* buffer) {
    CO_ReturnError_t err = CO_ERROR_NO;
    if (buffer->bufferFull) {
        if (!CANmodule->firstCANtxMessage) CANmodule->CANerrorStatus |= CO_CAN_ERRTX_OVERFLOW;
        err = CO_ERROR_TX_OVERFLOW;
    }
    if (CANmodule->CANtxCount == 0U && sendBuffer(buffer)) {
        CANmodule->bufferInhibitFlag = buffer->syncFlag;
    } else {
        buffer->bufferFull = true;
        CANmodule->CANtxCount++;
    }
    return err;
}

void CO_CANclearPendingSyncPDOs(CO_CANmodule_t* CANmodule) {
    uint32_t tpdoDeleted = 0U;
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
    if (tpdoDeleted != 0U) CANmodule->CANerrorStatus |= CO_CAN_ERRTX_PDO_LATE;
}

void CO_CANmodule_process(CO_CANmodule_t* CANmodule) {
    unsigned int tec, rec;
    hw_can_errcnt(&tec, &rec);
    uint32_t txErrors = tec, rxErrors = rec, overflow = hw_can_lost();
    if ((hw_can_status() & 0x80U) != 0U) txErrors = 256U; /* ES.BOFF */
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
static void dispatch(CO_CANmodule_t* m, unsigned long id, unsigned int dlc, const unsigned int* data, int rtr) {
    CO_CANrxMsg_t msg;
    uint8_t d8[8];
    for (unsigned int i = 0; i < 8U; i++) { d8[i] = (uint8_t)(i < dlc ? (data[i] & 0xFFU) : 0U); msg.data[i] = d8[i]; }
    if (app_canRxHook((uint32_t)id, (uint8_t)dlc, d8)) return;
    msg.ident = (uint32_t)id | (rtr ? 0x0800U : 0U);
    msg.DLC = (uint8_t)dlc;
    CO_CANrx_t* buffer = &m->rxArray[0];
    for (uint16_t i = m->rxSize; i > 0U; i--, buffer++) {
        if (((msg.ident ^ buffer->ident) & buffer->mask) == 0U) {
            if (buffer->CANrx_callback != NULL) buffer->CANrx_callback(buffer->object, (void*)&msg);
            break;
        }
    }
}

void CO_CANpoll(CO_CANmodule_t* CANmodule) {
    unsigned long id; unsigned int dlc, data[8]; int rtr, ext;
    while (hw_can_recv(&id, &dlc, data, &rtr, &ext)) {
        if (!ext) dispatch(CANmodule, id, dlc, data, rtr);
    }
    txqPump();
    /* frames the stack had to keep (ring was full) go in as the ring drains */
    while (CANmodule->CANtxCount > 0U) {
        CO_CANtx_t* b = &CANmodule->txArray[0];
        uint16_t i;
        for (i = CANmodule->txSize; i > 0U; i--, b++) if (b->bufferFull) break;
        if (i == 0U) { CANmodule->CANtxCount = 0U; break; }
        if (!sendBuffer(b)) break;
        b->bufferFull = false;
        CANmodule->CANtxCount--;
        CANmodule->bufferInhibitFlag = b->syncFlag;
    }
    if (txqTail == txqHead && hw_can_tx_free()) {
        CANmodule->firstCANtxMessage = false;
        CANmodule->bufferInhibitFlag = false;
    }
}
