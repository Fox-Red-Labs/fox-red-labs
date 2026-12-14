/* Forced into every file of an RTOS build (build_rtos.sh). CubeMX writes configUSE_PORT_OPTIMISED_TASK_SELECTION 1 for a Cortex-M3 or M4 project:
 * the kernel then asks its port for three macros that find the highest ready priority with the CLZ instruction. The Cortex-M0+ port in TI's SDK has
 * none (the core has no CLZ), so an ST project's own FreeRTOSConfig.h did not link. Here they are in C: the compiler's count-leading-zeros routine does
 * the work. Same result as the kernel's generic search; configMAX_PRIORITIES up to 32, as on the ST side. */
#ifndef FR_RTOS_PORT_H
#define FR_RTOS_PORT_H
#ifndef portGET_HIGHEST_PRIORITY
#define portRECORD_READY_PRIORITY(uxPriority, uxReadyPriorities) ((uxReadyPriorities) |= (1UL << (uxPriority)))
#define portRESET_READY_PRIORITY(uxPriority, uxReadyPriorities)  ((uxReadyPriorities) &= ~(1UL << (uxPriority)))
#define portGET_HIGHEST_PRIORITY(uxTopPriority, uxReadyPriorities) ((uxTopPriority) = (31UL - (unsigned long)__builtin_clzl((unsigned long)(uxReadyPriorities))))
#endif
#endif
