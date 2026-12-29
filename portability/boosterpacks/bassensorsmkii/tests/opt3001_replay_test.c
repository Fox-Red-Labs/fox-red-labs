/* Host test of the OPT3001 driver against a model of the part: 16-bit registers behind a pointer, a conversion that takes time,
 * a supply pin, and faults that can be switched on. No hardware. Run: ./run.sh
 * The model follows the OPT3001 data sheet SBOS681: result 0x00, configuration 0x01, IDs 0x7E and 0x7F, result = mantissa << exponent
 * in 0.01 lux, the conversion-ready flag (bit 7 of the configuration) cleared when the configuration register is read.
 * Addresses, register numbers, identity words, the configuration word, the ready time and the test vectors come from the part
 * contract parts/opt3001.json through the generated opt3001_contract.h (tests/gen_contract.py). The vectors in the contract are
 * worked by hand from the data sheet's formula, not taken from the driver. */
#include <stdio.h>
#include "bassens.h"
#include "opt3001_contract.h"

static uint16_t reg[256];
static uint8_t  ptr;
static uint32_t now_ms, start_ms, ready_after_ms = OPT3001_READY_AFTER_MS;
static int      converting, powered, nack_after = -1, transfers, config_reads;
static uint16_t next_result, config_written;
static uint8_t  model_addr = 0x44;

static int bus_ok(uint8_t a)
{
    if (a != model_addr || !powered) return 0;
    if (nack_after >= 0 && transfers >= nack_after) return 0;
    transfers++;
    return 1;
}
int bs_port_i2c_write(uint8_t a, const uint8_t *d, uint8_t n)
{
    if (!bus_ok(a)) return -1;
    if (n >= 1) ptr = d[0];
    if (n == 3) {
        reg[ptr] = (uint16_t)((d[1] << 8) | d[2]);
        if (ptr == OPT3001_REG_CONFIG) {
            config_written = reg[ptr];
            if (((reg[ptr] >> 9) & 3) == 1) { converting = 1; start_ms = now_ms; }   /* single shot */
        }
    }
    return 0;
}
int bs_port_i2c_read(uint8_t a, uint8_t *d, uint8_t n)
{
    if (!bus_ok(a)) return -1;
    if (converting && now_ms - start_ms >= ready_after_ms) { converting = 0; reg[OPT3001_REG_RESULT] = next_result; reg[OPT3001_REG_CONFIG] |= OPT3001_READY_MASK; }
    uint16_t v = reg[ptr];
    if (ptr == OPT3001_REG_CONFIG) { config_reads++; reg[OPT3001_REG_CONFIG] &= (uint16_t)~OPT3001_READY_MASK; }
    if (n >= 1) d[0] = (uint8_t)(v >> 8);
    if (n >= 2) d[1] = (uint8_t)v;
    return 0;
}
void bs_port_pin_write(bs_pin_t p, int l) { if (p == BS_PIN_OPT_PWR) { powered = l; if (!l) converting = 0; } }
int32_t bs_port_adc_drv_mv(void) { return -1; }
void bs_port_delay_ms(uint32_t ms) { now_ms += ms; }
uint32_t bs_port_micros(void) { return now_ms * 1000u; }

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static void part_reset(void)
{
    for (int i = 0; i < 256; i++) reg[i] = 0;
    reg[OPT3001_REG_MFR] = OPT3001_MFR_ID; reg[OPT3001_REG_DEV] = OPT3001_DEV_ID; reg[0x01] = 0xC810;      /* reset value of the configuration, SBOS681 */
    ptr = 0; now_ms = 0; converting = 0; nack_after = -1; transfers = 0; config_reads = 0; ready_after_ms = OPT3001_READY_AFTER_MS; config_written = 0;
}
static int read_with(uint16_t raw, uint32_t *clux) { next_result = raw; config_reads = 0; return bs_opt3001_read_clux(clux); }

int main(void)
{
    uint32_t v = 0, t0;

    /* supply: V+ comes straight from header pin 27, high = on. Off, the part does not answer. */
    part_reset(); powered = 0;
    CHECK(bs_opt3001_probe() == -1);
    bs_power(BS_PIN_OPT_PWR, 1);
    CHECK(powered == 1);
    CHECK(bs_opt3001_probe() == 0);
    bs_power(BS_PIN_OPT_PWR, 0);
    CHECK(powered == 0 && bs_opt3001_probe() == -1);
    bs_power(BS_PIN_OPT_PWR, 1);

    /* identity: both words must match */
    reg[0x7F] = 0x3002; CHECK(bs_opt3001_probe() == -2);
    reg[0x7F] = 0x3001; reg[0x7E] = 0x4954; CHECK(bs_opt3001_probe() == -2);     /* bytes swapped */
    reg[0x7E] = 0x5449; CHECK(bs_opt3001_probe() == 0);

    /* the board's address is one the part can take, and the driver's polling matches what the contract says of it */
    { static const uint8_t opts[] = OPT3001_ADDR7_OPTIONS; int found = 0;
      for (unsigned k = 0; k < sizeof opts; k++) found |= (opts[k] == BS_ADDR_OPT3001);
      CHECK(found); model_addr = BS_ADDR_OPT3001; }

    /* conversion: exponent 1, mantissa 0x234 = 564 -> 564 * 2 = 1128 = 11.28 lux; then every vector of the contract */
    CHECK(read_with(0x1234, &v) == 0 && v == 1128);
    CHECK(config_written == OPT3001_CONFIG_WORD);                                /* automatic range, 100 ms, single shot */
    { static const struct { uint16_t word; uint32_t clux; } vec[] = OPT3001_VECTORS;
      for (unsigned k = 0; k < sizeof vec / sizeof vec[0]; k++) CHECK(read_with(vec[k].word, &v) == 0 && v == vec[k].clux);
      printf("contract vectors checked: %u\n", (unsigned)(sizeof vec / sizeof vec[0])); }

    /* timing: the data sheet's ready time is the 100 ms integration plus 3 ms. Polled every 5 ms that is 21 reads of the
     * configuration and 105 ms. A part ready at exactly 100 ms would take 20 reads. */
    t0 = now_ms; CHECK(read_with(0x1234, &v) == 0);
    CHECK(config_reads == (OPT3001_READY_AFTER_MS + OPT3001_POLL_MS - 1) / OPT3001_POLL_MS);
    CHECK(config_reads == 21 && now_ms - t0 == 105);
    printf("ready at %d ms: %d status reads, %u ms\n", OPT3001_READY_AFTER_MS, config_reads, (unsigned)(now_ms - t0));
    ready_after_ms = 100; t0 = now_ms; CHECK(read_with(0x1234, &v) == 0 && config_reads == 20 && now_ms - t0 == 100);
    printf("ready at 100 ms: %d status reads, %u ms\n", config_reads, (unsigned)(now_ms - t0));
    /* the driver waits at most poll x polls; a part that needs that long still answers, one that needs 5 ms more is a timeout,
     * not a stale reading */
    ready_after_ms = OPT3001_POLL_MS * OPT3001_MAX_POLLS; t0 = now_ms; CHECK(read_with(0x1234, &v) == 0 && now_ms - t0 == 200);
    ready_after_ms += 5; v = 77; CHECK(read_with(0x2222, &v) == -2 && v == 77);
    ready_after_ms = OPT3001_READY_AFTER_MS;

    /* bus faults: no answer at each step of the read leaves the caller's value alone */
    for (int k = 0; k < 4; k++) {
        part_reset(); powered = 1; nack_after = k; v = 77; next_result = 0x1234;
        CHECK(bs_opt3001_read_clux(&v) == -1 && v == 77);
    }
    /* supply lost in the middle of a conversion */
    part_reset(); powered = 1; next_result = 0x1234; nack_after = 3; CHECK(bs_opt3001_read_clux(&v) == -1);

    /* no result exponent above the contract's maximum exists: refused, and the caller's value is left alone */
    part_reset(); powered = 1; v = 77; CHECK(read_with(0xC001, &v) == -3 && v == 77);
    CHECK(read_with(0xF123, &v) == -3 && v == 77);

    /* the same part strapped to each address it can take: found there, and not at the pack's address unless that is the one */
    { static const uint8_t opts[] = OPT3001_ADDR7_OPTIONS;
      for (unsigned k = 0; k < sizeof opts; k++) {
          part_reset(); powered = 1; model_addr = opts[k]; next_result = 0x1234; v = 0;
          CHECK(bs_opt3001_probe_at(opts[k]) == 0);
          CHECK(bs_opt3001_read_clux_at(opts[k], &v) == 0 && v == 1128);
          CHECK((bs_opt3001_probe() == 0) == (opts[k] == BS_ADDR_OPT3001));
      }
      model_addr = BS_ADDR_OPT3001; }

    printf(fails ? "%d FAILED\n" : "opt3001 replay: all passed\n", fails);
    return fails != 0;
}
