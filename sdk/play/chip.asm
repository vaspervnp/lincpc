;=============================================================================
; chip.asm - fourteen registers of the AY chip at once, for playay.cpp (plan item 238)
;
; In assembler because the chip is behind two ports that need all of BC in the address, with nothing in between: the interrupt
; reads the keyboard through the same chip, so each register is written with interrupts off (some 50 microseconds).
; tools/mkblob.py makes it relocatable; desk_call(chip, registers, clock): the stack has the return address, the address, those.
;       clock 0: the song is for a chip of 1 MHz as the Amstrad's; 1: of 2 MHz (Atari ST), the periods are halved;
;       2: of 1.77 MHz (Spectrum), they are 9/16
; Register 13 begins an envelope anew even with the value that it has, so #FF there is: leave it.
;=============================================================================
        org BLORG
chip:   ld hl,4
        add hl,sp
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld c,(hl)                       ; C: the clock
        ex de,hl
        ld de,c_regs                    ; a copy, to be changed
        push bc
        ld bc,14
        ldir
        pop bc
        ld hl,c_regs                    ; the tones
        ld b,3
c_tone: ld e,(hl)
        inc hl
        ld a,(hl)
        and 15                          ; (the high bits are the Atari's timers')
        ld d,a
        ex de,hl
        call c_per
        ex de,hl
        ld (hl),d
        dec hl
        ld (hl),e
        inc hl
        inc hl
        djnz c_tone
        ld a,(hl)                       ; the noise
        and 31
        ld l,a
        ld h,0
        call c_per
        ld a,l
        ld (c_regs+6),a
        ld a,c                          ; the envelope: 16 bits, which times 9 would be too many
        or a
        jr z,c_vol
        ld hl,(c_regs+11)
        srl h
        rr l
        dec a
        jr z,c_env
        ld d,h                          ; 1/2 + 1/16
        ld e,l
        ld b,3
c_e:    srl d
        rr e
        djnz c_e
        add hl,de
c_env:  ld (c_regs+11),hl
c_vol:  ld hl,c_regs+7                  ; the mixer: port A stays the keyboard's
        ld a,(hl)
        and #3F
        ld (hl),a
        ld b,3
c_v:    inc hl
        ld a,(hl)
        and 31
        ld (hl),a
        djnz c_v
        ld hl,c_regs
        ld e,0                          ; E: the register
c_reg:  ld d,(hl)
        inc hl
        ld a,e
        cp 13
        jr nz,c_wr
        ld a,d
        inc a
        ret z
c_wr:   di
        ld b,#F4
        out (c),e                       ; its number
        ld bc,#F6C0
        out (c),c
        xor a
        out (c),a
        ld b,#F4
        out (c),d                       ; its value
        ld bc,#F680
        out (c),c
        out (c),a
        ei
        inc e
        ld a,e
        cp 14
        jr c,c_reg
        ret

c_per:  ld a,c                          ; HL, 12 bits, a period of this chip. Keeps BC, DE
        or a
        ret z
        dec a
        jr nz,c_916
        inc hl
        srl h
        rr l
        ret
c_916:  push de
        ld d,h
        ld e,l
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,de
        ld de,8                         ; (to the nearest)
        add hl,de
        ld a,4
c_4:    srl h
        rr l
        dec a
        jr nz,c_4
        pop de
        ret
c_regs: ds 14
