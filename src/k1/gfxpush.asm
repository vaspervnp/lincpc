;=============================================================================
; LinCPC kernel - the part of k2/gfxmore.asm that lies behind the seed: kernel
; mode code in bank 1, with a RAM expansion only (k1/sxmove.asm). The caller's
; buffers are in its private memory (HIGH), which is always there.
;=============================================================================
; x_look - GFX_LOOK: to HL the addresses of what the kernel knows of the screen, the
; keyboard and the mouse; the first six are in LOW, where any program can read them, and
; the last two in this bank (GFX_READ). The words are part of the interface: docs/API.md.
x_look: ex de,hl
        ld hl,x_tab
        ld bc,x_tabe-x_tab
        ldir
        xor a
        ret
x_tab:  dw disp_cur,scr_off,terms,lg_bank,kev_head,mouse_evt,gx_mx,x_seen
x_tabe:

; x_push - GFX_PUSH: HL = the 10 bytes of the matrix as it is to seem (1: down), C = the
; key that goes down now (#FF: none), E = the modifiers it goes down with (low/kbd.asm)
x_push: push bc
        push de
        ld de,x_keys
        ld bc,10
        ldir
        pop de
        pop bc
        inc c
        jr z,.done
        dec c
        ld a,e
        di
        ld (kbd_mods),a
        ld a,c
        call kev_put
        ld hl,kbd_hit                   ; (GFX_PRESS)
        ld de,x_keys
        ld b,10
.hit    ld a,(de)
        or (hl)
        ld (hl),a
        inc hl
        inc de
        djnz .hit
        ei
.done   xor a
        ret

; x_kx - gx_keys, once GFX_PUSH was called: the real keys and those
x_kx:   ld hl,kbd_new
        ld de,kbuf
        ld ix,x_keys
        ld b,10
.key    ld a,(hl)
        cpl
        or (ix+0)
        ld (de),a
        inc ix
        inc hl
        inc de
        djnz .key
        ld hl,x_seen
        inc (hl)
        ret
x_seen: db 0                            ; counts the GFX_KEYS: a key was held long enough
x_keys: ds 10
