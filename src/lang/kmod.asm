;=============================================================================
; LinCPC - the language module (kernel code in a run of pool pages)
;
; `lang` (sdk/lang) loads it with the glyphs and keyboard layouts of the packs
; chosen, through system call 60 (u1/klang.asm), and the console calls it
; through lg_call (low/lang.asm), with its bank in the window. It is built
; twice by tools/mklgmod.py, at #4000 and #4100: the bytes that differ are
; the high bytes of its own addresses, which lang adds the page it got to.
; LOW's labels come from the system's symbol file (build/lang/lowsyms.asm).
;
; Everything runs in kernel mode. It keeps IX and IY; far_rd and far_wr map
; another bank and come back to this one.
;=============================================================================
        include "defs.asm"
        include "../../build/lang/lowsyms.asm"

        org LGORG
        jp lm_init                      ; +0  LM_INIT: terminals get second bytes
        jp lm_find                      ; +3  LM_FIND: DE = code point -> HL = glyph, CF = none
        jp lm_fetch                     ; +6  LM_FETCH: HL = glyph -> lg_glyph (keeps BC, DE)
        jp lm_key                       ; +9  LM_KEY: C = a key's character -> lg_keys
        jp lm_next                      ; +12 LM_NEXT: the next layout
        db "KS"                         ; +15 the stamp of the LOW it was built for: the
        dw KSTAMP_LOW                   ; kernel turns on no other (km_check)
; +19: where lang put the packs' data (window addresses), behind the code
lm_ncp:         dw 0            ; glyphs
lm_cps:         dw 0            ; their code points, sorted, 2 bytes each
lm_gly:         dw 0            ; their glyphs, 8 bytes each
lm_lays:        dw 0            ; the layouts, one after the other (as in a pack:
lm_nlay:        db 0            ;   tag, keys, dead keys) and how many
; the module's own
lm_lay:         db 0            ; the layout in use: 0 English, 1 up
lm_dead:        dw 0            ; a dead key typed: its entry
lm_lo:          dw 0
lm_hi:          dw 0
lm_t:           db 0
lm_wh:          dw 0
lm_len:         dw 0
lm_nlen:        dw 0
lm_new:         dw 0
lm_oldid:       dw 0
lm_o:           dw 0

;-----------------------------------------------------------------------------
; lm_init - every terminal with cells gets a far block with room for their
; second bytes: a new run, the old block copied, the rest zero, the old run
; freed. Then lg_ext, and vt_npg and K2's wm_npg and wm_fpg allocate and free
; the bigger blocks from then on (lg_patch). CF = no memory (the terminals
; done so far keep the bigger blocks, which does no harm).
;-----------------------------------------------------------------------------
lm_init:
        ld a,(lg_ext)
        or a
        ret nz
        push ix
.term   ld (lm_t),a
        call term_ix
        bit TF_USED,(ix+T_FLAGS)
        jr z,.next
        bit 7,(ix+T_DESK)               ; a remote line: a ring, no cells
        jr nz,.next
        call lm_grow
        jr c,.fail
.next   ld a,(lm_t)
        inc a
        cp NTERM
        jr c,.term
        ld a,1
        ld (lg_ext),a
        ld hl,(lg_patch)                ; new terminals: bigger blocks too
        ld (hl),16
        ld a,4
        ld (kbuf),a
        ld hl,(lg_patch+2)
        call lm_k2
        ld hl,(lg_patch+4)
        call lm_k2
        pop ix
        or a
        ret
.fail   pop ix
        scf
        ret

; lm_k2 - 4 into the byte at HL in K2 (bank 2 of bank_tab), from kbuf
lm_k2:  ld a,h
        sub WIN_BASE >> 8
        ld e,l
        ld l,a
        ld h,2
        ld a,e
        ld de,kbuf
        ld bc,1
        jp far_wr

lm_grow:
        ld e,(ix+T_W)
        ld d,0
        ld b,(ix+T_H)
        ld hl,0
