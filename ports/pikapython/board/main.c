/* PikaPython prompt on the LP-MSPM0L1306. UART0 on PA8/PA9 at 921,600 baud, 32 MHz CPU clock, 1 kHz SysTick, no RTOS.
 * Upstream's shell (pikaScriptShell) runs on top of the hooks below. Heap: the C library's malloc over the .sysmem section
 * (size set by build.sh with --heap_size); stack: --stack_size, painted with 0xA5 at start so its peak can be read back. */
#include <stdint.h>
#include <string.h>
#include <stdarg.h>
#include <stdlib.h>
#include <stdio.h>
#include "ti_msp_dl_config.h"
#include "pikaScript.h"
#include "PikaObj.h"
#include "PikaVM.h"
#include "dataMemory.h"
#include "board.h"

#ifndef STACK_BYTES
#define STACK_BYTES 1024
#endif
extern uint32_t __STACK_END;

static volatile uint32_t g_ms;
void SysTick_Handler(void) { g_ms++; }

/* ---- the board module (board.pyi) ---- */
void board_led(PikaObj *self, int on)
{
    if (on) DL_GPIO_clearPins(GPIO_LED_PORT, GPIO_LED_PIN_PIN);     /* LED1 is on when the pin is low */
    else    DL_GPIO_setPins(GPIO_LED_PORT, GPIO_LED_PIN_PIN);
}
int board_millis(PikaObj *self) { return (int)g_ms; }
int board_pin(PikaObj *self, int n)                                 /* pad level of PA<n>, 0 or 1 */
{
    return (GPIOA->DIN31_0 >> (n & 31)) & 1;
}
int board_cycles(PikaObj *self) { return (int)(0xFFFFFFu - SysTick->VAL); }   /* position inside the current millisecond */
int board_stack(PikaObj *self)
{
    const uint8_t *lo = (const uint8_t *)((uintptr_t)&__STACK_END - STACK_BYTES), *p = lo;
    while (p < (const uint8_t *)&__STACK_END && *p == 0xA5) p++;
    return (int)((const uint8_t *)&__STACK_END - p);
}
int board_memnow(PikaObj *self) { return (int)pikaMemNow(); }
int board_memmax(PikaObj *self) { return (int)pikaMemMax(); }

/* ---- platform hooks ---- */
static void tx(char c) { DL_UART_Main_transmitDataBlocking(UART_0_INST, (uint8_t)c); }
int pika_platform_putchar(char ch) { if (ch == '\n') tx('\r'); tx(ch); return ch; }
char pika_platform_getchar(void)
{
    while (DL_UART_Main_isRXFIFOEmpty(UART_0_INST)) {}
    return (char)DL_UART_Main_receiveData(UART_0_INST);
}
int pika_platform_fflush(void *s) { return 0; }
static void tx_hex(uint32_t v) { for (int i = 28; i >= 0; i -= 4) tx("0123456789abcdef"[(v >> i) & 15]); }
void pika_platform_panic_handle(void)
{
    /* heap exhausted or an internal error: say so without printf (which may need the heap), wait for the text to leave, restart the chip */
    const char *m = "\r\nPANIC: restarting, called from 0x";
    while (*m) tx(*m++);
    tx_hex((uint32_t)(uintptr_t)__builtin_return_address(0));
    tx('\r'); tx('\n');
#ifdef HEAP_TRACE
    { extern uint16_t heap_peak_sizes[40]; extern unsigned heap_peak_used; const char *h = "@@PEAK "; while (*h) tx(*h++); tx_hex(heap_peak_used);
      for (int i = 0; i < 40; i++) if (heap_peak_sizes[i]) { tx(' '); tx_hex(heap_peak_sizes[i]); } tx('\r'); tx('\n'); }
#endif
    while (!DL_UART_Main_isTXFIFOEmpty(UART_0_INST)) {}
    for (volatile int i = 0; i < 200000; i++) {}
    NVIC_SystemReset();
    for (;;) {}
}
void pika_platform_sleep_ms(uint32_t ms) { uint32_t t = g_ms; while (g_ms - t < ms) {} }
int64_t pika_platform_get_tick(void) { return g_ms; }

#if PIKA_BYTECODE_ONLY_ENABLE
/* Bytecode-only runner: no parser, no prompt. The host compiles each test program to bytecode; they sit in the library
 * pikaModules_py_a in flash. The runner prints @@READY, then for each line "<module>" it makes a fresh root object, runs that module,
 * frees the root and prints one @@END line: run time, heap high-water above the idle level, bytes not freed, stack peak. */
