// Counters for the slow-block trace (VARIANT=diag only). build.sh renames the undefined references to the soft-double runtime routines and to the
// double libm functions inside copies of liquid-dsp's object files (tiarmobjcopy --redefine-sym old=__wrap_old); the library source is not touched.
// Each wrapper counts the call and the cycles spent inside the real routine (DWT cycle counter). The two counter reads sit outside the timed window.
// The runtime routines use the base ABI (arguments in r0 to r3), so the wrappers are declared pcs("aapcs").
#include <stdint.h>
#include "diag.h"
#define DWTC (*(volatile uint32_t*)0xE0001004u)
uint32_t dg_pn[DG_NPRIM], dg_pc[DG_NPRIM], dg_ln[DG_NLIBM], dg_lc[DG_NLIBM];
#define AA __attribute__((pcs("aapcs")))
#define W2(IDX, NAME, RT, A, B) \
    extern RT AA NAME(A a, B b); \
    RT AA __wrap_##NAME(A a, B b) { uint32_t t = DWTC; RT r = NAME(a, b); dg_pc[IDX] += DWTC - t; dg_pn[IDX]++; return r; }
#define W1(IDX, NAME, RT, A) \
    extern RT AA NAME(A a); \
    RT AA __wrap_##NAME(A a) { uint32_t t = DWTC; RT r = NAME(a); dg_pc[IDX] += DWTC - t; dg_pn[IDX]++; return r; }
W2(0, __aeabi_dadd, double, double, double)
W2(1, __aeabi_dsub, double, double, double)
W2(2, __aeabi_dmul, double, double, double)
W2(3, __aeabi_ddiv, double, double, double)
W1(4, __aeabi_f2d, double, float)
W1(5, __aeabi_d2f, float, double)
W1(6, __aeabi_ui2d, double, unsigned)
W1(7, __aeabi_i2d, double, int)
W1(8, __aeabi_d2iz, int, double)
W1(9, __aeabi_d2uiz, unsigned, double)
W2(10, __aeabi_dcmpeq, int, double, double)
W2(11, __aeabi_dcmplt, int, double, double)
W2(12, __aeabi_dcmple, int, double, double)
W2(13, __aeabi_dcmpge, int, double, double)
W2(14, __aeabi_dcmpgt, int, double, double)
W2(15, __aeabi_dcmpun, int, double, double)
// double libm (inclusive of the runtime routines they call inside the C library)
#define L1(IDX, NAME) \
    extern double AA NAME(double a); \
    double AA __wrap_##NAME(double a) { uint32_t t = DWTC; double r = NAME(a); dg_lc[IDX] += DWTC - t; dg_ln[IDX]++; return r; }
L1(0, log) L1(1, log10) L1(2, sqrt) L1(3, sin) L1(4, cos)
const char* const dg_pname[DG_NPRIM] = { "dadd", "dsub", "dmul", "ddiv", "f2d", "d2f", "ui2d", "i2d", "d2iz", "d2uiz", "dcmpeq", "dcmplt", "dcmple", "dcmpge", "dcmpgt", "dcmpun" };
const char* const dg_lname[DG_NLIBM] = { "log", "log10", "sqrt", "sin", "cos" };
