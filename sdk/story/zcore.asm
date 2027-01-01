;=============================================================================
; zcore.asm - the Z-machine's commonest instructions (sdk/story/zmachine.h, plan item 250)
;
; In assembly because all of a story goes through it, thousands of instructions a turn: what each gains is in tests/story.py
; (a story that only computes: 8,000 instructions in 3.2 s, 46 in the C++ of zsteps.h, which the PC's build for the tests has).
;
; It begins with the machine's registers, which C has as struct Zs. z_go goes on with the program at s_pc until an instruction
; comes that C does (s_req 0: read whole, s_op and s_a and s_n; 4: only its first byte, s_op) or a block of the story's memory
; is not there (s_req 1: s_blk). Then it stands still on a stack of its own, and z_on goes on when fault() has brought it.
;
; HL' is the next byte of the program, in its block (a block begins at a page: L' = 0 is the next one: cross).
; A story's address is looked up in the map: its high byte gives the page where that block is (rdb, rdw, wrb, wrw).
;=============================================================================
        org BLORG
s_pc:   dw 0                            ; +0
s_pcb:  dw 0                            ; +2
s_sp:   dw 0                            ; +4   the next free word of the Z-stack
s_fp:   dw 0                            ; +6   the routine's first variable
s_n:    dw 0                            ; +8
s_op:   dw 0                            ; +10
s_a:    ds 16                           ; +12
s_map:  dw 0                            ; +28  the page before it: which blocks were written to
s_glob: dw 0                            ; +30
s_obj:  dw 0                            ; +32  object 0's place, if there were one
s_ver:  db 0                            ; +34
s_shift: db 0                           ; +35  of a routine's packed address; 0: C makes the calls
s_lim:  db 0                            ; +36  the page where the Z-stack is full
s_req:  db 0                            ; +37
s_blk:  dw 0                            ; +38
s_stk:  dw 0                            ; +40
s_nblk: dw 0                            ; +42
s_ndyn: db 0                            ; +44  the last block that may be written to
        db 0
s_csp:  dw 0                            ; +46
s_zsp:  dw 0                            ; +48
        jp z_go                         ; +50
        jp z_on                         ; +53
        jp z_sum                        ; +56

        macro FETCH                     ; A = the program's next byte
        exx
        ld a,(hl)
        inc l
        call z,cross
        exx
        mend

z_go:   ld (s_csp),sp
        ld sp,z_top
        xor a
        ld (s_op+1),a
        ld hl,(s_pc)
        exx
;-----------------------------------------------------------------------------
; an instruction: its first byte, its numbers into s_a, and to what does it
;-----------------------------------------------------------------------------
next:   FETCH
        ld c,a
        or a
        jp m,f_more
        FETCH                           ; two numbers, each a byte or a variable
        ld l,a
        ld h,0
        bit 6,c
        call nz,getvar
        ld (s_a),hl
        FETCH
        ld l,a
        ld h,0
        bit 5,c
        call nz,getvar
        ld (s_a+2),hl
        ld a,2
        ld (s_n),a
        ld a,c
two:    and 31
        ld (s_op),a
        ld hl,tab2
go:     add a,a                         ; to routine A of the table, with DE = the first number, HL = the second
        add a,l
        ld l,a
        jr nc,.nc
        inc h
.nc     ld e,(hl)
        inc hl
        ld d,(hl)
        push de
        ld de,(s_a)
        ld hl,(s_a+2)
        ret

f_more: cp 192
        jr nc,f_list
        cp 176
        jr nc,f_none
        and #30                         ; one number
        add a,a
        add a,a
        call oper
        ld (s_a),hl
        ld a,1
        ld (s_n),a
        ld a,c
        and #8F
        ld (s_op),a
        and 15
        ld hl,tab1
        jr go

f_none: ld (s_op),a
        cp 176
        jr z,rtrue
        cp 177
        jr z,rfalse
        cp 184
        jr z,retpop
        cp 190
        jr z,raw
        xor a
        ld (s_n),a
        jp toc
rtrue:  ld hl,1
        jp rt
rfalse: ld hl,0
        jp rt
retpop: call pop_hl
        jp rt
raw:    ld a,4                          ; only its first byte was read: C does the rest
        jp leave

f_list: ld (s_op),a
        cp 236
        jr z,raw
        cp 250
        jr z,raw
        FETCH
        ld b,a
