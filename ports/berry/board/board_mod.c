/* The `board` module, written the Berry way: a native module whose table coc turns into a read-only object at build time
   (the same form as src/be_gclib.c). Four functions:
     board.led(n [, on])  n = 1 red LED (PB10), 2 green LED (PB9); with `on` sets it; returns the pin read back through the input stage (0 or 1)
     board.pin(n)         the pin of LED n read back through the input stage, without setting it
     board.millis()       milliseconds since start (SysTick)
     board.lcd(number)    number 0..999999 on the six-digit segment LCD, right-justified; returns the number */
#include "be_object.h"
#include "board.h"

#if BE_USE_BOARD_MODULE

static int m_led(bvm *vm)
{
    int argc = be_top(vm);
    if (argc < 1 || !be_isint(vm, 1)) be_raise(vm, "type_error", "board.led(n [, on]): n must be an int");
    int n = (int) be_toint(vm, 1);
    if (n < 1 || n > 2) be_raise(vm, "value_error", "board.led: n must be 1 (red) or 2 (green)");
    if (argc >= 2) board_led_set((unsigned) n, be_tobool(vm, 2));
    be_pushint(vm, board_led_pin((unsigned) n));
    be_return(vm);
}

static int m_pin(bvm *vm)
{
    if (be_top(vm) < 1 || !be_isint(vm, 1)) be_raise(vm, "type_error", "board.pin(n): n must be an int");
    int v = board_led_pin((unsigned) be_toint(vm, 1));
    if (v < 0) be_raise(vm, "value_error", "board.pin: n must be 1 or 2");
    be_pushint(vm, v);
    be_return(vm);
}

static int m_millis(bvm *vm)
{
    be_pushint(vm, (bint) board_millis());
    be_return(vm);
}

static int m_lcd(bvm *vm)
{
    if (be_top(vm) < 1 || !be_isint(vm, 1)) be_raise(vm, "type_error", "board.lcd(number): number must be an int");
    bint v = be_toint(vm, 1);
    if (v < 0 || v > 999999 || board_lcd_number((long) v)) be_raise(vm, "value_error", "board.lcd: number must be 0..999999");
    be_pushint(vm, v);
    be_return(vm);
}

#if !BE_USE_PRECOMPILED_OBJECT
be_native_module_attr_table(board){
    be_native_module_function("led", m_led),
    be_native_module_function("pin", m_pin),
    be_native_module_function("millis", m_millis),
    be_native_module_function("lcd", m_lcd)
};

be_define_native_module(board, NULL);
#else
/* @const_object_info_begin
module board (scope: global, depend: BE_USE_BOARD_MODULE) {
    led, func(m_led)
    pin, func(m_pin)
    millis, func(m_millis)
    lcd, func(m_lcd)
}
@const_object_info_end */
#include "../generate/be_fixed_board.h"
#endif

#endif /* BE_USE_BOARD_MODULE */
