;=============================================================================
; LinCPC - master assembly file (RASM)
;   rasm src/lincpc.asm -o build/lincpc -s
; Produces the bank images:  build/LCLOW.BIN  (#0000, kernel core)
;                            build/LCROOT.BIN (seed root file system)
;                            build/LCK1.BIN LCK2.BIN LCU1.BIN LCU2.BIN (#4000)
;=============================================================================
        include "defs.asm"

;----------------------------------------------------------------- LOW (#0000)
        bank 0
        include "low/core.asm"
        include "low/page.asm"
        include "low/term.asm"
        include "low/lang.asm"
        include "low/kbd.asm"
        include "low/snd.asm"
        include "low/lib.asm"
        include "low/ulib.asm"
        include "low/user.asm"
        include "low/data.asm"
        save "build/LCLOW.BIN",#0000,LOW_SIZE

;-------------------------------------------------- seed root fs (base page 1)
        bank 1
        org WIN_BASE
        include "rootfs.asm"
        assert SEED_PAGES < INITRD_PAGES
SX_AT   equ WIN_BASE+SEED_PAGES*256
SY_AT   equ SX_AT+SX_PAGES*256
        org SX_BASE,SX_AT                        ; (they run at SX_BASE and SY_BASE, once there)
        include "u1/shx.asm"
        include "k1/gfxpush.asm"                 ; (kernel code)
sx_size equ $-SX_BASE
        org SX_AT+sx_size                        ; (and this where the seed is)
        include "k1/sxmove.asm"
sx_end:
        print "shx bytes: ",sx_size,", with sx_move ",sx_end-SX_AT," of ",SX_PAGES*256
        assert sx_end <= SY_AT, "u1/shx.asm is too large"
        org SY_BASE,SY_AT
        include "u1/shloop.asm"
sy_size equ $-SY_BASE
        print "shloop bytes: ",sy_size," of ",(INITRD_PAGES-SEED_PAGES-SX_PAGES)*256
        assert SY_AT+sy_size <= WIN_BASE+INITRD_PAGES*256, "u1/shloop.asm is too large"
        save "build/LCROOT.BIN",WIN_BASE,INITRD_PAGES*256

;------------------------------------------------------- kernel bank 1 (#C4)
        bank 4
        org WIN_BASE
        include "k1/init.asm"
        include "k1/proc.asm"
        include "k1/vfs.asm"
        include "k1/swap.asm"
        include "k1/exec.asm"
        include "k1/file.asm"
        include "k1/progs.asm"
        include "k1/data.asm"
        include "k1/boot.asm"                    ; (its pages go to the pool after the boot)
k1_end:
        print "K1 bytes: ",k1_end-WIN_BASE,", after the boot: ",k1_keep-WIN_BASE
        assert k1_end <= CODE_LIMIT, "kernel bank 1 overflow"
        save "build/LCK1.BIN",WIN_BASE,CODE_LIMIT-WIN_BASE

;------------------------------------------------------- kernel bank 2 (#C5)
        bank 5
        org WIN_BASE
        include "k2/clock.asm"
        include "k2/disp.asm"
        include "k2/m4.asm"
        include "k2/perm.asm"
        include "k2/fdc.asm"
        include "k2/cpmfs.asm"
        include "k2/store.asm"
        include "k2/procfs.asm"
        include "k2/data.asm"
        include "k2/boot.asm"                    ; (its pages go to the pool after the boot)
k2_end:
        print "K2 bytes: ",k2_end-WIN_BASE,", after the boot: ",k2_keep-WIN_BASE
        assert k2_end <= CODE_LIMIT, "kernel bank 2 overflow"
        assert K1_STAY < K1_PAGES && K2_STAY < K2_PAGES, "no boot code to free"
        assert K1_STAY*256+WIN_BASE == SX_BASE && K2_STAY*256+WIN_BASE == SY_BASE, "SX_BASE or SY_BASE is not behind the bank's code"
        save "build/LCK2.BIN",WIN_BASE,CODE_LIMIT-WIN_BASE

;--------------------------------------------------------- user bank 1 (#C6)
        bank 6
        org WIN_BASE
        include "u1/init.asm"
        include "u1/crypt.asm"
        include "u1/login.asm"
        include "u1/sh.asm"
        include "u1/account.asm"
        include "u1/edit.asm"
        include "k2/gfx.asm"                    ; kernel code: bank 2 has no room
        include "k2/snd.asm"
        include "k2/place.asm"                  ; kernel code: where process areas go
        include "k2/rom.asm"                    ; kernel code: reading the upper ROMs
        include "u1/lowx1.asm"                  ; kernel code: routines copied into LOW at the boot
        print "U1 bytes on a plain 6128: ",$-WIN_BASE
        align 256                               ; for a RAM expansion only: a plain 6128 gives
u1_tab:                                         ; these pages to the pool
        include "u1/tab.asm"
        include "k2/gfxmore.asm"                ; kernel code: the screen, keys and mouse for mcpd
u1_end:
        print "U1 bytes: ",u1_end-WIN_BASE
        assert u1_end <= CODE_LIMIT, "user bank 1 is full"
        save "build/LCU1.BIN",WIN_BASE,CODE_LIMIT-WIN_BASE

;--------------------------------------------------------- user bank 2 (#C7)
        bank 7
        org WIN_BASE
        include "u2/file.asm"
        include "u2/proc.asm"
        include "u2/sys.asm"
        include "u2/net.asm"
        include "u2/telnetd.asm"
        include "k1/trace0.asm"                 ; kernel code: what every machine needs of ptrace
        include "u2/lowx.asm"                   ; kernel code: routines copied into LOW at the boot
        align 256                               ; kernel code, for a RAM expansion only:
area_start:                                     ; a plain 6128 gives its pages to the pool
        include "k2/area.asm"
        include "k1/trace.asm"                  ; kernel code: ptrace (bank 1 has no room)
        include "k2/pace.asm"                   ; kernel code: the save with a part of the Z80's time
        include "k2/m4put.asm"                  ; kernel code: a program's code from the SD card into its pages
        include "k2/keep.asm"                   ; kernel code: a program's code kept in memory between its starts
u2_end:
        print "U2 bytes: ",u2_end-WIN_BASE
        assert u2_end <= CODE_LIMIT, "user bank 2 is full"
        save "build/LCU2.BIN",WIN_BASE,CODE_LIMIT-WIN_BASE
