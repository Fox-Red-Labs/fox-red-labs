/* config for SpeexDSP 1.2.1 on the R5F and on the Mac: the same choices as the host reference (configure defaults:
 * float build with smallft, fixed build with kiss fft, VAR_ARRAYS), no assembly, no SIMD. SPX_FIXED selects the fixed build. */
#ifndef SPX_CONFIG_H
#define SPX_CONFIG_H
#define EXPORT
#define PACKAGE_VERSION "1.2.1"
#define VAR_ARRAYS 1
#ifdef SPX_FIXED
#define FIXED_POINT 1
#define USE_KISS_FFT 1
#else
#define FLOATING_POINT 1
#define USE_SMALLFT 1
#endif
#endif
