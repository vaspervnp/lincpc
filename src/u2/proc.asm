;=============================================================================
; LinCPC user bank 2 - process tools
;   ps top kill nice sleep watch
;=============================================================================
TOP_DJ          equ 0                   ; jiffies since the last frame
TOP_J           equ 1                   ; 2: jiffy counter at the last frame
TOP_I           equ 3                   ; 2: idle ticks at the last frame
TOP_KEY         equ 5
PS_BUF          equ 8                   ; 64: copy of a process table entry
PS_NB           equ 72                  ; 128: passwd lookups
TOP_LOAD        equ 200                 ; 10: sysinfo scratch
TOP_PREV        equ 210                 ; NPROC * 2: cpu time at the last frame

; div24 - E:HL / C -> quotient E:HL, remainder A
div24:  xor a
        ld b,24
.loop   add hl,hl
        rl e
        rla
        cp c
        jr c,.next
        sub c
        inc l
.next   djnz .loop
        ret

; ps_time - IX = process entry: cpu time as "mmm:ss"
ps_time:
        ld l,(ix+P_TIME)
        ld h,(ix+P_TIME+1)
        ld e,(ix+P_TIME+2)
        ld c,HZ
        call div24                      ; HL = seconds
        ld e,0
        ld c,60
        call div24
        push af
        ld a,4
        call put_dec_w
        ld a,':'
        call putc
        pop af
        jp put_dec2

; ps_user - effective user of process IX, 9 columns
ps_user:
        ld hl,PS_NB
        call ivar
        ex de,hl
        ld l,(ix+P_EUID)
        ld h,(ix+P_EUID+1)
        call uid_name
        ld a,9
        jp puts_pad

; ps_stat - A = one letter for the state of process IX
ps_stat:
        ld a,'T'
        bit PF_STOPPED,(ix+P_FLAGS)
        ret nz
        ld a,(ix+P_STATE)
        cp ST_ZOMBIE
        ld a,'Z'
        ret z
        ld a,(ix+P_STATE)
        cp ST_SLEEPING
        ld a,'R'
        ret c
        ld a,'S'
        ret

; ps_name - the command name of process IX
ps_name:
        ld (ix+P_NAME+8),0
        push ix
        pop hl
        ld de,P_NAME
        add hl,de
        jp puts

; ps_get - C = slot: IX = copy of the entry. Z if the slot is free.
ps_get: ld hl,PS_BUF
        call ivar
        push hl
        ld a,SI_PROC
        SYS NR_SYSINFO
        pop ix
        ld a,(ix+P_STATE)
        or a
        ret

;-----------------------------------------------------------------------------
; ps - every process: PID PPID UID TTY WSID STAT TIME CMD
;-----------------------------------------------------------------------------
cmd_ps: ld hl,ps_s_head
        call puts
        ld c,0
.loop   push bc
        call ps_get
        call nz,.line
        pop bc
        inc c
        ld a,c
        cp NPROC
        jr c,.loop
        xor a
        ret
.line   ld l,(ix+P_PID)
        ld h,0
        ld a,4
        call put_dec_w
        ld l,(ix+P_PPID)
        ld h,0
        ld a,5
        call put_dec_w
        ld a,' '
        call putc
        call ps_user
        ld a,(ix+P_TTY)
        cp NTERM
        jr nc,.notty
        cp NVT
        jr nc,.pts
        SAY "tty"
        add a,'1'
        call putc
        SAY "  "
        jr .ws
.pts    SAY "pts/"
        add a,'0'-NVT
        call putc
        ld a,' '
        call putc
        jr .ws
.notty  SAY "?     "
.ws     ld a,(ix+P_WSID)
        or a
        ld a,'-'
        jr z,.wsput
        ld a,(ix+P_WSID)
        add a,'0'
.wsput  call putc
        SAY "    "
        call ps_stat
        call putc
        ld a,(ix+P_NICE)
        cp 20
        ld a,' '
        jr z,.pri
        ld a,'N'
        jr nc,.pri
        ld a,'<'
.pri    call putc
        SAY "  "
        call ps_time
        ld a,' '
        call putc
        call ps_name
        jp newline
ps_s_head:
        db " PID PPID UID      TTY   WSID STAT   TIME CMD",10,0

;-----------------------------------------------------------------------------
; top - processes and load, redrawn every two seconds; q or Ctrl+C leaves
;-----------------------------------------------------------------------------
cmd_top:
        xor a
        ld b,TIOCSFLAGS
        ld c,(1<<TL_ISIG)|(1<<TL_NDELAY)
        SYS NR_IOCTL
        ld hl,TOP_LOAD
        call ivar
        ld b,10+NPROC*2
.zero   ld (hl),0
        inc hl
        djnz .zero
        xor a
        ld (iy+TOP_J),a
        ld (iy+TOP_J+1),a
        ld (iy+TOP_I),a
        ld (iy+TOP_I+1),a
.frame  ld hl,top_s_home
        call puts
        ld hl,TOP_LOAD                  ; jiffies and idle ticks
        call ivar
        push hl
        ld a,SI_LOAD
        SYS NR_SYSINFO
        pop hl
        ld e,(hl)
        inc hl
        ld d,(hl)                       ; DE = jiffies (low word)
        inc hl
        inc hl
        inc hl
        ld c,(hl)
        inc hl
        ld b,(hl)                       ; BC = idle ticks
        push bc
        ld l,(iy+TOP_J)
        ld h,(iy+TOP_J+1)
        ld (iy+TOP_J),e
        ld (iy+TOP_J+1),d
        ex de,hl
        or a
        sbc hl,de                       ; jiffies since the last frame
        ld a,h
        or a
        jr z,.dj
        ld l,255
.dj     ld a,l
        or a
        jr nz,.dj1
        inc a
.dj1    ld (iy+TOP_DJ),a
        pop hl                          ; idle now
        ld e,(iy+TOP_I)
        ld d,(iy+TOP_I+1)
        ld (iy+TOP_I),l
        ld (iy+TOP_I+1),h
        or a
        sbc hl,de                       ; idle ticks since the last frame
        ld a,h
        or a
        jr z,.di
        ld l,255
.di     ld a,(iy+TOP_DJ)
        sub l
        jr nc,.busy
        xor a
.busy   call top_pct                    ; A = busy jiffies -> percent
        push af
        SAY "top - up "
        SYS NR_UPTIME                   ; DE:HL jiffies
        ld c,HZ
        call div24                      ; HL = seconds (18 hours wrap)
        ld e,0
        ld c,60
        call div24
        push af
        ld e,0
        ld c,60
        call div24
        push af
        call put_dec
        ld a,':'
        call putc
        pop af
        call put_dec2
        ld a,':'
        call putc
        pop af
        call put_dec2
        SAY "  cpu "
        pop af
        ld l,a
        ld h,0
        call put_dec
        SAY "% busy"
        ld hl,top_s_eol
        call puts
        ld hl,TOP_LOAD
        call ivar
        push hl
        xor a
        SYS NR_SYSINFO                  ; SI_MEM
        pop ix
        SAY "Mem: "
        ld l,(ix+2)
        ld h,(ix+3)
        call top_kb
        SAY "K pool, "
        ld l,(ix+4)
        ld h,(ix+5)
        call top_kb
        SAY "K free   tasks: "
        ld l,(ix+8)
        ld h,0
        call put_dec
        SAY "   process pages free: "
        ld l,(ix+7)
        ld h,0
        call put_dec
        ld hl,top_s_eol
        call puts
        ld hl,top_s_head
        call puts
        ld c,0
.loop   push bc
        call ps_get
        call nz,.line
        pop bc
        inc c
        ld a,c
        cp NPROC
        jr c,.loop
        ld hl,top_s_end
        call puts
        ld b,20                         ; two seconds, listening for 'q'
