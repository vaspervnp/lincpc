;=============================================================================
; inflate.asm - the inner loop of inflate (RFC 1951) for unzip.h (plan item 203)
;
; In C++ a byte took 1.8 ms; here some 0.12. What stays in C++ is all that is done
; once a block or a kilobyte: the file, the tables, the codes' lengths, the blocks.
; The code is one piece that tools/mkblob.py makes relocatable; unzip.h adds the
; address where it stands. It writes into itself (the immediates at i_...).
;
; The bits: DE holds the next ones, the first in E's bit 0; C says how many of D's
; are left (1-8), so E always has eight. The other set: HL' where the next byte
; goes in the window, DE' the next byte of the input.
;
; A table of codes is two pages: at the next eight bits, the length of the code that
; they begin with (bit 7: the symbol is 256 or more; 0: the code is longer than
; eight bits), and in the page after it the symbol's low byte. Longer codes: words, k8 the
; first code of nine bits halved, i8 so many symbols have shorter codes, how many codes there are of
; 9 to 15 bits, then the symbols in the order of their codes.
;=============================================================================
        org BLORG
        jp e_run                        ; +0 run(): 0 input is needed, 1 the pages are full, 2 the block has
                                        ;   ended, 3 a copy from further back than the window (v_len, v_dist),
                                        ;   4 the data is damaged
        jp e_bits                       ; +3 bits(n): the next n bits (0-16)
        jp e_sym                        ; +6 sym(): the next symbol of the first table (a short code), -1
        jp e_begin                      ; +9 begin(): the first two bytes of the input
        jp e_put                        ; +12 put(from, n): bytes into the window
v_in:   dw 0                            ; +15 the next byte of the input
v_lim:  dw 0                            ; +17 from here on it is too short to go on
v_out:  dw 0                            ; +19 where the next byte goes
v_wb:   db 0                            ; +21 the window's first page
v_we:   db 0                            ; +22 the page after its last
v_pg:   db 0                            ; +23 so many pages until run returns
v_tot:  db 0                            ; +24 pages that came so far, 128 at most
v_lt:   db 0                            ; +25 the page of the first table (literals and lengths)
v_dt:   db 0                            ; +26 of the second (distances)
v_lx:   dw 0                            ; +27 their longer codes
v_dx:   dw 0                            ; +29
v_far:  dw 0                            ; +31 how far back the window has everything
v_len:  dw 0                            ; +33 a copy: its length less 3
v_dist: dw 0                            ; +35 from so far back
v_de:   dw 0
v_c:    db 0
v_sp:   dw 0
v_ix:   dw 0

; ---- in and out -------------------------------------------------------------
; load: the state into the registers. leave: back, and to C++ with HL = A
load:   ld hl,(v_out)
        ld de,(v_in)
        exx
        ld de,(v_de)
        ld a,(v_c)
        ld c,a
        ret

leave:  ld (v_de),de
        ld l,a
        ld a,c
        ld (v_c),a
        ld h,0
        exx
        ld (v_out),hl
        ld (v_in),de
        exx
        ret

; refill - D is empty: the next byte of the input. Keeps A, B, HL
refill: ex af,af'
        exx
        ld a,(de)
        inc de
        exx
        ld d,a
        ld c,8
        ex af,af'
        ret

; take - B bits (at least 1) are done with. Keeps A, HL
take:   srl d
        rr e
        dec c
        call z,refill
        djnz take
        ret

e_begin:
        call load
        call refill
        ld e,d
        call refill
        xor a
        jp leave

e_bits: ld hl,4                         ; (the address and where to go back come first)
        add hl,sp
        ld b,(hl)
        push bc
        call load
        pop hl                          ; H = n
        ld a,h
        or a
        jp z,leave                      ; (none: 0)
        push af
        ld b,a
        ld hl,0
.next   srl d
        rr e
        rr h
        rr l
        dec c
        call z,refill
        djnz .next
        pop af
        cp 16
        jr z,.done
        ld b,a                          ; the bits came in from the top: down by 16 - n
        ld a,16
        sub b
        ld b,a
.down   srl h
        rr l
        djnz .down
.done   push hl
        xor a
        call leave
        pop hl
        ret

e_sym:  call load
        ld l,e
        ld a,(v_lt)
        ld h,a
        ld a,(hl)
        and 15
        jr z,.bad
        ld b,a
        inc h
        ld a,(hl)
        call take
        jp leave
.bad    call leave
        ld hl,-1
        ret

; ---- the loop ---------------------------------------------------------------
e_run:  ld (v_sp),sp
        ld (v_ix),ix
        ld hl,(v_lim)
        ld a,l
        ld (i_lo+1),a
        ld a,h
        ld (i_hi+1),a
        ld a,(v_lt)
        ld (i_lt+1),a
        ld a,(v_dt)
        ld (i_dt+1),a
        ld a,(v_we)
        sub 2
        ld (i_we1+1),a
        ld (i_we2+1),a
        ld a,(v_wb)
        ld (i_wb+1),a
        ld b,a
        ld a,(v_we)
        sub b
        ld (i_ws+1),a
        call load

