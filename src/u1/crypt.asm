;=============================================================================
; LinCPC user bank 1 - password hashing ("$S$" scheme)
;
;   cipher       Speck64/128: 27 rounds of add / rotate / xor on 32 bit
;                words; the rotation by 8 is a byte move on a Z80
;   compression  Davies-Meyer:  H = E_block(H) xor H
;   message      the password, #80, zero padding to 16 or 32 bytes; every
;                16 byte block is used as one cipher key
;   start value  4 byte salt, then "LinC"
;   stretching   the chain is run PW_STRETCH times
;   stored as    $S$<8 hex digits salt>$<16 hex digits hash>
;
; tools/mkpasswd.py is the reference implementation (it checks the published
; Speck test vector); both must agree or nobody can log in.
;=============================================================================
PW_STRETCH      equ 32

CR_Y            equ 0                   ; chaining value, bytes 0-3
CR_X            equ 4                   ; chaining value, bytes 4-7
CR_K            equ 8                   ; round key
CR_L            equ 12                  ; key schedule words l0, l1, l2
CR_H            equ 24                  ; chaining value before the block
CR_DATA         equ 32                  ; padded password (32 bytes)
CR_I            equ 64                  ; round number
CR_J            equ 65                  ; offset of l[i mod 3]
CR_NB           equ 66                  ; blocks in the message
CR_CNT          equ 67                  ; stretch counter
CR_BN           equ 68                  ; blocks left
CR_BP           equ 69                  ; block pointer (2)
CR_SIZE         equ 72

; cr_hl / cr_de - A = offset -> HL / DE = IX + A
cr_hl:  push de
        push ix
        pop hl
        ld e,a
        ld d,0
        add hl,de
        pop de
        ret
cr_de:  ex de,hl
        call cr_hl
        ex de,hl
        ret

; (HL) = ror((HL), 8) + (DE)   on 32 bit little endian words
cr_roradd:
        ld c,(hl)
        ld b,3
.shift  inc hl
        ld a,(hl)
        dec hl
        ld (hl),a
        inc hl
        djnz .shift
        ld (hl),c
        dec hl
        dec hl
        dec hl
        ld b,4
        or a
.add    ld a,(de)
        adc a,(hl)
        ld (hl),a
        inc hl
        inc de
        djnz .add
        ret

; (HL) ^= (DE)
cr_xor: ld b,4
.loop   ld a,(de)
        xor (hl)
        ld (hl),a
        inc hl
        inc de
        djnz .loop
        ret

; (HL) = rol((HL), 3)
cr_rol3:
        ld c,3
.outer  push hl
        inc hl
        inc hl
        inc hl
        ld a,(hl)
        rla                             ; CF = bit 31
        pop hl
        push hl
        ld b,4
.inner  rl (hl)
        inc hl
        djnz .inner
        pop hl
        dec c
        jr nz,.outer
        ret

;-----------------------------------------------------------------------------
; pw_hash - HL = password, DE = 4 byte salt, IX = work area (CR_SIZE bytes)
; out: 8 byte digest at IX+0. Only the first 31 characters count.
;-----------------------------------------------------------------------------
pw_hash:
        push de
        push hl
        ld a,CR_DATA
        call cr_hl
        push hl
        ld b,32
.clear  ld (hl),0
        inc hl
        djnz .clear
        pop de
        pop hl
        ld b,31
.copy   ld a,(hl)
        or a
        jr z,.pad
        ld (de),a
        inc hl
        inc de
        djnz .copy
.pad    ld a,#80
        ld (de),a
        ld a,31
        sub b                           ; length
        cp 16
        ld a,1
        jr c,.blocks
        inc a
.blocks ld (ix+CR_NB),a
        pop hl                          ; salt
        push ix
        pop de
        ld bc,4
        ldir
        ld hl,cr_magic
        ld bc,4
        ldir
        ld (ix+CR_CNT),PW_STRETCH
.iter   ld a,CR_DATA
        call cr_hl
        ld (ix+CR_BP),l
        ld (ix+CR_BP+1),h
        ld a,(ix+CR_NB)
        ld (ix+CR_BN),a
.block  ld a,CR_K
        call cr_de
        ld l,(ix+CR_BP)
        ld h,(ix+CR_BP+1)
        ld bc,16
        ldir                            ; k, l0, l1, l2 = the block
        ld (ix+CR_BP),l
        ld (ix+CR_BP+1),h
        ld a,CR_H
        call cr_de
        push ix
        pop hl
        ld bc,8
        ldir                            ; keep H for the feed forward
        ld (ix+CR_I),0
        ld (ix+CR_J),CR_L
