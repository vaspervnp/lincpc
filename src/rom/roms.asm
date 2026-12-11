;=============================================================================
; LinCPC - ROM images (five 16K upper ROMs)
;
;   dist/rom/LINCPC.ROM   background ROM: the |LINCPC command, the kernel
;                         core (LOW) and the seed root file system
;   dist/rom/LCK1.ROM     kernel bank 1        (type 2 "extension" ROMs:
;   dist/rom/LCK2.ROM     kernel bank 2         the firmware never calls
;   dist/rom/LCU1.ROM     user bank 1           them; |LINCPC finds them by
;   dist/rom/LCU2.ROM     user bank 2           signature in any slot 0-31)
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