loop:   exx                             ; is there input for one more?
        ld a,e
i_lo:   sub 0
        ld a,d
i_hi:   sbc a,0
        exx
        jp nc,x_top
        ld l,e
i_lt:   ld h,0
        ld b,(hl)
        inc h
        ld a,(hl)
        inc b
        dec b
        jp m,big
        jr z,long
lit:    srl d
        rr e
        dec c
        call z,refill
        djnz lit
put1:   exx
        ld (hl),a
        inc l
        exx
        jr nz,loop
        exx
        ld a,h
        call page
        ld h,a
        exx
        jr loop

x_top:  ld a,(v_pg)                     ; no input, or run has done its pages
        or a
        ld a,1
        jr z,x_out
        xor a
x_out:  ld ix,(v_ix)
        jp leave
x_bad:  ld sp,(v_sp)
        ld a,4
        jr x_out

; page - page A of the window is full: A = the next one. Keeps the others
page:   push hl
        push af
        ld hl,v_pg
        ld a,(hl)
        or a
        jr z,.was
        dec (hl)
        jr nz,.on
        xor a
.was    ld (i_lo+1),a                   ; the loop ends: any input is past the limit
        ld (i_hi+1),a
.on     ld hl,v_tot
        bit 7,(hl)
        jr nz,.all
        inc (hl)
.all    pop af
        ld hl,v_we
        inc a
        cp (hl)
        jr nz,.same
        dec hl
        ld a,(hl)
.same   pop hl
        ret

; a code of more than eight bits
long:   ld hl,(v_lx)
        call slow                       ; HL = the symbol
        ld a,l
        bit 0,h
        jr z,put1
        jr big2

big:    res 7,b                         ; the end of the block, or a length
        call take
big2:   or a
        jp z,x_end
        dec a
        cp 29
        jp nc,x_bad
        ld l,a
        ld h,0
        add hl,hl
        add hl,hl
        push de
        ld de,t_len
        add hl,de
        pop de
        ld a,(hl)                       ; the length less 3
        inc hl
        ld b,(hl)                       ; its extra bits, and their mask
        inc hl
        inc b
        dec b
        jr z,.nox
        ld h,(hl)
        ld l,a
        ld a,e
        and h
        add a,l
        call take
.nox    ld (v_len),a

        ld l,e                          ; the distance
i_dt:   ld h,0
        ld b,(hl)
        inc b
        dec b
        jr z,.dlong
        inc h
        ld a,(hl)
        call take
        jr .dsym
.dlong  ld hl,(v_dx)
        call slow
        ld a,l
.dsym   cp 30
        jp nc,x_bad
        ld l,a
        ld h,0
        add hl,hl
        add hl,hl
        push de
        ld de,t_dist
        add hl,de
        pop de
        push hl
        inc hl
        inc hl
        ld a,(hl)                       ; its extra bits
        inc hl
        ld h,(hl)                       ; the mask of those past the eighth, or of all
        ld l,0
        or a
        jr z,.dnox
        ld b,a
        sub 8
        jr z,.d8
        jr c,.dlow
        ld b,8                          ; more than eight: the first eight, then the others
        ld l,e
        push af
        call take
        pop af
        ld b,a
        ld a,e
        and h
        ld h,a
        call take
        jr .dadd
.d8     ld l,e
        ld h,0
        call take
        jr .dadd
.dlow   ld a,e
        and h
        ld l,a
        ld h,0
        call take
        jr .dadd
.dnox   ld h,0
.dadd   ex (sp),hl                      ; HL = the base's address, the bits on the stack
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a
        ex (sp),hl
        ex de,hl
        ex (sp),hl                      ; (the base in HL, the bits in DE, the bit buffer on the stack)
        add hl,de
        pop de
        ld (v_dist),hl
        push hl
        exx
        pop bc                          ; BC' = the distance
        push de                         ; (the input)
        ld a,(v_tot)                    ; so much has not come yet?
        cp 128
        jr nc,c_all
        ld d,a
        ld e,l
        ex de,hl
        or a
        sbc hl,bc
        ex de,hl
        jp c,x_bad2
c_all    push hl
        ld hl,(v_far)
        or a
        sbc hl,bc
        pop hl
        jp c,x_far
        ld d,h                          ; DE = where to, HL = from where
        ld e,l
        or a
        sbc hl,bc
        ld a,h
i_wb:   cp 0
        jr nc,c_in
i_ws:   add a,0
        ld h,a
c_in     ld a,(v_len)
        add a,3
        ld c,a
        ld b,0
        jr nc,c_n
        inc b
