;=============================================================================
; LinCPC kernel - the code behind the seed (u1/shx.asm, u1/shloop.asm) to its
; places, at the end of the boot: called by kmain, with a RAM expansion only. This runs where
; kinit put the seed, in the first bank of the expansion; the pages it leaves,
; its own the last of them, go to the pool.
;=============================================================================
sx_move:
        ld hl,(seed_pg)
        ld a,l
        add a,SEED_PAGES+#80            ; (bit 7: seed_free, k1/boot.asm)
        ld l,a
        ld de,#100 + ((SX_BASE - WIN_BASE) >> 8)  ; (bank index 1: kernel bank 1)
        ld b,INITRD_PAGES-SEED_PAGES
.page   push bc
        push de
        push hl
        xor a
        ld de,dirbuf
        ld bc,256
        call far_rd
        pop hl
        push hl
        call pg_free
        pop hl
        ex (sp),hl
        push hl
        xor a
        ld de,dirbuf
        ld bc,256
        call far_wr
        pop de
        pop hl
        pop bc
        inc e
        inc l
        ld a,b
        cp INITRD_PAGES-SEED_PAGES-SX_PAGES+1
        jr nz,.same
        ld de,#200 + ((SY_BASE - WIN_BASE) >> 8)  ; (and those of the second for bank 2)
.same   djnz .page
        ret
