/* TinyMaix port settings for this repository's builds: the same file serves the LP-MSPM0L1306 image and the Mac reference build
 * (-DHOST_BUILD). It replaces third-party/tinymaix/include/tm_port.h (it comes first in the include path); upstream is not edited.
 * Plain C backend (TM_ARCH_CPU), least-memory layers (TM_OPT0), int8 model. */
#ifndef __TM_PORT_H
#define __TM_PORT_H

#define TM_ARCH_CPU         (0)
#define TM_ARCH_ARM_SIMD    (1)
#define TM_ARCH_ARM_NEON    (2)
#define TM_ARCH_ARM_MVEI    (3)
#define TM_ARCH_RV32P       (4)
#define TM_ARCH_RV64V       (5)
#define TM_ARCH_CSKYV2      (6)
#define TM_ARCH_X86_SSE2    (7)

#define TM_OPT0             (0)
#define TM_OPT1             (1)
#define TM_OPT2             (2)

/******************************* PORT CONFIG  ************************************/
#define TM_ARCH         TM_ARCH_CPU
#define TM_OPT_LEVEL    TM_OPT0
#define TM_MDL_TYPE     TM_MDL_INT8
#define TM_FASTSCALE    (0)
#define TM_LOCAL_MATH   (0)
#define TM_ENABLE_STAT  (0)
/* Scratch arrays of tm_layers.c. Upstream's defaults (1000, 25, 3*3*256) need 6.4 kB of RAM on their own; build with
 * -DTM_DEFAULT_SCRATCH to get them. The MNIST model needs at most 16 channels, a 3x3 kernel and 3*3*8 kernel*channels. */
#ifdef TM_DEFAULT_SCRATCH
#define TM_MAX_CSIZE    (1000)
#define TM_MAX_KSIZE    (5*5)
#define TM_MAX_KCSIZE   (3*3*256)
#else
#define TM_MAX_CSIZE    (16)
#define TM_MAX_KSIZE    (3*3)
#define TM_MAX_KCSIZE   (3*3*8)
#endif

#define TM_INLINE       __attribute__((always_inline)) static inline
#define TM_WEAK         __attribute__((weak))

#ifdef HOST_BUILD
#define tm_malloc(x)    malloc(x)
#define tm_free(x)      free(x)
#define TM_PRINTF(...) printf(__VA_ARGS__)
#else
#define tm_malloc(x)    ((void*)0)      /* the model needs none: the main buffer is static (sub_size is 0) */
#define tm_free(x)      ((void)0)
#define TM_PRINTF(...)  ((void)0)
#endif
#define TM_DBG(...)    TM_PRINTF("###L%d: ",__LINE__);TM_PRINTF(__VA_ARGS__);
#define TM_DBGL()      TM_PRINTF("###L%d\n",__LINE__);

/******************************* DBG TIME CONFIG (unused here) ************************************/
#define TM_GET_US()        (0u)
#define TM_DBGT_INIT()
#define TM_DBGT_START()
#define TM_DBGT(x)

#define TM_EN_PERF 0
#define  TM_GET_TICK(x)
#define  TM_TICK_PERUS
#define  TM_PERF_REG(x)
#define  TM_PERF_EXTREG(x)
#define  TM_PERF_INIT(x)
#define  TM_PERF_START(x)
#define  TM_PERF_ADD(x)
#define  TM_PERF_PRINT(x)

#endif
