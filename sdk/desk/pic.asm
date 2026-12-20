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
        jp p_show                       ; +0 show(bank, from, at, w, h): the picture to the screen
        jp p_put                        ; +3 put(bank, at, from, w, h): memory (HIGH) to the picture
        jp p_fill                       ; +6 fill(bank, at, byte, w, h): a rectangle of the picture
        jp p_move                       ; +9 move(at, from, w, h, back): screen to screen
        jp p_get                        ; +12 get(bank, from, to, n, 0): n bytes of a bank to memory;
                                        ;   get(bank, from, to, n + 256 * s, h): h lines of n, the
                                        ;   bank's p_strd apart, to lines s apart
        jp p_text                       ; +15 text(at, s, n + 256 * r0, bw + 256 * r1, tab): glyphs
p_bset: dw 0                            ; +18 the address of bank_set (desk fills it in)
p_curb: dw 0                            ; +20 that of cur_bank
p_scr:  db 0                            ; +22 the screen's bank byte
p_strd: dw 160                          ; +23 the picture's line, in bytes
p_font: dw 0                            ; +25 the 4x8 font (desk's font4)
        jp p_copy                       ; +27 copy(bank + 256 * bank2, from, to, w, h): bank to bank
        jp p_ctext                      ; +30 ctext(at, s, n + 256 * r0, bw + 256 * r1, tab): text, cached
p_gc:   dw 0                            ; +33 the glyphs' bytes for the grids' pens (desk's g_gcache)
        jp p_ctl                        ; +35 ctl(s, n): 1 if one of the n bytes is 1-31 (an icon), else 0
        jp p_pens                       ; +38 pens(tab, fg, bg): the 16 bytes of a glyph's 4 pixels in them
        jp p_btext                      ; +41 btext(at, s, n + 256 * rows, line + 256 * r0, tab): ASCII
                                        ;   glyphs of the 4x8 font -> how many characters it drew
        jp p_col                        ; +44 col(at, h, keep + 256 * set, line): a byte of h lines
        jp p_icon                       ; +47 icon(at, data, mask, line): an icon's 7 rows of 2 bytes
        jp p_bshow                      ; +50 bshow(at, from, w, h, line): the band (HIGH) straight to the screen
        jp p_grows                      ; +53 grows(params): whole rows of a plain grid (see p_grows)
        jp p_gtext                      ; +56 gtext(at, s, n + 256 * r0, bw + 256 * r1, tab): as text, of
                                        ;   Greek letters (cells of 32 + the letter, font glyphs 95 on)
        jp p_gcells                     ; +59 gcells(cells, styles, utf8, room): a styled grid's text
                                        ;   from UTF-8 -> how many cells
        jp p_skip                       ; +62 skip(utf8, n): n characters on -> bytes + 256 * characters
p_old:  db 0
p_w:    dw 0
p_src:  dw 0
p_dst:  dw 0
p_lbuf: ds 160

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

p_show: push ix
        ld ix,6
        add ix,sp
        call p_args
        ld l,(ix+2)
        ld h,(ix+3)
        ld (p_src),hl
        ld l,(ix+4)
        ld h,(ix+5)
        ld (p_dst),hl
        ld b,(ix+8)
.line   push bc
        ld a,(ix+0)
        call p_bank
        ld hl,(p_src)
        ld de,p_lbuf
        ld bc,(p_w)
        ldir
        ld a,(p_scr)
        call p_bank
        ld hl,p_lbuf
        ld de,(p_dst)
        ld bc,(p_w)
        ldir
        ld hl,(p_src)
        ld de,(p_strd)
        add hl,de
        ld (p_src),hl
        ld hl,(p_dst)
        call p_next
        ld (p_dst),hl
        pop bc
        djnz .line
p_done: ld a,(p_old)
        call p_bank
        pop ix
        ret

p_put:  push ix
        ld ix,6
        add ix,sp
        call p_args
        ld a,(ix+0)
        call p_bank
        ld e,(ix+2)
        ld d,(ix+3)
        ld l,(ix+4)
        ld h,(ix+5)
        ld b,(ix+8)
.line   push bc
        push de
        ld bc,(p_w)
        ldir
        pop de
        ex de,hl
        ld bc,(p_strd)
        add hl,bc
        ex de,hl
        pop bc
        djnz .line
        jr p_done

p_fill: push ix
        ld ix,6
        add ix,sp
        call p_args
        ld a,(ix+0)
        call p_bank
        ld l,(ix+2)
        ld h,(ix+3)
        ld b,(ix+8)
.line   push bc
        push hl
        ld a,(ix+4)
        ld (hl),a
        ld bc,(p_w)
        dec bc
        ld a,b
        or c
        jr z,.one
        ld d,h
        ld e,l
        inc de
        ldir
.one    pop hl
        ld bc,(p_strd)
        add hl,bc
        pop bc
        djnz .line
        jr p_done

; move(at, from, w, h, back): back = 0 top line first, each line forwards (what moves up or
; left); back = 1 the bottom line first, each line backwards (what moves down or right)
p_move: push ix
        ld ix,6
        add ix,sp
        ld hl,(p_curb)
        ld a,(hl)
        ld (p_old),a
        ld a,(ix+4)
        ld (p_w),a
        xor a
        ld (p_w+1),a
        ld a,(p_scr)
        call p_bank
        ld l,(ix+0)
        ld h,(ix+1)
        ld (p_dst),hl
        ld l,(ix+2)
        ld h,(ix+3)
        ld (p_src),hl
        ld a,(ix+8)
        or a
        jr nz,p_back
        ld b,(ix+6)
.line   push bc
        ld hl,(p_src)
        ld de,(p_dst)
        ld bc,(p_w)
        ldir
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

; copy(bank + 256 * bank2, from, to, w, h): h lines of w bytes (1-160), p_strd apart, from a place
; in one bank to a place in another (or the same: lines moving up, the top line first), each line
; through p_lbuf. A grid that scrolls moves its pixels so in the pictures, and draws only the
; rows that came in.
p_copy: push ix
        ld ix,6
        add ix,sp
        call p_args
        ld b,(ix+8)
.line   push bc
        ld a,(ix+0)
        call p_bank
        ld l,(ix+2)
        ld h,(ix+3)
        ld de,p_lbuf
        ld bc,(p_w)
        ldir
        ld a,(ix+1)
        call p_bank
        ld hl,p_lbuf
        ld e,(ix+4)
        ld d,(ix+5)
        ld bc,(p_w)
        ldir
        ld de,(p_strd)                  ; both a line on (in the arguments: the caller
        ld l,(ix+2)                     ; removes them as they are)
        ld h,(ix+3)
        add hl,de
        ld (ix+2),l
        ld (ix+3),h
        ld l,(ix+4)
        ld h,(ix+5)
        add hl,de
        ld (ix+4),l
        ld (ix+5),h
        pop bc
        djnz .line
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
        ldir
        jp p_done
.rect   ld b,a                          ; a rectangle: a window's picture into a band
.line   push bc
        push hl
        push de
        ld bc,(p_w)
        ldir
        pop hl
        ld c,(ix+7)
        ld b,0
        add hl,bc
        ex de,hl
        pop hl
        ld bc,(p_strd)
        add hl,bc
        pop bc
        djnz .line
        jp p_done

; ctext(at, s, n + 256 * r0, bw + 256 * r1, tab): text, with the characters without bit 7 taken
; from p_gc, where desk keeps the 7 bytes of each of the 95 glyphs as tab draws them: a byte
; copied a line instead of a row of the font turned into pixels (about 4 times as fast). The
; others (inverse video) go the way of text. Only for the tab the cache was made from.
p_ctext: push ix
        ld ix,6
        add ix,sp
        ld a,(ix+4)
        or a
        jp z,.end
        ld a,(ix+5)                     ; All seven rows of plain characters (a row of a grid drawn
        or a                            ; again: nearly every call): the cell, the line's length and
        jp nz,.char                     ; the text stay in registers, HL BC and HL' B'. With them in
        ld a,(ix+7)                     ; the arguments (IX) a character took 200 microseconds, of
        cp 7                            ; which 60 are its seven bytes; now 125 (plan item 127).
        jp nz,.char
        ld l,(ix+0)
        ld h,(ix+1)
        ld c,(ix+6)
        ld b,0
        exx
        ld l,(ix+2)
        ld h,(ix+3)
        ld b,(ix+4)
.fc     ld a,(hl)
        bit 7,a
        jr nz,.fslow
        inc hl
        exx
        sub 32
        jp z,.fsp
        jr nc,.f1
        xor a
.f1     cp 95
        jr c,.f2
        xor a
.f2     push hl
        ld l,a
        ld h,0
        ld e,l
        ld d,h
        add hl,hl
        add hl,hl
        add hl,hl
        sbc hl,de                       ; * 7 (no carry from the ADDs)
        ld de,(p_gc)
        add hl,de
        ex de,hl
        pop hl
        push hl
        ld a,(de)
        inc de
        ld (hl),a
        add hl,bc
        ld a,(de)
        inc de
        ld (hl),a
        add hl,bc
        ld a,(de)
        inc de
        ld (hl),a
        add hl,bc
        ld a,(de)
        inc de
        ld (hl),a
        add hl,bc
        ld a,(de)
        inc de
        ld (hl),a
        add hl,bc
        ld a,(de)
        inc de
        ld (hl),a
        add hl,bc
        ld a,(de)
        ld (hl),a
        pop hl
        inc hl
        exx
        djnz .fc
        pop ix
        ret
.fsp    push hl                         ; a space, a third or more of most rows (a terminal's 80
        ld de,(p_gc)                    ; columns, a text's short lines): its seven bytes are one
        ld a,(de)                       ; byte, stored without looking the glyph up (plan item 131:
        ld (hl),a                       ; 125 microseconds a character, a space now 50)
        add hl,bc
        ld (hl),a
        add hl,bc
        ld (hl),a
        add hl,bc
        ld (hl),a
        add hl,bc
        ld (hl),a
        add hl,bc
        ld (hl),a
        add hl,bc
        ld (hl),a
        pop hl
        inc hl
        exx
        djnz .fc
        pop ix
        ret
.fslow  ld (ix+2),l                     ; one in inverse video: the rest the slow way
        ld (ix+3),h
        ld (ix+4),b
        exx
        ld (ix+0),l
        ld (ix+1),h
.char   ld l,(ix+2)                     ; the character
        ld h,(ix+3)
        ld a,(hl)
        inc hl
        ld (ix+2),l
        ld (ix+3),h
        bit 7,a
        jr nz,.slow
        sub 32
        jr nc,.ok
        xor a                           ; (a control character: a space)
.ok     cp 95
        jr c,.in
        xor a
.in     ld l,a
        ld h,0
        ld e,l
        ld d,h
        add hl,hl
        add hl,hl
        add hl,hl
        or a
        sbc hl,de                       ; * 7
        ld de,(p_gc)
        add hl,de
        ld e,(ix+5)                     ; r0
        ld d,0
        add hl,de
        ex de,hl                        ; DE = its bytes from row r0
        ld l,(ix+0)
        ld h,(ix+1)
        ld c,(ix+6)
        ld b,0                          ; BC = a line of the band
        ld a,(ix+7)
        sub (ix+5)
        jr z,.next
        jr c,.next
        cp 7
        jr nz,.row
        ld a,(de)                       ; all seven (most of the time): straight through
        inc de
        ld (hl),a
        add hl,bc
        ld a,(de)
        inc de
        ld (hl),a
        add hl,bc
        ld a,(de)
        inc de
        ld (hl),a
        add hl,bc
        ld a,(de)
        inc de
        ld (hl),a
        add hl,bc
        ld a,(de)
        inc de
        ld (hl),a
        add hl,bc
        ld a,(de)
        inc de
        ld (hl),a
        add hl,bc
        ld a,(de)
        ld (hl),a
        jr .next
.row    push af
        ld a,(de)
        inc de
        ld (hl),a
        add hl,bc
        pop af
        dec a
        jr nz,.row
.next   ld l,(ix+0)                     ; the next cell
        ld h,(ix+1)
        inc hl
        ld (ix+0),l
        ld (ix+1),h
        dec (ix+4)
        jp nz,.char
.end    pop ix
        ret
.slow   ld c,(ix+8)                     ; inverse: the second half of tab, the font's rows
        ld b,(ix+9)
        ld hl,8
        add hl,bc
        ld b,h
        ld c,l
        and #7F
        sub 32
        jr nc,.sok
        xor a
.sok    cp 95
        jr c,.sin
        xor a
.sin    ld l,a
        ld h,0
        add hl,hl
        add hl,hl
        add hl,hl
        ld de,(p_font)
        add hl,de
        ld e,(ix+5)
        ld d,0
        add hl,de
        inc hl                          ; (row 0 of the font is not drawn)
        ex de,hl
        ld l,(ix+0)
        ld h,(ix+1)
        ld a,(ix+7)
        sub (ix+5)
        jr z,.next
        jr c,.next
.srow   push af
        push bc
        ld a,(de)
        inc de
        rlca                            ; bits 7-5 -> 2-0
        rlca
        rlca
        and 7
        add a,c
        ld c,a
        jr nc,.snc
        inc b
.snc    ld a,(bc)
        ld (hl),a
        ld c,(ix+6)
        ld b,0
        add hl,bc
        pop bc
        pop af
        dec a
        jr nz,.srow
        jr .next

; text(at, s, n + 256 * r0, bw + 256 * r1, tab): n characters of s as glyphs of a grid, 4x7 a
; cell: the glyph's rows 1-7, one pixel to the right (its first pixel is the cell's space), into
; a band of bw bytes a line at `at`, which is the place of the glyphs' row r0; rows r0 to r1-1 of
; 0-6 are drawn (the band may hold only part of a line of text). tab: 16 bytes, 8 for the pixels
; of a character and 8 for one in inverse video (bit 7 of the character).
; p_gtext - the same for cells of Greek letters (plan item 128: the loop of C took 3 ms a letter, a
; row of Greek 175 ms): the cell is 32 + the letter (0-56), its glyph 95 + the letter, another
; cell U+03A2's dot (17)
p_gtext: ld a,95
        ld hl,17 * 256 + 57
        jr p_text.set
p_text: xor a
        ld hl,95                        ; (a cell outside: a space)
.set    ld (.base + 1),a
        ld a,l
        ld (.lim + 1),a
        ld a,h
        ld (.def + 1),a
        push ix
        ld ix,6
        add ix,sp
        ld a,(ix+4)
        or a
        jp z,.end
.char   ld l,(ix+2)                     ; the character
        ld h,(ix+3)
        ld a,(hl)
        inc hl
        ld (ix+2),l
        ld (ix+3),h
        ld c,(ix+8)                     ; its table: inverse for bit 7
        ld b,(ix+9)
        bit 7,a
        jr z,.norm
        ld hl,8
        add hl,bc
        ld b,h
        ld c,l
.norm   and #7F
        sub 32
        jr c,.def                       ; (a control character: a space)
.lim    cp 95
        jr c,.base
.def    ld a,0
.base   add a,0
        ld l,a
        ld h,0
        add hl,hl
        add hl,hl
        add hl,hl
        ld de,(p_font)
        add hl,de
        ld e,(ix+5)                     ; r0
        ld d,0
        add hl,de
        inc hl                          ; (row 0 of the font is not drawn)
        ex de,hl                        ; DE = the glyph's row
        ld a,(ix+7)                     ; r1 - r0 rows
        sub (ix+5)
        jr z,.next
        jr c,.next
        push bc                         ; the row loop keeps the table in BC' and the band in HL'
        exx                             ; (plan item 128: with both on the stack and the line's
        pop bc                          ; length through IX a row was 161 T-states, now 115)
        ld l,(ix+0)
        ld h,(ix+1)
        exx
        ld b,a
        ld c,(ix+6)                     ; the band's line
.row    ld a,(de)
        inc de
        rlca                            ; bits 7-5 -> 2-0
        rlca
        rlca
        and 7
        exx
        add a,c
        ld e,a
        adc a,b
        sub e
        ld d,a
        ld a,(de)
        ld (hl),a
        exx
        ld a,c
        exx
        add a,l                         ; the next line of the band
        ld l,a
        jr nc,.nc
        inc h
.nc     exx
        djnz .row
.next   ld l,(ix+0)
        ld h,(ix+1)
        inc hl
        ld (ix+0),l
        ld (ix+1),h
        dec (ix+4)
        jp nz,.char
.end    pop ix
        ret

; p_ctl - whether n bytes at s hold an icon's character (1-31): desk looks at each row of text a
; program sends to a grid, and a loop of C a byte at a time took milliseconds a row
p_ctl:  push ix
        ld ix,6
        add ix,sp
        ld l,(ix+0)
        ld h,(ix+1)
        ld c,(ix+2)
        ld b,(ix+3)
.loop   ld a,b
        or c
        jr z,.no
        ld a,(hl)
        dec a
        cp 31
        jr c,.yes
        inc hl
        dec bc
        jr .loop
.yes    ld hl,1
        pop ix
        ret
.no     ld hl,0
        pop ix
        ret

; p_pens - pens(tab, fg, bg): tab's byte m (the font's 4 pixels as bits 3-0) in pen fg where a bit is
; set and bg where it is not, as Mode 1 has them (pen bit 0 the high nibble, bit 1 the low one)
p_pens: push ix
        ld ix,6
        add ix,sp
        ld l,(ix+0)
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
        jr z,.end
        ld l,(ix+2)
        ld h,(ix+3)
        ld a,(hl)
        cp 32
        jr c,.end
        inc hl
        cp 127
        jr c,.asc
        call p_grk                      ; a Greek letter of UTF-8 (two bytes): its glyph, after ASCII's
        jr c,.end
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
.row    push bc
        push hl
        ld a,(de)
        inc de
        rrca
        rrca
        rrca
        rrca
        and 15
        ld l,(ix+8)
        ld h,(ix+9)
        add a,l
        ld l,a
        adc a,h
        sub l
        ld h,a
        ld a,(hl)                       ; tab's byte
        pop hl
        ld (hl),a
        ld c,(ix+6)
        ld b,0
        add hl,bc
        pop bc
        djnz .row
        ld l,(ix+0)                     ; the next cell
        ld h,(ix+1)
        inc hl
        ld (ix+0),l
        ld (ix+1),h
        dec (ix+4)
        pop bc
        inc c
        jr .char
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

; p_gcells - gcells(cells, styles, utf8, room): the text of a styled grid's row from UTF-8, a cell a
; character: ASCII as it is with style 0, a Greek letter 32 + it with style 16 (desk's GA_GREEK),
; any other character a ? -> how many cells. (In C, with u8next and greek a character at a time:
; 1.3 ms a letter.)
p_gcells: push ix
        ld ix,6
        add ix,sp
        ld e,(ix+0)
        ld d,(ix+1)
        ld l,(ix+2)
        ld h,(ix+3)
        push hl
        exx
        pop hl                          ; HL' = the styles
        exx
        ld l,(ix+4)
        ld h,(ix+5)
        ld b,(ix+6)
        ld c,0
        inc b
        dec b
        jr z,.end
.char   ld a,(hl)
        or a
        jr z,.end
        inc hl
        cp 128
        jr c,.plain
        cp #E0
        jr nc,.three
        ld (ix+7),a                     ; (the first byte, kept in the argument's high byte)
        call p_grk
        jr c,.two
        inc hl
        add a,32
        ld (de),a
        ld a,16
        jr .sty
.two    ld a,(ix+7)                     ; two bytes of another character: both are passed; a byte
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
        jr .q
.q      ld a,"?"
.plain  ld (de),a
        xor a
.sty    exx
        ld (hl),a
        inc hl
        exx
        inc de
        inc c
        djnz .char
.end    ld l,c
        ld h,0
        pop ix
        ret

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
        ld a,(ix+2)
        or a
        jr z,.end
.line   push af
        ld a,(hl)
        and e
        or d
        ld (hl),a
        add hl,bc
        pop af
        dec a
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
        ld b,(ix+5)                     ; BC = the mask
        ld a,7
.row    push af
        ld a,(bc)
        cpl
        and (hl)
        ex de,hl
        or (hl)
        ex de,hl
        ld (hl),a
        inc hl
        inc bc
        inc de
        ld a,(bc)
        cpl
        and (hl)
        ex de,hl
        or (hl)
        ex de,hl
        ld (hl),a
        inc bc
        inc de
        push de
        ld e,(ix+6)
        ld d,(ix+7)
        dec de
        add hl,de                       ; (the next line, back the cell's second byte)
        pop de
        pop af
        dec a
        jr nz,.row
        pop ix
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
        ld b,(ix+6)
.line   push bc
        push hl
        ex de,hl
        ld hl,(p_src)
        ld bc,(p_w)
        ldir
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

; p_grows - grows(params): rows of a plain grid, all of each in the band, each read from the text
; bank (p_get) and drawn (p_ctext): what desk's draw_grid did a row at a time in C. params, words:
; +0 the band at the first row, +2 the text bank's address of its text, +4 the cells, +6 the rows,
; +8 the band from row to row (7 lines), +10 the text from row to row, +12 a line of the band,
; +14 tab (g_gtab), +16 the text bank, +18 a buffer of a row
p_gpar: dw 0
p_grows: push ix
        ld ix,6
        add ix,sp
        ld l,(ix+0)
        ld h,(ix+1)
        ld (p_gpar),hl
.row    ld a,6
        call p_gw
        ld a,h
        or l
        jp z,.end
        ld hl,0                         ; get(bank, from, to, n, 0)
        push hl
        ld a,4
        call p_gw
        push hl
        ld a,18
        call p_gw
        push hl
        ld a,2
        call p_gw
        push hl
        ld a,16
        call p_gw
        push hl
        push hl                         ; (where desk_call's address would be)
        call p_get
        ld hl,12
        add hl,sp
        ld sp,hl
        ld a,14                         ; ctext(at, s, n, bw + 256 * 7, tab)
        call p_gw
        push hl
        ld a,12
        call p_gw
        ld h,7
        push hl
        ld a,4
        call p_gw
        ld h,0
        push hl
        ld a,18
        call p_gw
        push hl
        ld a,0
        call p_gw
        push hl
        push hl
        call p_ctext
        ld hl,12
        add hl,sp
        ld sp,hl
        ld a,20                         ; a grid with icons (Files): characters 1-31 of the row
        call p_gw
        ld a,h
        or l
        call nz,p_gicons
        ld hl,(p_gpar)                  ; the next row: the band, the text, one row less
        ld e,(hl)
        inc hl
        ld d,(hl)
        push hl
        ld a,8
        call p_gw
        add hl,de
        ex de,hl
        pop hl
        ld (hl),d
        dec hl
        ld (hl),e
        inc hl
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        push hl
        ld a,10
        call p_gw
        add hl,de
        ex de,hl
        pop hl
        ld (hl),d
        dec hl
        ld (hl),e
        ld a,6
        call p_gw
        dec hl
        ex de,hl
        ld hl,(p_gpar)
        ld bc,6
        add hl,bc
        ld (hl),e
        inc hl
        ld (hl),d
        jp .row
.end    pop ix
        ret

; p_gicons - the icons of the row in the buffer (params +20 icons, +22 their masks, +24 how many):
; icon k + 1 two cells wide over the glyphs (the last cell of the band: its first byte alone)
p_gn:   db 0                            ; the cells
p_gcell: db 0                           ; this one
p_gicons:
        ld a,4
        call p_gw
        ld a,l
        ld (p_gn),a
        xor a
        ld (p_gcell),a
.cell   ld a,18
        call p_gw                       ; the row's text
        ld a,(p_gcell)
        ld e,a
        ld d,0
        add hl,de
        ld a,(hl)
        or a
        jr z,.next
        cp 32
        jr nc,.next
        dec a
        ld e,a                          ; k
        ld a,24
        call p_gw
        ld a,e
        cp l
        jr nc,.next
        ld l,e                          ; DE = k * 14
        ld h,0
        add hl,hl
        ld d,h
        ld e,l
        add hl,hl
        add hl,hl
        add hl,hl
        or a
        sbc hl,de
        ex de,hl
        ld a,12                         ; icon(at, data, mask, line)
        call p_gw
        push hl
        ld a,22
        call p_gw
        add hl,de
        push hl
        ld a,20
        call p_gw
        add hl,de
        push hl
        ld a,0
        call p_gw
        ld a,(p_gcell)
        ld e,a
        ld d,0
        add hl,de
        push hl
        push hl                         ; (where desk_call's address would be)
        ld a,(p_gcell)
        inc a
        ld hl,p_gn
        cp (hl)
        jr nc,.one
        call p_icon
        jr .done
.one    call p_icon1
.done   ld hl,10
        add hl,sp
        ld sp,hl
.next   ld hl,p_gcell
        inc (hl)
        ld a,(hl)
        ld hl,p_gn
        cp (hl)
        jr c,.cell
        ret

; p_icon1 - icon1(at, data, mask, line): an icon's first column only (the band ends after it)
p_icon1: push ix
        ld ix,6
        add ix,sp
        ld l,(ix+0)
        ld h,(ix+1)
        ld e,(ix+2)
        ld d,(ix+3)
        ld c,(ix+4)
        ld b,(ix+5)
        ld a,7
.row    push af
        ld a,(bc)
        cpl
        and (hl)
        ex de,hl
        or (hl)
        ex de,hl
        ld (hl),a
        inc bc
        inc bc
        inc de
        inc de
        push de
        ld e,(ix+6)
        ld d,(ix+7)
        add hl,de
        pop de
        pop af
        dec a
        jr nz,.row
        pop ix
        ret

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
