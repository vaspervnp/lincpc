;=============================================================================
; pic.asm - the desktop's copying routines (desktop.md section 5)
;
; The desktop's picture is in whole banks, the screen in base RAM page 1, the
; desk program's code in its own banks: all seen only through the window at
; #4000. So these routines run from desk's private memory (HIGH): desk copies
; them into a page-aligned buffer of its heap, adds the page to the high bytes
; that tools/mkblob.py lists (it assembles this twice, at 0 and at #100), and
; fills in the addresses the kernel gave it (DESK_PICTURE). They switch the
; window with the kernel's bank_set, which also keeps cur_bank, so being
; preempted half way is safe, and put the caller's bank back at the end.
;
; Called from C++ through desk_call(address, arguments ...) of the library, which jumps
; here with its own first argument still on the stack: the arguments of a routine are the
; words after it.
; A screen address is #4000-#7FFF (the screen mapped in the window, the
; picture starting at 0); a picture address #4000-#7EFF of its bank.
;=============================================================================
        org BLORG
        jp p_sfill                      ; +0 sfill(at, byte, w, h): a rectangle of the screen in one byte
                                        ;   (at, on the screen: a column + 256 * a line, p_sat)
        jp p_put                        ; +3 put(bank, at, from, w, h): memory (HIGH) to the picture
        jp p_rfill                      ; +6 rfill(at, byte, w, h, line): a rectangle of the band in one byte
        jp p_move                       ; +9 move(at, from, w, h, back): screen to screen
        jp p_get                        ; +12 get(bank, from, to, n, 0): n bytes of a bank to memory;
                                        ;   get(bank, from, to, n + 256 * s, h): h lines of n, the
                                        ;   bank's p_strd apart, to lines s apart
        jp p_sty                        ; +15 sty(bank, at, runs, n + 256 * w): the styles of a row
