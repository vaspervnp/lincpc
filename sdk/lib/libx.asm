;=============================================================================
; LinCPC SDK - the part of the library that only the C++ compiler needs:
; long (32 bits) and float (IEEE 754 single) numbers, and classes.
; tools/lcc.py includes it before libc.asm; as there, every routine sits in
; an "ifused" block and must come before the ones it uses.
;
; A long or a float lives in DEHL (DE the high word). An operation with two
; operands finds the left one on the stack (pushed DE first, then HL) and the
; right one in DEHL; it takes the left one off and leaves the result in DEHL.
; float follows IEEE 754 with rounding to the nearest (halves to even);
; numbers below 1.2e-38 count as 0 and there is no NaN.
;=============================================================================

;---- for C: string.h (the compiler on the PC only) --------------------------
; LX_V: what the variables that lie in the code start as. 0; tools/mklx.py assembles a program
; that may be started again from its code in memory (--keep) once more with 255 to find them.
ifndef LX_V
LX_V equ 0
endif

;---- pictures sent as PNG (mcpd's screenshots, sdk/mcp/shot.cpp: plan item 218). In assembler because every
; byte of a screen goes through here: a console full of text took 20 s with this in C++.
; The state, which the program keeps: +0 where the next byte goes  +2 bits that make no byte yet, +3 how many
; +4 so many bytes of the line above are owed  +6 bytes of the picture for one of the screen (1, 2, 4)  +7 the least run
; of bytes that are as above which is worth a match, +8 of one byte again and again  +9 the code of that distance
; +10 the code of a line's distance, +11 its extra bits, +12 how many  +13 the line, +15 the one above  +17 +19 Adler's
; sums a and b  +21 the line's first part: its length, the sum of its bytes (2), of the sums on the way (3)  +27 its
; second part (Mode 0: else the length is 0)  +33 to +37 scratch
ifused _png_line                        ; int png_line(char *st)   a line of 80 bytes, deflated against the one
_png_line:                              ;   above: 1, or 0: it is the same
        call __png_in
        ld (ix+33),0
        ld l,(ix+13)
        ld h,(ix+14)
        ld e,(ix+15)
        ld d,(ix+16)
        ld c,80
.next   ld a,(de)
        cp (hl)
        jr nz,.diff
        push hl
        push de
        ld b,0                          ; B bytes that are as above
.eq     inc b
        inc hl
        inc de
        dec c
        jr z,.far                       ; to the end of the line: more follows, its second copy
        ld a,(de)
        cp (hl)
        jr z,.eq
        ld a,(ix+4)
        or (ix+5)
        jr nz,.far                      ; (a match is open)
        ld a,b
        cp (ix+7)
        jr nc,.far
        add a,c                         ; too few: as if they were not
        ld c,a
        pop de
        pop hl
.diff   ld (ix+33),1
        ld a,(ix+4)
        or (ix+5)
        call nz,__png_owed
        ld a,(hl)
        ld (ix+34),a
        call __png_byte
        inc hl
        inc de
        dec c
        jr z,.end
        ld a,(ix+34)                    ; the same byte again?
        ld b,0
.run    cp (hl)
        jr nz,.ran
        inc b
        inc hl
        inc de
        dec c
        jr nz,.run
.ran    ld a,b
        cp (ix+8)
        jr c,.few
        push hl
        push de
        push bc
        call __png_times
        ld a,(ix+9)
        ld de,0
        call __png_copy
        pop bc
        pop de
        pop hl
        jr .more
.few    or a
        jr z,.more
        add a,c                         ; not worth it: back to them
        ld c,a
.back   dec hl
        dec de
        djnz .back
.more   ld a,c
        or a
        jr nz,.next
.end    ld l,(ix+33)
        ld h,0
        jp __png_out
.far    pop af
        pop af
        push hl
        call __png_times
        ld a,l
        add a,(ix+4)
        ld (ix+4),a
        ld a,h
        adc a,(ix+5)
        ld (ix+5),a
        pop hl
        jr .more
endif
ifused _png_flush                       ; void png_flush(char *st)   what is owed of the line above
_png_flush:
        call __png_in
        ld a,(ix+4)
        or (ix+5)
        call nz,__png_owed
        jp __png_out
endif
ifused _png_put                         ; void png_put(char *st, int bits, int n)   n bits (9 at most), the lowest first
_png_put:
        call __png_in
        ld hl,6
        add hl,sp
        ld c,(hl)
        inc hl
        ld b,(hl)
        inc hl
        ld a,(hl)
        call __png_bits
        jp __png_out
endif
ifused _png_sums                        ; void png_sums(char *st)   the sums of the line's bytes, for png_adler
_png_sums:
        call __png_in
        ld l,(ix+13)
        ld h,(ix+14)
        push hl
        exx
        pop de                          ; DE' = the line (the bits' registers of __png_in are not wanted here, nor
        ld bc,__png_a1                  ; stored again), BC' = what a byte of it becomes
        exx
        ld a,(ix+6)
        cp 4
        jr z,.halves
        ld b,80
        call .part
        ld a,80
        bit 1,(ix+6)
        jr z,.len
        add a,a
.len    inc a                           ; (and the 0 in front of it)
        ld (ix+21),a
        ld (ix+27),0
        jr .out
.halves exx                             ; Mode 0: 320 bytes may add up to more than 16 bits hold
        ld bc,__png_a0
        exx
        ld b,40
        call .part
        ld (ix+21),161
        ld a,(ix+22)
        ld (ix+28),a
        ld a,(ix+23)
        ld (ix+29),a
        ld a,(ix+24)
        ld (ix+30),a
        ld a,(ix+25)
        ld (ix+31),a
        ld a,(ix+26)
        ld (ix+32),a
        ld b,40
        call .part
        ld b,5                          ; the two change places: the first half was done first
        push ix
        pop hl
        ld de,22
        add hl,de
        push hl
        ld de,6
        add hl,de
        pop de
.swap   ld a,(de)
        ld c,(hl)
        ld (hl),a
        ld a,c
        ld (de),a
        inc hl
        inc de
        djnz .swap
        ld (ix+27),160
.out    pop ix
        ret
.part   ld hl,0                         ; B bytes of the screen: DE = the sum, CHL that of the sums on the way
        ld d,h
        ld e,h
        ld c,h
        ld a,(ix+6)
        dec a
        jr z,.p1
        dec a
        jr z,.p2
.p4     exx
        ld a,(de)
        inc de
        ld l,a
        ld h,0
        add hl,bc
        ld a,(hl)
        exx
        call .add
        call .add
        exx
        inc h
        ld a,(hl)
        exx
        call .add
        call .add
        djnz .p4
        jr .done
.p2     exx
        ld a,(de)
        inc de
        ld l,a
        ld h,0
        add hl,bc
        ld a,(hl)
        exx
        add a,e
        ld e,a
        jr nc,.p21
        inc d
.p21    add hl,de
        jr nc,.p22
        inc c
.p22    exx
        inc h
        ld a,(hl)
        exx
        add a,e
        ld e,a
        jr nc,.p23
        inc d
.p23    add hl,de
        jr nc,.p24
        inc c
.p24    djnz .p2
        jr .done
.p1     exx
        ld a,(de)
        inc de
        exx
        add a,e
        ld e,a
        jr nc,.p11
        inc d
.p11    add hl,de
        jr nc,.p12
        inc c
.p12    djnz .p1
.done   ld (ix+22),e
        ld (ix+23),d
        ld (ix+24),l
        ld (ix+25),h
        ld (ix+26),c
        ret
.add    push af
        add a,e
        ld e,a
        jr nc,.a1
        inc d
.a1     add hl,de
        jr nc,.a2
        inc c
.a2     pop af
        ret
endif
ifused _png_adler                       ; void png_adler(char *st)   Adler's sums go on over the line, twice
_png_adler:
        call __png_in
        ld b,2
.twice  push bc
        push ix
        pop hl
        ld de,21
        add hl,de
        call .part
        call .part
        pop bc
        djnz .twice
        pop ix
        ret
.part   ld a,(hl)                       ; HL = a part: b += length x a + the sum of sums, a += the sum
        inc hl
        or a
        jr nz,.some
        ld de,5
        add hl,de
        ret
.some   push hl
        ld e,(ix+17)
        ld d,(ix+18)
        ld hl,0
        ld c,h
        ld b,8
.mul    add hl,hl
        rl c
        rla
        jr nc,.m0
        add hl,de
        jr nc,.m0
        inc c
.m0     djnz .mul
        ld e,(ix+19)
        ld d,(ix+20)
        add hl,de
        jr nc,.b0
        inc c
.b0     ex de,hl                        ; CDE
        pop hl
        push hl
        inc hl
        inc hl
        ld a,(hl)
        inc hl
        add a,e
        ld e,a
        ld a,(hl)
        inc hl
        adc a,d
        ld d,a
        ld a,(hl)
        adc a,c
        ld l,a                          ; modulo 65521: 65536 is 15
        ld h,0
        ld b,h
        ld c,l
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,hl
        or a
        sbc hl,bc
        call .mod
        ld (ix+19),l
        ld (ix+20),h
        pop hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        inc hl
        inc hl
        inc hl
        push hl
        ld l,(ix+17)
        ld h,(ix+18)
        call .mod
        ld (ix+17),l
        ld (ix+18),h
        pop hl
        ret
.mod    add hl,de                       ; HL + DE
        jr nc,.sm
        ld de,15
        add hl,de
.sm     ld a,h
        inc a
        ret nz
        ld a,l
        sub #F1
        ret c
        ld l,a
        ld h,0
        ret
endif
ifused __png_byte                       ; the literals of the screen's byte A. Keeps BC, DE, HL
__png_byte:
        push hl
        push bc
        ld l,a
        ld h,0
        ld a,(ix+6)
        dec a
        jr nz,.two
        ld a,l
        call __png_lit
        jr .done
.two    ld bc,__png_a1
        dec a
        jr z,.ab
        ld bc,__png_a0
        add hl,bc
        ld a,(hl)
        call __png_lit
        ld a,(hl)
        call __png_lit
        inc h
        ld a,(hl)
        call __png_lit
        jr .last
.ab     add hl,bc
        ld a,(hl)
        call __png_lit
        inc h
.last   ld a,(hl)
        call __png_lit
.done   pop bc
        pop hl
        ret
endif
ifused __png_lit                        ; a literal: deflate's fixed code, 8 bits, from 144 up 9. Keeps BC, DE, HL
__png_lit:
        push hl
        push bc
        ld bc,__png_rev
        ld h,0
        ld l,a
        cp 144
        jr nc,.nine
        add a,#30
        ld l,a
        add hl,bc
        ld c,(hl)
        ld b,0
        ld a,8
        jr .put
.nine   add hl,bc
        ld a,(hl)
        ld b,0
        scf
        rla
        rl b
        ld c,a
        ld a,9
.put    call __png_bits
        pop bc
        pop hl
        ret
endif
ifused __png_owed                       ; what is owed of the line above: a match so far back. Keeps BC, DE, HL
__png_owed:
        push hl
        push de
        push bc
        ld l,(ix+4)
        ld h,(ix+5)
        ld (ix+4),0
        ld (ix+5),0
        ld a,(ix+10)
        ld e,(ix+11)
        ld d,(ix+12)
        call __png_copy
        pop bc
        pop de
        pop hl
        ret
endif
ifused __png_copy                       ; a match of HL bytes (3 up), A = the distance's code, E = its extra bits, D = how many
__png_copy:
        ld (ix+35),a
        ld (ix+36),e
        ld (ix+37),d
.more   ld a,h                          ; 256 at a time, and never one or two left over
        or a
        ld de,0
        jr z,.last
        ld de,256
        dec a
        jr nz,.full
        ld a,l
        dec a                           ; (257 or 258: 253 of them)
        cp 2
        jr nc,.full
        ld de,253
.full   or a
        sbc hl,de
        ex de,hl
.last   push de                         ; DE = what is left, L = how many now (0: 256)
        ld a,l
        sub 3
        ld l,a                          ; length - 3, 0 to 253
        ld b,0                          ; B = its extra bits
.ex     cp 8
        jr c,.code
        srl a
        inc b
        jr .ex
.code   ld c,a
        ld a,b
        add a,a
        add a,a
        add a,c
        inc a                           ; the code, less 256
        push hl
        push bc
        ld bc,__png_rev
        ld h,0
        cp 24
        jr nc,.long
        ld l,a
        add hl,bc
        ld a,(hl)
        srl a
        ld c,a
        ld a,7
        jr .len
.long   add a,#C0-24
        ld l,a
        add hl,bc
        ld c,(hl)
        ld a,8
.len    ld b,0
        call __png_bits
        pop bc
        pop hl
        ld a,b
        or a
        jr z,.dist
        ld c,b
        xor a
.mask   scf
        rla
        djnz .mask
        and l
        ld l,c
        ld c,a
        ld a,l
        call __png_bits
.dist   ld b,0
        ld c,(ix+35)
        ld a,5
        call __png_bits
        ld a,(ix+37)
        or a
        jr z,.next
        ld c,(ix+36)
        call __png_bits
.next   pop hl
        ld a,h
        or l
        jr nz,.more
        ret
endif
ifused __png_times                      ; HL = B bytes of the screen as bytes of the picture
__png_times:
        ld l,b
        ld h,0
        ld a,(ix+6)
.more   rra
        ret c
        add hl,hl
        jr .more
endif
ifused __png_bits                       ; A bits of BC (9 at most), the lowest first. Keeps BC, DE, HL
__png_bits:
        push bc
        exx                             ; HL' where the next byte goes, E' the bits that wait, D' how many
        pop bc
        push hl
        ld h,b
        ld l,c
        ld b,d
        inc b
        jr .in
.shift  add hl,hl
.in     djnz .shift
        add a,d
        ld d,a
        ld a,l
        or e
        ld e,a
        ld b,h
        pop hl
        ld a,d
        sub 8
        jr c,.out
        ld (hl),e
        inc hl
        ld e,b
        ld d,a
        sub 8
        jr c,.out
        ld (hl),e
        inc hl
        ld e,0
        ld d,a
.out    exx
        ret
endif
ifused __png_in                         ; the state (the first argument) in IX, the caller's IX on the stack
__png_in:
        pop hl
        push ix
        push hl
        ld hl,6
        add hl,sp
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a
        push hl
        pop ix
        exx
        ld l,(ix+0)
        ld h,(ix+1)
        ld e,(ix+2)
        ld d,(ix+3)
        exx
        ret
endif
ifused __png_out                        ; and back (jp): the bits are stored, HL is what the function gives
__png_out:
        exx
        ld (ix+0),l
        ld (ix+1),h
        ld (ix+2),e
        ld (ix+3),d
        exx
        pop ix
        ret
endif
ifused __png_rev                        ; tables of 256: a byte's bits the other way round, and what a byte of the screen is in the picture: Mode 1, two bytes (each
__png_rev:                              ; dot twice, two bits a dot), Mode 0, two that both come twice (four bits a dot)
v=0
        repeat 256
        db (((v>>0)&1)<<7)|(((v>>1)&1)<<6)|(((v>>2)&1)<<5)|(((v>>3)&1)<<4)|(((v>>4)&1)<<3)|(((v>>5)&1)<<2)|(((v>>6)&1)<<1)|(((v>>7)&1))
v=v+1
        rend
__png_a1:
v=0
        repeat 256
        db (((v>>7)&1)<<6)|(((v>>3)&1)<<7)|(((v>>7)&1)<<4)|(((v>>3)&1)<<5)|(((v>>6)&1)<<2)|(((v>>2)&1)<<3)|(((v>>6)&1))|(((v>>2)&1)<<1)
v=v+1
        rend
