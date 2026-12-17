/* Prints the type widths and limits the build sees, one "#SIZE name=value" line each, before Unity starts.
 * Runs on the chip and on the Mac so the two columns can be read side by side (logs/run1.txt, logs/mac.txt).
 * sizeof counts C "char"s: words on the C28x. */
#include <limits.h>
#include <float.h>
#include <stdint.h>
#include <stddef.h>
#include "unity.h"

static void num(const char *name, unsigned long v)
{
    UnityPrint("#SIZE "); UnityPrint(name); UnityPrint("=");
    UnityPrintNumberUnsigned((UNITY_UINT)v);
    UNITY_OUTPUT_CHAR('\r'); UNITY_OUTPUT_CHAR('\n');
}
static void hex(const char *name, unsigned long v)
{
    UnityPrint("#SIZE "); UnityPrint(name); UnityPrint("=");
    UnityPrintNumberHex((UNITY_UINT)v, 8);
    UNITY_OUTPUT_CHAR('\r'); UNITY_OUTPUT_CHAR('\n');
}
static const int ram_obj = 1;                 /* a constant: lives in flash on the chip */
static int ram_var;                           /* a variable: lives in RAM */
static void fn(void) {}

void board_report(void)
{
    num("CHAR_BIT", CHAR_BIT);
    num("char_is_signed", (CHAR_MIN < 0));
    num("sizeof_char", sizeof(char));
    num("sizeof_short", sizeof(short));
    num("sizeof_int", sizeof(int));
    num("sizeof_long", sizeof(long));
    num("sizeof_long_long", sizeof(long long));
    num("sizeof_float", sizeof(float));
    num("sizeof_double", sizeof(double));
    num("sizeof_long_double", sizeof(long double));
    num("sizeof_void_ptr", sizeof(void *));
    num("sizeof_func_ptr", sizeof(void (*)(void)));
    num("sizeof_size_t", sizeof(size_t));
    num("sizeof_ptrdiff_t", sizeof(ptrdiff_t));
    hex("UINT_MAX", UINT_MAX);
    hex("ULONG_MAX", ULONG_MAX);
#ifdef UINTPTR_MAX
    hex("UINTPTR_MAX_low32", (unsigned long)UINTPTR_MAX);
#else
    num("UINTPTR_MAX_defined", 0);
#endif
#ifdef UINT8_MAX
    num("UINT8_MAX_defined", 1);
#else
    num("UINT8_MAX_defined", 0);
#endif
    num("FLT_MANT_DIG", FLT_MANT_DIG);
    num("DBL_MANT_DIG", DBL_MANT_DIG);
    num("LDBL_MANT_DIG", LDBL_MANT_DIG);
    num("UNITY_INT_WIDTH", UNITY_INT_WIDTH);
    num("UNITY_LONG_WIDTH", UNITY_LONG_WIDTH);
    num("UNITY_POINTER_WIDTH", UNITY_POINTER_WIDTH);
#ifdef UNITY_SUPPORT_64
    num("UNITY_SUPPORT_64", 1);
#else
    num("UNITY_SUPPORT_64", 0);
#endif
    num("sizeof_UNITY_INT", sizeof(UNITY_INT));
    num("sizeof_UNITY_INT8", sizeof(UNITY_INT8));
    num("sizeof_UNITY_INT16", sizeof(UNITY_INT16));
    num("sizeof_UNITY_INT32", sizeof(UNITY_INT32));
    num("sizeof_UNITY_FLOAT", sizeof(UNITY_FLOAT));
#ifdef UNITY_INCLUDE_DOUBLE
    num("sizeof_UNITY_DOUBLE", sizeof(UNITY_DOUBLE));
#endif
    hex("addr_of_flash_const_low32", (unsigned long)(size_t)&ram_obj);
    hex("addr_of_ram_variable_low32", (unsigned long)(size_t)&ram_var);
    hex("addr_of_function_low32", (unsigned long)(size_t)&fn);
}
