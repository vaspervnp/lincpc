;=============================================================================
; port.asm - bytes to the printer port, for lpjob.cpp (plan item 233). In assembler
; because the port cannot be reached otherwise. tools/mkblob.py makes it relocatable.
;
; int port(p, n): how many of the n bytes the printer took before it was busy for longer
; than 2 ms. The CPC's cable has seven lines for a byte; the eighth, bit 7 of what goes to
; #EFxx, is the strobe. Whether the printer is busy is bit 6 of the 8255's port B (#F5xx):
; without a printer it reads 1.
;=============================================================================
        org BLORG
        ld hl,4                         ; (the address and where to go back come first)
        add hl,sp
        ld e,(hl)                       ; the bytes
        inc hl
        ld d,(hl)
        inc hl
        ld a,(hl)                       ; so many, 255 at most
        ex de,hl
        ld e,0                          ; sent
        ld d,a
        inc d
p_next: dec d
        jr z,p_end
        push de
        ld e,200
p_wait: ld bc,#F500
        in a,(c)
        and #40
        jr z,p_send
        dec e
        jr nz,p_wait
        pop de
        jr p_end
p_send: pop de
        ld b,#EF
        ld a,(hl)
        inc hl
        and #7F
        out (c),a
        or #80
        out (c),a                       ; (the strobe: half a millionth of a second is enough)
        nop
        and #7F
        out (c),a
        inc e
        jr p_next
p_end:  ld l,e
        ld h,0
        ret
