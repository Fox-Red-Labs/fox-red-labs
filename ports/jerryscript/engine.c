/* JerryScript port functions and glue. No file system, no stdio: everything goes through js_putc. */
#include <stdint.h>
#include <string.h>
#include "jerryscript.h"
#include "jerryscript-port.h"
#include "engine.h"

void js_puts(const char *s) { while (*s) js_putc((unsigned char)*s++); }
void js_print_u32(uint32_t v)
{
    char b[11]; int n = 0;
    do { b[n++] = (char)('0' + v % 10); v /= 10; } while (v);
    while (n) js_putc(b[--n]);
}

/* ---- port API (docs/05.PORT-API.md) ---- */
void jerry_port_init(void) {}
void jerry_port_fatal(jerry_fatal_code_t code)
{
    js_puts("\r\nFATAL "); js_print_u32((uint32_t)code); js_puts("\r\n");
    js_fatal_hook((int)code);
    for (;;) {}
}
void jerry_port_sleep(uint32_t ms) { uint32_t s = js_millis(); while (js_millis() - s < ms) {} }
void jerry_port_log(const char *m) { js_puts(m); }
void jerry_port_print_buffer(const jerry_char_t *b, jerry_size_t n) { for (jerry_size_t i = 0; i < n; i++) js_putc(b[i]); }
jerry_char_t *jerry_port_line_read(jerry_size_t *out) { (void)out; return NULL; }
void jerry_port_line_free(jerry_char_t *b) { (void)b; }
jerry_char_t *jerry_port_path_normalize(const jerry_char_t *p, jerry_size_t n) { (void)p; (void)n; return NULL; }
void jerry_port_path_free(jerry_char_t *p) { (void)p; }
jerry_size_t jerry_port_path_base(const jerry_char_t *p) { (void)p; return 0; }
jerry_char_t *jerry_port_source_read(const char *f, jerry_size_t *n) { (void)f; (void)n; return NULL; }
void jerry_port_source_free(jerry_char_t *b) { (void)b; }
int32_t jerry_port_local_tza(double ms) { (void)ms; return 0; }
double jerry_port_current_time(void) { return (double)js_millis(); }

/* ---- global functions ---- */
static void put_value(jerry_value_t v)
{
    jerry_value_t s = jerry_value_to_string(v);
    if (jerry_value_is_exception(s)) { jerry_value_free(s); js_puts("[unprintable]"); return; }
    jerry_size_t n = jerry_string_size(s, JERRY_ENCODING_UTF8);
    char small[96];
    char *p = small; jerry_size_t cap = sizeof small;
    if (n > cap) { p = (char *)jerry_heap_alloc(n); cap = p ? n : 0; }
    if (p == NULL) js_puts("[string too long]");
    else {
        jerry_size_t w = jerry_string_to_buffer(s, JERRY_ENCODING_UTF8, (jerry_char_t *)p, cap);
        for (jerry_size_t i = 0; i < w; i++) js_putc((unsigned char)p[i]);
        if (p != small) jerry_heap_free(p, n);
    }
    jerry_value_free(s);
}

static jerry_value_t h_print(const jerry_call_info_t *ci, const jerry_value_t a[], const jerry_length_t n)
{
    (void)ci;
    for (jerry_length_t i = 0; i < n; i++) { if (i) js_putc(' '); put_value(a[i]); }
    js_putc('\r'); js_putc('\n');
    return jerry_undefined();
}
static jerry_value_t h_gc(const jerry_call_info_t *ci, const jerry_value_t a[], const jerry_length_t n)
{
    (void)ci; (void)a; (void)n;
    jerry_heap_gc(JERRY_GC_PRESSURE_HIGH);
    return jerry_undefined();
}
/* heap() -> [bytes in use, peak bytes in use, heap size]; the peak is reset by heap(true) */
static jerry_value_t h_heap(const jerry_call_info_t *ci, const jerry_value_t a[], const jerry_length_t n)
{
    (void)ci; (void)a; (void)n;
    jerry_heap_stats_t st;
    memset(&st, 0, sizeof st);
    if (!jerry_heap_stats(&st)) return jerry_undefined();
    jerry_value_t arr = jerry_array(3);
    jerry_value_t v;
    v = jerry_number((double)st.allocated_bytes); jerry_value_free(jerry_object_set_index(arr, 0, v)); jerry_value_free(v);
    v = jerry_number((double)st.peak_allocated_bytes); jerry_value_free(jerry_object_set_index(arr, 1, v)); jerry_value_free(v);
    v = jerry_number((double)st.size); jerry_value_free(jerry_object_set_index(arr, 2, v)); jerry_value_free(v);
    return arr;
}
static jerry_value_t h_cycles(const jerry_call_info_t *ci, const jerry_value_t a[], const jerry_length_t n)
{ (void)ci; (void)a; (void)n; return jerry_number((double)js_cycles()); }
static jerry_value_t h_millis(const jerry_call_info_t *ci, const jerry_value_t a[], const jerry_length_t n)
{ (void)ci; (void)a; (void)n; return jerry_number((double)js_millis()); }
static jerry_value_t h_reset(const jerry_call_info_t *ci, const jerry_value_t a[], const jerry_length_t n)
{ (void)ci; (void)a; (void)n; js_reset(); return jerry_undefined(); }

static void reg(const char *name, jerry_external_handler_t h)
{
    jerry_value_t g = jerry_current_realm();
    jerry_value_t f = jerry_function_external(h);
    jerry_value_free(jerry_object_set_sz(g, name, f));
    jerry_value_free(f); jerry_value_free(g);
}

/* Ctrl-C: the VM calls this on backward jumps (every HALT_INTERVAL-th one) and when an exception is caught. A non-undefined
 * result is thrown as an exception; while the request stays set it is thrown again if a script catches it. */
#ifndef HALT_INTERVAL
#define HALT_INTERVAL 32
#endif
static jerry_value_t halt_cb(void *user_p)
{
    (void)user_p;
    return js_break_requested() ? jerry_string_sz("Aborted (Ctrl-C)") : jerry_undefined();
}

void js_engine_init(void)
{
    jerry_init(JERRY_INIT_EMPTY);
    jerry_halt_handler(HALT_INTERVAL, halt_cb, NULL);
    reg("print", h_print); reg("gc", h_gc); reg("heap", h_heap);
    reg("cycles", h_cycles); reg("millis", h_millis); reg("reset", h_reset);
}

static void print_exception(jerry_value_t ex)
{
    jerry_value_t v = jerry_exception_value(ex, true);
    js_puts("Uncaught ");
    put_value(v);
    js_puts("\r\n");
    jerry_value_free(v);
}

static int js_run_inner(const char *src, size_t len, int echo_value);
int js_run(const char *src, size_t len, int echo_value)
{
    js_run_state(1);
    int rc = js_run_inner(src, len, echo_value);
    js_run_state(0);
    return rc;
}
static int js_run_inner(const char *src, size_t len, int echo_value)
{
    jerry_value_t r = jerry_parse((const jerry_char_t *)src, (jerry_size_t)len, NULL);
    if (jerry_value_is_exception(r)) { print_exception(r); return 1; }
    jerry_value_t script = r;
    r = jerry_run(script);
    jerry_value_free(script);
    if (jerry_value_is_exception(r)) { print_exception(r); return 1; }
    if (echo_value && !jerry_value_is_undefined(r)) { put_value(r); js_puts("\r\n"); }
    jerry_value_free(r);
    r = jerry_run_jobs();
    if (jerry_value_is_exception(r)) { print_exception(r); return 1; }
    jerry_value_free(r);
    return 0;
}
