; UPTIME.COM: prints the board's millisecond counter as UP=hhhhhhhh (hex), read from the cycle counter through
; I/O port F0 (the first read latches the count and returns its top byte; F1 to F3 return the rest).
; Written for this port. BDOS 2 prints a character.
        org 100h
        in a,(0F0h)
        ld (buf),a
        in a,(0F1h)
        ld (buf+1),a
        in a,(0F2h)
        ld (buf+2),a
        in a,(0F3h)
        ld (buf+3),a
        ld de,msg
        ld c,9
        call 5
        ld hl,buf
        ld b,4
next:   ld a,(hl)
        push hl
        push bc
        call hexb
        pop bc
        pop hl
        inc hl
        djnz next
        ld de,crlf
        ld c,9
        call 5
        jp 0
hexb:   push af
        rrca
        rrca
        rrca
        rrca
        call nib
        pop af
nib:    and 0Fh
        add a,'0'
        cp '9'+1
        jr c,pr
        add a,7
pr:     ld e,a
        ld c,2
        call 5
        ret
msg:    db 'UP=$'
crlf:   db 13,10,'$'
buf:    ds 4
