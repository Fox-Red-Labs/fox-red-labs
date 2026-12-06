// One runner around libspeex, shared by the chip image and the Mac reference.
#ifndef SPEEX_RUN_H
#define SPEEX_RUN_H
#include <stdint.h>
typedef struct { int wb, quality, complexity, vbr; } spxr_cfg_t;
typedef struct { int frame; int enc_bytes, dec_bytes, heap_now, heap_peak; } spxr_info_t;
int spxr_open(const spxr_cfg_t *c, spxr_info_t *info);   // frees any earlier codec; 0 on success
int spxr_encode(const int16_t *in, uint8_t *out, int maxout);   // one frame in, packet bytes out (0 on error)
int spxr_decode(const uint8_t *pkt, int n, int16_t *out);       // 0 on success
int spxr_heap_now(void), spxr_heap_peak(void);
#endif
