;=============================================================================
; LinCPC - the desktop module (kernel code in a run of pool pages; desktop.md section 4)
;
; /etc/rc loads it at boot as root (`desk -k`, sdk/desk) on a machine with 1MB
; of RAM or more, through system call 61 (sys_desk, k2/disp.asm), which calls
; it with its bank in the window (a FARCALL). It is built twice by
; tools/mklgmod.py, at #4000 and #4100, as the language module is: the bytes
; that differ are the high bytes of its own addresses.
;
; What it gives the desktop and its programs:
;   - mailboxes: a process joins with a mailbox of 4 slots a page (1-4 pages),
;     messages of up to 62 bytes go to a process by its pid, or to the desktop
;     (pid 0: the process that said it is the server), and wait to be taken;
;   - pictures: up to eight whole banks for the desktop's kept picture (and
;     the pictures of its windows),
;     whose bank bytes the desktop gets with the address of bank_set, so that
;     its own copying routines (in its memory, in HIGH) can map them.
;
; Everything runs in kernel mode, IX = the calling process. It keeps IY.
;=============================================================================
        include "defs.asm"
        include "../../build/desk/lowsyms.asm"

        org LGORG
        jp dm_init                      ; +0 on: nothing to set up
        jp dm_call                      ; +3 A = operation (4 up), HL, DE, BC from the caller
        jp dm_off                       ; +6 off: CF if the pictures are in use
        db "KS"                         ; +9 the stamp of the LOW it was built for: the
        dw KSTAMP_LOW                   ; kernel turns on no other (km_check)

DM_E            equ 8           ; an entry of dm_tab: pid, page id (2), slots, head, count, channel (2)
dm_srv:         db 0            ; the desktop's pid, 0 none
dm_pown:        db 0            ; the pictures' owner, 0 none
dm_pn:          db 0            ; how many banks
dm_ppg:         ds 16           ; their first page ids
dm_buf:         dw 0
dm_len:         db 0
dm_n:           db 0
dm_iq:          dw #FFFF        ; the desktop's waiting keys (its terminal's T_IQH, T_IQT) when it was
                                ; last not let sleep for them (dk_recv); #FFFF none
dm_zq:          db 0            ; and the program of its own that had ended then (its pid), 0 none
dm_tab:         ds NPROC*DM_E   ; a mailbox for each process slot

dm_init:
        xor a
        ret

dm_inval:
        ld a,EINVAL
        scf
        ret

dm_call:
        sub 4
        jr c,dm_inval
        cp 7
        jr nc,dm_inval
        push hl
        ld hl,dm_ops
        add a,a
        add a,l
        ld l,a
        adc a,h
        sub l
        ld h,a
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a
        ex (sp),hl
        ret
dm_ops: dw dk_join, dk_leave, dk_send, dk_recv, dk_server, dk_pic, dk_unpic

; dm_off - the module goes: the mailboxes and the pictures are freed; EBUSY while
; a live process holds the pictures
dm_off:
        ld a,(dm_pown)
        or a
        jr z,.free
        ld c,a
        call dm_proc
        ld a,EBUSY
        ccf
        ret c
.free   call dm_pfree
        ld hl,dm_tab
        ld b,NPROC
.all    push bc
        push hl
        call dm_drop
        pop hl
        ld de,DM_E
        add hl,de
        pop bc
        djnz .all
        xor a
        ld (dm_srv),a
        ret

;-----------------------------------------------------------------------------
; helpers
;-----------------------------------------------------------------------------
; dm_slot - IX = a process -> HL = its entry in dm_tab. Keeps BC.
dm_slot:
        push ix
        pop hl
        ld de,proctab
        or a
        sbc hl,de                       ; slot * 64
        add hl,hl
        add hl,hl                       ; H = slot
        ld l,h
        ld h,0
        add hl,hl
        add hl,hl
        add hl,hl                       ; * 8
        ld de,dm_tab
        add hl,de
        ret

; dm_proc - C = pid -> HL = its process, CF = no live process has it. Keeps BC.
dm_proc:
        push bc
        ld hl,proctab
        ld b,NPROC
.loop   ld a,(hl)
        or a
        jr z,.next
        cp ST_ZOMBIE
        jr z,.next
        inc hl
        ld a,(hl)
        dec hl
        cp c
        jr z,.yes
.next   ld de,P_SIZE
        add hl,de
        djnz .loop
        pop bc
        scf
        ret
