;=============================================================================
; LinCPC user bank 2 - service: the programs that stay and answer
;
; service                                   every service, and whether it is up
; service <name> start|stop|restart|status  (starting and stopping: root)
;
; /etc/svctab names them, a line each: "name:/the/program its arguments".
; A service is a program like any other, one that runs until it is told to
; end; it needs to know nothing about terminals. To start one, service lets
; go of its own terminal and starts the program, which so has none, with
; /dev/null for its input and /var/log/<name>.log for what it writes (if it
; does not stay, that is shown: it says why). Nothing is written down about it: a
; service is up when a process without a terminal has the name of its
; program, and that is the process "stop" ends (SIGTERM, then SIGKILL if it
; does not go). telnetd, which leaves a second stage behind by itself, is
; found the same way.
;
; A system restored from an older LINCPC.SAV has no /etc/svctab: root's
; first use of service writes the one LinCPC comes with.
;=============================================================================
SVC_NAME        equ 0                   ; 2: the service asked for (0: all)
SVC_OP          equ 2                   ; 0 list, 1 status, 2 start, 3 stop, 4 restart
SVC_CMD         equ 3                   ; 2: its program
SVC_ARGS        equ 5                   ; 2: and arguments (0: none)
SVC_ATTR        equ 7                   ; 4: descriptors of the new process
SVC_N           equ 11                  ; signals sent so far
SVC_FOUND       equ 12                  ; lines dealt with
SVC_RC          equ 13                  ; exit status
SVC_RD          equ 16                  ; 68: the reader of /etc/svctab
SVC_PN          equ 84                  ; 9: the name its process has
SVC_LINE        equ 96                  ; 96: a line of the table; then the name alone
SVC_PS          equ 192                 ; 64: a process; a piece of the log
SVC_LOG         equ 256                 ; 24: /var/log/<name>.log

cmd_service:
        xor a
        ld (iy+SVC_OP),a
        ld (iy+SVC_NAME),a
        ld (iy+SVC_NAME+1),a
        ld (iy+SVC_FOUND),a
        ld (iy+SVC_RC),a
        call u_skip
        or a
        jr z,.table
        ld (iy+SVC_NAME),l
        ld (iy+SVC_NAME+1),h
.word   ld a,(hl)
        or a
        jr z,.usage
        inc hl
        cp ' '
        jr nz,.word
        dec hl
        ld (hl),0
        inc hl
        call u_skip
        ld de,sv_ops
        ld b,1
.op     push de
        push bc
        call u_wordeq
        pop bc
        pop de
        jr z,.have
.skip   ld a,(de)
        inc de
        or a
        jr nz,.skip
        inc b
        ld a,(de)
        or a
        jr nz,.op
.usage  ld hl,sv_s_usage
        jp u_usage
.have   ld (iy+SVC_OP),b
.table  ld hl,sv_s_tab
        ld b,O_RDONLY
        SYS NR_OPEN
        jr nc,.open
        call sv_default                 ; there is none: write it, if we may
        ld hl,sv_s_tab
        ld b,O_RDONLY
        SYS NR_OPEN
        jp c,die
.open   ld hl,SVC_RD
        call ivar
        ld (hl),a
        inc hl
        ld (hl),0
        ld a,(iy+SVC_OP)
        cp 2
        jr c,.line
        SYS NR_GETUID
        ld a,d
        or e
        ld a,EPERM
        ld hl,sv_s_service
        jp nz,die
.line   ld hl,SVC_RD
        call ivar
        push hl
        pop ix
        ld hl,SVC_LINE
        call ivar
        ld b,96
        call rd_line
        jr c,.end
        ld hl,SVC_LINE
        call ivar
        ld a,(hl)
        or a
        jr z,.line
        cp '#'
        jr z,.line
        call sv_entry
        jr nz,.line
        inc (iy+SVC_FOUND)
        call sv_do
        jr .line
.end    ld a,(iy+SVC_RD)
        SYS NR_CLOSE
        ld a,(iy+SVC_FOUND)
        or a
        jr nz,.rc
        ld l,(iy+SVC_NAME)
        ld h,(iy+SVC_NAME+1)
        ld a,h
        or l
        jr z,.rc
        push hl
        ld hl,sv_s_pre
        call eputs
        pop hl
        call eputs
        ld hl,sv_s_none
        call eputs
        ld a,1
        ret
