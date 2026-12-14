/* Host driver for dd_gate_samples.c: reads "t_ms x_mg y_mg z_mg" lines on stdin, prints "EV t_ms class freefall_ms peak_g" per gate event, then "CAL ox oy oz mag". Argument: height in tenths of an inch. */
#include <stdio.h>
#include <stdlib.h>
#include "dd_gate_samples.h"
int main(int argc, char **argv) {
    static ddg_t g; unsigned long t; long x, y, z; uint16_t h = argc > 1 ? (uint16_t)atoi(argv[1]) : 100;
    ddg_init(&g, h);
    while (scanf("%lu %ld %ld %ld", &t, &x, &y, &z) == 4) ddg_sample(&g, (uint32_t)t, (int32_t)x, (int32_t)y, (int32_t)z);
    for (int i = 0; i < g.n_ev; i++) printf("EV %u %u %u %u\n", g.ev[i].t_ms, g.ev[i].cls, g.ev[i].freefall_ms, g.ev[i].peak_g);
    printf("CAL %d %d %d %u\n", g.off[0], g.off[1], g.off[2], g.rest_mag_mg);
    return 0;
}
