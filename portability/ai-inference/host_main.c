/* Host check for the room-occupancy models: runs each model's plain-C code on this computer over its 20 test windows and compares the
 * class and all four logits with the values the model's ONNX file gives (stored beside the windows). Prints one line a model.
 * Cycle counts do not exist here: only the answers are checked. Build and run with host_check.sh. */
#include <stdint.h>
#include <stdio.h>
#include "occ_cnn_500.h"
#include "occ_cnn_500/test_vectors.h"
#include "occ_cnn_2k.h"
#include "occ_cnn_2k/test_vectors.h"
#include "occ_cnn_8k.h"
#include "occ_cnn_8k/test_vectors.h"
#include "occ_cnn_30k.h"
#include "occ_cnn_30k/test_vectors.h"

#define CHECK(NAME)                                                                                           \
    do {                                                                                                      \
        int class_ok = 0, logits_ok = 0, q_ok = 0;                                                            \
        for (int v = 0; v < 20; v++) {                                                                        \
            int8_t lg[4], lg2[4], q[128];                                                                     \
            int c = NAME##_run(NAME##_test_x[v], lg);                                                         \
            class_ok += (c == NAME##_test_expected_class[v]);                                                 \
            int same = 1;                                                                                     \
            for (int k = 0; k < 4; k++) same &= (lg[k] == NAME##_test_expected_logits[v][k]);                 \
            logits_ok += same;                                                                                \
            NAME##_quantize_input(NAME##_test_x[v], q);                                                       \
            NAME##_run_q(q, lg2);                                                                             \
            int same2 = 1;                                                                                    \
            for (int k = 0; k < 4; k++) same2 &= (lg2[k] == lg[k]);                                           \
            q_ok += same2;                                                                                    \
        }                                                                                                     \
        printf("%-12s class %2d/20  all four logits %2d/20  run_q equals run %2d/20  %s\n", #NAME, class_ok, \
               logits_ok, q_ok, (class_ok == 20 && logits_ok == 20 && q_ok == 20) ? "ok" : "FAIL");          \
        bad += !(class_ok == 20 && logits_ok == 20 && q_ok == 20);                                            \
    } while (0)

int main(void)
{
    int bad = 0;
    CHECK(occ_cnn_500);
    CHECK(occ_cnn_2k);
    CHECK(occ_cnn_8k);
    CHECK(occ_cnn_30k);
    printf(bad ? "FAIL\n" : "OK: 4 models, 20 windows each, class and logits equal the stored values\n");
    return bad;
}
