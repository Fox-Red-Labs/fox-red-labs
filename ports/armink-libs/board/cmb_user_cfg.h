#ifndef _CMB_USER_CFG_H_
#define _CMB_USER_CFG_H_
extern void hal_printf(const char *fmt, ...);
#define cmb_println(...)               hal_printf(__VA_ARGS__); hal_printf("\n")
#define CMB_USING_BARE_METAL_PLATFORM
#define CMB_CPU_PLATFORM_TYPE          CMB_CPU_ARM_CORTEX_M0
#define CMB_USING_DUMP_STACK_INFO
#endif
