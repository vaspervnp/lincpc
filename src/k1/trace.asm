;=============================================================================
; LinCPC kernel bank 1 - ptrace: what a debugger needs of the kernel
;
; A process traces another after PT_ATTACH (one it may signal; root any; not
; init, not itself, not a program that runs setuid unless it is root), or it
; starts a program traced and stopped before its first instruction: spawnfd
; with bit 1 of the fourth attribute byte. pt_tracer (low/data.asm) holds for
; every process slot the slot + 1 of its tracer, 0 for none.
;
; A traced process stops when it executes RST #30: a breakpoint that the
; debugger wrote with PT_POKE. trap_entry (low/core.asm) saves its registers
; as the scheduler does, sets its PC back on that byte and wakes the tracer,
; which PT_WAIT lets sleep until then. A process that nobody traces ends with
; SIGTRAP there instead.
;
; Stopped in user mode, its registers are the frame the scheduler resumes,
; at P_SP in its area: PT_GETREGS and PT_SETREGS read and write them.
; PT_PEEK and PT_POKE reach its area in HIGH and the pages of the banks that
; hold its code (ld_tab), nothing else: a byte of code is named by its
; address in the window and its bank, the bank the program's far call
; records and P_BANK name. Single steps are the debugger's business: a
; breakpoint behind the instruction, and one where it may jump.
;
; When the tracer ends, the processes it traced go on, untraced (a breakpoint
; left behind then ends such a program with SIGTRAP). When a traced process
; ends, its tracer is woken: PT_WAIT answers ESRCH.
;=============================================================================

; sys_ptrace - A = request, C = pid, HL = address, DE = data.
; out: BC = the answer; CF=1 A = errno
sys_ptrace:
        ld (pt_addr),hl
        ld (pt_data),de
        ld (pt_req),a
        ld a,c
        ld (pt_pid),a
pt_again:
        ld a,(pt_pid)
        call proc_bypid
        jr c,pt_srch
        ld a,(ix+P_STATE)
        cp ST_ZOMBIE
        jr z,pt_srch
        call cur_slot
        ld (pt_slot),a
        call pt_entry                   ; HL = its entry in pt_tracer
        ld a,(pt_req)
        cp PT_ATTACH
        jp z,ptr_attach
        call pt_me                      ; the rest: only its tracer
        cp (hl)
        jr nz,pt_perm
        ld a,(pt_req)
        cp PT_DETACH
        jp z,ptr_detach
        cp PT_CONT
        jp z,ptr_cont
        cp PT_STATUS
        jp z,ptr_status
        cp PT_WAIT
        jp z,ptr_wait
        bit PF_STOPPED,(ix+P_FLAGS)     ; the rest: only while it is stopped
        jr z,pt_busy
        ld a,(high_npg)                 ; and with its area in HIGH (a RAM
        rra                             ; expansion, k2/area.asm): EBUSY if
        jr nc,.in                       ; it lies over the debugger's own
        FARCALL as_in
        jr c,pt_busy
.in     ld a,(pt_req)
        cp PT_PEEK
        jp z,ptr_peek
        cp PT_POKE
        jp z,ptr_poke
        cp PT_GETREGS
        jp z,ptr_getregs
        cp PT_SETREGS
        jp z,ptr_setregs
pt_inval:
        ld a,EINVAL
        scf
        ret
pt_srch:
        ld a,ESRCH
        scf
        ret
pt_perm:
        ld a,EPERM
        scf
        ret
pt_busy:
        ld a,EBUSY
        scf
        ret

; pt_entry - HL = the entry of slot (pt_slot) in pt_tracer
pt_entry:
        ld a,(pt_slot)
pt_entry_a:
        ld hl,pt_tracer
        add a,l
        ld l,a
        ret nc
        inc h
        ret

; pt_me - A = the slot of the current process + 1, its tag in pt_tracer
pt_me:
        push ix
        ld ix,(cur_proc)
        call cur_slot
        pop ix
        inc a
        ret

ptr_attach:
        ld a,(hl)
        or a
        jr nz,pt_busy                   ; traced already
        ld a,(ix+P_PID)
        dec a
        jr z,pt_perm                    ; init
        call pt_me
        dec a
        ld b,a
        ld a,(pt_slot)
        cp b
        jr z,pt_perm                    ; itself
        push hl
        call kill_perm
        pop hl
        ret c
        push hl
        ld hl,(cur_proc)
        ld de,P_EUID
        add hl,de
        ld a,(hl)
        inc hl
        or (hl)
        pop hl
        jr z,.ok                        ; root
        ld a,(ix+P_EUID)                ; anybody else: not a program that
        cp (ix+P_RUID)                  ; runs with rights it was given
        jr nz,pt_perm
        ld a,(ix+P_EUID+1)
        cp (ix+P_RUID+1)
        jr nz,pt_perm
.ok     call pt_me
        ld (hl),a
        ld c,SIGSTOP                    ; it stops, as for job control
        call sig_post
        jr pt_ok

ptr_detach:
        ld (hl),0
ptr_cont:
        res PF_STOPPED,(ix+P_FLAGS)
        res PF_WAITED,(ix+P_FLAGS)
        ld a,1
        ld (need_resched),a
pt_ok:  ld bc,0
        xor a
        ret

ptr_status:
        ld bc,0
        bit PF_STOPPED,(ix+P_FLAGS)
        jr z,.r
        ld b,(ix+P_STOPSIG)
        inc c                           ; 1: in user mode, where its registers are
        ld a,(ix+P_INK)
        or a
        jr z,.r
        inc c                           ; 2: inside a system call
.r      xor a
        ret