n_ = 0
        repeat 4
        ld a,b
        and #C0
        cp #C0
        ld e,n_
        jr z,f_end
        rlc b
        rlc b
        call oper
        ld (s_a+n_*2),hl
n_ = n_+1
        rend
        ld e,4
f_end:  ld a,e
        ld (s_n),a
        ld a,c
        cp 224
        jp c,two
        and 31
        ld hl,tabv
        jp go

oper:   or a                            ; A: 0 a word, #40 a byte, #80 a variable -> HL
        jr z,.word
        jp m,.var
        FETCH
        ld l,a
        ld h,0
        ret
.var    FETCH
        jp getvar
.word   FETCH
        ld h,a
        FETCH
        ld l,a
        ret

toc:    xor a                           ; C does it
leave:  ld (s_req),a
        exx
        ld (s_pc),hl
        ld sp,(s_csp)
        ret

svc:    ld (s_req),a                    ; C does something and comes back (all registers but AF stay)
        push bc
        push de
        push hl
        exx
        push bc
        push de
        push hl
        ld (s_zsp),sp
        ld sp,(s_csp)
        ret
z_on:   ld (s_csp),sp
        ld sp,(s_zsp)
        pop hl
        pop de
        pop bc
        exx
        pop hl
        pop de
        pop bc
        ret

