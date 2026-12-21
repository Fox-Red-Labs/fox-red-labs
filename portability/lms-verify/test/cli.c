/* Host program for the tests: lms_cli <pub> <msg> <sig> prints 1 or 0. With "flip", tries every bit of the three and two wrong lengths; prints how many were accepted. */
#include <stdio.h>
#include <string.h>
#include "../lms_verify.h"
static lms_byte b[3][70000]; static uint32_t n[3];
static int v(void) { lms_part m[2]; uint32_t k = n[1] / 3; m[0].p = b[1]; m[0].n = k; m[1].p = b[1] + k; m[1].n = n[1] - k; return n[0] == LMS_PUB_LEN && lms_hss_verify(b[0], b[2], n[2], m, 2); }
int main(int c, char **a) {
    int i; unsigned long bad = 0, tried = 0; uint32_t j;
    for (i = 0; i < 3; i++) { FILE *f = fopen(a[1 + i], "rb"); if (!f) return 2; n[i] = (uint32_t)fread(b[i], 1, sizeof b[i], f); fclose(f); }
    if (c < 5) { printf("%d\n", v()); return 0; }
    if (!v()) { puts("not valid to begin with"); return 1; }
    for (i = 0; i < 3; i++) for (j = 0; j < 8 * n[i]; j++) { b[i][j >> 3] ^= 1u << (j & 7); tried++; bad += (unsigned long)v(); b[i][j >> 3] ^= 1u << (j & 7); }
    n[2]--; tried++; bad += (unsigned long)v(); n[2] += 2; tried++; bad += (unsigned long)v();     /* one byte short, one byte long */
    printf("tried %lu accepted %lu\n", tried, bad); return bad != 0;
}
