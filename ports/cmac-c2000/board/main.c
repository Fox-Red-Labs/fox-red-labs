/* Software AES-128 and AES-CMAC (RFC 4493) on the LAUNCHXL-F2800137's C28x, where char is 16 bits wide.
 * One byte of AES data is held in one 16-bit word (value 0 to 255) and masked after every operation.
 * Runs from RAM. Prints one result block on SCI-A (GPIO28 RX, GPIO29 TX: the probe's serial port, 115200 8N1) every 2 s.
 * It only READS flash and writes nothing to flash or to the security (DCSM) area. The key is the public RFC 4493 test key.
 */
#include <stdint.h>
#include "driverlib.h"
#include "device.h"

#define FLASH_BASE_ADDR 0x80000UL
#define FLASH_CMAC_WORDS 4096u           /* 8192 bytes, packed low byte first */
#define B(x) ((uint16_t)((x) & 0xFFu))

static uint16_t sbox[256], rk[176];
static const uint16_t KEY[16] = {0x2b,0x7e,0x15,0x16,0x28,0xae,0xd2,0xa6,0xab,0xf7,0x15,0x88,0x09,0xcf,0x4f,0x3c};

static uint16_t xt(uint16_t a) { return B((a << 1) ^ ((a & 0x80u) ? 0x1Bu : 0u)); }

static void make_sbox(void)
{   /* standard generation: p walks the multiplicative group, q is its inverse */
    uint16_t p = 1, q = 1;
    do {
        p = B(p ^ xt(p));
        q = B(q ^ (q << 1)); q = B(q ^ (q << 2)); q = B(q ^ (q << 4)); if (q & 0x80u) q = B(q ^ 0x09u);
        uint16_t x = B(q ^ ((q << 1) | (q >> 7)) ^ ((q << 2) | (q >> 6)) ^ ((q << 3) | (q >> 5)) ^ ((q << 4) | (q >> 4)));
        sbox[p] = B(x ^ 0x63u);
    } while (p != 1);
    sbox[0] = 0x63;
}

static void expand_key(const uint16_t *k)
{
    uint16_t i, rcon = 1;
    for (i = 0; i < 16; i++) rk[i] = k[i];
    for (i = 16; i < 176; i += 4) {
        uint16_t t0 = rk[i-4], t1 = rk[i-3], t2 = rk[i-2], t3 = rk[i-1];
        if ((i & 15u) == 0) { uint16_t t = t0; t0 = B(sbox[t1] ^ rcon); t1 = sbox[t2]; t2 = sbox[t3]; t3 = sbox[t]; rcon = xt(rcon); }
        rk[i] = B(rk[i-16] ^ t0); rk[i+1] = B(rk[i-15] ^ t1); rk[i+2] = B(rk[i-14] ^ t2); rk[i+3] = B(rk[i-13] ^ t3);
    }
}

static void enc(uint16_t *s)   /* in place, 16 bytes */
{
    uint16_t r, i, t[16];
    for (i = 0; i < 16; i++) s[i] = B(s[i] ^ rk[i]);
    for (r = 1; r <= 10; r++) {
        for (i = 0; i < 16; i++) t[i] = sbox[s[i]];
        /* shift rows */
        s[0]=t[0]; s[1]=t[5]; s[2]=t[10]; s[3]=t[15]; s[4]=t[4]; s[5]=t[9]; s[6]=t[14]; s[7]=t[3];
        s[8]=t[8]; s[9]=t[13]; s[10]=t[2]; s[11]=t[7]; s[12]=t[12]; s[13]=t[1]; s[14]=t[6]; s[15]=t[11];
        if (r != 10) for (i = 0; i < 16; i += 4) {
            uint16_t a0 = s[i], a1 = s[i+1], a2 = s[i+2], a3 = s[i+3], x = B(a0 ^ a1 ^ a2 ^ a3);
            s[i]   = B(a0 ^ x ^ xt(B(a0 ^ a1)));
            s[i+1] = B(a1 ^ x ^ xt(B(a1 ^ a2)));
            s[i+2] = B(a2 ^ x ^ xt(B(a2 ^ a3)));
            s[i+3] = B(a3 ^ x ^ xt(B(a3 ^ a0)));
        }
        for (i = 0; i < 16; i++) s[i] = B(s[i] ^ rk[16 * r + i]);
    }
}