v=0
        repeat 256
        db (((v>>5)&1)<<6)|(((v>>1)&1)<<7)|(((v>>5)&1)<<4)|(((v>>1)&1)<<5)|(((v>>4)&1)<<2)|(((v>>0)&1)<<3)|(((v>>4)&1))|(((v>>0)&1)<<1)
v=v+1
        rend
__png_a0:
v=0
        repeat 256
        db (((v>>7)&1)<<4)|(((v>>3)&1)<<5)|(((v>>5)&1)<<6)|(((v>>1)&1)<<7)|(((v>>7)&1))|(((v>>3)&1)<<1)|(((v>>5)&1)<<2)|(((v>>1)&1)<<3)
v=v+1
        rend
v=0
        repeat 256
        db (((v>>6)&1)<<4)|(((v>>2)&1)<<5)|(((v>>4)&1)<<6)|(((v>>0)&1)<<7)|(((v>>6)&1))|(((v>>2)&1)<<1)|(((v>>4)&1)<<2)|(((v>>0)&1)<<3)
v=v+1
        rend
endif
ifused _crc32                           ; void crc32(const char *p, int n, char *crc)   four bytes, the lowest first, as
_crc32:                                 ;   they go on (they begin as FF FF FF FF and end inverted). Two small tables
        push ix                         ;   instead of a large one: 95 us a byte
        ld ix,4
        add ix,sp
        ld l,(ix+4)
        ld h,(ix+5)
        push hl
        ld e,(ix+0)
        ld d,(ix+1)
        ld c,(ix+2)
        ld b,(ix+3)
        push de
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        push de
        ld e,(hl)
        inc hl
        ld d,(hl)
        exx
        pop hl                          ; DEHL' ... in the other set: DE high, HL low
        exx
        push de
        exx
        pop de
        exx
        pop de                          ; DE = the bytes, BC = how many
.next   ld a,b
        or c
        jr z,.done
        dec bc
        ld a,(de)
        inc de
        exx
        xor l
        ld l,h
        ld h,e
        ld e,d
        ld d,0
        exx
        push bc
        ld b,a
        and #F0                         ; (x 4 / 16: the second table's place is a quarter of it)
        rrca
        rrca
        ld c,a
        ld a,b
        ld b,0
        ld hl,.high
        add hl,bc
        call .xor
        and 15
        add a,a
        add a,a
        ld c,a
        ld hl,.low
        add hl,bc
        call .xor
        pop bc
        jr .next
.xor    push af
        ld a,(hl)
        inc hl
        exx
        xor l
        ld l,a
        exx
        ld a,(hl)
        inc hl
        exx
        xor h
        ld h,a
        exx
        ld a,(hl)
        inc hl
        exx
        xor e
        ld e,a
        exx
        ld a,(hl)
        exx
        xor d
        ld d,a
        exx
        pop af
        ret
.done   pop hl
        exx
        push de
        push hl
        exx
        pop de
        ld (hl),e
        inc hl
        ld (hl),d
        inc hl
        pop de
        ld (hl),e
        inc hl
        ld (hl),d
        pop ix
        ret
.low
        db #00,#00,#00,#00,#96,#30,#07,#77,#2C,#61,#0E,#EE,#BA,#51,#09,#99
        db #19,#C4,#6D,#07,#8F,#F4,#6A,#70,#35,#A5,#63,#E9,#A3,#95,#64,#9E
        db #32,#88,#DB,#0E,#A4,#B8,#DC,#79,#1E,#E9,#D5,#E0,#88,#D9,#D2,#97
        db #2B,#4C,#B6,#09,#BD,#7C,#B1,#7E,#07,#2D,#B8,#E7,#91,#1D,#BF,#90
.high
        db #00,#00,#00,#00,#64,#10,#B7,#1D,#C8,#20,#6E,#3B,#AC,#30,#D9,#26
        db #90,#41,#DC,#76,#F4,#51,#6B,#6B,#58,#61,#B2,#4D,#3C,#71,#05,#50
        db #20,#83,#B8,#ED,#44,#93,#0F,#F0,#E8,#A3,#D6,#D6,#8C,#B3,#61,#CB
        db #B0,#C2,#64,#9B,#D4,#D2,#D3,#86,#78,#E2,#0A,#A0,#1C,#F2,#BD,#BD
endif
ifused _base64                          ; void base64(const char *p, int threes, char *to)   three bytes, four characters
_base64:
        push ix
        ld ix,4
        add ix,sp
        ld l,(ix+0)
        ld h,(ix+1)
        ld b,(ix+2)
        ld e,(ix+4)
        ld d,(ix+5)
        push de
        pop ix                          ; IX = where to
.next   ld a,(hl)
        rrca
        rrca
        call .put
        ld a,(hl)
        inc hl
        and 3
        ld c,a
        ld a,(hl)
        rrca
        rrca
        rrca
        rrca
        push af
        and 15
        sla c
        sla c
        sla c
        sla c
        or c
        call .put
        pop af                          ; (the second byte, its halves changed)
        and #F0
        rrca
        rrca
        ld c,a
        inc hl
        ld a,(hl)
        rlca
        rlca
        and 3
        or c
        call .put
        ld a,(hl)
        inc hl
        call .put
        djnz .next
        pop ix
        ret
.put    and 63
        ld de,.abc
        add a,e
        ld e,a
        jr nc,.nc
        inc d
.nc     ld a,(de)
        ld (ix+0),a
        inc ix
        ret
.abc    db "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"
endif

ifused _gfx_sys                         ; int gfx_sys(int op, const void *p, int de, int c)   system call 58 with
_gfx_sys:                               ;   all its registers, for the requests of root's (GFX_LOOK to GFX_PUSH, unistd.h): 0, or -1
        ld hl,2
        add hl,sp
        ld a,(hl)
        inc hl
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        push de
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld c,(hl)
        pop hl
        SYS NR_GFX
        jp c,__err
        ld hl,0
        ret
endif

ifused _portread                        ; int portread(int select, int reg, int port)   out (select),reg; in (port)
_portread:                              ;   with no interrupt between them (hwtest: the clock's and the CRTC's
        ld hl,2                         ;   registers). C++ has no IN and no OUT
        add hl,sp
        ld c,(hl)
        inc hl
        ld b,(hl)
        inc hl
        ld a,(hl)
        inc hl
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        di
        out (c),a
        ld b,d
        ld c,e
        in l,(c)
        ei
        ld h,0
        ret
endif

ifused _memrun                          ; int memrun(const char *s, int n, int lo, int hi)
_memrun:                                ;   how many of the n bytes from s, one after the other, are
        ld hl,2                         ;   lo to hi (unsigned): runs of plain text found at once
        add hl,sp                       ;   (Terminal's output, the editors' rows) instead of a loop
        ld e,(hl)                       ;   of C a byte at a time
        inc hl
        ld d,(hl)
        inc hl
        ld c,(hl)
        inc hl
        ld b,(hl)                       ; BC = n
        inc hl
        ld a,(hl)
        inc hl
        inc hl
        ld h,(hl)
        ld l,a
        ex de,hl                        ; HL = s, E = lo, D = hi
        push hl
        bit 7,b
        jr nz,.end
.loop   ld a,b
        or c
        jr z,.end
        ld a,(hl)
        cp e
        jr c,.end
        cp d
        jr z,.in
        jr nc,.end
.in     inc hl
        dec bc
        jr .loop
.end    pop de
        or a
        sbc hl,de
        ret
endif
ifused _memsum                          ; int memsum(const char *s, int n)
_memsum:                                ;   a sum of n bytes that depends on their order (the sum
        pop bc                          ;   so far times 33, plus the byte): a row of a window told
        pop de                          ;   from what it showed before, some 50 microseconds a byte
        pop hl                          ;   instead of a loop of C. Two texts can have one sum, one
        push hl                         ;   in thousands: where that must not be, keep the text and
        push de                         ;   use memcmp. (Each byte turned one bit further, as it was,
        push bc                         ;   gave "12" and "24" one sum: plan item 152)
        ld b,h
        ld c,l                          ; BC = n, DE = s
        ld hl,0
        bit 7,b
        ret nz
.loop   ld a,b
        or c
        ret z
        push bc
        ld b,h
        ld c,l
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,bc
        pop bc
        ld a,(de)
        add a,l
        ld l,a
        jr nc,.nc
        inc h
.nc     inc de
        dec bc
        jr .loop
endif
; Becoming a user (root's: the desktop's login at boot, plan item 185, does what login does).
; Here and not in libc.asm: cc's library is the whole of that, in every program it makes.
ifused _setuid                          ; int setuid(int uid)   this process is that user from now on
_setuid:
        pop de
        pop hl
        push hl
        push de
        SYS NR_SETUID
        jr __xr0
endif
ifused _setgid                          ; int setgid(int gid)
_setgid:
        pop de
        pop hl
        push hl
        push de
        SYS NR_SETGID
        jr __xr0
endif
ifused _setgroups                       ; int setgroups(const int *four)   its other groups: four numbers, -1 none
_setgroups:
        pop de
        pop hl
        push hl
        push de
        SYS NR_SETGROUPS
        jr __xr0
endif
ifused _ttylogin                        ; int ttylogin(int fd, int uid, int on)   the terminal's session is that
_ttylogin:                              ;   user's from now on (on: 1), or over (0)
        ld hl,2
        add hl,sp
        ld a,(hl)                       ; the descriptor
        inc hl
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld c,(hl)
        ex de,hl                        ; HL = uid, C = on
        ld b,TIOCSLOGIN
        SYS NR_IOCTL
        jr __xr0
endif
ifused __xr0                            ; 0, or -1 with errno
__xr0:  ld hl,0
        ret nc
        ld l,a
        ld (_errno),hl
        ld hl,-1
        ret
endif
ifused _savepace                        ; int savepace(int work, int idle)
_savepace:                              ;   the save of the whole image (LINCPC.SAV) works `work`
        pop hl                          ;   jiffies, 1-255, then sleeps `idle`, 0-255 (0: no pauses);
        pop de                          ;   root only. work 0: asks. -> work * 256 + idle as they
        pop bc                          ;   are now, -1 with errno. On a machine with a RAM expansion
        push bc                         ;   only (sysinfo SI_MEM: more than 128K): without one, and
        push de                         ;   under a kernel of before 0.9.3, the call is a plain sync()
        push hl
        ld b,e
        ld a,e
        or a
        ld a,5
        jr z,.ask
        dec a
.ask    SYS NR_SYNC
        jr c,.err
        ld h,b
        ld l,c
        ret
.err    ld l,a
        ld h,0
        ld (_errno),hl
        ld hl,-1
        ret
endif
ifused _memcspn                         ; int memcspn(const char *s, int n, const char *set)
_memcspn:                               ;   how many of the n bytes from s, one after the other, are
        ld hl,2                         ;   none of the bytes of set (a string): the plain text of a
        add hl,sp                       ;   line of Markdown up to its next mark, found in one call
        ld e,(hl)                       ;   (plan item 137: by ranges with memrun, a call a word and
        inc hl                          ;   a call a space, the page took a quarter longer)
        ld d,(hl)
        inc hl
        ld c,(hl)
        inc hl
        ld b,(hl)                       ; BC = n
        inc hl
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a                          ; HL = set, DE = s
        push de
        bit 7,b
        jr nz,.end
.loop   ld a,b
        or c
        jr z,.end
        push hl
        push bc
        ld a,(de)
        ld b,a
.set    ld a,(hl)
        or a
        jr z,.no
        cp b
        jr z,.hit
        inc hl
        jr .set
.no     pop bc
        pop hl
        inc de
        dec bc
        jr .loop
.hit    pop bc
        pop hl
.end    pop hl                          ; where it started
        ex de,hl
        or a
        sbc hl,de
        ret
endif
ifused _memcount                        ; int memcount(const char *s, int n, int c)
_memcount:                              ;   how many of the n bytes at s are c (an editor's lines:
        ld hl,2                         ;   a strchr a line in C was 7 ms a key in a page of text)
        add hl,sp
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld c,(hl)
        inc hl
        ld b,(hl)
        inc hl
        ld a,(hl)
        ex de,hl                        ; HL = s, BC = n, A = c
        ld de,0
        inc b
        dec b
        jp m,.end
        jr nz,.loop
        inc c
        dec c
        jr z,.end
.loop   cpir
        jr nz,.end
        inc de
        jp pe,.loop
.end    ex de,hl
        ret
endif
ifused _grpack                          ; int grpack(char *s, int n)
_grpack:                                ;   UTF-8 whose characters past ASCII are all Greek letters
        ld hl,2                         ;   (U+0386 to 03CE) becomes a byte a character in place,
        add hl,sp                       ;   #80 + the low 7 bits of the letter -> its length then;
        ld e,(hl)                       ;   -1, and nothing changed, if it holds anything else
        inc hl                          ;   (an editor reading a Greek file: 20 ms a line in C)
        ld d,(hl)
        inc hl
        ld c,(hl)
        inc hl
        ld b,(hl)
        push de
        push bc
        ex de,hl
.chk    ld a,b
        or c
        jr z,.pack
        ld a,(hl)
        inc hl
        dec bc
        cp 128
        jr c,.chk
        ld d,a
        ld a,b
        or c
        jr z,.bad
        ld a,(hl)
        inc hl
        dec bc
        ld e,a
        and #C0
        cp #80
        jr nz,.bad
        ld a,e
        and 63
        ld e,a
        ld a,d
        cp #CE
        jr z,.ce
        cp #CF
        jr nz,.bad
        ld a,e                          ; U+03C0 + E
        cp #0F
        jr c,.chk
.bad    pop bc
        pop de
        ld hl,-1
        ret
.ce     ld a,e                          ; U+0380 + E
        cp 6
        jr c,.bad
        jr .chk
.pack   pop bc
        pop hl
        push hl
        ld d,h
        ld e,l
.next   ld a,b
        or c
        jr z,.done
        ld a,(hl)
        inc hl
        dec bc
        cp 128
        jr c,.put
        and 1                           ; #CE or #CF: bit 6 of the letter
        rrca
        rrca
        or #80
        push bc
        ld b,a
        ld a,(hl)
        and 63
        or b
        pop bc
        inc hl
        dec bc
.put    ld (de),a
        inc de
        jr .next
.done   pop hl
        ex de,hl
        or a
        sbc hl,de
        ret
endif
ifused _grunpack                        ; int grunpack(char *to, const char *from, int n, int max)
_grunpack:                              ;   the other way: at most n characters of from (to its 0),
        push ix                         ;   as UTF-8 in at most max bytes, whole characters, and a 0
        ld ix,4                         ;   -> characters taken + 256 * bytes written (n, max < 256)
        add ix,sp
        ld e,(ix+0)
        ld d,(ix+1)
        ld l,(ix+2)
        ld h,(ix+3)
        ld b,(ix+4)
        ld c,(ix+6)
        inc b
        dec b
        jr z,.end
.char   ld a,(hl)
        or a
        jr z,.end
        cp 128
        jr nc,.grk
        inc c
        dec c
        jr z,.end
        dec c
.put    ld (de),a
        inc de
        inc hl
        djnz .char
        jr .end
.grk    ld a,c
        cp 2
        jr c,.end
        dec c
        dec c
        ld a,(hl)
        rlca
        rlca
        and 1
        or #CE
        ld (de),a
        inc de
        ld a,(hl)
        and 63
        or #80
        jr .put
.end    xor a
        ld (de),a
        ld a,(ix+4)
        sub b
        ld l,a
        ld a,(ix+6)
        sub c
        ld h,a
        pop ix
        ret