.m      add hl,de
        djnz .m
        ld (lm_wh),hl                   ; W*H
        ld de,TB_CELLS
        add hl,de
        ld (lm_len),hl                  ; the block now
        ld de,(lm_wh)
        add hl,de
        ld (lm_nlen),hl                 ; and with the second bytes
        ld de,255
        add hl,de
        ld b,h
        call pg_alloc_run
        ret c
        ld (lm_new),hl
        ld a,(ix+T_BUF+1)
        sub WIN_BASE >> 8
        ld l,a
        ld h,(ix+T_BIDX)
        ld (lm_oldid),hl
        ld hl,0
.chunk  ld (lm_o),hl                    ; 128 bytes at a time, through kbuf
        ld de,(lm_len)
        or a
        sbc hl,de
        jr nc,.zero
        ld hl,(lm_oldid)
        ld de,(lm_o)
        ld a,l
        add a,d
        ld l,a
        ld a,e
        ld de,kbuf
        ld bc,128
        call far_rd
        ld hl,(lm_len)
        ld de,(lm_o)
        or a
        sbc hl,de                       ; what is left of the old block
        ld a,h
        or a
        jr nz,.write
        ld a,l
        cp 128
        jr nc,.write
        ld e,a
        ld d,0
        ld hl,kbuf
        add hl,de
        neg
        add a,128
        ld b,a
        jr .z
.zero   ld hl,kbuf
        ld b,128
.z      ld (hl),0
        inc hl
        djnz .z
.write  ld hl,(lm_new)
        ld de,(lm_o)
        ld a,l
        add a,d
        ld l,a
        ld a,e
        ld de,kbuf
        ld bc,128
        call far_wr
        ld hl,(lm_o)
        ld de,128
        add hl,de
        push hl
        ld de,(lm_nlen)
        or a
        sbc hl,de
        pop hl
        jr c,.chunk
        ld hl,(lm_len)                  ; the old run goes
        ld de,255
        add hl,de
        ld b,h
        ld hl,(lm_oldid)
.free   call pg_free
        inc l
        djnz .free
        ld a,(ix+T_CP+1)                ; the terminal: its new block
        sub (ix+T_BUF+1)
        ld b,a
        ld de,(lm_new)
        ld a,e
        add a,WIN_BASE >> 8
        ld (ix+T_BUF+1),a
        add a,b
        ld (ix+T_CP+1),a
        ld (ix+T_BIDX),d
        ld l,d
        ld h,0
        ld de,bank_tab
        add hl,de
        ld a,(hl)
        ld (ix+T_BANK),a
        or a
        ret

;-----------------------------------------------------------------------------
; lm_find - DE = code point -> HL = its glyph (a binary search), CF = none
;-----------------------------------------------------------------------------
lm_find:
        push bc
        ld hl,0
        ld (lm_lo),hl
        ld hl,(lm_ncp)
        ld (lm_hi),hl
.loop   ld hl,(lm_lo)
        ld bc,(lm_hi)
        or a
        sbc hl,bc
        jr nc,.none
        add hl,bc
        add hl,bc
        srl h
        rr l                            ; the middle
        push hl
        add hl,hl
        ld bc,(lm_cps)
        add hl,bc
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a
        or a
        sbc hl,de
        pop hl
        jr z,.found
        jr c,.up
        ld (lm_hi),hl
        jr .loop
.up     inc hl
        ld (lm_lo),hl
        jr .loop
.found  pop bc
        or a
        ret
.none   pop bc
        scf
        ret

; lm_fetch - HL = glyph -> its 8 bytes in lg_glyph. Keeps BC, DE.
lm_fetch:
        push bc
        push de
        add hl,hl
        add hl,hl
        add hl,hl
        ld de,(lm_gly)
        add hl,de
        ld de,lg_glyph
        ld bc,8
        ldir
        pop de
        pop bc
        ret