.round  ld a,CR_X
        call cr_hl
        push ix
        pop de
        call cr_roradd                  ; x = ror(x,8) + y
        ld a,CR_X
        call cr_hl
        ld a,CR_K
        call cr_de
        call cr_xor                     ; x ^= k
        push ix
        pop hl
        call cr_rol3                    ; y = rol(y,3)
        push ix
        pop hl
        ld a,CR_X
        call cr_de
        call cr_xor                     ; y ^= x
        ld a,(ix+CR_J)
        call cr_hl
        ld a,CR_K
        call cr_de
        call cr_roradd                  ; l = ror(l,8) + k
        ld a,(ix+CR_J)
        call cr_hl
        ld a,(ix+CR_I)
        xor (hl)
        ld (hl),a                       ; l ^= i
        ld a,CR_K
        call cr_hl
        call cr_rol3                    ; k = rol(k,3)
        ld a,CR_K
        call cr_hl
        ld a,(ix+CR_J)
        call cr_de
        call cr_xor                     ; k ^= l
        ld a,(ix+CR_J)
        add a,4
        cp CR_L+12
        jr c,.j
        ld a,CR_L
.j      ld (ix+CR_J),a
        inc (ix+CR_I)
        ld a,(ix+CR_I)
        cp 27
        jr c,.round
        push ix
        pop hl
        ld a,CR_H
        call cr_de
        call cr_xor                     ; H = E(H) xor H
        ld a,CR_X
        call cr_hl
        ld a,CR_H+4
        call cr_de
        call cr_xor
        dec (ix+CR_BN)
        jp nz,.block
        dec (ix+CR_CNT)
        jp nz,.iter
        ret
cr_magic:
        db "LinC"
cr_prefix:
        db "$S$",0

; hex_byte - HL = two hex digits -> A, HL behind them. Keeps B, DE.
hex_byte:
        call .nib
        rlca
        rlca
        rlca
        rlca
        ld c,a
        call .nib
        or c
        ret
.nib    ld a,(hl)
        inc hl
        sub '0'
        cp 10
        ret c
        sub 7
        and 15
        ret

; cr_hexout - B bytes at HL -> upper case hex text at DE
cr_hexout:
.loop   ld a,(hl)
        rrca
        rrca
        rrca
        rrca
        call .nib
        ld a,(hl)
        call .nib
        inc hl
        djnz .loop
        ret
.nib    and 15
        add a,'0'
        cp '9'+1
        jr c,.store
        add a,7
.store  ld (de),a
        inc de
        ret

;-----------------------------------------------------------------------------
; pw_check - HL = password, DE = /etc/shadow field, IX = work area
; out: Z if the password is right. An empty field means "no password";
; anything not starting with '$' ("!", "*") never matches.
;-----------------------------------------------------------------------------
pw_check:
        ld a,(de)
        or a
        ret z
        cp '$'
        ret nz
        push hl
        ex de,hl
        inc hl
        inc hl
        inc hl                          ; behind "$S$"
        ld a,CR_L                       ; the salt waits in the (still
        call cr_de                      ; unused) key schedule words
        ld b,4
.salt   call hex_byte
        ld (de),a
        inc de
        djnz .salt
        inc hl                          ; '$'
        ex (sp),hl                      ; HL = password, stack: hash text
        ld a,CR_L
        call cr_de
        call pw_hash
        pop hl
        push ix
        pop de
        ld b,8
.cmp    call hex_byte
        ex de,hl
        cp (hl)
        ex de,hl
        ret nz
        inc de
        djnz .cmp
        xor a
        ret

;-----------------------------------------------------------------------------
; pw_make - HL = password, DE = buffer (30 bytes), IX = work area
; Writes a complete shadow field with a fresh salt.
;-----------------------------------------------------------------------------
pw_make:
        push hl
        push de
        SYS NR_UPTIME                   ; the salt only has to differ from
        ld a,r                          ; user to user: jiffies and R
        xor l
        ld (ix+CR_L),a
        ld a,r
        rlca
        add a,h
        xor e
        ld (ix+CR_L+1),a
        ld a,r
        rrca
        xor d
        add a,l
        ld (ix+CR_L+2),a
        ld a,l
        rlca
        rlca
        rlca
        xor h
        ld (ix+CR_L+3),a
        pop de
        ld hl,cr_prefix
        call strcpy
        ld a,CR_L
        call cr_hl
        ld b,4
        call cr_hexout
        ld a,'$'
        ld (de),a
        inc de
        pop hl                          ; password
        push de
        ld a,CR_L
        call cr_de
        call pw_hash
        pop de
        push ix
        pop hl
        ld b,8
        call cr_hexout
        xor a
        ld (de),a
        ret
