/* Glue between FreeRTOS in TI's MSPM0 SDK and the STM32 HAL layer. Compiled with every RTOS build; does nothing a plain program notices.
 *  - static allocation: the two memory callbacks the kernel asks for when configSUPPORT_STATIC_ALLOCATION is 1 (the layer's own FreeRTOSConfig.h does that; ST's configs do not)
 *  - the heap-failure and stack-overflow hooks stay weak, a program defines them when it sets the matching config switch
 */
#include "FreeRTOS.h"
#include "task.h"
#include "timers.h"

#if ( configSUPPORT_STATIC_ALLOCATION == 1 )
void vApplicationGetIdleTaskMemory( StaticTask_t **ppxIdleTaskTCBBuffer, StackType_t **ppxIdleTaskStackBuffer, configSTACK_DEPTH_TYPE *puxIdleTaskStackSize )
{
    static StaticTask_t xIdleTaskTCB; static StackType_t uxIdleTaskStack[ configMINIMAL_STACK_SIZE ];
    *ppxIdleTaskTCBBuffer = &xIdleTaskTCB; *ppxIdleTaskStackBuffer = uxIdleTaskStack; *puxIdleTaskStackSize = configMINIMAL_STACK_SIZE;
}
#if ( configUSE_TIMERS == 1 )
void vApplicationGetTimerTaskMemory( StaticTask_t **ppxTimerTaskTCBBuffer, StackType_t **ppxTimerTaskStackBuffer, configSTACK_DEPTH_TYPE *puxTimerTaskStackSize )
{
    static StaticTask_t xTimerTaskTCB; static StackType_t uxTimerTaskStack[ configTIMER_TASK_STACK_DEPTH ];
    *ppxTimerTaskTCBBuffer = &xTimerTaskTCB; *ppxTimerTaskStackBuffer = uxTimerTaskStack; *puxTimerTaskStackSize = configTIMER_TASK_STACK_DEPTH;
}
#endif
#endif

#if ( configUSE_NEWLIB_REENTRANT == 1 )   /* see reent.h in this folder: the kernel switches this pointer, the C library here never reads it */
struct _reent *_impure_ptr;
#endif
