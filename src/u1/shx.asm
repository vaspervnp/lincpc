;=============================================================================
; LinCPC - the shell's arithmetic (plan item 214)
;
; With a RAM expansion only. No bank has room for this code or for
; u1/shloop.asm: they come behind the seed root file system (LCROOT.BIN, base
; page 1) and move to the last pages of the kernel's two banks when the boot's
; code there has run (sx_move, called by kmain). A plain 6128 gives those
; pages to the pool. It is user mode code all the same: the shell calls it
; with sh_x (u1/sh.asm), and it calls the shell's routines with xu, both
; through ucall (low/core.asm).
;=============================================================================
XV_D            equ SH_GS                       ; 4: a divisor, a factor (sh_glob's fields: it is done
XV_SR           equ SH_GP                       ; by then); the signs of right and left; what is
XV_SL           equ SH_GP+1                     ; asked of a division (1: the remainder)
XV_OP           equ SH_GFD
XV_SP           equ SH_VV                       ; 2: the stack to go back to after an error

;-----------------------------------------------------------------------------
; $((EXPR)): whole numbers of 32 bits with their sign
;-----------------------------------------------------------------------------
; x_arith - HL = the text behind a $, at a "(". If it is "((" the value of what stands there
; goes to the command being built (as sh_emit does) and HL behind the "))". CF=1: it is not.
; What is wrong is said, and the command is emptied: it does not run, $? is 1.
x_arith:
        ld a,(hl)
        inc hl
        cp (hl)
        jr z,.is
        dec hl
        scf
        ret
.is     inc hl
        push bc
        push ix
        push hl
        pop ix                          ; IX = the text
        ld hl,0
        add hl,sp
        ld (iy+XV_SP),l
        ld (iy+XV_SP+1),h
        ld a,1
        call x_expr
        call x_close
        call x_close
        call x_emit
.out    push ix
        pop hl
        pop ix
        pop bc
        or a
        ret
x_div0: ld hl,x_s_div0
        jr x_err
x_bad:  ld hl,x_s_bad
x_err:  ld e,(iy+XV_SP)
        ld d,(iy+XV_SP+1)
        ex de,hl
        ld sp,hl
        ex de,hl
        call eputs
        ld (iy+SH_STAT),1
        ld hl,SH_CMD
        call ivar
        ld (iy+SH_DP),l
        ld (iy+SH_DP+1),h
.end    ld a,(ix+0)
        or a
        jr z,x_arith.out
        inc ix
        jr .end

x_close:                                ; a ")" must be next
        call x_sp
        inc ix
        cp ')'
        jr nz,x_bad
        ret

x_sp:   ld a,(ix+0)                     ; A = the next character that is not a space
        cp ' '
        ret nz
        inc ix
        jr x_sp

; x_expr - A = the lowest precedence to take: the value of what stands at IX -> DEHL
x_expr: push af
        call x_unary
.more   push hl
        push de
        call x_op                       ; A = its precedence, BC = its routine, E = its length
        jr c,.done
        ld hl,5
        add hl,sp
        cp (hl)
        jr c,.done                      ; (it binds less: whoever called takes it)
        ld d,0
        add ix,de
        push bc
        inc a
        call x_expr                     ; what is right of it
        pop bc
        exx
        pop de
        pop hl                          ; and what is left
        exx
        call .do
        jr .more
.do     push de                         ; the routine gets DEHL = left, BC = right's low half,
        push bc                         ; its high half on the stack, above where it goes back to
        push hl
        exx
        pop bc
        ret
.done   pop de
        pop hl
        pop bc
        ret

; x_op - the operator at IX. CF=1: there is none
x_op:   call x_sp
        ld hl,x_ops
.e      ld a,(hl)
        or a
        scf
        ret z
        inc hl
        ld b,(hl)
        inc hl
        cp (ix+0)
        jr nz,.no
        ld e,1
        ld a,b
        or a
        jr z,.hit
        inc e
        cp (ix+1)
        jr z,.hit
.no     inc hl
        inc hl
        inc hl
        jr .e
.hit    ld a,(hl)
        inc hl
        ld c,(hl)
        inc hl
        ld b,(hl)
        or a
        ret
x_ops:  db "||",1
        dw x_lor
        db "&&",2
        dw x_land
        db "|",0,3
        dw x_or
        db "^",0,4
        dw x_xor
        db "&",0,5
        dw x_and
        db "==",6
        dw x_eq
        db "!=",6
        dw x_ne
        db "<<",8
        dw x_shl
        db ">>",8
        dw x_shr
        db "<=",7
        dw x_le
        db ">=",7
        dw x_ge
        db "<",0,7
        dw x_lt
        db ">",0,7
        dw x_gt
        db "+",0,9
        dw x_add
        db "-",0,9
        dw x_sub
        db "*",0,10
        dw x_mul
        db "/",0,10
        dw x_div
        db "%",0,10
        dw x_mod
        db 0

