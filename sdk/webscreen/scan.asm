;=============================================================================
; scan.asm - what has changed on the screen, for webscreen.cpp (plan item 235)
;
; In assembler because it goes over 16K several times a second: 0.1 s a time, in C++ it
; would be 6. tools/mkblob.py makes it relocatable; the program copies it into its private memory.
;
; It runs with the screen's bank in the window: the record at +S_CALL is a call into another
; part of the program (RST #20), which maps that bank, comes to s_scan, which is
; in private memory and so still there, and maps the program's own bank again. The program writes
; the bank into the record.
;
; The screen's memory is looked at in 256 pieces of 64 bytes. Of each there is a sum of two bytes from the last
; time; where it is another now, the piece goes out:
;   its number, 8 bytes with a bit for each of its bytes (the first is bit 7): 1 if it is not the same as the
;   one before it (before the first: 0), and then those bytes
; It stops when the room is less than a piece may need (73 bytes) or all are done.
;=============================================================================
        org BLORG
s_call: rst #20                         ; +0
        dw s_scan
s_bank: db 0                            ; +3
s_at:   dw 0                            ; +4: the piece to look at next, 256: none
s_out:  dw 0                            ; +6: where the next goes
s_end:  dw 0                            ; +8: behind the room for them, less 73
s_sums: dw 0                            ; +10: 512 bytes
s_one:  db 0                            ; +12: this piece goes out also if its sum is the same
s_all:  db 0                            ; +13: 1: all of them do

s_scan: push ix                         ; (C++ has its variables by it)
s_loop: ld a,(s_at+1)
        or a
        jp nz,s_ret
        ld hl,(s_end)                   ; room for one more?
        ld de,(s_out)
        or a
        sbc hl,de
        jp c,s_ret
        ld a,(s_at)                     ; the piece: #4000 + 64 x its number
        ld l,a
        ld h,0
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,hl
        set 6,h
        push hl
        ld b,16                         ; its sums: A takes each byte and turns, and D adds up every fourth A
        xor a                           ; (plain sums, E of the bytes and D of E, did not tell 64 bytes #00 from
        ld d,a                          ; 64 bytes #F0: an area that is filled with another pen)
s_sum:  add a,(hl)
        rrca
        inc l
        add a,(hl)
        rrca
        inc l
        add a,(hl)
        rrca
        inc l
        add a,(hl)
        rrca
        inc hl
        ld e,a
        add a,d
        ld d,a
        ld a,e
        djnz s_sum
        ld a,(s_at)
        ld l,a
        ld h,0
        add hl,hl
        ld bc,(s_sums)
        add hl,bc
        ld a,(hl)                       ; the same as last time?
        ld (hl),e
        inc hl
        cp e
        jr nz,s_new
        ld a,(hl)
        cp d
        jr nz,s_new
        ld a,(s_all)
        or a
        jr nz,s_new
        ld a,(s_at)
        ld hl,s_one
        cp (hl)
        jr z,s_send
        pop hl
        jr s_next
s_new:  ld (hl),d
s_send: ld hl,(s_out)
        ld a,(s_at)
        ld (hl),a
        inc hl
        push hl
        ld de,8
        add hl,de
        ex de,hl                        ; DE: where the bytes go
        pop ix                          ; IX: the bits
        pop hl
        ld c,0                          ; the byte before
        ld b,8
s_row:  push bc
        ld b,8
        ld a,1                          ; (the 1 falls out after eight bits)
s_bit:  ex af,af'
        ld a,(hl)
        cp c
        jr z,s_same
        ld c,a
        ld (de),a
        inc de
        ex af,af'
        scf
        jr s_put
s_same: ex af,af'
        or a
s_put:  rla
        inc hl
        djnz s_bit
        ld (ix+0),a
        inc ix
        ld a,c
        pop bc
        ld c,a
        djnz s_row
        ld (s_out),de
s_next: ld hl,(s_at)
        inc hl
        ld (s_at),hl
        jp s_loop
s_ret:  pop ix
        ret
