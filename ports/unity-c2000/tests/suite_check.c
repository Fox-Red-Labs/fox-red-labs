/* Suite 1 for the C28x: the first 93 tests are ports/unity/tests/suite_assert.c unchanged (every assertion family the
 * LP-MSPM0C1104 port ran); the section "added for the 16-bit char" at the end is new. The text below is the original header.
 *
 * Suite 1: every assertion family the shipped Unity configuration keeps, on the chip and on the Mac.
 *
 * A test name says what Unity must report for it:
 *   test_PASS_*  passes
 *   test_FAIL_*  fails on purpose: its failure line (file, line, name, expected and actual values, message) is the
 *                thing being checked, and it must be the same on the chip and on the Mac
 *   test_IGN_*   is ignored
 * host/run_suite.py checks each test's result against its prefix and compares every output line between the two.
 * Families that the build configuration removes (float, double, 64-bit) are guarded by Unity's own macros.
 */
#include <stdint.h>
#include "unity.h"

static int in_setup;
static unsigned teardown_calls;

void setUp(void) { in_setup = 1; }
void tearDown(void) { in_setup = 0; teardown_calls++; }

/* ---------- the runner itself ---------- */
void test_PASS_setup_ran_before_this_test(void) { TEST_ASSERT_EQUAL_INT(1, in_setup); }
void test_PASS_teardown_ran_after_earlier_tests(void) { TEST_ASSERT_TRUE(teardown_calls >= 1); }
void test_PASS_explicit_pass(void) { TEST_PASS(); TEST_FAIL_MESSAGE("not reached"); }
void test_PASS_pass_with_message(void) { TEST_PASS_MESSAGE("passed on purpose"); TEST_FAIL(); }
void test_PASS_info_message_then_pass(void) { TEST_MESSAGE("a note from the test"); TEST_ASSERT_TRUE(1); }

/* ---------- fail, ignore, message forms ---------- */
void test_FAIL_plain(void) { TEST_FAIL(); }
void test_FAIL_with_message(void) { TEST_FAIL_MESSAGE("failed on purpose"); }
void test_FAIL_first_failure_stops_the_test(void) { TEST_ASSERT_EQUAL_INT(1, 2); TEST_ASSERT_EQUAL_INT(3, 4); }
void test_FAIL_message_on_int(void) { TEST_ASSERT_EQUAL_INT_MESSAGE(10, 11, "counter off by one"); }
void test_FAIL_message_on_true(void) { TEST_ASSERT_TRUE_MESSAGE(0, "flag was clear"); }
void test_IGN_plain(void) { TEST_IGNORE(); }
void test_IGN_with_message(void) { TEST_IGNORE_MESSAGE("not on this board"); }
void test_IGN_after_a_passing_assert(void) { TEST_ASSERT_EQUAL_INT(7, 7); TEST_IGNORE_MESSAGE("later"); TEST_FAIL(); }

/* ---------- booleans ---------- */
void test_PASS_true_false_unless(void)
{
    TEST_ASSERT(1 == 1); TEST_ASSERT_TRUE(5); TEST_ASSERT_FALSE(0); TEST_ASSERT_UNLESS(0);
}
void test_FAIL_assert_expression(void) { TEST_ASSERT(2 + 2 == 5); }
void test_FAIL_true(void) { TEST_ASSERT_TRUE(0); }
void test_FAIL_false(void) { TEST_ASSERT_FALSE(1); }
void test_FAIL_unless(void) { TEST_ASSERT_UNLESS(3); }