endif
ifused _memdiff                         ; int memdiff(const char *a, const char *b, int n)
_memdiff:                               ;   how many of the first n bytes of a and b are the same:
        ld hl,2                         ;   an editor sends the desktop the part of a row that
        add hl,sp                       ;   changed, found at once and not by a loop of C
        ld e,(hl)
        inc hl
        ld d,(hl)                       ; DE = a
        inc hl
        ld c,(hl)
        inc hl
        ld b,(hl)                       ; (b)
        inc hl
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a                          ; HL = n
        push hl
        ld h,b
        ld l,c                          ; HL = b
        pop bc                          ; BC = n
        push bc
        bit 7,b
        jr nz,.end
.loop   ld a,b
        or c
        jr z,.end
        ld a,(de)
        cp (hl)
        jr nz,.end
        inc de
        inc hl
        dec bc
        jr .loop
.end    pop hl
        or a
        sbc hl,bc
        ret
endif

;---- for C: stdlib.h and math.h -------------------------------------------
ifused _atof                            ; float atof(const char *s)
_atof:  pop bc
        pop hl
        push hl
        push bc
        jp __atofh
endif
ifused __cin_f                          ; DEHL = a float typed on a line of its own
__cin_f: call __xline
        jp __atofh
endif
ifused __atofh                          ; DEHL = the float that the text at HL spells
__atofh: ld b,h
        ld c,l
.sp     ld a,(bc)
        cp ' '
        jr nz,.sign
        inc bc
        jr .sp
.sign   cp '-'
        push af                         ; Z: negative
        jr z,.skip
        cp '+'
        jr nz,.start
.skip   inc bc
.start  xor a
        ld (__fdx),a                    ; the power of ten still to apply
        ld (__fst),a                    ; not 0 once the point has been seen
        ld h,a
        ld l,a
        ld d,a
        ld e,a                          ; DEHL: the digits as a whole number
.dig    ld a,(bc)
        cp '.'
        jr nz,.nodot
        ld (__fst),a
        inc bc
        jr .dig
.nodot  sub '0'
        jr c,.exp
        cp 10
        jr nc,.exp
        inc bc
        push af
        ld a,d
        cp 12                           ; room for one more digit?
        jr nc,.full
        call __lmul10
        pop af
        add a,l
        ld l,a
        jr nc,.cnt
        inc h
        jr nz,.cnt
        inc de
.cnt    ld a,(__fst)                    ; behind the point: a tenth each
        or a
        jr z,.dig
        ld a,(__fdx)
        dec a
        ld (__fdx),a
        jr .dig
.full   pop af                          ; a digit too many only moves the point
        ld a,(__fst)
        or a
        jr nz,.dig
        ld a,(__fdx)
        inc a
        ld (__fdx),a
        jr .dig
.exp    ld a,(bc)
        or 32
        cp 'e'
        jr nz,.done
        inc bc
        ld a,(bc)
        cp '-'
        push af                         ; Z: a negative exponent
        jr z,.es
        cp '+'
        jr nz,.e0
.es     inc bc
.e0     xor a
        ld (__fex),a
.ed     ld a,(bc)
        sub '0'
        jr c,.ee
        cp 10
        jr nc,.ee
        inc bc
        push hl
        ld l,a
        ld a,(__fex)
        ld h,a
        add a,a
        add a,a
        add a,h
        add a,a
        add a,l
        ld (__fex),a
        pop hl
        jr .ed
.ee     pop af
        ld a,(__fex)
        jr nz,.ep
        neg
.ep     push hl
        ld hl,__fdx
        add a,(hl)
        ld (hl),a
        pop hl
.done   call __ultof
.scale  ld a,(__fdx)
        or a
        jr z,.fin
        push de
        push hl
        ld hl,0
        ld de,#4120                     ; 10.0
        jp m,.down
        dec a
        ld (__fdx),a
        call __fmul
        jr .scale
.down   inc a
        ld (__fdx),a
        call __fdiv
        jr .scale
.fin    pop af
        ret nz
        ld a,d
        xor 128
        ld d,a
        ret
endif
;---- sin, cos, exp, log and what is made of them (plan item 217) ---------------
; The argument is brought into a small range, where a polynomial gives the value to
; the last bit or two (the coefficients are those of the Cephes library, S. Moshier).
; __mx, __my, __mz: the numbers they work on. In assembler because a function of the
; library is only in the programs that call it, and that works for this file alone.
ifused _tan                             ; float tan(float x)
_tan:   call __marg
        xor a
        call __msc
        push de
        push hl
        ld hl,6                         ; x again: behind the sine and the return address
        add hl,sp
        call __lload
        ld a,1
        call __msc
        call __fdiv
        ret
endif
ifused _sin                             ; float sin(float x)   x in radians
_sin:   call __marg
        xor a
        jp __msc
endif
ifused _cos                             ; float cos(float x)
_cos:   call __marg
        ld a,1
        jp __msc
endif
ifused __msc                            ; DEHL = the sine of DEHL (A = 0) or its cosine (A = 1)
__msc:  ld (.q),a
        ld a,e
        add a,a
        ld a,d
        adc a,a
        cp 147
        jr c,.small
        ld hl,0                         ; 2^20 and more: a float knows nothing of the angle any more
        ld d,h
        ld e,l
.small  ld (__mx),hl
        ld (__mx+2),de
        ld bc,.f
        call __mrnd                     ; how many quarter turns: the cosine is one ahead
        ld a,(.q)
        add a,l
        ld (.q),a
        ld hl,.p
        ld b,3
        call __mred                     ; what is left of the angle, -pi/4 to pi/4
        ld hl,__mx
        ld b,h
        ld c,l
        call __mmul
        ld (__mz),hl
        ld (__mz+2),de
        ld a,(.q)
        rra
        jr c,.cos
        ld hl,.s
        call __mpoly
        ld bc,__mz
        call __mby
        ld bc,__mx
        call __mby
        ld bc,__mx
        call __mpl
        jr .sign
.cos    ld hl,.c
        call __mpoly
.sign   ld a,(.q)
        and 2
        ret z
        ld a,d
        xor 128
        ld d,a
        ret
.q      ds 1,LX_V
.f      dw #F983,#3F22                  ; 2 / pi
.p      dw #0000,#3FC9                  ; pi / 2 in three pieces: 1.5703125, 4.837512970e-4, 7.549789955e-8
        dw #A000,#39FD
        dw #2169,#33A2
.s      db 2                            ; (sin x - x) / x^3, by x^2
        dw #A1F9,#B94C                  ; -1.9515295891e-4
        dw #839E,#3C08                  ; 8.3321608736e-3
        dw #AAA3,#BE2A                  ; -1.6666654611e-1
.c      db 4                            ; cos x, by x^2
        dw #F5CE,#37CC                  ; 2.443315711809948e-5
        dw #061A,#BAB6                  ; -1.388731625493765e-3
        dw #AAA5,#3D2A                  ; 4.166664568298827e-2
        dw #0000,#BF00                  ; -0.5
        dw #0000,#3F80                  ; 1
endif
ifused _pow                             ; float pow(float x, float y)   x to the power of y
_pow:   ld hl,2
        add hl,sp
        ld de,.x
        ld bc,8
        ldir
        xor a
        ld (.odd),a
        ld hl,(.y)
        ld de,(.y+2)
        call __ftol
        ld (.n),hl
        push de
        push hl
        call __ltof
        ld bc,(.y)                      ; is y whole?
        or a
        sbc hl,bc
        jr nz,.frac
        ex de,hl
        ld bc,(.y+2)
        sbc hl,bc
.frac   pop hl
        pop de
        jr nz,.root
        ld a,l
        and 1
        ld (.odd),a
        ld a,h                          ; below 256: by squaring, which keeps every bit it can
        ld b,l
        or d
        or e
        jr z,.times
        ld a,h
        and d
        and e
        inc a
        jr nz,.log
        sub l
        jr z,.log
        ld b,a
.times  ld a,b
        ld (.k),a
        ld hl,0
        ld (.r),hl
        ld hl,#3F80
        ld (.r+2),hl
.bit    ld hl,.k
        srl (hl)
        jr nc,.sq
        ld hl,.r
        ld bc,.x
        call __mmul
        ld (.r),hl
        ld (.r+2),de
.sq     ld a,(.k)
        or a
        jr z,.done
        ld hl,.x
        ld b,h
        ld c,l
        call __mmul
        ld (.x),hl
        ld (.x+2),de
        jr .bit
.done   ld a,(.y+3)
        rla
        ld hl,.r
        jp nc,__lload
        ld de,#3F80                     ; y below 0: 1 / it
        push de
        ld de,0
        push de
        call __lload
        call __fdiv
        ret
.root   ld a,(.x+3)                     ; y has a fraction: of a number below 0 there is no such power
        rla
        jr nc,.log
        ld hl,0
        ld d,h
        ld e,l
        ret
.log    ld hl,(.x)
        ld de,(.x+2)
        ld a,(.odd)
        rrca
        and d
        ld (.odd),a                     ; (128: the result is below 0)
        res 7,d
        call __mlog
        ld bc,.y
        call __mby
        call __mexp
        ld a,(.odd)
        or d
        ld d,a
        ret
.x      ds 4,LX_V
.y      ds 4,LX_V
.r      ds 4,LX_V
.n      ds 2,LX_V
.k      ds 1,LX_V
.odd    ds 1,LX_V
endif
ifused _exp                             ; float exp(float x)
_exp:   call __marg
        jp __mexp
endif
ifused __mexp                           ; DEHL = e to the power of DEHL: 2^n * e^r, r from -ln 2 / 2 to ln 2 / 2
__mexp: ld (__mx),hl
        ld (__mx+2),de
        ld a,e
        add a,a
        ld a,d
        adc a,a
        cp 134
        jr nc,.far                      ; 128 and more, or -128 and less
        ld bc,.f
        call __mrnd
        push hl
        ld hl,.p
        ld b,2
        call __mred
        ld hl,(__mx)
        ld (__mz),hl
        ld hl,(__mx+2)
        ld (__mz+2),hl
        ld hl,.e
        call __mpoly
        pop bc                          ; n on top of the exponent
        ld a,e
        add a,a
        ld a,d
        adc a,a
        push hl
        ld l,a
        ld h,0
        add hl,bc
        ld b,h
        ld c,l
        pop hl
        bit 7,b
        jr nz,.zero
        ld a,b
        or a
        jr nz,.inf
        ld a,c
        or a
        jr z,.zero
        inc a
        jr z,.inf
        ld a,e
        add a,a
        srl c
        rra
        ld e,a
        ld d,c
        ret
.far    bit 7,d
        jr nz,.zero
.inf    ld hl,0
        ld de,#7F80
        ret
.zero   ld hl,0
        ld d,h
        ld e,l
        ret
.f      dw #AA3B,#3FB8                  ; 1 / ln 2
.p      dw #8000,#3F31                  ; ln 2 in two pieces: 0.693359375, -2.12194440e-4
        dw #8083,#B95E
.e      db 7
        dw #6967,#3950                  ; 1.9875691500e-4
        dw #43CE,#3AB7                  ; 1.3981999507e-3
        dw #8908,#3C08                  ; 8.3334519073e-3
        dw #A9C1,#3D2A                  ; 4.1665795894e-2
        dw #AAAA,#3E2A                  ; 1.6666665459e-1
        dw #0000,#3F00                  ; 0.5
        dw #0000,#3F80                  ; 1
        dw #0000,#3F80                  ; 1
endif
ifused _log10                           ; float log10(float x)
_log10: call __marg
        call __mlog
        ld bc,.f
        jp __mby
.f      dw #5BD9,#3EDE                  ; 1 / ln 10
endif
ifused _log                             ; float log(float x)   the natural logarithm
_log:   call __marg
        jp __mlog
endif
ifused __mlog                           ; DEHL = the logarithm of DEHL = 2^n * (1 + f), f from sqrt(1/2) - 1 to
__mlog: ld a,e                          ; sqrt(2) - 1; of 0 and what is below: minus infinity
        add a,a
        ld a,d
        adc a,a
        jr c,.none
        jr z,.none
        cp 255
        ret z
        sub 126
        ld c,a
        res 7,e
        ld a,l                          ; the number behind 2^n is in 0.5 to 1: below the root of 1/2?
        sub #F3
        ld a,h
        sbc a,#04
        ld a,e
        sbc a,#35
        ld d,#3F
        jr nc,.half
        dec c                           ; then twice as much, and n one less
        set 7,e
.half   push bc
        push de
        push hl
        ld hl,0
        ld de,#3F80
        call __fsub
        ld (__mz),hl
        ld (__mz+2),de
        pop bc
        ld l,c
        ld a,c
        rla
        sbc a,a
        ld h,a
        call __itof
        ld (__my),hl
        ld (__my+2),de
        ld hl,.l
        call __mpoly
        ld bc,__mz
        call __mby
        ld bc,__mz
        call __mby
        ld (__mx),hl
        ld (__mx+2),de
        ld hl,.p
        ld b,1
        call __mred
        ld hl,__mx
        call __lload
        ld bc,__mz
        call __mpl
        ld (__mx),hl
        ld (__mx+2),de
        ld hl,.p+4
        ld b,1
        call __mred
        ld hl,__mx
        jp __lload
.none   ld hl,0
        ld de,#FF80
        ret
.p      dw #8083,#395E                  ; n * ln 2 in two pieces, taken away: 2.12194440e-4, -0.693359375
        dw #8000,#BF31
.l      db 9                            ; (log(1 + f) - f) / f^2
        dw #21BB,#3D90                  ; 7.0376836292e-2
        dw #D1B8,#BDEB                  ; -1.1514610310e-1
        dw #251A,#3DEF                  ; 1.1676998740e-1
        dw #5D4F,#BDFE                  ; -1.2420140846e-1
        dw #E9BF,#3E11                  ; 1.4249322787e-1
        dw #AE50,#BE2A                  ; -1.6668057665e-1
        dw #CEAC,#3E4C                  ; 2.0000714765e-1
        dw #FFFC,#BE7F                  ; -2.4999993993e-1
        dw #AAAA,#3EAA                  ; 3.3333331174e-1
        dw #0000,#BF00                  ; -0.5
endif
ifused _atan2                           ; float atan2(float y, float x)   the angle of the point x, y
_atan2: ld hl,2
        add hl,sp
        ld de,.y
        ld bc,8
        ldir
        ld a,(.x+2)
        add a,a
        ld a,(.x+3)
        adc a,a
        jr z,.up                        ; x is 0
        ld hl,.y
        call __lload
        push de
        push hl
        ld hl,.x
        call __lload
        call __fdiv
        call __matn
        ld a,(.x+3)
        rla
        ret nc
        push de                         ; on the left: half a turn more
        push hl
        ld hl,#0FDB
        ld de,#4049
        ld a,(.y+3)
        and 128
        or d
        ld d,a
        call __fadd
        ret
.up     ld a,(.y+2)
        add a,a
        ld a,(.y+3)
        adc a,a
        ld hl,0
        ld d,h
        ld e,l
        ret z
        ld a,(.y+3)
        and 128
        or #3F
        ld d,a
        ld e,#C9
        ld hl,#0FDB
        ret
.y      ds 4,LX_V
.x      ds 4,LX_V
endif
ifused _atan                            ; float atan(float x)
_atan:  call __marg
        jp __matn
endif
ifused __matn                           ; DEHL = the angle whose tangent is DEHL
__matn: ld a,d
        and 128
        ld (.s),a
        res 7,d
        ld (__mx),hl
        ld (__mx+2),de
        ld bc,#827A                     ; above tan(3 pi / 8): pi / 2 - atan(1 / x)
        or a
        sbc hl,bc
        ex de,hl
        ld bc,#401A
        sbc hl,bc
        jr c,.mid
        ld de,#3F80
        push de
        ld de,0
        push de
        ld hl,__mx
        call __lload
        call __fdiv
        set 7,d
        ld bc,#3FC9
        jr .have
