;=============================================================================
; LinCPC kernel code in user bank 1 (bank 2 is full) - gfx: a program takes the screen, in Mode 0, 1 or 2
; (gamemodes.md)
;
; The process in the foreground of the console on the screen may take it
; (GFX_OPEN). From then on the console draws nothing: its terminal is not
; TF_VISIBLE, so what is written to it goes into its cells only, and the
; status bar waits. The program draws with the routines at GFX_BLIT
; (low/ulib.asm), which work only for it and only while its picture is shown.
;
; It gives the screen back with GFX_CLOSE, and when it ends or execs
; (gfx_gone): Mode 2, the console's colours, and the console as it was.
; When the user switches to another console or a desktop meanwhile
; (disp_switch calls gx_hide), the picture is lost and the program goes on;
; GFX_WAIT then sleeps until the user comes back, and answers 1 then: the
; screen is blank, in the program's mode and colours, and it redraws.
;=============================================================================

; sys_gfx - A = request, C = mode, HL = buffer or offset.
; out: BC = the answer; CF=1 A = errno
sys_gfx:
        ld (gx_hl),hl
        ld b,a                          ; B = the request (gx_mine keeps it)
        ld a,c
        ld (gx_c),a
        ld a,b
        or a
        jr z,gx_open                    ; GFX_OPEN
        call gx_mine
        ld a,b
        jr z,.mine
        cp GFX_STATE
        jr nz,gx_inval                  ; the rest: only for the holder
        ld bc,2
        xor a
        ret
.mine   dec a
        jp z,gx_close
        dec a
        jp z,gx_inks
        dec a
        jp z,gx_wait
        dec a
.keys   jp z,gx_keys                    ; (k2/gfxmore.asm puts its own here)
        dec a
        jp z,gx_scroll
        dec a
        jp z,gx_state
        dec a
        jr z,.press
        dec a
        jr nz,gx_inval
        FARCALL gx_mouse                ; GFX_MOUSE: in bank 2 (k2/disp.asm)
        ret
.press  FARCALL gx_press                ; GFX_PRESS: in bank 1 (bank 2 has no room)
        ret
; gx_inval - no such request here; from GFX_LOOK up they are k2/gfxmore.asm's (a RAM expansion)
gx_inval:
        ld a,(nbanks)
        cp 6
        jp nc,gx_more
gx_bad: ld a,EINVAL
        scf
        ret

; gx_slot - A = the slot of the current process + 1
gx_slot:
        push hl
        push de
        ld hl,(cur_proc)
        ld de,-proctab
        add hl,de
        add hl,hl
        add hl,hl
        ld a,h
        inc a
        pop de
        pop hl
        ret

; gx_mine - Z if the current process holds the screen. Keeps BC, DE, HL.
gx_mine:
        call gx_slot
        push hl
        ld hl,gfx_owner
        cp (hl)
        pop hl
        ret

gx_open:
        ld a,(gx_c)
        cp 3
        jr nc,gx_bad
        call gx_mine
        jr z,.again                     ; another mode, the same holder
        ld a,(gfx_owner)
        or a
        ld a,EBUSY
        scf
        ret nz
        ld ix,(cur_proc)                ; the console on the screen, in its
        ld a,(ix+P_TTY)                 ; foreground
        cp NVT
        jr nc,.notty
        ld b,a
        ld a,(disp_cur)
        cp b
        jr nz,.notty
        ld a,b
        call term_ix
        ld hl,(cur_proc)
        ld de,P_PGID
        add hl,de
        ld a,(ix+T_PGID)
        cp (hl)
        jr nz,.notty
        ld a,(ix+T_LFLAGS)              ; its keys are the game's: no echo
        and 1<<TL_ECHO
        ld (gx_echo),a
        res TL_ECHO,(ix+T_LFLAGS)
        ld a,b
        ld (gfx_term),a
        call gx_slot
        ld (gfx_owner),a
        ld hl,gx_default                ; the firmware's colours, on black
        ld de,gfx_pal
        ld bc,17
        ldir
.again  ld a,(gx_c)
        ld (gfx_mode),a
        ld hl,0
        ld (gfx_off),hl
        xor a
        ld (gfx_lost),a
        call gx_show
        jp gx_ok
.notty  ld a,ENOTTY
        scf
        ret

; gx_show - the holder's picture on the screen: its console stops drawing,
; its mode and colours, a blank screen
gx_show:
        ld a,(gfx_term)
        call term_ix
        res TF_VISIBLE,(ix+T_FLAGS)
        res TF_CURDRAWN,(ix+T_FLAGS)
        xor a
        ld (ptr_on),a
        ld (ptr_drawn),a
        ld a,(gfx_mode)
        or #8C
        ld (ga_mode),a
        ld bc,#7F00
        out (c),a
        call gx_pens
        call scr_wipe
        ld hl,(gfx_off)
        call crtc_set_hl
        ld a,1
        ld (gfx_shown),a
        ret

; gx_pens - gfx_pal to the gate array
gx_pens:
        ld hl,gfx_pal
        ld e,0
