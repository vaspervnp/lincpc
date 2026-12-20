;=============================================================================
; LinCPC SDK - start of a program that is loaded from a file (format LX)
;
;       include "crt0.asm"      first
;       ... the program: _main and what it needs ...
;       include "libc.asm"      last: only the functions used are assembled
;
; Build with tools/mklx.py, which assembles the source at two addresses to
; find the words that need relocation. Because of that, never take half an
; address (no "ld a,label >> 8"): only whole 16 bit addresses are relocated.
;
; The C conventions, for assembler and for the compiler alike:
;   int and pointers are 16 bits, char 8 bits (passed as 16)
;   arguments are pushed last one first, the caller removes them
;   the result comes back in HL
;   a function keeps IX and IY (IY is the process's private memory and
;   belongs to the system); AF, BC, DE and HL are free
;   the C name "main" is the label "_main"
;
; The kernel starts the program with HL = its argument string and IY = its
; private memory (stack on top, heap for malloc from the bottom).
;=============================================================================
        include "lincpc.inc"

        org LX_ORG
ifdef LX_PARTS
; A program in several parts (tools/mklx.py): its data is in private memory,
; where every part finds it. Part 0 carries what the data starts as behind
; its code; the rest starts as zeroes, and behind that is the heap.
; rerun() (libc.asm) comes here again, through the far call record of part 0, to start the
; program anew without loading it: IX is 130 then and the word #A55A is on the stack under
; the far call's return address, which both go; below where the stack began are the new
; arguments, 128 bytes, and the return to the kernel again.
ifdef LX_RERUN
_start: push ix                         ; (IX is anything when the kernel starts a program: so a
        pop bc                          ; mark on the stack as well, which rerun puts there)
        ld a,c
        cp 130
        jr nz,.new
        ld a,b
        or a
        jr nz,.new
        pop bc                          ; the far call's return
        pop de
        ld a,e
        cp #5A
        jr nz,.not
        ld a,d
        cp #A5
        jr z,.first
.not    push de
        push bc
.new    ld ix,0
else
_start:
endif
.first  push hl
        ld hl,__dimg
        ld de,__data
        ld bc,__dzero-__data
        ldir
        ld h,d
        ld l,e
        inc de
        ld (hl),0
        ld bc,__dend-__dzero-1
        ldir
        ld hl,__dend
        ld (__brk),hl
ifdef LX_RERUN
        ld hl,2                         ; where the stack began: for rerun()
        add hl,sp
        push ix
        pop bc
        add hl,bc
        ld (__sp0),hl
        ld ix,0
endif
        pop de                          ; DE = the arguments, one string
else
_start: ld (__brk),iy
        ex de,hl                        ; DE = the arguments, one string
endif
        ld hl,__argv
        ld bc,__arg0
        ld (hl),c
        inc hl
        ld (hl),b
        inc hl
        ld b,1                          ; argc
.skip   ld a,(de)
        or a
        jr z,.done
        cp ' '
        jr nz,.word
        inc de
        jr .skip
.word   ld a,b
        cp 12
        jr nc,.done
        ld c,' '                        ; what ends this word
        ld a,(de)
        cp '"'
        jr z,.quote
        cp 39
        jr nz,.store
.quote  ld c,a
        inc de
.store  ld (hl),e
        inc hl
        ld (hl),d
        inc hl
        inc b
.scan   ld a,(de)
        or a
        jr z,.done
        cp c
        jr z,.cut
        inc de
        jr .scan
.cut    xor a
        ld (de),a
        inc de
        jr .skip
.done   xor a
        ld (hl),a
        inc hl
        ld (hl),a
        ld hl,__argv
        push hl
        ld l,b
        ld h,a
        push hl
__callmain:
        call _main                      ; main(argc, argv)
        pop bc
        pop bc
        ld a,l
        ret                             ; to the kernel: exit(A)
ifndef LX_PARTS
__arg0: db "prog",0
_errno: dw 0
__brk:  dw 0
__argv: ds 26
endif
