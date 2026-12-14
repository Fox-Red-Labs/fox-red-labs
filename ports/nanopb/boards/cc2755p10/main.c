/* nanopb command server for the LP-EM-CC2755P10: a framed Protocol Buffers link over the XDS110 backchannel UART.
 * Same protocol and logic as ports/nanopb/board/main.c (the LP-MSPM0L1306 build); only the board layer differs:
 * TI Drivers UART2 and GPIO instead of DriverLib, the Cortex-M33 DWT cycle counter instead of SysTick, a millisecond
 * clock derived from that counter instead of a timer interrupt, and no temperature read (READ_TEMP gets BAD_COMMAND).
 * Frame: one length byte N (0..RX_MAX), then N bytes of an encoded frl.Command. Reply: one length byte, then an encoded frl.Report.
 * No malloc: a command struct, a report struct, an 80-byte receive buffer and a 112-byte transmit buffer, all static.
 * Build flags: -DSTACK_BYTES=n */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <NoRTOS.h>
#include <ti/drivers/Board.h>
#include <ti/drivers/GPIO.h>
#include <ti/drivers/UART2.h>
#include <ti/devices/DeviceFamily.h>
#include DeviceFamily_constructPath(cmsis/device.h)
#include "ti_drivers_config.h"
#include "pb_encode.h"
#include "pb_decode.h"
#include "sensor.pb.h"

#ifndef STACK_BYTES
#define STACK_BYTES 1024
#endif
#define CPU_HZ   96000000u
#define RX_MAX   (frl_Command_size + 4)     /* longest Command that can be valid, plus margin */
#define TX_MAX   frl_Report_size
#define IDLE_MS  20                          /* silence that ends a bad frame */

extern uint32_t __STACK_END;                 /* linker: top of the stack */

static UART2_Handle uart;
static uint8_t  rx[RX_MAX];
static uint8_t  tx[TX_MAX];
static frl_Command cmd;
static frl_Report  rep;
static uint32_t g_count, g_prev_enc;
static frl_State g_state;

/* cycles: the 32-bit DWT counter, read with unsigned subtraction (wraps every 44.7 s at 96 MHz) */
static inline void cyc_start(void) { DCB->DEMCR |= DCB_DEMCR_TRCENA_Msk; DWT->CYCCNT = 0; DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk; }
static inline uint32_t cyc_now(void) { return DWT->CYCCNT; }
#define CYC_SINCE(t0) ((uint32_t)(cyc_now() - (t0)))

/* milliseconds since start, from the same counter; it is called from every wait loop, so the wrap is always seen */
static uint32_t ms_now(void)
{
    static uint32_t last, ms, rem;           /* rem: cycles not yet turned into whole milliseconds */
    uint32_t now = cyc_now();
    rem += now - last; last = now;
    ms += rem / (CPU_HZ / 1000u); rem %= (CPU_HZ / 1000u);
    return ms;
}

static int rx_byte(uint32_t timeout_ms)      /* -1 on timeout; 0 timeout means wait forever */
{
    uint32_t t0 = ms_now();
    for (;;) {
        uint8_t b; size_t n = 0;
        int_fast16_t st = UART2_read(uart, &b, 1, &n);
        if (st == UART2_STATUS_SUCCESS && n == 1) return b;
        if (timeout_ms && (uint32_t)(ms_now() - t0) >= timeout_ms) return -1;
    }
}
static void tx_bytes(const uint8_t *p, size_t n) { size_t w = 0; while (w < n) { size_t k = 0; UART2_write(uart, p + w, n - w, &k); w += k; } }
static void drain(void) { while (rx_byte(IDLE_MS) >= 0) {} }

static int led_on(void) { return GPIO_read(CONFIG_GPIO_LED_0) == CONFIG_GPIO_LED_ON; }
static void led_set(int on) { GPIO_write(CONFIG_GPIO_LED_0, on ? CONFIG_GPIO_LED_ON : CONFIG_GPIO_LED_OFF); }

static uint32_t stack_peak(void)             /* bytes of stack ever used, by the paint left untouched */
{
    const uint8_t *lo = (const uint8_t *)((uintptr_t)&__STACK_END - STACK_BYTES), *p = lo;
    while (p < (const uint8_t *)&__STACK_END && *p == 0xA5) p++;
    return (uint32_t)((const uint8_t *)&__STACK_END - p);
}

