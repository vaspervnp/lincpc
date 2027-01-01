;=============================================================================
; fdc.asm - commands to the floppy controller (uPD765), for dsk.cpp (plan item 234)
;
; In assembler because C++ has no IN and OUT, and because a byte of a sector has to be
; taken within 27 microseconds. tools/mkblob.py makes it relocatable.
;
; int run(list, count, buf, n): count commands of n bytes each, one right after the other, so
; that the sectors of a track are caught as they come by. An entry of the list has 16 bytes:
; the command (9 at most), from +9 the results (7 at most). What the commands read goes to buf,
; what they write comes from it, each where the one before stopped. Interrupts are off
; during a command and on between two, but for READ ID. Back come the commands done: fewer than count when
; the controller did not answer. At +6 (a word) lies the time spent waiting for sectors,
; in passes of 10 us, added up, for the clock (interrupts are off then).
;
; void out(port, byte)
; int stime(p): the system's clock set, 7 bytes from p (system call 30)
;=============================================================================
NR_STIME equ 30
        org BLORG
        jp f_run
        jp f_out
f_wait: dw 0                            ; +6
        jp f_time                       ; +8

f_out:  ld hl,4
        add hl,sp
        ld c,(hl)
        inc hl
        ld b,(hl)
        inc hl
        ld a,(hl)
        out (c),a
        ret

f_time: ld hl,4
        add hl,sp
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a
        rst #08
        db NR_STIME
        ld hl,0
        ret nc
        dec hl
        ret

f_run:  ld hl,4                         ; (the address and where to go back come first)
        add hl,sp
        ld e,(hl)                       ; the list
        inc hl
        ld d,(hl)
        inc hl
        ld a,(hl)                       ; so many
        ld (f_left),a
        ld (f_all),a
        inc hl
        inc hl
        ld a,(hl)
        inc hl
        ld (f_buf),a
        ld a,(hl)
        ld (f_buf+1),a
        inc hl
        ld a,(hl)
        ld (f_n),a

r_next: ld a,(f_left)
        or a
        jp z,r_done
        push de                         ; the entry
        di
        ld a,(f_n)
        ld h,a
r_cmd:  ld bc,#FB7E                     ; a byte of the command
        ld l,0
r_rdy:  in a,(c)
        add a,a                         ; RQM -> carry, DIO -> sign
        jr c,r_put
        dec l
        jr nz,r_rdy
        jp r_bad
r_put:  jp m,r_bad                      ; it wants to be read: out of step
        inc c
        ld a,(de)
        out (c),a
        inc de
        dec h
        jr nz,r_cmd

        ld hl,(f_buf)
        ld bc,#FB7E
        ld de,0
r_1st:  inc e                           ; waiting: 10 us a pass, 0.7 s at most (the disc turns twice for
        jr z,r_carry                    ; a sector that is not there). The first byte is to be taken
        in a,(c)                        ; within 27 us, too: so no more than is needed here
        jp p,r_1st
        and #60
        cp #60                          ; bytes from the disc?
        jr z,r_byte1
        cp #20                          ; bytes to it?
        jr z,w_byte1
        push de
        jr r_res                        ; the results already
r_carry: inc d
        jr nz,r_1st
        jp r_bad

r_byte1: inc c
        in a,(c)
        dec c
        ld (hl),a
        inc hl
        push de                         ; (the passes, for the clock)
        ld de,0                         ; from here on the looks in vain, 0.7 s of them for the whole transfer
        jr r_w
r_byte: inc c                           ; from the disc: 22 us a byte, and looked for every 11
        in a,(c)
        dec c
        ld (hl),a
        inc hl
r_w:    in a,(c)
        jp m,r_ok
        dec e
        jr nz,r_w
        dec d
        jr nz,r_w
        pop de
        jp r_bad
r_ok:   and #20
        jr nz,r_byte
        jr r_res

w_byte1: inc c
        ld a,(hl)
        out (c),a
        dec c
        inc hl
        push de
        ld de,0
        jr w_w
w_byte: inc c                           ; to the disc
        ld a,(hl)
        out (c),a
        dec c
        inc hl
w_w:    in a,(c)
        jp m,w_ok
        dec e
        jr nz,w_w
        dec d
        jr nz,w_w
        pop de
        jp r_bad
w_ok:   and #20
        jr nz,w_byte

r_res:  ld (f_buf),hl
        pop de
        ld hl,(f_wait)
        add hl,de
        jr nc,r_sum
        ld hl,#FFFF
r_sum:  ld (f_wait),hl
        pop hl                          ; the results, as many as there are
        push hl
        ld de,9
        add hl,de
        ld d,7
r_more: ld bc,#FB7E
        ld e,20                         ; (the next byte is there after 12 us; a command without results:
r_r:    in a,(c)                        ; none, and the controller wants a new command)
        cp #C0
        jr nc,r_take
        dec e
        jr nz,r_r
        jr r_end
r_take: inc c
        in a,(c)
        ld (hl),a
        inc hl
        dec d
        jr nz,r_more
r_end:  ld a,(f_n)                      ; (READ ID, two bytes long: the headers of a track go by one after the
        cp 2                            ; other, and one would be missed if another program had its turn now)
        jr z,r_off
        ei
r_off:  pop hl
        ld de,16
        add hl,de
        ex de,hl
        ld hl,f_left
        dec (hl)
        jp r_next

r_bad:  ei
        pop de
r_done: ei
        ld a,(f_all)
        ld hl,f_left
        sub (hl)
        ld l,a
        ld h,0
        ret

f_left: db 0
f_all:  db 0
f_n:    db 0
f_buf:  dw 0
