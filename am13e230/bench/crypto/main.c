/*
 * AES-256 ECB encrypt and CRC-32/MPEG-2 on the LP-AM13E230: the AES and CRCP hardware through DriverLib against software
 * (tiny-AES-c, unmodified, AES256; a 256-entry CRC table). Ported from mspm33c321a/bench/aes and crc.
 * AES: 16 bytes and 1,024 bytes, key setup inside ("keyin") and outside ("keyout") the timing. Checked against NIST SP 800-38A F.1.5
 * (first block) and hardware against software on the whole 1 kB. CRC over 1,024 bytes, checked on "123456789" (0x0376E6E7) and hardware
 * against software. DWT cycle counter, best of 5. Results stay in RAM (structs ar2 and cr). SysConfig file: TI's crcp_checksum example.
 */
#include "device.h"
#include "ti_sdk_dl_config.h"
#include <dl_aes.h>
#include <dl_crcp.h>
#include <stdint.h>
#include <string.h>
#define AES256 1
#define CBC 0
#define CTR 0
#define ECB 1
#include "aes.c"
#include "../m33_timer.h"

static const uint8_t key[32] = {0x60,0x3d,0xeb,0x10,0x15,0xca,0x71,0xbe,0x2b,0x73,0xae,0xf0,0x85,0x7d,0x77,0x81,
    0x1f,0x35,0x2c,0x07,0x3b,0x61,0x08,0xd7,0x2d,0x98,0x10,0xa3,0x09,0x14,0xdf,0xf4};
static const uint8_t golden[16] = {0xf3,0xee,0xd1,0xbd,0xb5,0xd2,0xa0,0x3c,0x06,0x4b,0x5a,0x7e,0x3d,0xb1,0x81,0xf8};
static const uint8_t pt0[16] = {0x6b,0xc1,0xbe,0xe2,0x2e,0x40,0x9f,0x96,0xe9,0x3d,0x7e,0x11,0x73,0x93,0x17,0x2a};
static uint32_t pl[256] __attribute__((aligned(4))), hw[256] __attribute__((aligned(4))), sw[256] __attribute__((aligned(4)));
static uint32_t tab[256];

volatile struct {
    uint32_t magic, cpu_hz, bad;
    uint32_t hw16_keyin, hw16_keyout, sw16_keyin, sw16_keyout;
    uint32_t hw1k_keyin, hw1k_keyout, sw1k_keyin, sw1k_keyout;
} ar2;
volatile struct { uint32_t magic, cpu_hz, bad, hw_cycles, sw_cycles, hw_crc, sw_crc; } cr;

static void hw_setup(void) { DL_AES_setMode(AES, DL_AES_MODE_ECB); DL_AES_setDirection(AES, DL_AES_DIR_ENCRYPT); }
static int hw_setkey(void) { return DL_AES_setKey(AES, key, DL_AES_KEY_SIZE_256_BIT) != DL_AES_STATUS_SUCCESS; }
static int hw_blocks(const uint32_t *in, uint32_t *out, uint32_t nb)
{
    int bad = 0;
    for (uint32_t i = 0; i < nb; i++) {
        while (!DL_AES_isInputReady(AES)) { }
        if (DL_AES_loadInputData(AES, (uint8_t *)(in + 4 * i)) != DL_AES_STATUS_SUCCESS) bad = 1;
        while (!DL_AES_isOutputReady(AES)) { }
        if (DL_AES_readOutputData(AES, (uint8_t *)(out + 4 * i)) != DL_AES_STATUS_SUCCESS) bad = 1;
    }
    return bad;
}
static uint32_t cyc(void) { return DWT->CYCCNT; }
static uint32_t sw_crc(const uint8_t *p, uint32_t n)
{
    uint32_t c = 0xFFFFFFFFu;
    while (n--) c = (c << 8) ^ tab[((c >> 24) ^ *p++) & 0xFFu];
    return c;
}

