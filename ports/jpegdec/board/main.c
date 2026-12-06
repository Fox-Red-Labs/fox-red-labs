/* JPEGDEC on the LP-MSPM0L2228: a serial command loop around one decode at a time. The pictures are arrays in flash; the draw callback keeps nothing.
   Commands (one line each, answered by one line):
     I                      -> I jpegdec ... : sizes, stack, clock facts
     N                      -> N <count> then one L line per image
     D <img> <opts> <pix> <crc>   -> decode image <img> with JPEGDEC options <opts> and pixel type <pix>; crc=1 folds the pixels into a CRC, crc=0 only counts (the timed run)
     C <ms>                 -> wait <ms> of the board's own clock, then answer (the host times it against the Mac's clock)
*/
#include <stdint.h>
#include <string.h>
#include "board.h"
#include "jd_core.h"
#include "jd_images.h"

uint32_t jd_now(void) { return board_ticks(); }

static void puts_(const char *s) { while (*s) board_putc((uint8_t) *s++); }
static void putu(uint32_t v) { char b[12]; int n = 0; do { b[n++] = (char) ('0' + v % 10); v /= 10; } while (v); while (n) board_putc((uint8_t) b[--n]); }
static void puth(uint32_t v) { for (int s = 28; s >= 0; s -= 4) board_putc((uint8_t) "0123456789abcdef"[(v >> s) & 15]); }
static void putk(const char *k, uint32_t v) { board_putc(' '); puts_(k); board_putc('='); putu(v); }

static int next_num(const char **p)
{
    while (**p == ' ') (*p)++;
    int v = 0, ok = 0;
    while (**p >= '0' && **p <= '9') { v = v * 10 + (**p - '0'); (*p)++; ok = 1; }
    return ok ? v : -1;
}

static void cmd_decode(const char *p)
{
    while (*p == ' ') p++;
    const char *e = p; while (*e && *e != ' ') e++;
    int i = -1;
    for (int k = 0; k < N_IMAGES; k++) if (strlen(gImages[k].name) == (size_t) (e - p) && !strncmp(gImages[k].name, p, (size_t) (e - p))) i = k;
    p = e;
    int opts = next_num(&p), pix = next_num(&p), crc = next_num(&p);
    if (i < 0 || opts < 0 || pix < 0 || crc < 0) { puts_("E bad command\r\n"); return; }
    board_stack_paint();                 /* paints below the current stack pointer: the decode's high-water mark is read after it */
    jd_result r;
    jd_run(gImages[i].data, gImages[i].len, opts, pix, crc, &r);
    puts_("R "); puts_(gImages[i].name);
    putk("opts", (uint32_t) opts); putk("pix", (uint32_t) pix);
    puts_(" open="); putu((uint32_t) r.open_rc); board_putc('/'); putu((uint32_t) r.open_err);
    putk("rc", (uint32_t) r.rc); putk("err", (uint32_t) r.err); putk("w", (uint32_t) r.w); putk("h", (uint32_t) r.h);
    putk("type", (uint32_t) r.type); putk("bpp", (uint32_t) r.bpp);
    puts_(" sub="); board_putc("0123456789abcdef"[(r.sub >> 4) & 15]); board_putc("0123456789abcdef"[r.sub & 15]);
    putk("pixels", r.pixels); putk("bytes", r.bytes);
    puts_(" crc="); puth(r.crc);
    putk("calls", r.calls); putk("ticks", r.ticks); putk("stack_free", board_stack_free());
    puts_("\r\n");
}

int main(void)
{
    char line[64]; int n = 0;
    board_init();
    board_stack_paint();
    puts_("READY jpegdec"); putk("ms", board_millis()); puts_("\r\n");
    for (;;) {
        int c = board_getc();
        if (c < 0) continue;
        if (c == '\r' || c == '\n') {
            line[n] = 0; n = 0;
            if (!line[0]) continue;
            if (line[0] == 'I') {
                puts_("I jpegdec"); putk("state_bytes", (uint32_t) jd_state_bytes()); putk("images", N_IMAGES); putk("stack_free", board_stack_free()); puts_("\r\n");
            } else if (line[0] == 'N') {
                puts_("N"); putk("count", N_IMAGES); puts_("\r\n");
                for (int k = 0; k < N_IMAGES; k++) { puts_("L "); puts_(gImages[k].name); putk("len", (uint32_t) gImages[k].len); puts_("\r\n"); }
            } else if (line[0] == 'D') {
                cmd_decode(line + 1);
            } else if (line[0] == 'C') {
                const char *p = line + 1; int ms = next_num(&p);
                uint32_t t0 = board_ticks(); uint32_t want = (uint32_t) ms * 32000u;
                while (board_ticks() - t0 < want) { }
                puts_("C"); putk("ms", (uint32_t) ms); putk("ticks", board_ticks() - t0); puts_("\r\n");
            } else puts_("E unknown\r\n");
        } else if (n < (int) sizeof line - 1) line[n++] = (char) c;
    }
}
