/* Sensor-fusion benchmark on the Mac: the reference output for every board. SPDX-License-Identifier: BSD-3-Clause
 *   fb_host [trace file]   prints one JSON line; the trace file gets four 32-bit words per update (9-axis, then 6-axis). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fb_core.h"

static float bits_to_float(uint32_t u) {
    float f;
    memcpy(&f, &u, sizeof f);
    return f;
}

int main(int argc, char **argv) {
    const uint32_t rows = fb_table_rows();
    uint32_t *trace = malloc(sizeof(uint32_t) * 4u * rows);
    fb_result_t r9, r6, re;
    double worst = 0.0;
    FILE *f = argc > 1 ? fopen(argv[1], "wb") : NULL;
    uint32_t i;

    if (!trace) {
        return 2;
    }
    fb_run(FB_MODE_9AXIS | FB_SUM, rows, &r9, trace);
    for (i = 0; i < rows; i++) {
        double n = 0.0;
        int k;
        for (k = 0; k < 4; k++) {
            const double v = bits_to_float(trace[i * 4u + (uint32_t) k]);
            n += v * v;
        }
        n = fabs(sqrt(n) - 1.0);
        if (n > worst) {
            worst = n;
        }
    }
    if (f) {
        fwrite(trace, sizeof(uint32_t), 4u * rows, f);
    }
    fb_run(FB_MODE_6AXIS | FB_SUM, rows, &r6, trace);
    if (f) {
        fwrite(trace, sizeof(uint32_t), 4u * rows, f);
        fclose(f);
    }
    fb_run(FB_MODE_EMPTY, rows, &re, NULL);
    printf("{\"rows\": %u, \"state_bytes\": %u, \"sum9\": \"%08x\", \"q9\": [\"%08x\", \"%08x\", \"%08x\", \"%08x\"], "
           "\"sum6\": \"%08x\", \"q6\": [\"%08x\", \"%08x\", \"%08x\", \"%08x\"], \"sink\": \"%08x\", "
           "\"worst_norm_error_9axis\": %.3g}\n",
           (unsigned) rows, (unsigned) fb_state_bytes(), (unsigned) r9.checksum, (unsigned) r9.q[0], (unsigned) r9.q[1],
           (unsigned) r9.q[2], (unsigned) r9.q[3], (unsigned) r6.checksum, (unsigned) r6.q[0], (unsigned) r6.q[1],
           (unsigned) r6.q[2], (unsigned) r6.q[3], (unsigned) re.sink, worst);
    free(trace);
    return 0;
}
