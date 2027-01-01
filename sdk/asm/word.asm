;=============================================================================
; word.asm - a name out of a line, in small letters (asm.cpp, plan item 251)
;
; In assembly because every word of a source goes through it twice: 20 microseconds a letter, 230 in C++ (a seventh of all
; the assembler's time). desk_call(word, p, to): the name that begins at p is copied to `to` with a 0 behind it, 40 letters of
; it at most; what comes is how many letters of the line it has, 0: no name begins there. It has no address of its own in it.
;=============================================================================
        org BLORG
word:   ld hl,4
        add hl,sp
        ld c,(hl)
        inc hl
        ld b,(hl)                       ; BC = p
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)                       ; DE = to
        ld hl,0
        ld a,(bc)
        cp '0'
        jr c,w_sign
        cp '9'+1
        jr c,w_end                      ; (a digit does not begin one)
w_sign: ld a,(bc)
w_test: cp 'a'
        jr nc,w_low
        cp 'A'
        jr nc,w_cap
        cp '.'
        jr z,w_put
        cp '0'
        jr c,w_end
        cp '9'+1
        jr c,w_put
        cp '@'
        jr z,w_put
        jr w_end
w_low:  cp 'z'+1
        jr nc,w_end
w_put:  ld (de),a
        inc bc
        inc l
        ld a,l
        cp 41
        jr nc,w_sign                    ; (the 41st and on lie on the last one's place)
        inc de
        jr w_sign
w_cap:  cp 'Z'+1
        jr nc,w_und
        add a,32
        jr w_put
w_und:  cp '_'
        jr z,w_put
w_end:  xor a
        ld (de),a
        ld h,a
        ret
