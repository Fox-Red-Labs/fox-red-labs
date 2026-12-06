/* libcanard build configuration (selected with -DCANARD_CONFIG_HEADER): keep its assertions, but report them on the console. */
#ifndef CANARD_CONFIG_H
#define CANARD_CONFIG_H
void app_assert_fail(int line);
#define CANARD_ASSERT(x) ((x) ? (void)0 : app_assert_fail(__LINE__))
#endif