int main(void)
{
    Device_Init();
    DL_CRCP_enablePower(CRC);
    SYSCFG_DL_init();
    bench_timer_start();
    ar2.cpu_hz = CPU_HZ; cr.cpu_hz = CPU_HZ;
    for (int i = 0; i < 256; i++) pl[i] = 0x01010101u * (uint32_t)(i & 0xFF) ^ 0x9E3779B9u * (uint32_t)i;
    memcpy(pl, pt0, 16);
    uint32_t bad = 0;
    hw_setup(); bad |= (uint32_t)hw_setkey();
    bad |= (uint32_t)hw_blocks(pl, hw, 64) << 4;
    if (memcmp(hw, golden, 16)) bad |= 2;
    struct AES_ctx c; AES_init_ctx(&c, key);
    memcpy(sw, pl, 1024); for (int i = 0; i < 64; i++) AES_ECB_encrypt(&c, (uint8_t *)sw + 16 * i);
    if (memcmp(sw, golden, 16)) bad |= 4;
    if (memcmp(sw, hw, 1024)) bad |= 8;
    ar2.bad = bad;
    uint32_t b_hw16i = ~0u, b_hw16o = ~0u, b_sw16i = ~0u, b_sw16o = ~0u, b_hw1i = ~0u, b_hw1o = ~0u, b_sw1i = ~0u, b_sw1o = ~0u, t0, d;
    for (int r = 0; r < 5; r++) {
        t0 = cyc(); hw_setup(); hw_setkey(); hw_blocks(pl, hw, 1); d = cyc() - t0; if (d < b_hw16i) b_hw16i = d;
        t0 = cyc(); hw_blocks(pl, hw, 1); d = cyc() - t0; if (d < b_hw16o) b_hw16o = d;
        t0 = cyc(); hw_setup(); hw_setkey(); hw_blocks(pl, hw, 64); d = cyc() - t0; if (d < b_hw1i) b_hw1i = d;
        t0 = cyc(); hw_blocks(pl, hw, 64); d = cyc() - t0; if (d < b_hw1o) b_hw1o = d;
        memcpy(sw, pl, 1024);
        t0 = cyc(); AES_init_ctx(&c, key); AES_ECB_encrypt(&c, (uint8_t *)sw); d = cyc() - t0; if (d < b_sw16i) b_sw16i = d;
        t0 = cyc(); AES_ECB_encrypt(&c, (uint8_t *)sw + 16); d = cyc() - t0; if (d < b_sw16o) b_sw16o = d;
        t0 = cyc(); AES_init_ctx(&c, key); for (int i = 0; i < 64; i++) AES_ECB_encrypt(&c, (uint8_t *)sw + 16 * i); d = cyc() - t0; if (d < b_sw1i) b_sw1i = d;
        t0 = cyc(); for (int i = 0; i < 64; i++) AES_ECB_encrypt(&c, (uint8_t *)sw + 16 * i); d = cyc() - t0; if (d < b_sw1o) b_sw1o = d;
    }
    ar2.hw16_keyin = b_hw16i; ar2.hw16_keyout = b_hw16o; ar2.sw16_keyin = b_sw16i; ar2.sw16_keyout = b_sw16o;
    ar2.hw1k_keyin = b_hw1i; ar2.hw1k_keyout = b_hw1o; ar2.sw1k_keyin = b_sw1i; ar2.sw1k_keyout = b_sw1o;
    ar2.magic = 0xAE5B0001u;

    /* CRC-32/MPEG-2 (polynomial 0x04C11DB7, seed 0xFFFFFFFF, no reflection, no final XOR), as TI's crcp_checksum example sets it */
    for (uint32_t i = 0; i < 256; i++) { uint32_t cc = i << 24; for (int k = 0; k < 8; k++) cc = (cc & 0x80000000u) ? (cc << 1) ^ 0x04C11DB7u : (cc << 1); tab[i] = cc; }
    uint32_t cbad = (sw_crc((const uint8_t *)"123456789", 9) != 0x0376E6E7u) ? 1u : 0u;
    DL_CRCP_init(CRC, DL_CRCP_POLYNOMIAL_SIZE_32, DL_CRCP_BIT_NOT_REVERSED, DL_CRCP_INPUT_ENDIANESS_LITTLE_ENDIAN, DL_CRCP_OUTPUT_BYTESWAP_DISABLED);
    DL_CRCP_setPolynomial(CRC, DL_CRCP_CRCPOLY_POLYNOMIAL_32_MPEG2);
    for (int i = 0; i < 256; i++) pl[i] = 0x9E3779B9u * (uint32_t)(i + 1);
    uint32_t bh = ~0u, bs = ~0u, h = 0, s = 0;
    for (int r = 0; r < 5; r++) {
        t0 = cyc(); h = DL_CRCP_calculateBlock32(CRC, 0xFFFFFFFFu, pl, 256); d = cyc() - t0; if (d < bh) bh = d;
        t0 = cyc(); s = sw_crc((const uint8_t *)pl, 1024); d = cyc() - t0; if (d < bs) bs = d;
    }
    if (h != s) cbad |= 2u;
    cr.hw_cycles = bh; cr.sw_cycles = bs; cr.hw_crc = h; cr.sw_crc = s; cr.bad = cbad;
    cr.magic = 0xC4C00001u;
    while (1) { __WFI(); }
}