/* AES-CMAC, streaming. The last block is held back until final(). */
typedef struct { uint16_t k1[16], k2[16], x[16], buf[16], n; uint16_t any; } cm_t;

static void dbl(const uint16_t *in, uint16_t *out)
{
    uint16_t i, carry = (in[0] & 0x80u) ? 1u : 0u;
    for (i = 0; i < 16; i++) out[i] = B((in[i] << 1) | ((i < 15) ? (in[i+1] >> 7) : 0u));
    if (carry) out[15] = B(out[15] ^ 0x87u);
}
static void cm_init(cm_t *c)
{
    uint16_t z[16], i;
    for (i = 0; i < 16; i++) { z[i] = 0; c->x[i] = 0; }
    enc(z); dbl(z, c->k1); dbl(c->k1, c->k2); c->n = 0; c->any = 0;
}
static void cm_block(cm_t *c, const uint16_t *b) { uint16_t i; for (i = 0; i < 16; i++) c->x[i] = B(c->x[i] ^ b[i]); enc(c->x); }
static void cm_update(cm_t *c, const uint16_t *d, uint16_t len)
{
    uint16_t i;
    for (i = 0; i < len; i++) {
        if (c->n == 16) { cm_block(c, c->buf); c->n = 0; }
        c->buf[c->n++] = B(d[i]); c->any = 1;
    }
}
static void cm_final(cm_t *c, uint16_t *mac)
{
    uint16_t i;
    if (c->any && c->n == 16) { for (i = 0; i < 16; i++) c->buf[i] = B(c->buf[i] ^ c->k1[i]); }
    else { c->buf[c->n] = 0x80; for (i = c->n + 1; i < 16; i++) c->buf[i] = 0; for (i = 0; i < 16; i++) c->buf[i] = B(c->buf[i] ^ c->k2[i]); }
    cm_block(c, c->buf);
    for (i = 0; i < 16; i++) mac[i] = c->x[i];
}

static void putc_(uint16_t ch) { while (SCI_getTxFIFOStatus(SCIA_BASE) >= SCI_FIFO_TX15) {} SCI_writeCharNonBlocking(SCIA_BASE, ch); }
static void puts_(const char *s) { while (*s) putc_((uint16_t)*s++); }
static void hex16(const uint16_t *m) { static const char H[] = "0123456789abcdef"; uint16_t i; for (i = 0; i < 16; i++) { putc_(H[m[i] >> 4]); putc_(H[m[i] & 15u]); } }
static void dec32(uint32_t v) { char t[12]; int n = 0; if (!v) t[n++] = '0'; while (v) { t[n++] = (char)('0' + (uint16_t)(v % 10UL)); v /= 10UL; } while (n) putc_((uint16_t)t[--n]); }

static uint16_t msg[64];
static const uint16_t RFC_MSG[64] = {
0x6b,0xc1,0xbe,0xe2,0x2e,0x40,0x9f,0x96,0xe9,0x3d,0x7e,0x11,0x73,0x93,0x17,0x2a,
0xae,0x2d,0x8a,0x57,0x1e,0x03,0xac,0x9c,0x9e,0xb7,0x6f,0xac,0x45,0xaf,0x8e,0x51,
0x30,0xc8,0x1c,0x46,0xa3,0x5c,0xe4,0x11,0xe5,0xfb,0xc1,0x19,0x1a,0x0a,0x52,0xef,
0xf6,0x9f,0x24,0x45,0xdf,0x4f,0x9b,0x17,0xad,0x2b,0x41,0x7b,0xe6,0x6c,0x37,0x10};
static const uint16_t RFC_MAC[4][16] = {
{0xbb,0x1d,0x69,0x29,0xe9,0x59,0x37,0x28,0x7f,0xa3,0x7d,0x12,0x9b,0x75,0x67,0x46},
{0x07,0x0a,0x16,0xb4,0x6b,0x4d,0x41,0x44,0xf7,0x9b,0xdd,0x9d,0xd0,0x4a,0x28,0x7c},
{0xdf,0xa6,0x67,0x47,0xde,0x9a,0xe6,0x30,0x30,0xca,0x32,0x61,0x14,0x97,0xc8,0x27},
{0x51,0xf0,0xbe,0xbf,0x7e,0x3b,0x9d,0x92,0xfc,0x49,0x74,0x17,0x79,0x36,0x3c,0xfe}};
static const uint16_t RFC_LEN[4] = {0, 16, 40, 64};