.rc     ld a,(iy+SVC_RC)
        ret

; sv_default - write the /etc/svctab that LinCPC comes with
sv_default:
        ld hl,sv_s_tab
        ld b,O_WRONLY|O_CREAT|O_EXCL
        ld de,#1A4
        SYS NR_OPEN
        ret c
        push af
        ld hl,sv_tab
        ld bc,sv_tab_end-sv_tab
        SYS NR_WRITE
        pop af
        SYS NR_CLOSE
        ret

; sv_entry - HL = a line "name:program arguments". Z if it is the service
; asked for: the line then ends behind the name, SVC_CMD and SVC_ARGS are the
; program and its arguments, SVC_PN the name its process has
sv_entry:
        push hl
.c      ld a,(hl)
        or a
        jr z,.bad
        cp ':'
        jr z,.colon
        inc hl
        jr .c
.colon  ld (hl),0
        inc hl
        call u_skip
        ld (iy+SVC_CMD),l
        ld (iy+SVC_CMD+1),h
        ld d,h
        ld e,l                          ; DE = the last part of the path
.p      ld a,(hl)
        or a
        jr z,.pend
        cp ' '
        jr z,.pend
        inc hl
        cp '/'
        jr nz,.p
        ld d,h
        ld e,l
        jr .p
.pend   ld (iy+SVC_ARGS),0
        ld (iy+SVC_ARGS+1),0
        or a
        jr z,.noargs
        ld (hl),0
        inc hl
        call u_skip
        or a
        jr z,.noargs
        ld (iy+SVC_ARGS),l
        ld (iy+SVC_ARGS+1),h
.noargs ld hl,SVC_PN
        call ivar
        ex de,hl
        ld b,8
        call u_strn
        pop hl
        ld e,(iy+SVC_NAME)
        ld d,(iy+SVC_NAME+1)
        ld a,d
        or e
        ret z                           ; all of them
.eq     ld a,(de)
        cp (hl)
        ret nz
        or a
        ret z
        inc hl
        inc de
        jr .eq
.bad    pop hl
        or 1
        ret

; sv_find - the process of the service: one without a terminal that has the
; name SVC_PN. out: A = its pid. CF=1: there is none
sv_find:
        ld c,0
.loop   push bc
        ld hl,SVC_PS
        call ivar
        push hl
        ld a,SI_PROC
        SYS NR_SYSINFO
        pop ix
        pop bc
        ld a,(ix+P_STATE)
        or a
        jr z,.next
        cp ST_ZOMBIE
        jr z,.next
        ld a,(ix+P_TTY)
        cp NTERM
        jr c,.next
        push bc
        ld hl,SVC_PN
        call ivar
        ex de,hl
        push ix
        pop hl
        ld bc,P_NAME
        add hl,bc
        ld b,8
.cmp    ld a,(de)
        cp (hl)
        jr nz,.diff
        or a
        jr z,.same
        inc hl
        inc de
        djnz .cmp
.same   pop bc
        ld a,(ix+P_PID)
        or a
        ret
.diff   pop bc
.next   inc c
        ld a,c
        cp NPROC
        jr c,.loop
        scf
        ret

; sv_state - say whether the service is up. CF=1: it is not
sv_state:
        ld hl,SVC_LINE
        call ivar
        call puts
        SAY ": "
        call sv_find
        jr c,.down
        push af
        SAY "running, pid "
        pop af
        ld l,a
        ld h,0
        call put_dec
        call newline
        or a
        ret
.down   SAY "stopped"
        call newline
        scf
        ret

sv_do:  ld a,(iy+SVC_OP)
        cp 2
        jr z,sv_start
        jr nc,.stop
        call sv_state
        ret nc
        ld a,(iy+SVC_OP)
        or a
        ret z
        ld (iy+SVC_RC),3                 ; "status" of one that is down
        ret
.stop   push af
        call sv_stop
        pop af
        cp 4
        jr z,sv_start
        jp sv_state

