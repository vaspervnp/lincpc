;=============================================================================
; LinCPC kernel bank 1 - processes: spawn, exec, exit, wait, signals,
; credentials, scheduling parameters
;=============================================================================

; Built-in program table entry (16 bytes). Programs are shared, re-entrant
; code in the user code banks; /bin and /sbin (binfs) expose them as files
; whose mode bits (including setuid) are honoured by spawn/exec.
PG_NAME         equ 0           ; 9 characters, NUL padded
PG_BANK         equ 9
PG_ENTRY        equ 10
PG_PAGES        equ 12
PG_MODE         equ 13
PG_DIR          equ 15          ; 0 = /bin, 1 = /sbin
PG_SIZE         equ 16

macro PROG name,entry,pages,mode,dir
        db {name}
        ds (9-($ & 15)) & 15            ; the table is 16 byte aligned
        db {page}{entry} & #FF
        dw {entry}
        db {pages}
        dw {mode}
        db {dir}
mend

; cur_slot - A = table slot of process IX
cur_slot:
        push hl
        push de
        push ix
        pop hl
        ld de,-proctab
        add hl,de
        add hl,hl
        add hl,hl                       ; / 64 = high byte after << 2
        ld a,h
        pop de
        pop hl
        ret

; area_base - HL = address of the area of process IX
area_base:
        ld a,(ix+P_AREA)
        add a,HIGH_BASE >> 8
        ld h,a
        ld l,0
        ret

; proc_bypid - A = pid -> IX = PCB. CF=1 if there is no such process.
proc_bypid:
        or a
        jr z,.none
        ld ix,proctab
        ld b,NPROC
        ld de,P_SIZE
.loop   ld c,a
        ld a,(ix+P_STATE)
        or a
        ld a,c
        jr z,.next
        cp (ix+P_PID)
        ret z
.next   add ix,de
        djnz .loop
.none   scf
        ret

; pid_new - A = unused pid (2..250)
pid_new:
.again  ld a,(next_pid)
        inc a
        cp 251
        jr c,.ok
        ld a,2
.ok     ld (next_pid),a
        push ix
        call proc_bypid
        pop ix
        jr nc,.again
        ld a,(next_pid)
        ret

;-----------------------------------------------------------------------------
; prog_resolve - kpath1 = program path -> A = program index
; CF=1 A=errno (ENOENT, EACCES, ENOEXEC)
;-----------------------------------------------------------------------------
prog_resolve:
        ld hl,kpath1
        call path_abs
        ret c
        call namei
        ret c
        ld a,(n_fs)
        cp FS_RAMFS
        jp z,ld_load                    ; a program in a file
        cp FS_M4FS
        jp z,ld_card                    ; one on the SD card (exec.asm)
        cp FS_BINFS
        jr nz,.noexec
        ld hl,(n_rest)
        ld a,(n_mroot)
        ld c,a
        call bin_lookup                 ; A = index
        ret c
        push af
        call prog_ptr                   ; HL = entry
        ld de,PG_MODE
        add hl,de
        ld e,(hl)
        inc hl
        ld d,(hl)
        ld hl,0
        ld (pc_uid),hl
        ld (pc_gid),hl
        ld a,1
        call perm_check
        jr c,.deny
        pop af
        or a
        ret
.deny   pop bc
        ld a,EACCES
        scf
        ret
.noexec ld a,ENOEXEC
        scf
        ret

; prog_ptr - A = index -> HL = table entry
prog_ptr:
        cp PG_LOADED
        jr nz,.table
        ld hl,ld_prog
        ret
.table  ld l,a
        ld h,0
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,hl
        ld de,prog_table
        add hl,de
        ret

; bin_lookup - HL = name (NUL terminated), C = directory (0 /bin, 1 /sbin)
; out: A = program index, CF=1 A=ENOENT
bin_lookup:
        ld a,(hl)
        or a
        jr z,.nf
        ex de,hl                        ; DE = wanted name
        ld hl,prog_table
        xor a                           ; index
.loop   ex af,af'
        ld a,(hl)
        or a
        jr z,.nf
        push hl
        push de
        push bc
        ld b,9
        call namen_eq
        pop bc
        pop de
        pop hl
        jr nz,.next
        push hl
        ld a,PG_DIR
        add a,l
        ld l,a
        jr nc,.x
        inc h
