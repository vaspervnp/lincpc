;=============================================================================
; LinCPC kernel code in user bank 1, behind u1_tab: with a RAM expansion only
;
; The requests of sys_gfx for a program of root's that looks at the screen and
; puts in keys and the mouse as if a hand had (mcpd, plan item 218). It need not
; hold the screen: whatever is shown is looked at, and what is put in goes where the
; real keys and the real mouse go. gx_inval (k2/gfx.asm) comes here with B = the
; request, C, DE and HL as the caller has them. What did not fit is behind the
; seed, in kernel bank 1 (k1/gfxpush.asm).
;=============================================================================
gx_more:
        ld a,b
        sub GFX_LOOK
        cp 5
        jp nc,gx_bad
        ld b,a
        call is_root
        ld a,EPERM
        scf
        ret nz
        inc b
        djnz .read
        rst #10                         ; GFX_LOOK
        dw x_look
        db BANK_K1
        ret
.read   djnz .type                      ; GFX_READ
        ex de,hl
        ld a,c
        ld bc,80
        call far_rd
        xor a
        ret
.type   djnz .point                     ; GFX_TYPE: as key_event delivers a key (low/kbd.asm)
        ld hl,(in_wake)
        ld a,h
        or l
        call nz,wakeup
        ld a,(kbd_focus)
        inc a
        jp z,gx_bad
        dec a
        call term_ix
        ld a,c
        call term_input
        xor a
        ret
.point  djnz .push                      ; GFX_POINT: as mouse_poll leaves it
        di
        ld a,l
        ld (mouse_dx),a
        ld a,e
        ld (mouse_dy),a
        ld a,c
        ld (mouse_btn),a
        ld a,1
        ld (mouse_evt),a
        ei
        xor a
        ret
.push   push hl                         ; GFX_PUSH. From now on GFX_KEYS sees what is held here too
        ld hl,gx_kx
        ld (sys_gfx.keys+1),hl
        pop hl
        rst #10
        dw x_push
        db BANK_K1
        ret
gx_kx:  rst #10
        dw x_kx
        db BANK_K1
        jp gx_keys.out
