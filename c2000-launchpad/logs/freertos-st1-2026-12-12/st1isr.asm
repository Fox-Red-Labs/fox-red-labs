; CPU timer 0 entry: store the stack pointer the CPU left at interrupt entry, then go to the C handler.
; calib_loop: a loop at a known address, used once at start to find where the return address sits below that pointer.
    .global t0_isr, t0_isr_c, t0_entry_sp, calib_loop, calib_end, calib_have
    .sect ".text:st1isr"
t0_isr:
    PUSH    AR1H:AR0H
    MOVZ    AR0, @SP
    SUBB    XAR0, #2
    MOVW    DP, #t0_entry_sp
    MOVL    @t0_entry_sp, XAR0
    POP     AR1H:AR0H
    LB      t0_isr_c
calib_loop:
    MOVW    DP, #calib_have
cl1:
    MOV     AL, @calib_have
    SB      cl1, EQ
    LRETR
calib_end:
    NOP
