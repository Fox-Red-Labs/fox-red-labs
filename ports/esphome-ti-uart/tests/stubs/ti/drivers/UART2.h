// SPDX-License-Identifier: BSD-3-Clause
// Host-test fake of TI's UART2 driver API (ti/drivers/UART2.h, F3 SDK 9.21), written by this lab. Names, constant values and
// struct fields follow TI's ti/drivers/UART2.h (Copyright (c) 2019-2026, Texas Instruments Incorporated, BSD-3-Clause); the
// behavior is the lab's reading of NONBLOCKING mode in UART2.c, with a controllable "wire". It is not TI's code.
#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define UART2_STATUS_SUCCESS (0)
#define UART2_STATUS_EINUSE (-9)
#define UART2_STATUS_ENOTOPEN (-15)
#define UART2_STATUS_EAGAIN (-16)
#define UART2_EVENT_OVERRUN (0x08)
#define UART2_EVENT_BREAK (0x04)
#define UART2_EVENT_PARITY (0x02)
#define UART2_EVENT_FRAMING (0x01)
#define UART2_EVENT_TX_BEGIN (0x10)
#define UART2_EVENT_TX_FINISHED (0x20)
typedef struct UART2_Config_ *UART2_Handle;
typedef void (*UART2_EventCallback)(UART2_Handle handle, uint32_t event, uint32_t data, void *userArg);
typedef enum { UART2_Mode_BLOCKING, UART2_Mode_CALLBACK, UART2_Mode_NONBLOCKING } UART2_Mode;
typedef enum { UART2_DataLen_5 = 0, UART2_DataLen_6, UART2_DataLen_7, UART2_DataLen_8 } UART2_DataLen;
typedef enum { UART2_StopBits_1 = 0, UART2_StopBits_2 } UART2_StopBits;
typedef enum { UART2_Parity_NONE = 0, UART2_Parity_EVEN, UART2_Parity_ODD } UART2_Parity;
typedef struct {
  UART2_Mode readMode;
  UART2_Mode writeMode;
  UART2_EventCallback eventCallback;
  uint32_t eventMask;
  uint32_t baudRate;
  UART2_DataLen dataLength;
  UART2_StopBits stopBits;
  UART2_Parity parityType;
  void *userArg;
} UART2_Params;
void UART2_Params_init(UART2_Params *params);
UART2_Handle UART2_open(uint_least8_t index, UART2_Params *params);
void UART2_rxEnable(UART2_Handle handle);
size_t UART2_getRxCount(UART2_Handle handle);
int_fast16_t UART2_read(UART2_Handle handle, void *buffer, size_t size, size_t *bytesRead);
int_fast16_t UART2_write(UART2_Handle handle, const void *buffer, size_t size, size_t *bytesWritten);

/* test controls (not part of TI's API) */
struct FakeUart2 {
  UART2_Params params;
  int opened, rx_enabled;
  size_t rx_ring_size, tx_ring_size;
  unsigned char rx[8192]; size_t rx_count;
  unsigned char tx_ring[8192]; size_t tx_count;
  unsigned char wire[65536]; size_t wire_count;  /* bytes that left the TX pin */
  uint32_t overrun_total;
  int tx_active;
  /* controls for the failure paths */
  int write_status;        /* when non-zero, UART2_write queues write_limit bytes (0 = none) and returns this status */
  size_t write_limit;      /* most bytes one UART2_write call accepts (0 = no limit, but the TX ring still bounds it) */
  size_t write_calls;
  /* TI's UART2_getRxCount and UART2_read each stop and restart the RX DMA with interrupts off (UART2.c 87-104, 221, 240).
     The fake only counts those calls; it does not model the FIFO or the time the DMA is stopped. */
  size_t dma_cycles;
};
extern struct FakeUart2 g_fake;
void fake_reset(size_t rx_ring, size_t tx_ring);
void fake_wire_in(const void *bytes, size_t n);   /* bytes arrive on the RX pin; the ring drops what does not fit */
void fake_wire_error(uint32_t event);             /* framing, parity or break */
void fake_tx_drain(size_t n);                     /* the UART shifts n bytes out of the TX ring */
#ifdef __cplusplus
}
#endif