.x      ld a,(hl)
        pop hl
        cp c
        jr z,.found
.next   ld a,PG_SIZE
        add a,l
        ld l,a
        jr nc,.y
        inc h
.y      ex af,af'
        inc a
        jr .loop
.found  ex af,af'
        or a
        ret
.nf     ld a,ENOENT
        scf
        ret

; name8_eq - HL = 8 byte NUL padded name, DE = NUL terminated name -> Z if equal
name8_eq:
        ld b,8
namen_eq:                               ; the same for a B byte field
.l      ld a,(de)
        cp (hl)
        ret nz
        or a
        ret z
        inc hl
        inc de
        djnz .l
        ld a,(de)
        or a
        ret

;-----------------------------------------------------------------------------
; spawn(HL = path, DE = argument string or 0, BC = attribute block or 0)
;   attribute block: 3 bytes = the caller's fds that become the child's
;   0,1,2 (#FF = closed), 1 byte flags (bit 0 = new process group;
;   bit 1 = traced, stopped; bit 2 = with bit 0: the group is its terminal's
;   foreground from the start, as TIOCSPGRP)
; out: A = pid of the child
; The child inherits credentials, groups, umask, cwd, terminal and desktop.
; setuid/setgid bits of the program file switch its effective ids.
;-----------------------------------------------------------------------------
sys_spawn:
        push bc
        push de
        ld de,kpath1
        call ustr
        jr c,.err2
        xor a                           ; (its area will be a new one)
        ld (ld_tag),a
        call prog_resolve
        jr c,.err2
        ld (sp_prog),a
        pop hl
        ld a,h
        or l
        ld (kbuf),a
        jr z,.noargs
        ld de,kbuf
        ld b,120
        call ustrn
.noargs pop hl
        ld a,h
        or l
        jr z,.defattr
        ld de,sp_attr
        ld bc,4
        call ufrom
        jr proc_create
.defattr
        ld hl,sp_attr
        ld (hl),0
        inc hl
        ld (hl),1
        inc hl
        ld (hl),2
        inc hl
        ld (hl),0
        jr proc_create
.err2   pop de
        pop bc
        ret

; proc_create - make a child of the current process running program
; (sp_prog) with arguments in kbuf and fd map sp_attr.
proc_create:
        ld ix,proctab
        ld b,NPROC
        ld c,0
        ld de,P_SIZE
.find   ld a,(ix+P_STATE)
        or a
        jr z,.got
        add ix,de
        inc c
        djnz .find
        call ld_abort
        ld a,EAGAIN
        scf
        ret
.got    push bc                         ; C = slot
        push ix
        pop hl
        ld d,h
        ld e,l
        inc de
        ld (hl),0
        ld bc,P_SIZE-1
        ldir
        ld a,(sp_prog)
        call prog_ptr
        push hl
        pop iy                          ; IY = program entry
        pop bc
        inc c                           ; owner tag = slot + 1
        ld b,(iy+PG_PAGES)
        call area_alloc
        jr nc,.mem
        call ld_abort
        ld a,ENOMEM
        scf
        ret
.mem    ld e,a
        call ld_chk
        jr z,.mem1
        call area_free
        call ld_abort
        ld a,EAGAIN
        scf
        ret
.mem1   push de
        ld a,c
        dec a
.lkt    call ld_take                    ; a program from a file: its pages
        pop de                          ; belong to this process now
        ld a,e
        ld (ix+P_AREA),a
        ld a,(iy+PG_PAGES)
        ld (ix+P_APAGES),a
        call pid_new
        ld (ix+P_PID),a
        ; ---- inherit from the parent ---------------------------------------
        ld hl,(cur_proc)
        push hl
        ld de,P_TTY
        add hl,de
        push ix
        pop de
        ex de,hl
        ld bc,P_TTY
        add hl,bc
        ex de,hl
        ld bc,P_FDS-P_TTY               ; tty, desktop, ids, groups, umask
        ldir
        pop hl                          ; parent PCB
        push hl
        inc hl
        ld a,(hl)                       ; parent pid
        ld (ix+P_PPID),a
        inc hl
        inc hl
        ld a,(hl)                       ; parent pgid
        ld (ix+P_PGID),a
        inc hl
        inc hl
        ld a,(hl)                       ; parent nice
        ld (ix+P_NICE),a
        ld a,(sp_attr+3)
        bit 0,a
        jr z,.samegrp
        ld a,(ix+P_PID)
        ld (ix+P_PGID),a
        ld a,(sp_attr+3)                ; bit 2: and its terminal's foreground,
        bit 2,a                         ; before it runs (a game takes the
        jr z,.samegrp                   ; screen at once: gfx)
        ld a,(ix+P_TTY)
        cp NTERM
        jr nc,.samegrp
        ld c,(ix+P_PGID)
        push ix
        call term_ix
        ld (ix+T_PGID),c
        pop ix
