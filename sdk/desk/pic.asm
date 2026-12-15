;=============================================================================
; pic.asm - the desktop's copying routines (desktop.md section 5)
;
; The desktop's picture is in whole banks, the screen in base RAM page 1, the
; desk program's code in its own banks: all seen only through the window at
; #4000. So these routines run from desk's private memory (HIGH): desk copies
; them into a page-aligned buffer of its heap, adds the page to the high bytes
; that tools/mkblob.py lists (it assembles this twice, at 0 and at #100), and
; fills in the addresses the kernel gave it (DESK_PICTURE). They switch the
; window with the kernel's bank_set, which also keeps cur_bank, so being
; preempted half way is safe, and put the caller's bank back at the end.
;
; Called from C++ through desk_call(address, arguments ...) of the library, which jumps
; here with its own first argument still on the stack: the arguments of a routine are the
; words after it.
; A screen address is #4000-#7FFF (the screen mapped in the window, the
; picture starting at 0); a picture address #4000-#7EFF of its bank.
;=============================================================================
        org BLORG
        jp p_show                       ; +0 show(bank, from, at, w, h): the picture to the screen
        jp p_put                        ; +3 put(bank, at, from, w, h): memory (HIGH) to the picture
        jp p_fill                       ; +6 fill(bank, at, byte, w, h): a rectangle of the picture
        jp p_move                       ; +9 move(at, from, w, h, back): screen to screen
p_bset: dw 0                            ; +12 the address of bank_set (desk fills it in)
p_curb: dw 0                            ; +14 that of cur_bank
p_scr:  db 0                            ; +16 the screen's bank byte
p_strd: dw 160                          ; +17 the picture's line, in bytes
p_old:  db 0
p_w:    dw 0
p_src:  dw 0
p_dst:  dw 0
p_lbuf: ds 160

; p_bank - A = a bank byte into the window (through bank_set). Keeps HL, DE, BC.
p_bank: push hl
        ld hl,(p_bset)
        ex (sp),hl
        ret

; p_args - IX = the arguments (after push ix and the call); the caller's bank kept
p_args: ld hl,(p_curb)
        ld a,(hl)
        ld (p_old),a
        ld a,(ix+6)
        ld (p_w),a
        xor a
        ld (p_w+1),a
        ret

; p_next - HL = a screen address -> the one a line below
p_next: ld de,#0800
        add hl,de
        ld a,h
        cp #80
        ret c
        ld de,#C050
        add hl,de
        ret

; p_prev - HL = a screen address -> the one a line above
p_prev: ld de,#F800
        add hl,de
        ld a,h
        cp #40
        ret nc
        ld de,#3FB0
        add hl,de
        ret

p_show: push ix
        ld ix,6
        add ix,sp
        call p_args
        ld l,(ix+2)
        ld h,(ix+3)
        ld (p_src),hl
        ld l,(ix+4)
        ld h,(ix+5)
        ld (p_dst),hl
        ld b,(ix+8)
.line   push bc
        ld a,(ix+0)
        call p_bank
        ld hl,(p_src)
        ld de,p_lbuf
        ld bc,(p_w)
        ldir
        ld a,(p_scr)
        call p_bank
        ld hl,p_lbuf
        ld de,(p_dst)
        ld bc,(p_w)
        ldir
        ld hl,(p_src)
        ld de,(p_strd)
        add hl,de
        ld (p_src),hl
        ld hl,(p_dst)
        call p_next
        ld (p_dst),hl
        pop bc
        djnz .line
p_done: ld a,(p_old)
        call p_bank
        pop ix
        ret

p_put:  push ix
        ld ix,6
        add ix,sp
        call p_args
        ld a,(ix+0)
        call p_bank
        ld e,(ix+2)
        ld d,(ix+3)
        ld l,(ix+4)
        ld h,(ix+5)
        ld b,(ix+8)
.line   push bc
        push de
        ld bc,(p_w)
        ldir
        pop de
        ex de,hl
        ld bc,(p_strd)
        add hl,bc
        ex de,hl
        pop bc
        djnz .line
        jr p_done

p_fill: push ix
        ld ix,6
        add ix,sp
        call p_args
        ld a,(ix+0)
        call p_bank
        ld l,(ix+2)
        ld h,(ix+3)
        ld b,(ix+8)
.line   push bc
        push hl
        ld a,(ix+4)
        ld (hl),a
        ld bc,(p_w)
        dec bc
        ld a,b
        or c
        jr z,.one
        ld d,h
        ld e,l
        inc de
        ldir
.one    pop hl
        ld bc,(p_strd)
        add hl,bc
        pop bc
        djnz .line
        jr p_done

; move(at, from, w, h, back): back = 0 top line first, each line forwards (what moves up or
; left); back = 1 the bottom line first, each line backwards (what moves down or right)
p_move: push ix
        ld ix,6
        add ix,sp
        ld hl,(p_curb)
        ld a,(hl)
        ld (p_old),a
        ld a,(ix+4)
        ld (p_w),a
        xor a
        ld (p_w+1),a
        ld a,(p_scr)
        call p_bank
        ld l,(ix+0)
        ld h,(ix+1)
        ld (p_dst),hl
        ld l,(ix+2)
        ld h,(ix+3)
        ld (p_src),hl
        ld a,(ix+8)
        or a
        jr nz,p_back
        ld b,(ix+6)
.line   push bc
        ld hl,(p_src)
        ld de,(p_dst)
        ld bc,(p_w)
        ldir
        ld hl,(p_src)
        call p_next
        ld (p_src),hl
        ld hl,(p_dst)
        call p_next
        ld (p_dst),hl
        pop bc
        djnz .line
        jp p_done
p_back: ld b,(ix+6)                     ; to the bottom line first
        dec b
        jr z,.last
.down   push bc
        ld hl,(p_src)
        call p_next
        ld (p_src),hl
        ld hl,(p_dst)
        call p_next
        ld (p_dst),hl
        pop bc
        djnz .down
.last   ld b,(ix+6)
.line   push bc
        ld bc,(p_w)
        dec bc
        ld hl,(p_src)
        add hl,bc
        ex de,hl
        ld hl,(p_dst)
        add hl,bc
        ex de,hl
        inc bc
        lddr
        ld hl,(p_src)
        call p_prev
        ld (p_src),hl
        ld hl,(p_dst)
        call p_prev
        ld (p_dst),hl
        pop bc
        djnz .line
        jp p_done
