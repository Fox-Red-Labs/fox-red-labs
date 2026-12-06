/* The board's classes for Ruby programs, written with mruby/c's C API.
     LED.set(n, on)   n 1 = red PB10, 2 = green PB9; sets the pin and returns it read back through the input stage (0 or 1)
     LED.pin(n)       the pin read back
     LCD.show(num)    num 0..999999, right-justified on the six digits, leading zeros blank; returns num
     Board.millis     milliseconds since start (SysTick)
     Board.pool_used  bytes of the VM's memory pool in use now
   A bad argument raises ArgumentError. */
#include "mrubyc.h"
#include "board.h"

static int arg_int(mrbc_vm *vm, mrbc_value v[], int argc, int idx, mrbc_int_t *out)
{
    if (idx > argc || mrbc_type(v[idx]) != MRBC_TT_INTEGER) { mrbc_raise(vm, MRBC_CLASS(ArgumentError), "integer expected"); return -1; }
    *out = mrbc_integer(v[idx]);
    return 0;
}

static void c_led_set(mrbc_vm *vm, mrbc_value v[], int argc)
{
    mrbc_int_t n;
    if (argc != 2 || arg_int(vm, v, argc, 1, &n)) { if (argc != 2) mrbc_raise(vm, MRBC_CLASS(ArgumentError), "wrong number of arguments"); return; }
    if (n < 1 || n > 2) { mrbc_raise(vm, MRBC_CLASS(ArgumentError), "no such LED"); return; }
    board_led_set((unsigned) n, mrbc_type(v[2]) != MRBC_TT_FALSE && mrbc_type(v[2]) != MRBC_TT_NIL);
    SET_INT_RETURN(board_led_pin((unsigned) n));
}

static void c_led_pin(mrbc_vm *vm, mrbc_value v[], int argc)
{
    mrbc_int_t n;
    if (argc != 1) { mrbc_raise(vm, MRBC_CLASS(ArgumentError), "wrong number of arguments"); return; }
    if (arg_int(vm, v, argc, 1, &n)) return;
    if (n < 1 || n > 2) { mrbc_raise(vm, MRBC_CLASS(ArgumentError), "no such LED"); return; }
    SET_INT_RETURN(board_led_pin((unsigned) n));
}

static void c_lcd_show(mrbc_vm *vm, mrbc_value v[], int argc)
{
    mrbc_int_t n;
    if (argc != 1) { mrbc_raise(vm, MRBC_CLASS(ArgumentError), "wrong number of arguments"); return; }
    if (arg_int(vm, v, argc, 1, &n)) return;
    if (n < 0 || n > 999999) { mrbc_raise(vm, MRBC_CLASS(ArgumentError), "number out of range"); return; }
    board_lcd_number((long) n);
    SET_INT_RETURN(n);
}

static void c_board_millis(mrbc_vm *vm, mrbc_value v[], int argc) { (void) vm; (void) argc; SET_INT_RETURN((mrbc_int_t) board_millis()); }

static void c_board_pool_used(mrbc_vm *vm, mrbc_value v[], int argc)
{
    struct MRBC_ALLOC_STATISTICS st;
    (void) vm; (void) argc;
    mrbc_alloc_statistics(&st);
    SET_INT_RETURN((mrbc_int_t) st.used);
}

void board_classes_init(void)
{
    mrbc_class *led = mrbc_define_module(0, "LED");
    mrbc_define_method(0, led, "set", c_led_set);
    mrbc_define_method(0, led, "pin", c_led_pin);
    mrbc_class *lcd = mrbc_define_module(0, "LCD");
    mrbc_define_method(0, lcd, "show", c_lcd_show);
    mrbc_class *brd = mrbc_define_module(0, "Board");
    mrbc_define_method(0, brd, "millis", c_board_millis);
    mrbc_define_method(0, brd, "pool_used", c_board_pool_used);
}
