;=============================================================================
; LinCPC user bank 1 - init (PID 1) and getty
;
; init owns no state: the kernel tells it which consoles need a getty
; (VT operation 2: a console came on screen, or lost its last process, with
; nothing running on it) and which desktops asked for a new terminal window
; (WM operation 7). In between it reaps the orphans it inherits.
;=============================================================================
IN_ARG          equ 0                   ; 24 bytes: argument text for getty
IN_TICK         equ 24                  ; passes of the main loop since the last sync

cmd_init:
        SYS NR_GETPID
        dec a
        jr z,.pid1
        SAY "not PID 1\n"
        ld a,1
        ret
.pid1   ld a,4
        SYS NR_VT                       ; init itself has no terminal
        ld hl,in_s_null                 ; descriptor 0, and 0-2 of rc's shell:
        ld b,O_RDWR                     ; without them the first file a line of
        SYS NR_OPEN                     ; rc wrote was the output of all of it,
        ld hl,in_s_sh                   ; open until the end
        ld de,in_s_rc                   ; /etc/rc: what root wants done at
        ld bc,in_nullio                 ; every boot (swapon, telnetd ...)
        SYS NR_SPAWN
        xor a
        SYS NR_CLOSE
        xor a
        call in_gettyn                  ; tty1 right away
.loop
.reap   xor a
        ld b,WNOHANG
        SYS NR_WAIT
        jr c,.vt
        or a
        jr nz,.reap
.vt     ld a,2
        SYS NR_VT                       ; A = consoles that want a getty
        ld c,a
        xor a
.vl     srl c
        jr nc,.vn
        push af
        push bc
        call in_gettyn
        pop bc
        pop af
.vn     inc a
        cp NVT
        jr c,.vl
        ld a,7
        SYS NR_WM                       ; a desktop asked for a terminal?
        jr c,.nap
        or a
        jr z,.nap
        ld c,a                          ; desktop
        push hl                         ; uid it is for (#FFFF: login prompt)
        xor a
        SYS NR_WM                       ; open the window -> A = pts number
        pop de
        jr c,.nap
        add a,NVT
        call in_getty
.nap    ld hl,IN_TICK                   ; every ten seconds or so: write the
        call ivar                       ; root file system to the SD card if
        inc (hl)                        ; something changed
        ld a,(hl)
        cp 20
        jr c,.sleep
        ld (hl),0
        ld a,1                          ; (an SD card only: see sys_sync)
        SYS NR_SYNC
.sleep  ld hl,HZ/2
        SYS NR_SLEEP                    ; the kernel wakes init early
        jp .loop

; in_getty - A = terminal (0-5 tty1-6, 6-13 pts0-7), DE = uid of a session
; that needs no password (window opened from a running session) or #FFFF
in_gettyn:
        ld de,#FFFF
in_getty:
        ld c,a
        push de
        ld hl,IN_ARG
        call ivar
        push hl
        ex de,hl
        ld hl,str_tty
        ld a,c
        cp NVT
        ld a,'1'
        jr c,.name
        ld hl,str_pts
        ld a,'0'-NVT
.name   add a,c
        push af
        call strcpy
        pop af
        ld (de),a
        inc de
        xor a
        ld (de),a
        pop bc                          ; BC = argument buffer
        pop hl                          ; uid
        ld a,h
        and l
        inc a
        jr z,.spawn
        ld a,' '
        ld (de),a
        inc de
        call ap_dec
.spawn  ld d,b
        ld e,c
        ld hl,str_getty
        ld bc,in_attr
        SYS NR_SPAWN
        ret
in_attr:
        db #FF,#FF,#FF,1                ; no descriptors, own process group
in_s_null:
        db "/dev/null"
in_nullio:
        db 0,0,0,1                      ; (the first is the end of the name, too)
in_s_sh:
        db "/bin/sh",0
in_s_rc:
        db "/etc/rc",0
str_getty:
        db "/sbin/getty",0
str_tty:
        db "tty",0
str_pts:
        db "pts",0

;-----------------------------------------------------------------------------
; getty <tty1..tty6 | pts0..pts7> [uid]
; Takes the terminal as controlling terminal, opens it as descriptors 0-2,
; resets its line discipline and hands over to login.
;-----------------------------------------------------------------------------
GT_PATH         equ 0                   ; 24 bytes

cmd_getty:
        call arg_next
        ld a,1
        ret z
        push hl                         ; rest: optional uid
        push de                         ; terminal name
        ld a,(de)
        inc de
        inc de
        inc de
        cp 'p'
        ld a,(de)
        jr z,.pts
        sub '1'
        ld b,a
        ld a,3                          ; create the console and attach
        jr .vt
.pts    sub '0'-NVT
        ld b,a
        ld a,5                          ; attach to the window's terminal
.vt     SYS NR_VT
        jr nc,.open
        pop de
        pop hl
        ld a,1                          ; busy or gone: nothing to do
        ret
.open   ld hl,GT_PATH
        call ivar
        push hl
        ex de,hl
        ld hl,str_devdir
        call strcpy
        pop bc
        pop hl                          ; terminal name
        push bc
        call strcpy
        pop hl
        ld b,O_RDWR
        SYS NR_OPEN                     ; descriptor 0
        jr nc,.fds
        pop hl
        ld a,1
        ret
.fds    xor a
        ld b,1
        SYS NR_DUP2
        xor a
        ld b,2
        SYS NR_DUP2
        SYS NR_GETPID                   ; C = our process group
        xor a
        ld b,TIOCSPGRP
        SYS NR_IOCTL
        xor a
        ld b,TIOCSLOGIN                 ; nobody is logged in here now
        ld c,a
        ld h,a
        ld l,a
        SYS NR_IOCTL
        xor a
        ld b,TIOCSFLAGS
        ld c,COOKED
        SYS NR_IOCTL
        xor a
        ld b,TIOCFLUSH
        SYS NR_IOCTL
        ld hl,str_reset                 ; reset the terminal
        call puts
        pop hl
        call arg_next
        jr z,.issue
        push de                         ; uid text: login -f <uid>
        ld hl,GT_PATH
        call ivar
        push hl
        ex de,hl
        ld hl,str_dashf
        call strcpy
        pop bc
        pop hl
        push bc
        call strcpy
        pop de
        jr .login
.issue  ld hl,str_issue
        call cat_file
        ld de,0
.login  ld hl,str_login
        SYS NR_EXEC
        ld a,1
        ret
str_reset:
        db 27,"c",0
str_devdir:
        db "/dev/",0
str_dashf:
        db "-f ",0
str_issue:
        db "/etc/issue",0
str_login:
        db "/bin/login",0
