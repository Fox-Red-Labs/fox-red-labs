/* The Mac reference: the same mruby/c VM (same config) on the POSIX HAL, running .mrb files given on the command line, one task each.
   LED, LCD and Board are stubs with the same return values as the board's classes; no hardware. */
#include <stdio.h>
#include <stdlib.h>
#include <sys/time.h>
#include "mrubyc.h"

#define POOL (1024 * 1024)
static uint8_t pool[POOL];
static int led_state[3];

static uint8_t *load(const char *fn)
{
    FILE *f = fopen(fn, "rb"); if (!f) { fprintf(stderr, "no file %s\n", fn); return NULL; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *p = malloc(n); if (p) fread(p, 1, n, f); fclose(f); return p;
}
static void c_led_set(mrbc_vm *vm, mrbc_value v[], int argc)
{
    if (argc != 2) { mrbc_raise(vm, MRBC_CLASS(ArgumentError), "wrong number of arguments"); return; }
    if (mrbc_type(v[1]) != MRBC_TT_INTEGER) { mrbc_raise(vm, MRBC_CLASS(ArgumentError), "integer expected"); return; }
    mrbc_int_t n = mrbc_integer(v[1]);
    if (n < 1 || n > 2) { mrbc_raise(vm, MRBC_CLASS(ArgumentError), "no such LED"); return; }
    led_state[n] = mrbc_type(v[2]) != MRBC_TT_FALSE && mrbc_type(v[2]) != MRBC_TT_NIL;
    SET_INT_RETURN(led_state[n]);
}
static void c_led_pin(mrbc_vm *vm, mrbc_value v[], int argc)
{
    if (argc != 1) { mrbc_raise(vm, MRBC_CLASS(ArgumentError), "wrong number of arguments"); return; }
    if (mrbc_type(v[1]) != MRBC_TT_INTEGER) { mrbc_raise(vm, MRBC_CLASS(ArgumentError), "integer expected"); return; }
    mrbc_int_t n = mrbc_integer(v[1]);
    if (n < 1 || n > 2) { mrbc_raise(vm, MRBC_CLASS(ArgumentError), "no such LED"); return; }
    SET_INT_RETURN(led_state[n]);
}
static void c_lcd_show(mrbc_vm *vm, mrbc_value v[], int argc)
{
    if (argc != 1) { mrbc_raise(vm, MRBC_CLASS(ArgumentError), "wrong number of arguments"); return; }
    if (mrbc_type(v[1]) != MRBC_TT_INTEGER) { mrbc_raise(vm, MRBC_CLASS(ArgumentError), "integer expected"); return; }
    mrbc_int_t n = mrbc_integer(v[1]);
    if (n < 0 || n > 999999) { mrbc_raise(vm, MRBC_CLASS(ArgumentError), "number out of range"); return; }
    SET_INT_RETURN(n);
}
static void c_millis(mrbc_vm *vm, mrbc_value v[], int argc)
{
    struct timeval tv; gettimeofday(&tv, NULL);
    SET_INT_RETURN((mrbc_int_t) ((tv.tv_sec % 1000000) * 1000 + tv.tv_usec / 1000));
}
static void c_pool_used(mrbc_vm *vm, mrbc_value v[], int argc)
{
    struct MRBC_ALLOC_STATISTICS st; mrbc_alloc_statistics(&st); SET_INT_RETURN((mrbc_int_t) st.used);
}

int main(int argc, char **argv)
{
    if (argc < 2 || argc - 1 > MAX_VM_COUNT) { fprintf(stderr, "usage: %s a.mrb [b.mrb ...]\n", argv[0]); return 2; }
    mrbc_init(pool, POOL);
    mrbc_class *led = mrbc_define_module(0, "LED");
    mrbc_define_method(0, led, "set", c_led_set); mrbc_define_method(0, led, "pin", c_led_pin);
    mrbc_class *lcd = mrbc_define_module(0, "LCD"); mrbc_define_method(0, lcd, "show", c_lcd_show);
    mrbc_class *brd = mrbc_define_module(0, "Board"); mrbc_define_method(0, brd, "millis", c_millis); mrbc_define_method(0, brd, "pool_used", c_pool_used);
    for (int i = 1; i < argc; i++) {
        uint8_t *p = load(argv[i]); if (!p) return 2;
        if (!mrbc_create_task(p, NULL)) { fprintf(stderr, "cannot load %s\n", argv[i]); return 2; }
    }
    int rc = mrbc_run();
    fflush(stdout);
    return rc == 1 ? 0 : rc;
}
