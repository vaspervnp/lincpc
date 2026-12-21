;=============================================================================
; LinCPC user bank 1 - the shell's TAB: names completed (plan item 151)
;
; With a RAM expansion only: this is the end of the bank, on pages of its own,
; and a plain 6128 gives them to the pool (U1_KEEP, k1/boot.asm), where every
; page counts. The shell asks nbanks before it comes here (sh_editline).
;=============================================================================
; sh_tab - TAB: the name under the cursor completed (plan item 151), as bash
; does. The word is what lies between the last space and the cursor; the names
; that start with its last component are looked for in its directory, or in
; /bin, /sbin and /usr/bin when it is the line's first word and has no slash.
; What they all share beyond what was typed comes as if typed (SH_TF, sh_edkey), and
; behind a single name a slash (a directory) or a space. When there is
; nothing to add, the next TAB lists the names and shows the line again.
sh_tab: bit 7,(iy+SH_TF)
        ret nz
        call sh_tail
        push hl                         ; the cursor's address
        ld b,(iy+SH_POS)
        inc b
.back   dec b                           ; B = 0: the word starts the line
        jr z,.ws
        dec hl
        ld a,(hl)
        cp ' '
        jr nz,.back
        inc hl
.ws     ld (iy+SH_GS),l
        ld (iy+SH_GS+1),h
        pop de
.comp   ld (iy+SH_GP),l
        ld (iy+SH_GP+1),h
        ld c,0                          ; C = the bytes typed of the name
.fw     ld a,l
        cp e
        jr z,.typed
        ld a,(hl)
        inc hl
        inc c
        cp '/'
        jr nz,.fw
        ld b,a                          ; (a path: not a command)
        jr .comp
.typed  ld (iy+SH_TP),c
        ld (iy+SH_TC),b
        ld (iy+SH_TN),0
        ld a,b
        or c
        ret z                           ; (an empty line: every command there is)
        bit 6,(iy+SH_TF)
        call nz,newline
        ld a,b
        or a
        jr nz,.path
        ld hl,sh_t_dirs
.cdir   push hl
        call sh_tscan
        pop hl
.skip   ld a,(hl)
        inc hl
        or a
        jr nz,.skip
        or (hl)
        jr nz,.cdir
        jr .found
.path   call sh_gpath
        ret c
        call sh_tscan
.found  bit 6,(iy+SH_TF)
        jr nz,.listed
        ld a,(iy+SH_TN)
        or a
        ret z
        call iv_sh_cmd
        ld c,(iy+SH_TL)
        ld b,0
        add hl,bc                       ; behind what the names share
        dec a
        jr z,.one
.trim   ld a,(hl)                       ; (whole characters of it)
        and #C0
        cp #80
        jr nz,.cut
        dec hl
        dec c
        jr .trim
.cut    ld (hl),0
        ld a,c
        cp (iy+SH_TP)
        jr nz,.queue
        set 6,(iy+SH_TF)                ; nothing to add: the next TAB lists them
        ret
.one    push hl                         ; one name: is it a directory? (the path as typed)
        ld a,(iy+SH_TC)
        or a
        jr z,.file
        call iv_sh_cmd
        ld de,32
        add hl,de
        push hl
        ex de,hl
        ld l,(iy+SH_GS)
        ld h,(iy+SH_GS+1)
.pc     ld a,l
        cp (iy+SH_GP)
        jr z,.pn
        ldi
        jr .pc
.pn     call iv_sh_cmd
        call strcpy
        call iv_sh_gdir                 ; (its record there: the directory is done with)
        pop de
        ex de,hl
        push de
        SYS NR_STAT
        pop hl
        jr c,.file
        inc hl
        ld a,(hl)                       ; the high byte of the mode
        and S_IFMT >> 8
        cp S_IFDIR >> 8
        jr nz,.file
        ld a,'/'
        jr .suffix
.file   ld a,' '
.suffix pop hl
        ld (hl),a
        inc hl
        ld (hl),0
.queue  ld a,(iy+SH_TP)                 ; from behind what was typed
        inc a
        ld (iy+SH_TF),a
        ret
.listed call newline
        call sh_prompt
        call iv_sh_line
        ld c,(iy+SH_LEN)
        ld b,0
        call sh_write
        call sh_tail
        call sh_nch
        jp sh_bs_n
sh_t_dirs:
        db "/bin",0,"/sbin",0,"/usr/bin",0,0

; sh_tscan - HL = a directory: its names that start with the SH_TP bytes at
; SH_GP are written (listing: bit 6 of SH_TF), or counted in SH_TN with the
; first of them in SH_CMD and SH_TL the bytes they all share. Names with a
; dot first only when a dot was typed.
sh_tscan:
        ld b,O_RDONLY
        SYS NR_OPEN
        ret c
        ld (iy+SH_GFD),a
.next   call iv_sh_gent
        ld a,(iy+SH_GFD)
        SYS NR_READDIR
        jr c,.done
        or a
        jr z,.done
        call iv_sh_gent
        ld e,(iy+SH_GP)
        ld d,(iy+SH_GP+1)
        ld a,(iy+SH_TP)
        or a
        jr nz,.cmp0
        ld a,(hl)
        cp '.'
        jr z,.next
        jr .fits
.cmp0   ld b,a
.cmp    ld a,(de)
        cp (hl)
        jr nz,.next
        inc hl
        inc de
        djnz .cmp
.fits   call iv_sh_gent
        bit 6,(iy+SH_TF)
        jr z,.keep
        call puts
        ld a,' '
        call putc
        call putc
        jr .next
.keep   ex de,hl                        ; DE = the name
        call iv_sh_cmd
        ld a,(iy+SH_TN)
        inc (iy+SH_TN)
        or a
        jr nz,.share
        ex de,hl                        ; the first: all of it
        call strcpy
        call iv_sh_cmd
        call strlen
        jr .len
.share  ld b,(iy+SH_TL)
        ld c,0
        inc b
.sl     dec b
        jr z,.len
        ld a,(de)
        cp (hl)
        jr nz,.len
        inc hl
        inc de
        inc c
        jr .sl
.len    ld (iy+SH_TL),c
        jr .next
.done   ld a,(iy+SH_GFD)
        SYS NR_CLOSE
        ret
