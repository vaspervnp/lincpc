;=============================================================================
; nrt.asm - what stands in front of a compiled SuperBASIC program's code (sdk/sb/sbc.cpp, plan item 240)
;
; In assembler because it is the machine code's own: the sums that take more than a line, and the way out to the C of the
; runtime (sdk/sb/sbrun.cpp) and back. tools/mkblob.py makes it relocatable; sbc puts it at the beginning of the code.
;
; The program has a stack of its own, on that of native() (sbrun.cpp). To have something done by C it calls n_svc with a
; number and a word behind the call: the stacks are changed, native() does it, and comes back through n_enter with the value.
;       +3 the service (a byte), +4 its word, +6 HL as it was, or the value that comes back, +8 C's stack, +10 the program's
;=============================================================================
        org BLORG
nrt:    jp n_enter                      ; +0
s_req:  db 0                            ; +3
s_pos:  dw 0                            ; +4
s_hl:   dw 0                            ; +6
s_csp:  dw 0                            ; +8
s_nsp:  dw 0                            ; +10
s_poll: db 0                            ; +12: how often n_poll has been called
s_a:    ds 16                           ; +13: a statement's numbers (g_a)
s_two:  ds 4                            ; +29: those of a function
s_seed: dw 0                            ; +33: rnd's (g_seed, which native() brings and takes)
s_low:  dw 0                            ; +35: how far down the program's stack may go, as 65536 - that
; the places of the routines, for sbc: jumps, so that they stay where they are
        jp n_svc                        ; +37
        jp n_exit                       ; +40
        jp n_idx                        ; +43
        jp n_mul                        ; +46
        jp n_div                        ; +49
        jp n_mod                        ; +52
        jp n_shl                        ; +55
        jp n_shr                        ; +58
        jp n_lt                         ; +61
        jp n_eq                         ; +64
        jp n_ne                         ; +67
        jp n_neg                        ; +70
        jp n_abs                        ; +73
        jp n_sgn                        ; +76
        jp n_min                        ; +79
        jp n_max                        ; +82
        jp n_fix                        ; +85
        jp n_int                        ; +88
        jp n_poll                       ; +91
        jp n_peek                       ; +94
        jp n_next                       ; +97
        jp n_rnd                        ; +100
        jp n_deep                       ; +103

n_enter:
        ld (s_csp),sp
        ld sp,(s_nsp)
        ld hl,(s_hl)
        ret
n_svc:  ld (s_hl),hl                    ; call n_svc / db service / dw word
        pop hl
        ld a,(hl)
        ld (s_req),a
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld (s_pos),de
        push hl
n_out:  ld (s_nsp),sp
        ld sp,(s_csp)
        ret
n_exit: ld a,9                          ; the last return: more of them than of gosub
        ld (s_req),a
        jr n_out
n_err:  ld (s_hl),a                     ; A: a mistake, in the code before the address on the stack
        pop hl
        ld (s_pos),hl
        ld a,8
        ld (s_req),a
        jr n_out

n_deep: ld hl,(s_low)                   ; is there room for another call? Before each
        add hl,sp
        ret c
        ld a,53                         ; R_STACK
        jr n_err

n_idx:  ld a,l                          ; HL a subscript, DE how many there are. Keeps both
        sub e
        ld a,h
        sbc a,d
        ret c
        ld a,50                         ; R_SUBS
        jr n_err
n_peek: ld a,l                          ; HL an address of the language, DE where the data begins, BC its end. Keeps them
        sub e
        ld a,h
        sbc a,d
        jr c,n_pe1
        ld a,l
        sub c
        ld a,h
        sbc a,b
        ret c
n_pe1:  ld a,50
        jr n_err

n_poll: ld a,(s_poll)                   ; now and then a tune wants its next notes
        inc a
        ld (s_poll),a
        ret nz
        call n_svc
        db 10
        dw 0
        ret

n_mul:  ld a,h                          ; HL = HL x DE. The one whose high half is 0 counts: half the work
        or a
        jr z,n_mul0
        ld a,d
        or a
        jr nz,n_mul9
        ex de,hl
n_mul0: ld a,l
        ld hl,0
        jr n_mul2
n_mul9: ld a,h
        ld c,l
        ld hl,0
        ld b,8
n_mul1: add hl,hl
        add a,a
        jr nc,n_mul3
        add hl,de
n_mul3: djnz n_mul1
        ld a,c
        add hl,hl
