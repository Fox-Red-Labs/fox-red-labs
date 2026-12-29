/* Delay-and-sum beamformer, fixed point, for 4 channels (the default) or 2 (-DBF_CH=2). Each channel goes through a short
 * fractional-delay FIR (Q15 taps) that lines it up with the look direction, then they are averaged. No adaptation, no
 * null steering.
 * With 4 channels the taps have gain 1 and the output is the sum divided by 4. With 2 the taps have gain 0.5 and the output
 * is the sum: a half sample delay at gain 1 has sum |h| of up to 2.1, which would overflow the 32-bit accumulator. Portable C, no platform calls. */
#ifndef VOICEFE_BEAMFORMER_H
#define VOICEFE_BEAMFORMER_H
#include <stdint.h>
#ifndef BF_CH
#define BF_CH 4
#endif
#if BF_CH != 2 && BF_CH != 4
#error "BF_CH is 2 or 4"
#endif
#define BF_TAPS 16
#define BF_MAX_FRAME 160
typedef struct {
	int16_t hist[BF_CH][BF_TAPS - 1 + BF_MAX_FRAME];   /* per channel: last BF_TAPS-1 samples, then this frame */
	int16_t taps[BF_CH][BF_TAPS];                         /* Q15, reversed order not needed: y[n] = sum h[j] x[n-j] */
} bf_t;
void bf_init(bf_t *b, const int16_t taps[BF_CH][BF_TAPS]);
/* mic: n frames of BF_CH interleaved samples; out: n samples. n <= BF_MAX_FRAME. */
void bf_process(bf_t *b, const int16_t *mic, int16_t *out, int n);
#endif
