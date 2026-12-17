;=============================================================================
; LinCPC kernel code in user bank 2 - the part of ptrace (trace.asm) that every
; machine keeps: what spawn and exit need (k1/proc.asm), and the system call,
; which a plain 6128 answers with ENOSYS. The rest lies after area_start, where
; a plain 6128 gives the pages to the pool.
;=============================================================================

; sys_ptrace - A = request, C = pid, HL = address, DE = data.
; out: BC = the answer; CF=1 A = errno
sys_ptrace:
        push af
        ld a,(high_npg)                 ; a RAM expansion (high_npg odd)?
        rra
        jr nc,.none
        pop af
        jp pt_main
.none   pop af
        ld a,ENOSYS
        scf
        ret

; pt_entry_a - A = a slot -> HL = its entry in pt_tracer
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
        FARCALL cur_slot
        pop ix
        inc a
        ret

; pt_exit - process IX (the current one) ends: what it traced goes on,
; untraced, and its own tracer is woken (PT_WAIT says ESRCH then)
pt_exit:
        FARCALL cur_slot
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
