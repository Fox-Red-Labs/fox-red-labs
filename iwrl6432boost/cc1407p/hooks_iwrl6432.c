/*
 * The seven things the CC1407P host driver needs from an IWRL6432BOOST, on the MMWAVE-L-SDK drivers.
 * Wires (iwrl6432boost/cc1407p/README.md): McSPI A on J2 (CLK pad D10, MOSI B12, MISO C11, CS0 D11),
 * SPI_INT on pad J10 (GPIO5, the board's HOST_INTR line), RESET_N on pad K11 (GPIO4, the nERROR line).
 *
 * Everything runs from the main loop: hb_poll() is called by the app's wait loops and does what an
 * interrupt would (transfer-done, the 30 us ready timer, the SPI_INT edge). That keeps the driver
 * single-threaded and needs no RTOS. SPI transfers are polled and synchronous; the done callback is
 * delivered from hb_poll() after hb_spi_start() has returned, as the driver expects.
 *
 * Chip select is the McSPI's own CS0 (pad D11 has no GPIO function), held asserted with the channel's
 * FORCE bit between transfers. MISO has to be read as a level while CS is low (the radio pulls it low
 * when it is ready), so hb_poci_high() flips pad C11 to GPIO1 and hb_spi_start() flips it back.
 *
 * McSPI smart idle (TI errata): the SDK's MCSPI_open writes SYSCONFIG with SIDLEMODE = no idle and
 * AUTOIDLE = off; hb_spi_sysconfig() reads it back so the app can print it.
 */
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <kernel/dpl/SystemP.h>
#include <kernel/dpl/ClockP.h>
#include <kernel/dpl/DebugP.h>
#include <kernel/dpl/AddrTranslateP.h>
#include <drivers/mcspi.h>
#include <drivers/gpio.h>
#include <drivers/pinmux.h>
#include <drivers/hw_include/hw_types.h>
#include <drivers/hw_include/cslr_soc.h>
#include "ti_drivers_config.h"
#include "ti_drivers_open_close.h"
#include "hal_bare.h"

#define PIN_RESET   GPIO_RADIO_RESET_PIN
#define PIN_INT     GPIO_RADIO_INT_PIN
#define PIN_POCI    1u                      /* pad C11 in mode 1 is GPIO1 */
#define SPI_BASE    CSL_MCU_MCSPI0_CFG_BASE
#define INT_RETRY_US 10000u                 /* a low SPI_INT that made no edge is handed over every 10 ms */

static unsigned trace_n;                    /* first 40 hook calls are printed */
#ifdef HB_QUIET                             /* the radar demo owns the UART: no prints */
#define TR(...) do { } while (0)
#else
#define TR(...) do { if (trace_n < 40u) { trace_n++; DebugP_log(__VA_ARGS__); } } while (0)
#endif
volatile uint32_t hb_spi_bytes, hb_spi_xfers, hb_spi_us, hb_int_calls;
volatile uint32_t hb_spi_errors;            /* McSPI transfers the SDK refused or did not finish (hb_spi_start) */

static uint32_t gpio;                       /* GPIO block base */
static volatile bool spi_done_pending, int_on, tmr_on, poci_as_gpio, cs_low;
static volatile uint64_t tmr_deadline;
static uint8_t int_prev = 1; static uint64_t int_low_since;
static Pinmux_PerCfg_t poci_gpio_cfg[] = { { PIN_PAD_AJ, (PIN_MODE(1) | PIN_PULL_DISABLE) }, { PINMUX_END, PINMUX_END } };
static Pinmux_PerCfg_t poci_spi_cfg[]  = { { PIN_PAD_AJ, (PIN_MODE(0) | PIN_PULL_DISABLE) }, { PINMUX_END, PINMUX_END } };

