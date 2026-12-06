/* Mac reference for the board test: TinyMaix built from the same source with the same tm_port.h.
 * stdin: 784-byte images back to back (any number); stdout: per image the class and the ten output floats as hex bit patterns. */
#include <stdio.h>
#include <string.h>
#include "tinymaix.h"
#include "mnist_valid_q.h"
static uint8_t mbuf[MDL_BUF_LEN] __attribute__((aligned(8)));
int main(void)
{
    tm_mdl_t mdl; tm_mat_t in = {3, 28, 28, 1, {NULL}}, outs[1];
    if (tm_load(&mdl, mdl_data, mbuf, NULL, &in) != TM_OK) return 2;
    while (fread(mbuf, 1, 784, stdin) == 784) {
        tm_mat_t pix = {3, 28, 28, 1, {(mtype_t *)mbuf}};
        tm_preprocess(&mdl, TMPP_UINT2INT, &pix, &in);
        if (tm_run(&mdl, &in, outs) != TM_OK) return 3;
        const float *o = outs[0].dataf; int best = -1; float maxp = 0;
        for (int i = 0; i < 10; i++) if (o[i] > maxp) { best = i; maxp = o[i]; }
        printf("%d", best);
        for (int i = 0; i < 10; i++) { uint32_t b; memcpy(&b, &o[i], 4); printf(" %08x", b); }
        printf("\n");
    }
    return 0;
}