.yes    pop bc
        or a
        ret

; dm_find - C = pid (0: the desktop) -> HL = its mailbox, CF A = ESRCH if there is none
dm_find:
        ld a,c
        or a
        jr nz,.pid
        ld a,(dm_srv)
        ld c,a
        or a
        jr z,.no
.pid    call dm_proc
        jr c,.no
        push ix
        push hl
        pop ix
        call dm_slot
        pop ix
        ld a,(hl)
        cp c
        ret z
.no     ld a,ESRCH
        scf
        ret

; dm_where - A = a slot of mailbox IY -> HL = its page, A = its offset
dm_where:
        ld c,a
        rrca
        rrca
        and #3F
        add a,(iy+1)
        ld l,a
        ld h,(iy+2)
        ld a,c
        and 3
        rrca
        rrca
        ret

; dm_drop - HL = a mailbox: its pages go back
dm_drop:
        ld a,(hl)
        or a
        ret z
        ld (hl),0
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld a,(hl)
        rrca
        rrca
        and #3F
        ld b,a
        ex de,hl
.free   call pg_free
        inc l
        djnz .free
        ret

; dm_pfree - the pictures' banks go back
dm_pfree:
        ld a,(dm_pn)
        or a
        ret z
        ld b,a
        ld de,dm_ppg
.bank   ld a,(de)
        ld l,a
        inc de
        ld a,(de)
        ld h,a
        inc de
        push bc
        ld b,63
.page   call pg_free
        inc l
        djnz .page
        pop bc
        djnz .bank
        xor a
        ld (dm_pn),a
        ld (dm_pown),a
        ret

;-----------------------------------------------------------------------------
; the operations
;-----------------------------------------------------------------------------
; 4 DESK_JOIN - B = pages (1-4): a mailbox of 4 slots a page for the caller (the old one goes)
dk_join:
        ld a,b
        dec a
        cp 4
        jp nc,dm_inval
        push bc
        call dk_leave
        pop bc
        push bc
        call pg_alloc_run
        pop bc
        ld a,ENOMEM
        ret c
        ex de,hl
        push de
        call dm_slot
        pop de
        ld a,(ix+P_PID)
        ld (hl),a
        inc hl
        ld (hl),e
        inc hl
        ld (hl),d
        inc hl
        ld a,b
        add a,a
        add a,a
        ld (hl),a
        inc hl
        xor a
        ld (hl),a
        inc hl
        ld (hl),a
        inc hl
        push ix                         ; its wait channel: the last byte of its process
        pop de                          ; (a LOW address nothing else sleeps on)
        ld a,e
        add a,P_SIZE-1
        ld (hl),a
        inc hl
        ld a,d
        adc a,0
        ld (hl),a
        ld hl,0
        ret

; 5 DESK_LEAVE - the caller's mailbox goes (and it is no longer the desktop)
dk_leave:
        ld a,(dm_srv)
        cp (ix+P_PID)
        jr nz,.mbox
        xor a
        ld (dm_srv),a
.mbox   call dm_slot
        call dm_drop
        ld hl,0
        xor a
        ret

; 6 DESK_SEND - C = pid (0: the desktop), HL = message, B = its length (1-62).
; EAGAIN: the mailbox is full; ESRCH: no such process in the desktop
dk_send:
        ld a,b
        dec a
        cp 62
        jp nc,dm_inval
        ld (dm_buf),hl
        ld a,b
        ld (dm_len),a
        call dm_find
        ret c
        push iy
        push hl
        pop iy
        ld a,(iy+5)
        cp (iy+3)
        jr nc,.full
        add a,(iy+4)
        cp (iy+3)
        jr c,.in
        sub (iy+3)
.in     call dm_where
        push hl
        push af
        ld a,(dm_len)
        ld (kbuf),a
        ld c,a
        ld b,0
        ld a,(ix+P_PID)
        ld (kbuf+1),a
        ld hl,(dm_buf)
        ld de,kbuf+2
        call ufrom
        ld a,(dm_len)
        add a,2
        ld c,a
        ld b,0
        pop af
        pop hl
        ld de,kbuf
        call far_wr
        inc (iy+5)
        ld l,(iy+6)
        ld h,(iy+7)
        call wakeup
        pop iy
        ld hl,0
        xor a
        ret
.full   pop iy
        ld a,EAGAIN
        scf
        ret