/* ---------- integers of each width ---------- */
void test_PASS_int_all_widths(void)
{
    TEST_ASSERT_EQUAL_INT(-123456, -123456);
    TEST_ASSERT_EQUAL_INT8(-128, -128);
    TEST_ASSERT_EQUAL_INT16(-32768, -32768);
    TEST_ASSERT_EQUAL_INT32(-2147483647 - 1, -2147483647 - 1);
    TEST_ASSERT_EQUAL_UINT(4000000000u, 4000000000u);
    TEST_ASSERT_EQUAL_UINT8(255, 255);
    TEST_ASSERT_EQUAL_UINT16(65535, 65535);
    TEST_ASSERT_EQUAL_UINT32(4294967295u, 4294967295u);
    TEST_ASSERT_EQUAL_CHAR('A', 'A');
    TEST_ASSERT_EQUAL(42, 42);
}
void test_PASS_int_equal_across_widths_truncates(void)
{
    TEST_ASSERT_EQUAL_INT8(0x1FF, 0xFF);          /* only the low 8 bits are compared */
    TEST_ASSERT_EQUAL_UINT16(0x12345, 0x2345);
}
void test_FAIL_int(void) { TEST_ASSERT_EQUAL_INT(3982, 3983); }
void test_FAIL_int8(void) { TEST_ASSERT_EQUAL_INT8(-127, -126); }
void test_FAIL_int16(void) { TEST_ASSERT_EQUAL_INT16(-16383, -16382); }
void test_FAIL_int32_most_negative(void) { TEST_ASSERT_EQUAL_INT32(-2147483647, (-2147483647 - 1)); }
void test_FAIL_uint(void) { TEST_ASSERT_EQUAL_UINT(1, 2); }
void test_FAIL_uint8(void) { TEST_ASSERT_EQUAL_UINT8(254, 255); }
void test_FAIL_uint16(void) { TEST_ASSERT_EQUAL_UINT16(65534, 65535); }
void test_FAIL_uint32_large(void) { TEST_ASSERT_EQUAL_UINT32(4294967295u, 4294967294u); }
void test_FAIL_char(void) { TEST_ASSERT_EQUAL_CHAR('A', 'a'); }
void test_FAIL_shorthand_equal(void) { TEST_ASSERT_EQUAL(5, 6); }
void test_PASS_not_equal(void)
{
    TEST_ASSERT_NOT_EQUAL(1, 2); TEST_ASSERT_NOT_EQUAL_INT(1, 2); TEST_ASSERT_NOT_EQUAL_INT8(1, 2);
    TEST_ASSERT_NOT_EQUAL_INT16(1, 2); TEST_ASSERT_NOT_EQUAL_INT32(1, 2); TEST_ASSERT_NOT_EQUAL_UINT(1, 2);
    TEST_ASSERT_NOT_EQUAL_UINT8(1, 2); TEST_ASSERT_NOT_EQUAL_UINT16(1, 2); TEST_ASSERT_NOT_EQUAL_UINT32(1, 2);
    TEST_ASSERT_NOT_EQUAL_HEX8(1, 2); TEST_ASSERT_NOT_EQUAL_HEX16(1, 2); TEST_ASSERT_NOT_EQUAL_HEX32(1, 2);
    TEST_ASSERT_NOT_EQUAL_CHAR('a', 'b');
}
void test_FAIL_not_equal_int(void) { TEST_ASSERT_NOT_EQUAL_INT(9, 9); }
void test_FAIL_not_equal_hex16(void) { TEST_ASSERT_NOT_EQUAL_HEX16(0xBEEF, 0xBEEF); }

/* ---------- hex ---------- */
void test_PASS_hex_all_widths(void)
{
    TEST_ASSERT_EQUAL_HEX(0xDEADBEEF, 0xDEADBEEF);
    TEST_ASSERT_EQUAL_HEX8(0xA5, 0xA5);
    TEST_ASSERT_EQUAL_HEX16(0xBEEF, 0xBEEF);
    TEST_ASSERT_EQUAL_HEX32(0x80000001u, 0x80000001u);
}
void test_FAIL_hex8(void) { TEST_ASSERT_EQUAL_HEX8(0x5A, 0xA5); }
void test_FAIL_hex16(void) { TEST_ASSERT_EQUAL_HEX16(0xCAFE, 0xBEEF); }
void test_FAIL_hex32(void) { TEST_ASSERT_EQUAL_HEX32(0xDEADBEEF, 0xDEADBEEE); }

/* ---------- bits ---------- */
void test_PASS_bits(void)
{
    TEST_ASSERT_BITS(0x0F, 0x05, 0xF5);              /* mask, expected, actual: only masked bits compared */
    TEST_ASSERT_BITS_HIGH(0x0F, 0xFF);
    TEST_ASSERT_BITS_LOW(0xF0, 0x0F);
    TEST_ASSERT_BIT_HIGH(3, 0x08);
    TEST_ASSERT_BIT_LOW(2, 0x08);
}
void test_FAIL_bits(void) { TEST_ASSERT_BITS(0xFF00, 0x5555, 0x5A55); }
void test_FAIL_bits_high(void) { TEST_ASSERT_BITS_HIGH(0xF0, 0x1F); }
void test_FAIL_bits_low(void) { TEST_ASSERT_BITS_LOW(0x0F, 0x01); }
void test_FAIL_bit_high(void) { TEST_ASSERT_BIT_HIGH(4, 0x0F); }
void test_FAIL_bit_low(void) { TEST_ASSERT_BIT_LOW(0, 0x0F); }

