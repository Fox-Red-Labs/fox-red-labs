/*
  serial.c - grblHAL serial stream on UC4 (PA0 TX, PA1 RX) of the TI AM13E230

  Part of grblHAL. Licence: GNU GPL version 3 or later, as the grblHAL core.
  The ring-buffer and stream structure follows the SAMD21 driver's serial.c (Terje Io, GPL-3.0).
*/

#include "ti_sdk_dl_config.h"
#include "driver.h"
#include "grbl/hal.h"
#include "grbl/protocol.h"

#define UART UART_0_INST

static stream_rx_buffer_t rxbuf = {0};
static stream_tx_buffer_t txbuf = {0};
static enqueue_realtime_command_ptr enqueue_realtime_command = protocol_enqueue_realtime_command;

static uint16_t serialTxCount (void)
{
    uint_fast16_t tail = txbuf.tail, head = txbuf.head;

    return BUFCOUNT(head, tail, TX_BUFFER_SIZE) + (DL_UART_isBusy(UART) ? 1 : 0);
}

static uint16_t serialRxCount (void)
{
    uint_fast16_t tail = rxbuf.tail, head = rxbuf.head;

    return BUFCOUNT(head, tail, RX_BUFFER_SIZE);
}

static uint16_t serialRxFree (void)
{
    uint_fast16_t tail = rxbuf.tail, head = rxbuf.head;

    return (RX_BUFFER_SIZE - 1) - BUFCOUNT(head, tail, RX_BUFFER_SIZE);
}

static void serialRxFlush (void)
{
    rxbuf.head = rxbuf.tail = 0;
}

static void serialRxCancel (void)
{
    rxbuf.data[rxbuf.head] = ASCII_CAN;
    rxbuf.tail = rxbuf.head;
    rxbuf.head = BUFNEXT(rxbuf.head, rxbuf);
}

static void serialTxFlush (void)
{
    DL_UART_disableInterrupt(UART, DL_UART_INTERRUPT_TX);
    txbuf.tail = txbuf.head;
}

static bool serialPutC (const char c)
{
    uint_fast16_t next_head;

    // Fast path: nothing queued and room in the transmit FIFO.
    if(txbuf.head == txbuf.tail && !DL_UART_isTXFIFOFull(UART)) {
        DL_UART_transmitData(UART, (uint8_t)c);
        return true;
    }

    next_head = BUFNEXT(txbuf.head, txbuf);

    while(txbuf.tail == next_head) {                    // buffer full: wait for the interrupt to drain it
        DL_UART_enableInterrupt(UART, DL_UART_INTERRUPT_TX);
        if(!hal.stream_blocking_callback())
            return false;
    }

    txbuf.data[txbuf.head] = c;
    txbuf.head = next_head;
    DL_UART_enableInterrupt(UART, DL_UART_INTERRUPT_TX);

    return true;
}

static void serialWriteS (const char *s)
{
    char c;

    while((c = *s++) != '\0')
        serialPutC(c);
}

static void serialWrite (const char *s, uint16_t length)
{
    while(length--)
        serialPutC(*s++);
}

static int16_t serialGetC (void)
{
    uint_fast16_t tail = rxbuf.tail;

    if(tail == rxbuf.head)
        return -1;

    int16_t data = (uint8_t)rxbuf.data[tail];
    rxbuf.tail = BUFNEXT(tail, rxbuf);

    return data;
}

static bool serialSuspendInput (bool suspend)
{
    return stream_rx_suspend(&rxbuf, suspend);
}

static bool serialEnqueueRtCommand (char c)
{
    return enqueue_realtime_command(c);
}

static enqueue_realtime_command_ptr serialSetRtHandler (enqueue_realtime_command_ptr handler)
{
    enqueue_realtime_command_ptr prev = enqueue_realtime_command;

    if(handler)
        enqueue_realtime_command = handler;

    return prev;
}

static bool serialDisable (bool disable)
{
    if(disable)
        DL_UART_disableInterrupt(UART, DL_UART_INTERRUPT_RX | DL_UART_INTERRUPT_RX_TIMEOUT_ERROR);
    else
        DL_UART_enableInterrupt(UART, DL_UART_INTERRUPT_RX | DL_UART_INTERRUPT_RX_TIMEOUT_ERROR);

    return true;
}

// Moves bytes from the receive FIFO to the ring buffer, passing real-time commands to the core.
static void rx_drain (void)
{
    while(!DL_UART_isRXFIFOEmpty(UART)) {
        char data = (char)DL_UART_receiveData(UART);
        if(!enqueue_realtime_command(data)) {
            uint_fast16_t next_head = BUFNEXT(rxbuf.head, rxbuf);
            if(next_head == rxbuf.tail)
                rxbuf.overflow = On;
            else {
                rxbuf.data[rxbuf.head] = data;
                rxbuf.head = next_head;
            }
        }
    }
}

// Called from the 1 ms tick so that a byte left in the FIFO below the interrupt threshold is never stranded.
// The ring buffer is written only by the UART interrupt.
void serialPoll (void)
{
    if(!DL_UART_isRXFIFOEmpty(UART))
        NVIC_SetPendingIRQ(UART_0_INT);     // let the UART interrupt do the draining: the ring buffer has one writer
}

const io_stream_t *serialInit (void)
{
    static const io_stream_t stream = {
        .type = StreamType_Serial,
        .instance = 0,
        .is_connected = stream_connected,
        .read = serialGetC,
        .write = serialWriteS,
        .write_n = serialWrite,
        .write_char = serialPutC,
        .enqueue_rt_command = serialEnqueueRtCommand,
        .get_rx_buffer_free = serialRxFree,
        .get_rx_buffer_count = serialRxCount,
        .get_tx_buffer_count = serialTxCount,
        .reset_write_buffer = serialTxFlush,
        .reset_read_buffer = serialRxFlush,
        .cancel_read_buffer = serialRxCancel,
        .suspend_read = serialSuspendInput,
        .disable_rx = serialDisable,
        .set_enqueue_rt_handler = serialSetRtHandler
    };

    DL_UART_setRXInterruptTimeout(UART, 4);     // idle time of 4 bit-times units, so a lone '?' is delivered at once
    DL_UART_enableInterrupt(UART, DL_UART_INTERRUPT_RX | DL_UART_INTERRUPT_RX_TIMEOUT_ERROR);
    NVIC_SetPriority(UART_0_INT, 3);
    NVIC_EnableIRQ(UART_0_INT);

    return &stream;
}

void UART_0_INT_Handler (void)
{
    uint32_t pending = DL_UART_getEnabledInterruptStatus(UART, DL_UART_INTERRUPT_RX | DL_UART_INTERRUPT_RX_TIMEOUT_ERROR | DL_UART_INTERRUPT_TX);

    // Also entered by software from the 1 ms tick, so the receive FIFO is drained whatever the flags say.
    DL_UART_clearInterruptStatus(UART, DL_UART_INTERRUPT_RX | DL_UART_INTERRUPT_RX_TIMEOUT_ERROR);
    rx_drain();

    if(pending & DL_UART_INTERRUPT_TX) {
        uint_fast16_t tail = txbuf.tail;
        while(tail != txbuf.head && !DL_UART_isTXFIFOFull(UART)) {
            DL_UART_transmitData(UART, (uint8_t)txbuf.data[tail]);
            tail = BUFNEXT(tail, txbuf);
        }
        txbuf.tail = tail;
        if(tail == txbuf.head)
            DL_UART_disableInterrupt(UART, DL_UART_INTERRUPT_TX);
    }
}
