;=============================================================================
; paint.asm - Paint's routines that draw in the picture itself (plan item 199)
;
; The picture is in a bank of the desktop's (sdk/include/deskdraw.h), seen only
; through the window at #4000, where Paint's code is too: so these run from its
; private memory (HIGH), as the desktop's pic.asm does. That they are assembly
; is the bank's doing first of all: no C function can run while it is mapped.
; paint.cpp adds the address where they stand to the high bytes that
; tools/mkblob.py lists, and fills in the addresses the desktop gave it. The
; window is switched with the kernel's bank_set, which keeps cur_bank: being
; preempted half way is safe. Every routine puts the caller's bank back.
;
; Called through desk_call(address, up to five words). `st` is a store: four
; bytes, its bank's byte, its address in the window, the bytes of a line. x is
; in the mode's pixels, y in lines; nothing is checked here. `pat` is a tile of
; 32 bytes: eight lines of four bytes, the bytes at column c and line y of the
; picture being those at c AND 3, y AND 7 (four bytes are 8, 16 or 32 pixels).
;
; With PIXONLY it is what pix.h's programs draw with, a quarter of the bytes: b_rect alone, with
; BITS=1 b_bits too (Solitaire, Mines), with MAN=1 b_man (Chess), with MAP=1 b_rows and b_move (Maps).
;=============================================================================
        org BLORG
        jp b_rect                       ; +0 rect(st, y0 + 256 * y1, x0, x1, pat): the pixels x0 to x1
                                        ;   of the lines y0 to y1 from the tile; pat 0: each its
                                        ;   opposite (XOR), and then nothing is kept for Undo
    ifndef PIXONLY
        jp b_line                       ; +3 line(st, x0, y0, x1, y1): a line a pixel thick, from the
                                        ;   first bytes of the tile b_lpat (a pen's), 0: XOR
        jp b_get                        ; +6 get(st, y, to): a line of the picture to memory
        jp b_put                        ; +9 put(st, y, from): and back
        jp b_find                       ; +12 find(st, y, x, end, pen + 256 * is): the first pixel from x
                                        ;   to end that is (is 1) or is not (0) of the pen (its byte),
                                        ;   end + 1: none
        jp b_left                       ; +15 left(st, y, x, pen): where the run of the pen that has x begins
        jp b_merge                      ; +18 merge(st, y, was, pat): the pixels that are not what the
                                        ;   line `was` says they were, from the tile
        jp b_un                         ; +21 unpack(line, x, n, to, back): n pixels of a line in memory to a
                                        ;   byte each (as the first pixel of a byte); back: right to left
        jp b_pk                         ; +24 pack(from, x, n, line): and back into a line in memory
    else
    ifdef BITS
        jp b_dots                       ; +3 dots(st, y + 256 * rows, x, bits, pat): a bitmap, a byte of eight
    else                                ;   pixels a row, each b_sx across and b_sy down: its ones, from
        ds 3                            ;   the tile (none of it may lie outside the picture)
    endif
b_step: db 1                            ; +6 so many bytes from row to row
b_sx:   db 1                            ; +7
b_sy:   db 1                            ; +8
    ifdef MAN
        jp b_man                        ; +9 man(st, y + 256 * rows, column, bits, ink): a bitmap, two bytes of
    else                                ;   sixteen pixels a row (the low one first), its ones in the byte
        ds 3                            ;   `ink`; from the third pixel of byte `column` on; four of its pixels
    endif                               ;   are a byte of the picture, by the table b_nib
    ifdef MAP
        jp b_rows                       ; +12 rows(st, y + 256 * n, column, from, w): n rows of w bytes from
                                        ;   memory into the picture, from line y and byte `column` on
        jp b_move                       ; +15 move(st, from, to, w + 256 * n): n rows of w bytes to another place
                                        ;   of the picture: from the first byte to the first, or, when they go
        ds 9                            ;   to higher addresses, from the last byte of the last row to the last
    else
        ds 15
    endif
    endif
b_bset: dw 0                            ; +27 the address of bank_set
b_curb: dw 0                            ; +29 that of cur_bank
b_sh:   db 2                            ; +31 a pixel's byte is x >> this (1, 2, 3 in Mode 0, 1, 2)
b_and:  db 3                            ; +32 which pixel of it: x AND this
b_lm:   ds 8                            ; +33 the mask from pixel k of a byte to its end
b_rm:   ds 8                            ; +41 from its start to pixel k
b_pm:   ds 8                            ; +49 of pixel k alone
b_lpat: dw 0                            ; +57 line's tile
b_key:  db #FF                          ; +59 pack leaves out the pixels that are this (#FF: none)
    ifndef PIXONLY
        jp b_keep                       ; +60 keep(st, y0 + 256 * y1): those lines, for Undo
        jp b_swap                       ; +63 swap(st, y, with): line y of two stores exchanged
; Undo: before a line of the store b_own changes for the first time (its bit in the 25 bytes at
; b_bits is 0) it is copied to the store b_undo, whose lines are as long.
b_own:  dw 0                            ; +66 the store it is for (0: none)
b_undo: dw 0                            ; +68
b_bits: dw 0                            ; +70
    endif
    ifdef MAN
b_nib:  ds 16                           ; +60
    endif

b_old:  db 0
b_at:   dw 0
b_strd: db 0
b_how:  db 0                            ; 0: XOR
b_prow: dw 0                            ; the tile's row for this line
b_n:    db 0                            ; rect: the bytes after the first one
b_flat: db 0                            ;   1: every line of the tile is the same
b_dbl:  ds 8                            ;   the tile's row twice (a line may begin at any of its four bytes)
b_mk:   db 0
b_bk:   db 0                            ; the store's bank
b_st:   dw 0                            ; line: a line down or up
b_dx:   dw 0
b_dy:   dw 0

; b_bank - A = a bank byte into the window. Keeps HL, DE, BC.
b_bank: push hl
        ld hl,(b_bset)
        ex (sp),hl
        ret

; b_in - after push ix: IX = the arguments, the store's bank in the window
b_in:   ld ix,8
        add ix,sp
        ld hl,(b_curb)
        ld a,(hl)
        ld (b_old),a
        ld l,(ix+0)
        ld h,(ix+1)
        ld b,(hl)
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld a,(hl)
        ld (b_strd),a
        ld (b_at),de
        ld a,b
        ld (b_bk),a
        jr b_bank

; b_out - the caller's bank back, and the end of a routine (HL its answer)
b_out:  ld a,(b_old)
        call b_bank
        pop ix
        ret

; b_row - A = a line -> HL = its address
b_row:  ld h,a
        ld a,(b_strd)
        ld e,a
        ld d,0
        ld l,d
        ld b,8
.m      add hl,hl
        jr nc,.n
        add hl,de
.n      djnz .m
        ld de,(b_at)
        add hl,de
        ret

; b_col - DE = x -> C = its byte in the line, B = 0, A = its pixel in that
b_col:  ld a,(b_and)
        and e
        ld c,a
        ld a,(b_sh)
        ld b,a
.s      srl d
        rr e
        djnz .s
        ld a,c
        ld c,e
        ret

; b_tab - A = the A-th byte of the table HL; b_add - HL = HL + A
b_tab:  call b_add
        ld a,(hl)
        ret
b_add:  add a,l
        ld l,a
        ret nc
        inc h
        ret

; b_tile - HL = a tile -> b_prow, its row for line (ix+2)
b_tile: ld a,(ix+2)
        and 7
        add a,a
        add a,a
        add a,l
        ld l,a
        jr nc,.n
        inc h
.n      ld (b_prow),hl
        ret

; b_src - A = a column -> HL = its byte in b_dbl
b_src:  and 3
        ld hl,b_dbl
        jr b_add

;-----------------------------------------------------------------------------
; A line is its first byte, whole ones, its last byte; the masks and the places in the tile's row
; are written into the code. (The tile was looked up for every byte before, 130 clocks each: a
; rectangle of 5 bytes by 20 lines took 5 ms, now 2.)
b_rect: push ix
        call b_in
        ld e,(ix+6)
        ld d,(ix+7)
        call b_col
        ld hl,b_rm
        call b_tab
        ld (.rmk+1),a
        ld (.xrm+1),a
        ld a,c
        call b_src
        ld (.rsrc+1),hl
        push bc                         ; C = the last byte's column
        ld a,(ix+2)
        call b_row
        push hl
        ld e,(ix+4)
        ld d,(ix+5)
        call b_col
        ld hl,b_lm
        call b_tab
        ld (.lmk+1),a
        ld (.xlm+1),a
        ld a,c
        call b_src
        ld (.lsrc+1),hl
        pop hl
        add hl,bc                       ; HL = the first byte
        pop de
        ld a,e
        sub c
        ld (b_n),a
        jr nz,.tile
        ld a,(.rmk+1)                   ; one byte: both masks
        ld b,a
        ld a,(.lmk+1)
        and b
        ld (.lmk+1),a
        ld (.xlm+1),a
.tile   push hl
        ld l,(ix+8)
        ld h,(ix+9)
        ld a,h
        or a
        jp z,.xor                       ; (a tile is in HIGH: never page 0)
        ld c,0                          ; are its lines alike? (looked at when there are eight or more)
        ld a,(ix+3)
        sub (ix+2)
        cp 7
        jr c,.rows
        push hl
        ld b,32
        ld a,(hl)
.same   cp (hl)
        inc hl
        jr nz,.not
        djnz .same
        inc c
.not    pop hl
.rows   ld a,c
        ld (b_flat),a
        call b_tile
        pop hl
.line   push hl
    ifndef PIXONLY
        call b_save
    endif
        ld hl,(b_prow)                  ; the tile's row, twice
        ld de,b_dbl
        ldi
        ldi
        ldi
        ldi
        ld hl,b_dbl
        ldi
        ldi
        ldi
        ldi
        pop hl
.go     push hl
.lsrc   ld de,0
        ld a,(de)
        xor (hl)
.lmk    and 0
        xor (hl)
        ld (hl),a
        ld a,(b_n)
        or a
        jr z,.next
        inc hl
        dec a
        jr z,.last
        inc de
        ld c,a
        ld b,0
        ex de,hl
        cp 5
        jr c,.few
        ldi                             ; four from the tile, the rest from four bytes before
        ldi
        ldi
        ldi
        ld hl,-4
        add hl,de
.few    ldir
        ex de,hl
.last
.rsrc   ld de,0
        ld a,(de)
        xor (hl)
.rmk    and 0
        xor (hl)
        ld (hl),a
.next   pop hl
        ld a,(b_strd)
        ld e,a
        ld d,0
        add hl,de
        ld a,(ix+2)
        cp (ix+3)
        jp nc,b_out
        inc (ix+2)
    ifdef PIXONLY
        ld a,(b_flat)
        or a
        jr nz,.go
    endif
        push hl
        ld l,(ix+8)
        ld h,(ix+9)
        call b_tile
        pop hl
        jr .line
.xor    pop hl                          ; each its opposite
.xline  push hl
        ld a,(hl)
.xlm    xor 0
        ld (hl),a
        ld a,(b_n)
        or a
        jr z,.xnext
        ld b,a
        jr .xb
.xall   ld a,(hl)
        cpl
        ld (hl),a
.xb     inc hl
        djnz .xall
        ld a,(hl)
.xrm    xor 0
        ld (hl),a
.xnext  pop hl
        ld a,(b_strd)
        ld e,a
        ld d,0
        add hl,de
        ld a,(ix+2)
        cp (ix+3)
        jp nc,b_out
        inc (ix+2)
        jr .xline

    ifdef BITS
;-----------------------------------------------------------------------------
; dots - a pixel at a time into a mask, D; E is the pixel of the byte that comes next, and falls out of it into
; the carry when the byte is full. Then the byte's pixels of the mask come from the tile.
b_dots: push ix
        call b_in
        ld a,(b_pm)
        ld (.fst+1),a
        ld a,(ix+2)
        call b_row
        push hl
        ld e,(ix+4)
        ld d,(ix+5)
        call b_col
        ld hl,b_pm
        call b_tab
        ld (.one+1),a
        ld a,c
        ld (.col+1),a
        pop hl
        add hl,bc
.row    ld a,(b_sy)
        ld (.more+1),a
.again  push hl
        ld l,(ix+8)
        ld h,(ix+9)
        call b_tile
        ld l,(ix+6)
        ld h,(ix+7)
        ld c,(hl)
        pop hl
        push hl
        ld a,c
        or a
        jr z,.none
.col    ld a,0
        ld (.at+1),a
.one    ld e,0
        ld d,0
        ld b,8
.bit    sla c
        sbc a,a
        ld (.on+1),a
        ld a,(b_sx)
.rep    ex af,af'
        ld a,e
.on     and 0
        or d
        ld d,a
        srl e
        call c,.flush
        ex af,af'
        dec a
        jr nz,.rep
        ld a,c                          ; (no more ones: that is all)
        or a
        jr z,.done
        djnz .bit
.done   call .flush
.none   pop hl
        ld a,(b_strd)
        ld e,a
        ld d,0
        add hl,de
        inc (ix+2)
.more   ld a,0
        dec a
        ld (.more+1),a
        jr nz,.again
        ld a,(b_step)
        add a,(ix+6)
        ld (ix+6),a
        jr nc,.nc
        inc (ix+7)
.nc     dec (ix+3)
        jr nz,.row
        jp b_out
.flush  ld a,d
        or a
        jr z,.empty
        push hl
.at     ld a,0
        and 3
        ld hl,(b_prow)
        add a,l
        ld l,a
        jr nc,.nh
        inc h
.nh     ld a,(hl)
        pop hl
        xor (hl)
        and d
        xor (hl)
        ld (hl),a
        ld d,0
.empty  inc hl
        ld a,(.at+1)
        inc a
        ld (.at+1),a
.fst    ld e,0
        ret
    endif

    ifdef MAP
;-----------------------------------------------------------------------------
b_rows: push ix
        call b_in
        ld a,(ix+2)
        call b_row
        ld e,(ix+4)
        ld d,0
        add hl,de
        ex de,hl
        ld l,(ix+6)
        ld h,(ix+7)
.row    ld c,(ix+8)
        ld b,0
        push de
        ldir
        pop de
        ld a,(b_strd)
        add a,e
        ld e,a
        jr nc,.nc
        inc d
.nc     dec (ix+3)
        jr nz,.row
        jp b_out

b_move: push ix
        call b_in
        ld de,(b_at)
        ld l,(ix+2)
        ld h,(ix+3)
        add hl,de
        push hl
        ld l,(ix+4)
        ld h,(ix+5)
        add hl,de
        ex de,hl
        pop hl
        or a
        sbc hl,de
        add hl,de
        jr c,.up
.down   ld c,(ix+6)
        ld b,0
        push hl
        push de
        ldir
        pop de
        pop hl
        ld a,(b_strd)
        ld c,a
        add hl,bc
        ex de,hl
        add hl,bc
        ex de,hl
        dec (ix+7)
        jr nz,.down
        jp b_out
.up     ld c,(ix+6)
        ld b,0
        push hl
        push de
        lddr
        pop de
        pop hl
        ld a,(b_strd)
        ld c,a
        or a
        sbc hl,bc
        ex de,hl
        or a
        sbc hl,bc
        ex de,hl
        dec (ix+7)
        jr nz,.up
        jp b_out
    endif

    ifdef MAN
;-----------------------------------------------------------------------------
b_man:  push ix
        call b_in
        push iy
        ld iy,b_nib
        ld a,(ix+8)
        ld (.ink+1),a
        ld a,(ix+2)
        call b_row
        ld c,(ix+4)
        ld b,0
        add hl,bc                       ; HL = its first byte
        ld e,(ix+6)
        ld d,(ix+7)                     ; DE = the rows
.row    push hl
        ld a,(de)
        ld c,a
        inc de
        ld a,(de)
        inc de
        push de
        ld d,a                          ; D C and two more bits, from the third pixel on: D, E, C
        ld e,c
        or c
        jr z,.none
        xor a
        srl d
        rr e
        rra
        srl d
        rr e
        rra
        ld c,a
        ld a,d
        call .two
        ld a,e
        call .two
        ld a,c
        rrca
        rrca
        rrca
        rrca
        call .nib
.none   pop de
        pop hl
        ld a,(b_strd)
        add a,l
        ld l,a
        jr nc,.nc
        inc h
.nc     dec (ix+3)
        jr nz,.row
        pop iy
        jp b_out
.two    push af
        rrca
        rrca
        rrca
        rrca
        call .nib
        pop af
.nib    and 15
        jr z,.skip
        ld (.look+2),a
.look   ld b,(iy+0)
        ld a,(hl)
.ink    xor 0
        and b
        xor (hl)
        ld (hl),a
.skip   inc hl
        ret
    endif

    ifndef PIXONLY
;-----------------------------------------------------------------------------
; b_save - line (ix+2) of the store (ix+0), its bank in the window, for Undo, if it is that store
; and the line is not kept yet
b_save: ld hl,(b_own)
        ld a,(ix+0)
        cp l
        ret nz
        ld a,(ix+1)
        cp h
        ret nz
        ld hl,(b_bits)
        ld a,(ix+2)
        ld c,a
        rrca
        rrca
        rrca
        and 31
        add a,l
        ld l,a
        jr nc,.nc
        inc h
.nc     ld a,c
        and 7
        ld b,a
        inc b
        ld a,#80
.bit    rlca
        djnz .bit
        ld c,a
        and (hl)
        ret nz
        ld a,(hl)
        or c
        ld (hl),a
        ld a,(ix+2)
        call b_row
        push hl
        ld de,b_buf
        call b_ln
        pop hl
        ld de,(b_at)                    ; the same line of the other store
        or a
        sbc hl,de
        ex de,hl
        ld hl,(b_undo)
        ld a,(hl)
        inc hl
        ld c,(hl)
        inc hl
        ld b,(hl)
        ex de,hl
        add hl,bc
        ex de,hl
        call b_bank
        ld hl,b_buf
        call b_ln
        ld a,(b_bk)
        jp b_bank

b_keep: push ix
        call b_in
.line   call b_save
        ld a,(ix+2)
        cp (ix+3)
        jp nc,b_out
        inc (ix+2)
        jr .line

; swap(st, y, with)
b_swap: push ix
        call b_in
        ld a,(ix+2)
        call b_row
        push hl
        ld de,b_buf
        call b_ln
        pop hl
        push hl
        ld de,(b_at)
        or a
        sbc hl,de
        ex de,hl
        ld l,(ix+4)
        ld h,(ix+5)
        ld a,(hl)
        inc hl
        ld c,(hl)
        inc hl
        ld b,(hl)
        ex de,hl
        add hl,bc                       ; HL = the line in the other store
        call b_bank
        push hl
        ld de,b_buf2
        call b_ln
        pop de
        ld hl,b_buf
        call b_ln
        ld a,(b_bk)
        call b_bank
        pop de
        ld hl,b_buf2
        call b_ln
        jp b_out

; b_ln - a line (b_strd bytes, 1 to 255) from HL to DE. Sixteen LDI a turn: five microseconds a
; byte, where LDIR takes six
b_ln:   ld a,(b_strd)
        ld c,a
        ld b,0
        neg
        and 15
        add a,a
        ld (.j+1),a
.j      jr .l
.l      repeat 16
        ldi
        rend
        jp pe,.l
        ret

;-----------------------------------------------------------------------------
; Bresenham's: a pixel at every step of the longer way, and one of the shorter when the error says so
b_line: push ix
        call b_in
        ld a,(ix+4)
        call b_row
        push hl
        ld e,(ix+2)
        ld d,(ix+3)
        call b_col
        ld hl,b_pm
        call b_tab
        ld (b_mk),a
        pop hl
        add hl,bc
        push hl                         ; the first pixel's byte
        ld l,(ix+6)
        ld h,(ix+7)
        ld e,(ix+2)
        ld d,(ix+3)
        or a
        sbc hl,de
        ld bc,b_xr
        jr nc,.dx
        ex de,hl
        ld hl,0
        or a
        sbc hl,de
        ld bc,b_xl
.dx     ld (b_dx),hl
        push bc                         ; the step across
        ld l,(ix+8)
        ld h,0
        ld e,(ix+4)
        ld d,h
        or a
        sbc hl,de
        ld a,(b_strd)
        ld c,a
        ld b,0
        jr nc,.dy
        ex de,hl
        ld hl,0
        ld b,h
        ld c,l
        or a
        sbc hl,de
        ld a,(b_strd)                   ; (up: minus a line)
        neg
        ld c,a
        ld b,#FF
.dy     ld (b_dy),hl
        ld (b_st),bc
        ld de,(b_dx)
        or a
        sbc hl,de                       ; the longer way: across, or down
        ld hl,b_ys
        pop bc
        jr c,.across
        jr z,.across
        ld (.minor+1),bc
        ld (.major+1),hl
        ld hl,(b_dy)
        jr .go
.across ld (.major+1),bc
        ld (.minor+1),hl
        ld hl,(b_dx)
        ld de,(b_dy)
.go     push hl                         ; HL = the longer, DE = the shorter
        push hl
        exx
        pop bc                          ; BC' = the longer, HL' = the error, half of it
        ld h,b
        ld l,c
        srl h
        rr l
        exx
        push de
        exx
        pop de                          ; DE' = the shorter
        exx
        pop de                          ; DE = the pixels still to come
        ld hl,(b_lpat)
        ld a,h
        ld (b_how),a
        ld b,(hl)                       ; (XOR: whatever)
        ld a,(b_mk)
        ld c,a
        pop hl
.loop   ld a,(b_how)
        or a
        ld a,(hl)
        jr z,.x
        xor b
        and c
        xor (hl)
        jr .set
.x      xor c
.set    ld (hl),a
        ld a,d
        or e
        jp z,b_out
        dec de
.major  call b_xr
        exx
        or a
        sbc hl,de
        jr nc,.no
        add hl,bc
        exx
.minor  call b_ys
        jr .loop
.no     exx
        jr .loop
b_xr:   rrc c
        ret nc
        inc hl
        ret
b_xl:   rlc c
        ret nc
        dec hl
        ret
b_ys:   push de
        ld de,(b_st)
        add hl,de
        pop de
        ret

;-----------------------------------------------------------------------------
b_get:  push ix
        call b_in
        ld a,(ix+2)
        call b_row
        ld e,(ix+4)
        ld d,(ix+5)
        jr b_copy
b_put:  push ix
        call b_in
        ld a,(ix+2)
        call b_row
        ex de,hl
        ld l,(ix+4)
        ld h,(ix+5)
b_copy: call b_ln
        jp b_out

;-----------------------------------------------------------------------------
; b_at_x - line (ix+2), pixel (ix+4): HL = its byte, C = its mask
b_at_x: ld a,(ix+2)
        call b_row
        push hl
        ld e,(ix+4)
        ld d,(ix+5)
        call b_col
        ld hl,b_pm
        call b_tab
        pop hl
        add hl,bc
        ld c,a
        ret

b_find: push ix
        call b_in
        call b_at_x
        push hl
        ld l,(ix+6)
        ld h,(ix+7)
        ld e,(ix+4)
        ld d,(ix+5)
        or a
        sbc hl,de
        inc hl
        ex de,hl                        ; DE = the pixels left, B = the pen
        pop hl
        ld b,(ix+8)
.loop   ld a,(hl)
        xor b
        and c
        ld a,(ix+9)
        jr z,.same
        or a
        jr z,.found
        ld a,(hl)                       ; looking for the pen: a byte of the opposite pen is none
        cpl
        jr .whole
.same   or a
        jr nz,.found
        ld a,(hl)
.whole  cp b                            ; whole bytes, from the first pixel of one
        jr nz,.next
        ld a,(b_pm)
        cp c
        jr nz,.next
        push bc
        ld c,(hl)
        call b_whole                    ; B = how many there may be
        jr z,.rest                      ; (none whole: what is left of the line is in this one)
        ld a,c
        ld c,b
.w      cp (hl)
        jr nz,.stop
        inc hl
        djnz .w
.stop   call b_less
        pop bc
        ld a,d
        or e
        jr nz,.loop
        jr .none
.rest   pop bc
        jr .none
.next   dec de
        ld a,d
        or e
        jr z,.none
        rrc c
        jr nc,.loop
        inc hl
        jr .loop
.none   ld de,0
.found  ld l,(ix+6)                     ; end + 1 - what was left
        ld h,(ix+7)
        inc hl
        or a
        sbc hl,de
        jp b_out

b_left: push ix
        call b_in
        call b_at_x
        ld e,(ix+4)
        ld d,(ix+5)
        ld b,(ix+6)
.loop   ld a,d
        or e
        jr z,.done
        ld a,(b_pm)                     ; the first pixel of its byte: is the byte before it all the pen's?
        cp c
        jr nz,.one
        dec hl
        ld a,(hl)
        inc hl
        cp b
        jr z,.byte
.one    rlc c
        jr nc,.in
        dec hl
.in     ld a,(hl)
        xor b
        and c
        jr nz,.done
        dec de
        jr .loop
.byte   push bc                         ; whole bytes of it, as many as there are
        ld c,b
        call b_whole
        ld a,c
        ld c,b
.w      dec hl
        cp (hl)
        jr nz,.stop
        djnz .w
        dec hl
.stop   inc hl
        call b_less
        pop bc
        jr .loop
.done   ex de,hl
        jp b_out

; b_whole - DE = pixels -> B = the whole bytes in them, Z: none. Keeps C, DE, HL
b_whole: push de
        ld a,(b_sh)
        ld b,a
.s      srl d
        rr e
        djnz .s
        ld b,e
        pop de
        ld a,b
        or a
        ret

; b_less - DE less the pixels of C - B bytes. Keeps HL
b_less: ld a,c
        sub b
        push hl
        ld l,a
        ld h,0
        ld a,(b_sh)
        ld b,a
.s      add hl,hl
        djnz .s
        ex de,hl
        or a
        sbc hl,de
        ex de,hl
        pop hl
        ret

;-----------------------------------------------------------------------------
b_merge: push ix
        call b_in
        ld l,(ix+6)
        ld h,(ix+7)
        call b_tile
        ld a,(ix+2)
        call b_row
        ld e,(ix+4)
        ld d,(ix+5)
        ld a,(b_strd)
        ld b,a
        ld c,0
.loop   ld a,(de)
        xor (hl)
        jr z,.next
        call b_wide
        ld (b_mk),a
        push hl
        ld hl,(b_prow)
        ld a,c
        and 3
        add a,l
        ld l,a
        jr nc,.n
        inc h
.n      ld a,(de)
        xor (hl)
        ld hl,b_mk
        and (hl)
        ld h,a
        ld a,(de)
        xor h                           ; what it was, and the tile's where the mask is
        pop hl
        ld (hl),a
.next   inc hl
        inc de
        inc c
        djnz .loop
        jp b_out

; b_wide - A = bits that differ -> all the bits of their pixels. Keeps the rest.
b_wide: push bc
        ld c,a
        ld a,(b_sh)
        dec a
        jr z,.m0
        dec a
        ld a,c
        jr nz,.end                      ; Mode 2: a bit a pixel
        rrca                            ; Mode 1: bits k and k + 4
        rrca
        rrca
        rrca
        or c
        jr .end
.m0     ld a,c                          ; Mode 0: every other bit
        and #AA
        jr z,.r
        ld a,#AA
.r      ld b,a
        ld a,c
        and #55
        jr z,.l
        ld a,#55
.l      or b
.end    pop bc
        ret

;-----------------------------------------------------------------------------
; unpack(line, x, n, to, back): a byte a pixel, its bits where a byte's first pixel has them
b_un:   push ix
        ld ix,6
        add ix,sp
        ld a,(ix+8)
        or a
        ld a,#13                        ; inc de
        jr z,.dir
        ld a,#1B                        ; dec de
.dir    ld (.step),a
        ld c,(ix+4)
        ld b,(ix+5)
        push bc
        exx
        pop bc                          ; BC' = how many
        exx
        ld e,(ix+2)
        ld d,(ix+3)
        call b_col
        ld l,(ix+0)
        ld h,(ix+1)
        add hl,bc
        ld b,a                          ; the pixel in the byte
        ld e,(ix+6)
        ld d,(ix+7)
        ld c,(hl)
        or a
        jr z,.px
        ld a,b
.sk     sla c
        dec a
        jr nz,.sk
.px     ld a,(b_pm)
        and c
        ld (de),a
.step   inc de
        sla c
        exx
        dec bc
        ld a,b
        or c
        exx
        jr z,.end
        inc b
        ld a,(b_and)
        cp b
        jr nc,.px
        ld b,0
        inc hl
        ld c,(hl)
        jr .px
.end    pop ix
        ret

; pack(from, x, n, line): those bytes into a line in memory at x, but the ones that are b_key
b_pk:   push ix
        ld ix,6
        add ix,sp
        ld c,(ix+4)
        ld b,(ix+5)
        push bc
        exx
        pop bc
        exx
        ld e,(ix+2)
        ld d,(ix+3)
        call b_col
        ld l,(ix+6)
        ld h,(ix+7)
        add hl,bc
        ld b,a
        push hl
        ld hl,b_pm
        call b_tab
        ld c,a
        pop hl
        ld e,(ix+0)
        ld d,(ix+1)
.px     ld a,(b_key)
        ex de,hl
        cp (hl)
        ld a,(hl)
        ex de,hl
        jr z,.skip
        push bc
        inc b
        jr .in
.shift  rrca                            ; (its bits are apart enough that none comes round)
.in     djnz .shift
        pop bc
        xor (hl)
        and c
        xor (hl)
        ld (hl),a
.skip   inc de
        inc b
        rrc c
        jr nc,.same
        inc hl
        ld b,0
.same   exx
        dec bc
        ld a,b
        or c
        exx
        jr nz,.px
        pop ix
        ret

b_buf:  ds 80                           ; two lines, on their way from bank to bank
b_buf2: ds 80
    endif
