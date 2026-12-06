/*
 * Board layer for the CAN transport ports on the LP-MSPM0G3519 (shared by ports/libcanard and ports/isotp-c):
 * 1 ms tick and microsecond clock, a UART console at 115200 baud (the probe's serial port), and the MCAN controller
 * in internal loopback, classic CAN or CAN FD with 64 byte frames, standard and extended identifiers.
 */
#ifndef BSP_H
#define BSP_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* ---- time ---- */
uint32_t bsp_millis(void);
uint32_t bsp_micros(void);
uint64_t bsp_micros64(void);

/* ---- console ---- */
void pf(const char* fmt, ...); /* tiny printf: %u %d %x %X %s %c, optional 0 and width, no floating point */
void bsp_putc(char c);
/* The application defines this; called with one console line (no newline) from bsp_poll_console(). */
void app_command(char* line);
void bsp_poll_console(void);
bool bsp_parse_dec(const char** p, uint32_t* out);
bool bsp_parse_hex(const char** p, uint32_t* out);

/* ---- CAN ---- */
typedef struct {
    uint32_t id;      /* 11 bit or 29 bit identifier */
    uint32_t ts_us;   /* bsp_micros() when the interrupt took the frame out of the controller */
    uint8_t len;      /* data bytes (0..64) */
    uint8_t ext;      /* 1: 29 bit identifier */
    uint8_t fd;       /* 1: CAN FD frame */
    uint8_t rtr;
    uint8_t data[64];
} can_frame_t;

/* nominal rate in kbit/s; dataKbps 0 means the data phase runs at the nominal rate (no bit rate switching).
   Loopback accepts any rate that divides the 40 MHz CAN clock into 4 to 32 time quanta a bit. Returns 0 or a negative error. */
int can_init(uint32_t nominalKbps, uint32_t dataKbps);
/* Queue one frame in the controller's transmit FIFO. false when the FIFO is full (try again). len must be a valid CAN FD length
   for FD frames (0..8, 12, 16, 20, 24, 32, 48, 64). */
bool can_tx(uint32_t id, bool ext, const uint8_t* data, uint8_t len, bool fd);
bool can_rx_pop(can_frame_t* out);
uint32_t can_rx_lost(void);   /* frames lost to a full controller FIFO or a full software ring */
uint32_t can_tx_free(void);   /* free elements in the transmit FIFO */
uint32_t can_rx_peak(void);   /* highest software ring fill seen */
void bsp_init(void);
#endif