c_n      ld a,h
i_we1:  cp 0
        jr nc,c_edge
        ld a,d
i_we2:  cp 0
        jr nc,c_edge
        ldir                            ; (neither comes to the window's end)
c_cross  cp d
        jr z,c_done
        call page
        jr c_cross
c_done   ex de,hl
        pop de
        exx
        jp loop
c_edge   call edge
        jr c_done

x_far:  pop de
        exx
        ld a,3
        jp x_out
x_bad2: pop de
        exx
        jp x_bad
x_end:  ld a,2
        jp x_out

; edge - BC bytes from HL to DE, where one of them comes to the end of the window
edge:   ld a,(hl)
        ld (de),a
        inc e
        jr nz,.e
        ld a,d
        call page
        ld d,a
.e      inc l
        jr nz,.l
        inc h
        ld a,(v_we)
        cp h
        jr nz,.l
        ld a,(v_wb)
        ld h,a
.l      dec bc
        ld a,b
        or c
        jr nz,edge
        ret

; slow - a code longer than eight bits, HL = the words of its table: HL = the symbol
slow:   push hl
        ld a,e                          ; the eight bits, the first one highest
        ld b,8
.rev    rrca
        rl l
        djnz .rev
        ld a,l
        ld b,8
        call take
        pop hl
        push ix
        push de
        sub (hl)                        ; BC... IX = so many codes further than the first one, halved
        ld e,a
        inc hl
        ld a,0
        sbc a,(hl)
        ld d,a
        inc hl
        push de
        pop ix
        ld e,(hl)                       ; so many symbols before it
        inc hl
        ld d,(hl)
        inc hl
        ld (.idx+1),de
        pop de
        push hl
        ld a,7                          ; 9 to 15 bits
.bit    ld (.n+1),a
        srl d
        rr e
        push af
        dec c
        call z,refill
        pop af
        push de
        push ix
        pop de
        rl e                            ; twice, and the bit
        rl d
        pop ix                          ; (the bit buffer, for a moment)
        ld a,e                          ; less than there are codes of this length?
        sub (hl)
        ld e,a
        inc hl
        ld a,d
        sbc a,(hl)
        ld d,a
        jr c,.found
        push hl
        dec hl
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a
        push de
.idx    ld de,0
        add hl,de
        ld (.idx+1),hl
        pop de
        pop hl
        inc hl
        push ix
        push de
        pop ix
        pop de
.n      ld a,0
        dec a
        jr nz,.bit
        jp x_bad                        ; (no such code)
.found  dec hl                          ; DE = the place less the count: with the count again
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a
        add hl,de
        ld de,(.idx+1)
        add hl,de
        add hl,hl
        pop de                          ; the counts' address: the symbols are after the seven
        add hl,de
        ld de,14
        add hl,de
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a
        push ix
        pop de
        pop ix
        ret

; put(from, n): bytes that were read from further back, into the window
e_put:  ld hl,4                         ; (the address and where to go back come first)
        add hl,sp
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld c,(hl)
        inc hl
        ld b,(hl)
        ld hl,(v_out)
.next   ld a,(de)
        inc de
        ld (hl),a
        inc l
        jr nz,.same
        ld a,h
        call page
        ld h,a
.same   dec bc
        ld a,b
        or c
        jr nz,.next
        ld (v_out),hl
        ret

; the lengths less 3, their extra bits, the mask of these
t_len:  db 0,0,0,0, 1,0,0,0, 2,0,0,0, 3,0,0,0, 4,0,0,0, 5,0,0,0, 6,0,0,0, 7,0,0,0
        db 8,1,1,0, 10,1,1,0, 12,1,1,0, 14,1,1,0, 16,2,3,0, 20,2,3,0, 24,2,3,0, 28,2,3,0
        db 32,3,7,0, 40,3,7,0, 48,3,7,0, 56,3,7,0, 64,4,15,0, 80,4,15,0, 96,4,15,0, 112,4,15,0
        db 128,5,31,0, 160,5,31,0, 192,5,31,0, 224,5,31,0, 255,0,0,0
; the distances, their extra bits, the mask (of those past the eighth, when there are more)
t_dist: dw 1,0, 2,0, 3,0, 4,0, 5,1+256*1, 7,1+256*1, 9,2+256*3, 13,2+256*3
        dw 17,3+256*7, 25,3+256*7, 33,4+256*15, 49,4+256*15, 65,5+256*31, 97,5+256*31
        dw 129,6+256*63, 193,6+256*63, 257,7+256*127, 385,7+256*127, 513,8, 769,8
        dw 1025,9+256*1, 1537,9+256*1, 2049,10+256*3, 3073,10+256*3, 4097,11+256*7, 6145,11+256*7
        dw 8193,12+256*15, 12289,12+256*15, 16385,13+256*31, 24577,13+256*31
