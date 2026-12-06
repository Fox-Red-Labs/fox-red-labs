/* The smallest suite: one test, one assertion. Used to measure the framework alone. */
#include "unity.h"
void setUp(void) {}
void tearDown(void) {}
void test_one(void) { TEST_ASSERT_EQUAL_INT(1, 1); }
