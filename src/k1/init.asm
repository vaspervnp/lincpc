;=============================================================================
; LinCPC kernel bank 1 - system start-up
;=============================================================================

; (RASM divides in floating point and rounds: floor, or 15098 bytes would
; take 60 pages where 59 hold them)
K1_PAGES        equ floor((k1_end-WIN_BASE+255)/256)
K2_PAGES        equ floor((k2_end-WIN_BASE+255)/256)
U1_PAGES        equ floor((u1_end-WIN_BASE+255)/256)
U2_PAGES        equ floor((u2_end-WIN_BASE+255)/256)
U2_AREA         equ floor((area_start-WIN_BASE)/256)     ; without k2/area.asm
U1_KEEP         equ floor((u1_tab-WIN_BASE)/256)         ; without u1/tab.asm
; the pages that stay after the boot: boot.asm, at the end of each kernel
; bank, is only needed until init starts
K1_STAY         equ floor((k1_keep-WIN_BASE+255)/256)
K2_STAY         equ floor((k2_keep-WIN_BASE+255)/256)

; kmain - PID 1 in kernel mode: set the clock, then exec init
kmain:
        call fs_init                    ; root file system and mounts
        FARCALL boot_clock              ; SYMBiFACE II RTC or interactive prompt
        call fs_restamp                 ; the seeded files date from this boot
        ld a,1                          ; "init: starting /sbin/init" (K2: k2_msg)
        FARCALL k2_msg
        ld a,(nbanks)                   ; the pages of the boot's code (boot.asm of
        cp 6                            ; both kernel banks: bank index 1 and 2) go
        jr c,.plain                     ; to the pool; with a RAM expansion they
        exx                             ; take what came behind the seed, which lies
        ld hl,sx_move                   ; in the expansion's first bank (u1/shx.asm)
        exx
        ld a,(bank_tab+5)
        call ucall
        jr .up
.plain  ld hl,#100 + K1_STAY
        ld b,K1_PAGES - K1_STAY
        call .free
        ld hl,#200 + K2_STAY
        ld b,K2_PAGES - K2_STAY
        call .free
.up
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
        KMSG "panic: no /sbin/init, "
        pop af
        ld l,a
        ld h,0
        call kput_dec
        jp kpanic
.free   push bc
        push hl
        call pg_free
        pop hl
        pop bc
        inc l
        djnz .free
        ret
str_init:
        db "/sbin/init",0
