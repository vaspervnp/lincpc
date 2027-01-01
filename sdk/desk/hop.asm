;=============================================================================
; hop.asm - the next byte of a text that is one of some (finder.cpp, plan item 245)
;
; In assembler because every byte of every file goes through it: 10 microseconds each, 70 in C++.
; desk_call(hop, from, table, 0, 0): the table is 256 bytes at a whole page, 1 for those that are looked for; one of them
; has to stand behind the text. What comes is the place where it stopped. No address of its own is in it.
;=============================================================================
        org BLORG
hop:    ld hl,4
        add hl,sp
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        inc hl
        ld a,(hl)                       ; (the table's page)
        ex de,hl
        ld d,a
hop_1:
        repeat 8
        ld e,(hl)
        ld a,(de)
        inc hl
        or a
        jr nz,hop_2
        rend
        jr hop_1
hop_2:  dec hl
        ret