.wait   push bc
        ld hl,HZ/10
        SYS NR_SLEEP
        ld hl,TOP_KEY
        call ivar
        push hl
        ld bc,1
        xor a
        SYS NR_READ
        pop hl
        pop de
        jr c,.nokey
        ld a,b
        or c
        jr z,.nokey
        ld a,(hl)
        cp 'q'
        jr z,.quit
.nokey  ld b,d
        djnz .wait
        jp .frame
.quit   xor a
        ld b,TIOCSFLAGS
        ld c,COOKED
        SYS NR_IOCTL
        xor a
        ret
; one process: C = slot (on the stack of the caller), IX = entry
.line   ld l,(ix+P_PID)
        ld h,0
        ld a,4
        call put_dec_w
        ld a,' '
        call putc
        call ps_user
        ld a,(ix+P_NICE)
        sub 20
        jr nc,.nice
        neg
        push af
        ld a,'-'
        call putc
        pop af
        jr .nice2
.nice   push af
        ld a,' '
        call putc
        pop af
.nice2  call put_dec2
        ld a,' '
        call putc
        call ps_stat
        call putc
        ld hl,2                         ; the caller pushed BC: C = slot
        add hl,sp
        ld a,(hl)
        add a,a
        ld e,a
        ld d,0
        ld hl,TOP_PREV
        call ivar
        add hl,de
        ld e,(hl)
        inc hl
        ld d,(hl)                       ; cpu time one frame ago
        ld a,(ix+P_TIME+1)
        ld (hl),a
        dec hl
        ld a,(ix+P_TIME)
        ld (hl),a
        ld l,a
        ld h,(ix+P_TIME+1)
        or a
        sbc hl,de
        ld a,h
        or a
        jr z,.used
        ld l,0                          ; a new process in this slot
.used   ld a,l
        call top_pct
        ld l,a
        ld h,0
        ld a,5
        call put_dec_w
        ld a,' '
        call putc
        call ps_time
        ld a,' '
        call putc
        call ps_name
        ld hl,top_s_eol
        jp puts

; top_pct - A = jiffies out of TOP_DJ -> A = percent (0-100)
top_pct:
        ld h,0
        ld l,a
        ld d,h
        ld e,l
        add hl,hl
        add hl,hl
        add hl,de                       ; * 5
        ld d,h
        ld e,l
        add hl,hl
        add hl,hl
        add hl,de                       ; * 25
        add hl,hl
        add hl,hl                       ; * 100
        ld e,0
        ld c,(iy+TOP_DJ)
        call div24
        ld a,h
        or a
        ld a,l
        jr nz,.full
        cp 101
        ret c
.full   ld a,100
        ret

top_kb: srl h                           ; 256 byte pages -> K
        rr l
        srl h
        rr l
        jp put_dec
top_s_home:
        db 27,"[H",0
top_s_eol:
        db 27,"[K",10,0
top_s_end:
        db 27,"[J",0
top_s_head:
        db " PID USER      NI S %CPU   TIME CMD",27,"[K",10,0

;-----------------------------------------------------------------------------
; kill [-signal] pid...       kill -l
;-----------------------------------------------------------------------------
cmd_kill:
        ld (iy+0),SIGTERM
        call u_skip
        cp '-'
        jr nz,.pids
        inc hl
        ld a,(hl)
        cp 'l'
        jr z,.list
        sub '0'
        cp 10
        jr nc,.name
        call atoi
        ld (iy+0),e
        jr .pids
.name   ld de,kl_names
.entry  ld a,(de)
        or a
        jr z,.usage
        push de
        call u_wordeq
        pop de
        push af
.skip   ld a,(de)
        inc de
        or a
        jr nz,.skip
        pop af
        jr z,.found
        inc de
        jr .entry
.found  ld a,(de)
        ld (iy+0),a
.word   ld a,(hl)                       ; behind the signal name
        or a
        jr z,.pids
        cp ' '
        jr z,.pids
        inc hl
        jr .word
