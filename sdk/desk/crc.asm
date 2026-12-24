;=============================================================================
; crc.asm - CRC-32 of a piece of memory, for crc.h (plan item 203): 30 us a byte, in
; C++ 150. tools/mkblob.py makes it relocatable.
;
; crc(p, n, state, page): the state is the CRC so far inverted, low byte first; from
; `page` on lie the table's four pages, the lowest bytes of its 256 numbers first.
;=============================================================================
        org BLORG
        ld hl,4                         ; (the address and where to go back come first)
        add hl,sp
        ld e,(hl)                       ; the bytes
        inc hl
        ld d,(hl)
        inc hl
        ld c,(hl)                       ; so many
        inc hl
        ld b,(hl)
        inc hl
        push de
        ld e,(hl)                       ; the state
        inc hl
        ld d,(hl)
        inc hl
        ld a,(hl)
        ld (c_page+1),a
        pop hl
        ld a,b
        or c
        ret z
        push de
        ld a,c                          ; n as two counts: the inner one from its low byte
        dec bc
        inc b
        ld c,b
        ld b,a
        exx
        pop hl
        push hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld c,(hl)
        inc hl
        ld b,(hl)
c_next: exx
        ld a,(hl)
        inc hl
        exx
        xor e
        ld l,a
c_page: ld h,0
        ld a,(hl)
        xor d
        ld e,a
        inc h
        ld a,(hl)
        xor c
        ld d,a
        inc h
        ld a,(hl)
        xor b
        ld c,a
        inc h
        ld b,(hl)
        exx
        djnz .more
        dec c
        jr z,.done
.more   exx
        jr c_next
.done   exx
        pop hl
        ld (hl),e
        inc hl
        ld (hl),d
        inc hl
        ld (hl),c
        inc hl
        ld (hl),b
        exx
        ret
