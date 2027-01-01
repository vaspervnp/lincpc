;=============================================================================
; LinCPC kernel - routines of LOW that LOW's stored part has no room for
;
; They run in LOW (the bank of a program, or the screen, is in the window
; while they do), but LOW's 9216 stored bytes are full: they are assembled
; here, in what was left of a page before the code a plain 6128 gives to
; the pool (that code is pool before the boot's first line is written), and
; lowx_init (k1/boot.asm) copies them into
; LOW's data, where src/low/data.asm keeps room for each. So: relative jumps
; inside a routine only, calls to LOW's stored part as they are.
;=============================================================================
lowx_init:
        ld hl,fixn_src
        ld de,ld_fixn
        ld bc,FIXN_LEN
        ldir
        ld hl,stat_src
        ld de,lx_status
        ld bc,STAT_LEN
        ldir
        ret

; ld_fixn, the loader's (k1/exec.asm): a relocation table's bytes at IX, B of
; them (0: 256), HL = where the table has come to in the window, DE = what it
; adds, A = the part's bank, fx_lim = where a word may not start, its high byte
; at FIXN_LIM in the code too. out: HL further, CF=1 if a word lies outside the
; part. (A word at a time through ld_fix, two bank switches each, was a quarter
; of the time a program took to load: plan item 135. The limit is subtracted
; only for words in its last page: 40 microseconds a word for 63, item 243.)
fixn_src:
        ld c,a
        ld a,(cur_bank)
        push af
        ld a,c
        call bank_set
.l      ld a,(ix+0)
        inc ix
        ld c,a
        add a,l
        ld l,a
        jr nc,.n
        inc h
.n      inc c
        jr z,.s                         ; 255: further, and no word yet
        ld a,h
.lim    cp 0
        jr nc,.near
.w      ld a,(hl)
        add a,e
        ld (hl),a
        inc hl
        ld a,(hl)
        adc a,d
        ld (hl),a
        inc hl
.s      djnz .l
        or a
.out    pop bc                          ; B = the bank that was there
        push af
        ld a,b
        call bank_set
        pop af
        ret
.near   scf
        jr nz,.out                      ; beyond that page
        ld a,(fx_lim)
        sbc a,l
        jr nc,.w
        jr .out
FIXN_LEN        equ $-fixn_src
FIXN_LIM        equ fixn_src.lim+1-fixn_src
        assert FIXN_LEN <= 58, "ld_fixn is larger than its place in LOW"

; lx_status, term_scroll's: the full screen console has scrolled by a text line
; (scr_off is the new offset), and the status bar is to be on the new row 0.
; Its picture is copied from where it was, 80 bytes before, a scanline at a
; time; only where it or its new place lies across the seam of the hardware
; scroll (one line in twelve) is it drawn again. (status_draw for every line
; scrolled, 80 glyphs with the screen mapped for each, was 25 ms of the 58 a
; line of text took: plan item 137.)
stat_src:
        ld hl,(scr_off)
        ld de,-80
        add hl,de                       ; where the bar was
        jr nc,.slow                     ; (before the seam)
        ld a,h
        cp 7
        jr c,.ok                        ; its new place ends at 2048 or before:
        ld a,l                          ; it was at 1888 at most
        cp 97
        jr nc,.slow
.ok     ld a,(scr_hi)
        or h
        ld h,a                          ; HL = from
        ld d,a
        ld a,l
        add a,80
        ld e,a
        jr nc,.n
        inc d                           ; DE = to
.n      call scr_map
        ld a,8
.s      push af
        push hl
        push de
        ld bc,80
        ldir
        pop de
        pop hl
        ld a,h
        add a,8
        ld h,a
        ld a,d
        add a,8
        ld d,a
        pop af
        dec a
        jr nz,.s
        jp scr_unmap
.slow   jp status_draw
STAT_LEN        equ $-stat_src
        assert STAT_LEN <= 70, "lx_status is larger than its place in LOW"
