/* OPT3001 (SBOS681): config 0x01, result 0x00, IDs 0x7E and 0x7F. Result = mantissa (12 bit) << exponent (4 bit) x 0.01 lux.
 * The part answers at 0x44 to 0x47 by how its ADDR pin is tied (parts/opt3001.json); the _at calls take the address, so two
 * parts can share a bus. The calls without an address use the pack's, BS_ADDR_OPT3001. */
#include "bassens.h"

int bs_opt3001_probe_at(uint8_t addr)
{
    uint16_t m, d;
    if (bs_reg_read16be(addr, 0x7E, &m) || bs_reg_read16be(addr, 0x7F, &d)) return -1;
    return (m == 0x5449 && d == 0x3001) ? 0 : -2;
}

int bs_opt3001_read_clux_at(uint8_t addr, uint32_t *centi_lux)
{
    uint16_t c = 0, r;
    /* automatic range (0xC), 100 ms conversion (CT = 0), single shot (M = 01) */
    if (bs_reg_write16be(addr, 0x01, 0xC200)) return -1;
    for (int i = 0; i < 40; i++) {
        bs_port_delay_ms(5);
        if (bs_reg_read16be(addr, 0x01, &c)) return -1;
        if (c & 0x0080) break;                                    /* conversion ready */
    }
    if (!(c & 0x0080)) return -2;
    if (bs_reg_read16be(addr, 0x00, &r)) return -1;
    if ((r >> 12) > 11) return -3;                                /* no such range: not a result the part can give */
    *centi_lux = (uint32_t)(r & 0x0FFF) << (r >> 12);
    return 0;
}

int bs_opt3001_probe(void) { return bs_opt3001_probe_at(BS_ADDR_OPT3001); }
int bs_opt3001_read_clux(uint32_t *centi_lux) { return bs_opt3001_read_clux_at(BS_ADDR_OPT3001, centi_lux); }
