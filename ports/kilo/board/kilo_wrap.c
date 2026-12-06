/* Kilo compiled unchanged except for one added line (see README, "What changed in Kilo"): the system calls it makes are renamed
   to this port's versions with macros, then kilo.c is included. The memory check that the one added line calls is written here
   because it needs Kilo's own editor state. */
#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
#include <errno.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/time.h>
#include <unistd.h>
#include <stdarg.h>
#include <fcntl.h>
#include <signal.h>
#include <termios.h>
#include "kilo_port.h"
#include "frl_heap.h"

#define SIGWINCH 28
#define main kilo_main
#define exit kilo_exit
#define atexit kilo_atexit
#define time kilo_time
#define signal kilo_signal
#define read kilo_read
#define write kilo_write
#define open kilo_open
#define close kilo_close
#define isatty kilo_isatty
#define ftruncate kilo_ftruncate
#define ioctl kilo_ioctl
#define tcgetattr kilo_tcgetattr
#define tcsetattr kilo_tcsetattr
#define fopen kilo_fopen
#define fclose kilo_fclose
#define getline kilo_getline
#define malloc frl_malloc
#define realloc frl_realloc
#define free frl_free
#define perror kilo_perror
#define printf kilo_printf
#define fprintf kilo_fprintf

#include "kilo.c"

#undef malloc
#undef realloc
#undef free
#undef time

/* ---- the port's memory check: Kilo does not test what malloc returns, so a key that could need more heap than is left is refused ---- */
int gLoadTruncated;
unsigned gOomRefused;

/* Kilo builds each redraw in one buffer that it grows with realloc: keep room for two copies of a full screen */
static unsigned screen_reserve(void) { return 2u * ((unsigned) (E.screenrows + 2) * ((unsigned) E.screencols + 12u) + 256u); }

static unsigned rowsz(int i) { return (i >= 0 && i < E.numrows) ? (unsigned) E.row[i].size : 0; }

int kilo_mem_ok(int c)
{
    frl_heap_info h; frl_heap_stats(&h);
    int fr = E.rowoff + E.cy;
    unsigned need;
    switch (c) {
    case CTRL_Q: case CTRL_C: case CTRL_L: case ESC:
    case ARROW_UP: case ARROW_DOWN: case ARROW_LEFT: case ARROW_RIGHT: case PAGE_UP: case PAGE_DOWN:
        return 1;
    case CTRL_S: {
        unsigned t = 16;
        if (gLoadTruncated) { editorSetStatusMessage("Not saved: the file was too big to load whole"); gOomRefused++; return 0; }
        for (int i = 0; i < E.numrows; i++) t += (unsigned) E.row[i].size + 1;
        need = t + 8; break; }
    case CTRL_F: {
        unsigned m = 0;
        for (int i = 0; i < E.numrows; i++) if ((unsigned) E.row[i].rsize > m) m = (unsigned) E.row[i].rsize;
        need = m + 64; break; }
    case ENTER: {                                    /* a new row: the row table may grow, and this row is rebuilt */
        unsigned grow = (unsigned) sizeof(erow) * (unsigned) (E.numrows + 1);
        need = (grow <= frl_block_size(E.row) ? 0u : grow) + 3u * (rowsz(fr) + 40u) + 64u;
        break; }
    case BACKSPACE: case CTRL_H: case DEL_KEY:
        if (E.coloff + E.cx > 0) return 1;           /* deleting inside a line only shrinks it */
        need = 3u * (rowsz(fr) + rowsz(fr - 1) + 40u) + 64u;      /* joining two lines */
        break;
    default: {                                       /* a character; below the last line it first makes a new row */
        unsigned grow = (unsigned) sizeof(erow) * (unsigned) (E.numrows + 1);
        need = 2u * (rowsz(fr) + 40u) + 64u;
        if (fr >= E.numrows && grow > frl_block_size(E.row)) need += grow;
        break; }
    }
    if (c != CTRL_S) need += screen_reserve();       /* a save frees its buffer before the redraw */
    if (h.largest >= need) return 1;
    gOomRefused++;
    editorSetStatusMessage(c == CTRL_S ? "Out of memory: can't save, delete some text" : "Out of memory: key ignored, delete text or save");
    return 0;
}

/* The file layer's reader (a RAM file, see posix.c): refuses to take a line when the heap could not hold the row for it. */
extern const char *kilo_file_next_line(size_t *len);
ssize_t kilo_getline(char **line, size_t *cap, FILE *fp)
{
    size_t n; (void) fp;
    const char *p = kilo_file_next_line(&n);
    if (!p) return -1;
    frl_heap_info h; frl_heap_stats(&h);
    if (h.largest < sizeof(erow) * (unsigned) (E.numrows + 2) + 3u * (n + 16u) + 256u + screen_reserve()) { gLoadTruncated = 1; return -1; }
    if (*cap < n + 1) {
        char *q = frl_realloc(*line, n + 1);
        if (!q) { gLoadTruncated = 1; return -1; }
        *line = q; *cap = n + 1;
    }
    memcpy(*line, p, n); (*line)[n] = 0;
    return (ssize_t) n;
}
