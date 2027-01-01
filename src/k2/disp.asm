;=============================================================================
; LinCPC kernel bank 2 - display manager
;   * virtual consoles tty1-tty6 (full screen, 80x24 under the status bar)
;   * virtual desktops 1-4 with overlapping text windows (pts0-pts7)
;   * status bar: active console, active desktop, session, memory, clock
;   * keyboard (COPY + key) and mouse control of the windows
;
; The screen shows exactly one console or one desktop (disp_cur). Terminals
; that are not shown keep running: their output goes to their cell buffers.
; All of this runs in kernel mode (system calls or the bottom half), so it
; is serialised with every other screen writer.
;=============================================================================

WIN_W           equ 38          ; default inner size of a window
WIN_H           equ 10
G_HLINE         equ 16+10       ; line drawing glyphs (see font_grab)
G_VLINE         equ 16+5
G_TL            equ 16+6
G_TR            equ 16+12
G_BL            equ 16+3
G_BR            equ 16+9

; hide_all - nothing may paint the screen until a view is set up again
hide_all:
        ld ix,terms
        ld b,NTERM
        ld de,T_SIZE
.loop   res TF_VISIBLE,(ix+T_FLAGS)
        res TF_CURDRAWN,(ix+T_FLAGS)
        add ix,de
        djnz .loop
        xor a
        ld (ptr_drawn),a
        ret

; bitmask - A = n (0-7) -> A = 1 << n
bitmask:
        ld b,a
        inc b
        xor a
        scf
.loop   rla
        djnz .loop
        ret

; tty_in_use - A = terminal: NZ if some process has it as controlling tty
tty_in_use:
        ld c,a
        ld hl,proctab
        ld b,NPROC
        ld de,P_SIZE
.loop   ld a,(hl)
        or a
        jr z,.next
        push hl
        push de
        ld de,P_TTY
        add hl,de
        ld a,(hl)
        pop de
        pop hl
        cp c
        jr nz,.next
        or 1
        ret
.next   add hl,de
        djnz .loop
        xor a
        ret

;-----------------------------------------------------------------------------
; tty_gone - A = terminal a process has just left. Once nothing runs on it:
; a window closes itself; a console forgets its login and, if it is the one
; on screen, init is asked for a new getty.
;-----------------------------------------------------------------------------
tty_gone:
        push af
        call tty_in_use
        pop bc
        ret nz
        ld a,b
        cp NVT
        jr nc,.win
        push bc
        call term_ix
        pop bc
        xor a
        ld (ix+T_LOGIN),a
        ld (ix+T_UID),a
        ld (ix+T_UID+1),a
        ld (ix+T_MODE),#90
        inc a
        ld (status_dirty),a
        ld a,(disp_cur)
        cp b
        ret nz
        ld a,b
        call bitmask
        ld hl,vt_wanted
        or (hl)
        ld (hl),a
        ret
.win    push bc
        call term_ix
        pop bc
        bit 7,(ix+T_DESK)               ; a remote terminal: its server takes
        ret nz                          ; the last output, then closes it
        ld a,b
        sub NVT
        jp wm_close

;-----------------------------------------------------------------------------
; disp_switch - A = 0-5 show console tty1-6, 6-9 show desktop 1-4
; A console that was never used gets its buffer now; if nothing runs on it
; init is told (vt_wanted) and starts a getty there.
; The one that is shown, with a program's picture: nothing is done (its screen was cleared, and
; the desktop, which had not been told, left it so until something changed: plan item 236)
;-----------------------------------------------------------------------------
disp_switch:
        ld hl,disp_cur
        cp (hl)
        jr nz,.go
        ld de,(gfx_owner)               ; D: gfx_shown
        dec d
        ret z
