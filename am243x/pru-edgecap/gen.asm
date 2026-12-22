; Fox Red Labs edge-capture bench, generator: PRU0 of ICSSG0 drives R30 bit 16 (pad PRG0_PRU0_GPO16) with pulses of known width.
; Table in shared RAM (0x10000): [0] go flag, [1] number of rows, [2] done magic written here, [3] gap loops, rows at 0x10010: (n, reps).
; A pulse is high for 2n+2 PRU cycles (set, mov, n x (sub+qbne at 2 cycles), clr), low for 2g+4 cycles between pulses.
    .retain
    .retainrefs
    .global main
    .sect ".text"
main:
    zero    &r0, 120
    clr     r30, r30, 16
    ldi32   r1, 0x10000
wait:
    lbbo    &r2, r1, 0, 4
    qbeq    wait, r2, 0
    lbbo    &r3, r1, 4, 4          ; rows
    lbbo    &r9, r1, 12, 4         ; gap loops
    ldi32   r4, 0x10010
nextrow:
    lbbo    &r5, r4, 0, 8          ; r5 = n, r6 = reps
rep:
    set     r30, r30, 16
    mov     r7, r5
hl: sub     r7, r7, 1
    qbne    hl, r7, 0
    clr     r30, r30, 16
    mov     r8, r9
gl: sub     r8, r8, 1
    qbne    gl, r8, 0
    sub     r6, r6, 1
    qbne    rep, r6, 0
    add     r4, r4, 8
    sub     r3, r3, 1
    qbne    nextrow, r3, 0
    ldi32   r2, 0x600D600D
    sbbo    &r2, r1, 8, 4
    halt
