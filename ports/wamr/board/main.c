/* Fox Red Labs: WAMR (WebAssembly Micro Runtime) on the LP-AM243 R5F core 0, bare metal. A line-at-a-time prompt on the XDS110's second serial port.
 * Build: ports/wamr/build.sh (INTERP=classic or fast). Console: 115200 8N1, no echo (".echo 1" turns it on). Commands, one per line:
 *   list                         modules and their exports
 *   load <module>                load and instantiate; "OK <load_us> <instantiate_us>" or "ERR <text>"
 *   run <function> [int args]    call an export of the loaded module; "RES <v>" then "OK <us>", or "TRAP <text>"
 *   nat <function> [int args]    the same algorithm in C on this core (fib bench sort sieve crc32 basel gcd)
 *   unload, mem, ver, .echo 0|1 */
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "ti_drivers_config.h"
#include "ti_board_config.h"
#include "ti_drivers_open_close.h"
#include "ti_board_open_close.h"
#include <kernel/dpl/ClockP.h>
#include <kernel/dpl/DebugP.h>
#include "wasm_export.h"
#include "version.h"
#include "native.h"
#include "../modules/modules.h"

#ifndef FRL_POOL_BYTES
#define FRL_POOL_BYTES (640u * 1024u)
#endif
#ifndef FRL_WASM_STACK
#define FRL_WASM_STACK (32u * 1024u)
#endif
#ifndef FRL_INTERP_NAME
#define FRL_INTERP_NAME "classic"
#endif
static uint8_t frl_pool[FRL_POOL_BYTES] __attribute__((aligned(64)));
static uint8_t frl_modbuf[2048] __attribute__((aligned(8)));   /* mutable copy of the module being loaded */

#define UART0 0x02800000u
#define U_RHR (*(volatile uint32_t *)(UART0 + 0x00))
#define U_LSR (*(volatile uint32_t *)(UART0 + 0x14))
static int echo;
static void uart_put(char c) { while (!(U_LSR & 0x20u)) { } U_RHR = (uint32_t)(unsigned char)c; }
void frl_console_write(const char *s, int n) { for (int i = 0; i < n; i++) { if (s[i] == '\n') uart_put('\r'); uart_put(s[i]); } }
static void say(const char *s) { frl_console_write(s, (int)strlen(s)); }
static void sayf(const char *fmt, ...) { char b[320]; va_list ap; va_start(ap, fmt); int n = vsnprintf(b, sizeof b, fmt, ap); va_end(ap); if (n > (int)sizeof b - 1) n = sizeof b - 1; frl_console_write(b, n); }
static uint64_t now_us(void) { return ClockP_getTimeUsec(); }
static int uart_get(void) { return (U_LSR & 1u) ? (int)(U_RHR & 0xffu) : -1; }

extern uint8_t __stack[];
uint8_t *frl_stack_boundary(void) { return __stack; }

/* host functions for app.wasm (module "env") */
static void h_putc(wasm_exec_env_t e, int32_t c) { (void)e; uart_put((char)c == '\n' ? '\r' : (char)c); if ((char)c == '\n') uart_put('\n'); }
static void h_led(wasm_exec_env_t e, int32_t on) { (void)e; sayf("[led %d]\n", (int)on); }
static void h_delay(wasm_exec_env_t e, int32_t ms) { (void)e; uint64_t t = now_us() + (uint64_t)ms * 1000u; while (now_us() < t) { } }
static void h_print(wasm_exec_env_t e, int32_t v) { (void)e; sayf("%d\n", (int)v); }
static NativeSymbol natives[] = {
    { "putc", h_putc, "(i)", NULL }, { "led", h_led, "(i)", NULL },
    { "delay_ms", h_delay, "(i)", NULL }, { "print_i32", h_print, "(i)", NULL },
};

static wasm_module_t mod; static wasm_module_inst_t inst; static wasm_exec_env_t env; static const char *modname = "";

static void unload(void)
{
    if (env) wasm_runtime_destroy_exec_env(env);
    if (inst) wasm_runtime_deinstantiate(inst);
    if (mod) wasm_runtime_unload(mod);
    env = NULL; inst = NULL; mod = NULL; modname = "";
}

static void cmd_list(void)
{
    static const char *ex[] = {
        "run fib bench", "sort sieve crc32 basel gcd memory", "div rem oob unreach recurse f2i icall", "grow size touch", "one" };
    for (unsigned i = 0; i < sizeof frl_modules / sizeof frl_modules[0]; i++)
        sayf("MOD %s %u bytes: %s\n", frl_modules[i].name, (unsigned)frl_modules[i].len, ex[i]);
    say("OK 0 0\n");
}

static void cmd_load(const char *name)
{
    char err[160] = "";
    unload();
    for (unsigned i = 0; i < sizeof frl_modules / sizeof frl_modules[0]; i++) {
        if (strcmp(frl_modules[i].name, name)) continue;
        memcpy(frl_modbuf, frl_modules[i].data, frl_modules[i].len);
        uint64_t t0 = now_us();
        mod = wasm_runtime_load(frl_modbuf, frl_modules[i].len, err, sizeof err);
        uint64_t t1 = now_us();
        if (!mod) { sayf("ERR load: %s\n", err); return; }
        inst = wasm_runtime_instantiate(mod, FRL_WASM_STACK, 0, err, sizeof err);
        uint64_t t2 = now_us();
        if (!inst) { wasm_runtime_unload(mod); mod = NULL; sayf("ERR instantiate: %s\n", err); return; }
        env = wasm_runtime_create_exec_env(inst, FRL_WASM_STACK);
        if (!env) { unload(); say("ERR exec env\n"); return; }
        modname = frl_modules[i].name;
        sayf("OK %u %u\n", (unsigned)(t1 - t0), (unsigned)(t2 - t1));
        return;
    }
    say("ERR no such module\n");
}

