; ST0 test for the RT-Thread port (LAUNCHXL-F2800137). Assembly, because the point is to run code whose result depends on
; ST0's mode bits (OVM, SXM, PM, TC) with no compiler-generated prolog in between.
;   st0_entry_shim   thread entry: records ST0 and three mode-dependent results at the thread's FIRST instruction,
;                    then restores the compiler's modes and branches to the C entry st0_c_entry(param).
;   st0_workA/B/C    set their own modes, loop AL times checking ST0's mode bits and three mode-dependent results,
;                    return the error count in AL; each restores the compiler's modes before returning.
;   st0_isr          CPU timer 0 interrupt: deliberately changes the mode bits, then returns with IRET.
; Compiler-presumed function-entry modes (SPRU514 section 7.2.2, Table 7-4): OVM=0 and PM=no shift (SPM 0). The compiler makes no entry presumption for SXM; the shim sets SXM before branching to C.
    .def    st0_entry_shim, st0_workA, st0_workB, st0_workC, st0_isr
    .ref    st0_c_entry, st0_isr_count

    .data
    .align  2
st0_m1:   .word 0xFFFF, 0
st0_max:  .long 0x7FFFFFFF
expA_prod:.long 1312            ; 3000*7=21000, PM right 4
expA_sxm: .long 0xFFFFFFFF
expA_ovm: .long 0x7FFFFFFF
expB_prod:.long 328             ; 21000 >> 6 (PM right 6)
expB_sxm: .long 0x0000FFFF
expB_ovm: .long 0x80000000
expC_prod:.long 42000           ; left 1
expC_sxm: .long 0x0000FFFF
expC_ovm: .long 0x7FFFFFFF
    .bss    st0_cntA, 1
    .bss    st0_errA, 1
    .bss    st0_cntB, 1
    .bss    st0_errB, 1
    .bss    st0_cntC, 1
    .bss    st0_errC, 1

    .text
    .asmfunc
st0_entry_shim:
    PUSH    ST0
    POP     AL
    MOV     *+XAR4[0],AL            ; rec[0] = ST0 at the first instruction
    MOV     T,#3000
    MPY     P,T,#7
    MOVL    ACC,P<<PM               ; 21000 shifted by the thread's PM
    MOVL    *+XAR4[2],ACC
    MOVW    DP,#st0_m1
    MOV     ACC,@st0_m1             ; 0xFFFF sign-extended only if SXM=1
    MOVL    *+XAR4[4],ACC
    MOVW    DP,#st0_max
    MOVL    ACC,@st0_max
    ADD     ACC,#1                  ; saturates only if OVM=1
    MOVL    *+XAR4[6],ACC
    SPM     0                       ; from here on the compiler's modes, whatever the frame held
    CLRC    OVM
    SETC    SXM
    LB      st0_c_entry             ; XAR4 still holds the parameter; the thread's return address (RPC) is its exit function
    .endasmfunc

; The three workers below are generated from one template (st0test_asm.asm is the file that is built).
; ST0 bits compared in the workers: PM(9:7), TC(2), OVM(1), SXM(0) = mask 0x0387.

    .asmfunc
st0_workA:
    MOVW    DP,#st0_cntA
    MOV     @st0_cntA,AL
    MOV     @st0_errA,#0
    SETC   OVM
    SETC   SXM
    SETC    TC
    SPM     -4
wA_loop:
    PUSH    ST0
    POP     AL
    AND     AL,#0x0387
    CMP     AL,#0x0287
    SB      wA_err,NEQ
    MOV     T,#3000
    MPY     P,T,#7
    MOVL    ACC,P<<PM
    MOVW    DP,#expA_prod
    CMPL    ACC,@expA_prod
    SB      wA_err,NEQ
    PUSH    ST0
    POP     AL
    AND     AL,#0x0387
    CMP     AL,#0x0287
    SB      wA_err,NEQ
    MOVW    DP,#st0_m1
    MOV     ACC,@st0_m1
    MOVW    DP,#expA_sxm
    CMPL    ACC,@expA_sxm
    SB      wA_err,NEQ
    MOVW    DP,#st0_max
    MOVL    ACC,@st0_max
    ADD     ACC,#1
    MOVW    DP,#expA_ovm
    CMPL    ACC,@expA_ovm
    SB      wA_err,NEQ
wA_next:
    MOVW    DP,#st0_cntA
    DEC     @st0_cntA
    SB      wA_loop,NEQ
    SPM     0
    CLRC    OVM
    SETC    SXM
    MOVW    DP,#st0_errA
    MOV     AL,@st0_errA
    LRETR