.mid    ld hl,(__mx)                    ; above tan(pi / 8): pi / 4 + atan((x - 1) / (x + 1))
        ld de,(__mx+2)
        ld bc,#13CD
        or a
        sbc hl,bc
        ex de,hl
        ld bc,#3ED4
        sbc hl,bc
        ld bc,0
        jr c,.low
        ld hl,__mx
        ld bc,.m1
        call __lload
        call __mpl
        push de
        push hl
        ld hl,__mx
        ld bc,.one
        call __lload
        call __mpl
        call __fdiv
        ld bc,#3F49
.have   ld (__mx),hl
        ld (__mx+2),de
.low    ld (.y+2),bc
        ld hl,#0FDB
        ld a,b
        or a
        jr nz,.y1
        ld h,a
        ld l,a
.y1     ld (.y),hl
        ld hl,__mx
        ld b,h
        ld c,l
        call __mmul
        ld (__mz),hl
        ld (__mz+2),de
        ld hl,.a
        call __mpoly
        ld bc,__mz
        call __mby
        ld bc,__mx
        call __mby
        ld bc,__mx
        call __mpl
        ld bc,.y
        call __mpl
        res 7,d                         ; (-0, of 0)
        ld a,(.s)
        or d
        ld d,a
        ret
.s      ds 1,LX_V
.y      ds 4,LX_V
.m1     dw #0000,#BF80
.one    dw #0000,#3F80
.a      db 3                            ; (atan x - x) / x^3, by x^2
        dw #F0D1,#3DA4                  ; 8.05374449538e-2
        dw #1B85,#BE0E                  ; -1.38776856032e-1
        dw #925F,#3E4C                  ; 1.99777106478e-1
        dw #AA2A,#BEAA                  ; -3.33329491539e-1
endif
ifused _ceil                            ; float ceil(float x)
_ceil:  call __marg
        ld a,d
        xor 128
        ld d,a
        push de
        push hl
        call _floor
        pop bc
        pop bc
        ld a,d
        xor 128
        ld d,a
        ret
endif
ifused __marg                           ; DEHL = the argument of the function that calls this
__marg: ld hl,4
        add hl,sp
        jp __lload
endif
ifused __mrnd                           ; __my = DEHL times the float at BC, rounded to a whole number; HL = its
__mrnd: call __mby                      ; lower half
        push de
        push hl
        ld a,d
        and 128
        or #3F
        ld d,a
        ld e,0
        ld hl,0
        call __fadd
        call __ftol
        push hl
        call __ltof
        ld (__my),hl
        ld (__my+2),de
        pop hl
        ret
endif
ifused __mred                           ; __mx = __mx - __my * each of the B floats at HL
__mred: push bc
        push hl
        ld b,h
        ld c,l
        ld hl,__my
        call __mmul
        ld a,d
        xor 128
        ld d,a
        ld bc,__mx
        call __mpl
        ld (__mx),hl
        ld (__mx+2),de
        pop hl
        ld bc,4
        add hl,bc
        pop bc
        djnz __mred
        ret
endif
ifused __mpoly                          ; DEHL = the polynomial at HL by __mz: its degree, then its
__mpoly: ld a,(hl)                      ; coefficients, that of the highest power first
        ld (.n),a
        inc hl
        ld (.p),hl
        call __lload
.next   ld bc,__mz
        call __mby
        push hl
        ld hl,(.p)
        inc hl
        inc hl
        inc hl
        inc hl
        ld (.p),hl
        ld b,h
        ld c,l
        pop hl
        call __mpl
        ld a,(.n)
        dec a
        ld (.n),a
        jr nz,.next
        ret
.p      ds 2,LX_V
.n      ds 1,LX_V
endif
ifused __mmul                           ; DEHL = the float at HL times the one at BC
__mmul: call __lload
        jp __mby
endif
ifused __mby                            ; DEHL = DEHL times the float at BC
__mby:  push de
        push hl
        ld h,b
        ld l,c
        call __lload
        call __fmul
        ret
endif
ifused __mpl                            ; DEHL = DEHL plus the float at BC
__mpl:  push de
        push hl
        ld h,b
        ld l,c
        call __lload
        call __fadd
        ret
endif
ifused __mx
__mx:   ds 4,LX_V
endif
ifused __my
__my:   ds 4,LX_V
endif
ifused __mz
__mz:   ds 4,LX_V
endif
ifused _sqrt                            ; float sqrt(float x)
_sqrt:  pop bc
        pop hl
        pop de
        push de
        push hl
        push bc
        bit 7,d
        jr nz,.zero
        ld a,d
        or e
        or h
        or l
        ret z
        ld (.x),hl
        ld (.x+2),de
        srl d                           ; a first guess: half the exponent
        rr e
        rr h
        rr l
        ld a,e
        add a,#C0
        ld e,a
        ld a,d
        adc a,#1F
        ld d,a
        ld b,5                          ; five steps of Newton: g = (g + x / g) / 2
.step   push bc
        ld (.g),hl
        ld (.g+2),de
        ld hl,(.x+2)
        push hl
        ld hl,(.x)
        push hl
        ld hl,(.g)
        ld de,(.g+2)
        call __fdiv
        push de
        push hl
        ld hl,(.g)
        ld de,(.g+2)
        call __fadd
        ld a,e
        sub 128
        ld e,a
        jr nc,.half
        dec d
.half   pop bc
        djnz .step
        ret
.zero   ld hl,0
        ld d,h
        ld e,l
        ret
.x      ds 4,LX_V
.g      ds 4,LX_V
endif
ifused _floor                           ; float floor(float x)
_floor: pop bc
        pop hl
        pop de
        push de
        push hl
        push bc
        ld a,e
        add a,a
        ld a,d
        adc a,a
        ret z                           ; 0, or -0
        cp 151
        ret nc                          ; 2^24 and more: whole already
        ld (.x),hl
        ld (.x+2),de
        call __ftol
        call __ltof
        ld a,(.x+3)
        rla
        ret nc                          ; not negative: cutting off was right
        push hl
        ld bc,(.x)
        or a
        sbc hl,bc
        pop hl
        jr nz,.less
        push hl
        ld h,d
        ld l,e
        ld bc,(.x+2)
        or a
        sbc hl,bc
        pop hl
        ret z                           ; it was whole
.less   push de
        push hl
        ld hl,0
        ld de,#3F80                     ; 1.0
        call __fsub
        ret
.x      ds 4,LX_V
endif
ifused _fabs                            ; float fabs(float x)
_fabs:  pop bc
        pop hl
        pop de
        push de
        push hl
        push bc
        res 7,d
        ret
endif
ifused _atol                            ; long atol(const char *s)
_atol:  pop bc
        pop hl
        push hl
        push bc
        jp __atolh
endif
ifused __cin_l                          ; DEHL = a long typed on a line of its own
__cin_l: call __xline
        jp __atolh
endif
ifused __atolh
__atolh: ld b,h
        ld c,l
        ld hl,0
        ld d,h
        ld e,l
.sp     ld a,(bc)
        cp ' '
        jr nz,.sign
        inc bc
        jr .sp
.sign   cp '-'
        push af
        jr z,.skip
        cp '+'
        jr nz,.dig
.skip   inc bc
.dig    ld a,(bc)
        sub '0'
        jr c,.end
        cp 10
        jr nc,.end
        inc bc
        call __lmul10
        add a,l
        ld l,a
        jr nc,.dig
        inc h
        jr nz,.dig
        inc de
        jr .dig
.end    pop af
        ret nz
        jp __lneg
endif
ifused _labs                            ; long labs(long n)
_labs:  pop bc
        pop hl
        pop de
        push de
        push hl
        push bc
        bit 7,d
        ret z
        jp __lneg
endif
ifused __xline                          ; a line from the keyboard: HL -> it
__xline: ld hl,__xbuf
        ld bc,31
        xor a
        SYS NR_READ
        jr nc,.got
        ld bc,0
.got    ld hl,__xbuf
        add hl,bc
        ld (hl),0
        ld hl,__xbuf
        ret
__xbuf: ds 32,LX_V
endif

;---- printing ----------------------------------------------------------------
ifused __pfix                           ; print the float DEHL with A digits behind the point (%f)
__pfix: push af
        call __fsgn
        call __fexp
        cp 159
        jr c,.ok
        pop af
        jp __pfloat                     ; 2^32 and up: with an exponent
.ok     call __fdig
        pop af
        cp 16
        jr c,.p
        ld a,15
.p      push af
        add a,10
        call __frnd
        ld hl,__fdg
        ld b,9
.z      ld a,(hl)
        cp '0'
        jr nz,.int
        inc hl
        djnz .z
.int    inc b
.i      ld a,(hl)
        call __putc
        inc hl
        djnz .i
        pop af
        or a
        ret z
        ld b,a
        ld a,'.'
        call __putc
.f      ld a,(hl)
        call __putc
        inc hl
        djnz .f
        ret
endif
ifused __pfloat                         ; print the float DEHL as cout does: six digits that
__pfloat:                               ; count, no zeros at the end, an exponent when needed
        call __fsgn
        xor a
        ld (__fdx),a
.range  call __fexp
        cp 255
        jr nz,.num
        ld hl,.inf
        jp __pstr
.num    or a
        jr z,.dig
        cp 159
        jr c,.small
        push de                         ; 2^32 and more: take 10^9 out
        push hl
        ld hl,#6B28
        ld de,#4E6E
        call __fdiv
        ld a,(__fdx)
        add a,9
        ld (__fdx),a
        jr .range
.small  cp 102
        jr nc,.dig
        push de                         ; below 2^-25: put 10^9 in
        push hl
        ld hl,#6B28
        ld de,#4E6E
        call __fmul
        ld a,(__fdx)
        sub 9
        ld (__fdx),a
        jr .range
.dig    call __fdig
        ld hl,__fdg                     ; C = the place of the first digit that counts
        ld bc,26*256
.first  ld a,(hl)
        cp '0'
        jr nz,.found
        inc hl
        inc c
        djnz .first
        jp __putc                       ; nothing but zeros: 0
.found  ld a,c
        add a,6
        cp 26
        jr nc,.kept                     ; fewer than seven digits: nothing to round
        push bc
        call __frnd
        pop bc
        ld a,c
        or a
        jr z,.kept
        ld hl,__fdg-1
        ld b,0
        add hl,bc
        ld a,(hl)                       ; 9.999996 became 10.0000: it starts a place earlier
        cp '0'
        jr z,.kept
        dec c
.kept   ld hl,__fdg
        ld b,0
        add hl,bc
        push hl                         ; -> the first digit
        ld de,5
        add hl,de
        ld b,6                          ; B = how many are worth printing
.tail   ld a,(hl)
        cp '0'
        jr nz,.count
        dec hl
        djnz .tail
.count  pop hl
        ld a,9
        sub c
        ld e,a
        ld a,(__fdx)
        add a,e
        ld e,a                          ; E = the power of ten of the first digit
        add a,4
        cp 10
        jr nc,.exp                      ; below 0.0001 or a million and more
        ld a,c
        add a,b
        dec a
        ld e,a                          ; E = the place of the last digit that counts
        ld a,c
        cp 10
        jr c,.st
        ld a,9
.st     ld c,a
        ld b,0
        ld hl,__fdg
        add hl,bc
        ld a,10
        sub c
        ld b,a
.pi     ld a,(hl)
        call __putc
        inc hl
        djnz .pi
        ld a,e
        sub 9
        ret c
        ret z
        ld b,a
        ld a,'.'
        call __putc
.pf     ld a,(hl)
        call __putc
        inc hl
        djnz .pf
        ret
.exp    ld a,(hl)
        call __putc
        inc hl
        dec b
        jr z,.e
        ld a,'.'
        call __putc
.pe     ld a,(hl)
        call __putc
        inc hl
        djnz .pe
.e      ld a,'e'
        call __putc
        ld a,e
        ld c,'+'
        or a
        jp p,.es
        neg
        ld c,'-'
.es     ld e,a
        ld a,c
        call __putc
        ld a,e
        ld b,'0'-1
.tens   inc b
        sub 10
        jr nc,.tens
        add a,10+'0'
        ld e,a
        ld a,b
        call __putc
        ld a,e
        jp __putc
.inf    db "inf",0
endif
ifused __fsgn                           ; print the sign of the float DEHL and take it away
__fsgn: bit 7,d
        ret z
        res 7,d
        ld a,'-'
        jp __putc
endif
ifused __fexp                           ; A = the exponent of the float DEHL as it is stored
__fexp: ld a,e
        add a,a
        ld a,d
        adc a,a
        ret
endif
ifused __fdig                           ; the float DEHL (not negative, below 2^32) as digits at
__fdig: call __funp                     ; __fdg: 10 before the point, 16 behind it. __fst is
        ld a,h                          ; not 0 if more would follow.
        ld (__fq),a
        ld a,e
        ld (__fq+1),a
        ld a,d
        ld (__fq+2),a
        ld hl,__fx                      ; the number with 32 bits before and 48 behind the point
        ld c,10
.clr    ld (hl),0
        inc hl
        dec c
        jr nz,.clr
        ld a,b
        sub 102                         ; where its lowest bit goes: 25 + the exponent
        jr c,.conv                      ; too small to show, or 0
        ld c,a
        rrca
        rrca
        rrca
        and 31
        ld e,a
        ld d,0
        ld hl,__fx
        add hl,de
        ex de,hl
        ld hl,__fq
        push bc
        ld bc,3
        ldir
        pop bc
        ld a,c
        and 7
        jr z,.conv
        ld c,a
.shift  ld hl,__fx
        ld b,10
        or a
.sh     rl (hl)
        inc hl
        djnz .sh
        dec c
        jr nz,.shift
.conv   ld hl,(__fx+6)
        ld (__la),hl
        ld hl,(__fx+8)
        ld (__la+2),hl
        ld hl,10
        ld (__lb),hl
        ld hl,0
        ld (__lb+2),hl
        ld hl,__fdg+9
        ld b,10
.int    push bc
        push hl
        call __ludm                     ; / 10: what is left is the digit
        ld a,l
        add a,'0'
        pop hl
        ld (hl),a
        dec hl
        pop bc
        djnz .int
        ld hl,__fdg+10
        ld b,16
.frac   push bc
        push hl
        ld de,__fx                      ; the part behind the point * 10: what comes out on
        ld c,0                          ; top is the next digit
        ld b,6
.m      ld a,(de)
        push de
        ld l,a
        ld h,0
        ld d,h
        ld e,l
        add hl,hl
        add hl,hl
        add hl,de
        add hl,hl
        ld e,c
        ld d,0
        add hl,de
        pop de
        ld a,l
        ld (de),a
        ld c,h
        inc de
        djnz .m
        pop hl
        ld a,c
        add a,'0'
        ld (hl),a
        inc hl
        pop bc
        djnz .frac
        ld b,6
.pad    ld (hl),'0'
        inc hl
        djnz .pad
        ld hl,__fx
        ld b,6
        xor a
.st     or (hl)
        inc hl
        djnz .st
        ld (__fst),a
        ret
endif
ifused __frnd                           ; keep A digits of __fdg, rounded to the nearest
__frnd: ld e,a                          ; (a half goes to the even digit)
        ld d,0
        ld hl,__fdg
        add hl,de
        push hl                         ; -> the first digit that goes
        ld c,(hl)
        ld a,26
        sub e
        ld b,a
        ld a,(__fst)
        ld e,a                          ; E: not 0 when something follows that digit
.zero   ld (hl),'0'
        inc hl
        dec b
        jr z,.judge
        ld a,(hl)
        sub '0'
        or e
        ld e,a
        jr .zero
.judge  pop hl
        ld a,c
        cp '5'
        ret c
        jr nz,.up
        ld a,e
        or a
        jr nz,.up
        dec hl
        bit 0,(hl)
        inc hl
        ret z
