; PUTF name.ext: reads console lines (BDOS 10) until an empty line and writes them to the file, each ended CR LF, padded with ^Z.
; Written for this port.
        org 100h
        ld hl,2000h
        ld (ptr),hl
        ld c,19             ; delete a file of that name, ignore the result
        ld de,5Ch
        call 5
        ld c,22             ; make
        ld de,5Ch
        call 5
        cp 0FFh
        jp z,fail
loop:   ld de,line
        ld c,10             ; read a line with echo
        call 5
        ld de,crlf
        ld c,9
        call 5
        ld a,(line+1)
        or a
        jp z,done
        ld c,a
        ld b,0
        ld hl,line+2
        ld de,(ptr)
        ldir
        ld a,13
        ld (de),a
        inc de
        ld a,10
        ld (de),a
        inc de
        ld (ptr),de
        jp loop
done:   ld de,(ptr)
pad:    ld a,1Ah
        ld (de),a
        inc de
        ld a,e
        and 7Fh
        jr nz,pad
        ld (endp),de
        ld hl,2000h
        ld (cur),hl
wloop:  ld de,(cur)
        ld c,26             ; DMA address
        call 5
        ld de,5Ch
        ld c,21             ; write sequential
        call 5
        or a
        jp nz,fail
        ld hl,(cur)
        ld de,128
        add hl,de
        ld (cur),hl
        ex de,hl
        ld hl,(endp)
        or a
        sbc hl,de
        jp nz,wloop
        ld de,5Ch
        ld c,16             ; close
        call 5
        cp 0FFh
        jp z,fail
        ld de,okmsg
        ld c,9
        call 5
        jp 0
fail:   ld de,badmsg
        ld c,9
        call 5
        jp 0
okmsg:  db 'PUTF OK',13,10,'$'
badmsg: db 'PUTF FAIL',13,10,'$'
crlf:   db 13,10,'$'
ptr:    dw 0
endp:   dw 0
cur:    dw 0
line:   db 100,0
        ds 102
