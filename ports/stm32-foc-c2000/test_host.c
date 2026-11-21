#include <stdio.h>
void foc_core_test(void);
void data(const char *name, long v) { printf("DATA|%s|%ld\n", name, v); }
int main(void) { foc_core_test(); return 0; }
