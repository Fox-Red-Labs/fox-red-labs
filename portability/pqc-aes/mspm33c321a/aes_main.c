/*
 * AES-256 ECB encrypt on the LP-MSPM33C321A: the AESADV hardware through DriverLib against tiny-AES-c in software
 * (third-party-bench/vendor/tiny-AES-c, unmodified, AES256). 16 bytes and 1,024 bytes, key setup inside ("keyin") and
 * outside ("keyout") the timing. Checked against NIST SP 800-38A F.1.5 (first block) and hardware against software on the
 * whole 1 kB. DWT cycle counter, best of 5. TI's example aesadv_ecb_256_encrypt supplies the SysConfig file.
 * Results stay in RAM (struct ar2).
 */
#include "ti_msp_dl_config.h"
#include <stdint.h>
#include <string.h>
#include "aes.c"
#include "m33_timer.h"

static const uint8_t key[32] = {0x60,0x3d,0xeb,0x10,0x15,0xca,0x71,0xbe,0x2b,0x73,0xae,0xf0,0x85,0x7d,0x77,0x81,
    0x1f,0x35,0x2c,0x07,0x3b,0x61,0x08,0xd7,0x2d,0x98,0x10,0xa3,0x09,0x14,0xdf,0xf4};
static const uint8_t golden[16] = {0xf3,0xee,0xd1,0xbd,0xb5,0xd2,0xa0,0x3c,0x06,0x4b,0x5a,0x7e,0x3d,0xb1,0x81,0xf8};
static const uint8_t pt0[16] = {0x6b,0xc1,0xbe,0xe2,0x2e,0x40,0x9f,0x96,0xe9,0x3d,0x7e,0x11,0x73,0x93,0x17,0x2a};
static uint32_t k32[8];
static uint32_t pl[256] __attribute__((aligned(4))), hw[256] __attribute__((aligned(4))), sw[256] __attribute__((aligned(4)));

volatile struct {
    uint32_t magic, cpu_hz, bad;
    uint32_t hw16_keyin, hw16_keyout, sw16_keyin, sw16_keyout;
    uint32_t hw1k_keyin, hw1k_keyout, sw1k_keyin, sw1k_keyout;
} ar2;

static int hw_setkey(void) { memcpy(k32, key, 32); DL_AESADV_setKeyAligned(AESADV_INST, k32, DL_AESADV_KEY_SIZE_256_BIT); return 0; }
static int hw_blocks(const uint32_t *in, uint32_t *out, uint32_t nb)
{
    int bad = 0;
    for (uint32_t i = 0; i < nb; i++) {
        while (!DL_AESADV_isInputReady(AESADV_INST)) { }
        DL_AESADV_loadInputDataAligned(AESADV_INST, in + 4 * i);
        while (!DL_AESADV_isOutputReady(AESADV_INST)) { }
        DL_AESADV_readOutputDataAligned(AESADV_INST, out + 4 * i);
    }
    return bad;
}
static void hw_ctx(uint32_t len) { gAESADV_config.lowerCryptoLength = len; SYSCFG_DL_AESADV_init(); }
static uint32_t cyc(void) { return DWT->CYCCNT; }

int main(void)
{
    SYSCFG_DL_init();
    bench_timer_start();
    ar2.cpu_hz = CPU_HZ;
    for (int i = 0; i < 256; i++) pl[i] = 0x01010101u * (uint32_t)(i & 0xFF) ^ 0x9E3779B9u * (uint32_t)i;
    memcpy(pl, pt0, 16);
    uint32_t bad = 0;
    /* hardware correctness */
    bad |= hw_setkey(); hw_ctx(1024);
    bad |= hw_blocks(pl, hw, 64);
    if (memcmp(hw, golden, 16)) bad |= 2;
    /* software correctness */
    struct AES_ctx c; AES_init_ctx(&c, key);
    memcpy(sw, pl, 1024); for (int i = 0; i < 64; i++) AES_ECB_encrypt(&c, (uint8_t *)sw + 16 * i);
    if (memcmp(sw, golden, 16)) bad |= 4;
    if (memcmp(sw, hw, 1024)) bad |= 8;
    ar2.bad = bad;
    uint32_t b_hw16i = ~0u, b_hw16o = ~0u, b_sw16i = ~0u, b_sw16o = ~0u, b_hw1i = ~0u, b_hw1o = ~0u, b_sw1i = ~0u, b_sw1o = ~0u, t0, d;
    for (int r = 0; r < 5; r++) {
        t0 = cyc(); hw_setkey(); hw_ctx(16); hw_blocks(pl, hw, 1); d = cyc() - t0; if (d < b_hw16i) b_hw16i = d;
        t0 = cyc(); hw_ctx(16); hw_blocks(pl, hw, 1); d = cyc() - t0; if (d < b_hw16o) b_hw16o = d;
        t0 = cyc(); hw_setkey(); hw_ctx(1024); hw_blocks(pl, hw, 64); d = cyc() - t0; if (d < b_hw1i) b_hw1i = d;
        t0 = cyc(); hw_ctx(1024); hw_blocks(pl, hw, 64); d = cyc() - t0; if (d < b_hw1o) b_hw1o = d;
        memcpy(sw, pl, 1024);
        t0 = cyc(); AES_init_ctx(&c, key); AES_ECB_encrypt(&c, (uint8_t *)sw); d = cyc() - t0; if (d < b_sw16i) b_sw16i = d;
        t0 = cyc(); AES_ECB_encrypt(&c, (uint8_t *)sw + 16); d = cyc() - t0; if (d < b_sw16o) b_sw16o = d;
        t0 = cyc(); AES_init_ctx(&c, key); for (int i = 0; i < 64; i++) AES_ECB_encrypt(&c, (uint8_t *)sw + 16 * i); d = cyc() - t0; if (d < b_sw1i) b_sw1i = d;
        t0 = cyc(); for (int i = 0; i < 64; i++) AES_ECB_encrypt(&c, (uint8_t *)sw + 16 * i); d = cyc() - t0; if (d < b_sw1o) b_sw1o = d;
    }
    ar2.hw16_keyin = b_hw16i; ar2.hw16_keyout = b_hw16o; ar2.sw16_keyin = b_sw16i; ar2.sw16_keyout = b_sw16o;
    ar2.hw1k_keyin = b_hw1i; ar2.hw1k_keyout = b_hw1o; ar2.sw1k_keyin = b_sw1i; ar2.sw1k_keyout = b_sw1o;
    ar2.magic = 0xAE5B0001u;
    while (1) { __WFI(); }
}
