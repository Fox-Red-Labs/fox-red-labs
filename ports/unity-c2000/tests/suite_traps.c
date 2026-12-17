/* Suite 2: the 16-bit char traps. One small Unity test per trap that code written for 8-bit-byte machines hits on the C28x.
 *
 * Each trap has a "naive" test and a "portable" test. Both PASS on the chip and on the Mac:
 *   test_PASS_<trap>_naive     runs the code an 8-bit-byte programmer would write and asserts what really happens on the
 *                              target: BY_CHAR(chip value, host value) picks the expectation by CHAR_BIT (16 on the C28x, 8 on the Mac)
 *   test_PASS_<trap>_portable  runs the fix and asserts the octet-correct result, the same on both
 * A naive test that passes on the chip with the chip value shows the trap is real; the same test on the Mac with the host
 * value shows the test itself is right. Values that depend on a 16-bit int are computed at run time through volatile so
 * the compiler cannot fold them.
 * "octet" is the 8-bit quantity held in one unsigned char (16 bits wide on the C28x, so it can hold more than 8 bits).
 */
#include <limits.h>
#include <float.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "unity.h"

#define BY_CHAR(chip, host) (CHAR_BIT == 16 ? (chip) : (host))
#define OCTETS(x)           (sizeof(x) * CHAR_BIT / 8)     /* octets in the object: the portable "sizeof" */
typedef unsigned char octet;

void setUp(void) {}
void tearDown(void) {}

/* ---------- 1. sizeof is a count of chars, not octets ---------- */
void test_PASS_sizeof_naive(void)
{
    TEST_ASSERT_EQUAL_UINT(BY_CHAR(1, 2), sizeof(uint16_t));
    TEST_ASSERT_EQUAL_UINT(BY_CHAR(2, 4), sizeof(uint32_t));
    TEST_ASSERT_EQUAL_UINT(BY_CHAR(4, 8), sizeof(uint64_t));
    TEST_ASSERT_EQUAL_UINT(BY_CHAR(2, 8), sizeof(void *));
    TEST_ASSERT_EQUAL_UINT(1, sizeof(char));
}
void test_PASS_sizeof_portable(void)
{
    TEST_ASSERT_EQUAL_UINT(2, OCTETS(uint16_t));
    TEST_ASSERT_EQUAL_UINT(4, OCTETS(uint32_t));
    TEST_ASSERT_EQUAL_UINT(8, OCTETS(uint64_t));
}
void test_PASS_sizeof_array_count_works(void)
{
    uint32_t a[5];                                         /* element counts do not depend on the char size */
    TEST_ASSERT_EQUAL_UINT(5, sizeof a / sizeof a[0]);
}
void test_PASS_literal_octets_naive(void)
{
    TEST_ASSERT_EQUAL_UINT(6, sizeof("hello"));            /* the char count is the same ... */
    TEST_ASSERT_EQUAL_UINT(BY_CHAR(12, 6), OCTETS("hello"));   /* ... and each char takes a 16-bit word on the chip */
}

