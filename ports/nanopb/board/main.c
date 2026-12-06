/* nanopb command server: a framed Protocol Buffers link over the UART. No malloc, static buffers.
 * Frame: one length byte N (0..RX_MAX), then N bytes of an encoded frl.Command.
 * Reply: one length byte, then an encoded frl.Report. Any bad frame gets a Report with status != OK.
 * Board-specific names (GPIO_LED_*, UART_0_INST, TIMER_MS_INST) come from the SysConfig file.
 * Build flags: -DNO_TEMP (no ADC temperature sensor), -DLED_ACTIVE_LOW, -DSTACK_BYTES=n, -DNO_ENCODE_STATS. */
#include <stdint.h>
#include <string.h>
#include "ti_msp_dl_config.h"
#include "pb_encode.h"
#include "pb_decode.h"
#include "sensor.pb.h"

#ifndef STACK_BYTES
#define STACK_BYTES 1024
#endif
#define RX_MAX   (frl_Command_size + 4)     /* longest Command that can be valid, plus margin */
#define TX_MAX   frl_Report_size
#define IDLE_MS  20                          /* silence that ends a bad frame */

extern uint32_t __STACK_END;                 /* linker: top of the stack */

static volatile uint32_t g_ms;
static uint8_t  rx[RX_MAX];
static uint8_t  tx[TX_MAX];
static frl_Command cmd;
static frl_Report  rep;
static uint32_t g_count, g_prev_enc;
static frl_State g_state;

void TIMER_MS_INST_IRQHandler(void)
{
    if (DL_Timer_getPendingInterrupt(TIMER_MS_INST) == DL_TIMER_IIDX_ZERO) g_ms++;
}

#ifndef NO_SYSTICK
static inline void cyc_start(void) { SysTick->LOAD = 0xFFFFFF; SysTick->VAL = 0; SysTick->CTRL = 5; }
static inline uint32_t cyc_now(void) { return (0xFFFFFFu - SysTick->VAL) & 0xFFFFFFu; }
#define CYC_SINCE(t0) ((cyc_now() - (t0)) & 0xFFFFFFu)   /* the 24-bit counter wraps every 0.52 s */
#else
/* The MSPM0C1104 has no SysTick (CTRL reads 0 after a write of 5). Cycles come from the 1 kHz timer instead: it runs
 * undivided from the CPU clock and counts down from TIMER_MS_INST_LOAD_VALUE, so one count is one CPU cycle.
 * Time = whole milliseconds (g_ms, set in the interrupt) times CYC_PER_MS plus the count since the last reload. */
#define CYC_PER_MS (TIMER_MS_INST_LOAD_VALUE + 1u)
static inline void cyc_start(void) {}
static uint32_t cyc_now(void)
{
    uint32_t m, m2, c, z, z2;
    do {
        m = g_ms; z = DL_TimerA_getRawInterruptStatus(TIMER_MS_INST, DL_TIMERA_INTERRUPT_ZERO_EVENT);
        c = DL_TimerA_getTimerCount(TIMER_MS_INST);
        z2 = DL_TimerA_getRawInterruptStatus(TIMER_MS_INST, DL_TIMERA_INTERRUPT_ZERO_EVENT); m2 = g_ms;
    } while (m != m2 || z != z2);
    if (z) m++;                              /* the counter reloaded but the interrupt has not run yet */
    return m * CYC_PER_MS + (TIMER_MS_INST_LOAD_VALUE - c);
}
#define CYC_SINCE(t0) (cyc_now() - (t0))
#endif

static int rx_byte(uint32_t timeout_ms)      /* -1 on timeout; 0 timeout means wait forever */
{
    uint32_t t0 = g_ms;
    for (;;) {
        if (!DL_UART_Main_isRXFIFOEmpty(UART_0_INST)) return DL_UART_Main_receiveData(UART_0_INST);
        if (timeout_ms && (uint32_t)(g_ms - t0) >= timeout_ms) return -1;
    }
}
static void tx_byte(uint8_t b) { DL_UART_Main_transmitDataBlocking(UART_0_INST, b); }
static void drain(void) { while (rx_byte(IDLE_MS) >= 0) {} }

static int led_on(void)
{
#ifdef LED_ACTIVE_LOW
    return DL_GPIO_readPins(GPIO_LED_PORT, GPIO_LED_PIN_PIN) == 0;
#else
    return DL_GPIO_readPins(GPIO_LED_PORT, GPIO_LED_PIN_PIN) != 0;
#endif
}
static void led_set(int on)
{
#ifdef LED_ACTIVE_LOW
    on = !on;
#endif
    if (on) DL_GPIO_setPins(GPIO_LED_PORT, GPIO_LED_PIN_PIN); else DL_GPIO_clearPins(GPIO_LED_PORT, GPIO_LED_PIN_PIN);
}

#ifndef NO_TEMP
static uint32_t temp_code(void)              /* raw 12-bit code of the internal temperature sensor */
{
    DL_ADC12_startConversion(ADC12_0_INST);
    while (!DL_ADC12_getRawInterruptStatus(ADC12_0_INST, DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED)) {}
    DL_ADC12_clearInterruptStatus(ADC12_0_INST, DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED);
    DL_ADC12_stopConversion(ADC12_0_INST);
    return DL_ADC12_getMemResult(ADC12_0_INST, ADC12_0_ADCMEM_0);
}
#endif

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
    tx_byte((uint8_t)os.bytes_written);
    for (size_t i = 0; i < os.bytes_written; i++) tx_byte(tx[i]);
}

static void fail_reply(frl_Status st)
{
    memset(&rep, 0, sizeof rep);
    rep.timestamp_ms = g_ms; rep.state = g_state; rep.status = st;
    send_report();
}

int main(void)
{
    /* paint the stack below the current frame so stack_peak() can find the deepest use */
    { uint8_t *lo = (uint8_t *)((uintptr_t)&__STACK_END - STACK_BYTES); uint8_t *sp = (uint8_t *)__get_MSP() - 64;
      while (lo < sp) *lo++ = 0xA5; }
    SYSCFG_DL_init();
    IOMUX->SECCFG.PINCM[GPIO_LED_PIN_IOMUX] |= IOMUX_PINCM_INENA_ENABLE;   /* the output pin must also have its input buffer on to be read back */
    cyc_start();
    led_set(0);
    NVIC_EnableIRQ(TIMER_MS_INST_INT_IRQN);
    DL_Timer_startCounter(TIMER_MS_INST);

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
            case frl_ReadWhat_READ_TEMP:
#ifndef NO_TEMP
                strcpy(rep.label, "temp"); rep.reading_milli = (int32_t)temp_code() * 1000; break;
#else
                rep.status = frl_Status_STATUS_BAD_COMMAND; break;
#endif
            default: rep.status = frl_Status_STATUS_BAD_COMMAND; break;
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
        rep.timestamp_ms = g_ms;
        send_report();
    }
}