/* ---------- ranges and comparisons ---------- */
void test_PASS_within(void)
{
    TEST_ASSERT_INT_WITHIN(5, 100, 104); TEST_ASSERT_INT8_WITHIN(2, -5, -7); TEST_ASSERT_INT16_WITHIN(10, 1000, 990);
    TEST_ASSERT_INT32_WITHIN(1, -1, 0); TEST_ASSERT_UINT_WITHIN(3, 10, 13); TEST_ASSERT_UINT8_WITHIN(1, 200, 201);
    TEST_ASSERT_UINT16_WITHIN(5, 60000, 59995); TEST_ASSERT_UINT32_WITHIN(100, 4000000000u, 4000000100u);
    TEST_ASSERT_HEX_WITHIN(1, 0x10, 0x11); TEST_ASSERT_HEX8_WITHIN(1, 0x10, 0x0F); TEST_ASSERT_HEX16_WITHIN(1, 0x1000, 0x1001);
    TEST_ASSERT_HEX32_WITHIN(1, 0x10000000, 0x0FFFFFFF); TEST_ASSERT_CHAR_WITHIN(1, 'b', 'c');
}
void test_FAIL_int_within(void) { TEST_ASSERT_INT_WITHIN(5, 100, 106); }
void test_FAIL_uint8_within(void) { TEST_ASSERT_UINT8_WITHIN(2, 10, 200); }
void test_FAIL_hex16_within(void) { TEST_ASSERT_HEX16_WITHIN(1, 0x1000, 0x1003); }
void test_PASS_greater_less(void)
{
    TEST_ASSERT_GREATER_THAN(1, 2); TEST_ASSERT_GREATER_THAN_INT(1, 2); TEST_ASSERT_GREATER_THAN_UINT8(1, 2);
    TEST_ASSERT_GREATER_THAN_HEX16(1, 2); TEST_ASSERT_GREATER_THAN_INT32(-1, 0); TEST_ASSERT_GREATER_THAN_CHAR('a', 'b');
    TEST_ASSERT_LESS_THAN(2, 1); TEST_ASSERT_LESS_THAN_INT16(2, 1); TEST_ASSERT_LESS_THAN_UINT32(2, 1);
    TEST_ASSERT_LESS_THAN_HEX8(2, 1); TEST_ASSERT_LESS_THAN_CHAR('b', 'a');
    TEST_ASSERT_GREATER_OR_EQUAL(2, 2); TEST_ASSERT_GREATER_OR_EQUAL_INT8(2, 3); TEST_ASSERT_GREATER_OR_EQUAL_UINT16(2, 2);
    TEST_ASSERT_LESS_OR_EQUAL(2, 2); TEST_ASSERT_LESS_OR_EQUAL_INT32(3, 2); TEST_ASSERT_LESS_OR_EQUAL_HEX32(2, 2);
}
void test_FAIL_greater_than(void) { TEST_ASSERT_GREATER_THAN_INT(5, 5); }
void test_FAIL_less_than(void) { TEST_ASSERT_LESS_THAN_UINT8(5, 5); }
void test_FAIL_greater_or_equal(void) { TEST_ASSERT_GREATER_OR_EQUAL_INT16(6, 5); }
void test_FAIL_less_or_equal(void) { TEST_ASSERT_LESS_OR_EQUAL_HEX8(5, 6); }

