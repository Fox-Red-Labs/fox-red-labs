/* Host test of the firmware's CAP line parser (ddc_parse_cap): no wrap for long numbers, nothing after the third number. */
#include <stdio.h>
#include "../capture/dd_capture.h"
static int fails;
static void expect(const char *l, int ok, int k, unsigned h, unsigned r) {
    int kk = -1; uint32_t hh = 0, rr = 0; int got = ddc_parse_cap(l, &kk, &hh, &rr);
    if (got != ok || (ok && (kk != k || hh != h || rr != r))) { printf("FAIL parse %s -> %d (%d %u %u)\n", l, got, kk, (unsigned)hh, (unsigned)rr); fails++; }
}
int main(void) {
    expect("CAP 2 120 7", 1, 2, 120, 7);
    expect("CAP 2 4294967416 1", 0, 0, 0, 0);       /* 10 digits: the old parser wrapped this to 120 */
    expect("CAP 2 99999999999 1", 0, 0, 0, 0);
    expect("CAP 2 120", 0, 0, 0, 0);
    expect("CAP 2 120 1 junk", 0, 0, 0, 0);
    expect("CAP x 120 1", 0, 0, 0, 0);
    expect("CAP 2 999999999 1", 1, 2, 999999999u, 1);
    if (!fails) puts("PARSE OK");
    return fails != 0;
}