static void send_report(void)
{
    pb_ostream_t os = pb_ostream_from_buffer(tx, sizeof tx);
    uint32_t t0 = cyc_now();
    int ok = pb_encode(&os, &frl_Report_msg, &rep);
    g_prev_enc = CYC_SINCE(t0);
    if (!ok) { os.bytes_written = 0; }
    uint8_t len = (uint8_t)os.bytes_written;
    tx_bytes(&len, 1);
    tx_bytes(tx, os.bytes_written);
}

static void fail_reply(frl_Status st)
{
    memset(&rep, 0, sizeof rep);
    rep.timestamp_ms = ms_now(); rep.state = g_state; rep.status = st;
    send_report();
}

static void server(void)
{
    for (;;) {
        int n = rx_byte(0);
        if (n > RX_MAX) { drain(); fail_reply(frl_Status_STATUS_BAD_FRAME); continue; }
        int got = 0, c = 0;
        while (got < n && (c = rx_byte(IDLE_MS)) >= 0) rx[got++] = (uint8_t)c;
        if (got < n) { drain(); fail_reply(frl_Status_STATUS_BAD_FRAME); continue; }

        memset(&cmd, 0, sizeof cmd);
        pb_istream_t is = pb_istream_from_buffer(rx, (size_t)n);
        uint32_t t0 = cyc_now();
        int ok = pb_decode(&is, &frl_Command_msg, &cmd);
        uint32_t dec = CYC_SINCE(t0);
        if (!ok) { drain(); fail_reply(frl_Status_STATUS_DECODE_ERROR); continue; }

        g_count++;
        memset(&rep, 0, sizeof rep);
        rep.seq = cmd.seq;
        rep.has_detail = true;
        rep.detail.decode_cycles = dec;
        rep.detail.encode_cycles = g_prev_enc;
        rep.status = frl_Status_STATUS_OK;
        rep.detail.counter = g_count;     /* commands handled so far, this one included */
        switch (cmd.which_action) {
        case frl_Command_set_led_tag:
            led_set(cmd.action.set_led.on);
            g_state = cmd.action.set_led.on ? frl_State_STATE_RUN : frl_State_STATE_IDLE;
            strcpy(rep.label, "led");
            break;
        case frl_Command_read_tag:
            switch (cmd.action.read.what) {
            case frl_ReadWhat_READ_PIN:     strcpy(rep.label, "pin"); break;
            case frl_ReadWhat_READ_COUNTER: strcpy(rep.label, "counter"); break;
            case frl_ReadWhat_READ_STACK:   strcpy(rep.label, "stack"); rep.detail.counter = stack_peak(); break;
            default: rep.status = frl_Status_STATUS_BAD_COMMAND; break;   /* READ_TEMP: not built on this board */
            }
            break;
        case frl_Command_echo_tag:
            rep.reading_milli = cmd.action.echo.value;
            rep.detail.echo_value = cmd.action.echo.value;
            strcpy(rep.label, cmd.action.echo.text);
            rep.samples_count = cmd.action.echo.samples_count;
            for (pb_size_t i = 0; i < rep.samples_count; i++) rep.samples[i] = cmd.action.echo.samples[i];
            break;
        default:
            rep.status = frl_Status_STATUS_BAD_COMMAND;
            break;
        }
        rep.detail.pin = led_on();
        rep.state = g_state;
        rep.timestamp_ms = ms_now();
        send_report();
    }
}

int main(void)
{
    /* paint the stack below the current frame so stack_peak() can find the deepest use */
    { uint8_t *lo = (uint8_t *)((uintptr_t)&__STACK_END - STACK_BYTES); uint8_t *sp = (uint8_t *)__get_MSP() - 64;
      while (lo < sp) *lo++ = 0xA5; }
    Board_init();
    NoRTOS_start();
    GPIO_init();
    GPIO_setConfig(CONFIG_GPIO_LED_0, GPIO_CFG_OUT_STD | GPIO_CFG_OUT_LOW);
    cyc_start();
    UART2_Params up;
    UART2_Params_init(&up);
    up.baudRate = 921600;
    up.readMode = UART2_Mode_NONBLOCKING;
    up.writeMode = UART2_Mode_BLOCKING;
    uart = UART2_open(CONFIG_UART2_0, &up);
    if (uart == NULL) { for (;;) {} }
    UART2_rxEnable(uart);
    led_set(0);
    server();
    return 0;
}
