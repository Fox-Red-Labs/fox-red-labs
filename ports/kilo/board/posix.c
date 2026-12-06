/* The POSIX calls Kilo makes, for a board with one UART and no file system.
     terminal  read(0) and write(1) are the UART; read waits up to 100 ms and then returns 0, as Kilo's raw mode asks (VMIN 0, VTIME 1)
     window    ioctl fails, so Kilo asks the terminal for the cursor position (ESC [ 6 n) and finds the size itself
     file      one file in RAM (FILE_BYTES); open, ftruncate, write and read go to it; it survives the editor's exit and restart but not a reset
   A byte 0x00 on the UART is not a key: the proof scripts use it to start a one-line debug command (see README, "Debug commands").
   Kilo never sends or reads a NUL as a key. */
#include <stdarg.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <time.h>
#include <setjmp.h>
#include "board.h"
#include "frl_heap.h"
#include "kilo_port.h"

#ifndef FILE_BYTES
#define FILE_BYTES 4096
#endif
#ifndef BAUD
#define BAUD 115200
#endif
#define RAMFD 3

jmp_buf gRestart;
extern unsigned gOomRefused;
static char gFile[FILE_BYTES];
static unsigned gFileLen, gReadPos;
static int gFileExists;
static void (*gAtExit)(void);

/* ---- timing: every screen write is timed with the 32 MHz SysTick; the key time is when the last byte of the key was read ---- */
typedef struct { uint32_t n, sumF, maxF, sumE, maxE, sumB, maxB; } tstat;
static tstat gTs;
static uint32_t gTkey; static int gTkeyValid;
static uint32_t gReadyMs, gStartMs;
void kilo_mark_start(void) { gStartMs = board_millis(); gReadyMs = 0; }

static void tput(const char *s) { while (*s) board_putc((uint8_t) *s++); }
static void tnum(unsigned long v) { char b[12]; int i = 0; if (!v) b[i++] = '0'; while (v) { b[i++] = (char) ('0' + v % 10); v /= 10; } while (i) board_putc((uint8_t) b[--i]); }
static void thead(char c) { board_putc(0); board_putc((uint8_t) c); }
static void tsp(unsigned long v) { board_putc(' '); tnum(v); }

ssize_t kilo_write(int fd, const void *buf, size_t n)
{
    const uint8_t *p = buf;
    if (fd == RAMFD) {
        if (n > FILE_BYTES) { errno = ENOSPC; return -1; }
        memcpy(gFile, p, n); gFileLen = (unsigned) n; gFileExists = 1;
        return (ssize_t) n;
    }
    uint32_t t0 = board_ticks();
    for (size_t i = 0; i < n; i++) board_putc(p[i]);
    board_tx_flush();
    uint32_t t1 = board_ticks();
    if (gTkeyValid && n > 100) {                       /* a screen redraw that follows a key */
        uint32_t f = t0 - gTkey, e = t1 - gTkey;
        gTs.n++; gTs.sumF += f; gTs.sumE += e; gTs.sumB += (uint32_t) n;
        if (f > gTs.maxF) gTs.maxF = f;
        if (e > gTs.maxE) gTs.maxE = e;
        if (n > gTs.maxB) gTs.maxB = (uint32_t) n;
        gTkeyValid = 0;
    }
    if (!gReadyMs && n > 100) gReadyMs = board_millis() - gStartMs + 1;
    return (ssize_t) n;
}

/* ---- debug commands, started by a 0x00 byte and ended by a newline ---- */
static int rawget(unsigned ms)
{
    uint32_t t = board_millis();
    for (;;) { int c = board_getc(); if (c >= 0) return c; if (board_millis() - t > ms) return -1; }
}
static void hexout(const uint8_t *p, unsigned n)
{
    static const char H[] = "0123456789abcdef";
    for (unsigned i = 0; i < n; i++) { board_putc((uint8_t) H[p[i] >> 4]); board_putc((uint8_t) H[p[i] & 15]); }
}
static int hexval(int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }

static void debug_command(void)
{
    int cmd = rawget(1000);
    if (cmd != 'L') { for (;;) { int c = rawget(30); if (c < 0 || c == '\n') break; } }     /* take the rest of the line first */
    switch (cmd) {
    case 'V': thead('V'); tput(" kilo-port 1 baud="); tnum(BAUD); tput(" filecap="); tnum(FILE_BYTES); tput(" ready_ms="); tnum(gReadyMs); tput("\n"); break;
    case 'S': {
        frl_heap_info h; frl_heap_stats(&h);
        thead('S'); tsp(h.total); tsp(h.used); tsp(h.free_total); tsp(h.largest); tsp(h.min_free); tsp(h.fails); tsp(board_stack_free());
        tsp(gFileExists ? gFileLen : 0); tsp(FILE_BYTES); tsp(gOomRefused); tsp(gLoadTruncated); tput("\n"); break; }
    case 'D': {
        thead('D'); tsp(gFileExists ? gFileLen : 0); board_putc(' ');
        if (gFileExists) hexout((const uint8_t *) gFile, gFileLen);
        tput("\n"); break; }
    case 'L': {                                          /* \x00L<hex bytes>\n : replace the file (the editor sees it at its next start) */
        unsigned n = 0; int c, hi = -1, over = 0;
        while ((c = rawget(2000)) >= 0 && c != '\n') {
            int v = hexval(c); if (v < 0) continue;
            if (hi < 0) hi = v; else { if (n < FILE_BYTES) gFile[n++] = (char) (hi * 16 + v); else over = 1; hi = -1; }
        }
        gFileLen = n; gFileExists = 1;
        thead('L'); tsp(n); tsp(over); tput("\n"); break; }
    case 'M': thead('M'); tsp(board_millis()); tsp(board_ticks()); tput("\n"); break;
    case 'W': gFileExists = 0; gFileLen = 0; thead('W'); tput("\n"); break;
    case 'T':
        thead('T'); tsp(gTs.n); tsp(gTs.sumF); tsp(gTs.maxF); tsp(gTs.sumE); tsp(gTs.maxE); tsp(gTs.sumB); tsp(gTs.maxB); tput("\n"); break;
    case 'C': memset(&gTs, 0, sizeof gTs); gOomRefused = 0; thead('C'); tput("\n"); break;
    case 'X': thead('X'); tput("\n"); board_tx_flush(); longjmp(gRestart, 2);     /* restart the editor: empty heap, file re-read */
    case 'R': thead('R'); tput("\n"); board_reset(); break;
    default: thead('?'); tput("\n"); break;
    }
}

ssize_t kilo_read(int fd, void *buf, size_t n)
{
    (void) fd; (void) n;
    uint32_t t = board_millis();
    for (;;) {
        int c = board_getc();
        if (c == 0) { debug_command(); t = board_millis(); continue; }
        if (c >= 0) { *(uint8_t *) buf = (uint8_t) c; gTkey = board_ticks(); gTkeyValid = 1; return 1; }
        if (board_millis() - t >= 100) return 0;
    }
}

/* ---- the RAM file ---- */
int kilo_open(const char *path, int flags, ...) { (void) path; (void) flags; return RAMFD; }
int kilo_close(int fd) { (void) fd; return 0; }
int kilo_isatty(int fd) { (void) fd; return 1; }
int kilo_ftruncate(int fd, long len) { (void) fd; if (len > FILE_BYTES) { errno = ENOSPC; return -1; } return 0; }
FILE *kilo_fopen(const char *path, const char *mode)
{
    (void) path; (void) mode;
    if (!gFileExists) { errno = ENOENT; return NULL; }
    gReadPos = 0; return (FILE *) gFile;
}
int kilo_fclose(FILE *fp) { (void) fp; return 0; }
const char *kilo_file_next_line(size_t *len)
{
    if (gReadPos >= gFileLen) return NULL;
    const char *p = gFile + gReadPos;
    unsigned i = gReadPos;
    while (i < gFileLen && gFile[i] != '\n') i++;
    if (i < gFileLen) i++;                              /* keep the newline: Kilo strips it itself */
    *len = i - gReadPos; gReadPos = i;
    return p;
}

/* ---- messages: Kilo's error paths use stderr and printf, which in TI's C library go to the debugger's console and fault without one; send them to the UART as plain lines ---- */
#include <stdarg.h>
int kilo_printf(const char *fmt, ...)
{
    char b[96]; va_list ap; va_start(ap, fmt); int n = vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    tput(b); return n;
}
int kilo_fprintf(FILE *fp, const char *fmt, ...)
{
    char b[96]; va_list ap; (void) fp; va_start(ap, fmt); int n = vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    tput(b); return n;
}
void kilo_perror(const char *msg) { tput(msg); tput(": "); tput(strerror(errno)); tput("\r\n"); }

/* ---- terminal and process stubs ---- */
int kilo_ioctl(int fd, unsigned long req, ...) { (void) fd; (void) req; errno = ENOTTY; return -1; }
int kilo_tcgetattr(int fd, void *t) { (void) fd; memset(t, 0, 36); return 0; }
int kilo_tcsetattr(int fd, int act, const void *t) { (void) fd; (void) act; (void) t; return 0; }
time_t kilo_time(time_t *t) { time_t s = (time_t) (board_millis() / 1000u); if (t) *t = s; return s; }
void *kilo_signal(int sig, void (*fn)(int)) { (void) sig; (void) fn; return 0; }
int kilo_atexit(void (*fn)(void)) { gAtExit = fn; return 0; }
void kilo_exit(int status)
{
    if (gAtExit) gAtExit();
    thead('Q'); tsp((unsigned) status); tput("\n");
    board_tx_flush();
    longjmp(gRestart, 1);
}