/* ---------- strings ---------- */
void test_PASS_strings(void)
{
    TEST_ASSERT_EQUAL_STRING("hello", "hello");
    TEST_ASSERT_EQUAL_STRING_LEN("hello world", "hello there", 6);
    TEST_ASSERT_EQUAL_STRING("", "");
    TEST_ASSERT_NOT_EQUAL_STRING("hello", "Hello");
    TEST_ASSERT_NOT_EQUAL_STRING_LEN("hello", "help", 4);
    TEST_ASSERT_EQUAL_STRING_MESSAGE("a", "a", "never printed");
}
void test_FAIL_string(void) { TEST_ASSERT_EQUAL_STRING("foo", "bar"); }
void test_FAIL_string_longer(void) { TEST_ASSERT_EQUAL_STRING("foo", "foo2"); }
void test_FAIL_string_expected_null(void) { TEST_ASSERT_EQUAL_STRING(NULL, "bar"); }
void test_FAIL_string_actual_null(void) { TEST_ASSERT_EQUAL_STRING("foo", NULL); }
void test_FAIL_string_len(void) { TEST_ASSERT_EQUAL_STRING_LEN("abcdef", "abcxef", 6); }
void test_FAIL_string_message(void) { TEST_ASSERT_EQUAL_STRING_MESSAGE("on", "off", "state string"); }
void test_FAIL_not_equal_string(void) { TEST_ASSERT_NOT_EQUAL_STRING("same", "same"); }
void test_FAIL_string_with_newline(void) { TEST_ASSERT_EQUAL_STRING("line1\nline2", "line1\r\nline2"); }

/* ---------- memory ---------- */
static const unsigned char mem_a[8] = {1, 2, 3, 4, 5, 6, 7, 8};
static const unsigned char mem_b[8] = {1, 2, 3, 4, 5, 6, 7, 9};
void test_PASS_memory(void)
{
    TEST_ASSERT_EQUAL_MEMORY(mem_a, mem_a, 8);
    TEST_ASSERT_EQUAL_MEMORY(mem_a, mem_b, 7);
    TEST_ASSERT_NOT_EQUAL_MEMORY(mem_a, mem_b, 8);
}
void test_FAIL_memory(void) { TEST_ASSERT_EQUAL_MEMORY(mem_a, mem_b, 8); }
void test_FAIL_memory_message(void) { TEST_ASSERT_EQUAL_MEMORY_MESSAGE(mem_a, mem_b, 8, "register block"); }
void test_FAIL_not_equal_memory(void) { TEST_ASSERT_NOT_EQUAL_MEMORY(mem_a, mem_a, 8); }

