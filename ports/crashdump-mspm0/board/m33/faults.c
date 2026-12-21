/* SPDX-License-Identifier: BSD-3-Clause */
/* Fault example for the crashdump kit on a Cortex-M33. The board file gives the console, the RAM range and the stack: board.h.
 *   1 call a null function pointer   2 unaligned load (trap on)     3 undefined instruction   4 runaway recursion into MSPLIM
 *   5 soft fault                     6 divide by zero (trap on)     7 load from an address that does not answer
 *   8 undefined instruction with live FPU registers (104-byte frame)      9 undefined instruction on the process stack
 *   a runaway recursion on the process stack into PSPLIM            b a local array larger than the stack that is left
 *   n NMI pended from software                 ? state */
#include "board.h"
#include "crashdump.h"

#define REG(a) (*(volatile uint32_t *) (a))
static void puts_(const char *s) { while (*s) board_putc(*s++); }
static void puthex(uint32_t v) { puts_("0x"); for (int s = 28; s >= 0; s -= 4) board_putc("0123456789abcdef"[(v >> s) & 15]); }
static void putdec(uint32_t v) { char b[11]; int n = 0; do { b[n++] = (char) ('0' + v % 10); v /= 10; } while (v); while (n) board_putc(b[--n]); }

static uint32_t gProcStack[256] __attribute__((aligned(8)));
static volatile uint32_t gSink, gZero;
static volatile float gF = 1.5f;

__attribute__((noinline)) void fault_null_call(void)
{
    void (*volatile fp)(void) = 0;
    fp();   /* FAULT_LINE_1 */
    __asm volatile("");   /* keeps this a call: as the last statement it would be a jump, with no return address to find */
}
__attribute__((noinline)) uint32_t fault_unaligned(volatile uint32_t *base)
{
    volatile uint32_t *p = (volatile uint32_t *) ((uintptr_t) base | 1u);
    return *p;   /* FAULT_LINE_2 */
}
__attribute__((noinline)) void fault_undefined(void)
{
    __asm volatile(".short 0xDE00");   /* FAULT_LINE_3 */
}
__attribute__((noinline)) uint32_t fault_recurse(uint32_t n)
{
    volatile uint32_t pad[8];
    for (int i = 0; i < 8; i++) pad[i] = n + (uint32_t) i;
    return fault_recurse(n + 1u) + pad[3];   /* FAULT_LINE_4 */
}
__attribute__((noinline)) uint32_t fault_divide(uint32_t n)
{
    return n / gZero;   /* FAULT_LINE_6 */
}
__attribute__((noinline)) uint32_t fault_bus(void)
{
    return REG(BOARD_BAD_ADDRESS);   /* FAULT_LINE_7 */
}
__attribute__((noinline)) float fault_fpu(float a)
{
    float b = a * gF + 2.0f;
    __asm volatile("vmov s7, %0\n.short 0xDE00" : : "r"(0x53F7F00Du) : "s7");   /* FAULT_LINE_8 */
    return b;
}
__attribute__((noinline)) uint32_t fault_big_local(uint32_t n)
{   /* FAULT_LINE_b: the function's entry moves the stack pointer */
    volatile uint8_t big[4096];
    big[n] = 1;
    return big[n / 2u];
}
static void use_process_stack(void)
{
    uint32_t top = (uint32_t) (uintptr_t) (gProcStack + 256), low = (uint32_t) (uintptr_t) gProcStack;
    __asm volatile("msr psplim, %1\n msr psp, %0\n mrs r3, control\n orr r3, r3, #2\n msr control, r3\n isb" : : "r"(top), "r"(low) : "r3");
}
__attribute__((noinline, noreturn)) static void on_process_stack(char what)   /* never returns, so the switched stack needs no way back */
{
    if (what == '9') fault_undefined(); else gSink = fault_recurse(0);
    for (;;) { }
}

int main(void)
{
    board_init();
    REG(0xE000E014) = 0x00FFFFFFu; REG(0xE000E018) = 0; REG(0xE000E010) = 5u;    /* SysTick: free-running cycle counter */
    REG(0xE000ED14) |= (1u << 3) | (1u << 4);                                    /* CCR: trap unaligned accesses and division by zero */
    __asm volatile("msr msplim, %0" : : "r"(BOARD_STACK_LOW));
    uint32_t rc = board_reset_cause();
    crashdump_init(BOARD_RAM_LOW, BOARD_RAM_HIGH, BOARD_STACK_LOW, crashdump_build_id, rc);
    puts_("\r\nBOOT rc="); puthex(rc); puts_(" pending="); putdec((uint32_t) crashdump_pending()); puts_(" drop="); putdec(crashdump_dropped()); puts_("\r\n");
    if (crashdump_pending()) {
        uint32_t n, used = 0; const uint32_t *r = crashdump_read(&n);
        crashdump_to_hex(board_putc, r, n); puts_("\r\nCYC "); putdec(crashdump_total_cycles());
        while (used < CRASHDUMP_CRASH_STACK_BYTES / 4u && ((volatile uint32_t *) &crashdump_state)[used] == 0xC5C5C5C5u) used++;
        puts_(" CSTACK "); putdec(CRASHDUMP_CRASH_STACK_BYTES - 4u * used); puts_("\r\n");
        crashdump_clear();
    }
    for (uint32_t i = 0; i < CRASHDUMP_CRASH_STACK_BYTES / 4u; i++) ((volatile uint32_t *) &crashdump_state)[i] = 0xC5C5C5C5u;   /* crash stack high-water mark */
    puts_("READY\r\n");
    for (;;) {
        int c = board_getc();
        if (c < 0) continue;
        if ((c >= '1' && c <= '9') || c == 'a' || c == 'b' || c == 'n') { puts_("FAULT "); board_putc((char) c); puts_("\r\n"); board_flush(); }
        switch (c) {
        case '1': fault_null_call(); break;
        case '2': gSink = fault_unaligned(&gSink); break;
        case '3': fault_undefined(); break;
        case '4': gSink = fault_recurse(0); break;
        case '5': crashdump_soft_fault();
        case '6': gSink = fault_divide(7); break;
        case '7': gSink = fault_bus(); break;
        case '8': gF = fault_fpu(gF); break;
        case '9': case 'a': { register uint32_t w __asm__("r4") = (uint32_t) c; use_process_stack(); __asm volatile("" : "+r"(w)); on_process_stack((char) w); }
        case 'b': gSink = fault_big_local(gZero); break;
        case 'n': REG(0xE000ED04) = 1u << 31; __asm volatile("dsb\nisb"); break;
        case '?': puts_("STATE pending="); putdec((uint32_t) crashdump_pending()); puts_("\r\n"); break;
        default: break;
        }
    }
}