.samegrp
        call cur_slot                   ; traced? (ptrace, k1/trace.asm)
        FARCALL pt_entry_a
        ld (hl),0
        ld a,(sp_attr+3)
        bit 1,a                         ; bit 1: by the parent, and stopped
        jr z,.untraced                  ; before its first instruction
        FARCALL pt_me
        ld (hl),a
        set PF_STOPPED,(ix+P_FLAGS)
        ld (ix+P_STOPSIG),SIGTRAP
.untraced
        ld a,(iy+PG_MODE+1)             ; setuid / setgid (owner is root)
        bit 3,a
        jr z,.nosuid
        ld (ix+P_EUID),0
        ld (ix+P_EUID+1),0
.nosuid bit 2,a
        jr z,.nosgid
        ld (ix+P_EGID),0
        ld (ix+P_EGID+1),0
.nosgid
        ; ---- file descriptors 0-2 ------------------------------------------
        pop hl                          ; parent PCB
        ld de,P_FDS
        add hl,de
        ld (sp_pfds),hl
        ld b,NFD
        push ix
        pop hl
        add hl,de
.clr    ld (hl),#FF
        inc hl
        djnz .clr
        ld b,3
        ld hl,sp_attr
        push ix
        pop de
        push hl
        ld hl,P_FDS
        add hl,de
        ex de,hl                        ; DE = child fds
        pop hl
.fds    ld a,(hl)                       ; parent fd number
        inc hl
        cp NFD
        jr nc,.fnext
        push hl
        ld hl,(sp_pfds)
        add a,l
        ld l,a
        jr nc,.fnc
        inc h
.fnc    ld a,(hl)                       ; file table index
        pop hl
        cp #FF
        jr z,.fnext
        ld (de),a
        push hl
        push de
        push bc
        call file_ptr                   ; HL = file entry
        inc hl
        inc hl
        inc (hl)                        ; reference count
        pop bc
        pop de
        pop hl
.fnext  inc de
        djnz .fds
        ; ---- identity ----------------------------------------------------------
        push ix
        pop hl
        ld de,P_NAME
        add hl,de
        ex de,hl
        push iy
        pop hl
        ld bc,8
        ldir
        ld a,(iy+PG_BANK)
        ld (ix+P_BANK),a
        ld (ix+P_UBANK),a
        ld a,(sp_prog)
        ld (ix+P_PROG),a
        ld hl,(uptime_sec)
        ld (ix+P_START),l
        ld (ix+P_START+1),h
        ; ---- cwd -----------------------------------------------------------------
        push ix
        ld ix,(cur_proc)
        call area_base
        pop ix
        push hl
        call area_base
        ex de,hl
        pop hl
        ld bc,48
        ldir
        xor a                           ; U_ERRNO: nothing has failed yet
        ld (de),a
        ld e,(iy+PG_ENTRY)
        ld d,(iy+PG_ENTRY+1)
        call proc_frame
        ld (ix+P_STATE),ST_READY
        ld hl,nprocs
        inc (hl)
        ld a,(ix+P_PID)
        or a
        ret

; proc_frame - IX = PCB with an area, DE = entry point, kbuf = arguments.
; Lays out the argument string at the top of the area and, below it, the
; frame the scheduler resumes: the program starts in user mode with
; HL = arguments, IY = its private data, and returns into proc_ret.
proc_frame:
        ld a,(ix+P_AREA)
        add a,(ix+P_APAGES)
        add a,HIGH_BASE >> 8
        ld h,a
        ld l,0
        push de
        push hl
        ld hl,kbuf
        call strlen
        inc bc
        pop hl
        or a
        sbc hl,bc
        push hl
        ex de,hl
        ld hl,kbuf
        ldir
        pop hl                          ; HL = argument string
        pop de                          ; DE = entry
        ld b,h
        ld c,l
        dec hl
        ld (hl),proc_ret >> 8
        dec hl
        ld (hl),proc_ret & #FF
        dec hl
        ld (hl),d
        dec hl
        ld (hl),e                       ; PC
        call .zero                      ; AF
        call .zero                      ; BC
        call .zero                      ; DE
        dec hl
        ld (hl),b
        dec hl
        ld (hl),c                       ; HL = arguments
        call .zero                      ; IX
        ld a,(ix+P_AREA)
        add a,HIGH_BASE >> 8
        dec hl
        ld (hl),a
        dec hl
        ld (hl),U_USER                  ; IY = private data
        call .zero                      ; AF'
        call .zero                      ; BC'
        call .zero                      ; DE'
        call .zero                      ; HL'
        ld (ix+P_SP),l
        ld (ix+P_SP+1),h
        ld (ix+P_INK),0
        ld (ix+P_SIG),0
        ret
.zero   dec hl
        ld (hl),0
        dec hl
        ld (hl),0
        ret

; exec_find - kpath1 = path: find or load the program for the current
; process. out: (sp_prog); CF=1 A=errno
exec_find:
        ld ix,(cur_proc)                ; (its area will be where the caller's
        call cur_slot                   ; fits once that is free)
        inc a
        ld (ld_tag),a
        call prog_resolve
        ret c
        ld (sp_prog),a
        ret

;-----------------------------------------------------------------------------
; exec(HL = path, DE = arguments or 0) - replace the current program.
; Keeps pid, fds, cwd, terminal; applies setuid/setgid of the new file.
;-----------------------------------------------------------------------------
sys_exec:
        push de
        ld de,kpath1
        call ustr
        call nc,exec_find
        pop hl
        ret c
        ld a,h                          ; the arguments only now: loading a
        or l                            ; program from a file goes through kbuf
        ld (kbuf),a
        jr z,exec_go
        ld de,kbuf
        ld b,120
        call ustrn
        jr exec_go
; do_exec - kpath1 = path, kbuf = arguments (kernel memory). Only for a
; program of the system image: loading one from a file would overwrite kbuf
do_exec:
        call exec_find
        ret c
exec_go:
        FARCALL gfx_gone
        ld a,(sp_prog)
        call prog_ptr
        push hl
        pop iy
        ld ix,(cur_proc)
        call area_base                  ; keep the cwd across the new area
        ld de,kpath2
        ld bc,48
        ldir
        call cur_slot
        inc a
        ld c,a
        push bc
        call area_free
        pop bc
        push bc
        ld a,c
        dec a
        push af
.lkf    call ld_free                    ; the old program, if it came from a
        pop af                          ; file; the new one, if it does
.lkt    call ld_take                    ; (.lkf, .lkt: k2/keep.asm has these calls come to it)
        pop bc
        ld b,(iy+PG_PAGES)
        call area_alloc
        jr c,.lost
        ld e,a
        call ld_chk
        jr z,.ok
.lost   ld a,127                        ; no room for the new image
        jp do_exit
.ok     ld a,e
        ld (ix+P_AREA),a
        ld a,(iy+PG_PAGES)
        ld (ix+P_APAGES),a
        call area_base
        ex de,hl
        ld hl,kpath2
        ld bc,48
        ldir
        xor a                           ; U_ERRNO: nothing has failed yet
        ld (de),a
        ld a,(iy+PG_MODE+1)
        bit 3,a
        jr z,.nosuid
        ld (ix+P_EUID),0
        ld (ix+P_EUID+1),0
.nosuid bit 2,a
        jr z,.nosgid
        ld (ix+P_EGID),0
        ld (ix+P_EGID+1),0
.nosgid push ix
        pop hl
        ld de,P_NAME
        add hl,de
        ex de,hl
        push iy
        pop hl
        ld bc,8
        ldir
        ld a,(iy+PG_BANK)
        ld (ix+P_BANK),a
        ld (ix+P_UBANK),a
        ld a,(sp_prog)
        ld (ix+P_PROG),a
        res PF_KTHREAD,(ix+P_FLAGS)
        ld (ix+P_SIGIGN),0
        ld e,(iy+PG_ENTRY)
        ld d,(iy+PG_ENTRY+1)
        di                              ; leave the old stack for good
        ld sp,irq_stack_top
        call proc_frame
        ld (ix+P_STATE),ST_READY
        jp sched