; sv_stop - end the process of the service, if there is one
sv_stop:
        ld (iy+SVC_N),0
.again  call sv_find
        ccf
        ret nc
        ld e,a
        ld c,SIGTERM
        ld a,(iy+SVC_N)
        cp 6
        jr c,.send
        ld c,SIGKILL
        cp 12
        jr nc,.stays
.send   ld a,e
        ld b,0
        SYS NR_KILL
        jr c,.err
        inc (iy+SVC_N)
        ld hl,HZ/2
        SYS NR_SLEEP
        jr .again
.stays  ld a,EBUSY
.err    ld (iy+SVC_RC),1
        ld hl,SVC_LINE
        call ivar
        jp perror

; sv_start - start the program of the service, unless it is up, and say
; what came of it. What the program writes goes to /var/log/<name>.log, and
; is shown if it does not stay.
sv_start:
        call sv_find
        jp nc,sv_state
        ld hl,sv_s_null
        ld b,O_RDWR
        SYS NR_OPEN
        jr nc,.fd
        ld a,#FF
.fd     ld (iy+SVC_ATTR),a
        ld (iy+SVC_ATTR+1),a
        ld (iy+SVC_ATTR+2),a
        ld (iy+SVC_ATTR+3),1            ; a process group of its own
        call sv_log
        ld b,O_WRONLY|O_CREAT|O_TRUNC
        ld de,#1A0
        SYS NR_OPEN
        jr c,.nolog
        ld (iy+SVC_ATTR+1),a
        ld (iy+SVC_ATTR+2),a
.nolog  ld a,4
        SYS NR_VT                       ; no terminal for us, so none for it
        ld hl,SVC_ATTR
        call ivar
        ld b,h
        ld c,l
        ld l,(iy+SVC_CMD)
        ld h,(iy+SVC_CMD+1)
        ld e,(iy+SVC_ARGS)
        ld d,(iy+SVC_ARGS+1)
        SYS NR_SPAWN
        push af
        ld a,(iy+SVC_ATTR+1)
        cp (iy+SVC_ATTR)
        jr z,.one
        SYS NR_CLOSE
.one    ld a,(iy+SVC_ATTR)
        cp #FF
        jr z,.closed
        SYS NR_CLOSE
.closed pop af
        jp c,sv_stop.err
        ld hl,HZ*2                      ; one that cannot work ends at once
        SYS NR_SLEEP
        call sv_find
        jp nc,sv_state
        ld hl,SVC_LINE
        call ivar
        call puts
        SAY ": did not start"
        call newline
        ld (iy+SVC_RC),1
        call sv_log                     ; and why not, if it said so
        ld b,O_RDONLY
        SYS NR_OPEN
        ret c
        ld e,a
.copy   push de
        ld hl,SVC_PS
        call ivar
        ld bc,64
        ld a,e
        SYS NR_READ
        pop de
        jr c,.end
        ld a,b
        or c
        jr z,.end
        push de
        ld hl,SVC_PS
        call ivar
        ld a,1
        SYS NR_WRITE
        pop de
        jr .copy
.end    ld a,e
        SYS NR_CLOSE
        ret

; sv_log - HL = "/var/log/<name>.log", the name being the service's
sv_log: ld hl,SVC_LOG
        call ivar
        push hl
        ex de,hl
        ld hl,sv_s_log
        call strcpy
        ld hl,SVC_LINE
        call ivar
        ld b,10
        call u_strn
        ld hl,sv_s_ext
        call strcpy
        pop hl
        ret

sv_ops:         db "status",0,"start",0,"stop",0,"restart",0,0
sv_s_usage:     db "usage: service [name start|stop|restart|status]",10,0
sv_s_tab:       db "/etc/svctab",0
sv_s_null:      db "/dev/null",0
sv_s_log:       db "/var/log/",0
sv_s_ext:       db ".log",0
sv_s_service:   db "service",0
sv_s_pre:       db "service: ",0
sv_s_none:      db ": no such service in /etc/svctab",10,0
sv_tab:         incbin "../../rootfs/etc/svctab"
sv_tab_end:
