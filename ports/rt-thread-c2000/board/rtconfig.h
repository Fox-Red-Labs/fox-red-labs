/* RT-Thread v5.3.0 configuration for the LAUNCHXL-F2800137 (TMS320F2800137, C28x, 36 kB RAM).
 * Written for this port from the F28379D package's rtconfig.h; every line that differs is a size or a device choice.
 * On the C28x a "byte" is 16 bits, so every size below that RT-Thread counts in bytes (stacks, heap, buffers) counts 16-bit words. */
#ifndef RT_CONFIG_H__
#define RT_CONFIG_H__

#define SOC_TMS320F28X
#define RT_USING_LIBC

#define RT_NAME_MAX 8
#define RT_CPUS_NR 1
#define RT_ALIGN_SIZE 4
#define RT_THREAD_PRIORITY_8
#define RT_THREAD_PRIORITY_MAX 8
#define RT_TICK_PER_SECOND 1000
#define RT_USING_IDLE_HOOK
#define RT_IDLE_HOOK_LIST_SIZE 2
#define IDLE_THREAD_STACK_SIZE 384

#define RT_USING_DEBUG
#define RT_DEBUGING_ASSERT

#define RT_USING_SEMAPHORE
#define RT_USING_MUTEX
#define RT_USING_EVENT
#define RT_USING_MAILBOX
#define RT_USING_MESSAGEQUEUE

#define RT_USING_MEMPOOL
#define RT_USING_SMALL_MEM
#define RT_USING_SMALL_MEM_AS_HEAP
#define RT_USING_HEAP
#define RT_USING_DEVICE
#define RT_USING_DEVICE_OPS
#define RT_USING_CONSOLE
#define RT_CONSOLEBUF_SIZE 128
#define RT_CONSOLE_DEVICE_NAME "scia"
#define RT_VER_NUM 0x50300
#define RT_BACKTRACE_LEVEL_MAX_NR 32

#define ARCH_CPU_STACK_GROWS_UPWARD
#define ARCH_TIDSP
#define ARCH_TIDSP_C28X

#define RT_USING_COMPONENTS_INIT
#define RT_USING_USER_MAIN
#define RT_MAIN_THREAD_STACK_SIZE 512
#define RT_MAIN_THREAD_PRIORITY 6
#define RT_USING_MSH
#define RT_USING_FINSH
#define FINSH_USING_MSH
#define FINSH_THREAD_NAME "tshell"
#define FINSH_THREAD_PRIORITY 5
#define FINSH_THREAD_STACK_SIZE 1280
#define FINSH_USING_HISTORY
#define FINSH_HISTORY_LINES 3
#define FINSH_USING_SYMTAB
#define FINSH_CMD_SIZE 64
#define MSH_USING_BUILT_IN_COMMANDS
#define FINSH_USING_DESCRIPTION
#define FINSH_ARG_MAX 6

#include "rtconfig_project.h"

#endif