.pen    ld bc,#7F00
        out (c),e
        ld a,(hl)
        out (c),a
        inc hl
        inc e
        ld a,e
        cp 17
        jr c,.pen
        ret                             ; (pen 16 is the border: #10)

; gx_hide - the holder's picture goes: Mode 2 and the consoles' colours
; (the caller shows a console or a desktop next)
gx_hide:
        ld a,(gfx_shown)
        or a
        ret z
        xor a
        ld (gfx_shown),a
        ld a,GA_M2_ROMOFF
        ld (ga_mode),a
        ld bc,#7F00
        out (c),a
        ld hl,gx_mode2
        ld d,3
.pen    ld a,(hl)
        out (c),a
        inc hl
        ld a,(hl)
        out (c),a
        inc hl
        dec d
        jr nz,.pen
        ret

; gx_back - disp_switch shows the holder's console again: its picture,
; blank, and GFX_WAIT tells it to redraw
gx_back:
        ld a,1
        ld (gfx_lost),a
        call gx_show
        ld hl,gfx_owner
        jp wakeup

gx_close:
        call gfx_release
gx_ok:  ld bc,0
        xor a
        ret

; gfx_release - the holder lets go: its console comes back if it was shown
gfx_release:
        ld a,(gfx_term)                 ; the keys of the game are not the
        call term_ix                    ; shell's: what waits is dropped
        xor a
        ld (ix+T_IQH),a
        ld (ix+T_IQT),a
        ld (ix+T_LLEN),a
        ld (ix+T_LRDY),a
        ld a,(gx_echo)                  ; the echo as it was
        or (ix+T_LFLAGS)
        ld (ix+T_LFLAGS),a
        ld a,(kev_head)                 ; and what the scan has queued
        ld (kev_tail),a
        ld a,(gfx_shown)
        push af
        call gx_hide
        xor a
        ld (gfx_owner),a
        ld hl,gfx_owner                 ; (nobody waits on it any more)
        call wakeup
        pop af
        or a
        ret z
        ld a,(gfx_term)
        FARCALL disp_switch
        ret

; gfx_gone - the current process ends or execs: what it held goes back,
; the screen and the sound
gfx_gone:
        call snd_gone                   ; and the sound (k2/snd.asm)
        call gx_mine
        ret nz
        jr gfx_release

gx_inks:
        ld hl,(gx_hl)
        ld de,kbuf
        ld bc,17
        call ufrom
        ld hl,kbuf
        ld de,gfx_pal
        ld b,17
.ink    ld a,(hl)
        cp 27
        jr c,.ok
        xor a
.ok     push hl
        ld hl,gx_colours
        add a,l
        ld l,a
        jr nc,.nc
        inc h
.nc     ld a,(hl)
        pop hl
        ld (de),a
        inc hl
        inc de
        djnz .ink
        ld a,(gfx_shown)
        or a
        call nz,gx_pens
        jr gx_ok

gx_wait:
.away   ld a,(gfx_shown)                ; while the user is elsewhere: sleep
        or a
        jr nz,.here
        ld hl,gfx_owner
        ld de,0
        call ksleep
        ret c                           ; EINTR
        call gx_mine
        jr z,.away
        jp gx_bad
.here   ld hl,1                         ; one frame
        call sys_sleep
        ret c
        ld a,(gfx_lost)
        ld c,a
        ld b,0
        xor a
        ld (gfx_lost),a
        ret

gx_keys:
        ld hl,kbd_new                   ; the matrix as the 50 Hz scan saw it,
        ld de,kbuf                      ; 1 for a key that is down
        ld b,10
.key    ld a,(hl)
        cpl
        ld (de),a
        inc hl
        inc de
        djnz .key
.out    ld hl,kbuf
        ld de,(gx_hl)
        ld bc,10
        call uto
        jp gx_ok

gx_scroll:
        ld hl,(gx_hl)
        ld a,h
        and 7
        ld h,a
        res 0,l
        ld (gfx_off),hl
        ld a,(gfx_shown)
        or a
        call nz,crtc_set_hl
        jp gx_ok

gx_state:
        ld a,(gfx_shown)
        xor 1
        ld c,a
        ld b,0
        xor a
        ret

; the firmware's colours 0-26 as the gate array wants them (#40 + its own number)
gx_colours:
        db #54,#44,#55,#5C,#58,#5D,#4C,#45,#4D,#56,#46,#57,#5E,#40
        db #5F,#4E,#47,#4F,#52,#42,#53,#5A,#59,#5B,#4A,#43,#4B
; pens 0-15 and border at GFX_OPEN: the firmware's, with black for pen 0 and
; the border (Mode 1 shows black, yellow, cyan, red)
gx_default:
        db #54,#4A,#53,#4C,#4B,#54,#55,#4D,#46,#5E,#5F,#47,#52,#59,#44,#47
        db #54
; what the consoles use (core.asm, hw_init)
gx_mode2:
        db #00,#54,#01,#4B,#10,#54