; 7 DESK_RECV - HL = 64 bytes for a message, DE = jiffies to wait (0 none, -1 for ever)
; -> HL = its length with the sender's pid first (0: none came); the buffer gets the
; sender's pid and the message
dk_recv:
        push hl                         ; the buffer and the time stay on this process's
        push de                         ; stack: another may call the module while it sleeps
        call dm_slot
        ld a,(hl)
        cp (ix+P_PID)
        jr z,.mine
        pop de
        pop hl
        jp dm_inval
.mine   push iy
        push hl
        pop iy
.again  ld a,(iy+5)
        or a
        jp nz,.take
        pop hl                          ; (iy)
        pop de                          ; the time
        push de
        push hl
        ld a,d
        or e
        jp z,.none
        inc de
        ld a,d
        or e
        jr z,.ever                      ; -1: no timeout (ksleep's 0)
        dec de
.ever   ld l,(iy+6)
        ld h,(iy+7)
        ld a,(dm_srv)                   ; the desktop: the mouse wakes it too (in_wake,
        cp (ix+P_PID)                   ; k1/proc.asm gx_macc), so it can sleep long
        jr nz,.sleep
        ; A key that came while the desktop was at work woke nobody (in_wake is its channel
        ; only while it sleeps), and the desktop then slept on it for as long as it meant
        ; to. It gave itself a short sleep after everything for that: a wake too many for a
        ; large program that lies over its memory, half a second each (plan item 197). Now a
        ; key that waits in its terminal's queue ends a sleep of more than a jiffy before it
        ; starts. Once for each state of the queue (dm_iq): a desktop that is not reading
        ; its keys (another console in front) sleeps all the same. The same for a program
        ; of the desktop's that ended while the desktop was at work: the kernel wakes the
        ; one that started it, and one that is not asleep misses that (dm_zq: once for
        ; each). Nothing comes between these tests and the sleep: keys reach a terminal
        ; and processes end only between the kernel's own steps (low/core.asm, ksleep).
        ld a,e
        dec a
        or d
        jr z,.wake                      ; (a jiffy, for a program's next message: as it was)
        ld a,(ix+P_TTY)
        cp NTERM
        jr nc,.wake
        push ix
        call term_ix                    ; (keeps BC, DE, HL)
        ld c,(ix+T_IQH)
        ld b,(ix+T_IQT)
        pop ix
        ld a,c
        cp b
        jr nz,.keys
        ld bc,#FFFF                     ; none waits
        ld (dm_iq),bc
        jr .zomb
.keys   push hl
        ld hl,(dm_iq)
        or a
        sbc hl,bc
        pop hl
        jr z,.zomb                      ; (they were there the last time: not being read)
        ld (dm_iq),bc
        jp .none
.zomb   push hl                         ; (the channel and the time)
        push de
        ld c,(ix+P_PID)
        ld hl,proctab
        ld de,P_SIZE
        ld b,NPROC
.zs     ld a,(hl)
        cp ST_ZOMBIE
        jr nz,.zn
        inc hl
        inc hl
        ld a,(hl)                       ; whose it was
        dec hl
        dec hl
        cp c
        jr z,.zf
.zn     add hl,de
        djnz .zs
        xor a                           ; none
        jr .ze
.zf     inc hl
        ld a,(hl)                       ; its pid
.ze     pop de
        pop hl
        ld c,a
        ld a,(dm_zq)
        cp c
        ld a,c
        ld (dm_zq),a
        jr z,.wake                      ; (none, or the one of the last time: not being taken)
        or a
        jp nz,.none
.wake   ld (in_wake),hl
.sleep  call ksleep
        push af
        ld a,(dm_srv)                   ; (the desktop's own to clear: a program that waited for
        cp (ix+P_PID)                   ; its messages a few jiffies at a time, Terminal, cleared
        jr nz,.nw                       ; it each time, and the desktop slept through keys and
        ld hl,0                         ; the mouse until its own time ran out: plan item 138)
        ld (in_wake),hl
.nw     pop af
        jr c,.intr
        ld a,(iy+5)
        or a
        jr nz,.take
        bit PF_TIMEOUT,(ix+P_FLAGS)
        jr nz,.none
        ld a,(dm_srv)                   ; the desktop woken by the mouse: back, without a
        cp (ix+P_PID)                   ; message
        jp nz,.again
.none   pop iy
        pop de
        pop hl
        ld hl,0
        xor a
        ret
.intr   pop iy
        pop de
        pop hl
        scf
        ret
.take   ld a,(iy+4)
        call dm_where
        ld de,kbuf
        ld bc,64
        call far_rd
        ld a,(iy+4)
        inc a
        cp (iy+3)
        jr c,.head
        xor a
.head   ld (iy+4),a
        dec (iy+5)
        pop iy
        pop de
        pop de                          ; the buffer
        ld a,(kbuf)
        inc a
        ld c,a
        ld b,0
        push bc
        ld hl,kbuf+1
        call ufrom                      ; (uto)
        pop hl
        xor a
        ret

; 8 DESK_SERVER - C = 1: the caller is the desktop (it has joined); C = 0: HL = the desktop's
; pid, 0 if there is none
dk_server:
        ld a,c
        or a
        jr z,.query
        ld a,(ix+P_PID)
        ld (dm_srv),a
        call dm_slot                    ; Its wait channel is its process itself from now on,
        ld de,6                         ; which is what the kernel wakes when a child of a
        add hl,de                       ; process ends (k1/proc.asm, do_exit): the desktop sleeps
        push ix                         ; up to a minute (plan item 197) and still takes a
        pop de                          ; program that ended off the system's table at once
        ld (hl),e
        inc hl
        ld (hl),d
        ld hl,1                         ; 1: a module that wakes the desktop so (the one before
        xor a                           ; answered 0, and its desktop sleeps five seconds at most:
        ret                             ; a system upgraded while its desktop ran keeps the old
                                        ; module until it starts again)
.query  call dm_find
        ld hl,0
        ccf
        ret nc                          ; (none: 0, no error)
        ld a,(dm_srv)
        ld l,a
        xor a
        ret

; 9 DESK_PICTURE - B = whole banks (1-8), HL = B + 5 bytes: their bank bytes, the screen's,
; then the addresses of bank_set and cur_bank (LOW; words). EBUSY: another
; live process has the pictures; ENOMEM: not so many whole banks free.
dk_pic:
        ld a,b
        dec a
        cp 8
        jp nc,dm_inval
        ld (dm_buf),hl
        ld a,b
        ld (dm_n),a
        ld a,(dm_pown)
        or a
        jr z,.take
        cp (ix+P_PID)
        jr z,.take
        ld c,a
        call dm_proc
        ld a,EBUSY
        ccf
        ret c
.take   call dm_pfree
        ld de,dm_ppg
        ld hl,kbuf
.bank   push hl
        push de
        ld b,63
        call pg_alloc_run
        pop de
        jr c,.nomem
        ex de,hl
        ld (hl),e
        inc hl
        ld (hl),d
        inc hl
        ex de,hl
        push de
        ld e,h
        ld d,0
        ld hl,bank_tab
        add hl,de
        ld a,(hl)
        pop de
        pop hl
        ld (hl),a
        inc hl
        ld a,(dm_pn)
        inc a
        ld (dm_pn),a
        ld b,a
        ld a,(dm_n)
        cp b
        jr nz,.bank
        ld a,(scr_bank)
        ld (hl),a
        inc hl
        ld de,bank_set
        ld (hl),e
        inc hl
        ld (hl),d
        inc hl
        ld de,cur_bank
        ld (hl),e
        inc hl
        ld (hl),d
        ld a,(ix+P_PID)
        ld (dm_pown),a
        ld a,(dm_n)
        add a,5
        ld c,a
        ld b,0
        ld hl,kbuf
        ld de,(dm_buf)
        call ufrom                      ; (uto)
        ld hl,0
        xor a
        ret
.nomem  pop hl
        ld a,(ix+P_PID)                 ; (so that dm_pfree frees what was taken)
        ld (dm_pown),a
        call dm_pfree
        ld a,ENOMEM
        scf
        ret

; 10 DESK_UNPICTURE - the pictures go back: their owner, root, or anyone once the owner has ended
dk_unpic:
        ld a,(dm_pown)
        or a
        jr z,.done
        cp (ix+P_PID)
        jr z,.free
        ld c,a
        call dm_proc
        jr c,.free
        ld a,(ix+P_EUID)
        or (ix+P_EUID+1)
        jr z,.free
        ld a,EPERM
        scf
        ret
.free   call dm_pfree
.done   ld hl,0
        xor a
        ret
