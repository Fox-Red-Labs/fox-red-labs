#ifndef MCUBOOT_ASSERT_H
#define MCUBOOT_ASSERT_H
#undef assert
extern void bl_fail(const char *why);
#define assert(x) do { if (!(x)) { bl_fail("assert"); } } while (0)
#endif
