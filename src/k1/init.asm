;=============================================================================
; LinCPC kernel bank 1 - system start-up
;=============================================================================

; (RASM divides in floating point and rounds: floor, or 15098 bytes would
; take 60 pages where 59 hold them)
K1_PAGES        equ floor((k1_end-WIN_BASE+255)/256)
K2_PAGES        equ floor((k2_end-WIN_BASE+255)/256)
U1_PAGES        equ floor((u1_end-WIN_BASE+255)/256)
U2_PAGES        equ floor((u2_end-WIN_BASE+255)/256)

; kinit - entered from kboot: interrupts off, interrupt stack, window = K1
kinit:
        ld hl,k1_bss
        ld de,k1_bss+1
        ld bc,k1_bss_end-k1_bss-1
        ld (hl),0
        ldir
        ld a,#FF
        ld (kbd_rep),a
        ld (kbd_focus),a
        ld a,1
        ld (next_pid),a
        ld hl,str_hostname
        ld de,hostname
        call strcpy
        ; ---- RAM banks and the page pool -----------------------------------
        call mem_detect
        ld a,(nbanks)
        ld b,a
        ld c,0                          ; bank index
.pool   push bc
        ld a,c
        ld e,0                          ; pages used by code
        ld d,0                          ; owner: pool
        or a
        jr nz,.n0
        ld e,INITRD_PAGES               ; base page 1 starts with the seed
        inc d                           ; (with a RAM expansion it becomes
        ld a,(nbanks)                   ; the screen: none of it for the pool)
        cp 6
        ld a,c
        jr nc,.scr
        dec d
        jr .n0
.scr    ld e,63
.n0     cp 1
        jr nz,.n1
        ld e,K1_PAGES
        inc d
.n1     cp 2
        jr nz,.n2
        ld e,K2_PAGES
        inc d
.n2     cp 3
        jr nz,.n3
        ld e,U1_PAGES
        ld d,2
.n3     cp 4
        jr nz,.n4
        ld e,U2_PAGES
        ld d,2
.n4     ld h,0
        ld l,c
        push hl
        ld bc,bank_own
        add hl,bc
        ld (hl),d
        pop hl
        push hl
        ld bc,bank_tab
        add hl,bc
        ld a,(hl)
        ld c,e
        call bank_init_hdr              ; A = free pages
        pop hl
        ld bc,bank_free
        add hl,bc
        ld (hl),a
        ld e,a
        ld d,0
        ld hl,(pages_free)
        add hl,de
        ld (pages_free),hl
        pop bc
        inc c
        djnz .pool
        ld hl,(pages_free)
        ld (pages_total),hl
        ; ---- with a RAM expansion the screen moves to base page 1, and the
        ; seed root file system out of it, to pages of the pool -------------
        ld a,(nbanks)
        cp 6
        jr c,.plain
        ld b,INITRD_PAGES
        call pg_alloc_run
        jr c,.plain                     ; (cannot happen: the banks are empty)
        ld (seed_pg),hl
        ld de,INITRD_PAGE
        ld b,INITRD_PAGES
.seed   push bc
        push hl
        push de
        ex de,hl
        xor a
        ld de,dirbuf
        ld bc,256
        call far_rd
        pop de
        pop hl
        push hl
        push de
        xor a
        ld de,dirbuf
        ld bc,256
        call far_wr
        pop de
        pop hl
        pop bc
        inc e
        inc l
        djnz .seed
        call scr_move
.plain
        ld a,(nbanks)                   ; RAM size: base 64K + 16K per bank
        dec a
        ld l,a
        ld h,0
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,hl
        ld de,64
        add hl,de
        ld (ram_kb),hl
        ; ---- kernel log, tty1 as the boot console ---------------------------
        ld b,2
        call pg_alloc_run
        ld (klog_page),hl
        xor a
        call vt_create
        xor a
        call term_ix
        set TF_VISIBLE,(ix+T_FLAGS)
        xor a
        ld (kbd_focus),a
        ld (disp_cur),a
        inc a
        ld (kcon_on),a
        call scr_clear_all
        ld hl,status_line
        ld b,80
.sl     ld (hl),' '
        inc hl
        djnz .sl
        call status_draw
        KMSG "LinCPC 0.9 (Z80) - preemptive multi-user kernel for the Amstrad CPC\n"
        KMSG "console: Mode 2, 80x25, tty1-tty6, 4 desktops\n"
        KMSG "memory: "
        ld hl,(ram_kb)
        call kput_dec
        KMSG "K RAM, "
        ld a,(nbanks)
        ld l,a
        ld h,0
        call kput_dec
        KMSG " switchable 16K banks, "
        ld hl,(pages_free)
        call kput_dec
        KMSG " free 256-byte pages\n"
        FARCALL k2_init                 ; M4, SYMBiFACE II, clock, display
        call proc_init1                 ; PID 1 as a kernel thread
        di
        ld sp,irq_stack_top
        jp sched

str_hostname:
        db "lincpc",0

; proc_init1 - build PID 1: a kernel thread that finishes the boot (clock)
; and then turns into /sbin/init
proc_init1:
        ld ix,proctab
        ld b,3
        ld c,1
        call area_alloc
        ld (ix+P_AREA),a
        ld (ix+P_APAGES),3
        ld (ix+P_PID),1
        ld (ix+P_PGID),1
        ld (ix+P_NICE),20
        ld (ix+P_TTY),0
        ld (ix+P_INK),1
        ld a,BANK_K1
        ld (ix+P_BANK),a
        ld (ix+P_UBANK),a
        ld a,#12                        ; umask 022
        ld (ix+P_UMASK),a
        ld hl,#FFFF
        ld (ix+P_GROUPS),l
        ld (ix+P_GROUPS+1),h
        ld (ix+P_GROUPS+2),l
        ld (ix+P_GROUPS+3),h
        ld (ix+P_GROUPS+4),l
        ld (ix+P_GROUPS+5),h
        ld (ix+P_GROUPS+6),l
        ld (ix+P_GROUPS+7),h
        ld b,NFD
        push ix
        pop hl
        ld de,P_FDS
        add hl,de
.fd     ld (hl),#FF
        inc hl
        djnz .fd
        push ix
        pop hl
        ld de,P_NAME
        add hl,de
        ex de,hl
        ld hl,str_kthread
        ld bc,6
        ldir
        ld a,(ix+P_AREA)                ; cwd = "/"
        add a,HIGH_BASE >> 8
        ld h,a
        ld l,U_CWD
        ld (hl),'/'
        ld a,(ix+P_AREA)                ; kernel frame: resume in kmain
        add a,(ix+P_APAGES)
        add a,HIGH_BASE >> 8
        ld h,a
        ld l,0
        dec hl
        ld (hl),kmain >> 8
        dec hl
        ld (hl),kmain & #FF
        ld b,20
.zf     dec hl
        ld (hl),0
        djnz .zf
        ld (ix+P_SP),l
        ld (ix+P_SP+1),h
        ld (ix+P_STATE),ST_READY
        ld a,1
        ld (nprocs),a
        inc a
        ld (next_pid),a
        ret
str_kthread:
        db "kinit",0

; kmain - PID 1 in kernel mode: set the clock, then exec init
kmain:
        call fs_init                    ; root file system and mounts
        FARCALL boot_clock              ; SYMBiFACE II RTC or interactive prompt
        call fs_restamp                 ; the seeded files date from this boot
        KMSG "init: starting /sbin/init\n"
        xor a
        ld (kcon_on),a
        ld hl,str_init
        ld de,kpath1
        call strcpy
        xor a
        ld (kbuf),a
        call do_exec                    ; never returns on success
        push af
        ld a,1
        ld (kcon_on),a
        KMSG "panic: cannot execute /sbin/init, errno "
        pop af
        ld l,a
        ld h,0
        call kput_dec
        jp kpanic
str_init:
        db "/sbin/init",0