n_mul2: repeat 7                        ; (eight times the same: a loop would be a third slower)
        add a,a
        jr nc,$+3
        add hl,de
        add hl,hl
        rend
        add a,a
        ret nc
        add hl,de
        ret

n_rnd:  push hl                         ; HL = a number from 0 to HL - 1: the high half of HL x the next one of rnd16() (sb.cpp)
        ld hl,(s_seed)
        ld a,h                          ; x = x xor x << 7, x xor x >> 9, x xor x << 8
        rra
        ld a,l
        rra
        xor h
        ld h,a
        ld a,l
        rra
        ld a,h
        rra
        xor l
        ld l,a
        xor h
        ld h,a
        ld (s_seed),hl
        ex de,hl
        pop hl
        ld a,h
        ld c,l
        ld hl,0
        ld b,16
n_rnd1: srl a
        rr c
        jr nc,n_rnd2
        add hl,de
n_rnd2: rr h
        rr l
        djnz n_rnd1
        ret

n_div:  call n_dm                       ; HL = HL / DE, cut towards zero
        ex de,hl
        ld a,c
        rla
        ret nc
n_neg:  xor a
        sub l
        ld l,a
        sbc a,a
        sub h
        ld h,a
        ret
n_mod:  call n_dm                       ; what is left: it has the sign of what was divided
        ld a,b
        rla
        ret nc
        jr n_neg
n_dm:   ld a,d
        or e
        jr nz,n_dm0
        pop hl                          ; (the call that is at fault is the one before)
        ld a,51                         ; R_DIV0
        jp n_err
n_dm0:  ld b,h                          ; B: the sign of what is divided, C: that of the result
        ld a,h
        xor d
        ld c,a
        push bc
        bit 7,h
        call nz,n_neg
        ex de,hl
        bit 7,h
        call nz,n_neg
        ex de,hl                        ; HL / DE, both as they are without a sign
        ld a,d
        or a
        jr nz,n_dms
        bit 7,e
        jr nz,n_dms
        ld b,16                         ; by a number below 128: what is left has room in A
n_dmq:  add hl,hl
        rla
        cp e
        jr c,n_dmr
        sub e
        inc l
n_dmr:  djnz n_dmq
        ex de,hl
        ld l,a
        ld h,0
        pop bc
        ret
n_dms:  ld a,h
        ld c,l
        ld hl,0
        ld b,16
n_dm1:  sla c
        rla
        adc hl,hl
        sbc hl,de
        jr nc,n_dm2
        add hl,de
        djnz n_dm1
        jr n_dm3
n_dm2:  inc c
        djnz n_dm1
n_dm3:  ld d,a                          ; DE the result, HL what is left
        ld e,c
        pop bc
        ret

n_shl:  ld a,e                          ; HL << (DE and 15)
        and 15
        ret z
        ld b,a
n_shl1: add hl,hl
        djnz n_shl1
        ret
n_shr:  ld a,e                          ; HL >> (DE and 15), the sign kept
        and 15
        ret z
        ld b,a
n_shr1: sra h
        rr l
        djnz n_shr1
        ret

n_lt:   or a                            ; carry: HL < DE, with their signs
        sbc hl,de
        ld a,h
        jp po,n_lt1
        xor 128
n_lt1:  rla
        ret
n_eq:   or a                            ; HL = HL = DE: -1 or 0
        sbc hl,de
n_eq1:  ld hl,0
        ret nz
        dec hl
        ret
n_ne:   or a
        sbc hl,de
        ret z
        ld hl,-1
        ret

n_abs:  bit 7,h
        ret z
        jp n_neg
n_sgn:  ld a,h
        or l
        ret z
        bit 7,h
        ld hl,1
        ret z
        ld hl,-1
        ret
n_min:  push hl                         ; HL or DE, whichever is less
        call n_lt
        pop hl
        ret c
        ex de,hl
        ret
n_max:  push hl
        call n_lt
        pop hl
        ret nc
        ex de,hl
        ret
n_fix:  add hl,hl                       ; a whole number as a fixed one
        add hl,hl
        add hl,hl
        add hl,hl
        ret
n_int:  sra h                           ; and back
        rr l
        sra h
        rr l
        sra h
        rr l
        sra h
        rr l
        ret

n_next: bit 7,b                         ; HL the counter, DE the last value, B the step's sign: carry: once more
        jr nz,n_next1
        ex de,hl                        ; up: unless last < counter
n_next1:                                ; down: unless counter < last
        call n_lt
        ccf
        ret