p_bset: dw 0                            ; +18 the address of bank_set (desk fills it in)
p_curb: dw 0                            ; +20 that of cur_bank
p_scr:  db 0                            ; +22 the screen's bank byte
p_strd: dw 160                          ; +23 the picture's line, in bytes
p_font: dw 0                            ; +25 the 4x8 font (desk's font4)
        jp p_tmove                      ; +27 tmove(bank, from, to, n): n bytes (a word) down inside a bank
        jp p_nshow                      ; +30 nshow(bank, from, at, n + 256 * step, h): a picture in Mode 0's
                                        ;   own bytes, from its bank straight to the screen
p_m0:   db 0                            ; +33 1: the screen is in Mode 0 (plan item 170; see p_out)
p_m2:   db 0                            ; +34 1: in Mode 2 (plan item 171): a byte is eight pixels of two pens
        jp p_ib                         ; +35 ib(at, data, mask): one byte of an icon into the band
        jp p_pens                       ; +38 pens(tab, fg, bg): the 16 bytes of a glyph's 4 pixels in them
        jp p_btext                      ; +41 btext(at, s, n + 256 * rows, line + 256 * r0, tab): ASCII
                                        ;   glyphs of the 4x8 font -> how many characters it drew
        jp p_col                        ; +44 col(at, h, keep + 256 * set, line): a byte of h lines
        jp p_icon                       ; +47 icon(at, data, mask, line): an icon's 7 rows of 2 bytes
        jp p_bshow                      ; +50 bshow(at, from, w, h, line): the band (HIGH) straight to the screen
        jp p_grows                      ; +53 grows(params): rows of a grid, plain or styled (see p_grows)
        jp p_setm                       ; +56 setm(m0, m2, font): the screen's mode, for all that is drawn
        jp p_rtext                      ; +59 rtext(bank, at, sat, s, room): a row's text into the bank
                                        ;   (a styled grid's from UTF-8) -> the cells, + 256: an icon
        jp p_skip                       ; +62 skip(utf8, n): n characters on -> bytes + 256 * characters
        jp p_sxor                       ; +65 sxor(at, mask + 256 * off, n, h): n bytes of the screen and h
                                        ;   lines, each XOR mask, from `off` bytes after the column at
        jp p_rect                       ; +68 rect(x, y, w, h, byte): a rectangle of the desktop in one
                                        ;   byte, what the band holds of it
        jp p_box                        ; +71 box(x, y, w, h, byte): that, with a line of ink around it
                                        ;   (byte + #100: the line alone)
p_bnd:  dw 0                            ; +74 desk's band: the words bx, by, bw, bh
p_band: dw 0                            ; +76 and its bytes
p_old:  db 0
p_w:    dw 0
p_src:  dw 0
p_dst:  dw 0

; p_bank - A = a bank byte into the window (through bank_set). Keeps HL, DE, BC.
p_bank: push hl
        ld hl,(p_bset)
        ex (sp),hl
        ret

; p_args - IX = the arguments (after push ix and the call); the caller's bank kept
p_args: ld hl,(p_curb)
        ld a,(hl)
        ld (p_old),a
        ld a,(ix+6)
        ld (p_w),a
        xor a
        ld (p_w+1),a
        ret

; p_next - HL = a screen address -> the one a line below
p_next: ld de,#0800
        add hl,de
        ld a,h
        cp #80
        ret c
        ld de,#C050
        add hl,de
        ret

; p_prev - HL = a screen address -> the one a line above
p_prev: ld de,#F800
        add hl,de
        ld a,h
        cp #40
        ret nc
        ld de,#3FB0
        add hl,de
        ret

p_done: ld a,(p_old)
        call p_bank
        pop ix
        ret

; Mode 0 (plan item 170). The desktop is drawn as ever: a band is bytes of four pixels in four
; pens, as Mode 1 has them, and so are the windows' pictures. Only the screen differs: each of
; those pixels is a pixel of Mode 0, twice as wide, so a byte of a band is two bytes of the
; screen and the screen holds 40 columns of the desktop, not 80. A Mode 0 byte has two pixels,
; bits 0 and 1 of the left one's pen in its bits 7 and 3, of the right one's in bits 6 and 2:
; where a Mode 1 byte has its first two pixels. Its last two are two bits to the right. So a
; byte b of a band is b AND #CC, then (b << 2) AND #CC, and a byte of one pen is itself AND #CC.
; desk says where on the screen as a column and a line (p_sat), and how many columns (p_wide).

; p_sat - HL = a column of the desktop + 256 * a line of the screen -> HL = that byte of the
; screen, in the window: #4000 + 80 * (line / 8) + #800 * (line mod 8) + the column (twice the
; column in Mode 0). desk's scr_at, which every part of it had a copy of.
p_sat:  ld a,(p_m0)
        or a
        ld a,l
        jr z,.x
        add a,a
.x      ld e,a
        ld a,h
        and 7
        add a,a
        add a,a
        add a,a
        add a,#40
        ld d,a                          ; DE = #4000 + #800 * (line mod 8) + the byte across
        ld a,h
        rrca
        rrca
        rrca
        and 31
        ld l,a
        ld h,0
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,hl
        ld b,h
        ld c,l
        add hl,hl
        add hl,hl
        add hl,bc                       ; 80 * (line / 8)
        add hl,de
        ret

; nshow(bank, from, at, n + 256 * step, h): h lines of n bytes kept in a bank, `step` bytes apart
; there, to the screen at `at` (a column + 256 * a line) as they are: a picture in the sixteen
; pens of Mode 0, two pixels a byte, which no band can hold (plan item 175). The bank and the
; screen are both seen through the window, one at a time: a line goes by way of the stack.
p_nshow: push ix
        ld ix,6
        add ix,sp
        ld hl,(p_curb)
        ld a,(hl)
        ld (p_old),a
        ld l,(ix+4)
        ld h,(ix+5)
        call p_sat
        ld (p_dst),hl
        ld l,(ix+2)
        ld h,(ix+3)
        ld (p_src),hl
        ld hl,-80                       ; (a line of the screen is 80 bytes)
        add hl,sp
        ld sp,hl
        ld (p_w),hl                     ; the line, here
        ld b,(ix+8)
.line   push bc
        ld a,(ix+0)
        call p_bank
        ld hl,(p_src)
        ld de,(p_w)
        ld c,(ix+6)
        ld b,0
        call p_copy
        ld hl,(p_src)
        ld c,(ix+7)
        ld b,0
        add hl,bc
        ld (p_src),hl
        ld a,(p_scr)
        call p_bank
        ld hl,(p_w)
        ld de,(p_dst)
        ld c,(ix+6)
        ld b,0
        call p_copy
        ld hl,(p_dst)
        call p_next
        ld (p_dst),hl
        pop bc
        djnz .line
        ld hl,80
        add hl,sp
        ld sp,hl
        jp p_done

; p_wide - A = the width (ix+4) in bytes of the screen; Z: Mode 1
p_wide: ld a,(p_m0)
        or a
        ld a,(ix+4)
        ret z
        add a,a
        ret

; p_out - C bytes of a band (B = 0) from HL to the screen at DE (in Mode 0 an even address: a
; column's first byte, so the step to its second never carries). Mode 0, two bytes of the band a
; turn: 62.5 T-states a byte for the 82 of the first loop (plan item 179), where the band's byte
; was kept and masked twice: b AND #CC, and what that leaves of b, its other two pixels, twice
; to the left.
p_out:  ld a,(p_m0)
        or a
        jp z,p_copy
        ld b,c
        ld c,#CC
        inc b                           ; (an odd one: the turn's second half first)
        srl b
        jr c,.two
        jr .one
.two    ld a,(hl)
        and c
        ld (de),a
        inc e
        xor (hl)
        add a,a
        add a,a
        inc hl
        ld (de),a
        inc de
.one    ld a,(hl)
        and c
        ld (de),a
        inc e
        xor (hl)
        add a,a
        add a,a
        inc hl
        ld (de),a
        inc de
        djnz .two
        ret

; p_copy - C bytes (1-255, B = 0) from HL to DE, as LDIR does: of 24 and more in sixteens of LDI,
; 16.6 T-states a byte for LDIR's 21 (a band's line to the picture and to the screen, a window's
; picture into a band, a rectangle filled: a fifth of the time of each; plan item 168)
p_copy: ld a,c
        cp 24
        jr nc,.long
        ldir
        ret
.long   neg                             ; the bytes that are not a whole sixteen first: into the
        and 15                          ; sixteen LDIs that many from their end
        add a,a
        ld (.j+1),a
.j      jr .l
.l      repeat 16
        ldi
        rend
        jp pe,.l
        ret

; p_ent - for many lines of (p_w) bytes: IY = where in p_copy's LDIs one begins; `call p_go` with BC = (p_w)
; then copies it (plan item 243: a line of a band took as long again to come to as to copy)
p_ent:  ld a,(p_w)
        neg
        and 15
        add a,a
        ld c,a
        ld b,0
        ld iy,p_copy.l
        add iy,bc
        ret
p_go:   jp (iy)

; ---- Mode 2 (plan item 171) ----------------------------------------------------------------------
; A byte of the band is a column of the desktop in every mode. In Mode 2 it is eight pixels of two
; pens where Mode 1 has four of four: the text is drawn from a font of eight pixels a cell
; (tools/mkfont8.py: the rows are the glyphs, where font4's are masks), and what desk still says in
; Mode 1's bytes, a fill's pen, a frame's column, an icon, is made Mode 2's here, each pixel two:
; pens 1 and 2 are ink (what is orange in Mode 1, a title, a chosen line, is black with its text
; white), pen 3 a grey of every other pixel, pen 0 paper; of an icon pens 1 and 3 are ink.
; setm(m0, m2, font): the mode of the screen from now on
p_setm: push ix
        ld ix,6
        add ix,sp
        ld a,(ix+0)
        ld (p_m0),a
        ld l,(ix+4)
        ld h,(ix+5)
        ld (p_font),hl
        ld hl,p_stab
        ld bc,#70F0                     ; a plain cell's rows take the mask's half of pen 1 (p_lb);
        ld a,(ix+2)                     ; p_ink knows pen 1 on pen 0 by #F0
        ld (p_m2),a
        or a
        jr z,.set
        ld hl,p_stab2
        ld bc,#7FFF                     ; Mode 2: the glyph's seven pixels; #FF
.set    ld (p_stp),hl
        ld a,c
        ld (p_plx),a
        ld hl,p_lb+2
        ld de,6
        ld a,7
.row    ld (hl),b
        add hl,de
        dec a
        jr nz,.row
        ld hl,#0101                     ; (no pens are those of the long rows: p_ink writes them anew)
        ld (p_have),hl
        pop ix
        ret

; p_dbl - A = four pixels (bits 3-0) -> each of them two (Mode 2's eight). Keeps all but A.
p_dbl:  push hl
        and 15
        ld hl,p_dtab
        add a,l
        ld l,a
        jr nc,.nc
        inc h
.nc     ld a,(hl)
        pop hl
        ret
p_dtab: db #00,#03,#0C,#0F,#30,#33,#3C,#3F,#C0,#C3,#CC,#CF,#F0,#F3,#FC,#FF

; a fill's byte in Mode 2: p_fset (A = the first line's number) keeps the byte of Mode 1's pens
; (ix+2); p_fnext, before each line, puts that line's byte of Mode 2 there: ink for pens 1 and 2,
; for pen 3 every other pixel, the other ones in the next line (a grey). In the other modes
; nothing. Keeps HL.
p_fm1:  db 0
p_fpar: db 0
p_fset: ld (p_fpar),a
        ld a,(ix+2)
        ld (p_fm1),a
        ret
p_fnext: ld a,(p_m2)
        or a
        ret z
        ld a,(p_fm1)
        ld e,a
        rrca
        rrca
        rrca
        rrca
        ld d,a
        xor e                           ; (bits 3-0: pen 1 or pen 2)
        call p_dbl
        ld c,a
        ld a,d
        and e                           ; (pen 3)
        call p_dbl
        ld b,a
        ld a,(p_fpar)
        ld d,a
        inc a
        ld (p_fpar),a
        rr d
        ld a,#AA
        jr nc,.even
        ld a,#55
.even   and b
        or c
        ld (ix+2),a
        ret

; p_ibyte - a byte of an icon: (HL) = ((HL) & ~mask (A)) | data (DE); in Mode 2 each pixel two,
; ink where the icon has pen 1 or 3. Keeps BC, DE, HL.
p_ibyte: push bc
        ld c,a
        ld a,(p_m2)
        or a
        jr nz,.m2
        ld a,c
        cpl
        and (hl)
        ex de,hl
        or (hl)
        ex de,hl
        jr .put
.m2     ld a,c                          ; (a pixel of the mask is a bit in both halves)
        call p_dbl
        cpl
        and (hl)
        ld c,a
        ld a,(de)
        rrca
        rrca
        rrca
        rrca
        call p_dbl
        or c
.put    ld (hl),a
        pop bc
        ret

; ib(at, data, mask): one byte of an icon (desk's, for an icon that the band cuts), its mask as it is
p_ib:   push ix
        ld ix,6
        add ix,sp
        ld l,(ix+0)
        ld h,(ix+1)
        ld e,(ix+2)
        ld d,(ix+3)
        ld a,(ix+4)
        call p_ibyte
        pop ix
        ret

; sfill(at, byte, w, h): h lines of w bytes of the screen, from `at`, set to one byte: the desktop
; where no window is, without a band filled and copied there
p_sfill: push ix
        ld ix,6
        add ix,sp
        ld hl,(p_curb)
        ld a,(hl)
        ld (p_old),a
        ld a,(p_scr)
        call p_bank
        call p_wide
        jr z,.m1
        ld (ix+4),a                     ; (Mode 0: twice the bytes, of the pen as Mode 0 has it)
        ld a,(ix+2)
        and #CC
        ld (ix+2),a
.m1     ld a,(ix+1)                     ; (the line: Mode 2's pattern)
        call p_fset
        ld l,(ix+0)
        ld h,(ix+1)
        call p_sat
        ld b,(ix+6)
.line   push bc
        push hl
        call p_fnext
        call p_fline
        pop hl
        call p_next
        pop bc
        djnz .line
        jp p_done

; sxor(at, mask + 256 * off, n, h): n bytes of the screen, h lines of them, each XOR mask, from
; `off` bytes after the desktop's column at (a column + 256 * a line): a corner of the window that
; is being moved or sized (plan item 173). Twice puts back what was there. In Mode 2 the mask is
; every other pixel, the other ones on the next line: what a grey (the desktop there, the titles
; of the windows behind) and its inverse would both leave grey, this makes one colour, and one
; colour grey.
p_sxor: push ix
        ld ix,6
        add ix,sp
        ld hl,(p_curb)
        ld a,(hl)
        ld (p_old),a
        ld a,(p_scr)
        call p_bank
        ld l,(ix+0)
        ld h,(ix+1)
        call p_sat
        ld e,(ix+3)
        ld d,0
        add hl,de
        ld d,(ix+2)                     ; D = this line's mask, E = the next line's
        ld e,d
        ld a,(p_m2)
        or a
        jr z,.go
        ld a,d
        and #AA
        ld d,a
        ld a,e
        and #55
        ld e,a
        bit 0,(ix+1)                    ; (an odd line first: the other way round)
        jr z,.go
        ld a,d
        ld d,e
        ld e,a
.go     ld c,(ix+6)
.line   push hl
        ld b,(ix+4)
.byte   ld a,(hl)
        xor d
        ld (hl),a
        inc hl
        djnz .byte
        pop hl
        push de
        call p_next
        pop de
        ld a,d
        ld d,e
        ld e,a
        dec c
        jr nz,.line
        jp p_done

; rfill(at, byte + 256 * y, w, h, line): the same in memory (the band, in HIGH), its lines `line`
; bytes apart: desk's bfill, which called memset for every line (y: the first line's number, for
; Mode 2's pattern)
p_rfill: push ix
        ld ix,6
        add ix,sp
.go     ld a,(p_m2)
        or a
        jr z,p_rfast
        ld a,(ix+3)
        call p_fset
        ld l,(ix+0)
        ld h,(ix+1)
        ld b,(ix+6)
.line   push bc
        push hl
        call p_fnext
        call p_fline
        pop hl
        ld c,(ix+8)
        ld b,(ix+9)
        add hl,bc
        pop bc
        djnz .line
        pop ix
        ret

; In Modes 1 and 0 every line has the same byte: narrow ones a byte at a time, the others by p_fill, and
; what is as wide as the band in one go.
p_rfast: ld l,(ix+0)
        ld h,(ix+1)
        ld e,(ix+8)
        ld d,(ix+9)                     ; DE = a line
        ld b,(ix+6)
        ld c,(ix+4)
        ld a,c
        cp 20
        jr nc,.wide
.line   push hl
        push bc
        ld b,c
        ld a,(ix+2)
.byte   ld (hl),a
        inc hl
        djnz .byte
        pop bc
        pop hl
        add hl,de
        djnz .line
        pop ix
        ret
.wide   cp e
        jr z,.all
.wl     push hl
        push bc
        push de
        ld b,0
        call p_fill
        pop de
        pop bc
        pop hl
        add hl,de
        djnz .wl
        pop ix
        ret
.all    push hl
        ld hl,0
.mul    add hl,de
        djnz .mul
        ld b,h
        ld c,l
        pop hl
        call p_fill
        pop ix
        ret

; p_fill - BC bytes (17 and more) from HL on set to (ix+2), with the stack, 2.8 microseconds a byte for
; LDI's 5: interrupts are off for 128 bytes at a time, a third of a millisecond (one would write its
; frame under SP, where the bytes are that come next, but at the last under HL)
p_fill: ld e,(ix+2)
        ld d,e
        add hl,bc                       ; from its end
        ld a,c
        and 7
        jr z,.even
        push bc
        ld b,a
.odd    dec hl
        ld (hl),e
        djnz .odd
        pop bc
.even   ld a,c
        rrca
        rrca
        rrca
        and 15                          ; the eights that are no whole 128
        sla c
        rl b
        ld c,b                          ; and how many 128 (2400 bytes at most)
        ld b,a
        or a
        jr z,.next
.do     ld (p_dst),sp
        di
        ld sp,hl
.eight  push de
        push de
        push de
        push de
        djnz .eight
        ld hl,0
        add hl,sp
        ld sp,(p_dst)
        ei
.next   ld a,c
        or a
        ret z
        dec c
        ld b,16
        jr .do

; rect(x, y, w, h, byte): a rectangle of the desktop in one byte, what the band holds of it. box(x, y, w,
; h, byte): the same with a line of ink around it (byte + #100: the line alone). desk had these in C, a
; millisecond for every rectangle however small and seven for a button (plan item 243).
p_rect: push ix
        ld ix,6
        add ix,sp
p_rcgo: push iy
        call p_clip
        pop iy
        jp nc,p_rfill.go
        pop ix
        ret

p_box:  push ix
        ld ix,6
        add ix,sp
        push ix                         ; the arguments as they came: p_clip writes over them
        pop hl
        ld de,p_arg
        ld bc,10
        ldir
        ld a,(ix+9)
        or a
        call z,.fill
        call .args                      ; its first line
        ld (ix+8),#F0
        ld (ix+6),1
        ld (ix+7),0
        call .fill
        call .args                      ; its last
        ld (ix+8),#F0
        ld l,(ix+6)
        ld h,(ix+7)
        dec hl
        ld (ix+6),1
        ld (ix+7),0
        ld c,(ix+2)
        ld b,(ix+3)
        add hl,bc
        ld (ix+2),l
        ld (ix+3),h
        call .fill
        call .args                      ; its first column
        ld de,#8077
        call .col
        call .args                      ; its last
        ld l,(ix+4)
        ld h,(ix+5)
        dec hl
        ld c,(ix+0)
        ld b,(ix+1)
        add hl,bc
        ld (ix+0),l
        ld (ix+1),h
        ld de,#10EE
        call .col
        pop ix
        ret
.args   push ix
        pop de
        ld hl,p_arg
        ld bc,10
        ldir
        ret
.fill   push ix                         ; (rect's end takes it)
        jp p_rcgo
.col    push de
        ld (ix+4),1
        ld (ix+5),0
        push iy
        call p_clip
        pop iy
        pop de
        ret c
        ld l,(ix+0)
        ld h,(ix+1)
        ld c,(ix+8)
        ld b,0
        push ix                         ; (col's end takes it)
        ld a,(ix+6)
        ld (ix+2),a
        jp p_col.pens
p_arg:  ds 10

; p_clip - rect's arguments made rfill's: (ix+0) the place in the band, (ix+2) the byte, (ix+3) the line's
; number (Mode 2), (ix+4) the width, (ix+6) the lines, (ix+8) a line of the band. CF=1: none of it is there
p_clip: ld iy,(p_bnd)
        ld l,(ix+2)
        ld h,(ix+3)
        ld e,(ix+6)
        ld d,(ix+7)
        ld c,(iy+2)
        ld b,(iy+3)
        ld a,(iy+6)
        call .one
        ret c
        push hl                         ; L = the first line of it in the band
        ld a,(ix+8)
        ld (ix+2),a
        ld a,l
        add a,(iy+2)
        ld (ix+3),a
        ld (ix+6),e
        ld l,(ix+0)
        ld h,(ix+1)
        ld e,(ix+4)
        ld d,(ix+5)
        ld c,(iy+0)
        ld b,(iy+1)
        ld a,(iy+4)
        ld (ix+8),a
        ld (ix+9),0
        call .one
        pop bc
        ret c
        ld (ix+4),e
        ld h,0
        ld de,(p_band)
        add hl,de                       ; + the column
        ld e,(iy+4)
        ld d,0
        ld a,c                          ; + the line * the band's width
.mul    srl a
        jr nc,.no
        add hl,de
.no     sla e
        rl d
        or a
        jr nz,.mul
        ld (ix+0),l
        ld (ix+1),h
        ret
; HL = where, DE = how much of it, BC = where the band begins, A = how much that is (1-200) -> L = where in
; the band, E = how much is in it; CF=1: nothing
.one    or a
        sbc hl,bc
        bit 7,h
        jr z,.in
        add hl,de                       ; (it begins before the band)
        ex de,hl
        ld hl,0
        bit 7,d
        jr nz,.none
.in     ld b,a
        ld a,h
        or a
        jr nz,.none
        ld a,b
        sub l
        jr c,.none
        jr z,.none                      ; A = the room behind it
        inc d
        dec d
        jr nz,.cut
        inc e
        dec e
        jr z,.none
        cp e
        jr nc,.fit
.cut    ld e,a
.fit    or a
        ret
.none   scf
        ret

; p_fline - (ix+4) bytes from HL set to (ix+2)
p_fline: ld a,(ix+2)
        ld (hl),a
        ld c,(ix+4)
        dec c
        ret z
        ld b,0
        ld d,h
        ld e,l
        inc de
        jp p_copy

p_put:  push ix
        ld ix,6
        add ix,sp
        call p_args
        push iy
        call p_ent
        ld a,(ix+0)
        call p_bank
        ld e,(ix+2)
        ld d,(ix+3)
        ld l,(ix+4)
        ld h,(ix+5)
        ld a,(p_strd)                   ; from a line's end to the next (a line is 160 bytes at most)
        sub (ix+6)
        ld (.skip+1),a
        ld a,(ix+8)
        ld ixl,a
.line   ld bc,(p_w)
        call p_go
        ex de,hl
.skip   ld bc,0
        add hl,bc
        ex de,hl
        dec ixl
        jr nz,.line
        pop iy
        jp p_done

; move(at, from, w, h, back): back = 0 top line first, each line forwards (what moves up or
; left); back = 1 the bottom line first, each line backwards (what moves down or right)
p_move: push ix
        ld ix,6
        add ix,sp
        ld hl,(p_curb)
        ld a,(hl)
        ld (p_old),a
        call p_wide
        ld (p_w),a
        xor a
        ld (p_w+1),a
        ld a,(p_scr)
        call p_bank
        ld l,(ix+0)
        ld h,(ix+1)
        call p_sat
        ld (p_dst),hl
        ld l,(ix+2)
        ld h,(ix+3)
        call p_sat
        ld (p_src),hl
        ld a,(ix+8)
        or a
        jr nz,p_back
        ld b,(ix+6)
.line   push bc
        ld hl,(p_src)
        ld de,(p_dst)
        ld bc,(p_w)
        call p_copy
        ld hl,(p_src)
        call p_next
        ld (p_src),hl
        ld hl,(p_dst)
        call p_next
        ld (p_dst),hl
        pop bc
        djnz .line
        jp p_done
p_back: ld b,(ix+6)                     ; to the bottom line first
        dec b
        jr z,.last
.down   push bc
        ld hl,(p_src)
        call p_next
        ld (p_src),hl
        ld hl,(p_dst)
        call p_next
        ld (p_dst),hl
        pop bc
        djnz .down
.last   ld b,(ix+6)
.line   push bc
        ld bc,(p_w)
        dec bc
        ld hl,(p_src)
        add hl,bc
        ex de,hl
        ld hl,(p_dst)
        add hl,bc
        ex de,hl
        inc bc
        lddr
        ld hl,(p_src)
        call p_prev
        ld (p_src),hl
        ld hl,(p_dst)
        call p_prev
        ld (p_dst),hl
        pop bc
        djnz .line
        jp p_done

; tmove(bank, from, to, n): n bytes of a bank (the text bank) to a lower place of it: the rows of a
; grid that scrolls, in one go (they were read and written a row at a time, four calls a row)
p_tmove: push ix
        ld ix,6
        add ix,sp
        call p_args
        ld a,(ix+0)
        call p_bank
        ld l,(ix+2)
        ld h,(ix+3)
        ld e,(ix+4)
        ld d,(ix+5)
        ld c,(ix+6)
        ld b,(ix+7)
        ldir
        jp p_done

; get(bank, from, to, n): n bytes (1-255) from a bank (the text bank of grids and menus) to HIGH
p_get:  push ix
        ld ix,6
        add ix,sp
        call p_args
        ld a,(ix+0)
        call p_bank
        ld l,(ix+2)
        ld h,(ix+3)
        ld e,(ix+4)
        ld d,(ix+5)
        ld a,(ix+8)
        or a
        jr nz,.rect
        ld bc,(p_w)
        call p_copy
        jp p_done
.rect   push iy                         ; a rectangle: a window's picture into a band
        call p_ent
        ld a,(p_strd)
        sub (ix+6)
        ld (.sk+1),a
        ld a,(ix+7)
        sub (ix+6)
        ld (.dk+1),a
        ld a,(ix+8)
        ld ixl,a
.line   ld bc,(p_w)
        call p_go
.sk     ld bc,0
        add hl,bc
        ex de,hl
.dk     ld bc,0
        add hl,bc
        ex de,hl
        dec ixl
        jr nz,.line
        pop iy
        jp p_done

; ---- the cells of grids (plan item 168) ---------------------------------------------------------
; The font's rows are masks: a glyph's three pixels in both halves of the byte, a pixel to the right
; as a grid's cell has them (-xxx-xxx, tools/mkfont4.py). In Mode 1 a pen is a bit in each half of
; a byte, so a cell's row in pen f on pen b is  b ^ (mask & (f ^ b)),  f and b the bytes of four
; pixels of the pens (#00, #F0, #0F, #FF): every style from the same row of the font with an AND and
; an XOR, with no table of a style's bytes and no glyphs kept ready drawn. (Before: plain cells from
; a cache of 665 bytes in desk, 125 microseconds each; cells with a style or of Greek letters from
; the font through a table of the style's bytes, 300; the 56 cells of a row with styles took 15.9
; ms and take 5.4.) The rows are written out,
; seven times, and what a call changes in them (the pens, how many rows the band holds, the font's
; row to begin at) is written into the code, by p_rows for a call and p_pen for a run of cells.

; the pens of the styles, each bg, fg ^ bg: 0 plain (1 on 0), 1 strong (3 on 0), 2 em (2 on 0),
; 3 code (1 on 2), 4 head (0 on 3), 5 the chosen row's plain cells (1 on 2)
p_stab: db #00,#F0, #00,#FF, #00,#0F, #0F,#FF, #FF,#FF, #0F,#FF
; in Mode 2, ink on paper or paper on ink: plain, strong and em the one, code, head and the chosen
; row the other
p_stab2: db #00,#FF, #00,#FF, #00,#FF, #FF,#FF, #FF,#FF, #FF,#FF
p_stp:  dw p_stab                       ; the mode's (p_setm)
p_db:   db 0,0                          ; this run's: bg, fg ^ bg
p_have: dw 0                            ; what the long rows (p_la) hold now
p_ea:   dw 0                            ; where the long rows begin, for as many as are drawn
p_eb:   dw 0                            ; the plain ones
p_gk:   db 0                            ; 16: the cells are Greek letters (p_kind)
p_k:    db 0                            ; the rows drawn of each cell (1-7)
p_step: dw 0                            ; that many lines of the band
p_ul:   dw 0                            ; from a cell's first row drawn to its last (the underline's)
p_ulon: db 0                            ; 1: that row is drawn

; p_pen - A = a style (0-5, p_stab): the cells of p_run in its pens, none in inverse video
p_pen:  add a,a
        ld hl,(p_stp)
        add a,l
        ld l,a
        jr nc,.nc
        inc h
.nc     ld e,(hl)
        inc hl
        ld d,(hl)
        ld (p_db),de
        ld a,32
        ld (p_rsub+1),a
; p_ink - E = the background's byte, D = fg ^ bg
p_ink:  ld a,e
        ld (p_rsp+1),a                  ; a space
        or a
        jr nz,.long
        ld a,d
p_plx equ $ + 1
        cp #F0                          ; (Mode 2: #FF, p_setm)
        jr nz,.long
        ld hl,(p_eb)                    ; pen 1 on pen 0: the rows that only take the mask's half
        jr .set
.long   ld hl,(p_have)
        or a
        sbc hl,de
        jr z,.same
        ld (p_have),de
        ld hl,p_la+2
        ld bc,6
        ld a,7
.pat    ld (hl),d                       ; and fg ^ bg
        inc hl
        inc hl
        ld (hl),e                       ; xor bg
        add hl,bc
        dec a
        jr nz,.pat
.same   ld hl,(p_ea)
.set    ld (p_rgo+1),hl
        ret

; p_flip - the cells from here in inverse video (bit 7 of a character), or no longer
p_flip: ld a,(p_rsub+1)
        xor #80
        ld (p_rsub+1),a
        ld de,(p_db)
        jp p,p_ink
        ld a,e
        xor d
        ld e,a
        jr p_ink

; p_kind - A = 0: the cells are characters 32-126; 16: Greek letters, 32 + the letter (0-56), whose
; glyphs come after ASCII's (another cell: U+03A2's dot, 17). Keeps BC, DE.
p_kind: ld hl,p_gk
        cp (hl)
        ret z
        ld (hl),a
        or a
        ld hl,95 * 256 + p_rspace - p_rjsp - 2
        ld a,0
        jr z,.set
        ld hl,57 * 256                  ; (no jump for a cell 32: letter 0 is no space)
        ld a,95
.set    ld (p_rbase+1),a
        ld a,l
        ld (p_rjsp+1),a
        ld a,h
        ld (p_rlim+1),a
        ret

; p_rows - A = r0, B = r1, DE = a line of the band: rows r0 to r1 - 1 of each cell are drawn (0 and
; 7: all; less in a band that cuts a row of cells)
p_rows: ld (p_rline+1),de
        ld c,a                          ; C = r0
        ld a,b
        sub 7
        ld a,1
        jr z,.ul
        xor a
.ul     ld (p_ulon),a
        ld a,b
        sub c
        ld b,a                          ; B = the rows drawn
        ld (p_k),a
        ld hl,(p_font)                  ; the font from its row 1 + r0 (row 0 is never a cell's)
        ld a,c
        inc a
        call .add
        ld a,l
        ld (p_rfl+1),a
        ld a,h
        ld (p_rfh+1),a
        ld a,7
        sub b
        ld c,a                          ; C = the rows passed: 7 - B
        add a,a
        ld (p_rspj+1),a                 ; a space's: 2 bytes each
        add a,c
        add a,a
        ld hl,p_lb                      ; the plain ones: 6
        call .add
        ld (p_eb),hl
        ld a,c
        add a,a
        add a,a
        add a,a
        ld hl,p_la                      ; the long ones: 8
        call .add
        ld (p_ea),hl
        ld hl,0                         ; the lines: B to the next row of cells, B - 1 from a cell's
        ld a,b                          ; first row drawn to its last, which is the underline's when
.st     add hl,de                       ; r1 is 7
        dec a
        jr nz,.st
        ld (p_step),hl
        or a
        sbc hl,de
        ld (p_ul),hl
        ex de,hl
        ld hl,1
        or a
        sbc hl,de
        ld (p_rback+1),hl               ; the next cell: 1 - (B - 1) lines
        ret
.add    add a,l
        ld l,a
        ret nc
        inc h
        ret

; p_la - the rows of a cell in any pens: DE = the font's row, HL = the band, BC = a line of it
p_la:   repeat 6
        ld a,(de)
        and 0
        xor 0
        ld (hl),a
        inc de
        add hl,bc
        rend
        ld a,(de)
        and 0
        xor 0
        ld (hl),a
        jp p_adv

; p_run - B' cells of the characters at HL' into the band at HL (a cell's first row drawn), in the
; pens of p_pen, the kind of p_kind and the rows of p_rows -> HL = the band after them, HL' = after
; the characters. A character with bit 7 is in inverse video.
p_run:
p_rline: ld bc,0                        ; a line of the band
        exx
p_rnext: ld a,(hl)
        inc hl
        exx
p_rsub: sub 32                          ; (160 while the cells are in inverse video)
p_rjsp: jr z,p_rspace
p_rlim: cp 95
        jr nc,p_rhi
p_rbase: add a,0
        rlca                            ; DE = the glyph's first row drawn: the font + 8 A
        rlca
        rlca
        ld e,a
        and 7
        ld d,a
        xor e
p_rfl:  add a,0
        ld e,a
        ld a,d
p_rfh:  adc a,0
        ld d,a
p_rgo:  jp 0                            ; (p_la or p_lb, at the first row drawn)
p_rspace:
p_rsp:  ld a,0                          ; a space: the background in every row, no glyph looked up
p_rspj: jr p_rs
p_rs:   repeat 6
        ld (hl),a
        add hl,bc
        rend
        ld (hl),a
        jr p_adv
; p_lb - the rows of a plain cell, pen 1 on pen 0: the mask's half of pen 1 and nothing else
p_lb:   repeat 6
        ld a,(de)
        and #70
        ld (hl),a
        inc de
        add hl,bc
        rend
        ld a,(de)
        and #70
        ld (hl),a
p_adv:
p_rback: ld de,0                        ; the next cell: up to its first row, a byte on
        add hl,de
        exx
        djnz p_rnext
        exx
        ret
p_rhi:  ld e,a                          ; not a glyph's number: a character of the other half (bit 7)?
        ld a,(p_rsub+1)
        ld d,a
        add a,e                         ; the character
        ld e,a
        xor d
        jp p,.odd
        push de                         ; inverse video begins here, or ends: the pens the other way
        push hl                         ; round, and the character again
        call p_flip
        pop hl
        pop de
        ld bc,(p_rline+1)
        ld a,e
        jp p_rsub
.odd    ld a,(p_gk)                     ; no glyph for it: a space; among Greek letters the dot
        or a
        jr z,p_rspace
        ld a,17
        jr p_rbase

; p_pens - pens(tab, fg, bg): tab's byte m (the font's 4 pixels as bits 3-0) in pen fg where a bit is
; set and bg where it is not, as Mode 1 has them (pen bit 0 the high nibble, bit 1 the low one)
p_pens: push ix
        ld ix,6
        add ix,sp
        ld a,(p_m2)
        or a
        jr z,.m1
        ld a,(ix+4)                     ; Mode 2: ink on paper, or on pens 1 and 2 paper on ink (on
        dec a                           ; pen 3, whose fill is dots, the text has paper around it)
        cp 2
        sbc a,a
        ld (p_tbg),a
        pop ix
        ret
.m1     ld l,(ix+0)
        ld h,(ix+1)
        ld c,0                          ; m
.m      ld b,0
        ld a,c
        cpl
        and 15
        ld e,a                          ; ~m
        ld a,(ix+2)
        bit 0,a
        jr z,.f1
        ld a,c
        rlca
        rlca
        rlca
        rlca
        or b
        ld b,a
.f1     ld a,(ix+2)
        bit 1,a
        jr z,.b0
        ld a,c
        or b
        ld b,a
.b0     ld a,(ix+4)
        bit 0,a
        jr z,.b1
        ld a,e
        rlca
        rlca
        rlca
        rlca
        or b
        ld b,a
.b1     ld a,(ix+4)
        bit 1,a
        jr z,.put
        ld a,e
        or b
        ld b,a
.put    ld (hl),b
        inc hl
        inc c
        ld a,c
        cp 16
        jr nz,.m
        pop ix
        ret

; p_btext - btext(at, s, n + 256 * rows, line + 256 * r0, tab): up to n characters of s, ASCII
; (32-126), from rows r0 to r0 + rows - 1 of the 4x8 font (its left pixels, bits 7-4), each byte
; through tab, a cell a byte into the band at `at` (a band's line `line` bytes); it stops at the
; first other byte (Greek, UTF-8, the end): HL = how many it drew. (desk's btext did this in C, a
; glyph's rows made and kept for each pen: 0.15 ms a statement)
p_btext: push ix
        ld ix,6
        add ix,sp
        ld bc,0                         ; C = cells drawn, B = the Greek letters among them
.char   ld a,(ix+4)
        or a
        jp z,.end
        ld l,(ix+2)
        ld h,(ix+3)
        ld a,(hl)
        cp 32
        jp c,.end
        inc hl
        cp 127
        jr c,.asc
        bit 6,a
        jr nz,.utf
        dec a                           ; a Greek letter in one byte, 128 on: the menus' words (plan item 248)
        jr .asc
.utf    call p_grk                      ; a Greek letter of UTF-8 (two bytes): its glyph, after ASCII's
        jp c,.end
        inc hl
        inc b
        add a,95 + 32
.asc    ld (ix+2),l
        ld (ix+3),h
        push bc
        sub 32
        ld l,a
        ld h,0
        add hl,hl
        add hl,hl
        add hl,hl
        ld de,(p_font)
        add hl,de
        ld e,(ix+7)                     ; r0
        ld d,0
        add hl,de
        ex de,hl                        ; DE = its rows from r0
        ld l,(ix+0)
        ld h,(ix+1)                     ; HL = the band
        ld b,(ix+5)                     ; rows
        ld a,(p_m2)
        or a
        jr z,.row
        push bc
        ld c,(ix+6)
        ld b,0                          ; BC = a line
        ld a,(ix+5)
.row2   push af                         ; Mode 2: the glyph's row a pixel to the left (a label's
        ld a,(de)                       ; cell has its space on the right), in ink or in paper
        inc de
        add a,a
p_tbg equ $ + 1
        xor 0
        ld (hl),a
        add hl,bc
        pop af
        dec a
        jr nz,.row2
        pop bc
        jr .cell
.row    push de                         ; (the glyph's rows: HL', the band's line: DE; tab in
        ld e,(ix+6)                     ; DE' and the row's index in BC', B' = 0. With tab and the
        ld d,0                          ; line read from the arguments for every row of every
        exx                             ; glyph, a row was 188 T-states; it is 108: plan item 179)
        pop hl
        ld e,(ix+8)
        ld d,(ix+9)
        ld b,0
        exx
.row1   exx
        ld a,(hl)
        inc hl
        add a,a                         ; (the font's row is a mask, -xxx-xxx: tab's byte of xxx-)
        and 14
        ld c,a
        ex de,hl
        add hl,bc
        ld a,(hl)                       ; tab's byte
        or a                            ; (no carry: tab is put back whole)
        sbc hl,bc
        ex de,hl
        exx
        ld (hl),a
        add hl,de
        djnz .row1
.cell   ld l,(ix+0)                     ; the next cell
        ld h,(ix+1)
        inc hl
        ld (ix+0),l
        ld (ix+1),h
        dec (ix+4)
        pop bc
        inc c
        jp .char
.end    ld h,b
        ld l,c
        pop ix
        ret

; p_skip - skip(s, n): past n characters of UTF-8 at s, or to its 0 -> the bytes passed + 256 * the
; characters (both under 256): btext's text left of the band, which a loop of C with u8next walked
p_skip: push ix
        ld ix,6
        add ix,sp
        ld l,(ix+0)
        ld h,(ix+1)
        ld b,(ix+2)
        ld de,0                         ; E = bytes, D = characters
        inc b
        dec b
        jr z,.end
.char   ld a,(hl)
        or a
        jr z,.end
        inc hl
        inc e
        cp #C2
        jr c,.one
        cp #F0
        jr nc,.one
        ld c,a
        ld a,(hl)
        and #C0
        cp #80
        jr nz,.one
        ld a,c
        cp #E0
        jr c,.two
        inc hl                          ; three bytes, if the third goes on too
        ld a,(hl)
        and #C0
        cp #80
        jr z,.three
        dec hl
        jr .one
.three  inc e
.two    inc hl
        inc e
.one    inc d
        djnz .char
.end    ex de,hl
        pop ix
        ret

; p_grk - A the first byte of a character past ASCII, (HL) its second: A = the Greek letter 0-56 it
; is (U+0386 to U+03CE, as desk's greek()), or carry: not one. Keeps HL, BC, DE.
p_grk:  push bc
        ld b,a
        ld a,(hl)
        and #C0
        cp #80
        jr nz,.no
        ld a,(hl)
        and 63
        ld c,a
        ld a,b
        cp #CE
        jr z,.ce
        cp #CF
        jr nz,.no
        ld a,c                          ; U+03C0 + C: 03CE the last
        cp #0F
        jr nc,.no
        add a,#3A
        jr .look
.ce     ld a,c                          ; U+0380 + C: 0386 the first
        sub 6
        jr c,.no
.look   push hl
        ld hl,p_grkt
        add a,l
        ld l,a
        jr nc,.nc
        inc h
.nc     ld a,(hl)
        pop hl
        pop bc
        cp 255
        ccf                             ; (255: carry)
        ret nz
        scf
        ret
.no     pop bc
        scf
        ret
p_grkt: db 0,255,4,6,8,255,14,255,20,24,33                      ; U+0386-0390
        db 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24     ; U+0391-03A9
        db 8,20,50,51,52,53,45                                  ; U+03AA-03B0
        db 25,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47,48,49   ; U+03B1-03C9
        db 33,45,54,55,56                                       ; U+03CA-03CE

; p_rtext - rtext(bank, at, sat, s, room): the text s (to its 0, `room` cells at most) into a row of a
; grid in the text bank, at `at`. sat 0: a plain grid's, the bytes as they are. Else a styled grid's,
; from UTF-8, a cell a character, with its styles at sat: ASCII as it is with style 0, a Greek letter
; 32 + it with style 16 (desk's GA_GREEK), any other character a ? -> the cells written, + 256 if
; a character 1-31 (an icon's) was among them. (desk did this in three calls, gcells into a buffer
; and two copies into the bank, then looked for the icons in a fourth: 5 ms a row of 56. And in C
; before that, with u8next and greek a character at a time: 1.3 ms a letter.)
p_rtext: push ix
        ld ix,6
        add ix,sp
        call p_args
        ld a,(ix+0)
        call p_bank
        ld e,(ix+2)
        ld d,(ix+3)                     ; DE = the cells
        ld l,(ix+4)
        ld h,(ix+5)
        push hl
        exx
        pop hl                          ; HL' = the styles
        ld bc,0                         ; B' = 0, a plain cell's style; C' = 1: an icon's character
        exx
        ld l,(ix+6)
        ld h,(ix+7)                     ; HL = the text
        ld b,(ix+8)
        ld (ix+9),b                     ; (the room, kept in the argument's high byte)
        inc b
        dec b
        jr z,.end
        ld a,(ix+4)
        or (ix+5)
        jr z,.pchar
.char   ld a,(hl)                       ; a styled grid: ASCII straight through, 88 T-states
        inc hl
        cp 32
        jr c,.low
        cp 128
        jr nc,.high
.plain  ld (de),a
        inc de
        exx
        ld (hl),b
        inc hl
        exx
        djnz .char
        jr .end
.low    or a
        jr z,.end
        exx
        ld c,1
        exx
        jr .plain
.high   cp #E0
        jr nc,.three
        ld (ix+1),a                     ; (the first byte, kept in the bank's high byte)
        call p_grk
        jr c,.two
        inc hl
        add a,32
        ld (de),a
        inc de
        exx
        ld (hl),16
        inc hl
        exx
        djnz .char
        jr .end
.two    ld a,(ix+1)                     ; two bytes of another character: both are passed; a byte
        cp #C2                          ; that begins nothing is a character of its own
        jr c,.q
        ld a,(hl)
        and #C0
        cp #80
        jr nz,.q
        inc hl
        jr .q
.three  cp #F0
        jr nc,.q
        ld a,(hl)
        and #C0
        cp #80
        jr nz,.q
        inc hl
        ld a,(hl)
        and #C0
        cp #80
        jr z,.t2
        dec hl
        jr .q
.t2     inc hl
.q      ld a,"?"
        jr .plain
.pchar  ld a,(hl)                       ; a plain grid: the bytes as they are
        or a
        jr z,.end
        inc hl
        cp 32
        jr nc,.pp
        exx
        ld c,1
        exx
.pp     ld (de),a
        inc de
        djnz .pchar
.end    ld a,(ix+9)                     ; the cells: the room less what is left of it
        sub b
        ld l,a
        exx
        ld a,c
        exx
        ld h,a
        jp p_done

; p_sty - sty(bank, at, runs, n + 256 * w, bytes): the styles of a row of a styled grid, w cells at
; `at` in the text bank, from n runs of three bytes: the first cell, how many, the style (its low
; four bits; a cell stays a Greek letter's, bit 4). A run past the row's end is cut; `bytes` is
; how many bytes of runs the message held, and no run is read past them. (In C: for each run the
; cells read from the bank, changed and written back, two calls to here and a loop.)
p_sty:  push ix
        ld ix,6
        add ix,sp
        call p_args
        ld a,(ix+0)
        call p_bank
        ld l,(ix+4)
        ld h,(ix+5)                     ; HL = the runs
        ld a,(ix+6)
        or a
        jr z,.end
        ld b,a
.run    ld a,(ix+8)                     ; three bytes more of the message?
        sub 3
        jr c,.end
        ld (ix+8),a
        ld e,(hl)                       ; E = the first cell
        inc hl
        ld c,(hl)                       ; C = how many
        inc hl
        ld a,(hl)
        inc hl
        and 15
        ld d,a                          ; D = the style
        ld a,(ix+7)
        sub e
        jr c,.next
        jr z,.next                      ; (it begins past the row)
        cp c
        jr nc,.fits
        ld c,a
.fits   inc c
        dec c
        jr z,.next
        push hl
        push bc
        ld l,(ix+2)
        ld h,(ix+3)
        ld a,e
        add a,l
        ld l,a
        jr nc,.nc
        inc h
.nc     ld b,c
.cell   ld a,(hl)
        and 16
        or d
        ld (hl),a
        inc hl
        djnz .cell
        pop bc
        pop hl
.next   djnz .run
.end    jp p_done

; p_col - col(at, h, keep + 256 * set, line): h lines of the band, a byte each: (byte & keep) | set
p_col:  push ix
        ld ix,6
        add ix,sp
        ld l,(ix+0)
        ld h,(ix+1)
        ld c,(ix+6)
        ld b,(ix+7)                     ; BC = a line
        ld e,(ix+4)                     ; keep
        ld d,(ix+5)                     ; set
.pens   ld a,(p_m2)
        or a
        jr z,.go
        ld a,e                          ; Mode 2: a pixel is kept that is in both halves, and one
        rrca                            ; set in either is ink (pens 1 and 2), each of them two
        rrca
        rrca
        rrca
        and e
        call p_dbl
        ld e,a
        ld a,d
        rrca
        rrca
        rrca
        rrca
        xor d
        call p_dbl
        ld d,a
.go     ld a,(ix+2)
        or a
        jr z,.end
        ld ixl,a
.line   ld a,(hl)
        and e
        or d
        ld (hl),a
        add hl,bc
        dec ixl
        jr nz,.line
.end    pop ix
        ret

; p_icon - icon(at, data, mask, line): 7 rows of 2 bytes, each (byte & ~mask) | data (all of it in
; the band: desk clips the rest in C)
p_icon: push ix
        ld ix,6
        add ix,sp
        ld l,(ix+0)
        ld h,(ix+1)
        ld e,(ix+2)
        ld d,(ix+3)                     ; DE = the data
        ld c,(ix+4)
        ld b,(ix+5)                     ; BC = the masks
        ld a,(ix+6)
        call p_ic
        pop ix
        ret

; p_ic - icon BC (its masks: a byte a row, the first column's four pixels in the high half), DE (its data)
; over what is at HL, A = a line; p_i1: 1, its first column only (the band ends after it)
p_i1:   db 0
p_ic:   dec a
        ld (.step+1),a
        ld a,7
.row    push af
        ld a,(bc)
        call .half
        call p_ibyte
        inc hl
        inc de
        ld a,(p_i1)
        or a
        jr nz,.one
        ld a,(bc)
        rlca
        rlca
        rlca
        rlca
        call .half
        call p_ibyte
.one    inc de
        inc bc
        push bc
.step   ld bc,0                         ; (the next line, back the cell's second byte)
        add hl,bc
        pop bc
        pop af
        dec a
        jr nz,.row
        ret
.half   push bc                         ; A = its high half, in both
        ld c,a
        rrca
        rrca
        rrca
        rrca
        xor c
        and 15
        xor c
        pop bc
        ret

; p_bshow - bshow(at, from, w, h, line): h lines of w bytes from memory (the band, in HIGH: seen
; whatever the window holds), `line` bytes apart, to the screen at `at`. What is drawn went to the
; desktop's picture and from there to the screen (show: two copies a line, the window switched twice
; a line); now the band goes to both.
p_bshow: push ix
        ld ix,6
        add ix,sp
        call p_args
        ld a,(ix+4)                     ; (the width is the third word here, not the fourth)
        ld (p_w),a
        ld a,(p_scr)
        call p_bank
        ld l,(ix+2)
        ld h,(ix+3)
        ld (p_src),hl
        ld l,(ix+0)
        ld h,(ix+1)
        call p_sat
        ld a,(p_m0)
        or a
        jr z,.fast
        ld b,(ix+6)
.line   push bc
        push hl
        ex de,hl
        ld hl,(p_src)
        ld bc,(p_w)
        call p_out
        ld hl,(p_src)
        ld c,(ix+8)
        ld b,0
        add hl,bc
        ld (p_src),hl
        pop hl
        call p_next
        pop bc
        djnz .line
        jp p_done
.fast   push iy                         ; Modes 1 and 2: a byte is a byte
        call p_ent
        ex de,hl
        ld hl,(p_src)
        ld a,(ix+8)
        sub (ix+4)
        ld (.skip+1),a
        ld a,(ix+6)
        ld ixl,a
.fl     push de
        ld bc,(p_w)
        call p_go
.skip   ld bc,0
        add hl,bc
        pop de
        ld a,d
        add a,8
        ld d,a
        cp #80
        jr c,.fn
        ex de,hl
        ld bc,#C050
        add hl,bc
        ex de,hl
.fn     dec ixl
        jr nz,.fl
        pop iy
        jp p_done

; p_grows - grows(params): rows of a grid into the band, from the text bank, which stays in the
; window until the last: the cells of each (p_run), a styled grid's in runs of one style, with the
; underline of those that have one; the icons; the cursor. What desk's draw_grid did in C, a call
; to here for every run of cells, and 5 ms of C a row (plan item 168). params, words unless said:
;  +0 the band at the first row's first cell (its first row drawn)   +2 that row's text in the bank
;  +4 the cells   +6 the rows   +8, +9 (bytes) r0, r1: rows r0 to r1 - 1 of each cell are drawn
;  +10 the text from row to row   +12 a line of the band   +14 the row's styles in the bank (0: a
;  plain grid)   +16 the text bank   +18, +19 (bytes) the chosen row, the cursor's row, counted from
;  the first here (255: neither is among them)   +20 the icons (0: the grid has none), +22 their
;  masks, +24 how many   +26 the cursor's cell, counted from the first
; (+0, +2, +14 and +18, +19 move on with the rows.)
p_gpar: dw 0
p_at:   dw 0                            ; the band at the run to draw
p_txt:  dw 0                            ; its characters
p_sb:   db 0                            ; its style
p_rn:   db 0                            ; its cells
p_ch:   db 0                            ; the cursor's character
p_grows: push ix
        ld ix,6
        add ix,sp
        ld l,(ix+0)
        ld h,(ix+1)
        ld (p_gpar),hl
        push hl
        pop ix                          ; IX = the parameters
        ld hl,(p_curb)
        ld a,(hl)
        ld (p_old),a
        ld a,(ix+16)
        call p_bank
        ld a,(ix+8)
        ld b,(ix+9)
        ld e,(ix+12)
        ld d,(ix+13)
        call p_rows
.row    ld l,(ix+0)
        ld h,(ix+1)
        ld (p_at),hl
        ld l,(ix+2)
        ld h,(ix+3)
        ld (p_txt),hl
        ld l,(ix+14)
        ld h,(ix+15)
        ld a,h
        or l
        jr nz,.runs
        call .base                      ; a plain grid: the row is one run
        xor a
        call p_kind
        ld b,(ix+4)
        call .draw
        jr .icons
.runs   ld c,(ix+4)                     ; C = the cells left of the row
.run    ld a,(hl)                       ; a run: the cells of one style
        ld d,a
        ld b,c
.len    inc hl
        dec c
        jr z,.got
        cp (hl)
        jr z,.len
.got    ld a,b
        sub c                           ; its cells: those left before it less those after
        push hl
        push bc
        ld (p_rn),a
        ld a,d
        ld (p_sb),a
        and 7
        jr z,.plain
        cp 5
        jr c,.pen
.plain  call .base
        jr .kind
.pen    call p_pen
.kind   ld a,(p_sb)
        and 16
        call p_kind
        ld hl,(p_at)
        push hl
        ld a,(p_rn)
        ld b,a
        call .draw
        pop hl
        ld a,(p_sb)
        and 8
        call nz,.under
        pop bc
        pop hl
        ld a,c
        or a
        jr nz,.run
.icons  ld a,(ix+20)
        or (ix+21)
        jr z,.cur
        ld a,(p_k)                      ; (whole rows only: the icons of one the band cuts are
        cp 7                            ; desk's own to clip)
        call z,p_gicons
.cur    ld a,(ix+19)
        or a
        jr nz,.adv
        call .base                      ; the cursor: its cell's character the other way round, in
        ld e,(ix+26)                    ; the row's plain pens
        ld d,0
        ld l,(ix+14)
        ld h,(ix+15)
        ld a,h
        or l
        jr z,.ck
        add hl,de
        ld a,(hl)
        and 16
.ck     call p_kind
        ld l,(ix+2)
        ld h,(ix+3)
        add hl,de
        ld a,(hl)
        xor #80
        ld hl,p_ch
        ld (hl),a
        ld (p_txt),hl
        ld l,(ix+0)
        ld h,(ix+1)
        add hl,de
        ld (p_at),hl
        ld b,1
        call .draw
.adv    dec (ix+18)                     ; the next row
        dec (ix+19)
        ld l,(ix+0)
        ld h,(ix+1)
        ld de,(p_step)
        add hl,de
        ld (ix+0),l
        ld (ix+1),h
        ld e,(ix+10)
        ld d,(ix+11)
        ld l,(ix+2)
        ld h,(ix+3)
        add hl,de
        ld (ix+2),l
        ld (ix+3),h
        ld l,(ix+14)
        ld h,(ix+15)
        ld a,h
        or l
        jr z,.nost
        add hl,de
        ld (ix+14),l
        ld (ix+15),h
.nost   dec (ix+6)
        jp nz,.row
        jp p_done
.base   ld a,(ix+18)                    ; the row's plain pens: the chosen row's if it is the one
        or a
        ld a,0
        jr nz,.b0
        ld a,5
.b0     jp p_pen
.draw   ld hl,(p_txt)                   ; B cells at p_at from p_txt, which both move on
        exx
        ld hl,(p_at)
        call p_run
        ld (p_at),hl
        exx
        ld (p_txt),hl
        ret
.under  ld a,(p_ulon)                   ; the run at HL underlined: its last row in its ink
        or a
        ret z
        ld de,(p_ul)
        add hl,de
        ld de,(p_db)
        ld a,e
        xor d
        ld (hl),a
        ld a,(p_rn)
        dec a
        ret z
        ld c,a
        ld b,0
        ld d,h
        ld e,l
        inc de
        ldir
        ret

; p_gicons - the icons of the row whose text is at params +2 (+20 icons, +22 their masks): icon k + 1 two
; cells wide over the glyphs (the last cell of the band: its first byte alone). (Its loop looked every cell
; up through the params, 60 microseconds each, 2.4 ms a row of a list that has icons: plan item 243.)
p_gicons:
        ld a,4
        call p_gw
        ld b,l                          ; the cells
        ld c,l
        ld a,2
        call p_gw                       ; the row's text
.cell   ld a,(hl)
        dec a
        cp 31
        jr c,.icon
.next   inc hl
        djnz .cell
        ret
.icon   push hl
        push bc
        ld l,a                          ; k
        ld a,b
        cp 2
        ld a,0
        rla                             ; 1: the last cell
        ld (p_i1),a
        ld a,c
        sub b
        ld c,a
        ld b,0                          ; BC = which cell
        ld h,b
        ld d,h
        ld e,l
        add hl,hl
        add hl,hl
        add hl,hl
        sbc hl,de                       ; k * 7
        ex de,hl
        ld a,12
        call p_gw
        ld a,l                          ; a line
        push af
        xor a
        call p_gw
        add hl,bc
        push hl                         ; where
        ld a,22
        call p_gw
        add hl,de
        ld b,h
        ld c,l                          ; its masks
        ld a,20
        call p_gw
        add hl,de
        add hl,de
        ex de,hl                        ; its data
        pop hl
        pop af
        call p_ic
        xor a
        ld (p_i1),a
        pop bc
        pop hl
        jr .next

; p_gw - A = an offset into grows' params -> HL = the word there
p_gw:   ld hl,(p_gpar)
        add a,l
        ld l,a
        adc a,h
        sub l
        ld h,a
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a
        ret
