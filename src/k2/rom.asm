;-----------------------------------------------------------------------------
; sys_romread - system call 62 (plan item 77): read bytes of an upper ROM.
; A = ROM slot (0-31), HL = address in it (#C000-#FFFF), DE = user buffer,
; C = count (1-128). Out: HL = count, or CF=1 A=EINVAL.
;
; cpkrom (/sbin) reads the package manager this way out of the ROMs LCP1 and
; LCP2. Kernel code in user bank 1, like gfx.asm: the window keeps this bank
; while the ROM is in, and nothing touches the stack meanwhile (the stack is
; in HIGH, where the ROM would answer the reads). The M4 board's slot is put
; back, as m4_rom_copy (k2/m4.asm) leaves it.
;-----------------------------------------------------------------------------
sys_romread:
        ld b,a                          ; B = slot
        ld a,c
        dec a
        cp 128
        jr nc,.inval                    ; C = 1..128
        ld (rr_n),a
        ld a,h
        cp #C0
        jr c,.inval
        ld a,c
        dec a
        add a,l
        ld a,h
        adc a,0                         ; the last byte past #FFFF?
        jr c,.inval
        ld a,b
        cp 32
        jr nc,.inval
        push de                         ; the user's buffer
        ld d,a                          ; D = slot
        ld a,i                          ; P/V: were interrupts on?
        push af
        di
        ld bc,#DF00
        out (c),d
        ld bc,#7F00
        ld a,(ga_mode)
        and #F7                         ; upper ROM in
        out (c),a
        ld de,kbuf
        ld a,(rr_n)
        ld c,a
        ld b,0
        inc bc
        ldir
        ld bc,#7F00
        ld a,(ga_mode)
        out (c),a                       ; upper ROM out
        ld a,(hw_m4)
        or a
        jr z,.kept
        dec a
        ld bc,#DF00
        out (c),a
.kept   pop af
        jp po,.copy
        ei
.copy   pop de
        ld hl,kbuf
        ld a,(rr_n)
        ld c,a
        ld b,0
        inc bc
        push bc
        call uto
        pop hl
        or a
        ret
.inval  ld a,EINVAL
        scf
        ret
rr_n:   ds 1                            ; count - 1