x_unary:
        call x_sp
        inc ix
        cp '-'
        jp z,.neg
        cp '+'
        jr z,x_unary
        cp '!'
        jr z,.not
        cp CH_TILDE
        jr z,.cpl
        cp '('
        jr z,.par
        cp '$'
        jr z,.var
        dec ix
        sub '0'
        cp 10
        jp c,x_num
.name   push ix
        pop de                          ; DE = a name, B = its length
        ld b,0
.nl     ld a,(ix+0)
        call x_isname
        jr c,.ne
        inc ix
        inc b
        jr .nl
.ne     ld a,b
        or a
        jp z,x_bad
        call x_find                     ; HL = its value: a number, else 0
        push ix
        push hl
        pop ix
        ld a,(ix+0)
        cp '-'
        jr nz,.p
        inc ix
.p      push af
        call x_num
        pop af
        pop ix
        ret nz
        jr x_neg
.var    ld a,(ix+0)                     ; $NAME, $?
        cp '?'
        jr nz,.name
        inc ix
        ld l,(iy+SH_STAT)
        ld h,0
        ld d,h
        ld e,h
        ret
.par    ld a,1
        call x_expr
        jp x_close
.not    call x_unary
        ld a,d
        or e
        or h
        or l
        cp 1
        sbc a,a
        jr x_bool
.cpl    call x_unary                    ; ~v = -v - 1
        call x_neg
        ld a,h
        or l
        dec hl
        ret nz
        dec de
        ret
.neg    call x_unary

x_neg:  xor a                           ; DEHL = -DEHL
        sub l
        ld l,a
        ld a,0
        sbc a,h
        ld h,a
        ld a,0
        sbc a,e
        ld e,a
        ld a,0
        sbc a,d
        ld d,a
        ret

; the operators: DEHL = left, BC and the word on the stack = right -> DEHL
x_eq:   ld a,2                          ; what holds: 4 less, 2 equal, 1 more
        jr x_rel
x_ne:   ld a,5
        jr x_rel
x_lt:   ld a,4
        jr x_rel
x_le:   ld a,6
        jr x_rel
x_gt:   ld a,1
        jr x_rel
x_ge:   ld a,3
x_rel:  ex af,af'
        or a
        sbc hl,bc
        pop bc
        ex de,hl
        sbc hl,bc
        ld a,h
        jp po,.nv
        cpl                             ; (an overflow: the sign is the other)
.nv     rlca
        ld c,4
        jr c,.m
        ld a,h
        or l
        or d
        or e
        ld c,2
        jr z,.m
        dec c
.m      ex af,af'
        and c
x_bool: ld hl,0                         ; NZ: 1, Z: 0
        ld d,h
        ld e,h
        ret z
        inc l
        ret

x_lor:  ld a,d
        or e
        or h
        or l
        or b
        or c
        pop de
        or d
        or e
        jr x_bool
x_land: ld a,d
        or e
        or h
        or l
        pop de
        ld h,a
        ld a,b
        or c
        or d
        or e
        jr z,x_bool
        ld a,h
        or a
        jr x_bool

x_add:  add hl,bc
        pop bc
        ex de,hl
        adc hl,bc
        ex de,hl
        ret
x_sub:  or a
        sbc hl,bc
        pop bc
        ex de,hl
        sbc hl,bc
        ex de,hl
        ret

x_and:  ld a,l
        and c
        ld l,a
        ld a,h
        and b
        ld h,a
        pop bc
        ld a,e
        and c
        ld e,a
        ld a,d
        and b
        ld d,a
        ret
x_or:   ld a,l
        or c
        ld l,a
        ld a,h
        or b
        ld h,a
        pop bc
        ld a,e
        or c
        ld e,a
        ld a,d
        or b
        ld d,a
        ret
x_xor:  ld a,l
        xor c
        ld l,a
        ld a,h
        xor b
        ld h,a
        pop bc
        ld a,e
        xor c
        ld e,a
        ld a,d
        xor b
        ld d,a
        ret

x_shl:  ld a,c
        pop bc
        and 31
        ret z
        ld b,a
.l      call x_dbl
        djnz .l
        ret
x_shr:  ld a,c
        pop bc
        and 31
        ret z
        ld b,a
.l      sra d
        rr e
        rr h
        rr l
        djnz .l
        ret
x_dbl:  add hl,hl
        ex de,hl
        adc hl,hl
        ex de,hl
        ret

; x_mul - the other registers hold right too (x_expr.do): its bits from the top, the product
; doubled at each
x_mul:  pop bc
        call x_setd
        ld hl,0
        ld d,h
        ld e,h
        ld b,32
.l      call x_dbl
        exx
        call x_dbl
        exx
        jr nc,.n
        ld a,l
        add a,(iy+XV_D)
        ld l,a
        ld a,h
        adc a,(iy+XV_D+1)
        ld h,a
        ld a,e
        adc a,(iy+XV_D+2)
        ld e,a
        ld a,d
        adc a,(iy+XV_D+3)
        ld d,a
.n      djnz .l
        ret

x_setd: ld (iy+XV_D),l
        ld (iy+XV_D+1),h
        ld (iy+XV_D+2),e
        ld (iy+XV_D+3),d
        ret

