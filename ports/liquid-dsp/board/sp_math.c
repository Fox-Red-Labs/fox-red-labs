// Single-precision stand-ins for the two double libm calls that dominate the AGC and Kaiser blocks (VARIANT=sp only).
// build.sh renames the undefined references to log and log10 in copies of liquid-dsp's object files to these functions; the library source is not touched.
// Cost: the result has single-precision accuracy (about 7 digits), not double. Argument: liquid assigns every result to a float.
#include <math.h>
double __sp_log(double x)   { return (double)logf((float)x); }
double __sp_log10(double x) { return (double)log10f((float)x); }
