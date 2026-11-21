/*
 * Modbus RTU server on the LP-MSPM0G3507, over the probe's serial port (UART0, 115200 8N1).
 * nanoMODBUS v1.23.0 does the protocol; this file is the register map.
 *
 *   Coils               0 red, 1 green, 2 blue  (RGB LED; read and write)
 *   Discrete inputs     0 S1 pressed
 *   Input registers     0 die temperature in 0.1 C (signed)
 *                       1 uptime seconds, low 16 bits    2 uptime seconds, high 16 bits
 *                       3 frames received with a bad CRC (wraps at 65536)
 *   Holding registers   0 blink period in ms (0 = steady, else 10..60000; lit colors flash)
 *                       1..16 scratch, read and write, start at 0
 * Unit id 1.
 */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "ti_msp_dl_config.h"
#include "nanomodbus.h"
#include "nmbs_platform.h"

#define UNIT_ID        1
#define N_COILS        3
#define N_DISCRETE     1
#define N_INPUT_REGS   4
#define N_HOLD_REGS    17
#define BLINK_MIN_MS   10
#define BLINK_MAX_MS   60000
#define READ_TIMEOUT_MS 2   /* wait this long for the first byte of a request, then go round the loop */
#define BYTE_TIMEOUT_MS 5   /* longest gap between two bytes of one frame */

static nmbs_t g_nmbs;
static bool g_coil[N_COILS];
static uint16_t g_hold[N_HOLD_REGS];
static volatile int16_t g_temp_dc;   /* die temperature, 0.1 C */
static volatile uint16_t g_crc_errors;

/* ---- hardware ---- */

static bool s1_pressed(void)
{
    return DL_GPIO_readPins(GPIO_BTN_PORT, GPIO_BTN_S1_PIN) != 0;
}

static int16_t read_temp_dc(void)
{
    /* Average of 8 conversions. The device stores the 30 C reading for VREF = 3.3 V (VDDA) in
     * TEMP_SENSE0; the slope is -1.8 mV/C. One count is 3.3 V / 4096 = 0.8057 mV = 0.4476 C,
     * so 4.476 in units of 0.1 C. */
    uint32_t sum = 0;
    for (int i = 0; i < 8; i++) {
        DL_ADC12_startConversion(ADC12_0_INST);
        while (!DL_ADC12_getRawInterruptStatus(ADC12_0_INST, DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED)) {
        }
        DL_ADC12_stopConversion(ADC12_0_INST);
        sum += DL_ADC12_getMemResult(ADC12_0_INST, ADC12_0_ADCMEM_0);
        DL_ADC12_clearInterruptStatus(ADC12_0_INST, DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED);
    }
    int32_t adc8 = (int32_t) sum;                                   /* 8 x counts */
    int32_t cal8 = 8 * (int32_t) DL_SYSCTL_getTempCalibrationConstant();
    return (int16_t) (300 - ((adc8 - cal8) * 4476) / 8000);
}

static void leds_apply(void)
{
    uint16_t period = g_hold[0];
    bool phase = true;
    if (period) phase = (platform_ms() % period) < (uint32_t) (period / 2u);
    uint32_t on = 0, off = 0;
    if (g_coil[0] && phase) on |= GPIO_LEDS_RED_PIN; else off |= GPIO_LEDS_RED_PIN;
    if (g_coil[1] && phase) on |= GPIO_LEDS_GREEN_PIN; else off |= GPIO_LEDS_GREEN_PIN;
    if (g_coil[2] && phase) on |= GPIO_LEDS_BLUE_PIN; else off |= GPIO_LEDS_BLUE_PIN;
    DL_GPIO_clearPins(GPIO_LEDS_PORT, off);
    DL_GPIO_setPins(GPIO_LEDS_PORT, on);
}

/* ---- Modbus callbacks ---- */

static nmbs_error cb_read_coils(uint16_t a, uint16_t q, nmbs_bitfield out, uint8_t u, void *arg)
{
    (void) u; (void) arg;
    if ((uint32_t) a + q > N_COILS) return NMBS_EXCEPTION_ILLEGAL_DATA_ADDRESS;
    for (uint16_t i = 0; i < q; i++) nmbs_bitfield_write(out, i, g_coil[a + i]);
    return NMBS_ERROR_NONE;
}

static nmbs_error cb_read_discrete(uint16_t a, uint16_t q, nmbs_bitfield out, uint8_t u, void *arg)
{
    (void) u; (void) arg;
    if ((uint32_t) a + q > N_DISCRETE) return NMBS_EXCEPTION_ILLEGAL_DATA_ADDRESS;
    nmbs_bitfield_write(out, 0, s1_pressed());
    return NMBS_ERROR_NONE;
}

static nmbs_error cb_read_holding(uint16_t a, uint16_t q, uint16_t *out, uint8_t u, void *arg)
{
    (void) u; (void) arg;
    if ((uint32_t) a + q > N_HOLD_REGS) return NMBS_EXCEPTION_ILLEGAL_DATA_ADDRESS;
    memcpy(out, &g_hold[a], q * sizeof(uint16_t));
    return NMBS_ERROR_NONE;
}

static nmbs_error cb_read_input(uint16_t a, uint16_t q, uint16_t *out, uint8_t u, void *arg)
{
    (void) u; (void) arg;
    if ((uint32_t) a + q > N_INPUT_REGS) return NMBS_EXCEPTION_ILLEGAL_DATA_ADDRESS;
    uint32_t up = platform_ms() / 1000u;
    uint16_t v[N_INPUT_REGS] = {(uint16_t) g_temp_dc, (uint16_t) up, (uint16_t) (up >> 16), g_crc_errors};
    memcpy(out, &v[a], q * sizeof(uint16_t));
    return NMBS_ERROR_NONE;
}

static nmbs_error cb_write_coil(uint16_t a, bool v, uint8_t u, void *arg)
{
    (void) u; (void) arg;
    if (a >= N_COILS) return NMBS_EXCEPTION_ILLEGAL_DATA_ADDRESS;
    g_coil[a] = v;
    return NMBS_ERROR_NONE;
}

static nmbs_error cb_write_coils(uint16_t a, uint16_t q, const nmbs_bitfield c, uint8_t u, void *arg)
{
    (void) u; (void) arg;
    if ((uint32_t) a + q > N_COILS) return NMBS_EXCEPTION_ILLEGAL_DATA_ADDRESS;
    for (uint16_t i = 0; i < q; i++) g_coil[a + i] = nmbs_bitfield_read(c, i);
    return NMBS_ERROR_NONE;
}

static nmbs_error check_blink(uint16_t a, uint16_t v)
{
    if (a == 0 && v != 0 && (v < BLINK_MIN_MS || v > BLINK_MAX_MS)) return NMBS_EXCEPTION_ILLEGAL_DATA_VALUE;
    return NMBS_ERROR_NONE;
}

static nmbs_error cb_write_reg(uint16_t a, uint16_t v, uint8_t u, void *arg)
{
    (void) u; (void) arg;
    if (a >= N_HOLD_REGS) return NMBS_EXCEPTION_ILLEGAL_DATA_ADDRESS;
    nmbs_error e = check_blink(a, v);
    if (e) return e;
    g_hold[a] = v;
    return NMBS_ERROR_NONE;
}

static nmbs_error cb_write_regs(uint16_t a, uint16_t q, const uint16_t *r, uint8_t u, void *arg)
{
    (void) u; (void) arg;
    if ((uint32_t) a + q > N_HOLD_REGS) return NMBS_EXCEPTION_ILLEGAL_DATA_ADDRESS;
    if (a == 0) {
        nmbs_error e = check_blink(0, r[0]);
        if (e) return e;
    }
    memcpy(&g_hold[a], r, q * sizeof(uint16_t));
    return NMBS_ERROR_NONE;
}

int main(void)
{
    SYSCFG_DL_init();
    platform_init();

    nmbs_platform_conf pc;
    platform_conf(&pc);
    nmbs_callbacks cb;
    nmbs_callbacks_create(&cb);
    cb.read_coils = cb_read_coils;
    cb.read_discrete_inputs = cb_read_discrete;
    cb.read_holding_registers = cb_read_holding;
    cb.read_input_registers = cb_read_input;
    cb.write_single_coil = cb_write_coil;
    cb.write_single_register = cb_write_reg;
    cb.write_multiple_coils = cb_write_coils;
    cb.write_multiple_registers = cb_write_regs;
    if (nmbs_server_create(&g_nmbs, UNIT_ID, &pc, &cb) != NMBS_ERROR_NONE) for (;;) {}
    nmbs_set_read_timeout(&g_nmbs, READ_TIMEOUT_MS);
    nmbs_set_byte_timeout(&g_nmbs, BYTE_TIMEOUT_MS);

    uint32_t next_temp = 0;
    for (;;) {
        if (nmbs_server_poll(&g_nmbs) == NMBS_ERROR_CRC) g_crc_errors++;
        leds_apply();
        if ((int32_t) (platform_ms() - next_temp) >= 0) {
            g_temp_dc = read_temp_dc();
            next_temp = platform_ms() + 200;
        }
    }
}