x_mod:  ld a,1
        jr x_dm
x_div:  xor a
x_dm:   ld (iy+XV_OP),a
        pop bc
        exx                             ; right
        ld a,d
        ld (iy+XV_SR),a
        or e
        or h
        or l
        jp z,x_div0
        bit 7,d
        call nz,x_neg
        call x_setd
        exx                             ; left
        ld (iy+XV_SL),d
        bit 7,d
        call nz,x_neg
        call x_divu
        ld a,(iy+XV_SL)                  ; a remainder has the sign of what was divided
        bit 0,(iy+XV_OP)
        jr nz,.mod
        xor (iy+XV_SR)
        jr .s
.mod    exx
.s      rlca
        ret nc
        jp x_neg

; x_divu - DEHL / X_D, without signs -> DEHL, the remainder in the other registers. Keeps BC.
x_divu: exx
        ld hl,0
        ld d,h
        ld e,h
        ld b,32
.l      exx
        call x_dbl
        exx
        adc hl,hl
        ex de,hl
        adc hl,hl
        ex de,hl
        push de
        push hl
        ld a,l
        sub (iy+XV_D)
        ld l,a
        ld a,h
        sbc a,(iy+XV_D+1)
        ld h,a
        ld a,e
        sbc a,(iy+XV_D+2)
        ld e,a
        ld a,d
        sbc a,(iy+XV_D+3)
        ld d,a
        jr nc,.fits
        pop hl
        pop de
        jr .n
.fits   pop af
        pop af
        exx
        inc l
        exx
.n      djnz .l
        exx
        ret

; x_num - the number at IX -> DEHL (0 if there is none): decimal, or 0x and hexadecimal
x_num:  ld hl,0
        ld d,h
        ld e,h
        ld b,10
        ld a,(ix+0)
        cp '0'
        jr nz,.l
        ld a,(ix+1)
        or #20
        cp 'x'
        jr nz,.l
        inc ix
        inc ix
        ld b,16
.l      ld a,(ix+0)
        sub '0'
        cp 10
        jr c,.d
        or #20
        sub #27
        cp 10
        ret c
.d      cp b
        ret nc
        inc ix
        push de
        push hl
        call x_dbl
        call x_dbl                      ; * 4
        bit 4,b
        jr nz,.hex
        ld c,a
        ld a,b                          ; (B back after the sum)
        ld (iy+XV_OP),c
        pop bc
        add hl,bc
        pop bc
        ex de,hl
        adc hl,bc
        ex de,hl                        ; * 5
        ld b,a
        ld a,(iy+XV_OP)
        jr .two
.hex    pop hl
        pop de
        call x_dbl
        call x_dbl
        call x_dbl
.two    call x_dbl
        ld c,a
        ld a,l
        add a,c
        ld l,a
        jr nc,.l
        inc h
        jr nz,.l
        inc de
        jr .l

; x_isname - CF=0 if A may be part of a variable's name
x_isname:
        cp '_'
        ret z
        cp '0'
        ret c
        cp '9'+1
        ccf
        ret nc
        and #DF
        cp 'A'
        ret c
        cp 'Z'+1
        ccf
        ret

; x_find - DE = a name, B = its length -> HL = its value (an empty one if it is not set)
x_find: exx
        ld hl,sh_find                   ; (HL = NAME=value, or CF=1 and HL at an empty word)
        exx
        ld a,BANK_U1
        call ucall
        ret c
        ld c,b
        ld b,0
        add hl,bc
        inc hl
        ret

; x_emit - DEHL in decimal onto the command
x_emit: bit 7,d
        jr z,.pos
        call x_neg
        ld a,'-'
        call x_putc
.pos    ld a,d
        or e
        jr nz,.big
        ex de,hl                        ; 16 bits: the library's, a digit in a tenth of the time
        ld hl,-6
        add hl,sp
        ld sp,hl
        ex de,hl
        call utoa
.u      ld a,(hl)
        inc hl
        or a
        jr z,.ue
        call x_putc
        jr .u
.ue     ld hl,6
        add hl,sp
        ld sp,hl
        ret
.big    push hl
        push de
        ld hl,10
        ld d,h
        ld e,h
        call x_setd
        pop de
        pop hl
        ld c,0
.d      call x_divu
        exx
        ld a,l
        exx
        add a,'0'
        push af
        inc c
        ld a,d
        or e
        or h
        or l
        jr nz,.d
.o      pop af
        call x_putc
        dec c
        jr nz,.o
        ret

x_putc: dec (iy+SH_ROOM)                ; (sh_emit)
        jr nz,.ok
        inc (iy+SH_ROOM)
        ret
.ok     push hl
        ld l,(iy+SH_DP)
        ld h,(iy+SH_DP+1)
        ld (hl),a
        inc hl
        ld (iy+SH_DP),l
        ld (iy+SH_DP+1),h
        pop hl
        ret

x_s_bad:        db "sh: $((...)) is wrong",10,0
x_s_div0:       db "sh: division by 0",10,0
