/* Berry on the LP-MSPM0L2228: a line-editing prompt on UART0 on top of Berry's own be_repl, and a small host protocol for the
   proof scripts. Bytes below 0x20 that start a line are the host protocol; a person typing never sends them.
     host -> board   \x01L<n> <name>\n  then n bytes, sent in the chunks the board asks for: run a script in a fresh VM
     host -> board   \x01H\n            heap and stack numbers
     board -> host   \x12<k>\n          "send me the next k bytes of the script"
     board -> host   \x01D <rc> <ms>\n  script finished (rc 0 = ran to the end), time spent
     board -> host   \x01H <total> <used> <free> <largest> <min free> <failed allocs> <stack bytes never used>\n */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "berry.h"
#include "be_repl.h"
#include "board.h"
#include "ti_msp_dl_config.h"
#include "frl_heap.h"
#include "frl_stream.h"

#define LINE_MAX 200
static char gLine[LINE_MAX];

static void out(const char *s) { be_writebuffer(s, strlen(s)); }

static void report_heap(void)
{
    frl_heap_info h; char b[120];
    frl_heap_stats(&h);
    snprintf(b, sizeof b, "\x01H %u %u %u %u %u %u %u %u\n", (unsigned) h.total, (unsigned) h.used, (unsigned) h.free_total, (unsigned) h.largest,
             (unsigned) h.min_free, (unsigned) h.fails, (unsigned) board_stack_free(), (unsigned) h.last_fail);
    out(b);
}

static void run_script(unsigned n, const char *name)
{
    char b[80];
    uint32_t t0 = board_millis();
    int rc = -1;
    gStreamLeft = n;
    bvm *v = be_vm_new();
    if (v) {
        rc = be_loadfile(v, name);
        if (rc == 0) rc = be_pcall(v, 0);
        if (rc != 0) be_dumpexcept(v);
        be_vm_delete(v);
    }
    while (gStreamLeft) { (void) 0; break; }          /* the host stops sending when the board stops asking */
    snprintf(b, sizeof b, "\x01" "D %d %u\n", rc, (unsigned) (board_millis() - t0));
    out(b);
}

static char *readline(const char *prompt)
{
    unsigned n = 0;
    out(prompt);
    for (;;) {
        int c = board_getc_wait();
        if (c == '\r' || c == '\n') {
            gLine[n] = 0;
            if (n == 0 || gLine[0] != 0x01) { out("\n"); return gLine; }
            if (gLine[1] == 'L') {                       /* \x01L<n> <name> */
                char *e; unsigned long len = strtoul(gLine + 2, &e, 10);
                while (*e == ' ') e++;
                run_script((unsigned) len, *e ? e : "uart:script");
            } else if (gLine[1] == 'R') {                /* \x01R: restart the chip, for a clean heap before each test */
                while (!DL_UART_Main_isTXFIFOEmpty(UART_0_INST) || DL_UART_Main_isBusy(UART_0_INST)) { }
                NVIC_SystemReset();
            } else if (gLine[1] == 'H') {
                report_heap();
            }
            n = 0; gLine[0] = 0; out(prompt);
            continue;
        }
        if (c == 0x1B) {                                 /* swallow an escape sequence such as the arrow keys */
            int d = board_getc_wait();
            if (d == '[' || d == 'O') { int f; do { f = board_getc_wait(); } while (f < 0x40 || f > 0x7E); }
            continue;
        }
        if (c == 0x7F || c == 0x08) { if (n) { n--; out("\b \b"); } continue; }
        if (c == 0x03) { n = 0; out("^C\n"); out(prompt); continue; }                 /* Ctrl-C drops the line */
        if (c == 0x15) { while (n) { n--; out("\b \b"); } continue; }                 /* Ctrl-U clears it */
        if (c == 0x01 && n == 0) { gLine[n++] = 0x01; continue; }                     /* host protocol, no echo */
        if (n && gLine[0] == 0x01) { if (n < LINE_MAX - 1) gLine[n++] = (char) c; continue; }
        if (c >= 0x20 && c < 0x7F && n < LINE_MAX - 1) { gLine[n++] = (char) c; board_putc((uint8_t) c); }
    }
}

int main(void)
{
    board_init();
    board_stack_paint();
    bvm *vm = be_vm_new();
    out("\nBerry " BERRY_VERSION " on the LP-MSPM0L2228 (Cortex-M0+, 32 MHz)\n");
    report_heap();
    for (;;) {
        int rc = be_repl(vm, readline, NULL);
        if (rc == BE_MALLOC_FAIL) { out("memory error: the heap is full\n"); be_gc_collect(vm); continue; }
        if (rc == BE_EXIT) { out("exit ignored\n"); continue; }
        break;
    }
    for (;;) { }
}
