;=============================================================================
; LinCPC - ROM boot, RAM part (runs at #8000 with the firmware switched off)
;
; The |LINCPC command of the boot ROM copies this stub to RAM and jumps to
; it, because the code that pages the other ROMs in cannot live in a ROM
; that is about to be paged out. Entry: C = number of the boot ROM,
; HL = address of the seed root file system in it, DE = address of the
; kernel core in it.
;
; It looks through ROM slots 0-31 for the four code ROMs (type 2 ROMs with
; the signatures LCK1, LCK2, LCU1, LCU2 at #C004), copies each one into its
; RAM bank, then the seed image and the kernel core, and starts the kernel
; exactly as the disc loader does.
;=============================================================================
        include "../defs.asm"

        org #8000
stub:   di
        ld sp,#BFFE
        ld a,c
        ld (boot_rom),a
        ld (seed_at),hl
        ld (low_at),de
        ld ix,banks
        ld d,4
.bank   ld e,0                          ; E = ROM slot
.scan   ld bc,#DF00
        out (c),e                       ; upper ROM select
        ld bc,#7F00+GA_M2_UROM
        out (c),c
        ld hl,#C004
        ld a,(hl)
        cp 'L'
        jr nz,.next
        inc hl
        ld a,(hl)
        cp 'C'
        jr nz,.next
        inc hl
        ld a,(hl)
        cp (ix+0)
        jr nz,.next
        inc hl
        ld a,(hl)
        cp (ix+1)
        jr z,.found
.next   inc e
        ld a,e
        cp 32
        jr c,.scan
.fail   ld bc,#7F10                     ; a code ROM is missing: red border
        out (c),c
        ld c,#4C
        out (c),c
        jr .fail
.found  ld a,(ix+2)                     ; RAM bank into the window
        ld bc,#7F00
        out (c),a
        push de
        ld hl,#C010
        ld de,WIN_BASE
        ld bc,CODE_LIMIT-WIN_BASE
        ldir
        pop de
        inc ix
        inc ix
        inc ix
        dec d
        jr nz,.bank
        ld a,(boot_rom)
        ld bc,#DF00
        out (c),a
        ld bc,#7F00+BANK_BASE
        out (c),c
        ld hl,(seed_at)
        ld de,WIN_BASE
        ld bc,INITRD_PAGES*256
        ldir
        ld hl,(low_at)
        ld de,0
        ld bc,LOW_SIZE
        ldir
        ld a,1
        ld (#0004),a                    ; boot source: ROM
        ld bc,#7F00+GA_M2_ROMOFF
        out (c),c
        jp #0000
banks:  db "K1",BANK_K1
        db "K2",BANK_K2
        db "U1",BANK_U1
        db "U2",BANK_U2
boot_rom:
        db 0
seed_at:
        dw 0
low_at: dw 0
stub_end:
        save "build/ROMSTUB.BIN",stub,stub_end-stub
