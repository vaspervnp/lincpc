;=============================================================================
; LinCPC - ROM images (five 16K upper ROMs)
;
;   dist/rom/LINCPC.ROM   background ROM: the |LINCPC command, the kernel
;                         core (LOW) and the seed root file system
;   dist/rom/LCK1.ROM     kernel bank 1        (type 2 "extension" ROMs:
;   dist/rom/LCK2.ROM     kernel bank 2         the firmware never calls
;   dist/rom/LCU1.ROM     user bank 1           them; |LINCPC finds them by
;   dist/rom/LCU2.ROM     user bank 2           signature in any slot 0-31)
;   dist/rom/LCP1.ROM     cpk, the package manager, in three parts: /etc/cpkrom
;   dist/rom/LCP2.ROM     (sdk/examples/cpkrom.cpp) writes it to /usr/bin/cpk
;   dist/rom/LCP3.ROM     at boot when it is not there. The part's length is
;                         at #C008, its bytes from #C010. (Two parts until
;                         cpk 1.6, which is 35K: plan item 124.)
;
; CPC ROM header: type, mark, version, modification, address of the name
; table, then one JP per name. The first entry of a background ROM is its
; power-up routine.
;
; Assemble after src/lincpc.asm and src/rom/stub.asm:
;   rasm src/rom/roms.asm -o build/roms
;=============================================================================
        include "../defs.asm"

KL_CURR_SELECTION equ #B912
TXT_OUTPUT        equ #BB5A
STUB_AT           equ #8000

;------------------------------------------------------------- boot ROM
        bank 0
        org #C000
        db 1                            ; background ROM
        db LINCPC_VER_MAJ,LINCPC_VER_MIN,0
        dw rom_names
        jp rom_init
        jp rom_boot
rom_names:
        db "LinCPC RO","M"+#80
        db "LINCP","C"+#80
        db 0

; power-up: say hello, claim no memory
rom_init:
        push hl
        push de
        ld hl,rom_banner
.loop   ld a,(hl)
        or a
        jr z,.done
        call TXT_OUTPUT
        inc hl
        jr .loop
.done   pop de
        pop hl
        scf
        ret

; |LINCPC - leave the firmware for good and start the kernel
rom_boot:
        call KL_CURR_SELECTION          ; A = the slot this ROM sits in
        ld c,a
        di
        push bc
        ld hl,rom_stub
        ld de,STUB_AT
        ld bc,rom_stub_end-rom_stub
        ldir
        pop bc
        ld hl,rom_seed
        ld de,rom_low
        jp STUB_AT
rom_banner:
        db " LinCPC 0.9 ROM - type |LINCPC to boot",13,10,13,10,0
rom_stub:
        incbin "../../build/ROMSTUB.BIN"
rom_stub_end:
rom_seed:
        incbin "../../build/LCROOT.BIN"
rom_low:
        incbin "../../build/LCLOW.BIN"
rom_end:
        print "boot ROM bytes used: ",rom_end-#C000
        ds #10000-$,#FF
        save "dist/rom/LINCPC.ROM",#C000,#4000

;------------------------------------------------------------- code ROMs
        bank 1
        org #C000
        db 2
        db LINCPC_VER_MAJ,LINCPC_VER_MIN,0
        db "LCK1"
        ds 8,0
        incbin "../../build/LCK1.BIN"
        ds #10000-$,#FF
        save "dist/rom/LCK1.ROM",#C000,#4000

        bank 2
        org #C000
        db 2
        db LINCPC_VER_MAJ,LINCPC_VER_MIN,0
        db "LCK2"
        ds 8,0
        incbin "../../build/LCK2.BIN"
        ds #10000-$,#FF
        save "dist/rom/LCK2.ROM",#C000,#4000

        bank 3
        org #C000
        db 2
        db LINCPC_VER_MAJ,LINCPC_VER_MIN,0
        db "LCU1"
        ds 8,0
        incbin "../../build/LCU1.BIN"
        ds #10000-$,#FF
        save "dist/rom/LCU1.ROM",#C000,#4000

        bank 4
        org #C000
        db 2
        db LINCPC_VER_MAJ,LINCPC_VER_MIN,0
        db "LCU2"
        ds 8,0
        incbin "../../build/LCU2.BIN"
        ds #10000-$,#FF
        save "dist/rom/LCU2.ROM",#C000,#4000

;------------------------------------------------------------- cpk ROMs
CPK_PART equ #4000-#10
        bank 5
        org #C000
        db 2
        db LINCPC_VER_MAJ,LINCPC_VER_MIN,0
        db "LCP1"
        dw lcp1_end-lcp1
        ds 6,0
lcp1:   incbin "../../build/cpk/CPK",0,CPK_PART
lcp1_end:
        ds #10000-$,#FF
        save "dist/rom/LCP1.ROM",#C000,#4000

        bank 6
        org #C000
        db 2
        db LINCPC_VER_MAJ,LINCPC_VER_MIN,0
        db "LCP2"
        dw lcp2_end-lcp2
        ds 6,0
lcp2:   incbin "../../build/cpk/CPK",CPK_PART,CPK_PART
lcp2_end:
        ds #10000-$,#FF
        save "dist/rom/LCP2.ROM",#C000,#4000

        bank 7
        org #C000
        db 2
        db LINCPC_VER_MAJ,LINCPC_VER_MIN,0
        db "LCP3"
        dw lcp3_end-lcp3
        ds 6,0
lcp3:   incbin "../../build/cpk/CPK",2*CPK_PART
lcp3_end:
        print "cpk ROM bytes: ",lcp1_end-lcp1," + ",lcp2_end-lcp2," + ",lcp3_end-lcp3," (",#4000-#10-(lcp3_end-lcp3)," free)"
        assert lcp3_end <= #10000, "cpk is too big for its three ROMs"
        ds #10000-$,#FF
        save "dist/rom/LCP3.ROM",#C000,#4000
