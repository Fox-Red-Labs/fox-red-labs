/* TI's C library has no usable strcasecmp for C++ (its strings.h does not compile as C++); board.c supplies it. */
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
int strcasecmp(const char *a, const char *b);
extern uint32_t frl_stack_floor;
#ifdef __cplusplus
}
#endif
