/* The PCM entry of the sound-level core: what ns_process() does after its first (PDM) stage. A file of its own, so that a PDM build's code does not move. */
#include "ns.h"

#define NS_PCM_BLOCK 96

unsigned ns_process_pcm96k(ns_t *s, const int32_t *pcm96k, size_t n)
{
#ifdef NS_FLOAT
    float b[NS_PCM_BLOCK / 2 + 1];
#else
    int32_t b[NS_PCM_BLOCK / 2 + 1];
#endif
    unsigned made = 0;
    while (n) {
        size_t take = n > NS_PCM_BLOCK ? NS_PCM_BLOCK : n;
        size_t n48 = ns_stage_fir(s, pcm96k, take, b);
        ns_stage_aw(s, b, n48);
        made += ns_stage_level(s, b, n48);
        pcm96k += take; n -= take;
    }
    return made;
}
