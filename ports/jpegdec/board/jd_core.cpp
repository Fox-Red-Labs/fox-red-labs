#include <string.h>
#include "JPEGDEC.h"
#include "jd_core.h"

static JPEGDEC gJpeg;            /* the decoder's whole state lives here, in static RAM */
static jd_result *gR;
static int gCrcOn;
#ifdef JD_HOST
void (*jd_tap)(JPEGDRAW *) = 0;   /* Mac build only: lets the host script rebuild the whole picture for the comparison with Pillow */
#endif

static uint32_t crc_update(uint32_t c, const uint8_t *p, uint32_t n)   /* CRC-32, nibble table: small and the same on both sides */
{
    static const uint32_t t[16] = { 0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
                                    0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C, 0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C };
    while (n--) { c ^= *p++; c = (c >> 4) ^ t[c & 15]; c = (c >> 4) ^ t[c & 15]; }
    return c;
}

static int draw(JPEGDRAW *d)
{
    gR->calls++;
#ifdef JD_HOST
    if (jd_tap) jd_tap(d);
#endif
    gR->pixels += (uint32_t) (d->iWidthUsed * d->iHeight);
    if (gCrcOn) {
        const int bpp = d->iBpp >= 8 ? d->iBpp / 8 : 1;
        const uint8_t *row = (const uint8_t *) d->pPixels;
        uint32_t c = gR->crc;
        for (int y = 0; y < d->iHeight; y++) {
            c = crc_update(c, row, (uint32_t) (d->iWidthUsed * bpp));
            gR->bytes += (uint32_t) (d->iWidthUsed * bpp);
            row += d->iWidth * bpp;
        }
        gR->crc = c;
    }
    return 1;
}

int jd_state_bytes(void) { return (int) sizeof(JPEGDEC); }

void jd_run(const uint8_t *data, int len, int opts, int pix, int crc_on, jd_result *r)
{
    memset(r, 0, sizeof *r);
    gR = r; gCrcOn = crc_on; r->crc = 0xFFFFFFFFu;
    r->open_rc = gJpeg.openFLASH(data, len, draw);
    r->open_err = gJpeg.getLastError();
    if (!r->open_rc) { r->crc = ~r->crc; return; }
    gJpeg.setPixelType(pix);
    r->w = gJpeg.getWidth(); r->h = gJpeg.getHeight(); r->type = gJpeg.getJPEGType(); r->bpp = gJpeg.getBpp(); r->sub = gJpeg.getSubSample();
    uint32_t t0 = jd_now();
    r->rc = gJpeg.decode(0, 0, opts);
    r->ticks = jd_now() - t0;
    r->err = gJpeg.getLastError();
    gJpeg.close();
    r->crc = ~r->crc;
}
