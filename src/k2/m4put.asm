;=============================================================================
; LinCPC kernel - a program's code from the SD card straight into its pages
; (plan items 144, 187)
;
; A program on the card came through the board's read as any file does: the
; answer out of the board's ROM into m4_ans, from there into the loader's
; buffer, from there into the program's page, 128 bytes for each command.
; Now the loader asks for all the code of a part at once (m4_pm), m4f_read
; (k2/m4.asm) takes it off what is left of the file and m4_code, here, has
; the board read it, #800 bytes a command (what the board's own ROM asks
; for), and copies it out of the ROM into the pages themselves.
;
; The copy runs in LOW, since the page's bank is in the window while it does,
; and LOW's stored part is full: m4_pgput and m4_romcp are assembled here,
; behind area_start (so with a RAM expansion only: a plain 6128 gives these
; pages to its pool), and copied into LOW's data at the boot, by sv_setup
; (k2/pace.asm). Where they are not (m4_ok is 0), the loader reads as before.
;=============================================================================
m4put_init:
        ld hl,put_src
        ld de,m4_pgput
        ld bc,PUT_LEN
        ldir
        ld a,#FF
        ld (m4_ok),a
        ret

; m4_code - DE bytes, all the code that is left of a part, from handle A into
; the run of pages at ld_off / ld_dst. BC = what the loader asked for.
; out: BC as it came, or 0 if the board said no (the loader gives up)
; A page of the answer at a time out of the ROM, interrupts on between two.
m4_code:
        push bc
        ld (mc_fd),a
.cmd    ld a,d
        or e
        jp z,.done
        ld hl,#800                      ; this command's bytes: #800, or what is left
        ld a,d
        cp 8
        jr nc,.n
        ld h,d
        ld l,e
.n      ex de,hl                        ; DE = this command's, HL = all that is left
        or a
        sbc hl,de
        push hl                         ; left after it
        push de
.lock   ld a,(m4_lock)                  ; the board is one device (m4_acquire, k2/m4.asm)
        or a
        jr z,.free
        ld hl,m4_lock
        ld de,5
        call ksleep
        jr .lock
.free   inc a
        ld (m4_lock),a
        pop de
        ld bc,#FE00                     ; C_READ: 5 bytes follow, the command, the handle,
        ld a,5                          ; how many
        out (c),a
        ld a,C_READ & #FF
        out (c),a
        ld a,C_READ >> 8
        out (c),a
        ld a,(mc_fd)
        out (c),a
        out (c),e
        out (c),d
        ld bc,#FC00                     ; go
        out (c),c
        push de
        ld hl,(m4_resp)                 ; the answer's head: its fourth byte is 0 when all is well
        ld de,m4_ans
        ld bc,4
        call m4_pgput+ROMCP
        pop de
        ld a,(m4_ans+3)
        or a
        jr nz,.err
        ld hl,(m4_resp)
        inc hl
        inc hl
        inc hl
        inc hl
.piece  ld a,d                          ; HL = where the bytes are in the ROM, DE = how many
        or e
        jr z,.next
        ld bc,256
        ld a,d
        or a
        jr nz,.p
        ld b,a
        ld c,e
.p      ex de,hl
        or a
        sbc hl,bc
        ex de,hl
        push de
        call m4_pgput                   ; (HL moves on, and ld_off)
        pop de
        jr .piece
.next   call .unlock
        pop de                          ; what is left of the code
        jp .cmd
.err    call .unlock
        pop de
        pop bc
        ld bc,0
        or a
        ret
.done   pop bc
        ret
.unlock xor a
        ld (m4_lock),a
        ld hl,m4_lock
        jp wakeup
mc_fd:  db 0

; m4_pgput (LOW's data) - BC bytes at HL in the board's ROM to where the
; loader fills: ld_off the place, ld_dst the page (a run of pages in one bank,
; so a piece may end in the next page). out: HL and ld_off behind them.
put_src:
        push hl
        ld hl,(ld_dst)
        call pg_enter                   ; the page's bank into the window (keeps BC)
        ld hl,(ld_off)                  ; the place and, behind it, the page
        ld d,h
        ld e,l
        add hl,bc
        ld (ld_off),hl
        ld hl,WIN_BASE
        add hl,de
        ex de,hl                        ; DE = where that is in the window
        ld hl,pg_leave                  ; (the kernel's bank again, after the copy)
        ex (sp),hl
ROMCP           equ $-put_src
; m4_romcp (LOW's data, behind m4_pgput) - BC bytes at HL in the board's ROM
; to DE, below #C000. The ROM covers #C000-#FFFF while it is in, where a
; process's stack may be: SP stands below it, nothing is pushed and no
; interrupt comes in, as in m4_rom_copy (k2/m4.asm). Interrupts are on after it.
        ld (m4_cnt),bc
        di
        ld (m4_psp),sp
        ld sp,#C000
        ld bc,#7F00
        ld a,(ga_mode)                  ; the screen's mode, upper ROM in
        and #F7
        out (c),a
        ld bc,(m4_cnt)
        ldir
        ld bc,#7F00
        ld a,(ga_mode)
        out (c),a
        ld sp,(m4_psp)
        ei
        ret
PUT_LEN         equ $-put_src
        print "m4_pgput bytes: ",PUT_LEN
        assert PUT_LEN <= 68, "m4_pgput is larger than its place in LOW"
