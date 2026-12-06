/* TI Arm Clang 5.1.1's __divdf3 (the soft double divide the Cortex-M33 calls) returns 0 for x/0 and 0/0, where IEEE 754 and
 * JavaScript need Infinity and NaN. The linker has no --wrap, so this file defines __aeabi_ddiv (the entry the compiler calls;
 * the library's is a one-line jump to __divdf3 in its own object, which is then not pulled in). Special cases are handled here and
 * every other pair goes to the library's __divdf3. */
#include <stdint.h>
#include <string.h>
__attribute__((pcs("aapcs"))) double __divdf3(double a, double b);
static uint64_t bits(double d) { uint64_t u; memcpy(&u, &d, 8); return u; }
static double fromb(uint64_t u) { double d; memcpy(&d, &u, 8); return d; }
__attribute__((pcs("aapcs"))) double __aeabi_ddiv(double a, double b)
{
    uint64_t ua = bits(a), ub = bits(b), sign = (ua ^ ub) & 0x8000000000000000ull;
    uint64_t ea = (ua >> 52) & 0x7ff, eb = (ub >> 52) & 0x7ff, ma = ua & 0xfffffffffffffull, mb = ub & 0xfffffffffffffull;
    const uint64_t INF = 0x7ff0000000000000ull, QNAN = 0x7ff8000000000000ull;
    if ((ea == 0x7ff && ma) || (eb == 0x7ff && mb)) return fromb(QNAN);          /* NaN in */
    if (ea == 0x7ff) return fromb(eb == 0x7ff ? QNAN : (sign | INF));            /* inf/inf is NaN, inf/x is inf */
    if (eb == 0x7ff) return fromb(sign);                                         /* x/inf is zero */
    if (eb == 0 && mb == 0) return fromb((ea == 0 && ma == 0) ? QNAN : (sign | INF));   /* x/0 */
    return __divdf3(a, b);
}
