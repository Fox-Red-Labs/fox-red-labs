/* Host test driver: reads lines "CAP <kind> <height_in10> <record>" on stdin and streams the record on stdout (the same core the board runs). */
#include <stdio.h>
#include <string.h>
#include "../capture/dd_capture.h"
static void put(const uint8_t *p, size_t n, void *c) { (void)c; fwrite(p, 1, n, stdout); fflush(stdout); }
int main(void) { char l[80]; while (fgets(l, sizeof l, stdin)) { unsigned k, h, r; if (sscanf(l, "CAP %u %u %u", &k, &h, &r) == 3 && !ddc_record((int)k, h, r, 100, put, 0)) { puts("ERR ARGS"); fflush(stdout); } else if (!strncmp(l, "QUIT", 4)) break; } return 0; }
