;=============================================================================
; LinCPC - Mode 2 screen and terminal layer (LOW)
;
; A "terminal" is a virtual console (tty1-6, 80x24 below the status bar) or
; a window (pts0-7). Each owns a far block in a data bank:
;       +0   64 byte raw input ring
;       +64  64 byte canonical line buffer
;       +127 the row of the cells the terminal's first row is in (t_row: a ring)
;       +128 w*h character cells (bit 7 = inverse video)
;       +128+w*h  w*h second bytes, once a language is on (lang.asm)
; Output always updates the cells; it also draws when the terminal may paint
; the screen (TF_VISIBLE). Background consoles therefore keep running and
; buffering, and a switch repaints from the cells.
;
; All screen and terminal state is only touched in kernel mode (system calls
; and the bottom half), which the non-preemptible kernel serialises: this is
; the critical section that keeps concurrent writers from tearing the screen.
;=============================================================================

; scr_addr - D = row, E = column -> HL = address of the top scanline byte.
; Honours the hardware scroll offset. Preserves BC, DE.
scr_addr:
        push de
        ld l,d
        ld h,0
        ld e,l
        ld d,h
        add hl,hl
        add hl,hl
        add hl,de                       ; row * 5
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,hl                       ; * 16
        pop de
        push de
        ld d,0
        add hl,de
        ld de,(scr_off)
        add hl,de
        ld a,h
        and 7
        ld h,a
        ld a,(scr_hi)
        or h
        ld h,a
        pop de
        ret

; The screen is base RAM page 3 at #C000, always there, or (with a RAM
; expansion: scr_move) base RAM page 1, which the CPU reaches only through
; the window. scr_map puts it there for a write, scr_unmap puts back what
; was there. They keep BC, DE and HL; they do not nest. Only the code below,
; in LOW, writes the screen, so banked code (the window manager) calls it.
scr_map:
        ld a,(scr_bank)
        or a
        ret z
        ld a,(cur_bank)
        ld (scr_old),a
        ld a,(scr_bank)
        jp bank_set
scr_unmap:
        ld a,(scr_bank)
        or a
        ret z
        ld a,(scr_old)
        jp bank_set

; scr_move - the screen to base RAM page 1, and HIGH up to #FEFF: process
; memory gets 127 pages instead of 64. kinit calls it on a CPC with a RAM
; expansion, once base page 1 is out of the page pool. The old screen,
; now process memory, is cleared; scr_clear_all then shows the new one.
scr_move:
        ld a,WIN_BASE >> 8
        ld (scr_hi),a
        ld a,BANK_BASE
        ld (scr_bank),a
        ld a,HIGH_MAXPG
        ld (high_npg),a
        ld hl,#C000
        ld de,#C001
        ld bc,HIGH_BASE+HIGH_MAXPG*256-#C000-1
        ld (hl),0
        ldir
        ret