.pids   ld bc,.one
        ld de,kl_s_usage
        jp each_arg
.one    call atoi
        ld a,EINVAL
        ret c
        ld a,e
        ld c,(iy+0)
        ld b,0
        SYS NR_KILL
        ret
.usage  ld hl,kl_s_usage
        jp u_usage
.list   ld hl,kl_s_list
        call puts
        xor a
        ret
kl_names:
        db "HUP",0,SIGHUP
        db "INT",0,SIGINT
        db "QUIT",0,SIGQUIT
        db "KILL",0,SIGKILL
        db "TERM",0,SIGTERM
        db "CONT",0,SIGCONT
        db "STOP",0,SIGSTOP
        db "TSTP",0,SIGTSTP
        db 0
kl_s_list:
        db " 1 HUP   2 INT   3 QUIT   9 KILL  15 TERM  18 CONT  19 STOP  20 TSTP",10,0
kl_s_usage:
        db "usage: kill [-signal] pid...   kill -l",10,0

;-----------------------------------------------------------------------------
; nice [-n N] command [arguments]    (N from -20 to 19, default 10)
;-----------------------------------------------------------------------------
cmd_nice:
        ld c,30
        call u_skip
        cp '-'
        jr nz,.run
        inc hl
        ld a,(hl)
        cp 'n'
        jr nz,.num
        inc hl
        call u_skip
.num    ld a,(hl)
        cp '-'
        jr nz,.pos
        inc hl
        call atoi
        ld a,20
        sub e
        jr nc,.set
        xor a
        jr .set
.pos    call atoi
        ld a,e
        add a,20
        cp 40
        jr c,.set
        ld a,39
.set    ld c,a
.run    call u_skip
        or a
        jr nz,.have
        ld hl,ni_s_usage
        jp u_usage
.have   push hl
        ld b,c
        xor a
        SYS NR_NICE
        pop hl
        jr c,.fail
        ld bc,0
        ld a,1
        call run_cmd
.fail   ld hl,ni_s_nice
        jp die
ni_s_usage:
        db "usage: nice [-n N] command [arguments]",10,0
ni_s_nice:
        db "nice",0

;-----------------------------------------------------------------------------
; sleep seconds          watch [-n seconds] command
;-----------------------------------------------------------------------------
cmd_sleep:
        call u_skip
        call atoi
        jr nc,.loop
        ld hl,sl_s_usage
        jp u_usage
.loop   ld a,d
        or e
        ret z
        push de
        ld hl,HZ
        SYS NR_SLEEP
        pop de
        dec de
        jr .loop
sl_s_usage:
        db "usage: sleep seconds",10,0

WA_N            equ 0
WA_CMD          equ 1                   ; 2

cmd_watch:
        ld de,2
        call u_optn
        ld a,e
        or a
        jr nz,.n
        inc a
.n      ld (iy+WA_N),a
        call u_skip
        or a
        jr nz,.have
        ld hl,wa_s_usage
        jp u_usage
.have   ld (iy+WA_CMD),l
        ld (iy+WA_CMD+1),h
.loop   ld hl,u_s_cls
        call puts
        SAY "Every "
        ld l,(iy+WA_N)
        ld h,0
        call put_dec
        SAY "s: "
        ld l,(iy+WA_CMD)
        ld h,(iy+WA_CMD+1)
        call puts
        call newline
        call newline
        ld l,(iy+WA_CMD)
        ld h,(iy+WA_CMD+1)
        ld bc,0
        xor a
        call run_cmd
        jr nc,.started
        ld hl,wa_s_watch
        jp die
.started
        ld b,0
        SYS NR_WAIT
        ld b,(iy+WA_N)
.nap    push bc
        ld hl,HZ
        SYS NR_SLEEP
        pop bc
        djnz .nap
        jr .loop
u_s_cls:
        db 27,"[H",27,"[J",0
wa_s_usage:
        db "usage: watch [-n seconds] command",10,0
wa_s_watch:
        db "watch",0
