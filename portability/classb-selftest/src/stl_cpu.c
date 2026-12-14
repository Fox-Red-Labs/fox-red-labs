#include "stl.h"
/* CPU register test for Cortex-M0+ (Armv6-M, Thumb-1): r0 to r12, the flags N Z C V, PRIMASK, MSP, LR.
 * Not tested: PSP and CONTROL (the code runs on MSP only), PC (a wrong PC fails every other test). The caller's registers are kept.
 * Conditional branches in Thumb-1 reach 254 bytes, so every check skips over an unconditional branch to the failure exit. */
#if defined(__arm__)
extern uint32_t stl_cpu_test_asm(void);
__asm__(
  ".syntax unified\n.thumb\n.text\n.align 2\n"
  ".macro FAIL_IF_NE\n beq 1f\n b stl_cpu_fail\n1:\n.endm\n"
  ".macro FAIL_IF_EQ\n bne 1f\n b stl_cpu_fail\n1:\n.endm\n"
  ".macro FAIL_IF_PL\n bmi 1f\n b stl_cpu_fail\n1:\n.endm\n"
  ".macro FAIL_IF_MI\n bpl 1f\n b stl_cpu_fail\n1:\n.endm\n"
  ".macro FAIL_IF_CC\n bcs 1f\n b stl_cpu_fail\n1:\n.endm\n"
  ".macro FAIL_IF_CS\n bcc 1f\n b stl_cpu_fail\n1:\n.endm\n"
  ".macro FAIL_IF_VC\n bvs 1f\n b stl_cpu_fail\n1:\n.endm\n"
  ".macro FAIL_IF_VS\n bvc 1f\n b stl_cpu_fail\n1:\n.endm\n"
  ".macro LOWREG r\n movs \\r, r0\n cmp \\r, r0\n FAIL_IF_NE\n.endm\n"
  ".macro HIGHREG r\n mov \\r, r0\n mov r1, \\r\n cmp r1, r0\n FAIL_IF_NE\n.endm\n"
  ".macro PATTERN p\n ldr r0, =\\p\n LOWREG r1\n LOWREG r2\n LOWREG r3\n LOWREG r4\n LOWREG r5\n LOWREG r6\n LOWREG r7\n"
  " HIGHREG r8\n HIGHREG r9\n HIGHREG r10\n HIGHREG r11\n HIGHREG r12\n"
  " ldr r1, =\\p\n movs r0, r1\n cmp r0, r1\n FAIL_IF_NE\n.endm\n"
  ".macro SPPAT p\n mov r0, sp\n ldr r1, =\\p\n mov sp, r1\n mov r2, sp\n mov sp, r0\n cmp r1, r2\n FAIL_IF_NE\n.endm\n"
  ".global stl_cpu_test_asm\n.type stl_cpu_test_asm,%function\n.thumb_func\n"
  "stl_cpu_test_asm:\n"
  " push {r4-r7, lr}\n mov r4, r8\n mov r5, r9\n mov r6, r10\n mov r7, r11\n push {r4-r7}\n mrs r0, primask\n push {r0}\n"
  " PATTERN 0xAAAAAAAA\n PATTERN 0x55555555\n"
  /* flags, each one set and clear */
  " movs r0, #0\n FAIL_IF_NE\n"
  " movs r0, #1\n FAIL_IF_EQ\n"
  " movs r0, #0\n subs r0, r0, #1\n FAIL_IF_PL\n"
  " movs r0, #1\n adds r0, r0, #1\n FAIL_IF_MI\n"
  " ldr r0, =0xFFFFFFFF\n adds r0, r0, #1\n FAIL_IF_CC\n"
  " movs r0, #1\n adds r0, r0, #1\n FAIL_IF_CS\n"
  " ldr r0, =0x7FFFFFFF\n adds r0, r0, #1\n FAIL_IF_VC\n"
  " movs r0, #1\n adds r0, r0, #1\n FAIL_IF_VS\n"
  /* PRIMASK: set, read back, clear, read back */
  " cpsid i\n mrs r1, primask\n movs r2, #1\n cmp r1, r2\n FAIL_IF_NE\n"
  " cpsie i\n mrs r1, primask\n movs r2, #0\n cmp r1, r2\n FAIL_IF_NE\n"
  /* MSP and LR with interrupts off; sp is put back before any check */
  " cpsid i\n SPPAT 0xAAAAAAA8\n SPPAT 0x55555554\n"
  " ldr r1, =0xAAAAAAAA\n mov lr, r1\n mov r2, lr\n cmp r1, r2\n FAIL_IF_NE\n"
  " ldr r1, =0x55555555\n mov lr, r1\n mov r2, lr\n cmp r1, r2\n FAIL_IF_NE\n"
  " movs r0, #0\n b stl_cpu_ret\n"
  "stl_cpu_fail:\n movs r0, #1\n"
  "stl_cpu_ret:\n pop {r1}\n msr primask, r1\n pop {r4-r7}\n mov r8, r4\n mov r9, r5\n mov r10, r6\n mov r11, r7\n pop {r4-r7, pc}\n"
  ".ltorg\n"
);
stl_status_t stl_cpu_test(void) { return stl_cpu_test_asm() == 0 ? STL_PASS : STL_FAIL; }
#else
stl_status_t stl_cpu_test(void) { return STL_PASS; }   /* host build: there is no Cortex-M register file to test */
#endif