/* ---------- arrays ---------- */
static const int      ia[4] = {1, -2, 3, 40000};
static const int      ib[4] = {1, -2, 3, 40001};
static const unsigned char u8a[4] = {10, 20, 30, 40};
static const unsigned char u8b[4] = {10, 20, 31, 40};
static const unsigned short hx[3] = {0x1111, 0x2222, 0x3333};
static const unsigned short hy[3] = {0x1111, 0x2222, 0x3334};
void test_PASS_arrays(void)
{
    TEST_ASSERT_EQUAL_INT_ARRAY(ia, ia, 4);
    TEST_ASSERT_EQUAL_INT_ARRAY(ia, ib, 3);
    TEST_ASSERT_EQUAL_INT8_ARRAY(u8a, u8a, 4);
    TEST_ASSERT_EQUAL_INT16_ARRAY(hx, hx, 3);
    TEST_ASSERT_EQUAL_INT32_ARRAY(ia, ia, 4);
    TEST_ASSERT_EQUAL_UINT_ARRAY(ia, ia, 4);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(u8a, u8a, 4);
    TEST_ASSERT_EQUAL_UINT16_ARRAY(hx, hx, 3);
    TEST_ASSERT_EQUAL_UINT32_ARRAY(ia, ia, 4);
    TEST_ASSERT_EQUAL_HEX_ARRAY(ia, ia, 4);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(u8a, u8a, 4);
    TEST_ASSERT_EQUAL_HEX16_ARRAY(hx, hx, 3);
    TEST_ASSERT_EQUAL_HEX32_ARRAY(ia, ia, 4);
    TEST_ASSERT_EQUAL_CHAR_ARRAY("abc", "abc", 3);
}
void test_FAIL_int_array(void) { TEST_ASSERT_EQUAL_INT_ARRAY(ia, ib, 4); }
void test_FAIL_uint8_array(void) { TEST_ASSERT_EQUAL_UINT8_ARRAY(u8a, u8b, 4); }
void test_FAIL_hex16_array(void) { TEST_ASSERT_EQUAL_HEX16_ARRAY(hx, hy, 3); }
void test_FAIL_int_array_message(void) { TEST_ASSERT_EQUAL_INT_ARRAY_MESSAGE(ia, ib, 4, "sample buffer"); }
void test_FAIL_array_length_zero(void) { TEST_ASSERT_EQUAL_INT_ARRAY(ia, ia, 0); }
void test_FAIL_array_expected_null(void) { TEST_ASSERT_EQUAL_INT_ARRAY(NULL, ia, 4); }
void test_PASS_memory_array(void)
{
    static const unsigned char two[2][3] = {{1, 2, 3}, {4, 5, 6}};
    TEST_ASSERT_EQUAL_MEMORY_ARRAY(two, two, 3, 2);
}
void test_FAIL_memory_array(void)
{
    static const unsigned char x[2][3] = {{1, 2, 3}, {4, 5, 6}};
    static const unsigned char y[2][3] = {{1, 2, 3}, {4, 5, 7}};
    TEST_ASSERT_EQUAL_MEMORY_ARRAY(x, y, 3, 2);
}
void test_PASS_string_array(void)
{
    const char *p[3] = {"one", "two", "three"};
    const char *q[3] = {"one", "two", "three"};
    TEST_ASSERT_EQUAL_STRING_ARRAY(p, q, 3);
}
void test_FAIL_string_array(void)
{
    const char *p[3] = {"one", "two", "three"};
    const char *q[3] = {"one", "two", "tree"};
    TEST_ASSERT_EQUAL_STRING_ARRAY(p, q, 3);
}
void test_PASS_array_within(void)
{
    static const int near_ia[4] = {2, -1, 4, 40002};
    TEST_ASSERT_INT_ARRAY_WITHIN(2, ia, near_ia, 4);
    TEST_ASSERT_UINT8_ARRAY_WITHIN(1, u8a, u8b, 4);
}
void test_FAIL_array_within(void) { TEST_ASSERT_UINT8_ARRAY_WITHIN(0, u8a, u8b, 4); }
void test_PASS_each_equal(void)
{
    static const int all7[3] = {7, 7, 7};
    static const unsigned char all9[3] = {9, 9, 9};
    static const unsigned short allh[3] = {0xABCD, 0xABCD, 0xABCD};
    TEST_ASSERT_EACH_EQUAL_INT(7, all7, 3);
    TEST_ASSERT_EACH_EQUAL_UINT8(9, all9, 3);
    TEST_ASSERT_EACH_EQUAL_HEX16(0xABCD, allh, 3);
    TEST_ASSERT_EACH_EQUAL_STRING("x", ((const char *[]){"x", "x"}), 2);
}
void test_FAIL_each_equal_int(void) { static const int v[3] = {7, 7, 8}; TEST_ASSERT_EACH_EQUAL_INT(7, v, 3); }
void test_FAIL_each_equal_hex8(void) { static const unsigned char v[3] = {0xA5, 0x5A, 0xA5}; TEST_ASSERT_EACH_EQUAL_HEX8(0xA5, v, 3); }
void test_FAIL_each_equal_string(void) { const char *v[2] = {"x", "y"}; TEST_ASSERT_EACH_EQUAL_STRING("x", v, 2); }
void test_PASS_empty(void)
{
    static const int e[1] = {0};
    TEST_ASSERT_EMPTY(e);
    TEST_ASSERT_NOT_EMPTY(ia);
}
void test_FAIL_not_empty(void) { TEST_ASSERT_NOT_EMPTY(((const int[]){0, 0})); }