wA_err:
    MOVW    DP,#st0_errA
    INC     @st0_errA
    SB      wA_next,UNC
    .endasmfunc

    .asmfunc
st0_workB:
    MOVW    DP,#st0_cntB
    MOV     @st0_cntB,AL
    MOV     @st0_errB,#0
    CLRC   OVM
    CLRC   SXM
    CLRC    TC
    SPM     -6
wB_loop:
    PUSH    ST0
    POP     AL
    AND     AL,#0x0387
    CMP     AL,#0x0380
    SB      wB_err,NEQ
    MOV     T,#3000
    MPY     P,T,#7
    MOVL    ACC,P<<PM
    MOVW    DP,#expB_prod
    CMPL    ACC,@expB_prod
    SB      wB_err,NEQ
    PUSH    ST0
    POP     AL
    AND     AL,#0x0387
    CMP     AL,#0x0380
    SB      wB_err,NEQ
    MOVW    DP,#st0_m1
    MOV     ACC,@st0_m1
    MOVW    DP,#expB_sxm
    CMPL    ACC,@expB_sxm
    SB      wB_err,NEQ
    MOVW    DP,#st0_max
    MOVL    ACC,@st0_max
    ADD     ACC,#1
    MOVW    DP,#expB_ovm
    CMPL    ACC,@expB_ovm
    SB      wB_err,NEQ
wB_next:
    MOVW    DP,#st0_cntB
    DEC     @st0_cntB
    SB      wB_loop,NEQ
    SPM     0
    CLRC    OVM
    SETC    SXM
    MOVW    DP,#st0_errB
    MOV     AL,@st0_errB
    LRETR
wB_err:
    MOVW    DP,#st0_errB
    INC     @st0_errB
    SB      wB_next,UNC
    .endasmfunc

    .asmfunc
st0_workC:
    MOVW    DP,#st0_cntC
    MOV     @st0_cntC,AL
    MOV     @st0_errC,#0
    SETC   OVM
    CLRC   SXM
    SETC    TC
    SPM     1
wC_loop:
    PUSH    ST0
    POP     AL
    AND     AL,#0x0387
    CMP     AL,#0x0006
    SB      wC_err,NEQ
    MOV     T,#3000
    MPY     P,T,#7
    MOVL    ACC,P<<PM
    MOVW    DP,#expC_prod
    CMPL    ACC,@expC_prod
    SB      wC_err,NEQ
    PUSH    ST0
    POP     AL
    AND     AL,#0x0387
    CMP     AL,#0x0006
    SB      wC_err,NEQ
    MOVW    DP,#st0_m1
    MOV     ACC,@st0_m1
    MOVW    DP,#expC_sxm
    CMPL    ACC,@expC_sxm
    SB      wC_err,NEQ
    MOVW    DP,#st0_max
    MOVL    ACC,@st0_max
    ADD     ACC,#1
    MOVW    DP,#expC_ovm
    CMPL    ACC,@expC_ovm
    SB      wC_err,NEQ
wC_next:
    MOVW    DP,#st0_cntC
    DEC     @st0_cntC
    SB      wC_loop,NEQ
    SPM     0
    CLRC    OVM
    SETC    SXM
    MOVW    DP,#st0_errC
    MOV     AL,@st0_errC
    LRETR
wC_err:
    MOVW    DP,#st0_errC
    INC     @st0_errC
    SB      wC_next,UNC
    .endasmfunc

    .asmfunc
st0_isr:                                ; CPU timer 0, 1.7. The hardware has saved T:ST0, ACC, P, AR1:AR0, DP:ST1, DBGSTAT:IER and the PC.
    SETC    OVM                         ; change every mode bit the threads depend on, then return
    CLRC    SXM
    SETC    TC
    SPM     -2
    MOVW    DP,#0x30                    ; CPU timer 0 is at 0x0C00; TCR at 0x0C04; TIF (bit 15) is cleared by writing 1
    OR      @4,#0x8000
    MOVW    DP,#st0_isr_count
    MOVL    ACC,@st0_isr_count          ; a 32-bit count; ACC is saved by the hardware
    ADDB    ACC,#1
    MOVL    @st0_isr_count,ACC
    MOVW    DP,#0x33                    ; PIEACK at 0x0CE1: acknowledge group 1
    MOV     @0x21,#1
    IRET
    .endasmfunc
