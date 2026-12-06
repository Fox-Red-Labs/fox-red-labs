; PATN: writes PATN.DAT (64 records, byte i of record r is 7*r + 3*i + 5 modulo 256), then reads it back and compares every byte.
; PATN V skips the writing and only verifies the file already on the disk. Prints PATN OK 64 / PATN VERIFY OK 64 / PATN BAD n.
; Written for this port.
        org 100h
        ld a,(5Dh)
        cp 'V'
        jp z,verify
        ld c,19
        ld de,fcb
        call 5
        ld c,22
        ld de,fcb
        call 5
        cp 0FFh
        jp z,bad
        ld a,5
        ld (base),a
        ld a,64
        ld (cnt),a
wrec:   ld hl,80h
        ld a,(base)
        ld b,128
wfill:  ld (hl),a
        inc hl
        add a,3
        djnz wfill
        ld c,26
        ld de,80h
        call 5
        ld c,21
        ld de,fcb
        call 5
        or a
        jp nz,bad
        ld a,(base)
        add a,7
        ld (base),a
        ld a,(cnt)
        dec a
        ld (cnt),a
        jp nz,wrec
        ld c,16
        ld de,fcb
        call 5
        cp 0FFh
        jp z,bad
verify: xor a
        ld (fcb+12),a       ; extent
        ld (fcb+32),a       ; current record
        ld c,15             ; open
        ld de,fcb
        call 5
        cp 0FFh
        jp z,bad
        ld a,5
        ld (base),a
        ld a,64
        ld (cnt),a
rrec:   ld c,26
        ld de,80h
        call 5
        ld c,20             ; read sequential
        ld de,fcb
        call 5
        or a
        jp nz,bad
        ld hl,80h
        ld a,(base)
        ld b,128
rcmp:   cp (hl)
        jp nz,bad
        inc hl
        add a,3
        djnz rcmp
        ld a,(base)
        add a,7
        ld (base),a
        ld a,(cnt)
        dec a
        ld (cnt),a
        jp nz,rrec
        ld c,20             ; the next read must report end of file
        ld de,fcb
        call 5
        or a
        jp z,bad
        ld a,(5Dh)
        cp 'V'
        jr z,vok
        ld de,okmsg
        jr say
vok:    ld de,vokmsg
say:    ld c,9
        call 5
        jp 0
bad:    ld de,badmsg
        ld c,9
        call 5
        jp 0
okmsg:  db 'PATN OK 64',13,10,'$'
vokmsg: db 'PATN VERIFY OK 64',13,10,'$'
badmsg: db 'PATN BAD',13,10,'$'
base:   db 0
cnt:    db 0
fcb:    db 0,'PATN    ','DAT'
        ds 24