;-----------------------------------------------------------------------------
; lm_key - C = the character of a key (32-126) -> lg_keys: what it types, in
; UTF-8 (nothing for a dead key: it waits for the next).
;-----------------------------------------------------------------------------
lm_key:
        xor a
        ld (lg_keys),a
        ld a,(lm_lay)
        or a
        jr z,lm_asc
        ld hl,(lm_dead)
        ld a,h
        or l
        jr z,lm_layk
        ld de,0                         ; a dead key waits
        ld (lm_dead),de
        ld a,(hl)                       ; its key
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)                       ; DE = what it types alone
        inc hl
        cp c
        jr z,lm_put                     ; twice: itself
        ld b,(hl)                       ; its combinations
        inc hl
        inc b
        dec b
        jr z,.none
.comb   ld a,(hl)
        inc hl
        cp c
        jr z,lm_cp
        inc hl
        inc hl
        djnz .comb
.none   call lm_put                     ; none with this key: the dead key itself, then
        ld a,c                          ; this key (a space: nothing more)
        cp ' '
        ret z
lm_layk:
        call lm_layout                  ; the layout's keys
        inc hl
        inc hl
        ld b,(hl)
        inc hl
        inc b
        dec b
        jr z,.dead
.key    ld a,(hl)
        inc hl
        cp c
        jr z,lm_cp
        inc hl
        inc hl
        djnz .key
.dead   ld b,(hl)                       ; its dead keys
        inc hl
        inc b
        dec b
        jr z,lm_asc
.dk     ld a,(hl)
        cp c
        jr z,.wait
        inc hl
        inc hl
        inc hl
        ld a,(hl)
        inc hl
        push bc
        ld c,a
        ld b,0
        add hl,bc
        add hl,bc
        add hl,bc
        pop bc
        djnz .dk
        jr lm_asc
.wait   ld (lm_dead),hl
        ret
lm_asc: ld e,c                          ; the key as it is
        ld d,0
        jr lm_put
lm_cp:  ld e,(hl)                       ; HL = a code point
        inc hl
        ld d,(hl)
; lm_put - code point DE onto lg_keys, in UTF-8
lm_put: push bc
        ld a,d
        or a
        jr nz,.big
        ld a,e
        cp #80
        jr c,.one
.big    ld a,d
        cp #08
        jr nc,.three
        call .hi6
        or #C0
        call .byte
        jr .last
.three  ld a,d
        rrca
        rrca
        rrca
        rrca
        and #0F
        or #E0
        call .byte
        call .hi6
        and #3F
        or #80
        call .byte
.last   ld a,e
        and #3F
        or #80
.one    call .byte
        pop bc
        ret
.hi6    ld a,e                          ; DE >> 6, the low byte
        rlca
        rlca
        and 3
        ld b,a
        ld a,d
        add a,a
        add a,a
        or b
        ret
.byte   push hl
        ld hl,lg_keys
        inc (hl)
        ld c,(hl)
        ld b,0
        add hl,bc
        ld (hl),a
        pop hl
        ret

; lm_layout - HL = the layout in use (lm_lay, 1 up). Keeps BC, DE.
lm_layout:
        push bc
        push de
        ld hl,(lm_lays)
        ld a,(lm_lay)
        ld b,a
        dec b
        jr z,.got
.skip   inc hl
        inc hl
        ld a,(hl)
        inc hl
        ld e,a
        ld d,0
        add hl,de
        add hl,de
        add hl,de
        ld a,(hl)
        inc hl
        or a
        jr z,.nd
        ld c,a
.dd     inc hl
        inc hl
        inc hl
        ld a,(hl)
        inc hl
        ld e,a
        ld d,0
        add hl,de
        add hl,de
        add hl,de
        dec c
        jr nz,.dd
.nd     djnz .skip
.got    pop de
        pop bc
        ret

;-----------------------------------------------------------------------------
; lm_next - CTRL+SPACE: the next layout, English after the last; its tag on
; the status bar
;-----------------------------------------------------------------------------
lm_next:
        ld hl,0
        ld (lm_dead),hl
        ld a,(lm_nlay)
        ld b,a
        ld a,(lm_lay)
        inc a
        cp b
        jr c,.set
        jr z,.set
        xor a
.set    ld (lm_lay),a
        or a
        ld hl,"  "
        jr z,.tag
        call lm_layout
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a
.tag    ld (lg_tag),hl
        ld a,1
        ld (status_dirty),a
        ret
lm_end:
