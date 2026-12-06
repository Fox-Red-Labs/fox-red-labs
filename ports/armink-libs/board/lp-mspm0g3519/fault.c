/* Fault handlers for CmBacktrace on the LP-MSPM0G3519. Same three steps as the CC2340R5 start-up file and CmBacktrace's own cmb_fault.S:
 * LR (the exception return value) and SP (the main stack with the stacked registers on top) go to cm_backtrace_fault, then the board
 * resets itself in fault_finished(). The NMI handler prints which non-maskable cause fired (index in SYSCTL.NMIIIDX) and resets. */
#include <stdint.h>
#include <ti/devices/msp/msp.h>
#include "hal.h"
extern void cm_backtrace_fault(uint32_t fault_handler_lr, uint32_t fault_handler_sp);
extern void fault_finished(void);

__attribute__((naked)) void HardFault_Handler(void)
{
    __asm volatile("mov r0, lr\n"
                   "mov r1, sp\n"
                   "bl cm_backtrace_fault\n"
                   "bl fault_finished\n"
                   "b .\n");
}
void NMI_Handler(void)
{
    hal_printf("NMI idx=%u\n", (unsigned)SYSCTL->SOCLOCK.NMIIIDX);
    hal_reset();
}
