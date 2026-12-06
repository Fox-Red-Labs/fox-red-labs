/* Shared by the board build and the Mac build: one decode of one image with one set of options, drawn into a callback that keeps nothing. */
#ifndef JD_CORE_H
#define JD_CORE_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    int rc, err;                 /* decode() result and getLastError() */
    int open_rc, open_err;       /* open result and error */
    int w, h, type, bpp, sub;    /* getWidth, getHeight, getJPEGType, getBpp, getSubSample (the image's, before scaling) */
    uint32_t pixels;             /* pixels the draw callback was handed (iWidthUsed * iHeight, summed) */
    uint32_t bytes;              /* bytes folded into the CRC */
    uint32_t crc;                /* CRC-32 of the pixel bytes in callback order, rows of iWidthUsed pixels */
    uint32_t calls;              /* draw callbacks */
    uint32_t ticks;              /* decode() only, in jd_now() units */
} jd_result;
/* opts: 0, 2, 4, 8 scale (JPEG_SCALE_*), plus 32 thumbnail, 64 luma only.  pix: JPEGDEC pixel type 0..3.  crc_on: 1 folds pixels into the CRC, 0 only counts them (the timed run). */
void jd_run(const uint8_t *data, int len, int opts, int pix, int crc_on, jd_result *r);
int jd_state_bytes(void);
uint32_t jd_now(void);           /* provided by the platform: free-running count */
#ifdef __cplusplus
}
#endif
#endif