extern volatile PikaMemInfo g_PikaMemInfo;
extern volatile PikaObj *__pikaMain;
extern const struct { const char *name; const unsigned char *bc; } bc_tests[];
volatile PikaObj *__pikaMain;
static uint32_t boot_cycles;
static char cmd[24];
static int read_line(void)
{
    int n = 0;
    for (;;) {
        char c = pika_platform_getchar();
        if (c == '\r' || c == '\n') { if (n) { cmd[n] = 0; return n; } continue; }
        if (n < (int)sizeof cmd - 1) cmd[n++] = c;
    }
}
int main(void)
{
    SysTick->LOAD = 0xFFFFFF; SysTick->VAL = 0; SysTick->CTRL = 5;           /* free-running from here: boot time */
    { uint8_t *lo = (uint8_t *)((uintptr_t)&__STACK_END - STACK_BYTES), *sp = (uint8_t *)__get_MSP() - 64;
      while (lo < sp) *lo++ = 0xA5; }
    SYSCFG_DL_init();
    DL_GPIO_setPins(GPIO_LED_PORT, GPIO_LED_PIN_PIN);
    IOMUX->SECCFG.PINCM[GPIO_LED_PIN_IOMUX] |= IOMUX_PINCM_INENA_ENABLE;
    boot_cycles = 0xFFFFFFu - SysTick->VAL;                                   /* cycles from main() to the UART ready */
    SysTick->LOAD = 32000 - 1; SysTick->VAL = 0; SysTick->CTRL = 7;
    pika_platform_printf("@@READY boot_cycles=%d\n", (int)boot_cycles);
    for (;;) {
        read_line();
        uint32_t base = pikaMemNow(); g_PikaMemInfo.heapUsedMax = g_PikaMemInfo.heapUsed;
        uint32_t t0 = g_ms, c0 = 0xFFFFFFu - SysTick->VAL;
        __pikaMain = NULL;                                                    /* upstream allows one root object at a time */
        PikaObj *root = newRootObj("pikaMain", New_PikaMain);
        uint32_t idle = pikaMemNow() - base;
        pika_platform_printf("@@IDLE %d\n", (int)idle);
        int rc = 1;
        for (int i = 0; bc_tests[i].name; i++)
            if (!strcmp(bc_tests[i].name, cmd)) { pikaVM_runByteCode(root, (uint8_t *)bc_tests[i].bc); rc = 0; break; }
        uint32_t dt = g_ms - t0; (void)c0;
        uint32_t hi = pikaMemMax() - base;
        obj_deinit(root);
        __pikaMain = NULL;
#ifdef HEAP_TRACE
        { extern uint16_t heap_peak_sizes[40]; extern unsigned heap_peak_used; pika_platform_printf("@@PEAK %d:", (int)heap_peak_used);
          for (int i = 0; i < 40; i++) if (heap_peak_sizes[i]) pika_platform_printf(" %d", heap_peak_sizes[i]); pika_platform_printf("\n"); }
#endif
        pika_platform_printf("@@END %s rc=%d idle=%d ms=%d heapmax=%d leak=%d stack=%d\n", cmd, rc, (int)idle, (int)dt, (int)hi,
                             (int)(pikaMemNow() - base), board_stack(0));
    }
}
#else
int main(void)
{
    { uint8_t *lo = (uint8_t *)((uintptr_t)&__STACK_END - STACK_BYTES); uint8_t *sp = (uint8_t *)__get_MSP() - 64;
      while (lo < sp) *lo++ = 0xA5; }
    SYSCFG_DL_init();
    DL_GPIO_setPins(GPIO_LED_PORT, GPIO_LED_PIN_PIN);                       /* LED1 off */
    IOMUX->SECCFG.PINCM[GPIO_LED_PIN_IOMUX] |= IOMUX_PINCM_INENA_ENABLE;    /* let the input stage see the LED pad: read-back */
    SysTick->LOAD = 32000 - 1; SysTick->VAL = 0; SysTick->CTRL = 7;         /* 1 ms at 32 MHz, interrupt on */
    PikaObj *m = pikaPythonInit();
    pikaScriptShell(m);
    NVIC_SystemReset();
}
#endif

/* used by dataArg.c (int to text) but declared nowhere in upstream when this configuration is built */
int pika_platform_snprintf(char *buf, size_t n, const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt);
    int r = pika_platform_vsnprintf(buf, n, fmt, ap);
    va_end(ap);
    return r;
}
