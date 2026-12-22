/* Float comparisons that Unity's UNITY_EXCLUDE_FLOAT_PRINT must keep: NOT_WITHIN and the greater/less family. */
#include "unity.h"
void setUp(void) {}
void tearDown(void) {}
void test_PASS_float_not_within(void)        { TEST_ASSERT_FLOAT_NOT_WITHIN(0.1f, 1.0f, 2.0f); }
void test_PASS_float_greater_than(void)      { TEST_ASSERT_GREATER_THAN_FLOAT(1.0f, 2.0f); }
void test_PASS_float_less_than(void)         { TEST_ASSERT_LESS_THAN_FLOAT(2.0f, 1.0f); }
void test_PASS_float_greater_or_equal(void)  { TEST_ASSERT_GREATER_OR_EQUAL_FLOAT(2.0f, 2.0f); }
void test_PASS_float_less_or_equal(void)     { TEST_ASSERT_LESS_OR_EQUAL_FLOAT(2.0f, 2.0f); }
void test_PASS_float_within_unaffected(void) { TEST_ASSERT_FLOAT_WITHIN(0.5f, 1.0f, 1.25f); }
void test_FAIL_float_not_within(void)        { TEST_ASSERT_FLOAT_NOT_WITHIN(1.0f, 1.0f, 1.5f); }
void test_FAIL_float_greater_than(void)      { TEST_ASSERT_GREATER_THAN_FLOAT(2.0f, 1.0f); }
void test_FAIL_float_less_than(void)         { TEST_ASSERT_LESS_THAN_FLOAT(1.0f, 2.0f); }
void test_FAIL_float_greater_or_equal(void)  { TEST_ASSERT_GREATER_OR_EQUAL_FLOAT(3.0f, 2.0f); }
void test_FAIL_float_less_or_equal(void)     { TEST_ASSERT_LESS_OR_EQUAL_FLOAT(1.0f, 2.0f); }
void test_PASS_float_not_equal(void)         { TEST_ASSERT_NOT_EQUAL_FLOAT(1.0f, 2.0f); }
void test_PASS_float_greater_message(void)   { TEST_ASSERT_GREATER_THAN_FLOAT_MESSAGE(1.0f, 2.0f, "pass"); }
void test_FAIL_float_not_equal(void)         { TEST_ASSERT_NOT_EQUAL_FLOAT(1.0f, 1.0f); }
void test_FAIL_float_greater_message(void)   { TEST_ASSERT_GREATER_THAN_FLOAT_MESSAGE(2.0f, 1.0f, "with message"); }
#ifdef UNITY_INCLUDE_DOUBLE
void test_PASS_double_not_within(void)       { TEST_ASSERT_DOUBLE_NOT_WITHIN(0.1, 1.0, 2.0); }
void test_PASS_double_greater_than(void)     { TEST_ASSERT_GREATER_THAN_DOUBLE(1.0, 2.0); }
void test_PASS_double_less_or_equal(void)    { TEST_ASSERT_LESS_OR_EQUAL_DOUBLE(2.0, 2.0); }
void test_FAIL_double_not_within(void)       { TEST_ASSERT_DOUBLE_NOT_WITHIN(1.0, 1.0, 1.5); }
void test_FAIL_double_greater_than(void)     { TEST_ASSERT_GREATER_THAN_DOUBLE(2.0, 1.0); }
void test_FAIL_double_less_than(void)        { TEST_ASSERT_LESS_THAN_DOUBLE(1.0, 2.0); }
void test_PASS_double_not_equal(void)        { TEST_ASSERT_NOT_EQUAL_DOUBLE(1.0, 2.0); }
void test_FAIL_double_not_equal(void)        { TEST_ASSERT_NOT_EQUAL_DOUBLE(1.0, 1.0); }
void test_FAIL_double_less_message(void)     { TEST_ASSERT_LESS_THAN_DOUBLE_MESSAGE(1.0, 2.0, "with message"); }
#endif
