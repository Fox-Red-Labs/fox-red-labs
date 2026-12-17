/*
    Vector table of the TI MSPM0G518x for ChibiOS's crt0_v6m.S. Written for this port.
    It is the layout of ChibiOS's vectors.S with the 32 device lines named as in the
    MSPM0 SDK's start-up file (GROUP0_IRQHandler ... DMA_IRQHandler), so the HAL port's
    handlers keep the SDK names. Licensed under the Apache License, Version 2.0.
*/
#define _FROM_ASM_
#include "cmparams.h"

#if !defined(__DOXYGEN__)

        .syntax unified
        .cpu    cortex-m0
        .thumb

        .section    .vectors, "ax"
        .align      4
        .globl      _vectors
_vectors:
        .long       __main_stack_end__
        .long       Reset_Handler
        .long       NMI_Handler
        .long       HardFault_Handler
        .long       0, 0, 0, 0, 0, 0, 0
        .long       SVC_Handler
        .long       0, 0
        .long       PendSV_Handler
        .long       SysTick_Handler
        .long       GROUP0_IRQHandler, GROUP1_IRQHandler, TIMB0_IRQHandler, 0
        .long       ADC0_IRQHandler, 0, USBFS0_IRQHandler, 0
        .long       0, UC0_IRQHandler, UC1_IRQHandler, I2S0_IRQHandler
        .long       NPU_IRQHandler, UC2_IRQHandler, UC3_IRQHandler, 0
        .long       TIMG0_IRQHandler, TIMG6_IRQHandler, TIMA0_IRQHandler, 0
        .long       TIMG7_IRQHandler, 0, 0, 0
        .long       0, 0, 0, 0
        .long       AESADV_IRQHandler, 0, LFSS_IRQHandler, DMA_IRQHandler

        .text
        .align      2
        .thumb_func
        .weak       Reset_Handler
        .globl      Reset_Handler
Reset_Handler:
        ldr         r0, =_crt0_entry
        bx          r0

        .thumb_func
        .weak       NMI_Handler, HardFault_Handler, SVC_Handler, PendSV_Handler, SysTick_Handler
        .weak       GROUP0_IRQHandler, GROUP1_IRQHandler, TIMB0_IRQHandler, ADC0_IRQHandler
        .weak       USBFS0_IRQHandler, UC0_IRQHandler, UC1_IRQHandler, I2S0_IRQHandler
        .weak       NPU_IRQHandler, UC2_IRQHandler, UC3_IRQHandler, TIMG0_IRQHandler
        .weak       TIMG6_IRQHandler, TIMA0_IRQHandler, TIMG7_IRQHandler, AESADV_IRQHandler
        .weak       LFSS_IRQHandler, DMA_IRQHandler
        .globl      _unhandled_exception
        .thumb_func
NMI_Handler:
HardFault_Handler:
SVC_Handler:
PendSV_Handler:
SysTick_Handler:
GROUP0_IRQHandler:
GROUP1_IRQHandler:
TIMB0_IRQHandler:
ADC0_IRQHandler:
USBFS0_IRQHandler:
UC0_IRQHandler:
UC1_IRQHandler:
I2S0_IRQHandler:
NPU_IRQHandler:
UC2_IRQHandler:
UC3_IRQHandler:
TIMG0_IRQHandler:
TIMG6_IRQHandler:
TIMA0_IRQHandler:
TIMG7_IRQHandler:
AESADV_IRQHandler:
LFSS_IRQHandler:
DMA_IRQHandler:
_unhandled_exception:
        b           _unhandled_exception

#endif /* !defined(__DOXYGEN__) */