; draw_lg - the glyph in lg_glyph (a language's: lang.asm) at screen HL, A bit 7 = inverse
draw_lg:
        ex de,hl
        ld hl,lg_glyph
        jr dg_draw
; draw_glyph - A = character (bit 7 = inverse), HL = screen address
draw_glyph:
        ex de,hl
        push af
        and #7F
        ld l,a
        ld h,0
        add hl,hl
        add hl,hl
        add hl,hl
        ld a,h
        add a,FONT_BASE >> 8
        ld h,a
        pop af
dg_draw:
        ld c,0
        or a
        jp p,.pos
        dec c
.pos    call scr_map
        ld b,8
.row    ld a,(hl)
        xor c
        ld (de),a
        inc hl
        ld a,d
        add a,8
        ld d,a
        djnz .row
        jp scr_unmap

; scr_fill_cells - D = row, E = column, B = cells, C = fill byte.
; Wrap safe (works across the hardware scroll seam).
scr_fill_cells:
        call scr_addr
        call scr_map
.col    ld d,h
repeat 8
        ld (hl),c
        ld a,h
        add a,8
        ld h,a
rend
        ld h,d
        inc hl
        res 3,h
        djnz .col
        jp scr_unmap

; scr_clear_all - blank the whole screen and reset the scroll offset
scr_clear_all:
        ld hl,0
        ld (scr_off),hl
        call crtc_set_off
; scr_wipe - blank all 16K of the screen (the scroll offset stays)
scr_wipe:
        call scr_map
        ld a,(scr_hi)
        ld h,a
        ld l,0
        ld d,a
        ld e,1
        ld bc,#3FFF
        ld (hl),l
        ldir
        jp scr_unmap

crtc_set_off:
        ld hl,(scr_off)
; crtc_set_hl - the picture starts at HL (a byte offset, 0-2047, even)
crtc_set_hl:
        srl h
        rr l
        ld bc,#BC0C
        out (c),c
        ld a,(scr_hi)
        rrca
        rrca                            ; #C000: #30, #4000: #10
        or h
        inc b
        out (c),a
        ld bc,#BC0D
        out (c),c
        inc b
        out (c),l
        ret

; status_draw - paint the 80 column status bar (row 0, inverse)
status_draw:
        ld hl,(lg_tag)                  ; the keyboard's language, if not English
        ld (status_line+58),hl
        ld hl,status_line
        ld de,0
        ld b,80
.loop   push bc
        push hl
        push de
        ld a,(hl)
        or #80
        push af
        call scr_addr
        pop af
        call draw_glyph
        pop de
        pop hl
        pop bc
        inc hl
        inc e
        djnz .loop
        ret

;-----------------------------------------------------------------------------
; terminal bookkeeping
;-----------------------------------------------------------------------------
; term_ix - A = terminal number -> IX. Preserves BC, DE, HL.
term_ix:
        push hl
        push de
        ld l,a
        ld h,0
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,hl
        ld de,terms
        add hl,de
        push hl
        pop ix
        pop de
        pop hl
        ret

tmap:   ld a,(cur_bank)
        ld (tmap_old),a
        ld a,(ix+T_BANK)
        jp bank_set
tunmap: ld a,(tmap_old)
        jp bank_set

; t_cells - HL = address of the first cell (block must be mapped)
t_cells:
        ld l,(ix+T_BUF)
        ld h,(ix+T_BUF+1)
        ld de,TB_CELLS
        add hl,de
        ret

; t_row - A = a row of terminal IX -> HL = its first cell (block mapped). The rows are a
; ring: the byte before the cells (the far block's 128th) says in which of them the
; terminal's first row is, and a scroll moves that on instead of moving every row up (1840
; bytes for a line scrolled on a console: plan item 140). Keeps C.
t_row:  call t_cells
        dec hl
        add a,(hl)
        inc hl
        cp (ix+T_H)
        jr c,.in
        sub (ix+T_H)
.in     or a
        ret z
        ld b,a
        ld e,(ix+T_W)
        ld d,0
.mul    add hl,de
        djnz .mul
        ret

; t_setcp - recompute the cell pointer from the cursor position
t_setcp:
        ld a,(ix+T_Y)
        call t_row
        ld e,(ix+T_X)
        ld d,0
        add hl,de
        ld (ix+T_CP),l
        ld (ix+T_CP+1),h
        ret

; t_scrpos - D,E = screen row, column of the cursor
t_scrpos:
        ld a,(ix+T_SY)
        add a,(ix+T_Y)
        ld d,a
        ld a,(ix+T_SX)
        add a,(ix+T_X)
        ld e,a
        ret

cur_toggle:
        call t_scrpos
        jp scr_xor_cell
cur_hide:
        bit TF_CURDRAWN,(ix+T_FLAGS)
        ret z
        res TF_CURDRAWN,(ix+T_FLAGS)
        jr cur_toggle
cur_show:
        ld a,(ix+T_FLAGS)
        and (1<<TF_VISIBLE)|(1<<TF_CURSOR)|(1<<TF_CURDRAWN)
        cp (1<<TF_VISIBLE)|(1<<TF_CURSOR)
        ret nz
        set TF_CURDRAWN,(ix+T_FLAGS)
        jr cur_toggle

;-----------------------------------------------------------------------------
; term_out - write BC bytes at HL (kernel memory) to terminal IX
;-----------------------------------------------------------------------------
term_out:
        ld a,b
        or c
        ret z
        bit 7,(ix+T_DESK)
        jp nz,rt_out
        call tmap
        push hl
        push bc
        call ptr_hide
        call cur_hide
        pop bc
        pop hl
.loop   ld a,(ix+T_ESC)               ; printable bytes, outside an escape sequence: a run at once
        or a
        jr nz,.one
        ld a,(hl)
        cp 32
        jr c,.one
        ld a,h                          ; (not bytes in the window, where the screen may go)
        and #C0
        cp #40
        jr z,.one
        call t_run
        jr c,.one
        ld a,b
        or c
        jr nz,.loop
        jr .end
.one    ld a,(hl)
        inc hl
        push hl
        push bc
        call tputc
        pop bc
        pop hl
        dec bc
        ld a,b
        or c
        jr nz,.loop
.end    bit TF_VISIBLE,(ix+T_FLAGS)
        jr nz,.vis
        set TF_DIRTY,(ix+T_FLAGS)       ; hidden window: repaint later
        ld a,(ix+T_DESK)
        or a
        jr z,.vis
        ld a,1
        ld (wm_dirty),a
.vis    push ix                         ; the cursor: not drawn now but by the next bottom half
        pop de                          ; (kbd_process), a jiffy later at most, so that output a
        ld hl,(cur_pend)                ; piece at a time (ls: a write a field) does not draw
        or a                            ; and take it away for every piece (plan item 141). Only
        sbc hl,de                       ; one terminal waits for its cursor: another's is drawn
        jr z,.same                      ; first
        add hl,de
        ld a,h
        or l
        call nz,cur_due
        ld (cur_pend),ix
.same   call ptr_show
        jp tunmap

; t_run - the printable bytes at HL (BC of them; block mapped) that go on the row before its
; last column: into the cells, and drawn with the screen mapped once, the screen address worked
; out once. What tputc does for each of them, but some four times faster. Out: HL and BC past
; them, or CF: there are none (the byte at HL goes through tputc).
t_run:  ld a,(ix+T_W)
        dec a
        sub (ix+T_X)                    ; room: up to the last column
        jp z,.none
        jp c,.none
        ld e,a
        ld a,b
        or a
        jr nz,.lim
        ld a,c
        cp e
        jr nc,.lim
        ld e,a                          ; E = at most this many
.lim    ld d,0
        push hl
.cnt    ld a,(hl)
        cp 32
        jr c,.cend
        cp #80                          ; (UTF-8 goes through tputc)
        jr nc,.cend
        inc hl
        inc d
        ld a,d
        cp e
        jr nz,.cnt
.cend   pop hl
        ld a,d
        or a
        jp z,.none
        push bc                         ; what is left
        ld b,d                          ; B = the run
        push bc
        ld e,(ix+T_CP)                  ; the cells
        ld d,(ix+T_CP+1)
        ld c,(ix+T_ATTR)
        push hl
        ex de,hl
        call t_ext0
        ex de,hl
.cell   ld a,(hl)
        inc hl
        or c
        ld (de),a
        inc de
        djnz .cell
        ld (ix+T_CP),e
        ld (ix+T_CP+1),d
        pop hl
        pop bc
        bit TF_VISIBLE,(ix+T_FLAGS)
        jr z,.adv
        push hl
        push bc
        call t_scrpos
        call scr_addr
        ex de,hl                        ; DE = the screen
        pop bc
        pop hl
        push hl
        push bc
        ld c,0
        ld a,(ix+T_ATTR)
        or a
        jr z,.p
        dec c                           ; inverse
.p      call scr_map
.glyph  ld a,(hl)
        inc hl
        push hl
        and #7F
        ld l,a
        ld h,0
        add hl,hl
        add hl,hl
        add hl,hl
        ld a,h
        add a,FONT_BASE >> 8
        ld h,a
repeat 7
        ld a,(hl)
        xor c
        ld (de),a
        inc l
        ld a,d
        add a,8
        ld d,a
rend
        ld a,(hl)
        xor c
        ld (de),a
        ld a,d
        sub 7*8
        ld d,a
        inc de                          ; the next cell, across the seam of the hardware scroll
        res 3,d
        pop hl
        djnz .glyph
        call scr_unmap
        pop bc
        pop hl
.adv    ld a,(ix+T_X)
        add a,b
        ld (ix+T_X),a
        ld e,b
        ld d,0
        add hl,de                       ; past the run
        ex (sp),hl
        or a
        sbc hl,de
        ld b,h
        ld c,l                          ; what is left after it
        pop hl
        or a
        ret
.none   scf
        ret

; rt_out - the same for a remote terminal (see wm_call 8): the bytes go on
; its output ring as they are, for the process that serves the line. What
; does not fit is dropped: tty_write waits for room first, echo does not.
rt_out: call tmap
.loop   ld a,(ix+T_OT)                  ; as many at once as there is room for, up to the ring's
        dec a                           ; end (a byte at a time, with the ring's place worked
        sub (ix+T_OH)                   ; out for each, was a tenth of a terminal's time on the
        jr z,.full                      ; desktop: plan item 142)
        ld e,a
        ld a,(ix+T_OH)
        neg
        jr z,.e1
        cp e
        jr nc,.e1
        ld e,a
.e1     ld a,b
        or a
        jr nz,.e2
        ld a,c
        cp e
        jr nc,.e2
        ld e,a
.e2     push bc
        push hl
        ld c,e                          ; C = how many now
        ld a,(ix+T_OH)
        inc a
        call rt_slot
        ex de,hl
        pop hl
        ld b,0
        ld a,c
        add a,(ix+T_OH)
        ld (ix+T_OH),a
        push bc
        ldir
        pop de
        ex (sp),hl
        or a
        sbc hl,de
        ld b,h
        ld c,l                          ; what is left
        pop hl
        ld a,b
        or c
        jr nz,.loop
.full   jp tunmap
; rt_slot - A = index + 1 -> HL = that place on the ring (block mapped)
rt_slot:
        dec a
        ld l,(ix+T_BUF)
        ld h,(ix+T_BUF+1)
        ld de,TB_CELLS
        add hl,de
        ld e,a
        ld d,0
        add hl,de
        ret

; rt_wait - sleep until the ring of remote terminal IX has room for BC (at
; most 128) bytes, a signal arrives or the line is gone. Keeps HL and BC.
rt_wait:
        bit TF_USED,(ix+T_FLAGS)
        ret z
        ld a,(ix+T_OT)
        sub (ix+T_OH)
        dec a                           ; free places
        cp c
        ret nc
        push hl
        push bc
        push ix
        pop hl
        inc hl
        ld de,0
        call ksleep
        pop bc
        pop hl
        ret c
        jr rt_wait

; rt_take - HL = user buffer, C = its size: move what waits on the ring of
; remote terminal IX there. A = bytes moved (0: nothing waits). Writers that
; waited for room go on. (In LOW's data: u1/lowx1.asm.)
rt_take equ lx_rttake

; tputc - one character through the ANSI/VT state machine
tputc:
        ld e,a
        ld a,(ix+T_ESC)
        or a
        jp nz,tp_esc
        ld a,e
        cp 32
        jr c,tp_ctrl
        cp #80
        jp nc,tp_utf                    ; UTF-8 (lang.asm)
        or (ix+T_ATTR)
        ld d,0
; tp_put - A = the cell (bit 7 inverse), D = its second byte (0: the console's own font; else
; the glyph of a language, in lg_glyph: lang.asm)
tp_put: ld e,a
        ld l,(ix+T_CP)
        ld h,(ix+T_CP+1)
        ld (hl),a
        ld a,(lg_ext)
        or a
        jr z,.one
        push hl
        call t_ext
        ld (hl),d
        pop hl
.one    inc hl
        ld (ix+T_CP),l
        ld (ix+T_CP+1),h
        bit TF_VISIBLE,(ix+T_FLAGS)
        jr z,.adv
        push de
        call t_scrpos
        call scr_addr
        pop bc                          ; B = the second byte, C = the cell
        ld a,c
        inc b
        dec b
        jr z,.font
        call draw_lg
        jr .adv
.font   call draw_glyph
.adv    ld a,(ix+T_X)
        inc a
        cp (ix+T_W)
        jr nc,tp_newline
        ld (ix+T_X),a
        ret

tp_ctrl:
        cp 10
        jr z,tp_newline
        cp 13
        jr z,.cr
        cp 8
        jr z,.bs
        cp 9
        jr z,.tab
        cp 7
        jp z,snd_beep                   ; BEL
        cp 27
        ret nz
        ld (ix+T_ESC),1
        ret
.cr     ld (ix+T_X),0
        jp t_setcp
.bs     ld a,(ix+T_X)
        or a
        jr z,.bswrap
        dec (ix+T_X)
        jp t_setcp
.bswrap ld a,(ix+T_Y)                   ; column 0: back to the end of the
        or a                            ; line above
        ret z
        dec (ix+T_Y)
        ld a,(ix+T_W)
        dec a
        ld (ix+T_X),a
        jp t_setcp
.tab    ld a,(ix+T_X)
        and #F8
        add a,8
        cp (ix+T_W)
        jr c,.tabok
        ld a,(ix+T_W)
        dec a
.tabok  ld (ix+T_X),a
        jp t_setcp

tp_newline:
        ld (ix+T_X),0
tp_down:
        ld a,(ix+T_Y)
        inc a
        cp (ix+T_H)
        jr c,.ok
        call term_scroll
        jp t_setcp
.ok     ld (ix+T_Y),a
        jp t_setcp

; ---- escape sequences ----------------------------------------------------
; T_ESC: 1 = ESC seen, 2 = CSI first parameter, 3 = CSI second parameter,
;        bit 7 = private marker '?'
tp_esc:
        bit 6,a
        jp nz,tp_utfc                   ; inside a UTF-8 sequence (lang.asm)
        and #7F
        cp 1
        jr nz,.csi
        ld (ix+T_ESC),0
        ld a,e
        cp '['
        jr z,.start
        cp 'c'
        jp z,term_reset
        cp '7'
        jp z,tp_save
        cp '8'
        jp z,tp_restore
        ret
.start  ld (ix+T_ESC),2
        xor a
        ld (ix+T_P1),a
        ld (ix+T_P2),a
        ret
.csi    ld a,e
        cp '?'
        jr nz,.nq
        set 7,(ix+T_ESC)
        ret
.nq     cp ';'
        jr nz,.nsemi
        ld a,(ix+T_ESC)
        and #80
        or 3
        ld (ix+T_ESC),a
        ret
.nsemi  cp '0'
        jr c,.final
        cp '9'+1
        jr nc,.final
        sub '0'
        ld c,a
        push ix
        pop hl
        ld de,T_P1
        ld a,(ix+T_ESC)
        and 3
        cp 3
        jr nz,.p1
        inc de
.p1     add hl,de
        ld a,(hl)
        add a,a
        ld b,a
        add a,a
        add a,a
        add a,b                         ; *10
        add a,c
        ld (hl),a
        ret
.final  ld d,(ix+T_ESC)                 ; D bit 7 = private
        ld (ix+T_ESC),0
        ld a,e
        cp 'H'
        jr z,csi_pos
        cp 'f'
        jr z,csi_pos
        cp 'm'
        jp z,csi_sgr
        cp 'J'
        jp z,csi_ed
        cp 'K'
        jp z,csi_el
        cp 'A'
        jr z,csi_up
        cp 'B'
        jr z,csi_dn
        cp 'C'
        jr z,csi_rt
        cp 'D'
        jp z,csi_lf
        cp 's'
        jp z,tp_save
        cp 'u'
        jp z,tp_restore
        cp 'h'
        jp z,csi_set
        cp 'l'
        jp z,csi_rst
        ret

csi_pos:
        ld a,(ix+T_P1)
        or a
        jr z,.r0
        dec a
.r0     cp (ix+T_H)
        jr c,.rok
        ld a,(ix+T_H)
        dec a
.rok    ld (ix+T_Y),a
        ld a,(ix+T_P2)
        or a
        jr z,.c0
        dec a
.c0     cp (ix+T_W)
        jr c,.cok
        ld a,(ix+T_W)
        dec a
.cok    ld (ix+T_X),a
        jp t_setcp
csi_n:  ld a,(ix+T_P1)                  ; count, default 1
        or a
        ret nz
        inc a
        ret
csi_up: call csi_n
        ld b,a
        ld a,(ix+T_Y)
        sub b
        jr nc,.ok
        xor a
.ok     ld (ix+T_Y),a
        jp t_setcp
csi_dn: call csi_n
        add a,(ix+T_Y)
        cp (ix+T_H)
        jr c,.ok
        ld a,(ix+T_H)
        dec a
.ok     ld (ix+T_Y),a
        jp t_setcp
csi_rt: call csi_n
        add a,(ix+T_X)
        cp (ix+T_W)
        jr c,.ok
        ld a,(ix+T_W)
        dec a
.ok     ld (ix+T_X),a
        jp t_setcp
csi_lf: call csi_n
        ld b,a
        ld a,(ix+T_X)
        sub b
        jr nc,.ok
        xor a
.ok     ld (ix+T_X),a
        jp t_setcp
csi_set:
        bit 7,d
        ret z
        ld a,(ix+T_P1)
        cp 25
        ret nz
        set TF_CURSOR,(ix+T_FLAGS)
        ret
csi_rst:
        bit 7,d
        ret z
        ld a,(ix+T_P1)
        cp 25
        ret nz
        res TF_CURSOR,(ix+T_FLAGS)
        ret
csi_sgr:
        ld a,(ix+T_P1)
        call .one
        ld a,(ix+T_P2)
        or a
        ret z
.one    cp 7
        jr z,.inv
        or a
        jr z,.norm
        cp 27
        ret nz
.norm   ld (ix+T_ATTR),0
        ret
.inv    ld (ix+T_ATTR),#80
        ret
tp_save:
        ld a,(ix+T_X)
        ld (ix+T_SAVX),a
        ld a,(ix+T_Y)
        ld (ix+T_SAVY),a
        ret
tp_restore:
        ld a,(ix+T_SAVX)
        ld (ix+T_X),a
        ld a,(ix+T_SAVY)
        ld (ix+T_Y),a
        jp t_setcp

; ESC [ n J : 0 = cursor to end of screen, 2 = whole screen (and home)
csi_ed:
        ld a,(ix+T_P1)
        cp 2
        jr nc,term_clear
        call csi_el_0                   ; rest of this line
        ld a,(ix+T_Y)
.rows   inc a
        cp (ix+T_H)
        ret nc
        push af
        ld c,a
        ld b,(ix+T_W)
        ld e,0
        call t_clear_span
        pop af
        jr .rows

; ESC [ n K : 0 = cursor to end of line, 2 = whole line
csi_el:
        ld a,(ix+T_P1)
        cp 2
        jr nz,csi_el_0
        ld c,(ix+T_Y)
        ld b,(ix+T_W)
        ld e,0
        jr t_clear_span
csi_el_0:
        ld c,(ix+T_Y)
        ld a,(ix+T_W)
        sub (ix+T_X)
        ld b,a
        ld e,(ix+T_X)
        ; fall through
; t_clear_span - blank B cells of row C starting at column E (cells+screen)
t_clear_span:
        ld a,b
        or a
        ret z
        push bc
        push de
        ld a,c
        call t_row
        pop de
        push de
        ld d,0
        add hl,de
        pop de
        pop bc
        push bc
        call t_ext0
.fill   ld (hl),32
        inc hl
        djnz .fill
        pop bc
        bit TF_VISIBLE,(ix+T_FLAGS)
        ret z
        ld a,(ix+T_SY)
        add a,c
        ld d,a
        ld a,(ix+T_SX)
        add a,e
        ld e,a
        ld c,0
        jp scr_fill_cells

; term_reset / term_clear - blank the terminal and home the cursor
term_reset:
        ld (ix+T_ATTR),0
        set TF_CURSOR,(ix+T_FLAGS)
term_clear:
        call t_cells
        dec hl
        ld (hl),0                       ; (the ring of rows: from its first)
        inc hl
        ld c,(ix+T_H)
.row    ld b,(ix+T_W)
.cell   ld (hl),32
        inc hl
        djnz .cell
        dec c
        jr nz,.row
        ld a,(lg_ext)                   ; the second bytes follow the cells
        or a
        jr z,.home
        ld c,(ix+T_H)
.row2   ld b,(ix+T_W)
.zero   ld (hl),0
        inc hl
        djnz .zero
        dec c
        jr nz,.row2
.home   xor a
        ld (ix+T_X),a
        ld (ix+T_Y),a
        call t_setcp
        bit TF_VISIBLE,(ix+T_FLAGS)
        ret z
        ld a,(ix+T_DESK)
        or a
        jr nz,.win
        call scr_clear_all              ; full screen console: fast path
        jp status_draw
.win    ld c,(ix+T_H)                   ; window: blank its rectangle
        ld d,(ix+T_SY)
.wrow   push bc
        push de
        ld e,(ix+T_SX)
        ld b,(ix+T_W)
        ld c,0
        call scr_fill_cells
        pop de
        pop bc
        inc d
        dec c
        jr nz,.wrow
        ret

; term_wipe - reset terminal IX and blank it. Safe to call from banked code
; (it maps and unmaps the far block itself).
term_wipe:
        call tmap
        xor a
        ld (ix+T_ESC),a
        ld (ix+T_IQH),a
        ld (ix+T_IQT),a
        ld (ix+T_LLEN),a
        ld (ix+T_LRDY),a
        call term_reset
        jp tunmap

; vt_create - A = console 0-5: allocate and initialise its terminal.
; out: CF=1 if there is no memory for the buffer.
vt_create:
        call term_ix
        ld a,(ix+T_FLAGS)
        and 1<<TF_USED
        ret nz                          ; exists already (CF = 0)
vt_npg  equ $                           ; (lang patches this ld)
        ld b,8                          ; (16 once a language is on: lang.asm)
        call pg_alloc_run
        ret c
        ld (ix+T_W),80
        ld (ix+T_H),24
        ld (ix+T_SX),0
        ld (ix+T_SY),1
        ld (ix+T_DESK),0
; term_attach - IX = terminal, HL = first page id of its far block
term_attach:
        ld (ix+T_BIDX),h
        ld a,l
        add a,WIN_BASE >> 8
        ld (ix+T_BUF+1),a
        ld (ix+T_BUF),0
        ld l,h
        ld h,0
        ld de,bank_tab
        add hl,de
        ld a,(hl)
        ld (ix+T_BANK),a
        ld (ix+T_FLAGS),(1<<TF_USED)|(1<<TF_CURSOR)
        ld (ix+T_LFLAGS),(1<<TL_ICANON)|(1<<TL_ECHO)|(1<<TL_ISIG)
        xor a
        ld (ix+T_PGID),a
        ld (ix+T_UID),a
        ld (ix+T_UID+1),a
        ld (ix+T_LOGIN),a
        ld (ix+T_MODE),#90              ; 0620
        ld (ix+T_MODE+1),#01
        call term_wipe
        or a
        ret

;-----------------------------------------------------------------------------
; small screen helpers for the display and window manager (kernel bank 2)
;-----------------------------------------------------------------------------
; scr_putc - A = character (bit 7 inverse), D = row, E = column
scr_putc:
        push af
        call scr_addr
        pop af
        jp draw_glyph

; scr_xor_cell - invert the character cell at row D, column E
scr_xor_cell:
        call scr_addr
        call scr_map
        ld b,8
.loop   ld a,(hl)
        cpl
        ld (hl),a
        ld a,h
        add a,8
        ld h,a
        djnz .loop
        jp scr_unmap

; Mouse pointer (desktops only): the cell under it is shown inverted. It is
; taken off the screen around every terminal update and repaint, so output
; and scrolling never smear it.
ptr_hide:
        ld a,(ptr_drawn)
        or a
        ret z
        xor a
        ld (ptr_drawn),a
        jr ptr_xor
ptr_show:
        ld a,(ptr_on)
        or a
        ret z
        ld a,(ptr_drawn)
        or a
        ret nz
        inc a
        ld (ptr_drawn),a
ptr_xor:
        push de
        push hl
        push bc
        ld a,(ptr_y)
        ld d,a
        ld a,(ptr_x)
        ld e,a
        call scr_xor_cell
        pop bc
        pop hl
        pop de
        ret

; term_scroll - scroll terminal IX up by one line
term_scroll:
        call t_cells                    ; ---- cells: the ring's first row is the next one
        dec hl                          ; (t_row), and what was the first is the last, blank
        ld a,(hl)
        inc a
        cp (ix+T_H)
        jr c,.top
        xor a
.top    ld (hl),a
        ld a,(ix+T_H)
        dec a
        call t_row
        ld b,(ix+T_W)
        call t_ext0                     ; (and its second bytes)
.blank  ld (hl),32
        inc hl
        djnz .blank
.screen bit TF_VISIBLE,(ix+T_FLAGS)     ; ---- screen
        ret z
        ld a,(ix+T_DESK)
        or a
        jr nz,.win
        ; full screen console: hardware scroll. Advance the CRTC start by
        ; one text line, repaint the status bar on its new row 0 and blank
        ; the row that rolled in at the bottom.
        ld hl,(scr_off)
        ld de,80
        add hl,de
        ld a,h
        and 7
        ld h,a
        ld (scr_off),hl
        call crtc_set_off
        call lx_status                  ; (the bar, copied: u2/lowx.asm)
        ld d,24
        ld e,0
        ld b,80
        ld c,0
        jp scr_fill_cells
        ; window: copy the rectangle up (offset is 0 on desktops: no seam)
.win    ld a,(ix+T_H)
        dec a
        jr z,.wlast
        ld c,a                          ; rows to move
        ld d,(ix+T_SY)
        call scr_map
.wrow   push bc
        ld e,(ix+T_SX)
        call scr_addr
        push hl                         ; destination row
        inc d
        call scr_addr                   ; HL = source row
        ex (sp),hl
        ex de,hl                        ; DE = destination, (sp) = source
        ex (sp),hl                      ; HL = source, (sp) = row/col
        ld a,8
.sl     push af
        push hl
        push de
        ld b,0
        ld c,(ix+T_W)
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
        jr nz,.sl
        pop de                          ; D = row (already incremented)
        pop bc
        dec c
        jr nz,.wrow
        call scr_unmap
.wlast  ld a,(ix+T_SY)
        add a,(ix+T_H)
        dec a
        ld d,a
        ld e,(ix+T_SX)
        ld b,(ix+T_W)
        ld c,0
        jp scr_fill_cells

; term_repaint - draw every cell of terminal IX. C = 0 skips blanks (the
; screen was cleared), C <> 0 paints them too (windows over other windows).
; The far block must NOT be mapped by the caller.
term_repaint:
        call tmap
        res TF_CURDRAWN,(ix+T_FLAGS)
        ld d,(ix+T_SY)
        ld b,(ix+T_H)
.row    push bc
        push de
        ld a,(ix+T_H)
        sub b
        call t_row                      ; (a row at a time: they are a ring)
        push hl
        call t_ext
        ld (rp_ext),hl                  ; the second bytes, if a language is on
        pop hl
        pop de
        ld e,(ix+T_SX)
        ld b,(ix+T_W)
.cell   ld a,(lg_ext)
        or a
        jr z,.one
        push hl
        ld hl,(rp_ext)
        ld a,(hl)
        inc hl
        ld (rp_ext),hl
        pop hl
        or a
        jr nz,.lang
.one    ld a,(hl)
        inc hl
        cp 32
        jr nz,.draw
        inc c
        dec c
        jr z,.skip
.draw   push hl
        push de
        push bc
        push af
        call scr_addr
        pop af
        call draw_glyph
        pop bc
        pop de
        pop hl
.skip   inc e
        djnz .cell
        pop bc
        inc d
        djnz .row
        call cur_show
        jp tunmap
.lang   push de                         ; a language's glyph: (second byte - 1) << 7 | cell
        push bc
        ld c,(hl)
        inc hl
        push hl
        push bc
        dec a
        ld h,a
        ld a,c
        add a,a
        ld l,a
        srl h
        rr l
        ld a,LM_FETCH
        call lg_call
        call scr_addr
        pop bc
        ld a,c
        call draw_lg
        pop hl
        pop bc
        pop de
        jr .skip
rp_ext: dw 0

;-----------------------------------------------------------------------------
; tty_write - IX = terminal, HL = user buffer, BC = length -> BC = written
;-----------------------------------------------------------------------------
tty_write:
        push bc
.loop   ld a,b
        or c
        jr z,.done
        push bc                         ; remaining
        ld a,b
        or a
        jr nz,.big
        ld a,c
        cp 129
        jr c,.small
.big    ld bc,128
.small  bit 7,(ix+T_DESK)
        call nz,rt_wait                 ; a remote line: not faster than it goes
        push hl
        push bc
        ld de,kbuf
        call ufrom
        pop bc
        push bc
        ld hl,kbuf
        call term_out
        pop bc
        pop hl
        add hl,bc                       ; next user address
        ex (sp),hl                      ; HL = remaining
        or a
        sbc hl,bc
        ld b,h
        ld c,l
        pop hl
        jr .loop
.done   pop bc
        xor a
        ret

;-----------------------------------------------------------------------------
; tty_read - IX = terminal, HL = user buffer, BC = max length
; out: BC = bytes read (0 = end of file), or CF=1 A=EINTR
; Canonical mode hands out one edited line; raw mode whatever is queued.
;-----------------------------------------------------------------------------
tty_read:
        push hl
        push bc
.wait   bit TL_ICANON,(ix+T_LFLAGS)
        jr z,.raw
        ld a,(ix+T_LRDY)
        or a
        jr nz,.line
        bit TL_NDELAY,(ix+T_LFLAGS)
        jr nz,.none
.sleep  push ix
        pop hl
        ld de,0
        call ksleep
        jr nc,.wait
        pop bc
        pop hl
        ld bc,0
        ret
.raw    ld a,(ix+T_IQH)
        cp (ix+T_IQT)
        jr nz,.rawdata
        bit TL_NDELAY,(ix+T_LFLAGS)
        jr z,.sleep
.none   pop bc
        pop hl
        ld bc,0
        xor a
        ret
.rawdata
        pop bc
        ld a,b
        or a
        jr z,.r1
        ld c,128
.r1     ld a,c
        cp 129
        jr c,.r2
        ld c,128
.r2     call tmap
        ld de,kbuf
        ld b,0                          ; count
.rl     ld a,(ix+T_IQT)
        cp (ix+T_IQH)
        jr z,.rdone
        ld l,(ix+T_BUF)
        ld h,(ix+T_BUF+1)
        add a,l
        ld l,a
        jr nc,.rnc
        inc h
.rnc    ld a,(hl)
        ld (de),a
        inc de
        ld a,(ix+T_IQT)
        inc a
        and INQ_SIZE-1
        ld (ix+T_IQT),a
        inc b
        ld a,b
        cp c
        jr c,.rl
.rdone  call tunmap
        ld c,b
        ld b,0
        jr .copy
.line   pop bc
        ld a,b                          ; n = min(BC, line length)
        or a
        ld a,(ix+T_LLEN)
        jr nz,.n1
        cp c
        jr c,.n1
        ld a,c
.n1     ld c,a                          ; C = n
        ld b,0
        or a
        jr z,.eof
        call tmap
        ld l,(ix+T_BUF)
        ld h,(ix+T_BUF+1)
        ld de,TB_LINE
        add hl,de
        push hl
        push bc
        ld de,kbuf
        ldir                            ; n bytes out; HL = rest of line
        pop bc
        pop de                          ; DE = line start
        ld a,(ix+T_LLEN)
        sub c
        ld (ix+T_LLEN),a
        jr z,.empty
        push bc
        ld c,a
        ld b,0
        ldir                            ; keep the unread tail
        pop bc
        call tunmap
        jr .copy
.empty  ld (ix+T_LRDY),0
        call tunmap
        push bc
        call canon_drain                ; type-ahead becomes the next line
        pop bc
        jr .copy
.eof    ld (ix+T_LRDY),0
.copy   pop de                          ; user buffer
        push bc
        ld hl,kbuf
        call uto
        pop bc
        xor a
        ret

;-----------------------------------------------------------------------------
; term_input - line discipline, called from the keyboard bottom half.
; IX = terminal, A = character
;-----------------------------------------------------------------------------
term_input:
        ld c,a
        bit TF_USED,(ix+T_FLAGS)
        ret z
        bit TL_ISIG,(ix+T_LFLAGS)
        jr z,.nosig
        cp 3
        jr z,.intr
        cp 26
        jr z,.susp
.nosig  bit TL_ICANON,(ix+T_LFLAGS)
        jr z,inq_put
        ld a,(ix+T_LRDY)
        or a
        jr nz,inq_put                   ; a line is pending: queue behind it
        jp canon_char
.intr   ld b,SIGINT
        ld hl,echo_intr
        jr .sig
.susp   ld b,SIGTSTP
        ld hl,echo_susp
.sig    push bc
        ld (ix+T_LLEN),0
        bit TL_ECHO,(ix+T_LFLAGS)
        jr z,.noecho
        ld bc,4
        call term_out
.noecho pop bc
        ld a,(ix+T_PGID)
        or a
        ret z
        FARCALL sig_pgrp                ; A = pgid, B = signal
        ret
echo_intr:
        db "^C",13,10
echo_susp:
        db "^Z",13,10

; inq_put - queue character C on the raw ring and wake readers
inq_put:
        ld a,(ix+T_IQH)
        inc a
        and INQ_SIZE-1
        cp (ix+T_IQT)
        ret z                           ; full: drop
        ld b,a
        call tmap
        ld l,(ix+T_BUF)
        ld h,(ix+T_BUF+1)
        ld a,(ix+T_IQH)
        add a,l
        ld l,a
        jr nc,.nc
        inc h
.nc     ld (hl),c
        ld (ix+T_IQH),b
        call tunmap
        push ix
        pop hl
        jp wakeup

; canon_unedit - the terminal leaves canonical mode: what sits in the line
; buffer goes back to the front of the raw queue, so type-ahead survives the
; switch (the shell reads raw; the programs it runs read lines)
canon_unedit:
        ld a,(ix+T_LLEN)
        or a
        ret z
        call tmap
        ld b,(ix+T_LLEN)
.loop   ld a,(ix+T_IQT)
        dec a
        and INQ_SIZE-1
        cp (ix+T_IQH)
        jr z,.full
        ld c,a                          ; the new front of the queue
        ld l,(ix+T_BUF)
        ld h,(ix+T_BUF+1)
        push hl
        ld de,TB_LINE-1
        add hl,de
        ld e,b
        ld d,0
        add hl,de                       ; last character not yet moved
        ld a,(hl)
        pop hl
        ld e,c
        add hl,de
        ld (hl),a
        ld (ix+T_IQT),c
        djnz .loop
.full   call tunmap
        xor a
        ld (ix+T_LLEN),a
        ld (ix+T_LRDY),a
        ret

; canon_drain - feed queued raw characters through the canonical editor
; until a line is complete
canon_drain:
        bit TL_ICANON,(ix+T_LFLAGS)
        ret z
.loop   ld a,(ix+T_LRDY)
        or a
        ret nz
        ld a,(ix+T_IQT)
        cp (ix+T_IQH)
        ret z
        call tmap
        ld l,(ix+T_BUF)
        ld h,(ix+T_BUF+1)
        ld a,(ix+T_IQT)
        add a,l
        ld l,a
        jr nc,.nc
        inc h
.nc     ld c,(hl)
        ld a,(ix+T_IQT)
        inc a
        and INQ_SIZE-1
        ld (ix+T_IQT),a
        call tunmap
        call canon_char
        jr .loop

; canon_char - canonical mode editing of character C
canon_char:
        ld a,c
        cp 13
        jr z,.eol
        cp 10
        jr z,.eol
        cp 127
        jr z,.del
        cp 8
        jr z,.del
        cp 21
        jr z,.kill
        cp 4
        jr z,.eof
        cp 9
        jr z,.store
        cp 32
        ret c                           ; other control characters: ignored
.store  ld a,(ix+T_LLEN)
        cp LINE_MAX
        ret nc
        call .put
        bit TL_ECHO,(ix+T_LFLAGS)
        ret z
        ld a,c
        bit TL_MASK,(ix+T_LFLAGS)
        jr z,.e1
        and #C0
        cp #80
        ret z                           ; (one * for a character of several bytes)
        ld a,'*'
.e1     ld hl,echo_buf
        ld (hl),a
        ld bc,1
        jp term_out
.put    call tmap                       ; append C to the line buffer
        ld l,(ix+T_BUF)
        ld h,(ix+T_BUF+1)
        ld de,TB_LINE
        add hl,de
        ld e,(ix+T_LLEN)
        ld d,0
        add hl,de
        ld (hl),c
        inc (ix+T_LLEN)
        jp tunmap
.eol    ld c,10
        call .put
        ld hl,echo_crlf
        ld bc,2
        call term_out
        jr .ready
.eof    ld a,(ix+T_LLEN)                ; ^D: flush; on an empty line = EOF
.ready  ld (ix+T_LRDY),1
        push ix
        pop hl
        jp wakeup
.kill   ld a,(ix+T_LLEN)
        or a
        ret z
        call .rub
        jr .kill
.del    ld a,(ix+T_LLEN)
        or a
        ret z
.rub    call tmap                       ; the last character, all its bytes (UTF-8)
        ld l,(ix+T_BUF)
        ld h,(ix+T_BUF+1)
        ld de,TB_LINE
        add hl,de
        ld e,(ix+T_LLEN)
        add hl,de
.back   dec hl
        dec (ix+T_LLEN)
        jr z,.gone
        ld a,(hl)
        and #C0
        cp #80
        jr z,.back
.gone   call tunmap
        bit TL_ECHO,(ix+T_LFLAGS)
        ret z
        ld hl,echo_rub
        ld bc,3
        jp term_out
echo_crlf:
        db 13,10
echo_rub:
        db 8,32,8
