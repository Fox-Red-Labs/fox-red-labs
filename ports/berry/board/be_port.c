/* Berry's port file for the LP-MSPM0L2228: console on the UART, no file system.
   Replaces default/be_port.c. The one "file" is the stream "uart:", which the test driver uses to load a script of any length
   without holding it in RAM: each read asks the host for the next chunk (see main.c). */
#include "berry.h"
#include "be_mem.h"
#include "be_sys.h"
#include "board.h"
#include "frl_stream.h"

BERRY_API void be_writebuffer(const char *buffer, size_t length)
{
    while (length--) { if (*buffer == '\n') board_putc('\r'); board_putc((uint8_t) *buffer++); }
}

BERRY_API char *be_readstring(char *buffer, size_t size)
{
    size_t n = 0;                                   /* input(): one line, no editing */
    while (n + 1 < size) { int c = board_getc_wait(); if (c == '\r' || c == '\n') break; buffer[n++] = (char) c; }
    buffer[n] = 0;
    return buffer;
}

uint32_t gStreamLeft;                               /* bytes of the script the host has still to send */

void *be_fopen(const char *filename, const char *modes)
{
    (void) modes;
    return (filename[0] == 'u' && filename[1] == 'a' && filename[2] == 'r' && filename[3] == 't' && filename[4] == ':') ? (void *) &gStreamLeft : 0;
}
int be_fclose(void *hfile) { (void) hfile; return 0; }
size_t be_fwrite(void *hfile, const void *buffer, size_t length) { (void) hfile; be_writebuffer(buffer, length); return length; }
size_t be_fread(void *hfile, void *buffer, size_t length)
{
    (void) hfile;
    uint32_t n = gStreamLeft < length ? gStreamLeft : (uint32_t) length;
    if (!n) return 0;
    /* ask the host for exactly n bytes: byte 0x12, the count, newline */
    board_putc(0x12);
    char t[12]; int k = 0; uint32_t v = n;
    do { t[k++] = (char) ('0' + v % 10); v /= 10; } while (v);
    while (k) board_putc((uint8_t) t[--k]);
    board_putc('\n');
    uint8_t *d = buffer;
    for (uint32_t i = 0; i < n; i++) d[i] = (uint8_t) board_getc_wait();
    gStreamLeft -= n;
    return n;
}
char *be_fgets(void *hfile, void *buffer, int size) { (void) hfile; (void) buffer; (void) size; return 0; }
int be_fseek(void *hfile, long offset) { (void) hfile; (void) offset; return -1; }
long int be_ftell(void *hfile) { (void) hfile; return 0; }
long int be_fflush(void *hfile) { (void) hfile; return 0; }
size_t be_fsize(void *hfile) { (void) hfile; return 0; }

/* The base library's open() lives in be_filelib.c, which this port leaves out: there is no file system. */
#include "be_object.h"
int be_nfunc_open(bvm *vm)
{
    be_raise(vm, "io_error", "no file system on this board");
    return 0;
}
