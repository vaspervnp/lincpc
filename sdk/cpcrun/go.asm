;=============================================================================
; go.asm - cpcrun's last step (sdk/cpcrun/cpcrun.cpp, plan item 224): the machine handed back to
; its own firmware, and a line typed in BASIC.
;
; Assembly because it is a loader: it runs with the kernel gone, sets the chips and lives beside the
; firmware. tools/mkblob.py assembles it for any page (BLORG); cpcrun.cpp puts the line in, sets the
; pages of its own addresses to where it will run (a place in base RAM's third quarter that is not
; where it lies) and calls its first byte with its own address as the argument.
;
;   1. go_run    the 8255 and the CRTC as the firmware's power-up routine leaves them, and into
;                MC START PROGRAM in the lower ROM, which sets up everything else: the jump tables,
;                the screen, the sound, the interrupt. Its place differs between the firmwares, so it
;                is looked for by its first bytes.
;   2. go_up     the program it starts. It puts itself in front of KL ROM WALK and enters BASIC.
;   3. go_walk   BASIC asks for the ROMs to be initialised: they are. An M4 Board's ROM knows a
;                start of BASIC by the two files it abandons next, and then puts itself behind TXT
;                OUTPUT, to run /AUTOEXEC.BAS at the first character printed: which would start
;                LinCPC again. So the two are abandoned here, and that is taken back. Then in front
;                of EDIT.
;   4. hi_edit   BASIC wants its first line: it gets ours, printed as if typed. BASIC has emptied its
;                memory by then, up to HIMEM: this part and the line lie above it, at #BE80, where a
;                program may put what it likes (the stack comes down from #C000).
;=============================================================================
KL_ROM_WALK     equ #BCCB
KL_L_ROM_ENABLE equ #B906
KL_PROBE_ROM    equ #B915
TXT_OUTPUT      equ #BB5A
CAS_MOTOR       equ #BC6E
CAS_IN_ABANDON  equ #BC7D
CAS_OUT_ABANDON equ #BC92
HI              equ #BE80               ; hi_edit's place
LINE            equ 140                 ; the line and its NUL (cpcrun.cpp has the number too)

        org BLORG
go:     di                              ; (this much runs where cpcrun.cpp has it)
        pop bc
        pop hl                          ; where it lies
        ld de,go
        ld bc,go_end-go
        ldir
        jp go_run
        ds 16-($-go)
go_line: ds LINE                        ; +16: the line, a NUL behind it

go_run: ld sp,go_stack
        ld bc,#7FC0                     ; base RAM, as the firmware wants it
        out (c),c
        ld bc,#F782                     ; the 8255
        out (c),c
        ld bc,#F400
        out (c),c
        ld b,#F6
        out (c),c
        ld bc,#EF7F
        out (c),c
        ld b,#F5                        ; 50 or 60 Hz: a link on the board
        in a,(c)
        and #10
        ld hl,go_crtc50+15
        jr nz,.crtc
        ld hl,go_crtc60+15
.crtc   ld bc,#BC0F
.reg    out (c),c
        ld a,(hl)
        dec hl
        inc b
        out (c),a
        dec b
        dec c
        jp p,.reg
        ld bc,#7F89                     ; the lower ROM in, mode 1
        out (c),c
        ld hl,#0400                     ; MC START PROGRAM
.find   push hl
        ld de,go_start
        ld b,go_starte-go_start
.cmp    ld a,(de)
        cp (hl)
        jr nz,.no
        inc hl
        inc de
        djnz .cmp
        pop hl
        jr .found
.no     pop hl
        inc hl
        ld a,h
        cp #0A
        jr c,.find
        jp #0000                        ; (no firmware we know: the machine's own reset)
.found  push hl
        ld hl,go_up                     ; what to start,
        ld de,go_ret                    ; what to do before it: nothing
        ld c,#FF                        ; no ROM of its own
        ret
go_ret: ret
go_start:                               ; how it begins: di, im 1, exx, ld bc,#DF00, out (c),c, ld bc,#F8FF
        db #F3,#ED,#56,#D9,#01,#00,#DF,#ED,#49,#01,#FF,#F8
go_starte:
go_crtc50: db #3F,#28,#2E,#8E,#26,#00,#19,#1E,#00,#07,#00,#00,#30,#00,#C0,#00
go_crtc60: db #3F,#28,#2E,#8E,#1F,#06,#19,#1B,#00,#07,#00,#00,#30,#00,#C0,#00

; the firmware is up, and this is its program
go_up:  ld sp,#C000
        ld hl,TXT_OUTPUT                ; what the ROMs may change
        ld de,go_kept
        ld bc,3
        ldir
        ld hl,CAS_MOTOR
        ld c,3
        ldir
        ld hl,KL_ROM_WALK
        ld de,go_walk
        call go_put
        ld hl,go_hi                     ; the last part to its place, and the line behind it
        ld de,HI
        ld bc,hi_line-HI
        ldir
        ld hl,go_line
        ld c,LINE
        ldir
        call KL_L_ROM_ENABLE            ; BASIC, as the firmware starts it: ROM 0, HL = 0. The jump to
                                        ; where that is done ends MC START PROGRAM: C3 xx 00
        ld hl,#0600
.jump   ld a,(hl)
        inc hl
        cp #C3
        jr nz,.jump
        ld e,(hl)
        inc hl
        ld a,(hl)
        dec hl
        or a
        jr nz,.jump
        ld d,a
        push de
        ld hl,0
        ld c,l
        ret

; go_put - a jump to DE at HL, a place in the jump table; what was there is kept
go_put: push de                         ; HL stays
        ld (go_at),hl
        ld de,go_was
        ld bc,3
        push hl
        ldir
        pop hl
        pop de
        ld (hl),#C3
        inc hl
        ld (hl),e
        inc hl
        ld (hl),d
        ld hl,(go_at)
        ret
; go_back - and it goes back
go_back:
        ld hl,go_was
        ld de,(go_at)
        ld bc,3
        ldir
        ret

go_walk:                                ; KL ROM WALK: DE, HL = the memory there is, to be passed on
        push hl
        push de
        call go_back
        pop de
        pop hl
        call KL_ROM_WALK
        push af
        push hl
        push de
        push bc
        call CAS_IN_ABANDON
        call CAS_OUT_ABANDON
        ld hl,(TXT_OUTPUT)              ; an M4's: RST 3 and the address of CAS_MOTOR's place
        ld de,#6EDF                    ; (DF 6E BC)
        or a
        sbc hl,de
        jr nz,.none
        ld hl,go_kept
        ld de,TXT_OUTPUT
        ld bc,3
        ldir
        ld de,CAS_MOTOR
        ld c,3
        ldir
.none   ld c,0                          ; EDIT is elsewhere in each: BASIC's version 0 (464), 1 (664), 2 (6128)
        call KL_PROBE_ROM
        ld a,h
        ld hl,#BD3A
        or a
        jr z,.edit
        ld l,#5B
        dec a
        jr z,.edit
        ld l,#5E
.edit   ld de,hi_edit
        call go_put
        ld (hi_at),hl
        ld hl,go_was
        ld de,hi_was
        ld bc,3
        ldir
        pop bc
        pop de
        pop hl
        pop af
        ret

go_hi:  org HI,go_hi                    ; (it lies here and runs at HI)
hi_edit:                                ; EDIT: HL = the buffer to fill
        push hl
        push de
        push bc
        push hl
        ld hl,hi_was
        ld de,(hi_at)
        ld bc,3
        ldir
        pop de
        ld hl,hi_line
.char   ld a,(hl)
        ld (de),a
        inc hl
        inc de
        or a
        jr z,.done
        call TXT_OUTPUT
        jr .char
.done   pop bc
        pop de
        pop hl
        ld a,13                         ; ENTER
        scf
        ret
hi_was: ds 3
hi_at:  dw 0
hi_line:
        org go_hi+hi_line-HI

go_kept: ds 6
go_was: ds 3
go_at:  dw 0
        ds 48
go_stack:
go_end:
