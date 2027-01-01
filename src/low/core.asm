;=============================================================================
; LinCPC kernel core - always mapped at #0000-#3FFF
;   vectors, boot entry, interrupt handler, scheduler, context switch,
;   system call gate, bank switching, far calls, user memory access
;=============================================================================

        org #0000
;-----------------------------------------------------------------------------
; RST vectors
;-----------------------------------------------------------------------------
        di
        jp kboot
boot_src:                       ; #0004: 0 = disc loader, 1 = ROM loader
        db 0
        ds #0008-$
        jp sys_entry            ; RST #08 : system call, number inline
        ds #0010-$
        jp far_call             ; RST #10 : kernel far call, dw addr / db bank
        ds #0018-$
        jp print_inline         ; RST #18 : print inline string (user mode)
        ds #0020-$
        jp ufar                 ; RST #20 : a program's call into another of
        ds #0028-$              ;           its parts, dw addr / db bank
        jp ufar_cut             ; RST #28 : a program's longjmp across its parts
        ds #0030-$
        jp trap_entry           ; RST #30 : a breakpoint (k1/trace.asm)
        ds #0038-$
        jp int_entry            ; IM 1 interrupt, 300 Hz
        ds #0040-$
kstamp:                         ; #0040: this LOW's stamp, a CRC of its labels' addresses, put
        dw 0                    ; here after the build (tools/kstamp.py). A kernel module is
                                ; linked to those addresses and carries the stamp: one built
                                ; for another kernel is refused (km_check, low/lang.asm)
kbuild:                         ; #0042: which system this is: a CRC-32 of its six images, put
        dw 0,0                  ; here after the build too. kexec compares it with the system
                                ; files on the SD card (/mnt/boot, package base) and starts
                                ; those when they are another (plan item 149); 0: a kernel of
                                ; before that
        ds #0066-$
        retn                    ; NMI (Multiface etc.): ignore
gfx_table:                      ; #0068: what a program that holds the screen
        assert gfx_table == GFX_BLIT, "the gfx routines moved"
        jp ug_blit             ; calls to draw (low/ulib.asm, k2/gfx.asm):
        jp ug_blitm            ; fixed addresses, the GFX_ numbers of
        jp ug_save             ; defs.asm
        jp ug_fill
        jp ug_copy

;-----------------------------------------------------------------------------
; kboot - cold start. Entered with interrupts off, LOW image in place,
; code banks loaded in #C4-#C7.
;-----------------------------------------------------------------------------
kboot:
        di
        ld sp,irq_stack_top
        im 1
        ld bc,#7F00+GA_M2_ROMOFF
        out (c),c
        ld hl,font_grab                 ; copy the ROM font with a stub that
        ld de,#BF00                     ; runs outside the lower ROM area
        ld bc,font_grab_end-font_grab
        ldir
        call #BF00
        ld a,(boot_src)
        push af
        ld hl,bss_start                 ; clear kernel BSS and the process heap
        ld de,bss_start+1
        ld bc,bss_end-bss_start-1
        ld (hl),0
        ldir
        ld hl,#8000
        ld de,#8001
        ld bc,#3FFF
        ld (hl),0
        ldir
        pop af
        ld (boot_dev),a
        ld a,SCR_BASE >> 8              ; the screen at #C000 until scr_move
        ld (scr_hi),a
        ld a,GA_M2_ROMOFF
        ld (ga_mode),a
        ld a,(SCR_BASE-HIGH_BASE) >> 8
        ld (high_npg),a
        call hw_init
        ld a,6
        ld (int_div),a
        ld a,HZ
        ld (hz_div),a
        ld a,1
        ld (in_kernel),a
        ld a,BANK_K1
        call bank_set
        jp kinit                        ; K1: builds the system, starts PID 1

; position independent: runs at #BF00 with the lower ROM switched in.
; Reads come from the ROM, writes land in the RAM underneath.
font_grab:
        ld bc,#7F00+GA_M2_LROM
        out (c),c
        ld hl,#3900                     ; ROM chars 32-127
        ld de,FONT_BASE+#100
        ld bc,#300
        ldir
        ld hl,#3C00                     ; ROM chars 128-159 -> glyphs 0-31
        ld de,FONT_BASE
        ld bc,#100
        ldir
        ld bc,#7F00+GA_M2_ROMOFF
        out (c),c
        ret
font_grab_end:

;-----------------------------------------------------------------------------
; hw_init - PPI, CRTC (standard 50 Hz, 80x25 Mode 2 geometry), colours
;-----------------------------------------------------------------------------
hw_init:
        ld bc,#F782                     ; PPI: A out, B in, C out
        out (c),c
        ld bc,#F400
        out (c),c
        ld bc,#F600
        out (c),c
        ld hl,crtc_tab
        xor a
.crtc   ld b,#BC
        out (c),a
        ld b,#BD
        ld e,(hl)
        out (c),e
        inc hl
        inc a
        cp 14
        jr nz,.crtc
        ld bc,#7F00+GA_M2_ROMOFF        ; lock Mode 2, ROMs out
        out (c),c
        ld hl,ga_inks
        ld b,3
.ink    push bc
        ld bc,#7F00
        ld a,(hl)
        out (c),a
        inc hl
        ld a,(hl)
        out (c),a
        inc hl
        pop bc
        djnz .ink
        ret
crtc_tab:
        db 63,40,46,#8E,38,0,25,30,0,7,0,0,#30,0
ga_inks:
        db #00,#54                      ; pen 0 = black
        db #01,#4B                      ; pen 1 = bright white
        db #10,#54                      ; border = black

;-----------------------------------------------------------------------------
; bank_set - map bank A into the window (#4000-#7FFF).
;
; A is a bank descriptor. RAM expansions follow the dk'tronics scheme: the
; value 11bbb1pp written to a port with A15 = 0 selects 16K page pp of 64K
; block bbb, and the port's A10-A8 select one of eight 512K segments, #7Fxx
; the first and #78xx the eighth (4MB). One byte describes all of it:
;       xx bbb s pp     s = 1: port #7C + xx  (#7F, #7E, #7D, #7C)
;                       s = 0: port #7B - xx  (#7B, #7A, #79, #78)
; so 11bbb1pp is the plain value for port #7Fxx: #C4-#C7 are the 6128's own
; second 64K. #C0 stands for base RAM page 1 and cannot name a bank; the
; bank it would name (the last segment's first page) stays unused.
; Ports below #7Cxx have A10 = 0, which also selects the expansion
; peripherals (the disc controller answers when A7 = 0), so the low byte of
; the port is #FF.
; Preserves everything except F. The variable is written before the port
; so an interrupt in between restores a consistent state.
;-----------------------------------------------------------------------------
bank_set:
        ld (cur_bank),a
        push bc
        ld c,a
        and #C4
        cp #C4
        jr nz,.far
        ld b,#7F                        ; the first 512K, the usual case
        out (c),c
        ld a,c
        pop bc
        ret
.far    ld a,c
        cp BANK_BASE
        jr z,.base
        rlca
        rlca
        and 3
        bit 2,c
        jr z,.low
        add a,#7C
        jr .port
.low    neg
        add a,#7B
.port   ld b,a
        ld a,c
        or #C4
        ld c,#FF
        out (c),a
        ld a,(cur_bank)
        pop bc
        ret
.base   ld bc,#7FFF
        out (c),a
        pop bc
        ret

;-----------------------------------------------------------------------------
; far_call - RST #10 / dw target / db bank.  Kernel mode only (the scratch
; cells are safe because the kernel is not preemptible).
; HL, DE, BC, A, IX, IY pass through in both directions; flags come back.
;-----------------------------------------------------------------------------
far_call:
        ld (fc_hl),hl
        ld (fc_a),a
        pop hl
        ld a,(hl)
        inc hl
        ld (fc_tgt),a
        ld a,(hl)
        inc hl
        ld (fc_tgt+1),a
        ld a,(hl)                       ; target bank
        inc hl
        push hl                         ; return address
        ld hl,(cur_bank)
        push hl                         ; L = bank to restore
        call bank_set
        ld hl,far_ret
        push hl
        ld hl,(fc_tgt)
        push hl
        ld hl,(fc_hl)
        ld a,(fc_a)
        ret                             ; -> target
far_ret:
        ex (sp),hl                      ; L = old bank, result HL on the stack
        push af
        ld a,l
        call bank_set
        pop af
        pop hl
        ret

; ucall - the same for user mode, which may be preempted anywhere: A = a bank, HL' = a routine
; there. HL, DE and BC go to it, and all registers come back as it left them
ucall:  exx
        ld de,(cur_bank)
        push de                         ; E = the bank to restore
        ld de,far_ret
        push de
        push hl
        exx
        jp bank_set                     ; -> the routine, and from it to far_ret

;-----------------------------------------------------------------------------
; ufar - RST #20 / dw address / db bank.  User mode.
;
; A program that is loaded in several banks (k1/exec.asm) calls a routine of
; another part through such a record, which the loader fills in. The caller's
; return address and the bank it runs in go on the program's far stack, and
; the routine gets ufar_ret as its return address, which maps the caller's
; bank again. So the routine finds what the caller pushed where it expects
; it, right above its return address.
; The far stack grows upwards in the program's own memory: the word at IY+0
; points at its free end and the word at IY+2 at its limit.
; HL, DE, BC and IX reach the routine as they are, and every register comes
; back as the routine left it. User mode is preempted at any point, so
; nothing here uses a cell of the kernel.
;-----------------------------------------------------------------------------
ufar:   ex (sp),hl                      ; HL -> the record behind the RST
        push de
        push bc
        ld e,(hl)
        inc hl
        ld d,(hl)                       ; DE = the routine
        inc hl
        ld b,(hl)                       ; B = its bank
        ld hl,6
        add hl,sp                       ; the caller's return address
        ld c,(hl)
        ld (hl),ufar_ret & #FF
        inc hl
        ld a,(hl)
        ld (hl),ufar_ret >> 8
        ld l,(iy+0)
        ld h,(iy+1)
        ld (hl),c
        inc hl
        ld (hl),a
        inc hl
        ld a,(cur_bank)
        ld (hl),a
        inc hl
        ld a,(iy+2)
        cp l
        jr nz,.ok
        ld a,(iy+3)
        cp h
        jr z,ufar_full
.ok     ld (iy+0),l
        ld (iy+1),h
        ld a,b
        call bank_set
        ex de,hl                        ; HL = the routine
        pop bc
        pop de
        ex (sp),hl                      ; HL as it came; the routine is next
        ret
ufar_ret:
        push hl
        push af
        push de
        ld l,(iy+0)
        ld h,(iy+1)
        dec hl
        ld a,(hl)                       ; the caller's bank
        call bank_set
        dec hl
        ld d,(hl)
        dec hl
        ld e,(hl)                       ; and where it goes on
        ld (iy+0),l
        ld (iy+1),h
        ex de,hl
        pop de
        pop af
        ex (sp),hl
        ret
ufar_full:
        ld hl,.msg
        call eputs
        ld a,125
        SYS NR_EXIT
.msg    db "far call stack overflow",10,0

;-----------------------------------------------------------------------------
; ufar_cut - RST #28.  User mode: the longjmp of a program in several parts.
; DE = the far stack pointer to go back to (what (IY+0) held when setjmp
; was called), BC = where the program goes on, HL = what it finds in HL
; there. SP and IX are the caller's business and set already. The calls
; between parts made since then are forgotten, and the bank that was in the
; window when the first of them was made is put there again.
;-----------------------------------------------------------------------------
ufar_cut:
        inc sp
        inc sp                          ; (the return address of the RST: nobody goes back there)
        push hl
        ld l,(iy+0)
        ld h,(iy+1)
        or a
        sbc hl,de
        jr z,.same                      ; no such call since: the right bank is there
        ex de,hl
        ld (iy+0),l
        ld (iy+1),h
        inc hl
        inc hl
        ld a,(hl)
        call bank_set
.same   pop hl
        push bc
        ret

;-----------------------------------------------------------------------------
; Interrupt handler. 300 Hz from the gate array; every 6th is a 50 Hz jiffy.
; In kernel mode the handler only counts and scans the keyboard (no switch:
; the kernel is non-preemptible). In user mode it saves the whole context on
; the process stack and enters the scheduler on the interrupt stack.
;-----------------------------------------------------------------------------
int_entry:
        push af
        ld a,(int_div)
        dec a
        jr z,int_jiffy
        ld (int_div),a
        pop af
        ei
        ret
int_jiffy:
        ld a,6
        ld (int_div),a
        push bc
        push de
        push hl
        ld hl,(jiffies)
        inc hl
        ld (jiffies),hl
        ld a,h
        or l
        jr nz,.j1
        ld hl,(jiffies+2)
        inc hl
        ld (jiffies+2),hl
.j1     ld hl,tick_pend                 ; ticks for the timer bottom half
        inc (hl)
        jr nz,.j1a
        dec (hl)                        ; (the kernel was busy for 5 seconds)
.j1a
        ld hl,hz_div
        dec (hl)
        jr nz,.j2
        ld (hl),HZ
        ld hl,sec_pend
        inc (hl)
.j2     ld hl,(cur_proc)                ; cpu accounting
        ld a,h
        or l
        jr z,.idle
        ld de,P_TIME
        add hl,de
        inc (hl)
        jr nz,.j3
        inc hl
        inc (hl)
        jr nz,.j3
        inc hl
        inc (hl)
        jr .j3
.idle   ld hl,(idle_ticks)
        inc hl
        ld (idle_ticks),hl
.j3     call kbd_scan                   ; raw key events -> ring
        ld a,(mouse_on)
        or a
        call nz,mouse_poll
        call snd_tick                   ; the AY, after the scan (the PPI)
        ld a,1
        ld (softirq_pend),a
        ld a,(in_kernel)
        or a
        jr nz,.light
        ; ---- user mode: full context save -------------------------------
        push ix
        push iy
        ex af,af'
        push af
        ex af,af'
        exx
        push bc
        push de
        push hl
        exx
        ld ix,(cur_proc)
        ld hl,0
        add hl,sp
        ld (ix+P_SP),l
        ld (ix+P_SP+1),h
        ld a,(cur_bank)
        ld (ix+P_BANK),a
        ld (ix+P_INK),0
        ld (ix+P_STATE),ST_READY
        ld sp,irq_stack_top
        ld hl,slice
        ld a,(hl)
        or a
        jr z,.exp
        dec (hl)
        jp nz,sched                     ; slice left: sched resumes the same
.exp    ld a,1                          ; process unless something woke up
        ld (need_resched),a
        jp sched
.light  pop hl
        pop de
        pop bc
        pop af
        ei
        ret

;-----------------------------------------------------------------------------
; trap_entry - RST #30: a breakpoint that a debugger wrote (k1/trace.asm).
; In user mode the whole context goes on the process stack, as for an
; interrupt, with the PC back on the RST byte; a traced process stops with
; SIGTRAP and its tracer is woken, any other ends with SIGTRAP. In the
; kernel it is a bug, as before.
;-----------------------------------------------------------------------------
trap_entry:
        di
        push af
        ld a,(in_kernel)
        or a
        jp nz,kpanic
        push bc
        push de
        push hl
        push ix
        push iy
        ex af,af'
        push af
        ex af,af'
        exx
        push bc
        push de
        push hl
        exx
        ld ix,(cur_proc)
        ld hl,0
        add hl,sp
        ld (ix+P_SP),l
        ld (ix+P_SP+1),h
        ld de,20
        add hl,de
        ld e,(hl)
        inc hl
        ld d,(hl)
        dec de                          ; the PC: on the breakpoint again
        ld (hl),d
        dec hl
        ld (hl),e
        ld a,(cur_bank)
        ld (ix+P_BANK),a
        ld (ix+P_INK),0
        ld (ix+P_STATE),ST_READY
        ld sp,irq_stack_top
        ld a,1
        ld (need_resched),a
        push ix
        pop hl
        ld de,-proctab
        add hl,de
        add hl,hl
        add hl,hl                       ; H = its slot
        ld a,h
        ld hl,pt_tracer
        add a,l
        ld l,a
        jr nc,.t
        inc h
.t      ld a,(hl)
        or a
        jr z,.kill
        set PF_STOPPED,(ix+P_FLAGS)
        res PF_WAITED,(ix+P_FLAGS)
        ld (ix+P_STOPSIG),SIGTRAP
        dec a
        call proc_ix                    ; its tracer, asleep in PT_WAIT or
        push ix                         ; in wait() on its own PCB
        pop hl
        call wakeup
        jp sched
.kill   ld (ix+P_SIG),SIGTRAP           ; sched resumes it in sig_die
        jp sched

;-----------------------------------------------------------------------------
; tick_skip - A jiffies went by with interrupts off (a floppy sector was
; transferred): bring the tick counters up to date. Interrupts are off.
;-----------------------------------------------------------------------------
tick_skip:
        or a
        ret z
        ld b,a
.next   ld hl,(jiffies)
        inc hl
        ld (jiffies),hl
        ld a,h
        or l
        jr nz,.j1
        ld hl,(jiffies+2)
        inc hl
        ld (jiffies+2),hl
.j1     ld hl,tick_pend
        inc (hl)
        jr nz,.j2
        dec (hl)
.j2     ld hl,hz_div
        dec (hl)
        jr nz,.j3
        ld (hl),HZ
        ld hl,sec_pend
        inc (hl)
.j3     djnz .next
        ld a,1
        ld (softirq_pend),a
        ret

;-----------------------------------------------------------------------------
; swtch - voluntary switch from kernel mode. The caller has already set the
; state of the current process (READY to yield, BLOCKED/SLEEPING to wait).
; Returns (with interrupts on) when the process is scheduled again.
; The frame it builds is the same one the interrupt handler builds.
;-----------------------------------------------------------------------------
swtch:
        di
        push af
        push bc
        push de
        push hl
        push ix
        push iy
        ex af,af'
        push af
        ex af,af'
        exx
        push bc
        push de
        push hl
        exx
        ld ix,(cur_proc)
        ld hl,0
        add hl,sp
        ld (ix+P_SP),l
        ld (ix+P_SP+1),h
        ld a,(cur_bank)
        ld (ix+P_BANK),a
        ld a,(in_kernel)
        ld (ix+P_INK),a
        ld sp,irq_stack_top
        ; fall through
;-----------------------------------------------------------------------------
; sched - runs on the interrupt stack with interrupts off and no current
; process. Runs the bottom halves, then picks the next READY process.
;-----------------------------------------------------------------------------
sched:
        ld a,1
        ld (in_kernel),a
        ld hl,(cur_proc)
        ld (last_proc),hl
        ld hl,0
        ld (cur_proc),hl
.again  ld a,(softirq_pend)
        or a
        jr z,.pick
        xor a
        ld (softirq_pend),a
        ei
        call softirq
        di
.pick   call pick_next                  ; IX = process, Z if none
        jr nz,.run
        ei
        halt                            ; idle until the next interrupt
        di
        jr .again
.run    ld a,(high_npg)                 ; with a RAM expansion (odd): pages of
        rra                             ; its area that wait in the pool back
        jr nc,.sig                      ; in HIGH (k2/area.asm)
        ei
        FARCALL as_in
        di
.sig    ld a,(ix+P_SIG)                 ; fatal signal for a process that
        or a                            ; resumes in user mode: make it
        jr z,.go                        ; resume in sig_die instead
        ld a,(ix+P_INK)
        or a
        jr nz,.go
        ld l,(ix+P_SP)
        ld h,(ix+P_SP+1)
        ld de,20
        add hl,de
        ld (hl),sig_die & #FF
        inc hl
        ld (hl),sig_die >> 8
.go     ld (cur_proc),ix
        ld (ix+P_STATE),ST_RUNNING
        ld a,(ix+P_BANK)
        call bank_set
        ld a,(ix+P_INK)
        ld (in_kernel),a
        ld l,(ix+P_SP)
        ld h,(ix+P_SP+1)
        ld sp,hl
        exx
        pop hl
        pop de
        pop bc
        exx
        ex af,af'
        pop af
        ex af,af'
        pop iy
        pop ix
        pop hl
        pop de
        pop bc
        pop af
        ei
        ret

; pick_next - round robin. Keeps the last process while its slice lasts and
; nobody was woken; otherwise takes the next READY, not stopped process.
; out: NZ and IX = process, or Z if nothing is runnable.
pick_next:
        ld a,(need_resched)
        or a
        jr nz,.scan
        ld hl,(last_proc)
        ld a,h
        or l
        jr z,.scan
        push hl
        pop ix
        ld a,(ix+P_STATE)
        cp ST_READY
        jr nz,.scan
        bit PF_STOPPED,(ix+P_FLAGS)
        jr nz,.scan
        or 1                            ; NZ: same process continues
        ret
.scan   xor a
        ld (need_resched),a
        ld a,(rr_next)                  ; from the slot after the last one taken
        inc a
        cp NPROC
        jr c,.first
        xor a
.first  ld c,a
        call proc_ix                    ; IX = &proctab[C], then a slot on at a time
        ld de,64                        ; (proc_ix for every slot: an eighth of a busy
        ld b,NPROC                      ; machine's time went into this scan)
.loop   ld a,(ix+P_STATE)
        cp ST_READY
        jr nz,.next
        bit PF_STOPPED,(ix+P_FLAGS)
        jr nz,.next
        ld a,c
        ld (rr_next),a
        ld a,(ix+P_NICE)                ; time slice from the nice value:
        ld e,a                          ; nice -20..19 -> 9..1 jiffies
        ld a,44
        sub e
        srl a
        srl a
        ld (slice),a
        or 1
        ret
.next   add ix,de
        inc c
        ld a,c
        cp NPROC
        jr c,.nw
        ld c,0
        ld ix,proctab
.nw     djnz .loop
        xor a
        ret

; proc_ix - A = slot -> IX = PCB address. Preserves BC.
proc_ix:
        ld l,a
        ld h,0
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,hl                       ; * 64
        ld de,proctab
        add hl,de
        push hl
        pop ix
        ret

;-----------------------------------------------------------------------------
; ksleep - block the current process on wait channel HL, with an optional
; timeout of DE jiffies (0 = none).
; out: CF=0 woken (PF_TIMEOUT tells a timeout), CF=1 A=EINTR on a signal.
; The kernel is not preemptible and bottom halves only run from sched, so a
; wakeup cannot slip in between the caller's test and this call.
;-----------------------------------------------------------------------------
ksleep:
        push ix
        ld ix,(cur_proc)
        ld (ix+P_WCHAN),l
        ld (ix+P_WCHAN+1),h
        ld (ix+P_TIMER),e
        ld (ix+P_TIMER+1),d
        res PF_TIMEOUT,(ix+P_FLAGS)
        res PF_INTR,(ix+P_FLAGS)
        ld a,(ix+P_SIG)
        or a
        jr nz,.intr
        ld (ix+P_STATE),ST_BLOCKED
        call swtch
        ld ix,(cur_proc)
        bit PF_INTR,(ix+P_FLAGS)
        jr nz,.intr
        pop ix
        or a
        ret
.intr   pop ix
        ld a,EINTR
        scf
        ret

; kyield - give the cpu away but stay runnable (kernel mode)
kyield:
        push ix
        ld ix,(cur_proc)
        ld (ix+P_STATE),ST_READY
        ld a,1
        ld (need_resched),a
        call swtch
        pop ix
        ret

; wakeup - make every process blocked on channel HL runnable. Keeps BC, DE, HL, IX.
; (Both loops through the process table step HL, 14 microseconds a slot: with IX it was 28, and a message
; or a character for another process took 0.7 ms here, a tick 0.6 in timer_run: plan item 243.)
wakeup:
        push ix
        push bc
        push de
        push hl
        ld b,h
        ld c,l
        ld hl,proctab
        ld de,P_SIZE
        ld ixl,NPROC
.loop   ld a,(hl)                       ; P_STATE
        cp ST_BLOCKED
        jr z,.at
.next   add hl,de
        dec ixl
        jr nz,.loop
        pop hl
        pop de
        pop bc
        pop ix
        ret
.at     push hl
        ld a,l                          ; (no slot has a page's end before its first 18 bytes: data.asm)
        add a,P_WCHAN
        ld l,a
        ld a,(hl)
        inc l
        cp c
        jr nz,.no
        ld a,(hl)
        cp b
.no     pop hl
        jr nz,.next
        ld (hl),ST_READY
        ld a,1
        ld (need_resched),a
        jr .next

;-----------------------------------------------------------------------------
; softirq - bottom halves: wall clock, timers, keyboard, mouse, console
; switches, status bar. Runs with interrupts on, on the interrupt stack,
; never nested inside other kernel code.
;-----------------------------------------------------------------------------
softirq:
        ld a,(tick_pend)                ; ---- sleep timers
        or a
        jr z,.notick
        ld c,a
        xor a
        ld (tick_pend),a
        call timer_run
.notick ld a,(sec_pend)                 ; ---- wall clock
        or a
        jr z,.nosec
        dec a
        ld (sec_pend),a
        FARCALL clock_second
        ld a,1
        ld (status_dirty),a
        jr .notick
.nosec  call kbd_process                ; ---- keyboard
        ld a,(mouse_evt)
        or a
        jr z,.nomouse
        FARCALL wm_mouse
.nomouse
        ld a,(vt_request)               ; ---- console / desktop switch
        or a
        jr z,.novt
        ld c,a
        xor a
        ld (vt_request),a
        ld a,c
        dec a
        FARCALL disp_switch
.novt   ld a,(wm_dirty)                 ; ---- obscured windows to repaint
        or a
        jr z,.nowm
        FARCALL wm_refresh
.nowm   ld a,(status_dirty)
        or a
        ret z
        ld a,(gfx_shown)                ; (a program's picture is on the screen)
        or a
        ret nz
        ld (status_dirty),a
        FARCALL status_build
        jp status_draw

; timer_run - C = jiffies elapsed. Counts down P_TIMER of sleeping/blocked
; processes; expiry makes them READY with PF_TIMEOUT.
timer_run:
        ld hl,proctab
        ld de,P_SIZE
        ld b,NPROC
.loop   ld a,(hl)                       ; P_STATE
        sub ST_SLEEPING
        cp ST_BLOCKED-ST_SLEEPING+1
        jr c,.t
.next   add hl,de
        djnz .loop
        ret
.t      push hl
        pop ix
        ld a,(ix+P_TIMER)
        ld d,(ix+P_TIMER+1)
        or d
        jr z,.no
        ld a,(ix+P_TIMER)
        sub c
        ld e,a
        ld a,d
        sbc a,0
        ld d,a
        jr c,.fire
        or e
        jr nz,.put
.fire   ld de,0
        set PF_TIMEOUT,(ix+P_FLAGS)
        ld (hl),ST_READY
        ld a,1
        ld (need_resched),a
.put    ld (ix+P_TIMER),e
        ld (ix+P_TIMER+1),d
.no     ld de,P_SIZE
        jr .next

;-----------------------------------------------------------------------------
; System call gate: RST #08 / db number.
;   in : A, HL, DE, BC as the call defines
;   out: CF=0 ok (results in A/HL/DE/BC), CF=1 error with A = errno
;   IX and IY are preserved.
; The handler runs on the caller's stack with in_kernel set, so the timer
; cannot preempt it; it may block with ksleep.
;-----------------------------------------------------------------------------
sys_entry:
        di
        ex (sp),hl
        push af
        ld a,(hl)
        inc hl
        ld (sys_no),a
        ld a,1
        ld (in_kernel),a
        pop af
        ex (sp),hl                      ; stack: return address
        ei
        push ix
        push iy
        push af
        push hl
        push de
        ld ix,(cur_proc)
        ld a,(cur_bank)
        ld (ix+P_UBANK),a
        ld a,(sys_no)
        cp NSYS
        jr c,.ok
        ld a,NSYS                       ; -> sys_nosys
.ok     ld e,a
        ld d,0
        ld hl,sys_table
        add hl,de
        add hl,de
        add hl,de
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld a,(hl)
        ld (sys_vec+1),de
        or a
        call nz,bank_set
        pop de
        pop hl
        pop af
        call sys_vec
        ; ---- return to user mode ----------------------------------------
sys_ret:
        pop iy
        pop ix
        push af
        push ix
        ld ix,(cur_proc)
        ld a,(ix+P_UBANK)
        call bank_set
        ld a,(ix+P_SIG)
        or a
        jr nz,sys_ret_sig
        di
        ld a,(softirq_pend)
        or a
        jr nz,.slow
        ld a,(need_resched)
        or a
        jr nz,.slow
        ld (in_kernel),a                ; A = 0: back in user mode
        pop ix
        pop af
        ei
        ret
.slow   xor a                           ; bottom halves or a reschedule are
        ld (in_kernel),a                ; due: leave through the scheduler.
        ld (ix+P_STATE),ST_READY        ; swtch keeps every register.
        call swtch
        pop ix
        pop af
        ret
sys_vec:
        jp 0                            ; patched with the handler address
sys_ret_sig:
        ld c,a                          ; die from the pending signal
        ld a,BANK_K1
        call bank_set
        ld a,c
        or #80
        jp do_exit

sys_nosys:
        ld a,ENOSYS
        scf
        ret

; user mode lands here when a fatal signal arrived while it was preempted
sig_die:
        SYS NR_SIGEXIT

;-----------------------------------------------------------------------------
; User memory access for banked kernel code. The user's pointer may point
; into the window (its own bank) or into HIGH; kernel buffers must be in LOW
; or HIGH. These run in LOW, so remapping the window is safe.
;-----------------------------------------------------------------------------
; ufrom: HL = user source, DE = kernel destination, BC = length
ufrom:
        ld a,b
        or c
        ret z
        ld a,(cur_bank)
        push af
        call ubank
        ldir
        pop af
        jp bank_set
; uto: HL = kernel source, DE = user destination, BC = length
uto     equ ufrom

; ustr: HL = user string, DE = kernel buffer of PATHMAX bytes.
; out: CF=1 A=ENAMETOOLONG if it does not fit. HL = kernel buffer.
ustr:
        ld b,PATHMAX-1
; ustrn: the same with B = maximum length (without the NUL)
ustrn:
        ld a,(cur_bank)
        push af
        call ubank
        push de
.loop   ld a,(hl)
        ld (de),a
        or a
        jr z,.done
        inc hl
        inc de
        djnz .loop
        xor a
        ld (de),a
        pop hl
        pop af
        call bank_set
        ld a,ENAMETOOLONG
        scf
        ret
.done   pop hl
        pop af
        call bank_set
        or a
        ret

; ubank - map the current process's own bank
ubank:
        push ix
        ld ix,(cur_proc)
        ld a,(ix+P_UBANK)
        pop ix
        jp bank_set

; ugetb - A = byte at user address HL
ugetb:
        ld a,(cur_bank)
        push af
        call ubank
        ld a,(hl)
        ld (fc_a),a
        pop af
        call bank_set
        ld a,(fc_a)
        ret

; is_root - Z if the caller's effective uid is 0
is_root:
        push ix
        ld ix,(cur_proc)
        ld a,(ix+P_EUID)
        or (ix+P_EUID+1)
        pop ix
        ret

;-----------------------------------------------------------------------------
; mem_detect - find every RAM bank that can appear in the window.
;
; The candidates are all 256 combinations of segment, block and page that
; bank_set can address: the 6128's own 64K, the standard 256K and 512K
; expansions on port #7Fxx, a second 512K on #7Exx (1MB) and the segments
; down to #78xx of the 2MB and 4MB boards. Nothing is assumed about which
; of them exist: a board that does not decode some of the bits shows the
; same memory under several candidates.
; Each candidate gets its number and a marker written at the end of the
; bank, highest first, and base RAM gets zeroes last. Reading them back
; lowest first, a bank that is real and seen for the first time still holds
; its own number; a mirror holds a lower one, and where there is no memory
; nothing matches.
; Fills bank_tab (entry 0 = base RAM page 1) and nbanks: at most MAXBANK,
; which leaves the last two 16K banks of a full 4MB board unused.
;-----------------------------------------------------------------------------
SIG_MARK        equ #A5

mem_detect:
        ld a,(cur_bank)
        push af
        ld c,255
.wr     call cand_desc
        jr z,.wn
        call bank_set
        ld hl,BANK_SIG-2
        ld (hl),c
        inc hl
        ld (hl),SIG_MARK
        inc hl
        ld a,c
        cpl
        ld (hl),a
        inc hl
        ld (hl),SIG_MARK ^ #FF
.wn     ld a,c
        dec c
        or a
        jr nz,.wr
        ld a,BANK_BASE
        call bank_set
        ld hl,0
        ld (BANK_SIG-2),hl
        ld (BANK_SIG),hl
        ld hl,bank_tab
        ld (hl),BANK_BASE
        inc hl
        ld b,1                          ; banks found
        ld c,0
.rd     call cand_desc
        jr z,.no
        ld e,a
        call bank_set
        ld a,(BANK_SIG-2)
        cp c
        jr nz,.no
        ld a,(BANK_SIG-1)
        cp SIG_MARK
        jr nz,.no
        ld a,(BANK_SIG)
        cpl
        cp c
        jr nz,.no
        ld a,(BANK_SIG+1)
        cp SIG_MARK ^ #FF
        jr nz,.no
        ld (hl),e
        inc hl
        inc b
        ld a,b
        cp MAXBANK
        jr nc,.full
.no     inc c
        jr nz,.rd
.full   ld a,b
        ld (nbanks),a
        pop af
        jp bank_set

; cand_desc - C = candidate (segment * 32 + block * 4 + page) -> A = its
; bank descriptor. Z for the one that reads as BANK_BASE. Keeps BC, HL.
cand_desc:
        ld a,c
        and 3
        ld e,a                          ; page
        ld a,c
        add a,a
        and #38                         ; block
        or e
        ld e,a
        ld a,c
        rlca
        rlca
        rlca
        and 7                           ; segment
        cp 4
        jr nc,.high
        cpl                             ; segments 0-3: xx = 3 - segment, s = 1
        and 3
        rrca
        rrca
        or 4
        or e
        ret
.high   and 3                           ; segments 4-7: xx = segment - 4, s = 0
        rrca
        rrca
        or e
        cp BANK_BASE
        ret

;-----------------------------------------------------------------------------
; kpanic - print a marker in the top left corner and stop
;-----------------------------------------------------------------------------
kpanic:
        di
        ld (panic_sp),sp                ; for whoever looks at the memory afterwards
        ld hl,panic_msg
        ld de,0
.loop   ld a,(hl)
        or a
        jr z,.halt
        push hl
        push de
        push af
        call scr_addr
        pop af
        or #80
        call draw_glyph
        pop de
        pop hl
        inc e
        inc hl
        jr .loop
.halt   halt
        jr .halt
panic_msg:
        db " KERNEL PANIC - system halted ",0

;-----------------------------------------------------------------------------
; System call table: dw handler / db bank (0 = handler lives in LOW)
;-----------------------------------------------------------------------------
macro SYSENT lbl
        dw {lbl}
        db {page}{lbl} & #FF
mend
macro SYSLOW lbl
        dw {lbl}
        db 0
mend

sys_table:
        SYSENT sys_exit         ; 0
        SYSENT sys_spawn        ; 1
        SYSENT sys_wait         ; 2
        SYSENT sys_getpid       ; 3
        SYSENT sys_kill         ; 4
        SYSLOW sys_sleep        ; 5
        SYSENT sys_open         ; 6
        SYSENT sys_close        ; 7
        SYSENT sys_read         ; 8
        SYSENT sys_write        ; 9
        SYSENT sys_dup2         ; 10
        SYSENT sys_pipe         ; 11
        SYSENT sys_stat         ; 12
        SYSENT sys_fstat        ; 13
        SYSENT sys_chdir        ; 14
        SYSENT sys_mkdir        ; 15
        SYSENT sys_unlink       ; 16
        SYSENT sys_rmdir        ; 17
        SYSENT sys_rename       ; 18
        SYSENT sys_chmod        ; 19
        SYSENT sys_chown        ; 20
        SYSENT sys_readdir      ; 21
        SYSENT sys_getuid       ; 22
        SYSENT sys_getgid       ; 23
        SYSENT sys_setuid       ; 24
        SYSENT sys_setgid       ; 25
        SYSENT sys_setgroups    ; 26
        SYSENT sys_getgroups    ; 27
        SYSENT sys_umask        ; 28
        SYSENT sys_time         ; 29
        SYSENT sys_stime        ; 30
        SYSLOW sys_uptime       ; 31
        SYSENT sys_ioctl        ; 32
        SYSENT sys_mount        ; 33
        SYSENT sys_umount       ; 34
        SYSENT sys_sysinfo      ; 35
        SYSENT sys_nice         ; 36
        SYSENT sys_vt           ; 37
        SYSENT sys_wm           ; 38
        SYSENT sys_socket       ; 39
        SYSENT sys_connect      ; 40
        SYSENT sys_bind         ; 41
        SYSENT sys_listen       ; 42
        SYSENT sys_accept       ; 43
        SYSENT sys_resolve      ; 44
        SYSENT sys_netinfo      ; 45
        SYSENT sys_netcfg       ; 46
        SYSENT sys_exec         ; 47
        SYSENT sys_signal       ; 48
        SYSENT sys_setpgid      ; 49
        SYSENT sys_sigexit      ; 50
        SYSENT sys_klog         ; 51
        SYSLOW sys_yield        ; 52
        SYSENT sys_seek         ; 53
        SYSENT sys_sync         ; 54
        SYSENT sys_reboot       ; 55
        SYSENT sys_swap         ; 56
        SYSENT sys_ptrace       ; 57
        SYSENT sys_gfx          ; 58
        SYSENT sys_snd          ; 59
        SYSLOW sys_lang         ; 60
        SYSENT sys_desk         ; 61
        SYSENT sys_romread      ; 62
        SYSLOW sys_nosys        ; NSYS

; sleep(HL = jiffies): CF=1 A=EINTR if a signal cut it short
sys_sleep:
        ld a,h
        or l
        jr z,sys_yield
        ld ix,(cur_proc)
        ld (ix+P_TIMER),l
        ld (ix+P_TIMER+1),h
        res PF_INTR,(ix+P_FLAGS)
        ld a,(ix+P_SIG)
        or a
        jr nz,.intr
        ld (ix+P_STATE),ST_SLEEPING
        call swtch
        ld ix,(cur_proc)
        bit PF_INTR,(ix+P_FLAGS)
        jr nz,.intr
        xor a
        ret
.intr   ld a,EINTR
        scf
        ret

sys_yield:
        call kyield
        xor a
        ret

; uptime -> DE:HL = jiffies since boot
sys_uptime:
        di
        ld hl,(jiffies)
        ld de,(jiffies+2)
        ei
        xor a
        ret