.up     dec hl
        inc (hl)
        ld a,(hl)
        cp '9'+1
        ret nz
        ld (hl),'0'
        jr .up
endif
ifused __fx
__fx:   ds 10,LX_V
endif
ifused __fdg
__fdg:  ds 32,LX_V
endif
ifused __fst
__fst:  ds 1,LX_V
endif
ifused __fdx
__fdx:  ds 1,LX_V
endif
ifused __plong                          ; print the long DEHL
__plong: bit 7,d
        jp z,__pulong
        ld a,'-'
        call __putc
        call __lneg
        jp __pulong
endif
ifused __pulong                         ; print the unsigned long DEHL
__pulong: ld (__la),hl
        ld (__la+2),de
        ld hl,10
        ld (__lb),hl
        ld hl,0
        ld (__lb+2),hl
        ld c,0
.div    push bc
        call __ludm
        pop bc
        ld a,l
        add a,'0'
        push af
        inc c
        ld hl,(__la)
        ld a,h
        or l
        ld hl,(__la+2)
        or h
        or l
        jr nz,.div
.out    pop af
        call __putc
        dec c
        jr nz,.out
        ret
endif
ifused __plhex                          ; print the long DEHL in hexadecimal
__plhex: ld a,d
        or e
        jp z,__phex
        push hl
        ex de,hl
        call __phex
        pop hl
        ld a,h
        call .byte
        ld a,l
.byte   push af
        rrca
        rrca
        rrca
        rrca
        call .nib
        pop af
.nib    and 15
        add a,'0'
        cp '9'+1
        jp c,__putc
        add a,39
        jp __putc
endif

;---- float ---------------------------------------------------------------------
ifused __fsub                           ; DEHL = left - DEHL
__fsub: ld a,d
        xor 128
        ld d,a
        jp __fadd
endif
ifused __fadd                           ; DEHL = left + DEHL
__fadd: call __funp
        ld (__fb),hl
        ld (__fb+2),de
        ld (__fb+4),bc
        pop bc
        pop hl
        pop de
        push bc
        ld a,(__fb+5)
        or a
        ret z                           ; + 0: the left one as it is
        call __funp
        ld a,b
        or a
        jr nz,.both
        ld hl,(__fb)                    ; 0 + right: the right one
        ld de,(__fb+2)
        ld bc,(__fb+4)
        jp .pack
.both   ld a,(__fb+5)
        cp b
        jr c,.ordered
        jr z,.ordered
        ld (__fa),hl                    ; the right one is the larger: change places
        ld (__fa+2),de
        ld (__fa+4),bc
        ld hl,(__fb+4)
        push hl
        ld hl,(__fb+2)
        push hl
        ld hl,(__fb)
        push hl
        ld hl,(__fa)
        ld (__fb),hl
        ld hl,(__fa+2)
        ld (__fb+2),hl
        ld hl,(__fa+4)
        ld (__fb+4),hl
        pop hl
        pop de
        pop bc
.ordered ld a,(__fb+5)
        sub b
        neg                             ; so many bits the smaller one moves down
        jr z,.aligned
        cp 32
        jr nc,.pack                     ; too small to count
        push hl
.down   ld hl,__fb+3
        srl (hl)
        dec hl
        rr (hl)
        dec hl
        rr (hl)
        dec hl
        rr (hl)
        jr nc,.kept
        set 0,(hl)                      ; what falls off is remembered
.kept   dec a
        jr nz,.down
        pop hl
.aligned ld a,(__fb+4)
        xor c
        push bc
        ld bc,(__fb)
        jr nz,.diff
        add hl,bc                       ; the same sign: add
        ex de,hl
        ld bc,(__fb+2)
        adc hl,bc
        ex de,hl
        pop bc
        jr nc,.pack
        rr d
        rr e
        rr h
        rr l
        jr nc,.up
        set 0,l
.up     inc b
        jr .pack
.diff   or a                            ; different signs: subtract
        sbc hl,bc
        ex de,hl
        ld bc,(__fb+2)
        sbc hl,bc
        ex de,hl
        pop bc
        jr nc,.norm
        call __lneg
        ld a,c
        xor 128
        ld c,a
.norm   ld a,d
        or e
        or h
        or l
        ret z
.left   bit 7,d
        jr nz,.pack
        add hl,hl
        rl e
        rl d
        dec b
        jr nz,.left
        ld hl,0
        ld d,h
        ld e,l
        ret
.pack   ld a,c
        ld (__fsg),a
        ld c,b
        ld b,0
        ld (__fex),bc
        jp __fpack
endif
ifused __fmul                           ; DEHL = left * DEHL
__fmul: call __funp
        ld a,h
        ld (__fm),a
        ld a,e
        ld (__fm+1),a
        ld a,d
        ld (__fm+2),a
        ld (__fb+4),bc
        pop bc
        pop hl
        pop de
        push bc
        call __funp
        ld a,(__fb+4)
        xor c
        ld (__fsg),a
        ld a,(__fb+5)
        or a
        jr z,.zero
        ld a,b
        or a
        jr z,.zero
        ld a,h
        ld (__fn),a
        ld a,e
        ld (__fn+1),a
        ld a,d
        ld (__fn+2),a
        ld l,b
        ld h,0
        ld a,(__fb+5)
        ld e,a
        ld d,h
        add hl,de
        ld de,-126
        add hl,de
        ld (__fex),hl
        ld hl,0
        ld d,h
        ld e,l
        ld b,24
.loop   push hl
        ld hl,__fn+2
        srl (hl)
        dec hl
        rr (hl)
        dec hl
        rr (hl)
        pop hl
        jr nc,.shift
        push bc
        ld bc,(__fm)
        add hl,bc
        ld a,(__fm+2)
        adc a,e
        ld e,a
        pop bc
.shift  rr e
        rr h
        rr l
        rr d
        jr nc,.next
        set 0,d
.next   djnz .loop
        bit 7,e
        jr nz,.top
        sla d
        rl l
        rl h
        rl e
        ld bc,(__fex)
        dec bc
        ld (__fex),bc
.top    ld a,d
        ld d,e
        ld e,h
        ld h,l
        ld l,a
        jp __fpack
.zero   ld hl,0                         ; a zero with the sign of the result
        ld e,l
        ld a,(__fsg)
        ld d,a
        ret
endif
ifused __fdiv                           ; DEHL = left / DEHL
__fdiv: call __funp
        ld a,h
        ld (__fm),a
        ld a,e
        ld (__fm+1),a
        ld a,d
        ld (__fm+2),a
        ld (__fb+4),bc
        pop bc
        pop hl
        pop de
        push bc
        call __funp
        ld a,(__fb+4)
        xor c
        ld (__fsg),a
        ld a,(__fb+5)
        or a
        jp z,.inf
        ld a,b
        or a
        jp z,.zero
        ld l,h
        ld h,e
        ld e,d                          ; E H L = the 24 bits of the left one
        push hl
        ld l,b
        ld h,0
        ld a,(__fb+5)
        ld c,a
        ld b,h
        or a
        sbc hl,bc
        ld bc,127
        add hl,bc
        ld (__fex),hl
        pop hl
        ld bc,(__fm)
        ld a,(__fm+2)
        ld d,a                          ; D B C = those of the right one
        or a
        sbc hl,bc
        ld a,e
        sbc a,d
        jr nc,.first
        add hl,bc                       ; the left one is smaller: start a bit lower
        add hl,hl
        rl e
        push hl
        ld hl,(__fex)
        dec hl
        ld (__fex),hl
        pop hl
        or a
        sbc hl,bc
        ld a,e
        sbc a,d
.first  ld e,a
        ld a,3                          ; the first bit is 1; the 1 below it leaves at the end
        ld (__fq),a
        xor a
        ld (__fq+1),a
        ld (__fq+2),a
        ld (__fq+3),a
.loop   add hl,hl
        rl e
        jr c,.sub                       ; 25 bits: more than the divisor for sure
        or a
        sbc hl,bc
        ld a,e
        sbc a,d
        jr nc,.one
        add hl,bc
        or a
        jr .bit
.one    ld e,a
        scf
        jr .bit
.sub    or a
        sbc hl,bc
        ld a,e
        sbc a,d
        ld e,a
        scf
.bit    push hl
        ld hl,__fq
        rl (hl)
        inc hl
        rl (hl)
        inc hl
        rl (hl)
        inc hl
        rl (hl)
        pop hl
        jr nc,.loop
        ld a,e
        or h
        or l
        ld hl,(__fq)
        ld de,(__fq+2)
        jr z,.exact
        set 0,l                         ; something is left over
.exact  jp __fpack
.zero   ld hl,0                         ; a zero with the sign of the result
        ld e,l
        ld a,(__fsg)
        ld d,a
        ret
.inf    ld hl,0
        ld e,128
        ld a,(__fsg)
        or 127
        ld d,a
        ret
endif
ifused __itof                           ; DEHL = the int HL as a float
__itof: ld a,h
        rla
        sbc a,a
        ld e,a
        ld d,a
        jp __ltof
endif
ifused __ltof                           ; DEHL = the long DEHL as a float
__ltof: xor a
        bit 7,d
        jr z,.pos
        call __lneg
        ld a,128
.pos    ld (__fsg),a
        jp __fnorm
endif
ifused __ultof                          ; the same for an unsigned long
__ultof: xor a
        ld (__fsg),a
        jp __fnorm
endif
ifused __fnorm
__fnorm: ld a,d
        or e
        or h
        or l
        ret z
        ld bc,127+31
.left   bit 7,d
        jr nz,.ok
        add hl,hl
        rl e
        rl d
        dec bc
        jr .left
.ok     ld (__fex),bc
        jp __fpack
endif
ifused __ftol                           ; DEHL = the float DEHL as a long (what is behind the
__ftol: call __funp                     ; point is cut off)
        ld a,b
        cp 127
        jr c,.zero
        ld a,158
        sub b
        jr nc,.sh
        xor a
.sh     or a
        jr z,.sign
        ld b,a
.right  srl d
        rr e
        rr h
        rr l
        djnz .right
.sign   bit 7,c
        ret z
        jp __lneg
.zero   ld hl,0
        ld d,h
        ld e,l
        ret
endif
ifused __fkey                           ; the float DEHL as a long that compares the same way
__fkey: bit 7,d
        ret z
        res 7,d
        jp __lneg
endif
ifused __fpack                          ; DEHL = the float with sign __fsg, exponent __fex and
__fpack: ld a,l                         ; the 32 bits DEHL (the top one set), rounded to 24
        cp 128
        jr c,.done
        jr nz,.up
        bit 0,h
        jr z,.done                      ; exactly half: to the even one
.up     inc h
        jr nz,.done
        inc e
        jr nz,.done
        inc d
        jr nz,.done
        ld d,128
        ld bc,(__fex)
        inc bc
        ld (__fex),bc
.done   ld bc,(__fex)
        bit 7,b
        jr nz,.zero
        ld a,b
        or a
        jr nz,.inf
        ld a,c
        or a
        jr z,.zero
        cp 255
        jr z,.inf
        ld l,h
        ld h,e
        ld a,d
        add a,a
        srl c
        rra
        ld e,a
        ld a,(__fsg)
        or c
        ld d,a
        ret
.zero   ld hl,0
        ld d,h
        ld e,l
        ret
.inf    ld hl,0
        ld e,128
        ld a,(__fsg)
        or 127
        ld d,a
        ret
endif
ifused __funp                           ; take the float DEHL apart: C = its sign (0 or 128),
__funp: ld a,d                          ; B = its exponent as stored (0: the number is 0),
        and 128                         ; DEHL = its 24 bits on top of 32
        ld c,a
        ld a,e
        add a,a
        ld a,d
        adc a,a
        ld b,a
        ld a,e
        or 128
        ld d,a
        ld e,h
        ld h,l
        ld l,0
        ld a,b
        or a
        ret nz
        ld d,a
        ld e,a
        ld h,a
        ret
endif
ifused __fa
__fa:   ds 6,LX_V
endif
ifused __fb
__fb:   ds 6,LX_V
endif
ifused __fm
__fm:   ds 3,LX_V
endif
ifused __fn
__fn:   ds 3,LX_V
endif
ifused __fq
__fq:   ds 4,LX_V
endif
ifused __fsg
__fsg:  ds 1,LX_V
endif
ifused __fex
__fex:  ds 2,LX_V
endif

;---- long ------------------------------------------------------------------------
ifused __ldiv                           ; DEHL = left / DEHL
__ldiv: ld a,2
        jp __ldm
endif
ifused __lmod                           ; DEHL = left % DEHL
__lmod: ld a,3
        jp __ldm
endif
ifused __ludiv                          ; the same, unsigned
__ludiv: xor a
        jp __ldm
endif
ifused __lumod
__lumod: ld a,1
        jp __ldm
endif
ifused __ldm                            ; A: bit 0 = what is left is wanted, bit 1 = signed
__ldm:  ld (__lb),hl
        ld (__lb+2),de
        pop bc
        pop hl
        ld (__la),hl
        pop hl
        ld (__la+2),hl
        push bc
        ld c,a                          ; C bit 7: the quotient is negative, bit 6: the rest is
        bit 1,a
        jr z,.go
        ld hl,__lb+3
        bit 7,(hl)
        jr z,.bpos
        ld hl,__lb
        call __lnegm
        ld a,c
        xor 128
        ld c,a
.bpos   ld hl,__la+3
        bit 7,(hl)
        jr z,.go
        ld hl,__la
        call __lnegm
        ld a,c
        xor 128+64
        ld c,a
.go     push bc
        call __ludm
        pop bc
        bit 0,c
        jr nz,.rest
        ld hl,(__la)
        ld de,(__la+2)
        bit 7,c
        ret z
        jp __lneg
.rest   bit 6,c
        ret z
        jp __lneg
endif
ifused __lnegm                          ; negate the long at HL
__lnegm: ld b,4
        or a
.l      ld a,0
        sbc a,(hl)
        ld (hl),a
        inc hl
        djnz .l
        ret
endif
ifused __ludm                           ; __la / __lb, unsigned: the quotient in __la, the rest in DEHL
__ludm: ld hl,(__la+2)
        ld de,(__lb+2)
        ld a,h
        or l
        or d
        or e
        jr nz,.long
        ld bc,(__la)                    ; both fit in 16 bits, as most numbers do: in the registers
        ld de,(__lb)
        ld a,b
        ld b,16
.l16    sla c                           ; AC: the dividend goes out at the top, the quotient comes in below
        rla
        adc hl,hl
        jr c,.over
        sbc hl,de
        jr nc,.set
        add hl,de
        djnz .l16
        jr .done
.over   or a
        sbc hl,de
.set    inc c
        djnz .l16
.done   ld b,a
        ld (__la),bc
        ld de,0
        ret
.long   ld b,32                         ; a round for every bit; but bytes of zeroes at the top need none
.skip   ld a,(__la+3)
        or a
        jr nz,.go
        ld hl,(__la+1)
        ld (__la+2),hl
        ld a,(__la)
        ld (__la+1),a
        xor a
        ld (__la),a
        ld a,b
        sub 8
        ld b,a
        cp 8
        jr nz,.skip
.go     ld hl,0
        ld d,h
        ld e,l
.loop   push hl
        ld hl,__la
        sla (hl)
        inc hl
        rl (hl)
        inc hl
        rl (hl)
        inc hl
        rl (hl)
        pop hl
        adc hl,hl
        rl e
        rl d
        push bc
        ld bc,(__lb)
        or a
        sbc hl,bc
        ex de,hl
        ld bc,(__lb+2)
        sbc hl,bc
        ex de,hl
        jr nc,.fits
        ld bc,(__lb)
        add hl,bc
        ex de,hl
        ld bc,(__lb+2)
        adc hl,bc
        ex de,hl
        pop bc
        jr .next
