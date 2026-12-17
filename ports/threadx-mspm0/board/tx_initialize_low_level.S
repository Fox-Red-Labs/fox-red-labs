@ ThreadX low-level initialisation for the LP-MSPM0L1306 (Cortex-M0+, 32 MHz).
@ Written for this board after upstream's example (third-party/threadx/ports/cortex_m0/gnu/example_build/tx_initialize_low_level.S, MIT):
@ the clock is 32 MHz and the tick 1,000 per second, there is no linker symbol for unused memory
@ (the test creates every object from static arrays), and the vector table is TI's start-up file.
    .global  _tx_initialize_unused_memory
    .global  _tx_timer_interrupt

SYSTEM_CLOCK      =   32000000
SYSTICK_CYCLES    =   ((SYSTEM_CLOCK / 1000) - 1)

    .text
    .align 4
    .syntax unified

    .global  _tx_initialize_low_level
    .thumb_func
_tx_initialize_low_level:
    CPSID   i                                       @ interrupts off during initialisation
    LDR     r0, =_tx_initialize_unused_memory
    MOVS    r1, #0                                  @ no dynamic memory is handed out
    STR     r1, [r0]
    LDR     r0, =0xE000E000                         @ SysTick for 1,000 Hz from the CPU clock
    LDR     r1, =0
    STR     r1, [r0, #0x10]                         @ control off
    STR     r1, [r0, #0x18]                         @ counter clear
    LDR     r1, =SYSTICK_CYCLES
    STR     r1, [r0, #0x14]                         @ reload
    LDR     r1, =0x7                                @ CPU clock, interrupt, enable
    STR     r1, [r0, #0x10]
    LDR     r1, =0xFF000000                         @ SVCall lowest
    LDR     r0, =0xE000ED1C
    STR     r1, [r0]
    LDR     r1, =0x40FF0000                         @ SysTick priority 1 of 0..3, PendSV lowest
    LDR     r0, =0xE000ED20
    STR     r1, [r0]
    BX      lr

    .global  SysTick_Handler
    .thumb_func
SysTick_Handler:
    PUSH    {r0, lr}
    BL      _tx_timer_interrupt
    POP     {r0, r1}
    MOV     lr, r1
    BX      lr