static uint32_t t_now(void) { return HWREG(CPUTIMER2_BASE + CPUTIMER_O_TIM); }

static void flash_cmac(uint16_t flip, uint16_t *mac, uint32_t *ticks)
{   /* CMAC over FLASH_CMAC_WORDS words of main flash; flip = 1 flips one bit of the first word as it is read (a tamper test) */
    cm_t c; uint16_t w, i, j; const volatile uint16_t *p = (const volatile uint16_t *)FLASH_BASE_ADDR; uint16_t chunk[32];
    uint32_t t0 = t_now();
    cm_init(&c);
    for (w = 0; w < FLASH_CMAC_WORDS; w += 16) {
        for (i = 0, j = 0; i < 16; i++) { uint16_t v = p[w + i]; if (flip && w == 0 && i == 0) v ^= 1u; chunk[j++] = v & 0xFFu; chunk[j++] = v >> 8; }
        cm_update(&c, chunk, 32);
    }
    cm_final(&c, mac);
    *ticks = t0 - t_now();
}

void main(void)
{
    uint16_t pass = 0;
    Device_init(); Device_initGPIO();
    GPIO_setPinConfig(GPIO_28_SCIA_RX); GPIO_setPinConfig(GPIO_29_SCIA_TX);
    GPIO_setDirectionMode(28, GPIO_DIR_MODE_IN); GPIO_setDirectionMode(29, GPIO_DIR_MODE_OUT);
    SCI_performSoftwareReset(SCIA_BASE);
    SCI_setConfig(SCIA_BASE, DEVICE_LSPCLK_FREQ, 115200, (SCI_CONFIG_WLEN_8 | SCI_CONFIG_STOP_ONE | SCI_CONFIG_PAR_NONE));
    SCI_enableFIFO(SCIA_BASE); SCI_resetRxFIFO(SCIA_BASE); SCI_resetTxFIFO(SCIA_BASE); SCI_enableModule(SCIA_BASE); SCI_resetChannels(SCIA_BASE);
    CPUTimer_setPeriod(CPUTIMER2_BASE, 0xFFFFFFFFUL); CPUTimer_startTimer(CPUTIMER2_BASE);
    make_sbox(); expand_key(KEY);
    for (;;) {
        uint16_t v, ok = 0, mac[16], mac2[16], i, diff = 0; uint32_t tk, tk2, tv[4];
        for (v = 0; v < 4; v++) {
            cm_t c; uint32_t t0 = t_now();
            cm_init(&c); cm_update(&c, RFC_MSG, RFC_LEN[v]); cm_final(&c, mac);
            tv[v] = t0 - t_now();
            for (i = 0, diff = 0; i < 16; i++) diff |= (mac[i] ^ RFC_MAC[v][i]);
            if (!diff) ok++;
        }
        flash_cmac(0, mac, &tk); flash_cmac(0, mac2, &tk2);
        for (i = 0, diff = 0; i < 16; i++) diff |= (mac[i] ^ mac2[i]);
        puts_("BEGIN pass="); dec32(++pass);
        puts_("\r\nrfc_ok="); dec32(ok); puts_("\r\nrfc_ticks="); dec32(tv[0]); putc_(','); dec32(tv[1]); putc_(','); dec32(tv[2]); putc_(','); dec32(tv[3]);
        puts_("\r\nflash_words="); dec32(FLASH_CMAC_WORDS);
        puts_("\r\nflash_cmac="); hex16(mac);
        puts_("\r\nflash_ticks="); dec32(tk); putc_(','); dec32(tk2);
        puts_("\r\nrepeat_same="); dec32(diff == 0);
        flash_cmac(1, mac2, &tk2);
        puts_("\r\ntamper_cmac="); hex16(mac2);
        puts_("\r\nEND\r\n");
        DEVICE_DELAY_US(2000000UL);
    }
}
