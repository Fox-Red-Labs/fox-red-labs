/* The board's main loop for mojozork. Included at the end of the patched mojozork.c (so it can reach its static functions)
   in place of the stdio main().

   Besides the game's text, the board sends one status record before each wait for a command, as a line that starts with the
   byte 0x01 (the host script removes these lines before it compares the game text with the Mac's):
     \x01S|score|moves|total_us|compute_us|instructions|stack_free_bytes|status line
   total_us is the time from the end of the command line to this record; compute_us is that time minus the time spent in the UART
   transmit loop; instructions is the number of Z-machine instructions run for the command. */
#include <stdarg.h>
#include "board.h"

static char zb_status[81];
static uint64 zb_tx_ticks, zb_t_rx, zb_tx_at_rx;
static uint32 zb_ins_at_rx, zb_have_rx, zb_lcd_score = 0xFFFF, zb_lcd_moves = 0xFFFF;

static void zb_write(const char *s, uintptr n)
{
    const uint64 t0 = board_ticks();
    while (n--) board_putc((uint8_t) *(s++));
    zb_tx_ticks += board_ticks() - t0;
}

static void writestr_uart(const char *str, const uintptr slen) { zb_write(str, slen); }

int zb_printf(const char *fmt, ...)
{
    char buf[160];
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(buf, sizeof (buf), fmt, ap);
    va_end(ap);
    zb_write(buf, (n < (int) sizeof (buf)) ? (uintptr) n : sizeof (buf) - 1);
    return n;
}

static void zb_die(const char *fmt, ...) __attribute__((noreturn));
static void zb_die(const char *fmt, ...)
{
    char buf[120];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof (buf), fmt, ap);
    va_end(ap);
    zb_printf("\n\x01" "E|%s|pc=%X|%u instructions\n", buf, (unsigned int) GState->logical_pc, (unsigned int) GState->instructions_run);
    for (;;) { }
}

static void zb_globals(unsigned *score, unsigned *moves)   /* variables 17 and 18: score and turns of a version 3 status line */
{
    const uint8 *g = zptr(GState->header.globals_addr);
    *score = (((unsigned) g[2]) << 8) | g[3];
    *moves = (((unsigned) g[4]) << 8) | g[5];
}

void zb_status_changed(void)
{
    unsigned score, moves;
    zb_globals(&score, &moves);
    if ((score != zb_lcd_score) || (moves != zb_lcd_moves)) {
        zb_lcd_score = score; zb_lcd_moves = moves;
        board_lcd_show(score, moves);
    }
}

void zb_ready(void)
{
    const uint64 now = board_ticks();
    unsigned score, moves;
    zb_globals(&score, &moves);
    uint32 total = 0, compute = 0, ins = 0;
    if (zb_have_rx) {
        const uint64 elapsed = now - zb_t_rx, tx = zb_tx_ticks - zb_tx_at_rx;
        total = (uint32) (elapsed / 32); compute = (uint32) ((elapsed - tx) / 32); ins = GState->instructions_run - zb_ins_at_rx;
    }
    char *end = zb_status + sizeof (zb_status) - 1;
    while ((end > zb_status) && (end[-1] == ' ')) end--;
    *end = '\0';
    zb_printf("\x01" "S|%u|%u|%u|%u|%u|%u|%s\n", score, moves, (unsigned) total, (unsigned) compute, (unsigned) ins, (unsigned) board_stack_free(), zb_status);
}

void zb_readline(char *buf, unsigned max)
{
    unsigned i = 0;
    for (;;) {
        const int c = board_getc();
        if (c < 0) continue;
        if (c == '\r') continue;
        if (c == '\n') break;
        if (i < max - 1) buf[i++] = (char) c;
    }
    buf[i] = '\0';
    zb_t_rx = board_ticks(); zb_tx_at_rx = zb_tx_ticks; zb_ins_at_rx = GState->instructions_run; zb_have_rx = 1;
}

int main(void)
{
    static ZMachineState zmachine_state;
    board_init();
    board_stack_paint();
    GState = &zmachine_state;
    GState->die = zb_die;
    GState->writestr = writestr_uart;
    for (;;) {   /* one game after another: after QUIT the story is loaded again */
        zb_t_rx = board_ticks(); zb_tx_at_rx = zb_tx_ticks; zb_ins_at_rx = 0; zb_have_rx = 1;   /* the first record reports the start-up time */
        random_seed = 0;
        loadStory(NULL);
        GState->status_bar = zb_status;
        GState->status_bar_len = sizeof (zb_status);
        GState->status_bar_enabled = 1;
        zb_printf("\x01" "B|mojozork on LP-MSPM0L2228|dynamic=%u|story=%u|release=%u\n", (unsigned) zdyn_len, (unsigned) zstory_len, (unsigned) GState->header.release);
        while (!GState->quit) runInstruction();
        zb_printf("\x01" "Q|%u instructions\n", (unsigned) GState->instructions_run);
    }
}
