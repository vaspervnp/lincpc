;=============================================================================
; LinCPC - ROM installer for the SYMBiFACE II (and its RVM add-on)
;
; The board's 32 ROM slots are battery backed RAM. Selecting a slot
; (OUT &DFxx,n) and reading port &FD17 shows that slot at &4000-&7FFF for
; reading and writing; writing &FD17 ends it. ROMINST.BAS loads each ROM
; file to &4000 (ordinary RAM) and calls this routine, which copies it into
; the slot page by page through a buffer.
;
;   CALL &8800,slot
;=============================================================================
KL_CURR_SELECTION equ #B912

        org #8800
start:  cp 1
        ret nz
        ld a,(ix+0)
        and 31
        ld (slot+1),a
        call KL_CURR_SELECTION
        ld (old+1),a
        di
        ld hl,#4000
        ld b,#40
page:   push bc
        push hl
        ld de,buffer
        ld bc,256
        ldir                            ; RAM page -> buffer
slot:   ld a,0
        ld bc,#DF00
        out (c),a                       ; the slot ...
        ld bc,#FD17
        in a,(c)                        ; ... writable at &4000
        pop de
        push de
        ld hl,buffer
        ld bc,256
        ldir
        ld bc,#FD17
        out (c),a                       ; ordinary RAM again
        pop hl
        inc h
        pop bc
        djnz page
old:    ld a,0
        ld bc,#DF00
        out (c),a
        ei
        ret
buffer: ds 256
finish:
        save "build/LCROMS.BIN",start,finish-start
