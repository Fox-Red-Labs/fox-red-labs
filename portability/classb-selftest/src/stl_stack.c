#include "stl.h"
#define PAT 0xCCCCCCCCu
void stl_stack_paint(uint32_t *b, uint32_t n) { for (uint32_t i = 0; i < n; i++) b[i] = PAT; }
stl_status_t stl_stack_check(const uint32_t *b, uint32_t n) { for (uint32_t i = 0; i < n; i++) if (b[i] != PAT) return STL_FAIL; return STL_PASS; }