/* ---------- pointers ---------- */
void test_PASS_pointers(void)
{
    int a, b;
    TEST_ASSERT_EQUAL_PTR(&a, &a);
    TEST_ASSERT_NOT_EQUAL_PTR(&a, &b);
    TEST_ASSERT_EQUAL_PTR((void *) 0x20000100, (void *) 0x20000100);
    TEST_ASSERT_NULL(NULL);
    TEST_ASSERT_NOT_NULL(&a);
    TEST_ASSERT_EACH_EQUAL_PTR(NULL, ((void *[]){NULL, NULL}), 2);
    TEST_ASSERT_EQUAL_PTR_ARRAY(((void *[]){(void *) 4, (void *) 8}), ((void *[]){(void *) 4, (void *) 8}), 2);
}
void test_FAIL_ptr(void) { TEST_ASSERT_EQUAL_PTR((void *) 0x20000100, (void *) 0x20000200); }
void test_FAIL_not_equal_ptr(void) { TEST_ASSERT_NOT_EQUAL_PTR((void *) 0x1000, (void *) 0x1000); }
void test_FAIL_null(void) { TEST_ASSERT_NULL((void *) 0x1234); }
void test_FAIL_not_null(void) { TEST_ASSERT_NOT_NULL(NULL); }
void test_FAIL_not_null_message(void) { TEST_ASSERT_NOT_NULL_MESSAGE(NULL, "handle was not allocated"); }
void test_FAIL_ptr_array(void) { TEST_ASSERT_EQUAL_PTR_ARRAY(((void *[]){(void *) 4, (void *) 8}), ((void *[]){(void *) 5, (void *) 8}), 2); }

/* ---------- families that depend on the build configuration ---------- */
#ifdef UNITY_SUPPORT_64
void test_PASS_int64(void) { TEST_ASSERT_EQUAL_INT64(-5000000000LL, -5000000000LL); TEST_ASSERT_EQUAL_UINT64(5000000000ULL, 5000000000ULL); TEST_ASSERT_EQUAL_HEX64(0x123456789ABCDEF0ULL, 0x123456789ABCDEF0ULL); }
void test_FAIL_int64(void) { TEST_ASSERT_EQUAL_INT64(5000000000LL, 5000000001LL); }
#endif
#ifndef UNITY_EXCLUDE_FLOAT
void test_PASS_float(void) { TEST_ASSERT_EQUAL_FLOAT(1.5f, 1.5f); TEST_ASSERT_FLOAT_WITHIN(0.01f, 1.0f, 1.005f); TEST_ASSERT_FLOAT_IS_NAN(0.0f / 0.0f); TEST_ASSERT_FLOAT_IS_INF(1.0f / 0.0f);
#ifndef UNITY_EXCLUDE_FLOAT_PRINT
    TEST_ASSERT_GREATER_THAN_FLOAT(1.0f, 2.0f);   /* v2.7.0 compiles UnityAssertGreaterOrLessFloat out under UNITY_EXCLUDE_FLOAT_PRINT but keeps the macro */
#endif
}
void test_FAIL_float(void) { TEST_ASSERT_EQUAL_FLOAT(1.5f, 1.6f); }
void test_FAIL_float_within(void) { TEST_ASSERT_FLOAT_WITHIN(0.01f, 1.0f, 1.02f); }
#endif
#ifdef UNITY_INCLUDE_DOUBLE
void test_PASS_double(void) { TEST_ASSERT_EQUAL_DOUBLE(1.5, 1.5); TEST_ASSERT_DOUBLE_WITHIN(0.01, 1.0, 1.005); }
void test_FAIL_double(void) { TEST_ASSERT_EQUAL_DOUBLE(1.5, 1.6); }
#endif
#ifdef UNITY_INCLUDE_PRINT_FORMATTED
void test_PASS_printf(void) { TEST_PRINTF("value %d hex %X text %s", -7, 0xFAB, "ok"); TEST_ASSERT_TRUE(1); }
#endif

