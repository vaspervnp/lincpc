;=============================================================================
; LinCPC - disc loader, started by LINCPC.BAS: RUN"LINCPC" (floppy or M4 SD).
;
; Still running under the CPC firmware, it reads the system images with the
; firmware cassette/disc calls: the four code banks straight into RAM banks
; #C4-#C7, the kernel core and the seed root file system into staging areas.
; Then it switches the firmware off for good, moves the core to #0000 and
; the seed to base RAM page 1, and jumps to the kernel.
;
;   rasm src/loader.asm -o build/loader      (saves build/LCLOAD.BIN)
;=============================================================================
CAS_IN_OPEN     equ #BC77
CAS_IN_CLOSE    equ #BC7A
CAS_IN_DIRECT   equ #BC83
TXT_OUTPUT      equ #BB5A

CAS_BUFFER      equ #8800       ; 2K work buffer for the firmware
STAGE_ROOT      equ #9000       ; seed root file system, 4.75K (INITRD_PAGES)
STAGE_LOW       equ #4000       ; kernel core, in base RAM page 1

        org #8000
start:
        ld hl,msg_load
        call putstr
        ld hl,files
.next   ld a,(hl)
        or a
        jr z,.loaded
        ld bc,#7F00                     ; RAM configuration for this image
        out (c),a
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld b,(hl)                       ; name length
        inc hl
        push hl
        push bc
        push de
        ld de,CAS_BUFFER
        call CAS_IN_OPEN
        pop hl                          ; load address
        jr nc,.fail
        call CAS_IN_DIRECT
        jr nc,.fail
        call CAS_IN_CLOSE
        pop bc
        pop hl
        ld e,b
        ld d,0
        add hl,de
        ld a,'.'
        call TXT_OUTPUT
        jr .next
.fail   ld bc,#7FC0
        out (c),c
        ld hl,msg_fail
        call putstr
        ret
.loaded ld bc,#7FC0
        out (c),c
        di                              ; the firmware ends here
        ld hl,STAGE_LOW
        ld de,#0000
        ld bc,#2400                     ; LOW_SIZE: stored part of the core
        ldir
        ld hl,STAGE_ROOT
        ld de,#4000
        ld bc,#1300                     ; INITRD_PAGES * 256
        ldir
        xor a
        ld (#0004),a                    ; boot source: disc
        jp #0000

putstr: ld a,(hl)
        or a
        ret z
        call TXT_OUTPUT
        inc hl
        jr putstr

msg_load:
        db 13,10,"Loading LinCPC ",0
msg_fail:
        db 13,10,"LinCPC: cannot read the system files",13,10,0

; bank, load address, name length, name
files:
        db #C4
        dw #4000
        db 8,"LCK1.BIN"
        db #C5
        dw #4000
        db 8,"LCK2.BIN"
        db #C6
        dw #4000
        db 8,"LCU1.BIN"
        db #C7
        dw #4000
        db 8,"LCU2.BIN"
        db #C0
        dw STAGE_ROOT
        db 10,"LCROOT.BIN"
        db #C0
        dw STAGE_LOW
        db 9,"LCLOW.BIN"
        db 0
loader_end:
        save "build/LCLOAD.BIN",start,loader_end-start
