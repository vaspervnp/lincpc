;=============================================================================
; kx.asm - kexec's last step (sdk/kexec/kexec.cpp, plan item 149): the system on the SD card
; read into place over the one that runs, and started.
;
; Assembly because it is a loader: it runs with the kernel gone, talks to the M4 Board itself
; and maps the banks. tools/mkblob.py assembles it for any page (BLORG); kexec.cpp sets the
; pages of its own addresses to where it will run (kx_at below, a place under #C000 that is
; not where it lies), fills in the files' lengths and calls its first byte with its own
; address as the argument.
;
; What the disc's loader does (src/loader.asm): the four code banks into #C4-#C7 at #4000,
; the seed root file system to base RAM's #4000, the kernel's core to #0000, the boot's
; source in #0004, and a jump to 0 with interrupts off.
;
; The M4 Board (src/k2/m4.asm): a packet [size][command, 2 bytes][data] byte by byte to port
; #FE00, started by a write to #FC00; the answer is in the board's ROM at the address kept at
; #FF02. open: [mode][path, NUL] -> +3 the handle, #FF none; read: [handle][n, 2 bytes] ->
; +3 0 when good, the bytes from +4; close: [handle]. The stack stays under #C000 while the
; ROM is in (1984 answers a read at SP from RAM).
;=============================================================================
        org BLORG
kx:     di                              ; (this much runs where kexec.cpp has it: no address of
        pop bc                          ; its own but the two it is to run at)
        pop hl                          ; where it lies
        ld de,kx
        ld bc,kx_end-kx
        ldir
        jp kx_go
kx_src: db 0                            ; +14: the boot's source of the system that ran (#0004)
kx_scr: db #C0                          ; +15: the page its screen is at: base RAM's last quarter (with a
                                        ; RAM expansion the console is at #4000, where the seed goes: its
                                        ; bytes showed as stripes for a moment; up here is what was the
                                        ; programs' memory, or the console itself on a 6128 as it comes)
kx_files:                               ; +16: bank, where, length (kexec.cpp: +3 of each), name
        db #C4
        dw #4000,0
        db "/boot/LCK1.BIN",0,0,0
        db #C5
        dw #4000,0
        db "/boot/LCK2.BIN",0,0,0
        db #C6
        dw #4000,0
        db "/boot/LCU1.BIN",0,0,0
        db #C7
        dw #4000,0
        db "/boot/LCU2.BIN",0,0,0
        db #C0
        dw #0000,0
        db "/boot/LCLOW.BIN",0,0
        db #C0
        dw #4000,0
        db "/boot/LCROOT.BIN",0
        db 0
KX_REC  equ 22                          ; a record: 5 bytes and a name of 17

kx_go:  ld sp,kx_stack
        ld bc,#7F8E                     ; mode 2, both ROMs out
        out (c),c
        ; ---- the board's ROM, as the kernel looks for it (k2/boot.asm m4_probe)
        ld d,1
.rom    ld bc,#DF00
        out (c),d
        ld bc,#7F86                     ; the upper ROM in
        out (c),c
        ld hl,(#C004)
        ld a,h
        cp #C0
        jr c,.next
        push de
        ld de,kx_name
        ld b,8
.cmp    ld a,(de)
        cp (hl)
        jr nz,.diff
        inc hl
        inc de
        djnz .cmp
.diff   pop de
        jr z,.found
.next   inc d
        ld a,d
        cp 32
        jr c,.rom
        jp kx_fail
.found  ld hl,(#FF02)
        ld (kx_resp),hl
        ld bc,#7F8E
        out (c),c
        ; ---- a screen of its own at #C000: from its first byte, empty, and "Loading LinCPC" on its
        ; first row; a dot follows for every file
        ld bc,#7FC0
        out (c),c
        ld a,(kx_scr)
        rrca
        rrca
        ld bc,#BC0C
        out (c),c
        inc b
        out (c),a
        ld bc,#BC0D
        out (c),c
        inc b
        xor a
        out (c),a
        ld a,(kx_scr)
        ld h,a
        ld l,0
        ld d,h
        ld e,1
        ld (hl),0
        ld bc,#3FFF
        ldir
        xor a
        ld (kx_col),a
        ld hl,kx_text
.text   ld a,(hl)
        or a
        jr z,.said
        push hl
        call kx_char
        pop hl
        inc hl
        jr .text
.said   ld ix,kx_files
kx_file:
        ld a,(ix+0)
        or a
        jp z,kx_run
        ld a,'.'
        call kx_char
        ; ---- open
        ld hl,kx_pkt+3
        ld (hl),#81                     ; FA_REALMODE | FA_READ
        inc hl
        push ix
        pop de
        ex de,hl
        ld bc,5
        add hl,bc                       ; the name
        ld c,0
.name   ld a,(hl)
        ld (de),a
        inc hl
        inc de
        inc c
        or a
        jr nz,.name
        ld a,c
        add a,3                         ; the mode, and the command's two bytes
        ld hl,#4301
        call kx_cmd
        call kx_ans                     ; A = the handle
        cp #FF
        jp z,kx_fail
        ld (kx_fd),a
        ld a,(ix+0)                     ; its bank in the window (#C0: base RAM)
        ld bc,#7F00
        out (c),a
        ld e,(ix+1)
        ld d,(ix+2)                     ; DE = where it goes
        ld l,(ix+3)
        ld h,(ix+4)                     ; HL = bytes left
.read   ld a,h
        or l
        jr z,.close
        ld bc,128
        or a
        sbc hl,bc
        jr nc,.n
        add hl,bc
        ld c,l
        ld hl,0
.n      push hl
        ld a,(kx_fd)
        ld (kx_pkt+3),a
        ld a,c
        ld (kx_pkt+4),a
        xor a
        ld (kx_pkt+5),a
        push bc
        push de
        ld a,5
        ld hl,#4302
        call kx_cmd
        pop de
        pop bc
        ld a,c
        ld (kx_n),a
        ld bc,#7F86                     ; the answer, from the board's ROM to its place
        out (c),c
        ld hl,(kx_resp)
        inc hl
        inc hl
        inc hl
        ld a,(hl)
        inc hl
        or a
        jr nz,.bad
        ld a,(kx_n)
        ld c,a
        ld b,0
        ldir
.bad    ld bc,#7F8E
        out (c),c
        pop hl
        jp nz,kx_fail
        jr .read
.close  ld a,(kx_fd)
        ld (kx_pkt+3),a
        ld a,3
        ld hl,#4304
        call kx_cmd
        ld bc,KX_REC
        add ix,bc
        jp kx_file

kx_run: ld bc,#7FC0                     ; base RAM, as the loader leaves it
        out (c),c
        ld a,(kx_src)
        ld (#0004),a
        jp #0000

kx_fail:                                ; nothing to go back to: the machine's own reset
        ld bc,#7FC0
        out (c),c
        ld bc,#7F89                     ; the lower ROM in
        out (c),c
        jp #0000

; kx_cmd - HL = the command, A = the packet's size byte (its data and the command's two bytes):
; sent, and started. The packet's data is at kx_pkt+3 on.
kx_cmd: ld (kx_pkt),a
        ld (kx_pkt+1),hl
        ld hl,kx_pkt
        ld bc,#FE00
        ld d,(hl)
        inc d
.send   inc b
        outi
        dec d
        jr nz,.send
        ld bc,#FC00
        out (c),c
        ret

; kx_ans - A = the answer's fourth byte (a handle)
kx_ans: ld bc,#7F86
        out (c),c
        ld hl,(kx_resp)
        inc hl
        inc hl
        inc hl
        ld a,(hl)
        ld bc,#7F8E
        out (c),c
        ret

; kx_char - character A at the next column of the screen's first row, from the machine's own font
; (the lower ROM's, 8 bytes a character from #3800). Base RAM in the window meanwhile.
kx_char:
        ld l,a
        ld h,0
        add hl,hl
        add hl,hl
        add hl,hl
        ld de,#3800
        add hl,de                       ; its eight bytes
        ld a,(kx_col)
        ld e,a
        inc a
        ld (kx_col),a
        ld a,(kx_scr)
        ld d,a                          ; DE = its place on the screen
        ld bc,#7FC0
        out (c),c
        ld bc,#7F8A                     ; the lower ROM in
        out (c),c
        ld b,8
.row    ld a,(hl)
        ld (de),a
        inc hl
        ld a,d
        add a,8                         ; a line down: #800 on
        ld d,a
        djnz .row
        ld bc,#7F8E
        out (c),c
        ret

kx_text: db "Loading LinCPC ",0
kx_col: db 0
kx_name: db "M4 BOAR",'D'+#80
kx_resp: dw 0
kx_fd:  db 0
kx_n:   db 0
kx_pkt: ds 28
        ds 64
kx_stack:
kx_end:
