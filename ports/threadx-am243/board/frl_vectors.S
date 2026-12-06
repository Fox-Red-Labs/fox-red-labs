@ Fox Red Labs: exception vectors and IRQ entry for ThreadX on the AM243x R5F with the SDK's VIM driver.
@ The vector table replaces the SDK's HwiP_armv7r_vectors_nortos_asm.o (same layout, same boot code); IRQ goes to
@ ThreadX's context save, then to frl_irq_dispatch_c in board/main.c (the SDK's VIM dispatcher steps: read the VIM, call the
@ HwiP callback registered for the interrupt, acknowledge it), then to ThreadX's context restore.
@ The other exceptions use the SDK's own handlers (HwiP_*_handler in libnortos).

    .arm
    .section ".vectors","ax",%progbits
    .align 2
    .global _vectors
    .type   _vectors,%function
_vectors:
    LDR pc, reset_addr
    LDR pc, undefined_addr
    LDR pc, svc_addr
    LDR pc, prefetch_abort_addr
    LDR pc, data_abort_addr
    LDR pc, reserved_addr
    LDR pc, irq_addr
    LDR pc, fiq_addr
reset_addr:          .long _c_int00
undefined_addr:      .long HwiP_undefined_handler
svc_addr:            .long HwiP_svc_handler
prefetch_abort_addr: .long HwiP_prefetch_abort_handler
data_abort_addr:     .long HwiP_data_abort_handler
reserved_addr:       .long HwiP_reserved_handler
irq_addr:            .long frl_tx_irq_entry
fiq_addr:            .long HwiP_fiq_handler

    .text
    .align 2
    .global frl_tx_irq_entry
    .type   frl_tx_irq_entry,%function
frl_tx_irq_entry:
    B       _tx_thread_context_save         @ saves the interrupted context, returns to __tx_irq_processing_return

    .global __tx_irq_processing_return
    .type   __tx_irq_processing_return,%function
__tx_irq_processing_return:
    BL      frl_irq_dispatch_c              @ VIM dispatcher (board/main.c): runs the registered callback
    B       _tx_thread_context_restore      @ may switch threads

@ Called from main() on the system-mode stack: leave interrupts off, change to supervisor mode (ThreadX's scheduler
@ expects it: it returns to threads with LDM ...^, which needs an SPSR) and enter the kernel. Never returns.
    .global frl_kernel_start
    .type   frl_kernel_start,%function
frl_kernel_start:
    CPSID   if
    CPS     #0x13
    B       _tx_initialize_kernel_enter

@ _tx_initialize_low_level: called by ThreadX in supervisor mode with interrupts off. Takes the IRQ-mode stack pointer
@ the SDK's boot code set up as ThreadX's system stack, points the free-memory pointer at a static block and starts the
@ two timers (the tick itself stays masked until the scheduler enables interrupts).
    .global _tx_initialize_low_level
    .type   _tx_initialize_low_level,%function
_tx_initialize_low_level:
    PUSH    {r4, lr}
    CPS     #0x12                           @ IRQ mode, read its stack pointer
    MOV     r1, sp
    CPS     #0x13                           @ back to supervisor mode
    LDR     r2, =_tx_thread_system_stack_ptr
    STR     r1, [r2]
    LDR     r1, =frl_tx_free_memory
    LDR     r2, =_tx_initialize_unused_memory
    STR     r1, [r2]
    BL      frl_tick_start
    POP     {r4, lr}
    BX      lr
    .end