static int parse_args(char *rest, int32_t *a, int max)
{
    int n = 0;
    for (char *tok = strtok(rest, " "); tok && n < max; tok = strtok(NULL, " ")) a[n++] = (int32_t)strtol(tok, NULL, 0);
    return n;
}

static void cmd_run(char *rest)
{
    if (!inst) { say("ERR no module loaded\n"); return; }
    char *sp = strchr(rest, ' '); if (sp) *sp++ = 0;
    int32_t a[8]; int na = sp ? parse_args(sp, a, 8) : 0;
    wasm_function_inst_t f = wasm_runtime_lookup_function(inst, rest);
    if (!f) { say("ERR no such function\n"); return; }
    uint32_t np = wasm_func_get_param_count(f, inst), nr = wasm_func_get_result_count(f, inst);
    if ((int)np != na) { sayf("ERR wants %u arguments\n", (unsigned)np); return; }
    uint32_t argv[8] = {0}; for (int i = 0; i < na; i++) argv[i] = (uint32_t)a[i];
    uint64_t t0 = now_us();
    bool ok = wasm_runtime_call_wasm(env, f, np, argv);
    uint64_t t1 = now_us();
    if (!ok) {
        const char *ex = wasm_runtime_get_exception(inst); if (!ex) ex = "unknown";
        if (!strncmp(ex, "Exception: ", 11)) ex += 11;
        sayf("TRAP %s\n", ex); wasm_runtime_clear_exception(inst); return;
    }
    if (nr) sayf("RES %d\n", (int)argv[0]);
    sayf("OK %u\n", (unsigned)(t1 - t0));
}

static void cmd_nat(char *rest)
{
    char *sp = strchr(rest, ' '); if (sp) *sp++ = 0;
    int32_t a[8]; int na = sp ? parse_args(sp, a, 8) : 0;
    int32_t r; uint64_t t0 = now_us();
    if (!strcmp(rest, "fib") && na == 1) r = nat_fib(a[0]);
    else if (!strcmp(rest, "bench") && na == 1) r = nat_bench(a[0]);
    else if (!strcmp(rest, "sort") && na == 1) r = nat_sort(a[0]);
    else if (!strcmp(rest, "sieve") && na == 1) r = nat_sieve(a[0]);
    else if (!strcmp(rest, "crc32") && na == 1) r = nat_crc32(a[0]);
    else if (!strcmp(rest, "basel") && na == 1) r = nat_basel(a[0]);
    else if (!strcmp(rest, "gcd") && na == 2) r = nat_gcd(a[0], a[1]);
    else { say("ERR no such native function\n"); return; }
    uint64_t t1 = now_us();
    sayf("RES %d\nOK %u\n", (int)r, (unsigned)(t1 - t0));
}

static void cmd_mem(void)
{
    mem_alloc_info_t mi;
    if (!wasm_runtime_get_mem_alloc_info(&mi)) { say("ERR no info\n"); return; }
    sayf("MEM total=%u free=%u highmark=%u\nOK 0 0\n", (unsigned)mi.total_size, (unsigned)mi.total_free_size, (unsigned)mi.highmark_size);
}

static void line(char *l)
{
    if (!strncmp(l, "list", 4)) cmd_list();
    else if (!strncmp(l, "load ", 5)) cmd_load(l + 5);
    else if (!strncmp(l, "run ", 4)) cmd_run(l + 4);
    else if (!strncmp(l, "nat ", 4)) cmd_nat(l + 4);
    else if (!strcmp(l, "unload")) { unload(); say("OK 0 0\n"); }
    else if (!strcmp(l, "mem")) cmd_mem();
    else if (!strcmp(l, "ver")) sayf("WAMR %d.%d.%d %s\nOK 0 0\n", WAMR_VERSION_MAJOR, WAMR_VERSION_MINOR, WAMR_VERSION_PATCH, FRL_INTERP_NAME);
    else if (!strcmp(l, ".echo 1")) { echo = 1; say("OK 0 0\n"); }
    else if (!strcmp(l, ".echo 0")) { echo = 0; say("OK 0 0\n"); }
    else say("ERR unknown command\n");
}

int main(void)
{
    System_init();
    Board_init();
    Drivers_open();
    Board_driversOpen();
    uint64_t t0 = now_us();
    RuntimeInitArgs init; memset(&init, 0, sizeof init);
    init.mem_alloc_type = Alloc_With_Pool;
    init.mem_alloc_option.pool.heap_buf = frl_pool;
    init.mem_alloc_option.pool.heap_size = sizeof frl_pool;
    init.native_module_name = "env"; init.native_symbols = natives; init.n_native_symbols = sizeof natives / sizeof natives[0];
    if (!wasm_runtime_full_init(&init)) { say("ERR runtime init failed\n"); for (;;) { } }
    sayf("\nWAMR %s READY pool=%u wasm_stack=%u init_us=%u\n", FRL_INTERP_NAME, (unsigned)sizeof frl_pool, (unsigned)FRL_WASM_STACK, (unsigned)(now_us() - t0));
    static char l[256]; int n = 0;
    for (;;) {
        int c = uart_get();
        if (c < 0) continue;
        if (echo) uart_put((char)c);
        if (c == '\r' || c == '\n') { if (n == 0) continue; l[n] = 0; if (echo) uart_put('\n'); n = 0; line(l); continue; }
        if (c == 8 || c == 127) { if (n) n--; continue; }
        if (n < (int)sizeof l - 1) l[n++] = (char)c;
    }
}