.fits   pop bc
        ld a,(__la)
        inc a
        ld (__la),a
.next   djnz .loop
        ret
endif
ifused __lmul                           ; DEHL = left * DEHL
__lmul: ld (__la),hl
        ld (__la+2),de
        pop bc
        pop hl
        ld (__lb),hl
        pop hl
        ld (__lb+2),hl
        push bc
        ld de,(__la+2)
        ld a,h
        or l
        or d
        or e
        jr nz,.long
        ld bc,(__lb)                    ; both fit in 16 bits, as most numbers do: in the registers
        ld de,(__la)
        ld a,16                         ; (HL is 0)
.m16    add hl,hl
        rl e
        rl d
        jr nc,.n16
        add hl,bc
        jr nc,.n16
        inc de
.n16    dec a
        jr nz,.m16
        ret
.long   ld b,32                         ; a round for every bit of __la; bytes of zeroes at its top need none
.skip   ld a,(__la+3)
        or a
        jr nz,.go
        ld hl,(__la+1)
        ld (__la+2),hl
        ld a,(__la)
        ld (__la+1),a
        xor a
        ld (__la),a
        ld a,b
        sub 8
        ld b,a
        cp 8
        jr nz,.skip
.go     ld hl,0
        ld d,h
        ld e,l
.loop   add hl,hl
        rl e
        rl d
        push hl
        ld hl,__la
        sla (hl)
        inc hl
        rl (hl)
        inc hl
        rl (hl)
        inc hl
        rl (hl)
        pop hl
        jr nc,.next
        push bc
        ld bc,(__lb)
        add hl,bc
        ex de,hl
        ld bc,(__lb+2)
        adc hl,bc
        ex de,hl
        pop bc
.next   djnz .loop
        ret
endif
ifused __lmul10                         ; DEHL = DEHL * 10 (A and BC are kept)
__lmul10: push bc
        add hl,hl
        rl e
        rl d
        push de
        push hl
        add hl,hl
        rl e
        rl d
        add hl,hl
        rl e
        rl d
        pop bc
        add hl,bc
        ex de,hl
        pop bc
        adc hl,bc
        ex de,hl
        pop bc
        ret
endif
ifused __la
__la:   ds 4,LX_V
endif
ifused __lb
__lb:   ds 4,LX_V
endif
ifused __lcmp                           ; compare left with DEHL as signed longs:
__lcmp: ld a,d                          ; Z if they are equal, carry if left is the smaller
        xor 128
        ld d,a
        push hl
        ld hl,7
        add hl,sp
        ld a,(hl)
        xor 128
        ld (hl),a
        pop hl
        jp __lucmp