/* ---------- added for the 16-bit char (ports/unity-c2000) ---------- */
/* Same names rule as above. A test that passes on the Mac but fails on the chip with stock Unity is a finding. */
void test_PASS_uint8_value_above_255_is_cut(void) { TEST_ASSERT_EQUAL_UINT8(0x1FF, 0xFF); TEST_ASSERT_EQUAL_UINT8(0x100, 0); }
void test_PASS_hex8_value_above_255_is_cut(void) { TEST_ASSERT_EQUAL_HEX8(0x1A5, 0xA5); }
void test_PASS_char_value_above_255_is_cut(void) { TEST_ASSERT_EQUAL_CHAR('A' + 256, 'A'); }
void test_PASS_int8_negative_from_wide_value(void) { TEST_ASSERT_EQUAL_INT8(-56, 200); }
void test_PASS_uint8_array_elements_above_255_are_cut(void)
{
    static const unsigned char wide[3] = {(unsigned char)0x141, (unsigned char)0x242, (unsigned char)0x343};   /* 16-bit chars keep the high bits; 8-bit chars drop them */
    static const unsigned char narrow[3] = {0x41, 0x42, 0x43};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(narrow, wide, 3);   /* Unity masks array elements itself, so this passes on both with stock Unity */
}
void test_FAIL_uint32_high_word(void) { TEST_ASSERT_EQUAL_UINT32(0x10000UL, 0x20000UL); }   /* a 16-bit compare would call these equal */
void test_FAIL_int32_array_high_word(void)
{
    static const int32_t a[2] = {70000L, -70000L};
    static const int32_t b[2] = {70000L, -70001L};
    TEST_ASSERT_EQUAL_INT32_ARRAY(a, b, 2);
}
void test_PASS_int32_and_uint16_arrays(void)
{
    static const int32_t a[3] = {70000L, -70000L, 2147483647L};
    static const uint16_t u[3] = {65535, 40000, 1};
    TEST_ASSERT_EQUAL_INT32_ARRAY(a, a, 3);
    TEST_ASSERT_EQUAL_UINT16_ARRAY(u, u, 3);
    TEST_ASSERT_EQUAL_HEX32_ARRAY(a, a, 3);
}
void test_PASS_memory_in_chars(void)
{
    static const uint16_t x[3] = {0x1111, 0x2222, 0x3333};
    static const uint16_t y[3] = {0x1111, 0x2222, 0x3334};
    TEST_ASSERT_EQUAL_MEMORY(x, y, 2 * sizeof(x[0]));
    TEST_ASSERT_NOT_EQUAL_MEMORY(x, y, sizeof x);
}
void test_FAIL_memory_last_word(void)
{
    static const uint16_t x[3] = {0x1111, 0x2222, 0x3333};
    static const uint16_t y[3] = {0x1111, 0x2222, 0x3334};
    TEST_ASSERT_EQUAL_MEMORY(x, y, sizeof x);
}
void test_PASS_ptr_above_16_bits(void) { TEST_ASSERT_EQUAL_PTR((void *) 0x82345UL, (void *) 0x82345UL); }
void test_FAIL_ptr_above_16_bits(void) { TEST_ASSERT_EQUAL_PTR((void *) 0x82345UL, (void *) 0x92345UL); }   /* equal if pointers were compared as 16 bits */
#ifdef UNITY_SUPPORT_64
void test_PASS_int64_beyond_32_bits(void) { TEST_ASSERT_EQUAL_UINT64(0x100000000ULL, 0x100000000ULL); TEST_ASSERT_UINT64_WITHIN(1, 0x100000000ULL, 0x100000001ULL); }
void test_FAIL_int64_high_word(void) { TEST_ASSERT_EQUAL_UINT64(0x100000000ULL, 0x200000000ULL); }   /* equal if only the low 32 bits were compared */
#endif
#ifdef UNITY_INCLUDE_DOUBLE
void test_PASS_double_literal_L(void) { TEST_ASSERT_EQUAL_DOUBLE(16777217.0L, 16777217.0L); TEST_ASSERT_DOUBLE_WITHIN(0.5L, 16777217.0L, 16777217.25L); }
void test_FAIL_double_needs_64_bits(void) { TEST_ASSERT_EQUAL_DOUBLE(16777217.0L, 16777216.0L); }   /* equal if the double were 32 bits wide */
#endif
#ifndef UNITY_EXCLUDE_FLOAT
void test_PASS_float_32_bit(void) { TEST_ASSERT_EQUAL_FLOAT(16777216.0f, 16777216.0f); TEST_ASSERT_FLOAT_WITHIN(0.5f, 100.0f, 100.4f); TEST_ASSERT_EQUAL_FLOAT_ARRAY(((float[]){1.0f, 2.5f}), ((float[]){1.0f, 2.5f}), 2); }
void test_FAIL_float_array(void) { TEST_ASSERT_EQUAL_FLOAT_ARRAY(((float[]){1.0f, 2.5f}), ((float[]){1.0f, 2.75f}), 2); }
#endif
#ifdef UNITY_INCLUDE_PRINT_FORMATTED
void test_PASS_printf_long_and_char(void) { TEST_PRINTF("long %ld ulong %lu char %c hex %lX", -70000L, 4000000000UL, 'Q', 0xDEADBEEFUL); TEST_ASSERT_TRUE(1); }
#endif