ptr_wait:
        bit PF_STOPPED,(ix+P_FLAGS)
        jp nz,ptr_status
        ld a,(pt_pid)                   ; (others may use ptrace while it sleeps)
        push af
        ld hl,(cur_proc)                ; trap_entry and do_exit wake it
        ld de,0
        call ksleep
        pop bc
        ret c                           ; EINTR
        ld a,b
        ld (pt_pid),a
        ld a,PT_WAIT
        ld (pt_req),a
        jp pt_again

ptr_peek:
        ld a,(pt_data)                  ; E: the bank, for code
        call pt_where
        ret c
        jr nz,.code
        ld c,(hl)
        ld b,0
        xor a
        ret
.code   ld a,(pt_addr)
        ld de,kbuf
        ld bc,1
        call far_rd
        ld a,(kbuf)
        ld c,a
        ld b,0
        xor a
        ret

ptr_poke:
        ld a,(pt_data+1)                ; D: the bank, for code
        call pt_where
        ret c
        ld a,(pt_data)                  ; E: the byte
        jr nz,.code
        ld (hl),a
        jr pt_ok
.code   ld (kbuf),a
        ld a,(pt_addr)
        ld de,kbuf
        ld bc,1
        call far_wr
        jr pt_ok

ptr_getregs:
        ld a,(ix+P_INK)
        or a
        jp nz,pt_busy                   ; (in the kernel: no user registers)
        call pt_regs
.reg    push hl
        ld a,(hl)
        cp #FF
        jr z,.done
        ld l,a
        ld h,0
        add hl,de
        ld a,(hl)
        ld (bc),a
        inc bc
        inc hl
        ld a,(hl)
        ld (bc),a
        inc bc
        pop hl
        inc hl
        jr .reg
.done   pop hl
        ld hl,22                        ; SP: above the frame and the PC
        add hl,de
        ex de,hl
        ld h,b
        ld l,c
        ld (hl),e
        inc hl
        ld (hl),d
        inc hl
        ld a,(ix+P_BANK)
        ld (hl),a
        inc hl
        ld (hl),0
        ld hl,kbuf
        ld de,(pt_addr)
        ld bc,26
        call uto
        jp pt_ok

ptr_setregs:
        ld a,(ix+P_INK)
        or a
        jp nz,pt_busy
        ld hl,(pt_addr)
        ld de,kbuf
        ld bc,22
        call ufrom
        call pt_regs
.reg    push hl
        ld a,(hl)
        cp #FF
        jr z,.done
        ld l,a
        ld h,0
        add hl,de
        ld a,(bc)
        ld (hl),a
        inc bc
        inc hl
        ld a,(bc)
        ld (hl),a
        inc bc
        pop hl
        inc hl
        jr .reg
.done   pop hl
        jp pt_ok

; pt_regs - DE = the frame of process IX, HL = where each register is in it,
; BC = kbuf
pt_regs:
        ld e,(ix+P_SP)
        ld d,(ix+P_SP+1)
        ld hl,pt_frame
        ld bc,kbuf
        ret
pt_frame:
        db 18,16,14,12,10,8,6,4,2,0,20  ; AF BC DE HL IX IY AF' BC' DE' HL' PC
        db #FF

; pt_where - may the tracer touch (pt_addr) of process IX, the code of bank A?
; out: CF=1 A=EINVAL if not; Z: HL = the address, in its area in HIGH;
; NZ: HL = the page id of the code (the offset is the low byte of pt_addr)
pt_where:
        ld c,a
        ld hl,(pt_addr)
        ld a,h
        sub HIGH_BASE >> 8
        jr c,.code
        sub (ix+P_AREA)
        jp c,pt_inval
        cp (ix+P_APAGES)
        jp nc,pt_inval
        xor a
        ret
.code   ld a,h
        sub WIN_BASE >> 8
        jp c,pt_inval
        ld b,a                          ; B = the page in the bank
        ld a,(pt_slot)
        inc a
        ld e,a                          ; E = whose runs of pages
        ld hl,ld_tab
        ld d,LD_NRUN
.run    ld a,(hl)
        cp e
        jr nz,.next
        push hl
        inc hl
        ld a,b
        sub (hl)                        ; from its first page
        jr c,.no
        inc hl
        inc hl
        cp (hl)                         ; within its length
        jr nc,.no
        dec hl
        ld a,(hl)                       ; the index of its bank
        push hl
        ld hl,bank_tab
        add a,l
        ld l,a
        jr nc,.b
        inc h
.b      ld a,(hl)                       ; that bank's descriptor
        pop hl
        cp c
        jr nz,.no
        ld a,(hl)
        pop hl
        ld h,a
        ld l,b                          ; page id: bank index, page
        or 1
        ret
.no     pop hl
.next   inc hl
        inc hl
        inc hl
        inc hl
        dec d
        jr nz,.run
        jp pt_inval

; pt_exit - process IX (the current one) ends: what it traced goes on,
; untraced, and its own tracer is woken (PT_WAIT says ESRCH then)
pt_exit:
        call cur_slot
        ld e,a                          ; E = its slot
        inc a
        ld c,a                          ; C = its tag
        ld hl,pt_tracer
        ld b,0
.loop   ld a,(hl)
        cp c
        jr nz,.own
        ld (hl),0
        push hl
        push de
        push ix
        ld a,b
        call proc_ix
        res PF_STOPPED,(ix+P_FLAGS)
        pop ix
        pop de
        pop hl
.own    ld a,b
        cp e
        jr nz,.next
        ld a,(hl)
        ld (hl),0
        or a
        jr z,.next
        push hl
        push de
        push ix
        dec a
        call proc_ix
        push ix
        pop hl
        call wakeup
        pop ix
        pop de
        pop hl
.next   inc hl
        inc b
        ld a,b
        cp NPROC
        jr nz,.loop
        ret
