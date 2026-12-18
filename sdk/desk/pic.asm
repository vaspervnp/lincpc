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
p_text: push ix
        ld ix,6
        add ix,sp
        ld a,(ix+4)
        or a
        jr z,.end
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
        jr nc,.ok
        xor a                           ; (a control character: a space)
.ok     cp 95
        jr c,.in
        xor a
.in     ld l,a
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
        ld l,(ix+0)
        ld h,(ix+1)
        push hl
        ld a,(ix+7)                     ; r1 - r0 rows
        sub (ix+5)
        jr z,.next
        jr c,.next
.row    push af
        push bc
        ld a,(de)
        inc de
        rlca                            ; bits 7-5 -> 2-0
        rlca
        rlca
        and 7
        add a,c
        ld c,a
        jr nc,.nc
        inc b
.nc     ld a,(bc)
        ld (hl),a
        ld c,(ix+6)                     ; the next line of the band
        ld b,0
        add hl,bc
        pop bc
        pop af
        dec a
        jr nz,.row
.next   pop hl
        inc hl
        ld (ix+0),l
        ld (ix+1),h
        dec (ix+4)
        jr nz,.char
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
