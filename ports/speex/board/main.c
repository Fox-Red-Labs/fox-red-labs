// Speex on the LP-AM13E230 (Cortex-M33, 200 MHz): the host sends 16-bit speech frames over the UART, the board encodes each one and returns the packet,
// then decodes packets back to samples. Every call is timed with the core's cycle counter on the chip.
// Frame (host to board): A5 cmd len_lo len_hi payload ck_lo ck_hi   (ck = 16-bit sum of cmd, len bytes and payload)
// Reply: 5A status len_lo len_hi payload ck_lo ck_hi
//   'I' info: u32 clock Hz, u32 stack bytes, u32 heap bytes, u32 fixed-point flag
//   'N' open codec (u8 wide, u8 quality, u8 complexity, u8 vbr) -> u32 frame, enc_state, dec_state, heap_peak, open cycles
//   'E' encode one frame (2 x frame bytes) -> u32 cycles, packet bytes
//   'Y' decode one packet -> u32 cycles, 2 x frame bytes of samples
//   'H' stack high-water mark in bytes since the last 'H' (then repaints the stack)   'C' cycle counter
#include <stdint.h>
#include <string.h>
#include "device.h"
#include "ti_sdk_dl_config.h"
#include "speex_run.h"
#ifndef STACKB
#define STACKB 24576
#endif
#define UART UART_0_INST

static inline void txb(uint8_t c) { while (DL_UART_isTXFIFOFull(UART)) {} DL_UART_transmitData(UART, c); }
static inline uint8_t rxb(void) { while (DL_UART_isRXFIFOEmpty(UART)) {} return (uint8_t)DL_UART_receiveData(UART); }
static void put32(uint8_t* p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }
static uint8_t body[1500] __attribute__((aligned(4)));
extern char __stack, __STACK_END;     // linker symbols: lowest and one past the highest stack address
static uint32_t stack_top, stack_base;

static void reply(uint8_t status, const uint8_t* p, uint16_t n)
{
    uint16_t ck = status + (n & 0xff) + (n >> 8);
    txb(0x5A); txb(status); txb(n & 0xff); txb(n >> 8);
    for (uint16_t i = 0; i < n; i++) { txb(p[i]); ck += p[i]; }
    txb(ck & 0xff); txb(ck >> 8);
    while (DL_UART_isBusy(UART)) {}
}

#define PAINT 0xA5A5A5A5u
static void stack_paint(void)
{
    uint32_t sp = __get_MSP();
    uint32_t* p = (uint32_t*)stack_base;
    for (; (uint32_t)p < sp - 64; p++) *p = PAINT;
}
static uint32_t stack_hwm(void)
{
    uint32_t* p = (uint32_t*)stack_base;
    while (*p == PAINT && (uint32_t)p < stack_top) p++;
    return stack_top - (uint32_t)p;
}

int main(void)
{
    Device_Init();
    SYSCFG_DL_init();
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    stack_top = (uint32_t)&__STACK_END; stack_base = (uint32_t)&__stack;
    stack_paint();
    static int16_t pcm[640];
    static uint8_t pkt[200];
    int opened = 0, frame = 0;

    for (;;) {
        while (rxb() != 0xA5) {}
        uint8_t cmd = rxb(); uint16_t n = rxb(); n |= (uint16_t)rxb() << 8;
        uint16_t ck = cmd + (n & 0xff) + (n >> 8);
        for (uint16_t i = 0; i < n; i++) { uint8_t b = rxb(); ck += b; if (i < sizeof body) body[i] = b; }
        uint16_t rk = rxb(); rk |= (uint16_t)rxb() << 8;
        if (rk != ck || n > sizeof body) { reply(1, 0, 0); continue; }
        uint8_t* r = body;
        if (cmd == 'I') {
            put32(r, CPUCLK_FREQ_HZ); put32(r + 4, STACKB); put32(r + 8, 0);
#ifdef FIXED_POINT
            put32(r + 12, 1);
#else
            put32(r + 12, 0);
#endif
            reply(0, r, 16);
        } else if (cmd == 'C') {
            put32(r, DWT->CYCCNT); reply(0, r, 4);
        } else if (cmd == 'N') {
            if (n != 4) { reply(3, 0, 0); continue; }
            spxr_cfg_t c = { body[0], body[1], body[2], body[3] };
            spxr_info_t in;
            uint32_t t0 = DWT->CYCCNT;
            int e = spxr_open(&c, &in);
            uint32_t dt = DWT->CYCCNT - t0;
            if (e) { opened = 0; reply(4, 0, 0); continue; }
            opened = 1; frame = in.frame;
            put32(r, in.frame); put32(r + 4, in.enc_bytes); put32(r + 8, in.dec_bytes); put32(r + 12, in.heap_peak); put32(r + 16, dt);
            reply(0, r, 20);
        } else if (cmd == 'E') {
            if (!opened || n != 2 * frame) { reply(3, 0, 0); continue; }
            memcpy(pcm, body, n);
            uint32_t t0 = DWT->CYCCNT;
            int k = spxr_encode(pcm, pkt, sizeof pkt);
            uint32_t dt = DWT->CYCCNT - t0;
            if (k <= 0) { reply(4, 0, 0); continue; }
            put32(r, dt); memcpy(r + 4, pkt, k); reply(0, r, 4 + k);
        } else if (cmd == 'Y') {
            if (!opened || n == 0 || n > sizeof pkt) { reply(3, 0, 0); continue; }
            memcpy(pkt, body, n);
            uint32_t t0 = DWT->CYCCNT;
            int e = spxr_decode(pkt, n, pcm);
            uint32_t dt = DWT->CYCCNT - t0;
            if (e) { reply(4, 0, 0); continue; }
            put32(r, dt); memcpy(r + 4, pcm, 2 * frame); reply(0, r, 4 + 2 * frame);
        } else if (cmd == 'H') {
            put32(r, stack_hwm()); reply(0, r, 4); stack_paint();
        } else reply(5, 0, 0);
    }
}
