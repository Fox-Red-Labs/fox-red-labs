/* Bench-only capture build (never the product build): raw 3-axis windows from both sensors at the stage w rates, framed with a CRC.
 * Rates: ADXL371 2560 Hz, ADXL366 100 Hz. Frame: A5 5A, type u8, length u16 LE,
 * payload, CRC-16/CCITT-FALSE over type..payload (LE). Payload integers are little endian.
 *   1 HEADER  fmt u8(1), record u32, kind u8, height_in10 u16 (inches x10), odr371 u16, odr366 u16, range371 u16 g, range366 u16 g,
 *             mg_per_lsb371 u16, mg_per_lsb366 u16, trig_height_in10 u16 (the unit's stored trigger setting), fw u32
 *   2 S371/3 S366  seq u32, t0_us u32, n u8, flags u8 (bit0 saturated, bit1 overflow), then n x (x,y,z) i16
 *   4 EVENT   t_ms u32, device_said u8 (0 none, 1 hit, 2 drop), freefall_ms u16, peak_g_x10 u16
 *   5 END     record u32, samples371 u32, samples366 u32
 * Sensors here are simulated: the board has no ADXL part on the bench (README.md). Sensitivities are assumptions to confirm
 * on the evaluation boards (ADXL371 100 mg/LSB, ADXL366 1 mg/LSB at +-8 g). */
#ifndef DD_CAPTURE_H
#define DD_CAPTURE_H
#include <stdint.h>
#include <stddef.h>
#define DDC_ODR371 2560u
#define DDC_ODR366 100u
#define DDC_MG371 100u
#define DDC_MAX_IN10 4000u        /* 400 in: largest height accepted (peak and time arithmetic stay inside 32 bits) */
#define DDC_MG366 1u
enum { DDC_STILL = 0, DDC_CARRY, DDC_DROP, DDC_SETDOWN, DDC_TIPOVER, DDC_KINDS };
typedef struct { int16_t x, y, z; } ddc_s3;
typedef struct { uint32_t rng; int kind; uint32_t height_in10; uint32_t record; uint32_t ff_us, hit_us; } ddc_sim_t;
uint16_t ddc_crc16(const uint8_t *p, size_t n);
size_t ddc_frame(uint8_t *out, uint8_t type, const uint8_t *pl, uint16_t n);
void ddc_sim_start(ddc_sim_t *s, int kind, uint32_t height_in10, uint32_t record);
ddc_s3 ddc_sim_371(ddc_sim_t *s, uint32_t i, uint8_t *flags);    /* sample i at 2560 Hz */
ddc_s3 ddc_sim_366(ddc_sim_t *s, uint32_t i, uint8_t *flags);    /* sample i at 100 Hz */
uint32_t ddc_window_ms(const ddc_sim_t *s);                      /* record length */
/* Stream a whole record (returns 0 and sends nothing for a kind or height outside 0..400 in, or a drop of height 0) through put(): header, interleaved sample frames, event, end. Returns bytes written. */
/* Parse 'CAP <kind> <height x10 in> <record>': exactly three decimal numbers of at most 9 digits each (no wrap), nothing after them. Returns 1 and the values, or 0. */
int ddc_parse_cap(const char *line, int *kind, uint32_t *h_in10, uint32_t *record);
typedef void (*ddc_put_t)(const uint8_t *p, size_t n, void *ctx);
size_t ddc_record(int kind, uint32_t height_in10, uint32_t record, uint32_t trig_in10, ddc_put_t put, void *ctx);
#endif
