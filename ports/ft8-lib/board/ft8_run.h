// Portable FT8 runner around third-party/ft8_lib: the same file is built for the Mac and for the LP-AM13E230.
// Configuration (set with -D at build time): FT8R_RATE (Hz), FT8R_FMIN, FT8R_FMAX (Hz), FT8R_TOSR, FT8R_FOSR.
#ifndef FT8_RUN_H
#define FT8_RUN_H
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FT8R_MAX_DECODED 50
#define FT8R_TEXT_LEN 40

typedef struct {
    float freq_hz;
    float time_s;
    int16_t score;
    char text[FT8R_TEXT_LEN];
} ft8r_result_t;

typedef struct {
    int rate, block_size, subblock_size, nfft, min_bin, max_bin, num_bins, max_blocks, time_osr, freq_osr;
    uint32_t waterfall_bytes;
    float fmin, fmax;
} ft8r_info_t;

bool ft8r_init(void);                          // allocates the monitor (window, FFT tables, waterfall) once
void ft8r_info(ft8r_info_t* out);
void ft8r_slot_begin(void);                    // empties the waterfall and the callsign table
void ft8r_block(const int16_t* samples);       // one symbol period of samples (block_size), int16 full scale = 1.0
int ft8r_find(void);                           // candidate search; returns the number of candidates
int ft8r_decode(void);                         // LDPC decode of the candidates; returns the number of distinct messages
const ft8r_result_t* ft8r_result(int i);
int ft8r_num_blocks(void);
bool ft8r_encode(const char* text, uint8_t tones[79]);   // text message to the 79 FSK tone numbers (0 to 7)

#ifdef __cplusplus
}
#endif
#endif
