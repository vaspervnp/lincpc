;=============================================================================
; lzhcore.asm - the letters of an -lh5- archive, for lzh.h (plan item 238)
;
; In assembler because a song of three minutes took a minute and a half: a letter was 3 ms in C++, bit after bit, and is
; 0.3 here. tools/mkblob.py makes it relocatable; desk_call(core, state): the state (IX) is that of lz_unpack:
;       0 the bits that come next (16)          16 the table of letters (9 bits)
;       2 the byte behind them                  18 the tree: left
;       3 how many of its bits are left         20 right
;       4 letters left in the block             22 the lengths of the letters' codes
;       6 the place in the window               24 the table of distances (6 bits)
;       8 where to stop there                   26 the lengths of their codes
;       10 the window                           28 not 0: damaged
;       12 the input, 14 where to stop there
; It ends when the block, the room or the input does; the stops leave room for one letter (256 bytes; 8 of the input).
;=============================================================================
        org BLORG
WIN     equ 8192
NC      equ 510
NP      equ 14
core:   ld hl,4
        add hl,sp
        ld e,(hl)
        inc hl
        ld d,(hl)
        push ix
        push de
        pop ix
        exx                             ; HL' = the input
        ld l,(ix+12)
        ld h,(ix+13)
        exx
        ld l,(ix+0)                     ; HL = the bits, E the next byte, D how many of it
        ld h,(ix+1)
        ld e,(ix+2)
        ld d,(ix+3)
        ld a,d
        or a
        jr nz,z_loop
        call z_next
z_loop: ld a,(ix+4)                     ; more in the block?
        or (ix+5)
        jp z,z_end
        push hl                         ; room in the window?
        push de
        ld l,(ix+6)
        ld h,(ix+7)
        ld e,(ix+8)
        ld d,(ix+9)
        or a
        sbc hl,de
        pop de
        pop hl
        jp nc,z_end
        exx                             ; input?
        ld e,(ix+14)
        ld d,(ix+15)
        push hl
        or a
        sbc hl,de
        pop hl
        exx
        jp nc,z_end
        ld a,(ix+4)
        sub 1
        ld (ix+4),a
        jr nc,z_let
        dec (ix+5)
; ---- a letter
z_let:  ld a,l                          ; BC = the first nine bits x 2
        ld c,h
        ld b,0
        add a,a
        rl c
        rl b
        add a,a
        rl c
        rl b
        res 0,c
        push hl
        ld l,(ix+16)
        ld h,(ix+17)
        add hl,bc
        ld c,(hl)
        inc hl
        ld b,(hl)
        pop hl
        ld a,l                          ; longer than nine: down the tree, by the bits from the tenth on
        add a,a
z_tree: push hl
        ld hl,NC-1
        or a
        sbc hl,bc
        pop hl
        jr nc,z_leaf
        add a,a
        call z_down
        jr z_tree
z_leaf: push bc                         ; its length: so many bits are done with
        push hl
        ld l,(ix+22)
        ld h,(ix+23)
        add hl,bc
        ld b,(hl)
        pop hl
        call z_skip
        pop bc
        ld a,b
        or a
        jr nz,z_copy
        push hl                         ; a byte
        push de
        ld e,(ix+6)
        ld d,(ix+7)
        ld l,(ix+10)
        ld h,(ix+11)
        add hl,de
        ld (hl),c
        inc de
        ld (ix+6),e
        ld (ix+7),d
        pop de
        pop hl
        jp z_loop
; ---- bytes that were there before: BC - 253 of them
z_copy: inc c                           ; (256 + n: C is n, and it is n + 3 bytes, 256 at most)
        inc c
        inc c
        push bc                         ; C: the length, 0 is 256
        ld a,h                          ; the distance's code: its first six bits x 2
        srl a
        and #7E
        ld c,a
        ld b,0
        push hl
        ld l,(ix+24)
        ld h,(ix+25)
        add hl,bc
        ld c,(hl)
        pop hl
        ld a,c
        cp NP
        jr c,z_pleaf
        push hl                         ; the tree, by the bits from the seventh on
        ld a,6
z_p6:   add hl,hl
        dec a
        jr nz,z_p6
z_ptre: add hl,hl
        push hl
        call z_down
        pop hl
        ld a,c
        cp NP
        jr nc,z_ptre
        pop hl
z_pleaf:
        push bc
        push hl
        ld l,(ix+26)
        ld h,(ix+27)
        ld b,0
        add hl,bc
        ld b,(hl)
        pop hl
        call z_skip
        pop bc
        ld a,c                          ; 0, 1: that; else 1 and so many bits less one behind it
        ld bc,0
        or a
        jr z,z_dist
        inc c
        dec a
        jr z,z_dist
z_bits: sla e
        adc hl,hl
        rl c
        rl b
        dec d
        call z,z_next
        dec a
        jr nz,z_bits
z_dist: pop af                          ; (the length was C of the pair: F)
        push hl
        push de
        push af
        ld l,(ix+6)                     ; from: the place - the distance - 1, round the window
        ld h,(ix+7)
        scf
        sbc hl,bc
        ld a,h
        and WIN/256-1
        ld h,a
        ex de,hl                        ; DE = from
        pop bc                          ; C = the length
        ld b,0
        ld a,c
        or a
        jr nz,z_len
        inc b
z_len:  ld hl,WIN                       ; up to the window's end first?
        or a
        sbc hl,de
        or a
        sbc hl,bc
        jr nc,z_one
        add hl,bc                       ; so many until there
        push bc
        ld b,h
        ld c,l
        push hl
        call z_move
        pop de
        pop hl
        or a
        sbc hl,de
        ld b,h
        ld c,l
        ld de,0
z_one:  call z_move
        pop de
        pop hl
        jp z_loop

z_move: push de                         ; BC bytes from place DE to where it is, which goes on
        ld l,(ix+6)
        ld h,(ix+7)
        push hl
        add hl,bc
        ld (ix+6),l
        ld (ix+7),h
        pop hl
        ld e,(ix+10)
        ld d,(ix+11)
        add hl,de
        ex (sp),hl
        add hl,de
        pop de
        ldir                            ; (upwards, byte by byte: a run copies itself)
        ret

; the tree: BC = the child of BC, right if carry. Keeps HL, DE, A
z_down: push hl
        push de
        ld l,(ix+18)
        ld h,(ix+19)
        jr nc,z_side
        ld l,(ix+20)
        ld h,(ix+21)
z_side: add hl,bc
        add hl,bc
        ld c,(hl)
        inc hl
        ld b,(hl)
        pop de
        pop hl
        ret

z_skip: ld a,b                          ; B bits are done with
        or a
        ret z
z_sk:   sla e
        adc hl,hl
        dec d
        call z,z_next
        djnz z_sk
        ret
z_next: exx
        ex af,af'
        ld a,(hl)
        inc hl
        exx
        ld e,a
        ex af,af'
        ld d,8
        ret

z_end:  ld (ix+0),l
        ld (ix+1),h
        ld (ix+2),e
        ld (ix+3),d
        exx
        ld (ix+12),l
        ld (ix+13),h
        exx
        pop ix
        ret
