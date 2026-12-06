/* Time of a passing assertion on the chip, in CPU cycles, from the same cycle counter the other suites use.
 * Each test runs one assertion 2,000 times with operands the compiler cannot fold, and prints the total as
 * "#FRL <name>=<cycles for 2,000 passes>". "loop_only" is the same loop with no assertion; the host subtracts it
 * and divides by 2,000.
 */
#include "unity.h"
#include "board.h"

#define N 2000
void setUp(void) {}
void tearDown(void) {}

static volatile int      v_int = 1234;
static volatile unsigned v_u8 = 200, v_u32 = 0xDEADBEEFu;
static volatile char     s1[9] = "abcdefgh", s2[9] = "abcdefgh";
static volatile unsigned char m1[16], m2[16];
static volatile int      a1[8] = {1, 2, 3, 4, 5, 6, 7, 8}, a2[8] = {1, 2, 3, 4, 5, 6, 7, 8};

#define BENCH(NAME, EXPR)                                                   \
    do {                                                                    \
        uint32_t t0 = board_cycles();                                       \
        for (int i = 0; i < N; i++) { EXPR; }                               \
        uint32_t t1 = board_cycles();                                       \
        board_note(NAME, t1 - t0);                                          \
    } while (0)

void test_loop_only(void)          { BENCH("loop_only", (void) (v_int + (int) v_u8 + (int) v_u32)); }
void test_equal_int(void)          { BENCH("equal_int", TEST_ASSERT_EQUAL_INT(v_int, 1234)); }
void test_equal_uint8(void)        { BENCH("equal_uint8", TEST_ASSERT_EQUAL_UINT8(v_u8, 200)); }
void test_equal_hex32(void)        { BENCH("equal_hex32", TEST_ASSERT_EQUAL_HEX32(v_u32, 0xDEADBEEFu)); }
void test_true(void)               { BENCH("true", TEST_ASSERT_TRUE(v_int == 1234)); }
void test_int_within(void)         { BENCH("int_within", TEST_ASSERT_INT_WITHIN(5, v_int, 1236)); }
void test_bits(void)               { BENCH("bits", TEST_ASSERT_BITS(0xF0, v_u8, 0xC8)); }
void test_equal_string_8(void)     { BENCH("string_8_chars", TEST_ASSERT_EQUAL_STRING((const char *) s1, (const char *) s2)); }
void test_equal_memory_16(void)    { BENCH("memory_16_bytes", TEST_ASSERT_EQUAL_MEMORY((const void *) m1, (const void *) m2, 16)); }
void test_equal_int_array_8(void)  { BENCH("int_array_8", TEST_ASSERT_EQUAL_INT_ARRAY((const int *) a1, (const int *) a2, 8)); }
