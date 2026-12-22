; Fox Red Labs edge-capture bench, capture: RTU_PRU0 of ICSSG0 reads R31 bit 16 (the pin PRU0 drives, through the ICSSG GPI path) every 2 cycles
; and writes one event (cycle stamp, new level) per edge into shared RAM at 0x18000, 8 bytes each, up to 4096 events.
; r5 is the running time in PRU cycles: +2 per poll, +K for the cycles the edge handler used (K calibrated in the bench, see README).
; Words at 0x10100: [0] 'RUN!' while running, [1] events written, [2] final r5, [3] 0xCAFE0001 when the buffer is full.
    .retain
    .retainrefs
    .global main
    .sect ".text"
K   .set 8
main:
    zero    &r0, 120
    ldi32   r1, 0x10100
    ldi32   r6, 0x18000
    ldi32   r7, 0x20000            ; end of the event buffer
    ldi32   r2, 0x52554E21         ; 'RUN!'
    sbbo    &r2, r1, 0, 4
lo: add     r5, r5, 2
    qbbc    lo, r31, 16
    mov     r8, r5
    ldi     r9, 1
    sbbo    &r8, r6, 0, 8
    add     r6, r6, 8
    qbeq    full, r6, r7
    add     r5, r5, K
hi: add     r5, r5, 2
    qbbs    hi, r31, 16
    mov     r8, r5
    ldi     r9, 0
    sbbo    &r8, r6, 0, 8
    add     r6, r6, 8
    qbeq    full, r6, r7
    add     r5, r5, K+1       ; the falling handler has one more instruction (qba lo)
    qba     lo
full:
    ldi32   r2, 0x18000
    sub     r3, r6, r2
    lsr     r3, r3, 3
    sbbo    &r3, r1, 4, 4
    sbbo    &r5, r1, 8, 4
    ldi32   r2, 0xCAFE0001
    sbbo    &r2, r1, 12, 4
    halt