.go     cp NVT
        jr nc,.desk
        ld (ds_new),a
        call vt_create
        ret c                           ; no memory for another console (a
        FARCALL gx_hide                 ; program's picture stays); now it goes
        call hide_all
        xor a
        ld (ptr_on),a
        ld a,(ds_new)
        ld (disp_cur),a
        ld (cur_vt),a
        ld (kbd_focus),a
        ld hl,(gfx_lost)                ; H: gfx_term, the console of a program that holds
        cp h                            ; the screen: its picture again
        jr nz,.text
        ld a,(gfx_owner)
        or a
        ld a,h
        jr z,.text
        FARCALL gx_back
        ret
.text   call term_ix                    ; (keeps A)
        set TF_VISIBLE,(ix+T_FLAGS)
        call tty_in_use                 ; (its number stays in C)
        jr nz,.used
        ld a,c
        call bitmask
        ld hl,vt_wanted
        or (hl)
        ld (hl),a
        ld hl,proctab                   ; wake init
        call wakeup
.used   call scr_clear_all
        call status_build
        call status_draw
        ld a,(ds_new)
        call term_ix
        ld c,0
        jp term_repaint
.desk   sub NVT
        cp NDESK
        ret nc
        push af
        FARCALL gx_hide                 ; (k2/gfx.asm, in user bank 1)
        pop af
        ld (cur_desk),a
        add a,NVT
        ld (disp_cur),a
        ld a,(mouse_on)
        ld (ptr_on),a
        jp wm_paint

;-----------------------------------------------------------------------------
; status bar
;-----------------------------------------------------------------------------
sb_str: pop de
        ld hl,(sb_ptr)
.loop   ld a,(de)
        inc de
        or a
        jr z,.done
        ld (hl),a
        inc hl
        jr .loop
.done   ld (sb_ptr),hl
        push de
        ret
sb_dec: ld de,knum
        call utoa
        ld de,(sb_ptr)
        call strcpy
        ld (sb_ptr),de
        ret
sb_chr: ld hl,(sb_ptr)
        ld (hl),a
        inc hl
        ld (sb_ptr),hl
        ret

; status_build - compose the 80 column status line
;  LinCPC  [tty1]  ws 1   uid 0   procs 5   free 181K           11/12/2026 13:37
; Brackets mark what the screen is showing: a console or a desktop.
status_build:
        ld hl,status_line
        ld b,80
.fill   ld (hl),' '
        inc hl
        djnz .fill
        ld hl,status_line+1
        ld (sb_ptr),hl
        call sb_str
        db "LinCPC  ",0
        ld a,(disp_cur)
        cp NVT
        ld a,'['
        jr c,.vt1
        ld a,' '
.vt1    call sb_chr
        call sb_str
        db "tty",0
        ld a,(cur_vt)
        add a,'1'
        call sb_chr
        ld a,(disp_cur)
        cp NVT
        ld a,']'
        jr c,.vt2
        ld a,' '
.vt2    call sb_chr
        ld a,' '
        call sb_chr
        ld a,(disp_cur)
        cp NVT
        ld a,'['
        jr nc,.ws1
        ld a,' '
.ws1    call sb_chr
        call sb_str
        db "ws ",0
        ld a,(cur_desk)
        add a,'1'
        call sb_chr
        ld a,(disp_cur)
        cp NVT
        ld a,']'
        jr nc,.ws2
        ld a,' '
.ws2    call sb_chr
        ld hl,status_line+26
        ld (sb_ptr),hl
        ld a,(kbd_focus)                ; who owns the terminal with the focus
        cp #FF
        jr z,.nofocus
        call term_ix
        ld a,(ix+T_LOGIN)
        or a
        jr z,.nologin
        call sb_str
        db "uid ",0
        ld l,(ix+T_UID)
        ld h,(ix+T_UID+1)
        call sb_dec
        jr .procs
.nologin
        call sb_str
        db "login",0
        jr .procs
.nofocus
        call sb_str
        db "-",0
.procs  ld hl,status_line+36
        ld (sb_ptr),hl
        call sb_str
        db "procs ",0
        ld a,(nprocs)
        ld l,a
        ld h,0
        call sb_dec
        ld hl,status_line+46
        ld (sb_ptr),hl
        call sb_str
        db "free ",0
        ld hl,(pages_free)
        srl h
        rr l
        srl h
        rr l
        call sb_dec
        ld a,'K'
        call sb_chr
        ld hl,status_line+63            ; the date and the time, to the minute
        call fmt_date
        inc hl
        jp fmt_hm

;-----------------------------------------------------------------------------
; windows.  A window is terminal NVT+n (pts n) with T_DESK = 1-4, an inner
; rectangle T_SX,T_SY,T_W,T_H and a one cell frame around it.
;-----------------------------------------------------------------------------
; win_ix - A = window 0-7 -> IX; Z if that slot is free
win_ix: add a,NVT
        call term_ix
        bit TF_USED,(ix+T_FLAGS)
        ret

; win_shown - Z if window IX belongs on the screen right now
; (on the displayed desktop and not minimised)
win_shown:
        ld a,(disp_cur)
        sub NVT-1
        cp (ix+T_DESK)
        ret nz
        bit TF_MINIMIZED,(ix+T_FLAGS)
        ret

; wm_open - new window on desktop A (0 = the current one) for uid HL.
; out: A = pts number, CF=1 A=errno
wm_open:
        or a
        jr nz,.desk
        ld a,(cur_desk)
        inc a
.desk   cp DESK_REMOTE                  ; (wm_call 8)
        jr z,.dok
        cp NDESK+1
        jp nc,.inval
.dok    ld (wo_desk),a
        ld (wo_uid),hl
        ld c,0                          ; windows already on that desktop
        ld e,0                          ; highest z order
        ld d,#FF                        ; first free slot
        xor a
.scan   push af
        push de
        push bc
        call win_ix
        pop bc
        pop de
        jr nz,.used
        ld a,d
        cp #FF
        jr nz,.next
        pop af
        push af
        ld d,a
        jr .next
.used   ld a,(ix+T_ZORD)
        cp e
        jr c,.z
        ld e,a
.z      ld a,(wo_desk)
        cp (ix+T_DESK)
        jr nz,.next
        inc c
.next   pop af
        inc a
        cp NWIN
        jr c,.scan
        ld a,d
        cp #FF
        jp z,.full
        ld (wo_slot),a
        ld a,e
        inc a
        ld (wo_z),a
        ld a,c
        ld (wo_cnt),a
wm_npg  equ $                           ; (lang patches this ld)
        ld b,2                          ; 38x10 cells + rings = 2 pages (4 once a language is on:
                                        ; the second bytes, low/lang.asm)
        call pg_alloc_run
        jp c,.nomem
        push hl
        ld a,(wo_slot)
        add a,NVT
        call term_ix
        ld (ix+T_W),WIN_W
        ld (ix+T_H),WIN_H
        ld a,(wo_cnt)                   ; placement: four tiles, then cascade
        cp 4
        jr nc,.cascade
        add a,a
        ld e,a
        ld d,0
        ld hl,wm_tiles
        add hl,de
        ld a,(hl)
        ld (ix+T_SX),a
        inc hl
        ld a,(hl)
        ld (ix+T_SY),a
        jr .placed
.cascade
        sub 4
        ld e,a
        add a,a
        add a,a
        add a,7
        ld (ix+T_SX),a
        ld a,e
        add a,a
        add a,4
        ld (ix+T_SY),a
.placed ld a,(wo_desk)
        ld (ix+T_DESK),a
        pop hl
        call term_attach
        ld hl,(wo_uid)
        ld (ix+T_UID),l
        ld (ix+T_UID+1),h
        ld (ix+T_LOGIN),1
        ld a,(wo_z)
        ld (ix+T_ZORD),a
        ld a,(wo_desk)
        cp DESK_REMOTE
        jr nz,.local
        xor a                           ; a remote terminal: 80x24 at the far
        ld (ix+T_OH),a                  ; end, no cells here: the block holds
        ld (ix+T_OT),a                  ; its output ring instead
        ld (ix+T_LOGIN),a
        ld (ix+T_W),80
        ld (ix+T_H),24
.local  call wm_repaint_if
        ld a,(wo_slot)
        or a
        ret
.inval  ld a,EINVAL
        scf
        ret
.full   ld a,EAGAIN
        scf
        ret
.nomem  ld a,ENOMEM
        scf
        ret
wm_tiles:
        db 1,2, 41,2, 1,14, 41,14

; wm_repaint_if - repaint when a desktop is on screen
wm_repaint_if:
        ld a,(disp_cur)
        cp NVT
        ret c
        jp wm_paint

; wm_close - destroy window A: hang up its processes, free its buffer
wm_close:
        ld (wo_slot),a
        call win_ix
        ret z
        ld a,(wo_slot)
        add a,NVT
        ld b,SIGHUP
        FARCALL sig_tty
        ld a,(wo_slot)
        call win_ix
        ld h,(ix+T_BIDX)
        ld a,(ix+T_BUF+1)
        sub WIN_BASE >> 8
        ld l,a
wm_fpg  equ $                           ; (2 pages, 4 once a language is on: lang patches
        ld b,2                          ; this ld as it does wm_npg)
.free   call pg_free
        inc l
        djnz .free
        ld (ix+T_FLAGS),0
        ld (ix+T_DESK),0
        jr wm_repaint_if

; wm_top - IX = the top window of the displayed desktop, A = its slot.
; CF=1 if the desktop has no window on screen.
wm_top: ld c,0                          ; best z
        ld d,#FF                        ; best slot
        xor a
.loop   push af
        push bc
        push de
        call win_ix
        pop de
        pop bc
        jr z,.next
        call win_shown
        jr nz,.next
        ld a,(ix+T_ZORD)
        cp c
        jr c,.next
        ld c,a
        pop af
        push af
        ld d,a
.next   pop af
        inc a
        cp NWIN
        jr c,.loop
        ld a,d
        cp #FF
        scf
        ret z
        push af
        call win_ix
        pop af
        or a
        ret

; wm_raise - give window A the focus (top of the z order)
wm_raise:
        push af
        ld c,0
        xor a
.max    push af
        push bc
        call win_ix
        pop bc
        jr z,.n
        ld a,(ix+T_ZORD)
        cp c
        jr c,.n
        ld c,a
.n      pop af
        inc a
        cp NWIN
        jr c,.max
        pop af
        push bc
        call win_ix
        pop bc
        ret z
        inc c
        ld (ix+T_ZORD),c
        res TF_MINIMIZED,(ix+T_FLAGS)
        ret

; wm_paint - draw the displayed desktop: status bar, then every window from
; the bottom of the z order to the top (painter's algorithm). Afterwards
; only windows that no other window covers may draw live (TF_VISIBLE);
; covered ones are refreshed by wm_refresh.
wm_paint:
        call hide_all
        call scr_clear_all
        call status_build
        call status_draw
        ld a,#FF                        ; the top window gets the keyboard
        ld (kbd_focus),a
        call wm_top
        jr c,wm_windows
        add a,NVT
        ld (kbd_focus),a
wm_windows:
        call ptr_hide
        xor a
        ld (wp_z),a
.pass   ld c,#FF                        ; lowest z above the last one drawn
        ld d,#FF
        xor a
.find   push af
        push bc
        push de
        call win_ix
        pop de
        pop bc
        jr z,.next
        call win_shown
        jr nz,.next
        ld a,(wp_z)
        ld e,a
        ld a,(ix+T_ZORD)
        cp e
        jr c,.next
        jr z,.next
        cp c
        jr nc,.next
        ld c,a
        pop af
        push af
        ld d,a
.next   pop af
        inc a
        cp NWIN
        jr c,.find
        ld a,d
        cp #FF
        jr z,.flags
        ld a,c
        ld (wp_z),a
        ld a,d
        call win_ix
        call win_frame
        ld c,1
        call term_repaint
        jr .pass
.flags  xor a                           ; who may draw live?
.vis    push af
        call win_ix
        jr z,.vnext
        res TF_DIRTY,(ix+T_FLAGS)
        call win_shown
        jr nz,.vnext
        pop af
        push af
        call win_covered
        jr c,.vnext
        pop af
        push af
        call win_ix
        set TF_VISIBLE,(ix+T_FLAGS)
        call tmap_cursor
.vnext  pop af
        inc a
        cp NWIN
        jr c,.vis
        xor a
        ld (wm_dirty),a
        ld a,(jiffies)
        ld (wm_last),a
        jp ptr_show

; tmap_cursor - show the cursor of a window that just became visible
tmap_cursor:
        jp cur_show

; win_covered - A = window: CF=1 if a higher window on screen overlaps it
win_covered:
        call win_ix
        call win_rect
        ld hl,wr_a
        ld de,wr_b
        ld bc,4
        ldir                            ; wr_b = rectangle of the candidate
        ld a,(ix+T_ZORD)
        ld (wc_z),a
        xor a
.loop   push af
        call win_ix
        jr z,.next
        call win_shown
        jr nz,.next
        ld a,(wc_z)
        cp (ix+T_ZORD)
        jr nc,.next
        call win_rect                   ; wr_a = the higher window
        ld a,(wr_a+2)                   ; a.x1 < b.x0 ?
        ld hl,wr_b
        cp (hl)
        jr c,.next
        ld a,(wr_b+2)                   ; b.x1 < a.x0 ?
        ld hl,wr_a
        cp (hl)
        jr c,.next
        ld a,(wr_a+3)
        ld hl,wr_b+1
        cp (hl)
        jr c,.next
        ld a,(wr_b+3)
        ld hl,wr_a+1
        cp (hl)
        jr c,.next
        pop af
        scf
        ret
.next   pop af
        inc a
        cp NWIN
        jr c,.loop
        or a
        ret

; win_rect - outer rectangle of window IX -> wr_a = x0, y0, x1, y1
win_rect:
        ld a,(ix+T_SX)
        dec a
        ld (wr_a),a
        add a,(ix+T_W)
        inc a
        ld (wr_a+2),a
        ld a,(ix+T_SY)
        dec a
        ld (wr_a+1),a
        add a,(ix+T_H)
        inc a
        ld (wr_a+3),a
        ret

; wf_put - A = glyph at the frame pen, pen moves right
wf_put: push bc
        push hl
        ld de,(wf_pos)                  ; E = column, D = row
        push de
        call scr_putc
        pop de
        inc e
        ld (wf_pos),de
        pop hl
        pop bc
        ret

; win_frame - draw the border and title bar of window IX.
; The title is shown inverse on the window that has the keyboard.
win_frame:
        ld a,(ix+T_SY)
        dec a
        ld d,a
        ld a,(ix+T_SX)
        dec a
        ld e,a
        ld (wf_pos),de
        ld a,G_TL
        call wf_put
        push ix                         ; terminal number for the title
        pop hl
        ld de,-terms
        add hl,de
        add hl,hl
        add hl,hl
        add hl,hl
        ld a,h
        ld (wf_term),a
        ld c,0                          ; title attribute
        ld hl,kbd_focus
        cp (hl)
        jr nz,.nf
        ld c,#80
.nf     ld a,c
        ld (wf_attr),a
        ld hl,wf_title
        ld (hl),' '
        inc hl
        ld (hl),'p'
        inc hl
        ld (hl),'t'
        inc hl
        ld (hl),'s'
        inc hl
        ld a,(wf_term)
        sub NVT
        add a,'0'
        ld (hl),a
        inc hl
        ld (hl),':'
        inc hl
        ex de,hl
        call win_procname               ; appends up to 8 characters at DE
        ex de,hl
        ld (hl),' '
        inc hl
        ld (hl),0
        ld hl,wf_title
        ld b,(ix+T_W)                   ; cells of the top edge left to fill
        dec b
        dec b
        dec b                           ; keep room for [x]
.title  ld a,(hl)
        or a
        jr z,.line
        inc hl
        push hl
        ld hl,wf_attr
        or (hl)
        pop hl
        call wf_put
        djnz .title
        jr .close
.line   ld a,G_HLINE
        call wf_put
        djnz .line
.close  ld a,'['
        call wf_put
        ld a,'x'
        call wf_put
        ld a,']'
        call wf_put
        ld a,G_TR
        call wf_put
        ld b,(ix+T_H)                   ; sides
        ld d,(ix+T_SY)
.side   push bc
        ld a,(ix+T_SX)
        dec a
        ld e,a
        ld (wf_pos),de
        ld a,G_VLINE
        call wf_put
        ld a,(ix+T_SX)
        add a,(ix+T_W)
        ld e,a
        ld (wf_pos),de
        ld a,G_VLINE
        call wf_put
        ld de,(wf_pos)
        inc d
        pop bc
        djnz .side
        ld a,(ix+T_SX)                  ; bottom edge
        dec a
        ld e,a
        ld (wf_pos),de
        ld a,G_BL
        call wf_put
        ld b,(ix+T_W)
.bot    ld a,G_HLINE
        call wf_put
        djnz .bot
        ld a,G_BR
        jp wf_put

; win_procname - copy the name of the foreground process of terminal
; (wf_term) to DE (at most 8 characters). DE -> behind the name.
win_procname:
        ld hl,0
        ld (wf_alt),hl
        ld a,(wf_term)
        ld c,a
        ld hl,proctab
        ld b,NPROC
.loop   ld a,(hl)
        or a
        jr z,.next
        cp ST_ZOMBIE
        jr z,.next
        push hl
        push de
        ld de,P_TTY
        add hl,de
        ld a,(hl)
        pop de
        pop hl
        cp c
        jr nz,.next
        push hl                         ; prefer the foreground group
        push de
        ld de,P_PGID
        add hl,de
        ld a,(hl)
        pop de
        pop hl
        cp (ix+T_PGID)
        jr z,.found
        ld (wf_alt),hl
.next   push de
        ld de,P_SIZE
        add hl,de
        pop de
        djnz .loop
        ld hl,(wf_alt)
        ld a,h
        or l
        ret z
.found  push de
        ld de,P_NAME
        add hl,de
        pop de
        ld b,8
.copy   ld a,(hl)
        or a
        ret z
        ld (de),a
        inc hl
        inc de
        djnz .copy
        ret

; wm_refresh - bottom half: a covered window produced output. Repaint the
; windows (bottom to top) a few times per second at most.
wm_refresh:
        ld a,(disp_cur)
        cp NVT
        jr c,.clear
        ld a,(wm_last)
        ld b,a
        ld a,(jiffies)
        sub b
        cp 12
        ret c                           ; too soon: wm_dirty stays set
        ld a,(jiffies)
        ld (wm_last),a
        xor a
        ld (wf_alt),a
        ld (wf_alt+1),a
        jp wm_windows
.clear  xor a
        ld (wm_dirty),a
        ret

;-----------------------------------------------------------------------------
; wm(A = operation, B = window (pts number), C = argument, HL = argument)
;   0  open a window on desktop C (0 = current)         -> A = pts number
;   1  close window B
;   2  move window B to column C, row L
;   3  focus (raise) window B
;   4  minimise (C=1) / restore (C=0) window B
;   5  send window B to desktop C (1-4)
;   6  show desktop C (1-4)
;   7  (root) fetch a pending "new terminal" request -> A = desktop (0 none),
;      HL = uid the terminal is for (#FFFF = nobody: run login)
;   8  open a remote terminal -> A = pts number, the caller's. No window:
;      what is written to it waits on a ring for ioctl TIOCRDOUT, and
;      TIOCSTI types into it. telnetd serves a network login with these.
;      Only operation 1 (close) applies to it afterwards.
; Windows may only be changed by their owner or root.
;-----------------------------------------------------------------------------
wm_call:
        or a
        jr z,.open
        cp 6
        jp z,.desk
        cp 7
        jp z,.req
        cp 8
        jp z,.remote
        cp 6
        jp nc,.inval
        ld (wo_op),a
        ld a,b
        cp NWIN
        jp nc,.inval
        push bc
        push hl
        call win_ix
        pop hl
        pop bc
        jp z,.inval
        push bc
        push hl
        call wm_owner
        pop hl
        pop bc
        ret c
        ld a,(wo_op)
        dec a
        jr z,.close
        bit 7,(ix+T_DESK)
        jp nz,.inval
        ld a,(wo_op)
        dec a
        dec a
        jr z,.move
        dec a
        jr z,.focus
        dec a
        jr z,.mini
        ld a,c                          ; 5: send to desktop
        or a
        jr z,.inval
        cp NDESK+1
        jr nc,.inval
        ld (ix+T_DESK),a
        call wm_retag
        jr .done
.open   push bc
        ld ix,(cur_proc)
        ld l,(ix+P_RUID)
        ld h,(ix+P_RUID+1)
        pop bc
        ld a,c
        cp NDESK+1
        jp nc,.inval
        jp wm_open
.remote ld ix,(cur_proc)                ; its owner: the caller (a telnetd as root,
        ld l,(ix+P_RUID)                ; a terminal of the desktop as its user)
        ld h,(ix+P_RUID+1)
        ld a,DESK_REMOTE
        jp wm_open
.close  ld a,b
        call wm_close
        xor a
        ret
.move   ld a,l
        ld b,a
        call win_place
        jr .done
.focus  ld a,b
        call wm_raise
        jr .done
.mini   res TF_MINIMIZED,(ix+T_FLAGS)
        ld a,c
        or a
        jr z,.done
        set TF_MINIMIZED,(ix+T_FLAGS)
.done   call wm_repaint_if
        xor a
        ret
.desk   ld a,c
        or a
        jr z,.inval
        cp NDESK+1
        jr nc,.inval
        add a,NVT
        ld (vt_request),a
        ld a,1
        ld (softirq_pend),a
        xor a
        ret
.req    call is_root
        jr nz,.eperm
        ld a,(wm_req)
        ld hl,(wm_req_uid)
        ld b,a
        xor a
        ld (wm_req),a
        ld a,b
        or a
        ret
.inval  ld a,EINVAL
        scf
        ret
.eperm  ld a,EPERM
        scf
        ret

; wm_owner - may the caller manage window IX? CF=1 A=EPERM if not
wm_owner:
        call is_root
        ret z
        push ix
        pop hl
        ld de,T_UID
        add hl,de
        ld e,(hl)
        inc hl
        ld d,(hl)
        ld hl,(cur_proc)
        ld bc,P_RUID
        add hl,bc
        ld a,(hl)
        cp e
        jr nz,.no
        inc hl
        ld a,(hl)
        cp d
        ret z
.no     ld a,EPERM
        scf
        ret

; wm_retag - processes of window IX follow it to its (new) desktop
wm_retag:
        push ix
        pop hl
        ld de,-terms
        add hl,de
        add hl,hl
        add hl,hl
        add hl,hl
        ld c,h                          ; terminal number
        ld e,(ix+T_DESK)
        ld hl,proctab
        ld b,NPROC
.loop   ld a,(hl)
        or a
        jr z,.next
        push hl
        push bc
        ld bc,P_TTY
        add hl,bc
        pop bc
        ld a,(hl)
        cp c
        jr nz,.n2
        inc hl
        ld (hl),e                       ; P_WSID
.n2     pop hl
.next   push de
        ld de,P_SIZE
        add hl,de
        pop de
        djnz .loop
        ret

; win_place - move window IX so its frame starts at column C, row B.
; The frame is kept on the screen, below the status bar.
win_place:
        ld a,80-2
        sub (ix+T_W)
        cp c
        jr nc,.cok
        ld c,a
.cok    ld a,c
        inc a
        ld (ix+T_SX),a
        ld a,b
        or a
        jr nz,.r1
        inc a
.r1     ld b,a
        ld a,25-2
        sub (ix+T_H)
        cp b
        jr nc,.rok
        ld b,a
.rok    ld a,b
        inc a
        ld (ix+T_SY),a
        ret

;-----------------------------------------------------------------------------
; wm_key - COPY + key (A = translated key) while a desktop is shown:
;   TAB next window      Q close        M minimise      R restore all
;   cursor keys move     1-4 desktop    !"#$ (SHIFT+1-4) send window there
;   RETURN ask for a new terminal window
;-----------------------------------------------------------------------------
wm_key:
        ld c,a
        cp '1'
        jr c,.nd
        cp '5'
        jr nc,.nd
        sub '1'-NVT-1                   ; desktop keys work everywhere
        ld (vt_request),a
        ret
.nd     ld a,(disp_cur)
        cp NVT
        ret c
        ld a,c
        cp 13
        jp z,.newterm
        cp 'r'
        jp z,.restore
        push bc
        call wm_top
        pop bc
        ret c
        ld (wo_slot),a
        ld a,c
        cp 9
        jr z,.cycle
        cp 'q'
        jr z,.close
        cp 'm'
        jr z,.mini
        cp '!'
        jr z,.send1
        cp '"'
        jr z,.send2
        cp '#'
        jr z,.send3
        cp '$'
        jr z,.send4
        ld a,(ix+T_SX)                  ; frame position
        dec a
        ld e,a
        ld a,(ix+T_SY)
        dec a
        ld d,a
        ld a,c
        cp K_LEFT
        jr z,.left
        cp K_RIGHT
        jr z,.right
        cp K_UP
        jr z,.up
        cp K_DOWN
        ret nz
        inc d
        jr .place
.up     dec d
        jr .place
.left   dec e
        dec e
        bit 7,e
        jr z,.place
        ld e,0
        jr .place
.right  inc e
        inc e
.place  ld c,e
        ld b,d
        call win_place
        jp wm_paint
.cycle  ld (ix+T_ZORD),0                ; the top window goes to the bottom:
        xor a                           ; it gets z = 1, the others move up
.cz     push af
        call win_ix
        jr z,.cn
        inc (ix+T_ZORD)
.cn     pop af
        inc a
        cp NWIN
        jr c,.cz
        jp wm_paint
.close  ld a,(wo_slot)
        jp wm_close
.mini   set TF_MINIMIZED,(ix+T_FLAGS)
        jp wm_paint
.send4  ld a,4
        jr .send
.send3  ld a,3
        jr .send
.send2  ld a,2
        jr .send
.send1  ld a,1
.send   ld (ix+T_DESK),a
        call wm_retag
        jp wm_paint
.restore
        xor a
.rl     push af
        call win_ix
        jr z,.rn
        res TF_MINIMIZED,(ix+T_FLAGS)
.rn     pop af
        inc a
        cp NWIN
        jr c,.rl
        jp wm_paint
.newterm
        ld hl,#FFFF                     ; for the owner of the top window,
        push hl                         ; or a login prompt on an empty desk
        call wm_top
        pop hl
        jr c,.nobody
        ld l,(ix+T_UID)
        ld h,(ix+T_UID+1)
.nobody ld (wm_req_uid),hl
        ld a,(cur_desk)
        inc a
        ld (wm_req),a
        ld hl,proctab                   ; init serves the request
        jp wakeup

;-----------------------------------------------------------------------------
; wm_mouse - bottom half: SYMBiFACE II PS/2 mouse. 4 counts move the pointer
; one cell. Left button: click a window to focus it, click [x] to close it,
; drag the title bar to move it. Right button on a title bar minimises.
;-----------------------------------------------------------------------------
wm_mouse:
        di
        ld a,(mouse_dx)
        ld d,a
        ld a,(mouse_dy)
        ld e,a
        xor a
        ld (mouse_dx),a
        ld (mouse_dy),a
        ld (mouse_evt),a
        ld a,(mouse_btn)
        ei
        ld (wm_btn),a
        ld hl,gfx_shown                 ; a program's picture: the counts are for GFX_MOUSE
        inc (hl)
        dec (hl)
        jr z,.text
        FARCALL gx_macc                 ; (k1/proc.asm)
        ret
.text   ld a,(ptr_on)
        or a
        ret z
        call ptr_hide
        ld a,(wm_fx)                    ; X: accumulate, 4 counts per column
        add a,d
        ld d,a
        sra a
        sra a
        ld c,a                          ; columns to move
        add a,a
        add a,a
        ld b,a
        ld a,d
        sub b
        ld (wm_fx),a
        ld a,(ptr_x)
        add a,c
        bit 7,a
        jr z,.x1
        xor a
.x1     cp 80
        jr c,.x2
        ld a,79
.x2     ld (ptr_x),a
        ld a,(wm_fy)                    ; Y: up is positive
        add a,e
        ld e,a
        sra a
        sra a
        ld c,a
        add a,a
        add a,a
        ld b,a
        ld a,e
        sub b
        ld (wm_fy),a
        ld a,(ptr_y)
        sub c
        bit 7,a
        jr z,.y1
        xor a
.y1     cp 25
        jr c,.y2
        ld a,24
.y2     ld (ptr_y),a
        ld a,(wm_btn)                   ; button edges
        ld b,a
        ld a,(wm_obtn)
        xor b
        ld c,a                          ; changed
        ld a,b
        ld (wm_obtn),a
        bit 0,c
        jr z,.noleft
        bit 0,b
        jr nz,.press
        ld a,(wm_drag)                  ; release: drop a dragged window
        cp #FF
        jr z,.noleft
        call win_ix
        ld a,#FF
        ld (wm_drag),a
        jr z,.noleft
        ld a,(wm_dragx)
        ld b,a
        ld a,(ptr_x)
        sub b
        jr nc,.dx
        xor a
.dx     ld c,a
        ld a,(ptr_y)
        ld b,a
        call win_place
        jp wm_paint
.press  call wm_hit                     ; A = window under the pointer
        jr c,.noleft
        ld (wo_slot),a
        call wm_raise
        ld a,(wo_slot)
        call win_ix
        ld a,(ix+T_SY)
        dec a
        ld hl,ptr_y
        cp (hl)
        jr nz,.repaint                  ; not on the title bar
        ld a,(ix+T_SX)
        add a,(ix+T_W)
        dec a
        dec a                           ; column of the 'x'
        ld hl,ptr_x
        cp (hl)
        jr z,.closeit
        ld a,(ix+T_SX)
        dec a
        ld b,a
        ld a,(ptr_x)
        sub b
        ld (wm_dragx),a
        ld a,(wo_slot)
        ld (wm_drag),a
.repaint
        jp wm_paint
.closeit
        ld a,(wo_slot)
        jp wm_close
.noleft bit 1,c
        jr z,.show
        bit 1,b
        jr z,.show
        call wm_hit
        jr c,.show
        call win_ix
        ld a,(ix+T_SY)
        dec a
        ld hl,ptr_y
        cp (hl)
        jr nz,.show
        set TF_MINIMIZED,(ix+T_FLAGS)
        jp wm_paint
.show   jp ptr_show

; wm_hit - A = topmost window on screen whose frame contains the pointer.
; CF=1 if none.
wm_hit: ld c,0
        ld d,#FF
        xor a
.loop   push af
        push bc
        push de
        call win_ix
        pop de
        pop bc
        jr z,.next
        call win_shown
        jr nz,.next
        push bc
        push de
        call win_rect
        pop de
        pop bc
        ld a,(ptr_x)
        ld hl,wr_a
        cp (hl)
        jr c,.next
        ld a,(wr_a+2)
        ld hl,ptr_x
        cp (hl)
        jr c,.next
        ld a,(ptr_y)
        ld hl,wr_a+1
        cp (hl)
        jr c,.next
        ld a,(wr_a+3)
        ld hl,ptr_y
        cp (hl)
        jr c,.next
        ld a,(ix+T_ZORD)
        cp c
        jr c,.next
        ld c,a
        pop af
        push af
        ld d,a
.next   pop af
        inc a
        cp NWIN
        jr c,.loop
        ld a,d
        cp #FF
        scf
        ret z
        or a
        ret

;-----------------------------------------------------------------------------
; sys_desk - system call 61, the desktop's module (src/desk/kmod.asm, desktop.md
; section 4). A = operation:
;   0-3 root only, as sys_lang's: 0 B pages for the module (the old one goes):
;       HL = their address in the window; 1 BC bytes (at most 128) from user HL
;       to offset DE of them; 2 on (ENOEXEC: built for another kernel, km_check);
;       3 off (EBUSY while its pictures are in use)
;   4 up: the module's (ENOSYS while it is off)
;-----------------------------------------------------------------------------
sys_desk:
        cp 4
        jr nc,.mod
        push af
        ld a,(ix+P_EUID)
        or (ix+P_EUID+1)
        jr z,.root
        pop af
        ld a,EPERM
        scf
        ret
.root   pop af
        dec a
        jr z,.put
        jp p,.onoff
        push bc                         ; 0: the pages
        call dk_off
        pop bc
        ret c
        push bc
        call pg_alloc_run
        pop bc
        ld a,ENOMEM
        ret c
        ld (dk_page),hl
        ld a,b
        ld (dk_npg),a
        ld a,l
        add a,WIN_BASE >> 8
        ld h,a
        ld l,0
        ld (dk_fc+1),hl
        xor a
        ret
.put    push de
        ld de,kbuf
        push bc
        call ufrom
        pop bc
        pop de
        ld hl,(dk_page)
        ld a,l
        add a,d
        ld l,a
        ld a,e
        ld de,kbuf
        call far_wr
        xor a
        ret
.onoff  dec a
        jr nz,dk_off
        ld a,(dk_npg)
        or a
        ld a,EINVAL
        scf
        ret z
        ld hl,(dk_page)                 ; built for this LOW? (km_check, below)
        ld a,9
        call km_check
        ret c
        ld a,(dk_page+1)                ; on: the bank of the pages
        ld e,a
        ld d,0
        ld hl,bank_tab
        add hl,de
        ld a,(hl)
        ld (dk_fc+3),a
        ld (dk_on),a
        xor a                           ; its init
        jr dk_entry
.mod    push af
        ld a,(dk_on)
        or a
        jr z,.nosys
        ld a,3
        ld (dk_fc+1),a
        pop af
        jr dk_fc
.nosys  pop af
        ld a,ENOSYS
        scf
        ret
;-----------------------------------------------------------------------------
; km_check - a kernel module (the language's, the desktop's) in the pages from page id
; HL: its "KS" and stamp at offset A, against this LOW's (kstamp, tools/kstamp.py).
; CF and A = ENOEXEC: it was built for another kernel.
;-----------------------------------------------------------------------------
km_check:
        ld de,kbuf
        ld bc,4
        call far_rd
        ld a,(kbuf)
        cp "K"
        jr nz,.no
        ld a,(kbuf+1)
        cp "S"
        jr nz,.no
        ld hl,(kbuf+2)
        ld de,(kstamp)
        or a
        sbc hl,de
        ret z
.no     ld a,ENOEXEC
        scf
        ret

; dk_fc - into the module: the entry's low byte goes to dk_fc+1 first
dk_entry:
        ld (dk_fc+1),a
dk_fc:  rst #10                         ; FARCALL, its target and bank patched
        dw #4000
        db 0
        ret
; dk_off - the module goes, and its pages
dk_off: ld a,(dk_on)
        or a
        jr z,.free
        ld a,6
        call dk_entry
        ret c
        xor a
        ld (dk_on),a
.free   ld hl,(dk_page)
        ld a,(dk_npg)
        or a
        jr z,.none
        ld b,a
.page   call pg_free
        inc l
        djnz .page
        xor a
        ld (dk_npg),a
.none   xor a
        ret
dk_page:        dw 0
dk_npg:         db 0
dk_on:          db 0