;-----------------------------------------------------------------------------
; memory
;-----------------------------------------------------------------------------
cross:  push af                         ; the program goes on in the next block (the other registers' side)
        ld hl,(s_pcb)
        inc hl
        ld (s_pcb),hl
        call page_of
        ld h,a
        ld l,0
        pop af
        ret

page_of: ld de,(s_nblk)                 ; HL = a block -> A = the page where it is (HL, DE go)
        or a
        sbc hl,de
        jr nc,nowhere
        add hl,de
        ld de,(s_map)
.look   push hl
        add hl,de
        ld a,(hl)
        pop hl
        or a
        ret m
        ld (s_blk),hl
        ld a,1
        call svc
        jr .look

nowhere: ld a,5                         ; (past the story's end, or before its beginning)
        jp leave3

lack:   push hl                         ; the block of address HL is not there
        ld l,h
        ld h,0
        ld (s_blk),hl
        ld a,1
        call svc
        pop hl
        ret

rdb_m:  call lack
rdb:    ld de,(s_map)                   ; HL = an address -> A = its byte
        ld e,h
        ld a,(de)
        or a
        jp p,rdb_m
        ld h,a
        ld a,(hl)
        ret

rdw_m:  call lack
rdw:    ld de,(s_map)                   ; HL = an address -> HL = its word. Keeps BC
        ld e,h
        ld a,(de)
        or a
        jp p,rdw_m
        ld h,a
        ld d,(hl)
        inc l
        jr z,.two
        ld e,(hl)
        ex de,hl
        ret
.two    ld h,e                          ; (in two blocks)
        inc h
        push de
        call rdb
        pop de
        ld h,d
        ld l,a
        ret

wrb_m:  call lack
wrb:    ld a,(s_ndyn)                   ; HL = an address, C = its byte
        cp h
        jr c,wr_bad
        ld de,(s_map)
        ld e,h
        ld a,(de)
        or a
        jp p,wrb_m
        ld h,a
        ld (hl),c
        dec d
        ld a,1
        ld (de),a
        ret
wr_bad: ld a,3                          ; it writes where it may not
        jp leave3

wrw_m:  call lack
wrw:    ld a,(s_ndyn)                   ; HL = an address, BC = its word
        cp h
        jr c,wr_bad
        ld de,(s_map)
        ld e,h
        ld a,(de)
        or a
        jp p,wrw_m
        ld h,a
        ld (hl),b
        dec d
        ld a,1
        ld (de),a
        inc l
        jr z,.two
        ld (hl),c
        ret
.two    ld h,e
        inc h
        jr wrb

full:   ld a,2                          ; the Z-stack is full, or has nothing
leave3: ld (s_req),a
        ld sp,(s_csp)
        ret

;-----------------------------------------------------------------------------
; variables. All keep BC but setvar
;-----------------------------------------------------------------------------
pop_hl: ld hl,(s_sp)
        ld de,(s_fp)
        or a
        sbc hl,de
        jr z,full
        add hl,de
        dec hl
        ld d,(hl)
        dec hl
        ld e,(hl)
        ld (s_sp),hl
        ex de,hl
        ret

peekvar: or a                           ; variable A -> HL; of the stack its top, which stays
        jr nz,getvar
        call pop_hl
        ld de,(s_sp)
        inc de
        inc de
        ld (s_sp),de
        ret

getvar: or a                            ; variable A -> HL
        jr z,pop_hl
        cp 16
        jr nc,.glob
        add a,a
        ld hl,(s_fp)
        add a,l
        ld l,a
        jr nc,.nc
        inc h
.nc     dec hl
        ld d,(hl)
        dec hl
        ld e,(hl)
        ex de,hl
        ret
.glob   sub 16
        ld l,a
        ld h,0
        add hl,hl
        ld de,(s_glob)
        add hl,de
        jp rdw

pokevar: or a                           ; HL -> variable A; of the stack its top
        jr nz,setvar
        push hl
        call pop_hl
        pop hl
        jr push_hl

setvar: or a                            ; HL -> variable A
        jr z,push_hl
        cp 16
        jr nc,.glob
        ex de,hl
        add a,a
        ld hl,(s_fp)
        add a,l
        ld l,a
        jr nc,.nc
        inc h
.nc     dec hl
        ld (hl),d
        dec hl
        ld (hl),e
        ret
.glob   sub 16
        ld c,l
        ld b,h
        ld l,a
        ld h,0
        add hl,hl
        ld de,(s_glob)
        add hl,de
        jp wrw

push_hl: ex de,hl
        ld hl,(s_sp)
        ld a,(s_lim)
        cp h
        jp z,full
        ld (hl),e
        inc hl
        ld (hl),d
        inc hl
        ld (s_sp),hl
        ret

st0:    ld hl,0
store:  FETCH                           ; HL is the value
        call setvar
        jp next

;-----------------------------------------------------------------------------
; branches
;-----------------------------------------------------------------------------
br_f:   ld b,128                        ; it is not so
        jr branch
br_t:   ld b,0                          ; it is so
branch: FETCH
        ld c,a
        xor b
        jp m,.take
        bit 6,c
        jp nz,next
        FETCH
        jp next
.take   ld a,c
        and 63
        bit 6,c
        jr nz,.short
        bit 5,a                         ; (14 bits with a sign)
        jr z,.pos
        or #C0
.pos    ld d,a
        FETCH
        ld e,a
        or d                            ; 0, 1: the routine returns that
        jp z,rfalse
        ld a,d
        or a
        jr nz,.far
        ld a,e
        dec a
        jp z,rtrue
.far    dec de
        dec de
        jr jump
.short  or a
        jp z,rfalse
        cp 1
        jp z,rtrue
        sub 2
        ld e,a
        ld d,0
jump:   push de                         ; DE from here
        exx
        pop de
        ld a,l
        add a,e
        ld l,a
        ld a,d
        adc a,0
        jr z,.same                      ; (in this block)
        ld e,a
        rla
        sbc a,a
        ld d,a
        ld c,l
        ld hl,(s_pcb)
        add hl,de
        ld (s_pcb),hl
        call page_of
        ld h,a
        ld l,c
.same   exx
        jp next

;-----------------------------------------------------------------------------
; with two numbers: DE and HL
;-----------------------------------------------------------------------------
tab2:   dw toc, i_je, i_jl, i_jg, i_decc, i_incc, i_jin, i_test
        dw i_or, i_and, i_tattr, i_sattr, i_cattr, i_store, toc, i_loadw
        dw i_loadb, i_gprop, i_gpadr, toc, i_add, i_sub, i_mul, toc
        dw toc, i_call, i_calln, toc, toc, toc, toc, toc
tab1:   dw i_jz, i_sib, i_child, i_par, i_plen, i_inc, i_dec, toc
        dw i_call, toc, toc, i_ret, i_jump, toc, i_load, i_not
tabv:   dw i_call, i_stow, i_stob, toc, toc, toc, toc, toc
        dw i_push, i_pull, toc, toc, toc, toc, toc, toc
        dw toc, toc, toc, toc, toc, toc, toc, toc
        dw toc, i_calln, toc, toc, toc, toc, toc, i_argc

i_je:   ld a,(s_n)
        dec a
        jp z,br_f                       ; (one number: with nothing)
        ld b,a
        or a
        sbc hl,de
        jp z,br_t
        ld hl,s_a+4
.more   dec b
        jp z,br_f
        ld a,(hl)
        inc hl
        cp e
        ld a,(hl)
        inc hl
        jr nz,.more
        cp d
        jr nz,.more
        jp br_t

i_jg:   ex de,hl
i_jl:   ld a,d                          ; DE < HL
        xor h
        jp m,.signs
        ex de,hl
        or a
        sbc hl,de
        jp c,br_t
        jp br_f
.signs  bit 7,d
        jp nz,br_t
        jp br_f

i_decc: push hl
        ld a,e
        push af
        call peekvar
        dec hl
        pop af
        push hl
        call pokevar
        pop de
        pop hl
        jr i_jl
i_incc: push hl
        ld a,e
        push af
        call peekvar
        inc hl
        pop af
        push hl
        call pokevar
        pop de
        pop hl
        jr i_jg

i_test: ld a,h
        and d
        cp h
        jp nz,br_f
        ld a,l
        and e
        cp l
        jp nz,br_f
        jp br_t
i_or:   ld a,h
        or d
        ld h,a
        ld a,l
        or e
        ld l,a
        jp store
i_and:  ld a,h
        and d
        ld h,a
        ld a,l
        and e
        ld l,a
        jp store
i_store: ld a,e
        call pokevar
        jp next
i_loadw: add hl,hl
        add hl,de
        call rdw
        jp store
i_loadb: add hl,de
        call rdb
        ld l,a
        ld h,0
        jp store
i_add:  add hl,de
        jp store
i_sub:  ex de,hl
        or a
        sbc hl,de
        jp store
i_mul:  ld b,h                          ; BC * DE, 16 bits: as many steps as BC has
        ld c,l
        ld hl,0
.loop   srl b
        rr c
        jr nc,.no
        add hl,de
.no     ex de,hl
        add hl,hl
        ex de,hl
        ld a,b
        or c
        jr nz,.loop
        jp store

;-----------------------------------------------------------------------------
; with one: DE
;-----------------------------------------------------------------------------
i_jz:   ld a,d
        or e
        jp z,br_t
        jp br_f
i_inc:  ld a,e
        push af
        call peekvar
        inc hl
        pop af
        call pokevar
        jp next
i_dec:  ld a,e
        push af
        call peekvar
        dec hl
        pop af
        call pokevar
        jp next
i_load: ld a,e
        call peekvar
        jp store
i_ret:  ex de,hl
        jp rt
i_jump: dec de
        dec de
        jp jump
i_not:  ld a,(s_ver)                    ; (from version 5 on it is a call)
        cp 5
        jp nc,i_calln
        ld a,e
        cpl
        ld l,a
        ld a,d
        cpl
        ld h,a
        jp store

;-----------------------------------------------------------------------------
; with a list
;-----------------------------------------------------------------------------
i_stow: ld bc,(s_a+4)
        add hl,hl
        add hl,de
        call wrw
        jp next
i_stob: ld bc,(s_a+4)
        add hl,de
        call wrb
        jp next
i_push: ex de,hl
        call push_hl
        jp next
i_pull: push de
        call pop_hl
        pop de
        ld a,e
        call pokevar
        jp next
i_argc: ld hl,(s_fp)                    ; (in the frame's third word, bits 4 to 6)
        dec hl
        dec hl
        dec hl
        dec hl
        ld a,(hl)
        rrca
        rrca
        rrca
        rrca
        and 7
        cp e
        jp c,br_f
        jp br_t

;-----------------------------------------------------------------------------
; things: DE
;-----------------------------------------------------------------------------
entry:  ld l,e                          ; DE = a thing -> HL = its place in the tree. Keeps BC, DE
        ld h,d
        add hl,hl
        add hl,hl
        add hl,hl
        ld a,(s_ver)
        cp 4
        jr nc,.long
        add hl,de                       ; * 9
        jr .add
.long   push de                         ; * 14
        ex de,hl
        ld hl,0
        add hl,de
        add hl,de
        pop de
        or a
        sbc hl,de
        sbc hl,de
.add    push de
        ld de,(s_obj)
        add hl,de
        pop de
        ret

kin:    ld a,d                          ; B = 0 its parent, 1 the next, 2 the first in it -> HL
        or e
        jr z,.none
        call entry
        ld a,(s_ver)
        cp 4
        jr nc,.long
        ld a,4
        add a,b
        ld e,a
        ld d,0
        add hl,de
        call rdb
        ld l,a
        ld h,0
        ret
.long   ld a,b
        add a,a
        add a,6
        ld e,a
        ld d,0
        add hl,de
        jp rdw
.none   ld hl,0
        ret

i_par:  ld b,0
        call kin
        jp store
i_sib:  ld b,1
        jr kin_br
i_child: ld b,2
kin_br: call kin
        push hl
        FETCH
        call setvar
        pop hl
        ld a,h
        or l
        jp nz,br_t
        jp br_f
i_jin:  push hl
        ld b,0
        call kin
        pop de
        or a
        sbc hl,de
        jp z,br_t
        jp br_f

flag:   push hl                         ; DE = a thing, HL = a flag -> A = its byte, C = the bit, HL = its address
        call entry
        pop de
        ld a,e
        rrca
        rrca
        rrca
        and 31
        ld c,a
        ld b,0
        add hl,bc
        ld a,e
        and 7
        ld b,a
        ld c,128
        jr z,.got
.turn   srl c
        djnz .turn
.got    push hl
        call rdb
        pop hl
        ret
i_tattr: ld a,d
        or e
        jp z,br_f
        call flag
        and c
        jp nz,br_t
        jp br_f
i_sattr: ld a,d
        or e
        jp z,next
        call flag
        or c
        ld c,a
        call wrb
        jp next
i_cattr: ld a,d
        or e
        jp z,next
        call flag
        ld b,a
        ld a,c
        cpl
        and b
        ld c,a
        call wrb
        jp next

fprop:  ld a,d                          ; property L of thing DE -> HL = its bytes, B how many, CF: it has none
        or e
        scf
        ret z
        ld c,l
        push bc
        call entry
        ld a,(s_ver)
        cp 4
        ld de,7
        jr c,.v3
        ld e,12
.v3     add hl,de
        call rdw
        pop bc
        push hl                         ; (past the name)
        call rdb
        pop hl
        ld e,a
        ld d,0
        add hl,de
        add hl,de
        inc hl
.next   push hl
        call rdb
        pop hl
        or a
        scf
        ret z
        ld b,a
        inc hl
        ld a,(s_ver)
        cp 4
        jr nc,.long
        ld a,b
        and 31
        ld d,a
        ld a,b
        rlca
        rlca
        rlca
        and 7
        inc a
        jr .is
.long   ld a,b
        and 63
        ld d,a
        bit 7,b
        jr nz,.many
        ld a,b
        rlca
        rlca
        and 1
        inc a
        jr .is
.many   push de
        push hl
        call rdb
        pop hl
        pop de
        inc hl
        and 63
        jr nz,.is
        ld a,64
.is     ld b,a                          ; B bytes at HL, of property D
        ld a,d
        cp c
        ret z                           ; (and no carry)
        ret c                           ; (they go down: it is not there)
        ld e,b
        ld d,0
        add hl,de
        jr .next

i_gprop: push hl
        call fprop
        pop de
        jr c,.none
        ld a,b
        dec a
        jr z,.byte
        call rdw
        jp store
.byte   call rdb
        ld l,a
        ld h,0
        jp store
.none   ld a,(s_ver)                    ; what all have that do not say: a table before the things
        cp 4
        ld bc,-53
        jr c,.v3
        ld bc,-112
.v3     ld hl,(s_obj)
        add hl,bc
        add hl,de
        add hl,de
        dec hl
        dec hl
        call rdw
        jp store
i_gpadr: call fprop
        jp nc,store
        jp st0
i_plen: ld a,d
        or e
        jp z,st0
        dec de
        ex de,hl
        call rdb
        ld b,a
        ld a,(s_ver)
        cp 4
        ld a,b
        jr nc,.long
        rlca
        rlca
        rlca
        and 7
        inc a
        jr .is
.long   bit 7,b
        jr nz,.many
        rlca
        rlca
        and 1
        inc a
        jr .is
.many   and 63
        jr nz,.is
        ld a,64
.is     ld l,a
        ld h,0
        jp store

;-----------------------------------------------------------------------------
; calls and returns (the frame: zmachine.h)
;-----------------------------------------------------------------------------
i_calln: ld bc,#0100                    ; B: no value is wanted
        ld a,(s_shift)
        or a
        jp z,toc
        ld hl,(s_a)
        ld a,h
        or l
        jp z,next
        jr call_
i_call: ld a,(s_shift)
        or a
        jp z,toc
        ld hl,(s_a)
        ld a,h
        or l
        jp z,store
        FETCH
        ld c,a
        ld b,0
call_:  ld hl,(s_sp)
        ld a,(s_lim)
        cp h
        jp z,full
        ld de,(s_pcb)
        ld (hl),e
        inc hl
        ld (hl),d
        inc hl
        exx
        ld a,l
        exx
        ld (hl),a
        inc hl
        ld (hl),c
        inc hl
        push hl                         ; (the third word: when it is known)
        inc hl
        inc hl
        push hl
        ld hl,(s_fp)
        ld de,(s_stk)
        or a
        sbc hl,de
        ex de,hl
        pop hl
        ld (hl),e
        inc hl
        ld (hl),d
        inc hl
        ld (s_fp),hl
        ld hl,(s_a)
        ld a,(s_shift)
        ld d,a
        xor a
.shift  add hl,hl
        rla
        dec d
        jr nz,.shift
        ld c,l
        ld l,h
        ld h,a                          ; HL = the block, C = where in it
        ld (s_pcb),hl
        call page_of
        ld h,a
        ld l,c
        push hl
        exx
        pop hl
        exx
        FETCH
        cp 16
        jp nc,nowhere
        ld c,a
        pop hl
        ld a,(s_n)
        dec a
        ld e,a                          ; E = how many numbers it is given
        add a,a
        add a,a
        add a,a
        add a,a
        or c
        ld (hl),a
        inc hl
        ld (hl),b
        ld hl,(s_fp)
        ld a,c
        or a
        jr z,.ready
        ld b,c
        ld a,(s_ver)
        cp 5
        jr nc,.zero
.words  FETCH                           ; (version 3, 4: each variable's first value)
        ld d,a
        FETCH
        ld (hl),a
        inc hl
        ld (hl),d
        inc hl
        djnz .words
        jr .given
.zero   xor a
.zeros  ld (hl),a
        inc hl
        ld (hl),a
        inc hl
        djnz .zeros
.given  push hl
        ld a,e
        cp c
        jr c,.few
        ld a,c
.few    add a,a
        jr z,.nogiven
        ld c,a
        ld b,0
        ld de,(s_fp)
        ld hl,s_a+2
        ldir
.nogiven pop hl
.ready  ld (s_sp),hl
        jp next

rt:     push hl                         ; the routine returns HL
        ld hl,(s_fp)
        ld de,-3
        add hl,de
        ld a,(hl)                       ; how it was called
        ld b,a
        ld de,-5
        add hl,de
        and 2
        jr nz,.c                        ; (from C: it ends there)
        ld de,(s_stk)
        ld a,l
        cp e
        jr nz,.go
        ld a,h
        cp d
        jr z,.c                         ; (the main routine)
.go     ld (s_sp),hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld (s_pcb),de
        ld a,(hl)
        inc hl
        ld c,(hl)
        inc hl
        inc hl
        inc hl
        push af
        ld e,(hl)
        inc hl
        ld d,(hl)
        ld hl,(s_stk)
        add hl,de
        ld (s_fp),hl
        ld hl,(s_pcb)
        call page_of
        ld h,a
        pop af
        ld l,a
        push hl
        exx
        pop hl
        exx
        pop hl
        bit 0,b
        jp nz,next
        ld a,c
        call setvar
        jp next
.c      pop hl
        ld (s_a),hl
        ld a,139
        ld (s_op),a
        ld a,1
        ld (s_n),a
        jp toc

z_sum:  ld hl,4                         ; z_sum(p): the sum of the 256 bytes there (verify: a story has 128K and more)
        add hl,sp
        ld e,(hl)
        inc hl
        ld d,(hl)
        ld hl,0
        ld bc,0
.more   ld a,(de)
        inc de
        add a,l
        ld l,a
        jr nc,.nc
        inc h
.nc     djnz .more
        ret

        ds 120
z_top:
