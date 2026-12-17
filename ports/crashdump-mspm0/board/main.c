/* SPDX-License-Identifier: BSD-3-Clause */
/* Thin example for the crashdump kit on the LP-MSPM0L2228 (Cortex-M0+, 32 MHz, 32 kB RAM): UART commands that fault on purpose.
 *   1 call through a null function pointer     2 unaligned word load     3 undefined instruction
 *   4 runaway recursion (stack overflow)       5 soft fault (crashdump_soft_fault)    ? print state
 * Boot prints one line "BOOT rc=<reset cause>", then, when a record is waiting, "CD1:<hex>" and "CYC <n>", clears it, prints "READY". */
#include <stdint.h>
#include "ti_msp_dl_config.h"
#ifndef NO_KIT
#include "crashdump.h"
#else
#define crashdump_init(a,b,c,d,e) ((void)0)
#define crashdump_pending() 0
#define crashdump_soft_fault() for(;;){}
#define crashdump_read(n) ((const uint32_t *) 0)
#define crashdump_to_hex(a,b,c) 0
#define crashdump_total_cycles() 0
#define crashdump_clear() ((void)0)
#endif

#ifndef STACK_BYTES
#define STACK_BYTES 1024
#endif
#define RAM_LO 0x20200000u
#define RAM_HI 0x20208000u

extern unsigned long __STACK_END;

static void putc_(char c) { DL_UART_Main_transmitDataBlocking(UART_0_INST, (uint8_t) c); }
static void puts_(const char *s) { while (*s) putc_(*s++); }
static void puthex(uint32_t v) { static const char h[] = "0123456789abcdef"; puts_("0x"); for (int s = 28; s >= 0; s -= 4) putc_(h[(v >> s) & 15]); }
static void putdec(uint32_t v) { char b[11]; int n = 0; do { b[n++] = (char) ('0' + v % 10); v /= 10; } while (v); while (n) putc_(b[--n]); }

/* ---- the four deliberate faults, one function each so the decoder has a name to find; FAULT_LINE_n marks the line to expect ---- */
__attribute__((noinline)) void fault_null_call(void)
{
    void (*volatile fp)(void) = 0;
    fp();   /* FAULT_LINE_1 */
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
    for (int i = 0; i < 8; i++) pad[i] = n + (uint32_t) i;   /* FAULT_LINE_4: the store that finds the end of RAM */
    return fault_recurse(n + 1u) + pad[3];
}
static volatile uint32_t gSink;

int main(void)
{
    SYSCFG_DL_init();
    SysTick->LOAD = 0x00FFFFFFu; SysTick->VAL = 0; SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;   /* free-running cycle counter */
    uint32_t rc = (uint32_t) DL_SYSCTL_getResetCause();
    uint32_t stack_hi = (uint32_t) (uintptr_t) &__STACK_END;
    crashdump_init(RAM_LO, RAM_HI, stack_hi - STACK_BYTES, crashdump_build_id, rc);
    puts_("\r\nBOOT rc="); puthex(rc); puts_(" pending="); putdec((uint32_t) crashdump_pending()); puts_("\r\n");
    if (crashdump_pending()) {
        uint32_t n; const uint32_t *r = crashdump_read(&n);
        crashdump_to_hex(putc_, r, n); puts_("\r\nCYC "); putdec(crashdump_total_cycles()); puts_("\r\n");
        crashdump_clear();
    }
    puts_("READY\r\n");
    for (;;) {
        if (DL_UART_Main_isRXFIFOEmpty(UART_0_INST)) continue;
        char c = (char) DL_UART_Main_receiveData(UART_0_INST);
        switch (c) {
        case '1': puts_("FAULT 1\r\n"); fault_null_call(); break;
        case '2': puts_("FAULT 2\r\n"); gSink = fault_unaligned(&gSink); break;
        case '3': puts_("FAULT 3\r\n"); fault_undefined(); break;
        case '4': puts_("FAULT 4\r\n"); gSink = fault_recurse(0); break;
        case '5': puts_("FAULT 5\r\n"); crashdump_soft_fault(); break;
        case '?': puts_("STATE pending="); putdec((uint32_t) crashdump_pending()); puts_(" sp_end="); puthex(stack_hi); puts_("\r\n"); break;
        default: break;
        }
    }
}
