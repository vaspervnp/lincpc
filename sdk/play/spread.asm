;=============================================================================
; spread.asm - n values of a register, one after the other, into n frames of fourteen (store.h, plan item 238)
;
; In assembler because the loop goes 700 times a second: 0.2 ms a value in C++, a seventh of the Z80's time, 0.015 here.
; desk_call(spread, from, to, n)
;=============================================================================
        org BLORG
spread: ld hl,4
        add hl,sp
        ld c,(hl)
        inc hl
        ld b,(hl)
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld a,(hl)
        ld h,b
        ld l,c
        ld b,a
s_one:  ld a,(hl)
        inc hl
        ld (de),a
        ld a,e
        add a,14
        ld e,a
        jr nc,s_next
        inc d
s_next: djnz s_one
        ret