void hb_hw_init(void)
{
    gpio = (uint32_t)AddrTranslateP_getLocalAddr(GPIO_RADIO_RESET_BASE_ADDR);
    GPIO_setDirMode(gpio, PIN_RESET, GPIO_DIRECTION_OUTPUT);
    GPIO_pinWriteHigh(gpio, PIN_RESET);     /* RESET_N released */
    GPIO_setDirMode(gpio, PIN_INT, GPIO_DIRECTION_INPUT);
}
uint32_t hb_spi_sysconfig(void) { return HW_RD_REG32(SPI_BASE + CSL_APP_SPI_SYSCONFIG); }
uint32_t hb_now_us(void) { return (uint32_t)ClockP_getTimeUsec(); }
uint8_t hb_int_level(void) { return (uint8_t)(GPIO_pinRead(gpio, PIN_INT) != 0u); }   /* SPI_INT as read now (diagnostics) */

static void poci_to_spi(void)
{
    if (poci_as_gpio) { Pinmux_config(poci_spi_cfg, PINMUX_DOMAIN_ID_MAIN); poci_as_gpio = false; }
}

#ifdef STREET_DIAG
/* the last 8 transfers: time, length, whether there was a write, the first bytes each way (diagnostics) */
struct hb_xrec { uint32_t t_us; uint16_t len; uint8_t has_tx, int_before; uint8_t tx[12], rx[16]; };
struct hb_xrec hb_xlog[8]; volatile uint8_t hb_xlog_w;
#endif
void hb_spi_start(const uint8_t *tx, uint8_t *rx, uint16_t len)
{
#ifdef STREET_DIAG
    uint8_t int_b = (uint8_t)(GPIO_pinRead(gpio, PIN_INT) != 0u);
#endif
    MCSPI_Transaction t;
    uint32_t t0 = hb_now_us();
    poci_to_spi();
    MCSPI_Transaction_init(&t);
    t.channel = gConfigMcspi0ChCfg[0].chNum;
    t.dataSize = 8; t.csDisable = FALSE;    /* CS is held by hb_cs(), never released between transfers */
    t.count = len; t.txBuf = (void *)tx; t.rxBuf = rx; t.args = NULL;
    TR("spi: start len=%u tx0=0x%02x\r\n", (unsigned)len, (unsigned)(tx ? tx[0] : 0));
    int32_t rc = MCSPI_transfer(gMcspiHandle[CONFIG_MCSPI0], &t);
    TR("spi: done rc=%d status=%d rx0=0x%02x rx1=0x%02x\r\n", (int)rc, (int)t.status, (unsigned)(rx ? rx[0] : 0), (unsigned)((rx && len > 1) ? rx[1] : 0));
    if (rc != SystemP_SUCCESS || t.status != MCSPI_TRANSFER_COMPLETED) {
        /* Nothing was clocked (the SDK refuses a transfer while it still holds an older one, or a bad transaction), so the read
         * buffer holds whatever an earlier read left there. It is set to all ones, which no driver check accepts (length past
         * the block, CRC), so the read is dropped instead of an old reply being taken as new. The held transfer is forgotten:
         * polled and single-threaded, nothing else can own it, and keeping it would refuse every transfer after this one. */
        MCSPI_Config *c = (MCSPI_Config *)gMcspiHandle[CONFIG_MCSPI0];
        if (c && c->object) { c->object->currTransaction = NULL; }
        if (rx) { memset(rx, 0xFF, len); }
        hb_spi_errors++;
    }
    hb_spi_bytes += len; hb_spi_xfers++; hb_spi_us += hb_now_us() - t0;
#ifdef STREET_DIAG
    { struct hb_xrec *r = &hb_xlog[hb_xlog_w & 7u]; r->t_us = t0; r->len = len; r->has_tx = tx != NULL; r->int_before = int_b;
      for (unsigned i = 0; i < 12u; i++) { r->tx[i] = (tx && i < len) ? tx[i] : 0u; }
      for (unsigned i = 0; i < 16u; i++) { r->rx[i] = (rx && i < len) ? rx[i] : 0u; }
      hb_xlog_w++; }
#endif
    spi_done_pending = true;
}

