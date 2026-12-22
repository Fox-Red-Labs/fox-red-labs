; Fox Red Labs edge-capture bench, latency generator: PRU0 of ICSSG0 waits for the R5F's command word at 0x10040 in shared RAM
; (1 = set R30 bit 16, 2 = clear it), does it, and writes 0 back. RTU_PRU0 (cap.asm) logs the resulting edge. The R5F times
; command-write to edge-logged with its cycle counter (800 MHz).
    .retain
    .retainrefs
    .global main
    .sect ".text"
main:
    zero    &r0, 120
    clr     r30, r30, 16
    ldi32   r1, 0x10040
    ldi     r4, 0
lp: lbbo    &r2, r1, 0, 4
    qbeq    st, r2, 1
    qbeq    cl, r2, 2
    qba     lp
st: set     r30, r30, 16
    sbbo    &r4, r1, 0, 4
    qba     lp
cl: clr     r30, r30, 16
    sbbo    &r4, r1, 0, 4
    qba     lp
