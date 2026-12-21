/* Ascon on a board: every known-answer case, then cycles per call. SPDX-License-Identifier: BSD-3-Clause
 *
 * Known answers: the inputs of the official files are counting bytes, so the chip makes them itself and folds every output byte
 * into one FNV-1a value per file; host/expected.py gets the same values from the files. Each AEAD case is also decrypted and
 * compared, then refused with one bit of its tag flipped.
 * Cycles: best of 5 calls; the cost of two back-to-back counter reads is printed and not subtracted.
 * The board interface is the sensor-fusion benchmark's (fb_port.h), so any board file written for one runs the other. */
#include <limits.h>
#include <stdint.h>
#include "fb_port.h"
#include "crypto_aead.h"
#include "crypto_hash.h"

#ifndef AS_MAX
#define AS_MAX 1024u /* longest message in bytes; a small-RAM board sets less and skips the longer hash cases */
#endif
typedef unsigned char byte; /* 16 bits wide on the C28x: every value kept in one is below 256 */

static byte msg[AS_MAX], out[AS_MAX + 16u], back[AS_MAX];
static const byte key[16] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
static byte nonce[16], ad[32];

static void str(const char *s) { while (*s) fb_port_putchar(*s++); }
static void dec(uint32_t v) {
    char b[10]; int n = 0;
    do { b[n++] = (char) ('0' + (int) (v % 10u)); v /= 10u; } while (v);
    while (n) fb_port_putchar(b[--n]);
}
static void hex(uint32_t v) { int i; for (i = 28; i >= 0; i -= 4) fb_port_putchar("0123456789abcdef"[(v >> i) & 15u]); }
static void kv(const char *k, uint32_t v) { str(k); dec(v); }
static uint32_t fnv(uint32_t h, const byte *p, unsigned n) { while (n--) h = (h ^ (uint32_t) *p++) * 16777619u; return h; }

int fb_main(void) {
    unsigned long long n, m;
    uint32_t h = 2166136261u, cases = 0, opened = 0, refused = 0, t, pair, best[3];
    unsigned i, a, k, len;
    byte md[32];
    static const unsigned sizes[] = {16u, 64u, 256u, 1024u};

    kv("\r\nascon v1 clock_hz=", fb_port_clock_hz()); kv(" max=", AS_MAX); kv(" char_bits=", CHAR_BIT); str("\r\n");
    for (i = 0; i < 16u; i++) nonce[i] = (byte) (16u + i);
    for (i = 0; i < 32u; i++) { msg[i] = (byte) (32u + i); ad[i] = (byte) (48u + i); }
    for (len = 0; len <= 32u; len++) {
        for (a = 0; a <= 32u; a++) {
            crypto_aead_encrypt(out, &n, msg, len, ad, a, 0, nonce, key);
            h = fnv(h, out, (unsigned) n); cases++;
            for (i = 0; i < len; i++) back[i] = 0;
            k = crypto_aead_decrypt(back, &m, 0, out, n, ad, a, nonce, key) == 0 && m == len;
            for (i = 0; i < len; i++) k &= back[i] == msg[i];
            opened += k;
            out[len] ^= 1u;
            refused += crypto_aead_decrypt(back, &m, 0, out, n, ad, a, nonce, key) != 0;
        }
    }
    kv("ascon aead cases=", cases); str(" fnv="); hex(h); kv(" opened=", opened); kv(" refused=", refused); str("\r\n");
    for (i = 0; i < AS_MAX; i++) msg[i] = (byte) (i & 255u);
    h = 2166136261u; cases = 0;
    for (len = 0; len <= AS_MAX; len++) { crypto_hash(md, msg, len); h = fnv(h, md, 32); cases++; }
    kv("ascon hash cases=", cases); str(" fnv="); hex(h); str("\r\n");

    t = fb_port_cycles(); pair = fb_port_cycles() - t;
    for (k = 0; k < 4u && sizes[k] <= AS_MAX; k++) {
        len = sizes[k]; best[0] = best[1] = best[2] = 0xFFFFFFFFu;
        for (i = 0; i < 5u; i++) {
            t = fb_port_cycles(); crypto_aead_encrypt(out, &n, msg, len, ad, 0, 0, nonce, key); t = fb_port_cycles() - t; if (t < best[0]) best[0] = t;
            t = fb_port_cycles(); a = (unsigned) crypto_aead_decrypt(back, &m, 0, out, n, ad, 0, nonce, key); t = fb_port_cycles() - t; if (t < best[1]) best[1] = t;
            if (a) str("ascon ERROR decrypt\r\n");
            t = fb_port_cycles(); crypto_hash(md, msg, len); t = fb_port_cycles() - t; if (t < best[2]) best[2] = t;
        }
        kv("ascon bytes=", len); kv(" encrypt=", best[0]); kv(" decrypt=", best[1]); kv(" hash=", best[2]); kv(" timer_pair=", pair); str("\r\n");
    }
    str("fb done\r\n");
    return 0;
}
