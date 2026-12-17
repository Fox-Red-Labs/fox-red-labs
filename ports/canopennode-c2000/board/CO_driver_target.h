/*
 * CANopenNode driver for the TI TMS320F2800137 classic CAN controller (DCAN), C2000Ware driverlib, no RTOS, no interrupts.
 * Written from CANopenNode's example/CO_driver_target.h (Apache-2.0).
 *
 * C28x: char, short and int are 16 bits and sizeof counts 16-bit words. The stack's octet type is a 16-bit word that holds
 * 0..255 (one octet per word); native multi-octet values (uint32_t is two words) are converted to and from octets where
 * they cross into frames and SDO/PDO buffers (see patches/c28x.patch).
 */
#ifndef CO_DRIVER_TARGET_H
#define CO_DRIVER_TARGET_H

#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>

/* cl2000's stdint.h has no 8-bit types. One octet per 16-bit word; driverlib's hw_types.h defines its own uint8_t, so
 * only files that do not include driverlib may include this header (board/hw.c talks to the stack through plain unsigned int). */
typedef unsigned char uint8_t;
typedef signed char int8_t;

#ifdef __cplusplus
extern "C" {
#endif

/* Stack configuration: SDO client with segmented transfers, NMT master (the node sends itself NMT commands),
 * heartbeat consumer, storage hooks; no LSS, no LED indicator object. */
#define CO_CONFIG_NMT (CO_CONFIG_NMT_CALLBACK_CHANGE | CO_CONFIG_NMT_MASTER | CO_CONFIG_GLOBAL_FLAG_CALLBACK_PRE | CO_CONFIG_GLOBAL_FLAG_TIMERNEXT)
#define CO_CONFIG_SDO_CLI (CO_CONFIG_SDO_CLI_ENABLE | CO_CONFIG_SDO_CLI_SEGMENTED | CO_CONFIG_GLOBAL_FLAG_TIMERNEXT)
#define CO_CONFIG_SDO_CLI_BUFFER_SIZE 256
#define CO_CONFIG_SDO_SRV_BUFFER_SIZE 256
#define CO_CONFIG_FIFO (CO_CONFIG_FIFO_ENABLE | CO_CONFIG_FIFO_ALT_READ)
#define CO_CONFIG_HB_CONS (CO_CONFIG_HB_CONS_ENABLE | CO_CONFIG_HB_CONS_CALLBACK_MULTI | CO_CONFIG_HB_CONS_QUERY_FUNCT | CO_CONFIG_GLOBAL_FLAG_TIMERNEXT | CO_CONFIG_GLOBAL_FLAG_OD_DYNAMIC)
#define CO_CONFIG_LEDS 0
#define CO_CONFIG_LSS 0
#define CO_CONFIG_GTW 0

#define CO_LITTLE_ENDIAN
#define CO_SWAP_16(x) x
#define CO_SWAP_32(x) x
#define CO_SWAP_64(x) x
typedef uint_fast8_t bool_t;
typedef float float32_t;
typedef double float64_t; /* 64 bits under --abi=eabi, 32 under coffabi; no 64-bit float objects in the dictionary */

/* Received CAN message as stored by the driver: 11-bit identifier, bit 11 set for a remote frame */
typedef struct {
    uint32_t ident;
    uint8_t DLC;
    uint8_t data[8];
} CO_CANrxMsg_t;

#define CO_CANrxMsg_readIdent(msg) ((uint16_t)(((const CO_CANrxMsg_t*)(msg))->ident))
#define CO_CANrxMsg_readDLC(msg)   ((uint8_t)(((const CO_CANrxMsg_t*)(msg))->DLC))
#define CO_CANrxMsg_readData(msg)  ((const uint8_t*)(((const CO_CANrxMsg_t*)(msg))->data))

typedef struct {
    uint16_t ident;
    uint16_t mask;
    void* object;
    void (*CANrx_callback)(void* object, void* message);
} CO_CANrx_t;

typedef struct {
    uint32_t ident; /* bits 0..10 identifier, 11..14 DLC, bit 15 remote frame */
    uint8_t DLC;
    uint8_t data[8];
    volatile bool_t bufferFull;
    volatile bool_t syncFlag;
} CO_CANtx_t;

typedef struct {
    void* CANptr;
    CO_CANrx_t* rxArray;
    uint16_t rxSize;
    CO_CANtx_t* txArray;
    uint16_t txSize;
    uint16_t CANerrorStatus;
    volatile bool_t CANnormal;
    volatile bool_t useCANrxFilters;
    volatile bool_t bufferInhibitFlag;
    volatile bool_t firstCANtxMessage;
    volatile uint16_t CANtxCount;
    uint32_t errOld;
} CO_CANmodule_t;

typedef struct {
    void* addr;
    size_t len;
    uint8_t subIndexOD;
    uint8_t attr;
    void* addrNV;
} CO_storage_entry_t;

/* Critical sections: this port runs the stack and polls the CAN controller from one loop, with no interrupt touching
 * the stack, so the locks are empty. */
#define CO_LOCK_CAN_SEND(CAN_MODULE)   do {} while (0)
#define CO_UNLOCK_CAN_SEND(CAN_MODULE) do {} while (0)
#define CO_LOCK_EMCY(CAN_MODULE)       do {} while (0)
#define CO_UNLOCK_EMCY(CAN_MODULE)     do {} while (0)
#define CO_LOCK_OD(CAN_MODULE)         do {} while (0)
#define CO_UNLOCK_OD(CAN_MODULE)       do {} while (0)

#define CO_MemoryBarrier() do {} while (0)
#define CO_FLAG_READ(rxNew) ((rxNew) != NULL)
#define CO_FLAG_SET(rxNew)   { CO_MemoryBarrier(); rxNew = (void*)1L; }
#define CO_FLAG_CLEAR(rxNew) { CO_MemoryBarrier(); rxNew = NULL; }

/* Target specific calls used by the application */
/* Poll the controller: move received frames into the stack, send queued frames when the transmit mailbox is free. Call it from the main loop. */
void CO_CANpoll(CO_CANmodule_t* CANmodule);
/* Called for every received frame; returns true when the application consumed it (the stack does not see it) */
bool app_canRxHook(uint32_t id, uint8_t dlc, const uint8_t* data);

#ifdef __cplusplus
}
#endif
#endif /* CO_DRIVER_TARGET_H */
