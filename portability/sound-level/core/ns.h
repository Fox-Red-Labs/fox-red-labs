/*
 * Noise sensor DSP core: 1-bit PDM at 2.304 MHz in, A-weighted level in dB out.
 * Portable C99, no library calls except log10f once per level window.
 *
 * Build one arithmetic variant:
 *   -DNS_FLOAT   single-precision float after the first stage (cores with an FPU)
 *   -DNS_FIXED   integer only, 16 x 16 bit multiplies: Q14 folded FIR, A-weighting as six
 *                first-order sections (cores without an FPU or a 64-bit multiply)
 *
 * PDM bytes are MSB first, the order an SPI or I2S receiver hands them over.
 * Feed whole multiples of NS_PDM_HOP bytes (3 bytes = 24 PDM bits = one 96 kHz sample); the result
 * does not depend on how the stream is cut into calls. Fixed build: NS_WINDOW at most 16383.
 */
#ifndef NS_H
#define NS_H
#include <stddef.h>
#include <stdint.h>
#include "ns_coefs.h"

#if !defined(NS_FLOAT) && !defined(NS_FIXED)
#error "define NS_FLOAT or NS_FIXED"
#endif

#define NS_PDM_HOP 3                     /* bytes per first-stage output */
#define NS_CIC_BYTES 12                  /* 96 taps */
#ifndef NS_WINDOW
#define NS_WINDOW 6000                   /* 48 kHz samples per level: 125 ms */
#endif
/* dB SPL = dB re full scale + NS_CAL_DB. 120 fits a microphone of -26 dBFS at 94 dB SPL. */
#ifndef NS_CAL_DB
#define NS_CAL_DB 120.0f
#endif

typedef struct {
    int32_t lut[NS_CIC_BYTES][256];      /* first-stage byte tables, 12 kB, built at init */
    uint8_t carry[NS_CIC_BYTES - NS_PDM_HOP];
#ifdef NS_FLOAT
    float fir[NS_FIR_TAPS];
    float z[3][2];
    float sumsq;
#else
    int16_t fir[NS_FIR_TAPS - 1];        /* last 32 samples at 96 kHz */
    int32_t x1[6], y1[6];                /* four high-pass and two low-pass first-order sections */
    uint64_t sumsq;
#endif
    uint8_t fir_pos, phase;
    uint32_t n;
    int16_t level_cdb;                   /* last level, 0.1 dB(A) SPL steps */
    uint32_t levels;                     /* count of levels produced */
} ns_t;

void ns_init(ns_t *s);
/* nbytes must be a multiple of NS_PDM_HOP. Returns the number of new levels produced. */
unsigned ns_process(ns_t *s, const uint8_t *pdm, size_t nbytes);

/* For a microphone that already gives samples (analog with an ADC, or I2S): n samples at 96 kHz, full scale +-NS_CIC_GAIN
 * (a 16-bit sample x at full scale 32768 is x * (NS_CIC_GAIN / 32768)). Skips the PDM stage; in core/ns_pcm.c. Any n: the result does not
 * depend on how the stream is cut into calls. Returns the number of new levels. */
unsigned ns_process_pcm96k(ns_t *s, const int32_t *pcm96k, size_t n);

/* Stage entry points, exposed so a bench can time each stage alone. */
size_t ns_stage_cic(ns_t *s, const uint8_t *pdm, size_t nbytes, int32_t *out96k);
#ifdef NS_FLOAT
size_t ns_stage_fir(ns_t *s, const int32_t *in96k, size_t n, float *out48k);
void ns_stage_aw(ns_t *s, float *buf, size_t n);
unsigned ns_stage_level(ns_t *s, const float *buf, size_t n);
#else
size_t ns_stage_fir(ns_t *s, const int32_t *in96k, size_t n, int32_t *out48k);
void ns_stage_aw(ns_t *s, int32_t *buf, size_t n);
unsigned ns_stage_level(ns_t *s, const int32_t *buf, size_t n);
#endif
#endif