endif
ifused __lucmp                          ; the same, unsigned
__lucmp: pop bc
        ex de,hl
        ex (sp),hl
        or a
        sbc hl,de
        pop de
        ex (sp),hl
        sbc hl,de
        pop de
        push bc
        ret nz
        jr c,.less                      ; (upper words 0 and #FFFF with a borrow from below: zero, and yet smaller)
        ld a,d
        or e
        ret
.less   ld a,1
        or a
        scf
        ret
endif
ifused __lshl                           ; DEHL = left << L
__lshl: pop bc
        ld a,l
        pop hl
        pop de
        push bc
        and 31
        ret z
        ld b,a
.l      add hl,hl
        rl e
        rl d
        djnz .l
        ret
endif
ifused __lshr                           ; DEHL = left >> L, unsigned
__lshr: pop bc
        ld a,l
        pop hl
        pop de
        push bc
        and 31
        ret z
        ld b,a
.l      srl d
        rr e
        rr h
        rr l
        djnz .l
        ret
endif
ifused __lsar                           ; DEHL = left >> L, signed
__lsar: pop bc
        ld a,l
        pop hl
        pop de
        push bc
        and 31
        ret z
        ld b,a
.l      sra d
        rr e
        rr h
        rr l
        djnz .l
        ret
endif
ifused __land                           ; DEHL = left & DEHL
__land: pop bc
        ex de,hl
        ex (sp),hl
        ld a,h
        and d
        ld h,a
        ld a,l
        and e
        ld l,a
        pop de
        ex (sp),hl
        ld a,h
        and d
        ld d,a
        ld a,l
        and e
        ld e,a
        pop hl
        push bc
        ret
endif
ifused __lor                            ; DEHL = left | DEHL
__lor:  pop bc
        ex de,hl
        ex (sp),hl
        ld a,h
        or d
        ld h,a
        ld a,l
        or e
        ld l,a
        pop de
        ex (sp),hl
        ld a,h
        or d
        ld d,a
        ld a,l
        or e
        ld e,a
        pop hl
        push bc
        ret
endif
ifused __lxor                           ; DEHL = left ^ DEHL
__lxor: pop bc
        ex de,hl
        ex (sp),hl
        ld a,h
        xor d
        ld h,a
        ld a,l
        xor e
        ld l,a
        pop de
        ex (sp),hl
        ld a,h
        xor d
        ld d,a
        ld a,l
        xor e
        ld e,a
        pop hl
        push bc
        ret
endif
ifused __ladd                           ; DEHL = left + DEHL
__ladd: pop bc
        ex de,hl
        ex (sp),hl
        add hl,de
        pop de
        ex (sp),hl
        adc hl,de
        ex de,hl
        pop hl
        push bc
        ret
endif
ifused __lsub                           ; DEHL = left - DEHL
__lsub: pop bc
        ex de,hl
        ex (sp),hl
        or a
        sbc hl,de
        pop de
        ex (sp),hl
        sbc hl,de
        ex de,hl
        pop hl
        push bc
        ret
endif
ifused __lneg                           ; DEHL = -DEHL
__lneg: call __lcom
        inc hl
        ld a,h
        or l
        ret nz
        inc de
        ret
endif
ifused __lcom                           ; DEHL = ~DEHL
__lcom: ld a,l
        cpl
        ld l,a
        ld a,h
        cpl
        ld h,a
        ld a,e
        cpl
        ld e,a
        ld a,d
        cpl
        ld d,a
        ret
endif
ifused __lload                          ; DEHL = the long at HL
__lload: ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a
        ex de,hl
        ret
endif
ifused __lstore                         ; the long DEHL to the address BC
__lstore: ld a,l
        ld (bc),a
        inc bc
        ld a,h
        ld (bc),a
        inc bc
        ld a,e
        ld (bc),a
        inc bc
        ld a,d
        ld (bc),a
        ret
endif

;---- flags to 1 or 0 in HL, after a comparison of longs or floats ---------------
ifused __bc
__bc:   ld hl,0
        adc hl,hl
        ret
endif
ifused __bnc
__bnc:  ccf
        ld hl,0
        adc hl,hl
        ret
endif
ifused __bz
__bz:   ld hl,1
        ret z
        dec l
        ret
endif
ifused __bnz
__bnz:  ld hl,0
        ret z
        inc l
        ret
endif

;---- classes ---------------------------------------------------------------------
ifused __pure                           ; a virtual function that no class filled in
__pure: ret
endif

;-----------------------------------------------------------------------------
; SuperBASIC (sdk/sb/sb.cpp, plan item 159): void sb_fast(). The statements a
; loop is made of, run from the tokens without the C: an integer or a byte
; variable or an element of an array of one dimension = an expression; next,
; if, while, until, wend, goto, gosub, return; a line's end, a colon, a label.
; An expression here is whole numbers, such variables, elements and constants,
; brackets, a minus before a value, and + - * = <> < > <= >= and or.
; Anything else (strings, fixed point, functions, / mod, a mistake) is left as
; it was found: ip at the statement's start, for run() in C, which does that
; one statement and comes back here. So nothing is decided here that C does
; not decide the same way; it is the same work in a tenth of the time.
; Assembly because it is the hot spot of every program: `a = a + i` 1.3 ms in
; lcc's code. The tokens' numbers are sb.cpp's (main checks them).
;-----------------------------------------------------------------------------
ifused _sb_fast
_sb_fast:
        ld (_sbf_sp),sp
        ld hl,(_ip)
sbf_loop:                               ; HL: a statement starts here
        ld (_sbf_at),hl
        ld a,(hl)
        cp 4                            ; T_VAR
        jp z,sbf_let
        cp 146                          ; next
        jp z,sbf_next
        or a
        jr z,sbf_eol
        cp ':'
        jr z,sbf_skip1
        cp 6                            ; T_LABDEF
        jr z,sbf_skip2
        cp 134                          ; if
        jp z,sbf_if
        cp 139                          ; while
        jp z,sbf_while
        cp 142                          ; until
        jp z,sbf_while
        cp 140                          ; wend
        jp z,sbf_wend
        cp 129                          ; goto
        jp z,sbf_goto
        cp 130                          ; gosub
        jp z,sbf_gosub
        cp 131                          ; return
        jp z,sbf_ret
        cp 200                          ; endproc
        jp z,sbf_ret
sbf_bail:                               ; not ours: as it was found (0 for sb_expr)
        ld sp,(_sbf_sp)
        ld hl,(_sbf_at)
        ld (_ip),hl
        ld hl,0
        ret

; int sb_expr(): the expression at ip, when it is one of those above: 1, its value in vi (vt a
; whole number) and ip behind it; 0 and nothing changed when it is not (C works it out)
_sb_expr:
        ld (_sbf_sp),sp
        ld hl,(_ip)
        ld (_sbf_at),hl
        ld b,1
        call sbf_ev
        ld (_ip),hl
        ld (_vi),de
        ld hl,0
        ld (_vt),hl
        inc hl
        ret
sbf_eol:
        ld a,(_g_snd)                   ; (a tune plays: C looks after it at a line's end)
        or a
        jr nz,sbf_bail
        inc hl
        ld de,(_g_pend)
        ld a,l
        sub e
        ld a,h
        sbc a,d
        jr c,sbf_loop
        jr sbf_bail                     ; the program's end: C's
sbf_skip2:
        inc hl
sbf_skip1:
        inc hl
        jp sbf_loop

; variable = expression
sbf_let:
        inc hl                          ; a plain whole variable = ...: its place is in g_fv
        ld c,(hl)
        inc hl
        ld a,(hl)
        cp #3D                          ; =
        jr nz,sbf_let0
        push hl
        ld b,0
        ld hl,_g_fv
        add hl,bc
        add hl,bc
        ld e,(hl)
        inc hl
        ld d,(hl)
        pop hl
        ld a,d
        or e
        jr z,sbf_let0
        inc hl
        push de
        ld b,1
        call sbf_ev
        ld a,(hl)
        or a
        jr z,sbf_let3
        cp ':'
        jr z,sbf_let3
        cp 136
        jp nz,sbf_bail
sbf_let3:
        ex (sp),hl
        ld (hl),e
        inc hl
        ld (hl),d
        pop hl
        jp sbf_loop
sbf_let0:
        dec hl
        dec hl
        call sbf_place                  ; DE its address, A 0 a word, 1 a byte
        ld b,a
        ld a,(hl)
        cp #3D                          ; =
        jp nz,sbf_bail
        inc hl
        push de
        push bc
        ld b,1
        call sbf_ev
        ld a,(hl)                       ; the statement ends here, or it is not ours
        or a
        jr z,sbf_let1
        cp ':'
        jr z,sbf_let1
        cp 136                          ; else
        jp nz,sbf_bail
sbf_let1:
        pop bc
        ex (sp),hl
        ld (hl),e
        dec b
        jr z,sbf_let2
        inc hl
        ld (hl),d
sbf_let2:
        pop hl
        jp sbf_loop

; next [v]: the for's record says where the variable, the last value, the step and the body are
sbf_next:
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        inc hl
        push hl
        ld hl,_g_prog
        add hl,de                       ; the for
        push hl
        ld de,7
        add hl,de
        ld c,(hl)                       ; its variable
        pop de
        pop hl
        ld a,(hl)
        cp 4
        jr nz,sbf_next1
        inc hl
        ld a,(hl)
        cp c
        jp nz,sbf_bail
        inc hl
sbf_next1:
        push hl                         ; [ip]
        ld b,0
        ex de,hl
        inc hl
        inc hl
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        ld hl,_g_prog
        add hl,de                       ; the record: last, step, body
        push hl
        ld hl,_g_fv
        add hl,bc
        add hl,bc
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a                          ; the variable
        or h
        jp z,sbf_bail                   ; (a byte that counts: C)
        pop de
        push hl                         ; [ip][variable]
        ex de,hl
        ld c,(hl)
        inc hl
        ld b,(hl)                       ; BC = last
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)                       ; DE = step
        inc hl
        ex (sp),hl                      ; HL = variable, [ip][body's place]
        ld a,d
        ex af,af'                       ; (the step's sign)
        ld a,(hl)
        add a,e
        ld (hl),a
        ld e,a
        inc hl
        ld a,(hl)
        adc a,d
        ld (hl),a
        ld d,a                          ; DE = the new value
        ex af,af'
        rla
        jr c,sbf_next2
        ld h,b                          ; up: once more unless last < value
        ld l,c
        or a
        sbc hl,de
        jr sbf_next3
sbf_next2:
        ex de,hl                        ; down: once more unless value < last
        or a
        sbc hl,bc
sbf_next3:
        ld a,h
        jp po,sbf_next4
        xor 128
sbf_next4:
        rla
        jr c,sbf_next5
        pop hl                          ; the body again
        ld e,(hl)
        inc hl
        ld d,(hl)
        ld hl,_g_prog
        add hl,de
        pop de
        jp sbf_loop
sbf_next5:
        pop hl
        pop hl
        jp sbf_loop

; if condition then: a false one goes where the word behind `if` says (0: not known yet, C finds it)
sbf_if:
        inc hl
        push hl
        inc hl
        inc hl
        inc hl
        ld b,1
        call sbf_ev
        ld a,(hl)
        cp 135                          ; then
        jp nz,sbf_bail
        inc hl
        ld a,d
        or e
        jr z,sbf_if1
        pop de
        jp sbf_loop
sbf_if1:
        pop hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        ld a,d
        or e
        jp z,sbf_bail
        ld hl,_g_prog
        add hl,de
        jp sbf_loop

; while condition, until condition: a false one goes where the word behind it says
sbf_while:
        inc hl
        push hl
        inc hl
        inc hl
        inc hl
        ld b,1
        call sbf_ev
        ld a,d
        or e
        jr z,sbf_while1
        pop de
        jp sbf_loop
sbf_while1:
        pop hl
        dec hl
sbf_wend:
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        ld hl,_g_prog
        add hl,de
        jp sbf_loop

sbf_gosub:
        inc hl
        ld a,(hl)
        cp 5                            ; T_LABEL
        jp nz,sbf_bail
        inc hl
        ld c,(hl)
        inc hl                          ; where return comes back to
        ld a,(_g_sp)
        cp 48
        jp nc,sbf_bail                  ; (the stack is full: C says so)
        ld de,_g_prog
        or a
        sbc hl,de
        ex de,hl
        ld l,a
        ld h,0
        add hl,hl
        push bc
        ld bc,_g_stack
        add hl,bc
        pop bc
        ld (hl),e
        inc hl
        ld (hl),d
        inc a
        ld (_g_sp),a
        jr sbf_goto1
sbf_goto:
        inc hl
        ld a,(hl)
        cp 5
        jp nz,sbf_bail
        inc hl
        ld c,(hl)
sbf_goto1:
        ld b,0
        ld hl,_g_lpos
        add hl,bc
        add hl,bc
        ld e,(hl)
        inc hl
        ld d,(hl)
        ld hl,_g_prog
        add hl,de
        jp sbf_loop

sbf_ret:
        ld a,(_g_sp)
        or a
        jp z,sbf_bail
        dec a
        ld c,a
        ld a,(_g_until)                 ; (the return that ends run(): C's)
        cp c
        jp z,sbf_bail
        ld a,c
        ld (_g_sp),a
        ld l,a
        ld h,0
        add hl,hl
        ld de,_g_stack
        add hl,de
        ld e,(hl)
        inc hl
        ld d,(hl)
        ld hl,_g_prog
        add hl,de
        jp sbf_loop

; An expression from HL, of the operators whose level is B or more -> DE; HL behind it.
sbf_ev: push bc
        call sbf_opd
        jr sbf_ev1
sbf_ev0:
        pop bc
        ret
sbf_ev1:
        ld a,(hl)
        or a                            ; (what ends most expressions, without the table)
        jr z,sbf_ev0
        cp ':'
        jr z,sbf_ev0
        cp 135
        jr z,sbf_ev0
        cp ')'
        jr z,sbf_ev0
        push hl
        ld l,a
        ld h,0
        ld bc,_g_prec
        add hl,bc
        ld a,(hl)                       ; the level of what follows (0: no operator)
        pop hl
        or a
        jp z,sbf_ev9
        pop bc
        push bc
        cp b
        jp c,sbf_ev9
        ld b,a
        ld c,(hl)
        cp 7                            ; + -
        jr z,sbf_ev2
        cp 5                            ; the comparisons
        jr z,sbf_ev2
        cp 3                            ; and
        jr z,sbf_ev2
        cp 2                            ; or
        jr z,sbf_ev2
        cp 9                            ; * (/ is C's)
        jp nz,sbf_bail
        ld a,c
        cp '*'
        jp nz,sbf_bail
sbf_ev2:
        inc hl
        push de
        push bc
        inc b
        call sbf_ev                     ; the right side: what binds tighter
        pop bc
        ex (sp),hl                      ; HL the left side, DE the right
        ld a,b
        cp 7
        jr z,sbf_add
        cp 5
        jr z,sbf_cmp
        cp 9
        jr z,sbf_mul
        cp 3
        jr z,sbf_and
        ld a,h
        or d
        ld d,a
        ld a,l
        or e
        ld e,a
        jr sbf_ev8
sbf_and:
        ld a,h
        and d
        ld d,a
        ld a,l
        and e
        ld e,a
        jr sbf_ev8
sbf_mul:
        call __mul
        ex de,hl
        jr sbf_ev8
sbf_add:
        ld a,c
        cp '+'
        jr nz,sbf_sub
        add hl,de
        ex de,hl
        jr sbf_ev8
sbf_sub:
        or a
        sbc hl,de
        ex de,hl
        jr sbf_ev8
sbf_cmp:
        or a
        sbc hl,de
        ld a,h
        jp po,sbf_cmp1
        xor 128
sbf_cmp1:
        and 128                         ; 128: the left side is less
        ld b,a
        ld a,h
        or l
        ld a,b
        jr nz,sbf_cmp2
        ld a,1                          ; 1: they are equal
sbf_cmp2:
        ld b,a
        ld a,c
        ld de,#0001                     ; E: what must be set; D 1: what must not
        cp '='
        jr z,sbf_cmp3
        ld e,128
        cp '<'
        jr z,sbf_cmp3
        ld e,129
        cp 7                            ; <=
        jr z,sbf_cmp3
        ld d,1
        cp '>'
        jr z,sbf_cmp3
        ld e,128
        cp 8                            ; >=
        jr z,sbf_cmp3
        ld e,1                          ; <>
sbf_cmp3:
        ld a,b
        and e
        jr z,sbf_cmp4
        ld a,1
sbf_cmp4:
        xor d
        neg                             ; true is -1
        ld e,a
        ld d,a
sbf_ev8:
        pop hl
        jp sbf_ev1
sbf_ev9:
        pop bc
        ret

; a value: a number, a variable, an element, a constant, ( ), - value -> DE
sbf_opd:
        ld a,(hl)
        cp 4
        jr z,sbf_opd3
        cp 1                            ; T_INT
        jr nz,sbf_opd1
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ret
sbf_opd1:
        cp '('
        jr nz,sbf_opd2
        call sbf_deep
        inc hl
        ld b,1
        call sbf_ev
        ld a,(hl)
        cp ')'
        jp nz,sbf_bail
        inc hl
        ret
sbf_opd2:
        cp '@'                          ; @label: where its data is
        jr nz,sbf_opd7
        inc hl
        ld a,(hl)
        cp 5
        jp nz,sbf_bail
        inc hl
        ld c,(hl)
        inc hl
        push hl
        ld b,0
        ld hl,_g_laddr
        add hl,bc
        add hl,bc
        ld e,(hl)
        inc hl
        ld d,(hl)
        pop hl
        ret
sbf_opd7:
        cp '-'
        jp nz,sbf_bail
        inc hl
        call sbf_opd
        xor a
        sub e
        ld e,a
        sbc a,a
        sub d
        ld d,a
        ret
sbf_opd3:
        inc hl                          ; a plain whole variable: its place is in g_fv
        ld c,(hl)
        inc hl
        push hl
        ld b,0
        ld hl,_g_fv
        add hl,bc
        add hl,bc
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a
        or h
        jr z,sbf_opd6
        ld e,(hl)
        inc hl
        ld d,(hl)
        pop hl
        ret
sbf_opd6:
        pop hl
        dec hl
        dec hl
        push hl
        inc hl
        ld hl,_g_skind
        add hl,bc
        ld a,(hl)
        cp 2                            ; a constant: its value is where a variable's place is
        jr z,sbf_opd5
        pop hl
        call sbf_place
        ex de,hl
        or a
        jr nz,sbf_opd4
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a
        ex de,hl
        ret
sbf_opd4:
        ld l,(hl)
        ld h,0
        ex de,hl
        ret
sbf_opd5:
        ld hl,_g_stype
        add hl,bc
        ld a,(hl)
        or a
        jp nz,sbf_bail
        ld hl,_g_saddr
        add hl,bc
        add hl,bc
        ld e,(hl)
        inc hl
        ld d,(hl)
        pop hl
        inc hl
        inc hl
        ret

; HL at a variable's token -> DE where its value is, A 0 a word, 1 a byte; HL behind it (and its
; subscript). Whole numbers and bytes, plain or of an array of one dimension.
sbf_place:
        inc hl
        ld c,(hl)
        inc hl
        ld b,0
        push hl
        ld hl,_g_stype
        add hl,bc
        ld a,(hl)
        cp 2
        jp nc,sbf_bail
        push af
        ld hl,_g_saddr
        add hl,bc
        add hl,bc
        ld e,(hl)
        inc hl
        ld d,(hl)
        ld hl,_g_skind
        add hl,bc
        ld a,(hl)
        or a
        jr z,sbf_place2
        dec a
        jp nz,sbf_bail                  ; (a constant, a procedure)
        pop af
        pop hl
        push af
        ld a,(hl)
        cp '('
        jp nz,sbf_bail
        call sbf_deep
        inc hl
        push de
        push bc
        ld b,1
        call sbf_ev                     ; the subscript
        ld a,(hl)
        cp ')'
        jp nz,sbf_bail
        inc hl
        pop bc
        push hl
        ld hl,_g_sd2
        add hl,bc
        add hl,bc
        ld a,(hl)
        inc hl
        or (hl)
        jp nz,sbf_bail                  ; (two dimensions)
        ld hl,_g_sd1
        add hl,bc
        add hl,bc
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a
        ex de,hl
        or a
        sbc hl,de
        jp nc,sbf_bail                  ; (out of range: C says so)
        add hl,de
        pop bc
        pop de
        pop af
        or a
        jr nz,sbf_place1
        add hl,hl
sbf_place1:
        add hl,de
        ld de,_g_prog
        add hl,de
        ex de,hl
        ld h,b
        ld l,c
        ret
sbf_place2:
        ld hl,_g_prog
        add hl,de
        ex de,hl
        pop af
        pop hl
        ld b,a
        ld a,(hl)
        cp '('
        jp z,sbf_bail
        ld a,b
        ret

; brackets inside brackets: not past 256 bytes of stack (the rest is C's)
sbf_deep:
        push hl
        ld hl,(_sbf_sp)
        or a
        sbc hl,sp
        ld a,h
        or a
        pop hl
        ret z
        jp sbf_bail
endif

;---- a text looked for in memory, whatever the case of its letters ---------------------------
; int memfindi(const char *buf, int n, const char *q)   where q, in small letters and ended by
; a 0, first stands in the n bytes from buf, a capital letter there counting as its small one:
; how far in, or -1. (sbhelp looks through its whole book with it, plan item 165: in assembler
; because a loop of C over 50K bytes takes some 15 seconds and this one under two.)
ifused _memfindi
_memfindi:
        ld hl,2
        add hl,sp
        ld e,(hl)
        inc hl
        ld d,(hl)                       ; DE = buf
        inc hl
        ld c,(hl)
        inc hl
        ld b,(hl)                       ; BC = n
        inc hl
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a                          ; HL = q
        push de
        push hl                         ; on the stack: q, buf
        ld a,(hl)
        or a
        jr z,.none                      ; (nothing to look for)
.len    inc hl                          ; BC = n - the length of q + 1: the places it can start at
        ld a,(hl)                       ; (so the comparing below never asks where the bytes end)
        or a
        jr z,.lend
        ld a,b
        or c
        jr z,.none
        dec bc
        jr .len
.lend   ld a,b
        or c
        jr z,.none
        pop hl
        push hl
        ld a,(hl)
        or 32
        ex de,hl                        ; HL = buf
        ld e,a                          ; E = q's first byte with bit 5 set
        ld a,c                          ; B: the bytes of the first round (0: 256), C: the rounds
        ld c,b
        ld b,a
        or a
        jr z,.scan
        inc c
; 44 T a byte: a byte that is q's first with bit 5 set is a capital or small letter of it (or,
; for what is no letter, a byte that .try turns down). The loop that folded each byte and kept
; a count of 16 bits took 104: 1.5 s for the 57K of sbhelp's book (plan item 166)
.scan   ld a,(hl)
        or 32
        cp e
        jr z,.try
.adv    inc hl
        djnz .scan
        dec c
        jr nz,.scan
.none   pop hl
        pop hl
        ld hl,-1
        ret
.try    push hl                         ; all of q here? on the stack: counters, the place, q, buf
        push bc
        ex de,hl                        ; DE = the bytes
        ld hl,4
        add hl,sp
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a                          ; HL = q
.t1     ld a,(hl)
        or a
        jr z,.found
        ld c,a
        ld a,(de)
        cp 'A'
        jr c,.c1
        cp 'Z'+1
        jr nc,.c1
        or 32
.c1     cp c
        jr nz,.fail
        inc hl
        inc de
        jr .t1
.fail   pop bc
        pop hl
        pop de                          ; (q: E as it was)
        push de
        ld a,(de)
        or 32
        ld e,a
        jr .adv
.found  pop bc
        pop hl                          ; the place
        pop de
        pop de                          ; buf
        or a
        sbc hl,de                       ; how far in
        ret
endif

;---- a GIF picture (gif.h, plan item 169) -------------------------------------
; The three loops of reading a GIF that C is too slow for on a Z80 (a statement of C is 0.15 ms:
; a picture of 300 x 200 would take a minute; here some six seconds): LZW, the pixels of a row
; added up into the cells of a smaller picture, and those turned into the four pens of Mode 1.
; sdk/desk/gifpic.cpp is the program around them; on the PC gif.h has them in C, and tests/gif.py
; wants the same bytes from both.
;
; void lzw_start(int bits, char *tables)
;   bits: how many bits a pixel's code has (2-8: the byte before a picture's data). tables: 16384
;   bytes of the program's for the 4096 codes: the code each one continues (two bytes), its last
;   pixel, and 4096 bytes where the pixels of a code wait to be written, the last one first.
; int lzw_run(const char *in, int nin, char *out, int nout)
;   decodes on: nin bytes of the picture's data at `in`, pixels to `out`, until the data is used
;   up, the room is, or the picture ends -> 0 (lzw_used bytes of `in` were taken, lzw_made pixels
;   written: come again with more of either), 1 the end code came, -1 this is not LZW's.
ifused _lzw_run
_lzw_start:
        ld hl,2
        add hl,sp
        ld a,(hl)
        inc hl
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        ld (__lzt),de
        ld b,a                          ; B = bits
        inc a
        ld (__lzc0),a                   ; the first codes have a bit more
        ld hl,1
.sh     add hl,hl
        djnz .sh
        ld (__lzcl),hl                  ; the clear code: 1 << bits
        dec hl
        ld a,l
        ld (__lzlim),a                  ; the last pixel's value (255 for 8 bits)
        ld hl,16384
        add hl,de
        ld (__lzend),hl
        ld (__lzsp),hl                  ; nothing waits
        xor a
        ld (__lznv),a
        ld (__lzoff),a
; the codes as at the start (a clear code)
__lzres: ld a,(__lzc0)
        ld (__lzcs),a
        ld b,a
        ld hl,1
.m      add hl,hl
        djnz .m
        dec hl
        ld (__lzmask),hl
        ld hl,(__lzcl)
        inc hl
        inc hl
        ld (__lzav),hl                  ; the next code free
        ld hl,#FFFF
        ld (__lzold),hl                 ; no code before this one
        ret

_lzw_run:
        ld hl,2
        add hl,sp
        ld de,__lzin
        ld bc,8
        ldir                            ; in, nin, out, nout
        ld hl,(__lznin)
        ld (__lzn0),hl
        ld hl,(__lznout)
        ld (__lzo0),hl
.loop   ld hl,(__lzend)                 ; 1. the pixels that wait: as many as there is room for
        ld de,(__lzsp)
        or a
        sbc hl,de
        jr z,.code
        ld bc,(__lznout)
        ld a,b
        or c
        jp z,.more
        push hl
        or a
        sbc hl,bc
        pop hl
        jr nc,.room
        ld b,h
        ld c,l
.room   ld hl,(__lznout)
        or a
        sbc hl,bc
        ld (__lznout),hl
        ld hl,(__lzsp)
        ld de,(__lzout)
        ldir
        ld (__lzsp),hl
        ld (__lzout),de
        jr .loop
.code   ld a,(__lzoff)                  ; 2. a code: its bits lie in up to three bytes of the data,
        ld hl,__lzcs                    ; from bit __lzoff of the first
        add a,(hl)
        add a,7
        rrca
        rrca
        rrca
        and 3
        ld b,a                          ; B = the bytes it needs
.fill   ld a,(__lznv)
        cp b
        jr nc,.have
        ld hl,(__lznin)
        ld a,h
        or l
        jp z,.more
        dec hl
        ld (__lznin),hl
        ld hl,(__lzin)
        ld c,(hl)
        inc hl
        ld (__lzin),hl
        ld a,(__lznv)
        ld e,a
        ld d,0
        ld hl,__lzf
        add hl,de
        ld (hl),c
        inc a
        ld (__lznv),a
        jr .fill
.have   ld hl,(__lzf)
        ld a,(__lzf+2)
        ld c,a                          ; C H L = the three bytes
        ld a,(__lzoff)
        or a
        jr z,.mask
        ld b,a
.shr    srl c
        rr h
        rr l
        djnz .shr
.mask   ld de,(__lzmask)
        ld a,l
        and e
        ld l,a
        ld a,h
        and d
        ld h,a                          ; HL = the code
        ld a,(__lzoff)                  ; past its bits: the bytes they used up leave
        ld b,a
        ld a,(__lzcs)
        add a,b
.drop   cp 8
        jr c,.kept
        sub 8
        ld de,(__lzf+1)
        ld (__lzf),de
        ex de,hl
        ld hl,__lznv
        dec (hl)
        ex de,hl
        jr .drop
.kept   ld (__lzoff),a
        ld de,(__lzcl)                  ; 3. what the code is
        or a
        sbc hl,de
        add hl,de                       ; (ADD HL keeps Z)
        jr nz,.notcl
        call __lzres
        jp .loop
.notcl  inc de
        or a
        sbc hl,de
        add hl,de
        jp z,.end                       ; the end code
        ld bc,(__lzold)
        ld a,b
        and c
        inc a
        jr nz,.next
        ld a,h                          ; the first after a clear: a pixel
        or a
        jp nz,.bad
        ld a,(__lzlim)
        cp l
        jp c,.bad
        ld (__lzold),hl
        ld a,l
        ld (__lzfc),a
        ld hl,(__lzsp)
        dec hl
        ld (hl),a
        ld (__lzsp),hl
        jp .loop
.next   ld (__lznew),hl                 ; HL = the code, BC = the one before it
        ld de,(__lzav)
        or a
        sbc hl,de
        add hl,de
        jr c,.known
        jp nz,.bad                      ; a code not made yet
        ld hl,(__lzsp)                  ; the one being made: the code before, and that one's first
        dec hl                          ; pixel again
        ld a,(__lzfc)
        ld (hl),a
        ld (__lzsp),hl
        ld h,b
        ld l,c
.known  ld de,(__lzsp)                  ; its pixels, the last first: DE down the waiting bytes
        ld bc,(__lzt)
        ld a,h
        or a
        jr nz,.walk
        ld a,(__lzlim)
        cp l
        jr nc,.root
.walk   push hl                         ; 133 T-states a pixel
        add hl,bc
        ld a,h
        add a,32
        ld h,a                          ; (the last pixels: 8192 bytes after the codes)
        ld a,(hl)
        dec de
        ld (de),a
        pop hl
        add hl,hl
        add hl,bc
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a                          ; the code it continues
        ld a,h
        or a
        jr nz,.walk
        ld a,(__lzlim)
        cp l
        jr c,.walk
.root   ld a,l                          ; a pixel: the first of the code's
        ld (__lzfc),a
        dec de
        ld (de),a
        ld (__lzsp),de
        ld hl,(__lzav)                  ; a new code: the one before, and this pixel
        ld a,h
        cp 16
        jr nc,.full                     ; (4096 of them: no more until a clear)
        push hl
        add hl,bc
        ld a,h
        add a,32
        ld h,a
        ld a,(__lzfc)
        ld (hl),a
        pop hl
        push hl
        add hl,hl
        add hl,bc
        ld de,(__lzold)
        ld (hl),e
        inc hl
        ld (hl),d
        pop hl
        inc hl
        ld (__lzav),hl
        ld de,(__lzmask)                ; past the last code of this many bits: a bit more, to 12
        or a
        sbc hl,de
        jr c,.full
        jr z,.full
        ld a,(__lzcs)
        cp 12
        jr nc,.full
        inc a
        ld (__lzcs),a
        ex de,hl
        add hl,hl
        inc hl
        ld (__lzmask),hl
.full   ld hl,(__lznew)
        ld (__lzold),hl
        jp .loop
.more   ld hl,0
        jr .ret
.bad    ld hl,-1
        jr .ret
.end    ld hl,1
.ret    push hl
        ld hl,(__lzn0)
        ld de,(__lznin)
        or a
        sbc hl,de
        ld (_lzw_used),hl
        ld hl,(__lzo0)
        ld de,(__lznout)
        or a
        sbc hl,de
        ld (_lzw_made),hl
        pop hl
        ret
_lzw_used: ds 2,LX_V
_lzw_made: ds 2,LX_V
__lzin: ds 2,LX_V                       ; (these four in the order of lzw_run's arguments)
__lznin: ds 2,LX_V
__lzout: ds 2,LX_V
__lznout: ds 2,LX_V
__lzn0: ds 2,LX_V
__lzo0: ds 2,LX_V
__lzt:  ds 2,LX_V                       ; the tables
__lzend: ds 2,LX_V                      ; their end
__lzsp: ds 2,LX_V                       ; the first pixel that waits (__lzend: none)
__lzcl: ds 2,LX_V                       ; the clear code
__lzav: ds 2,LX_V                       ; the next code free
__lzold: ds 2,LX_V                      ; the code before (#FFFF: none since the clear)
__lznew: ds 2,LX_V
__lzmask: ds 2,LX_V
__lzf:  ds 3,LX_V                            ; bytes of the data whose bits are not all used
__lznv: ds 1,LX_V                       ; how many of them
__lzoff: ds 1,LX_V                      ; the first bit not used, of the first
__lzc0: ds 1,LX_V                       ; the bits of a code after a clear
__lzcs: ds 1,LX_V                       ; and now
__lzlim: ds 1,LX_V
__lzfc: ds 1,LX_V                       ; the first pixel of the code before
endif

; void gif_acc(const char *px, int n, unsigned *sums, const char *lum, int s)
;   a row of pixels into n cells, s pixels each: to each cell's sum the pixels' shares are added.
;   lum: 512 bytes that begin a page, the low bytes of the 256 colours' shares, then the high
;   ones (a colour's luminance x 256 / the pixels a cell takes: the sum's high byte is the
;   cell's luminance, and nothing is divided here). 79 T-states a pixel.
ifused _gif_acc
_gif_acc:
        ld hl,2
        add hl,sp
        ld de,__gaa
        ld bc,10
        ldir                            ; px, n, sums, lum, s
        ld a,(__gaa+2)
        or a
        ret z
        ld a,(__gaa+7)
        exx
        ld h,a                          ; H' = the page of the shares' low bytes
        exx
        ld de,(__gaa)                   ; DE = the pixels
        ld hl,(__gaa+4)                 ; HL = the sums
.cell   ld c,(hl)
        inc hl
        ld b,(hl)
        dec hl
        push bc
        exx
        pop de                          ; DE' = the cell's sum so far
        exx
        ld a,(__gaa+8)
        ld b,a
.px     ld a,(de)
        inc de
        exx
        ld l,a
        ld c,(hl)
        inc h
        ld b,(hl)
        dec h
        ex de,hl
        add hl,bc
        ex de,hl
        exx
        djnz .px
        exx
        push de
        exx
        pop bc
        ld (hl),c
        inc hl
        ld (hl),b
        inc hl
        ld a,(__gaa+2)
        dec a
        ld (__gaa+2),a
        jr nz,.cell
        ret
__gaa:  ds 10,LX_V
endif

; void gif_pack(unsigned *sums, int n, char *out, int y, const char *pat)
;   n cells of line y into bytes of Mode 1, four pixels each (the last filled up with pen 0), and
;   their sums cleared for the next line. A cell's luminance L (its sum's high byte; 250 and more
;   is white) becomes one of four levels by a threshold that goes round a square of 4 x 4 pixels,
;   so that 16 shades show: (3 L + threshold) / 256. pat: for each level the bits of its pen as
;   the last pixel of a byte has them (#00, #10, #01, #11: bit 4 the pen's bit 0, bit 0 its bit 1).
ifused _gif_pack
_gif_pack:
        ld hl,2
        add hl,sp
        ld de,__gpa
        ld bc,10
        ldir                            ; sums, n, out, y, pat
        ld a,(__gpa+6)
        and 3
        add a,a
        add a,a
        ld hl,__gpbay
        add a,l
        ld l,a
        jr nc,.nc
        inc h
.nc     ld (__gpb),hl                   ; this line's four thresholds
        ld hl,(__gpa+4)
        ld de,(__gpa+8)
        exx                             ; HL' = the bytes, DE' = pat
        ld hl,(__gpa)                   ; HL = the sums
        ld a,(__gpa+2)
        or a
        ret z
        ld b,a                          ; B = the cells
.byte   ld de,(__gpb)                   ; a byte: DE = the thresholds from the first, C = the byte
        ld c,0
        ld a,4
.pix    ld (__gpk),a
        ld (hl),0
        inc hl
        ld a,(hl)
        ld (hl),0
        inc hl
        cp 250
        jr c,.dim
        ld a,255
.dim    push hl
        ld l,a                          ; L = the luminance; H = the level: the carries of
        ld h,0                          ; L + L + L + the threshold
        add a,l
        jr nc,.c1
        inc h
.c1     add a,l
        jr nc,.c2
        inc h
.c2     ex de,hl
        add a,(hl)
        inc hl
        ex de,hl
        jr nc,.c3
        inc h
.c3     ld a,h
        exx
        push hl
        ld l,a
        ld h,0
        add hl,de
        ld a,(hl)                       ; the level's pen
        pop hl
        exx
        sla c
        or c
        ld c,a
        pop hl
        dec b
        jr z,.last
        ld a,(__gpk)
        dec a
        jr nz,.pix
        ld a,c
        exx
        ld (hl),a
        inc hl
        exx
        jr .byte
.last   ld a,(__gpk)                    ; the last byte: its pixels to the left, pen 0 after them
        dec a
        jr z,.put
        ld b,a
.left   sla c
        djnz .left
.put    ld a,c
        exx
        ld (hl),a
        exx
        ret
__gpbay: db 8,136,40,168, 200,72,232,104, 56,184,24,152, 248,120,216,88
__gpa:  ds 10,LX_V
__gpb:  ds 2,LX_V
__gpk:  ds 1,LX_V
endif

; void gif_c27(unsigned short *r, unsigned short *g, unsigned short *b, int n, char *out, int y)
;   n cells of line y, each with the sums of its red, green and blue as gif_acc leaves them (the
;   high byte of a sum is that light, 0-255), become the CPC's colours, 0-26: 9 x green + 3 x red
;   + blue, each of them 0, 1 or 2 by the threshold that goes round a square of 4 x 4 pixels
;   (250 and more is 2: white is white). The sums are cleared, and gif_cnt[colour] counts the
;   cells of each colour: a picture for the sixteen pens of Mode 0 (plan item 175).
ifused _gif_c27
_gif_c27:
        ld hl,2
        add hl,sp
        ld de,__c2r
        ld bc,12
        ldir                            ; r, g, b, n, out, y
        ld a,(__c2y)
        and 3
        add a,a
        add a,a
        ld (__c2row),a
        xor a
        ld (__c2i),a
.cell   ld hl,(__c2n)
        ld a,h
        or l
        ret z
        dec hl
        ld (__c2n),hl
        ld a,(__c2i)                    ; the threshold of this cell: C
        ld c,a
        inc a
        and 3
        ld (__c2i),a
        ld a,(__c2row)
        add a,c
        ld e,a
        ld d,0
        ld hl,__c2bay
        add hl,de
        ld c,(hl)
        ld b,0                          ; B = the colour so far
        ld hl,(__c2g)
        call .level
        ld (__c2g),hl
        ld hl,(__c2r)
        call .level
        ld (__c2r),hl
        ld hl,(__c2b)
        call .level
        ld (__c2b),hl
        ld hl,(__c2out)
        ld (hl),b
        inc hl
        ld (__c2out),hl
        ld a,b                          ; one more of that colour
        add a,a
        ld e,a
        ld d,0
        ld hl,_gif_cnt
        add hl,de
        inc (hl)
        jr nz,.cell
        inc hl
        inc (hl)
        jr .cell
; HL = a cell's sum, which is cleared -> B = 3 * B + its level through threshold C, HL the next
.level  ld (hl),0
        inc hl
        ld d,(hl)
        ld (hl),0
        inc hl
        ld a,b
        add a,a
        add a,b
        ld b,a
        ld a,d
        cp 250
        jr nc,.two
        add a,a
        jr nc,.low
        inc b
.low    add a,c
        ret nc
        inc b
        ret
.two    inc b
        inc b
        ret
__c2bay: db 8,136,40,168, 200,72,232,104, 56,184,24,152, 248,120,216,88
__c2r:  ds 2,LX_V
__c2g:  ds 2,LX_V
__c2b:  ds 2,LX_V
__c2n:  ds 2,LX_V
__c2out: ds 2,LX_V
__c2y:  ds 2,LX_V
__c2row: ds 1,LX_V
__c2i:  ds 1,LX_V
_gif_cnt: ds 54,LX_V
endif

; void gif_m0(const char *codes, int n, char *out, const char *left)
;   n pixels, a code each, into bytes of Mode 0, two pixels a byte: left[code] is that code's pen
;   as the left pixel of a byte has it (bits 7, 5, 3 and 1); the right pixel is the same a bit
;   lower. An odd pixel at the end has pen 0 beside it.
ifused _gif_m0
_gif_m0:
        ld hl,2
        add hl,sp
        ld de,__m0c
        ld bc,8
        ldir                            ; codes, n, out, left
        ld de,(__m0c)
        ld bc,(__m0n)
.pair   ld a,b
        or c
        ret z
        ld a,(de)
        inc de
        dec bc
        call .left
        push af
        ld a,b
        or c
        jr z,.odd
        ld a,(de)
        inc de
        dec bc
        call .left
        rrca
        ld h,a
        pop af
        or h
        jr .put
.odd    pop af
.put    ld hl,(__m0o)
        ld (hl),a
        inc hl
        ld (__m0o),hl
        jr .pair
.left   push de
        ld e,a
        ld d,0
        ld hl,(__m0l)
        add hl,de
        ld a,(hl)
        pop de
        ret
__m0c:  ds 2,LX_V
__m0n:  ds 2,LX_V
__m0o:  ds 2,LX_V
__m0l:  ds 2,LX_V
endif

; void gif_mono(unsigned short *sums, int n, char *out, int y, int inv)
;   n cells of line y into bytes of Mode 2 (plan item 171): two pixels a cell, four cells a byte
;   (the last filled up with pen 0), and their sums cleared. Each of a cell's two pixels has its
;   own threshold of the square of 4 x 4 pixels: under it ink, a bit set (pen 1), so 17 shades
;   show. inv: 255 turns the pens round (the desktop's pen 0 is the darker of its two).
ifused _gif_mono
_gif_mono:
        ld hl,2
        add hl,sp
        ld de,__gma
        ld bc,10
        ldir                            ; sums, n, out, y, inv
        ld a,(__gma+6)
        and 3
        add a,a
        add a,a
        ld hl,__gmbay
        add a,l
        ld l,a
        jr nc,.nc
        inc h
.nc     ld (__gmb),hl                   ; this line's four thresholds
        ld de,(__gma+4)                 ; DE = the bytes
        ld hl,(__gma)                   ; HL = the sums
        ld a,(__gma+2)
        or a
        ret z
        ld b,a                          ; B = the cells
.byte   ld c,0                          ; C = the byte: four cells, the thresholds 0, 1 and 2, 3 in turn
        ld a,4
.cell   ld (__gmk),a
        ld (hl),0
        inc hl
        ld a,(hl)
        ld (hl),0
        inc hl
        cp 250
        jr c,.dim
        ld a,255
.dim    push hl
        push de
        ld e,a                          ; E = the light
        ld hl,(__gmb)
        ld a,(__gmk)
        rra                             ; (the cells 4 and 2 from here: the first two thresholds)
        jr nc,.t
        inc hl
        inc hl
.t      ld a,e
        add a,(hl)                      ; (carry: light enough for paper)
        ccf
        rl c
        inc hl
        ld a,e
        add a,(hl)
        ccf
        rl c
        pop de
        pop hl
        dec b
        jr z,.last
        ld a,(__gmk)
        dec a
        jr nz,.cell
        ld a,(__gma+8)
        xor c
        ld (de),a
        inc de
        jr .byte
.last   ld a,(__gmk)                    ; the last byte: its cells to the left, pen 0 after them
        dec a
        ld b,a
        ld a,(__gma+8)
        xor c
        inc b
        dec b
        jr z,.put
.left   add a,a
        add a,a
        djnz .left
.put    ld (de),a
        ret
__gmbay: db 8,136,40,168, 200,72,232,104, 56,184,24,152, 248,120,216,88
__gma:  ds 10,LX_V
__gmb:  ds 2,LX_V
__gmk:  ds 1,LX_V
endif