void hb_cs(bool asserted)
{
    cs_low = asserted;
    TR("cs: %u\r\n", (unsigned)asserted);
    if (asserted) {
        /* FORCE alone pulls CS low. The channel stays disabled: MCSPI_transfer sets the word size and the FIFO
         * first and enables it itself, and a polled transfer on a channel that is already enabled never ends. */
        CSL_REG32_FINS(SPI_BASE + APP_SPI_CHCONF(0), APP_SPI_CH0CONF_FORCE, CSL_APP_SPI_CH0CONF_FORCE_ASSERT);
    } else {
        poci_to_spi();
        CSL_REG32_FINS(SPI_BASE + APP_SPI_CHCONF(0), APP_SPI_CH0CONF_FORCE, CSL_APP_SPI_CH0CONF_FORCE_DEASSERT);
        CSL_REG32_FINS(SPI_BASE + APP_SPI_CHCTRL(0), APP_SPI_CH0CTRL_EN, CSL_APP_SPI_CH0CTRL_EN_NACT);
    }
}
/* From nothing again, after the app closed and opened McSPI: POCI back on the SPI pin, CS released, channel 0 off,
 * no transfer-done owed. radio_link.c calls it when it restarts the radio (README, "SPI reset on radio restart"). */
void hb_spi_reset(void)
{
    Pinmux_config(poci_spi_cfg, PINMUX_DOMAIN_ID_MAIN); poci_as_gpio = false;
    CSL_REG32_FINS(SPI_BASE + APP_SPI_CHCONF(0), APP_SPI_CH0CONF_FORCE, CSL_APP_SPI_CH0CONF_FORCE_DEASSERT);
    CSL_REG32_FINS(SPI_BASE + APP_SPI_CHCTRL(0), APP_SPI_CH0CTRL_EN, CSL_APP_SPI_CH0CTRL_EN_NACT);
    cs_low = false; spi_done_pending = false;
}
bool hb_poci_high(void)
{
    if (!poci_as_gpio) { Pinmux_config(poci_gpio_cfg, PINMUX_DOMAIN_ID_MAIN); GPIO_setDirMode(gpio, PIN_POCI, GPIO_DIRECTION_INPUT); poci_as_gpio = true; }
    return GPIO_pinRead(gpio, PIN_POCI) != 0u;
}
void hb_reset(bool asserted)
{
    TR("reset: %u\r\n", (unsigned)asserted);
    if (asserted) { GPIO_pinWriteLow(gpio, PIN_RESET); } else { GPIO_pinWriteHigh(gpio, PIN_RESET); }
}
void hb_int_enable(bool on)
{
    TR("int_enable: %u\r\n", (unsigned)on);
    int_on = on; int_prev = (GPIO_pinRead(gpio, PIN_INT) != 0u); int_low_since = ClockP_getTimeUsec();
}
void hb_delay_us(uint32_t us)
{
    uint64_t end = ClockP_getTimeUsec() + us;
    while (ClockP_getTimeUsec() < end) { }
}
void hb_timer_oneshot_us(uint32_t us) { TR("timer: %u us\r\n", (unsigned)us); tmr_deadline = ClockP_getTimeUsec() + us; tmr_on = true; }
void hb_timer_stop(void) { tmr_on = false; }

/* Does what the interrupts would. Call it in every wait loop. */
void hb_poll(void)
{
    if (spi_done_pending) { spi_done_pending = false; hb_spi_done(); }
    if (tmr_on && ClockP_getTimeUsec() >= tmr_deadline) { tmr_on = false; hb_timer_isr(); }
    if (int_on) {
        uint8_t lvl = (GPIO_pinRead(gpio, PIN_INT) != 0u);
        uint64_t now = ClockP_getTimeUsec();
        if (lvl) { int_low_since = now; }
        /* A falling edge always counts. A line that stays low is handed over again only between transactions:
         * a repeat while chip select is low marks the radio ready in the middle of a transfer. */
        else if (int_prev || (!cs_low && (now - int_low_since) >= INT_RETRY_US)) { int_low_since = now; hb_int_calls++; hb_int_isr(); }
        int_prev = lvl;
    }
}