;-----------------------------------------------------------------------------
; exit(A = status) / do_exit(A = wait status: code, or #80|signal)
;-----------------------------------------------------------------------------
sys_exit:
        and #7F
do_exit:
        ld ix,(cur_proc)
        ld (ix+P_XCODE),a
        ld a,(ix+P_PID)
        dec a
        jr nz,.notinit
        KMSG "panic: init exited\n"
        jp kpanic
.notinit
        ld b,NFD                        ; close every descriptor
.close  push bc
        ld a,NFD
        sub b
        call fd_close
        pop bc
        djnz .close
        FARCALL gfx_gone                ; the screen, if it held it
        ld ix,(cur_proc)
        call cur_slot
        push af
        inc a
        ld c,a
        call area_free
        pop af
.lkf    call ld_free                    ; and the code, if it came from a file
        ld a,(ix+P_TTY)                 ; leave the terminal
        ld (ix+P_TTY),#FF
        cp NTERM
        jr nc,.notty
        FARCALL tty_gone
        ld ix,(cur_proc)
.notty
        ; children go to init
        ld a,(ix+P_PID)
        ld c,a
        ld hl,proctab
        ld b,NPROC
        ld de,P_SIZE
.orph   ld a,(hl)
        or a
        jr z,.onext
        push hl
        inc hl
        inc hl
        ld a,(hl)
        cp c
        jr nz,.o2
        ld (hl),1
.o2     pop hl
.onext  add hl,de
        djnz .orph
        FARCALL pt_exit                 ; what it traced, and its tracer
        ld (ix+P_STATE),ST_ZOMBIE
        ld hl,nprocs
        dec (hl)
        ld a,(ix+P_PPID)                ; wake the parent, and init
        push ix
        call proc_bypid
        jr c,.nopar
        push ix
        pop hl
        call wakeup
.nopar  pop ix
        ld hl,proctab
        call wakeup
        di
        ld sp,irq_stack_top
        jp sched

sys_sigexit:
        ld ix,(cur_proc)
        ld a,(ix+P_SIG)
        or #80
        jp do_exit

;-----------------------------------------------------------------------------
; wait(A = pid or 0 for any child, B = flags WNOHANG|WUNTRACED)
; out: A = pid (0 with WNOHANG and nothing to report),
;      B = 0 exited / 1 stopped, C = status (exit code, #80|signal, stop sig)
;-----------------------------------------------------------------------------
sys_wait:
        push af                         ; the arguments live in the process
        call area_base                  ; area: the kernel scratch cells are
        ld l,U_KTMP                     ; shared and wait sleeps
        pop af
        ld (hl),a
        inc hl
        ld (hl),b
.again  ld ix,(cur_proc)
        call area_base
        ld l,U_KTMP
        ld a,(hl)
        ld (wt_pid),a
        inc hl
        ld a,(hl)
        ld (wt_flags),a
        ld a,(ix+P_PID)
        ld c,a                          ; my pid
        ld ix,proctab
        ld b,NPROC
        ld e,0                          ; children seen
.scan   ld a,(ix+P_STATE)
        or a
        jr z,.next
        ld a,(ix+P_PPID)
        cp c
        jr nz,.next
        ld a,(wt_pid)
        or a
        jr z,.any
        cp (ix+P_PID)
        jr nz,.next
.any    inc e
        ld a,(ix+P_STATE)
        cp ST_ZOMBIE
        jr z,.reap
        bit PF_STOPPED,(ix+P_FLAGS)
        jr z,.next
        bit PF_WAITED,(ix+P_FLAGS)
        jr nz,.next
        ld a,(wt_flags)
        and WUNTRACED
        jr z,.next
        set PF_WAITED,(ix+P_FLAGS)
        ld c,(ix+P_STOPSIG)
        ld b,1
        ld a,(ix+P_PID)
        or a
        ret
.next   push de
        ld de,P_SIZE
        add ix,de
        pop de
        djnz .scan
        ld a,e
        or a
        jr nz,.have
        ld a,ECHILD
        scf
        ret
.have   ld a,(wt_flags)
        and WNOHANG
        jr z,.block
        xor a
        ld b,a
        ld c,a
        ret
.block  ld hl,(cur_proc)
        ld de,0
        call ksleep
        ret c                           ; EINTR
        jp .again
.reap   ld c,(ix+P_XCODE)
        ld a,(ix+P_PID)
        ld (ix+P_STATE),ST_FREE
        ld b,0
        or a
        ret

;-----------------------------------------------------------------------------
; kill(A = pid, C = signal, B = 1 to signal process group A)
; A user may only signal processes that run under the same uid; root may
; signal anything. Signal 0 only checks.
;-----------------------------------------------------------------------------
sys_kill:
        ld (kl_sig),bc                  ; C = signal, B = group flag
        ld c,a
        ld a,b
        or a
        jr nz,.group
        ld a,c
        call proc_bypid
        jr c,.srch
        call kill_perm
        ret c
        ld a,(kl_sig)
        ld c,a
        call sig_post
        xor a
        ret
.group  ld ix,proctab
        ld b,NPROC
        ld e,0
.gl     ld a,(ix+P_STATE)
        or a
        jr z,.gn
        cp ST_ZOMBIE
        jr z,.gn
        ld a,(ix+P_PGID)
        cp c
        jr nz,.gn
        push bc
        push de
        call kill_perm
        jr c,.gdeny
        ld a,(kl_sig)
        ld c,a
        call sig_post
        pop de
        inc e
        push de
.gdeny  pop de
        pop bc
.gn     push de
        ld de,P_SIZE
        add ix,de
        pop de
        djnz .gl
        ld a,e
        or a
        jr z,.srch
        xor a
        ret
.srch   ld a,ESRCH
        scf
        ret

; kill_perm - may the current process signal IX?  CF=1 A=EPERM if not.
kill_perm:
        ld hl,(cur_proc)
        ld de,P_EUID
        add hl,de
        ld e,(hl)
        inc hl
        ld d,(hl)                       ; DE = sender's effective uid
        ld a,d
        or e
        ret z                           ; root
        ld a,(ix+P_RUID)
        cp e
        jr nz,.e
        ld a,(ix+P_RUID+1)
        cp d
        ret z
.e      ld a,(ix+P_EUID)
        cp e
        jr nz,.deny
        ld a,(ix+P_EUID+1)
        cp d
        ret z
.deny   ld a,EPERM
        scf
        ret

; sig_post - deliver signal C to process IX (no permission check)
sig_post:
        ld a,c
        or a
        ret z
        cp SIGCONT
        jr z,.cont
        cp SIGSTOP
        jr z,.stop
        cp SIGTSTP
        jr z,.tstp
        cp SIGKILL
        jr z,.fatal
        call sig_bit                    ; A = ignore mask bit or 0
        and (ix+P_SIGIGN)
        ret nz
.fatal  ld a,(ix+P_STATE)
        cp ST_ZOMBIE
        ret z
        ld (ix+P_SIG),c
        res PF_STOPPED,(ix+P_FLAGS)
        cp ST_SLEEPING
        jr z,.wake
        cp ST_BLOCKED
        jr nz,.resched
.wake   ld (ix+P_STATE),ST_READY
        set PF_INTR,(ix+P_FLAGS)
.resched
        ld a,1
        ld (need_resched),a
        ret
.tstp   ld a,2
        and (ix+P_SIGIGN)
        ret nz
.stop   set PF_STOPPED,(ix+P_FLAGS)
        res PF_WAITED,(ix+P_FLAGS)
        ld (ix+P_STOPSIG),c
        ld a,(ix+P_PPID)                ; let a waiting parent know
        push ix
        call proc_bypid
        jr c,.np
        push ix
        pop hl
        call wakeup
.np     pop ix
        jr .resched
.cont   res PF_STOPPED,(ix+P_FLAGS)
        res PF_WAITED,(ix+P_FLAGS)
        jr .resched

; sig_bit - C = signal -> A = its bit in the ignore mask (0 = not ignorable)
sig_bit:
        ld a,c
        cp SIGINT
        ld a,1
        ret z
        ld a,c
        cp SIGTSTP
        ld a,2
        ret z
        ld a,c
        cp SIGTERM
        ld a,4
        ret z
        ld a,c
        cp SIGHUP
        ld a,8
        ret z
        ld a,c
        cp SIGQUIT
        ld a,16
        ret z
        xor a
        ret

; sig_pgrp - A = process group, B = signal: signal the whole group (used by
; the terminal for ^C / ^Z and by the window manager; no permission check)
sig_pgrp:
        ld c,b
        ld d,a
        ld ix,proctab
        ld b,NPROC
.loop   ld a,(ix+P_STATE)
        or a
        jr z,.next
        ld a,(ix+P_PGID)
        cp d
        jr nz,.next
        push bc
        push de
        call sig_post
        pop de
        pop bc
.next   push de
        ld de,P_SIZE
        add ix,de
        pop de
        djnz .loop
        ret

; sig_tty - A = terminal, B = signal: signal every process attached to it
; (a window is being closed)
sig_tty:
        ld c,b
        ld d,a
        ld ix,proctab
        ld b,NPROC
.loop   ld a,(ix+P_STATE)
        or a
        jr z,.next
        ld a,(ix+P_TTY)
        cp d
        jr nz,.next
        push bc
        push de
        call sig_post
        pop de
        pop bc
.next   push de
        ld de,P_SIZE
        add ix,de
        pop de
        djnz .loop
        ret

; signal(C = signal, B = 1 ignore / 0 default)
sys_signal:
        call sig_bit
        or a
        jr z,.inval
        ld c,a
        ld a,b
        or a
        ld a,(ix+P_SIGIGN)
        jr z,.dfl
        or c
        jr .set
.dfl    ld b,a
        ld a,c
        cpl
        and b
.set    ld (ix+P_SIGIGN),a
        xor a
        ret
.inval  ld a,EINVAL
        scf
        ret

; getpid -> A = pid, B = parent pid, C = process group
sys_getpid:
        ld b,(ix+P_PPID)
        ld c,(ix+P_PGID)
        ld a,(ix+P_PID)
        or a
        ret

; setpgid(A = pid or 0 for self, B = pgid or 0 for "own pid")
sys_setpgid:
        or a
        jr z,.self
        push bc
        call proc_bypid
        pop bc
        jr c,.srch
        push bc
        call kill_perm
        pop bc
        ret c
.self   ld a,b
        or a
        jr nz,.set
        ld a,(ix+P_PID)
.set    ld (ix+P_PGID),a
        xor a
        ret
.srch   ld a,ESRCH
        scf
        ret

; nice(A = pid or 0 for self, B = nice value + 20, 0..39)
; Only root may raise a priority or touch another user's process.
sys_nice:
        or a
        jr z,.self
        push bc
        call proc_bypid
        pop bc
        jr c,.srch
        push bc
        call kill_perm
        pop bc
        ret c
.self   ld a,b
        cp 40
        jr nc,.inval
        cp (ix+P_NICE)
        jr nc,.set                      ; lowering the priority is free
        push ix
        ld ix,(cur_proc)
        ld a,(ix+P_EUID)
        or (ix+P_EUID+1)
        pop ix
        jr nz,.perm
.set    ld (ix+P_NICE),b
        xor a
        ret
.srch   ld a,ESRCH
        scf
        ret
.inval  ld a,EINVAL
        scf
        ret
.perm   ld a,EPERM
        scf
        ret

;-----------------------------------------------------------------------------
; credentials
;-----------------------------------------------------------------------------
; getuid -> HL = real uid, DE = effective uid
sys_getuid:
        ld l,(ix+P_RUID)
        ld h,(ix+P_RUID+1)
        ld e,(ix+P_EUID)
        ld d,(ix+P_EUID+1)
        xor a
        ret
sys_getgid:
        ld l,(ix+P_RGID)
        ld h,(ix+P_RGID+1)
        ld e,(ix+P_EGID)
        ld d,(ix+P_EGID+1)
        xor a
        ret
; setuid(HL): root sets both ids; others may only return to their real uid
sys_setuid:
        ld a,(ix+P_EUID)
        or (ix+P_EUID+1)
        jr nz,.user
        ld (ix+P_RUID),l
        ld (ix+P_RUID+1),h
.eff    ld (ix+P_EUID),l
        ld (ix+P_EUID+1),h
        xor a
        ret
.user   ld a,(ix+P_RUID)
        cp l
        jr nz,cred_eperm
        ld a,(ix+P_RUID+1)
        cp h
        jr z,.eff
cred_eperm:
        ld a,EPERM
        scf
        ret
sys_setgid:
        ld a,(ix+P_EUID)
        or (ix+P_EUID+1)
        jr nz,.user
        ld (ix+P_RGID),l
        ld (ix+P_RGID+1),h
.eff    ld (ix+P_EGID),l
        ld (ix+P_EGID+1),h
        xor a
        ret
.user   ld a,(ix+P_RGID)
        cp l
        jr nz,cred_eperm
        ld a,(ix+P_RGID+1)
        cp h
        jr z,.eff
        jr cred_eperm
; setgroups(HL = 4 words, #FFFF = unused): root only
sys_setgroups:
        ld a,(ix+P_EUID)
        or (ix+P_EUID+1)
        jr nz,cred_eperm
        push ix
        pop de
        ex de,hl
        ld bc,P_GROUPS
        add hl,bc
        ex de,hl
        ld bc,8
        call ufrom
        xor a
        ret
; getgroups(HL = buffer for 4 words)
sys_getgroups:
        ex de,hl
        push ix
        pop hl
        ld bc,P_GROUPS
        add hl,bc
        ld bc,8
        call uto
        xor a
        ret
; umask(HL = new mask) -> HL = old mask
sys_umask:
        ld e,(ix+P_UMASK)
        ld d,(ix+P_UMASK+1)
        ld (ix+P_UMASK),l
        ld a,h
        and 1
        ld (ix+P_UMASK+1),a
        ex de,hl
        xor a
        ret

; proc_ret (in LOW, see user.asm) is where a program's final RET lands.

;-----------------------------------------------------------------------------
; the mouse for a program that holds the screen (GFX_MOUSE, k2/gfx.asm): wm_mouse
; adds the counts here (k2/disp.asm) while a picture is shown, instead of moving the pointer
;-----------------------------------------------------------------------------
gx_mx:  dw 0                            ; counts across (right +)
gx_my:  dw 0                            ; and up (+)
gx_mb:  db 0                            ; the buttons as mouse_btn has them
gx_mdn: db 0                            ; and every one that was down since the last GFX_MOUSE
; gx_macc - D = counts across, E = up (signed), A = the buttons
gx_macc:
        ld (gx_mb),a
        ld hl,gx_mdn                    ; (a click shorter than the program's turn is not lost)
        or (hl)
        ld (hl),a
        ld hl,(gx_mx)
        ld a,d
        call .add
        ld (gx_mx),hl
        ld hl,(gx_my)
        ld a,e
        call .add
        ld (gx_my),hl
        ld hl,(in_wake)                 ; the desktop asleep for its messages: up, the
        ld a,h                          ; pointer moves at once
        or l
        ret z
        jp wakeup
.add    ld c,a
        rla
        sbc a,a
        ld b,a
        add hl,bc
        ret
; gx_mouse - GFX_MOUSE: HL = counts across, DE = up, since the last time; C = the buttons,
; B = the buttons that were down at some time since the last time
gx_mouse:
        di
        ld hl,(gx_mx)
        ld de,(gx_my)
        ld bc,0
        ld (gx_mx),bc
        ld (gx_my),bc
        ld a,(gx_mdn)
        ld b,a
        ld a,(gx_mb)
        ld c,a
        ld (gx_mdn),a                   ; (those still down count again)
        ei
        xor a
        ret


; gx_press - GFX_PRESS (k2/gfx.asm calls it here: bank 2 has no room). HL =
; the caller's 10 bytes: a bit for each key that went down since the last
; time (low/kbd.asm keeps them in kbd_hit), and none kept. A game whose turn
; is longer than a frame tells a press, even a short one or a second one,
; from a key held down. The holder of the screen only (checked there).
gx_press:
        ex de,hl                        ; DE = the caller's buffer
        ld hl,kbd_hit
        ld bc,kbuf
        di
.key    ld a,(hl)
        ld (bc),a
        ld (hl),0
        inc hl
        inc bc
        ld a,l
        cp (kbd_hit + 10) & #FF
        jr nz,.key
        ei
        ld hl,kbuf
        ld bc,10
        call uto
        ld bc,0
        xor a
        ret