/* ---------- 2. memcpy and memmove count chars ---------- */
void test_PASS_memcpy_value_naive(void)
{
    volatile uint32_t v = 0x11223344UL;
    uint32_t src = v;
    octet buf[4] = {0xEE, 0xEE, 0xEE, 0xEE};
    memcpy(buf, &src, sizeof src);                         /* "copy a uint32 into a 4-octet buffer" */
    TEST_ASSERT_EQUAL_HEX16(BY_CHAR(0x3344, 0x44), buf[0]);
    TEST_ASSERT_EQUAL_HEX16(BY_CHAR(0x1122, 0x33), buf[1]);
    TEST_ASSERT_EQUAL_HEX16(BY_CHAR(0xEE, 0x22), buf[2]);
    TEST_ASSERT_EQUAL_HEX16(BY_CHAR(0xEE, 0x11), buf[3]);
}
void test_PASS_memcpy_value_portable(void)
{
    volatile uint32_t v = 0x11223344UL;
    uint32_t src = v;
    octet buf[4];
    unsigned i;
    for (i = 0; i < 4; i++) buf[i] = (octet)((src >> (8 * i)) & 0xFFU);   /* little-endian wire order */
    TEST_ASSERT_EQUAL_HEX16(0x44, buf[0]);
    TEST_ASSERT_EQUAL_HEX16(0x33, buf[1]);
    TEST_ASSERT_EQUAL_HEX16(0x22, buf[2]);
    TEST_ASSERT_EQUAL_HEX16(0x11, buf[3]);
}
void test_PASS_memcpy_count_naive(void)
{
    struct { uint32_t a[2]; uint32_t guard[2]; } s = {{0, 0}, {0xAAAAAAAAUL, 0xBBBBBBBBUL}};
    static const uint32_t src[4] = {1, 2, 3, 4};
    volatile size_t n = 4;                                 /* "copy 4 bytes" meaning one uint32 */
    memcpy(&s, src, n);
    TEST_ASSERT_EQUAL_UINT32(BY_CHAR(2, 0), s.a[1]);       /* chip: a[1] was overwritten; Mac: only a[0] changed, a[1] stays 0 */
    TEST_ASSERT_EQUAL_UINT32(1, s.a[0]);
}
void test_PASS_memcpy_count_portable(void)
{
    struct { uint32_t a[2]; uint32_t guard[2]; } s = {{0, 0}, {0xAAAAAAAAUL, 0xBBBBBBBBUL}};
    static const uint32_t src[4] = {1, 2, 3, 4};
    memcpy(&s, src, sizeof(uint32_t));                     /* the count is sizeof of the type, never a literal 4 */
    TEST_ASSERT_EQUAL_UINT32(1, s.a[0]);
    TEST_ASSERT_EQUAL_UINT32(0, s.a[1]);
}
void test_PASS_memcpy_overrun_naive(void)
{
    struct { uint16_t a[2]; uint16_t guard[2]; } s = {{0, 0}, {0xAAAA, 0xBBBB}};
    static const uint16_t src[4] = {1, 2, 3, 4};
    volatile size_t n = 4;                                 /* "2 uint16 are 4 bytes" */
    memcpy(&s, src, n);
    TEST_ASSERT_EQUAL_HEX16(BY_CHAR(3, 0xAAAA), s.guard[0]);   /* chip: the guard words were overwritten */
    TEST_ASSERT_EQUAL_HEX16(BY_CHAR(4, 0xBBBB), s.guard[1]);
}
void test_PASS_memmove_octet_array_works(void)
{
    octet b[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    static const octet want[8] = {1, 2, 1, 2, 3, 4, 7, 8};
    memmove(b + 2, b, 4);                                  /* an octet array holds one octet per char: counts agree */
    TEST_ASSERT_EQUAL_UINT8_ARRAY(want, b, 8);
}

/* ---------- 3. uint8_t is missing, and an octet type is 16 bits wide ---------- */
void test_PASS_uint8_max_naive(void)
{
#ifdef UINT8_MAX
    TEST_ASSERT_EQUAL_INT(BY_CHAR(0, 1), 1);               /* reached only where <stdint.h> has uint8_t */
#else
    TEST_ASSERT_EQUAL_INT(BY_CHAR(0, 1), 0);
#endif
    TEST_ASSERT_EQUAL_UINT(BY_CHAR(65535, 255), UCHAR_MAX);
}
void test_PASS_octet_wraps_naive(void)
{
    volatile octet o = 255;
    o++;
    TEST_ASSERT_EQUAL_UINT(BY_CHAR(256, 0), o);
}
void test_PASS_octet_wraps_portable(void)
{
    volatile octet o = 255;
    o = (octet)((o + 1) & 0xFFU);
    TEST_ASSERT_EQUAL_UINT(0, o);
}

/* ---------- 4. a cast to an 8-bit type does not cut to 8 bits ---------- */
void test_PASS_cast_uint8_naive(void)
{
    volatile unsigned int w = 0x1234;
    TEST_ASSERT_EQUAL_HEX16(BY_CHAR(0x1234, 0x34), (octet)w);
    volatile unsigned long l = 0x12345678UL;
    TEST_ASSERT_EQUAL_HEX32(BY_CHAR(0x5678UL, 0x78UL), (octet)l);
}
void test_PASS_cast_uint8_portable(void)
{
    volatile unsigned int w = 0x1234;
    volatile unsigned long l = 0x12345678UL;
    TEST_ASSERT_EQUAL_HEX16(0x34, (octet)(w & 0xFFU));
    TEST_ASSERT_EQUAL_HEX32(0x78UL, (octet)(l & 0xFFUL));
}
void test_PASS_cast_int8_naive(void)
{
    volatile int w = 200;
    TEST_ASSERT_EQUAL_INT(BY_CHAR(200, -56), (signed char)w);
}
void test_PASS_cast_int8_portable(void)
{
    volatile int w = 200;
    int v = (int)(w & 0xFF);
    v = (v ^ 0x80) - 0x80;                                 /* sign-extend from bit 7 */
    TEST_ASSERT_EQUAL_INT(-56, v);
}
void test_PASS_first_octet_by_pointer_naive(void)
{
    volatile uint16_t u = 0x1234;
    volatile uint32_t l = 0x12345678UL;
    TEST_ASSERT_EQUAL_HEX16(BY_CHAR(0x1234, 0x34), *(const volatile octet *)&u);   /* "the low octet" of a uint16 */
    TEST_ASSERT_EQUAL_HEX16(BY_CHAR(0x5678, 0x78), *(const volatile octet *)&l);   /* ... of a uint32 */
}
void test_PASS_first_octet_by_pointer_portable(void)
{
    volatile uint16_t u = 0x1234;
    volatile uint32_t l = 0x12345678UL;
    TEST_ASSERT_EQUAL_HEX16(0x34, u & 0xFFU);
    TEST_ASSERT_EQUAL_HEX16(0x78, (unsigned)(l & 0xFFUL));
}

/* ---------- 5. int is 16 bits ---------- */
void test_PASS_int_max_naive(void)
{
    TEST_ASSERT_EQUAL_INT32(BY_CHAR(32767L, 2147483647L), INT_MAX);
}
void test_PASS_times_1000_naive(void)
{
    volatile uint16_t x = 100;
    uint32_t r = x * 1000U;                                /* computed in unsigned int: 16 bits on the chip */
    TEST_ASSERT_EQUAL_UINT32(BY_CHAR(34464UL, 100000UL), r);
}
void test_PASS_times_1000_portable(void)
{
    volatile uint16_t x = 100;
    uint32_t r = (uint32_t)x * 1000UL;
    TEST_ASSERT_EQUAL_UINT32(100000UL, r);
}
void test_PASS_u16_sum_naive(void)
{
    volatile uint16_t a = 60000, b = 60000;
    uint32_t s = a + b;
    TEST_ASSERT_EQUAL_UINT32(BY_CHAR(54464UL, 120000UL), s);
}
void test_PASS_u16_sum_portable(void)
{
    volatile uint16_t a = 60000, b = 60000;
    uint32_t s = (uint32_t)a + b;
    TEST_ASSERT_EQUAL_UINT32(120000UL, s);
}

/* ---------- 6. 64-bit float: present under --abi=eabi, absent under --abi=coffabi ---------- */
/* The expected trap (a 32-bit double) does not occur in this build: cl2000 --abi=eabi, the default and what C2000Ware's
 * driverlib.lib uses, makes double 64 bits (sizeof 4 chars). The tests assert that; the 32-bit double of --abi=coffabi is a
 * compile-time check in tests/compile_probes/double_abi.sh. */
void test_PASS_double_is_64_bit_works(void)
{
    TEST_ASSERT_EQUAL_UINT(53, DBL_MANT_DIG);
    TEST_ASSERT_EQUAL_UINT(8, OCTETS(double));
    volatile double d = 16777217.0;                        /* 2^24 + 1: exact only with a 53-bit mantissa */
    TEST_ASSERT_EQUAL_UINT32(16777217UL, (uint32_t)d);
    volatile double big = 1e300;
    TEST_ASSERT_TRUE((big - big) == (big - big));
}
void test_PASS_float_is_32_bit_works(void)
{
    TEST_ASSERT_EQUAL_UINT(24, FLT_MANT_DIG);
    TEST_ASSERT_EQUAL_UINT(4, OCTETS(float));
    volatile float f = 16777217.0f;                        /* rounds to 2^24 */
    TEST_ASSERT_EQUAL_UINT32(16777216UL, (uint32_t)f);
}
void test_PASS_long_double_works(void)
{
    TEST_ASSERT_EQUAL_UINT(53, LDBL_MANT_DIG);
    TEST_ASSERT_EQUAL_UINT(8, OCTETS(long double));
}

/* ---------- 7. printf with 16-bit int arguments ---------- */
void test_PASS_printf_d_naive(void)
{
    char out[40];
    const char *volatile fmt = "%d,%d";
    snprintf(out, sizeof out, fmt, 70000L, 5);             /* %d reads 16 bits on the chip; the long is two arguments */
    TEST_ASSERT_EQUAL_STRING(BY_CHAR("1,4464", "70000,5"), out);   /* chip: the long is two words, high word first, and each %d takes one */
}
void test_PASS_printf_ld_portable(void)
{
    char out[40];
    snprintf(out, sizeof out, "%ld,%d", 70000L, 5);
    TEST_ASSERT_EQUAL_STRING("70000,5", out);
    snprintf(out, sizeof out, "%lu", (unsigned long)(uint32_t)4000000000UL);
    TEST_ASSERT_EQUAL_STRING("4000000000", out);
}

/* ---------- 8. struct layout against a wire format ---------- */
struct hdr { octet kind; uint16_t len; uint32_t seq; };    /* the wire format is 1 + 2 + 4 = 7 octets */
#define HDR_WIRE_OCTETS 7
static void hdr_pack(octet *o, const struct hdr *h)
{
    o[0] = (octet)(h->kind & 0xFFU);
    o[1] = (octet)(h->len & 0xFFU);          o[2] = (octet)((h->len >> 8) & 0xFFU);
    o[3] = (octet)(h->seq & 0xFFUL);         o[4] = (octet)((h->seq >> 8) & 0xFFUL);
    o[5] = (octet)((h->seq >> 16) & 0xFFUL); o[6] = (octet)((h->seq >> 24) & 0xFFUL);
}
void test_PASS_struct_layout_naive(void)
{
    TEST_ASSERT_EQUAL_UINT(BY_CHAR(4, 8), sizeof(struct hdr));          /* in chars */
    TEST_ASSERT_EQUAL_UINT(BY_CHAR(8, 8), OCTETS(struct hdr));          /* in octets: 8 on both, never the 7 of the wire */
    TEST_ASSERT_EQUAL_UINT(BY_CHAR(1, 2), offsetof(struct hdr, len));
    TEST_ASSERT_EQUAL_UINT(BY_CHAR(2, 4), offsetof(struct hdr, seq));
}
void test_PASS_struct_layout_portable(void)
{
    struct hdr h; octet w[HDR_WIRE_OCTETS];
    static const octet want[HDR_WIRE_OCTETS] = {0x7A, 0x34, 0x12, 0x78, 0x56, 0x34, 0x12};
    h.kind = 0x7A; h.len = 0x1234; h.seq = 0x12345678UL;
    hdr_pack(w, &h);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(want, w, HDR_WIRE_OCTETS);
}
/* cl2000 rejects __attribute__((packed)) on a struct (error: invalid attribute; tests/compile_probes/packed_attr.c) and ignores
 * #pragma pack with a warning, so the struct below keeps its natural layout on the chip and is 7 octets on the Mac. */
#pragma pack(1)
struct phdr { octet kind; uint16_t len; uint32_t seq; };
#pragma pack()
void test_PASS_struct_pragma_pack_naive(void)
{
    TEST_ASSERT_EQUAL_UINT(BY_CHAR(4, 7), sizeof(struct phdr));         /* packing cannot go below one char: still not the 7-octet wire size on the chip */
}

/* ---------- 9. bit-fields ---------- */
struct bf16 { unsigned a : 4; unsigned b : 12; };
struct bf32 { uint32_t a : 20; uint32_t b : 12; };
union bfu { struct { unsigned lo : 4; unsigned hi : 4; } f; octet c; };
void test_PASS_bitfield_size_naive(void)
{
    TEST_ASSERT_EQUAL_UINT(BY_CHAR(2, 4), OCTETS(struct bf16));         /* an int holds 16 bits here, 32 on the Mac */
}
void test_PASS_bitfield_size_32_works(void)
{
    TEST_ASSERT_EQUAL_UINT(4, OCTETS(struct bf32));                     /* a 32-bit container is 4 octets on both */
}
void test_PASS_bitfield_order_works(void)
{
    union bfu u;
    u.c = 0;
    u.f.lo = 0xA; u.f.hi = 0x5;
    TEST_ASSERT_EQUAL_HEX16(0x5A, u.c);                                 /* first field is the low bits on both */
}

/* ---------- 10. char signedness and width ---------- */
void test_PASS_char_range_naive(void)
{
    TEST_ASSERT_TRUE(CHAR_MIN < 0);                                     /* plain char is signed on both */
    TEST_ASSERT_EQUAL_INT(BY_CHAR(32767, 127), CHAR_MAX);
}
void test_PASS_char_to_unsigned_naive(void)
{
    volatile char c = (char)0xFF;
    TEST_ASSERT_EQUAL_INT(BY_CHAR(255, -1), (int)c);
    volatile char m = -1;
    TEST_ASSERT_EQUAL_HEX32(BY_CHAR(0xFFFFUL, 0xFFFFFFFFUL), (unsigned long)(unsigned int)m);
}
void test_PASS_char_to_unsigned_portable(void)
{
    volatile char m = -1;
    TEST_ASSERT_EQUAL_HEX16(0xFF, (unsigned)m & 0xFFU);
}

/* ---------- 11. shifts of an octet ---------- */
void test_PASS_shift8_u16_works(void)
{
    octet b[2] = {0xAB, 0xCD};
    volatile unsigned i = 0;
    uint32_t v = b[i] << 8 | b[i + 1];                                  /* an octet is promoted to unsigned int (16 bits, no sign): fine for 2 octets */
    TEST_ASSERT_EQUAL_HEX32(0xABCDUL, v);
}
void test_PASS_shift24_naive(void)
{
    octet b[4] = {0xAA, 0xBB, 0xCC, 0xDD};
    volatile unsigned i = 0;
    uint32_t v = b[i] << 24 | b[i + 1] << 16 | b[i + 2] << 8 | b[i + 3];   /* shift counts of 16 or more on a 16-bit unsigned int: undefined; this build's value is asserted */
    TEST_ASSERT_EQUAL_HEX32(BY_CHAR(0x0000CCDDUL, 0xAABBCCDDUL), v);
}
void test_PASS_shift8_portable(void)
{
    octet b[4] = {0xAA, 0xBB, 0xCC, 0xDD};
    volatile unsigned i = 0;
    uint32_t v = ((uint32_t)b[i] << 24) | ((uint32_t)b[i + 1] << 16) | ((uint32_t)b[i + 2] << 8) | b[i + 3];
    TEST_ASSERT_EQUAL_HEX32(0xAABBCCDDUL, v);
}

/* ---------- 12. strings read as octets ---------- */
void test_PASS_string_as_word_naive(void)
{
    uint32_t v = 0;
    memcpy(&v, "ABCD", sizeof v);                                       /* chip: two chars fill the two words */
    TEST_ASSERT_EQUAL_HEX32(BY_CHAR(0x00420041UL, 0x44434241UL), v);
}
void test_PASS_string_as_word_portable(void)
{
    const char *s = "ABCD";
    uint32_t v = (uint32_t)(octet)s[0] | ((uint32_t)(octet)s[1] << 8) | ((uint32_t)(octet)s[2] << 16) | ((uint32_t)(octet)s[3] << 24);
    TEST_ASSERT_EQUAL_HEX32(0x44434241UL, v);
}
void test_PASS_strlen_works(void)
{
    TEST_ASSERT_EQUAL_UINT(5, strlen("hello"));
    TEST_ASSERT_EQUAL_STRING_LEN("hello world", "hello there", 6);
}

/* ---------- 13. CRC and checksum code over "bytes" ---------- */
static uint16_t crc16(const octet *p, size_t n)                         /* CRC-16/CCITT-FALSE, written for 8-bit bytes */
{
    uint16_t crc = 0xFFFF;
    size_t i; int k;
    for (i = 0; i < n; i++) {
        crc ^= (uint16_t)((uint16_t)p[i] << 8);
        for (k = 0; k < 8; k++) crc = (crc & 0x8000U) ? (uint16_t)((crc << 1) ^ 0x1021U) : (uint16_t)(crc << 1);
    }
    return crc;
}
void test_PASS_crc_over_octets_works(void)
{
    static const octet v[9] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    TEST_ASSERT_EQUAL_HEX16(0x29B1, crc16(v, sizeof v));                /* the published check value */
}
void test_PASS_crc_over_object_naive(void)
{
    volatile uint32_t w = 0x12345678UL;
    uint32_t x = w;
    uint16_t c = crc16((const octet *)&x, sizeof x);                    /* "CRC of a uint32" */
    TEST_ASSERT_EQUAL_HEX16(BY_CHAR(0xEA28, 0x543A), c);                /* chip: sees 2 chars, only their low octets: 78 34 */
}
void test_PASS_crc_over_object_portable(void)
{
    volatile uint32_t w = 0x12345678UL;
    uint32_t x = w;
    octet o[4];
    unsigned i;
    for (i = 0; i < 4; i++) o[i] = (octet)((x >> (8 * i)) & 0xFFU);
    TEST_ASSERT_EQUAL_HEX16(0x543A, crc16(o, 4));
}
void test_PASS_sum8_naive(void)
{
    static const octet d[2] = {0xF0, 0x20};
    octet sum = 0;
    sum += d[0]; sum += d[1];                                           /* "uint8_t sum" */
    TEST_ASSERT_EQUAL_HEX16(BY_CHAR(0x110, 0x10), sum);
}
void test_PASS_sum8_portable(void)
{
    static const octet d[2] = {0xF0, 0x20};
    octet sum = 0;
    sum = (octet)((sum + d[0]) & 0xFFU); sum = (octet)((sum + d[1]) & 0xFFU);
    TEST_ASSERT_EQUAL_HEX16(0x10, sum);
}

/* ---------- 14. memory compare and Unity's 8-bit macros ---------- */
void test_PASS_memcmp_count_naive(void)
{
    struct { uint32_t a; uint32_t b; } x = {1, 2}, y = {1, 3};
    volatile size_t n = 4;                                              /* "compare the first 4 bytes: the uint32 a" */
    TEST_ASSERT_EQUAL_INT(BY_CHAR(1, 0), memcmp(&x, &y, n) != 0);       /* chip: 4 chars reach into b */
}
void test_PASS_memcmp_count_portable(void)
{
    struct { uint32_t a; uint32_t b; } x = {1, 2}, y = {1, 3};
    TEST_ASSERT_EQUAL_MEMORY(&x.a, &y.a, sizeof x.a);
    TEST_ASSERT_EQUAL_UINT32(1, x.a);
}
void test_PASS_unity_8bit_cast_naive(void)
{
    volatile unsigned int w = 0x1FF;
    TEST_ASSERT_EQUAL_HEX16(BY_CHAR(0x1FF, 0xFF), (UNITY_UINT8)w);      /* what Unity's EQUAL_UINT8 and EQUAL_HEX8 macros apply to both values */
}
void test_PASS_unity_8bit_masked_portable(void)
{
    volatile unsigned int w = 0x1FF;
    TEST_ASSERT_EQUAL_HEX8(0xFF, w & 0xFFU);                            /* mask first; then the 8-bit macro sees an octet on both targets */
}