/* Called on every turn of a radio wait; an application may define it (for example to yield and keep a deadline). */
__attribute__((weak)) void hb_idle_extra(void) { }

/* Forget everything the poll loop holds, for an application that starts the radio driver again from nothing. */
void hb_forget(void)
{
    spi_done_pending = false; tmr_on = false; int_on = false; int_prev = 1; hb_cs(false);
}

/* The host layer's open waits for the ready timer; with no interrupts here, the wait has to poll. */
void hb_idle(void)
{
    static uint64_t last;
    uint64_t now = ClockP_getTimeUsec();
    hb_poll();
#ifndef HB_QUIET
    if (now - last >= 1000000u) {       /* once a second while a wait is stuck: what the pins and counters say */
        last = now;
        DebugP_log("wait: INT=%u spi_xfers=%u spi_bytes=%u int_calls=%u\r\n", (unsigned)(GPIO_pinRead(gpio, PIN_INT) != 0u),
                   (unsigned)hb_spi_xfers, (unsigned)hb_spi_bytes, (unsigned)hb_int_calls);
    }
#else
    (void)last; (void)now;
#endif
    hb_idle_extra();
}

/* Boot check of the wires: pulse reset, then sample SPI_INT and MISO (with chip select low) for 100 ms. */
void hb_wire_check(void)
{
    static const uint16_t at_ms[] = { 0, 1, 5, 30, 100 };
    uint64_t t0;
    trace_n = 40u;                          /* quiet during the wire check */
    DebugP_log("wires: before reset INT=%u\r\n", (unsigned)(GPIO_pinRead(gpio, PIN_INT) != 0u));
    hb_reset(true); hb_delay_us(1000);
    DebugP_log("wires: reset low  INT=%u\r\n", (unsigned)(GPIO_pinRead(gpio, PIN_INT) != 0u));
    hb_reset(false); t0 = ClockP_getTimeUsec();
    for (unsigned i = 0; i < 5; i++) {
        while (ClockP_getTimeUsec() - t0 < (uint64_t)at_ms[i] * 1000u) { }
        unsigned intl = (GPIO_pinRead(gpio, PIN_INT) != 0u);
        hb_cs(false); unsigned miso_idle = hb_poci_high();
        hb_cs(true); hb_delay_us(200); unsigned miso_cs = hb_poci_high(); hb_cs(false);
        DebugP_log("wires: +%u ms INT=%u MISO(cs high)=%u MISO(cs low)=%u\r\n", (unsigned)at_ms[i], intl, miso_idle, miso_cs);
    }
    {   /* same two reads with the pad's pull-up on: 1 then 0 means the radio drives MISO low only when selected */
        Pinmux_PerCfg_t pu[] = { { PIN_PAD_AJ, (PIN_MODE(1) | PIN_PULL_DIRECTION) }, { PINMUX_END, PINMUX_END } };
        hb_cs(false); (void)hb_poci_high(); Pinmux_config(pu, PINMUX_DOMAIN_ID_MAIN); hb_delay_us(500);
        unsigned a = (GPIO_pinRead(gpio, PIN_POCI) != 0u);
        CSL_REG32_FINS(SPI_BASE + APP_SPI_CHCONF(0), APP_SPI_CH0CONF_FORCE, CSL_APP_SPI_CH0CONF_FORCE_ASSERT); hb_delay_us(500);
        unsigned b = (GPIO_pinRead(gpio, PIN_POCI) != 0u);
        hb_cs(false);
        DebugP_log("wires: pull-up on, MISO(cs high)=%u MISO(cs low)=%u\r\n", a, b);
    }
    trace_n = 0u;
}
