;=============================================================================
; LinCPC - RAM bank and page pool management (LOW)
;
; Every RAM bank that can appear in the window carries its own page table in
; its last page (#7F00): 64 words, one per 256 byte page.
;       #0000 = free      #FFFF = used, end of chain      else = next page id
; A page id is  H = index into bank_tab,  L = page number (0-62).
; Code banks are members of the pool too: the pages behind their code are
; handed out like any other. Extra banks found at boot simply add pages.
;
; All routines run in LOW and restore the caller's window bank, so banked
; kernel code can call them freely.
;=============================================================================

; pg_enter - map the bank of page id HL. Pushes nothing; the previous bank
; is kept in pg_old (no nesting: none of these routines call each other
; while a bank is mapped except through pg_enter/pg_leave pairs).
pg_enter:
        ld a,(cur_bank)
        ld (pg_old),a
        push hl
        ld l,h
        ld h,0
        ld a,l
        ld de,bank_tab
        add hl,de
        ld a,(hl)
        pop hl
        jp bank_set
pg_leave:
        push af
        ld a,(pg_old)
        call bank_set
        pop af
        ret

; pg_alloc - allocate one page.  out: HL = page id, CF=1 if memory is full.
; Preserves BC, DE.
pg_alloc:
        push bc
        push de
        ld a,(cur_bank)
        push af
        ld a,(nbanks)
        ld b,a
        ld c,0                          ; bank index
.bank   ld h,0
        ld l,c
        ld de,bank_free
        add hl,de
        ld a,(hl)
        or a
        jr z,.nextb
        dec (hl)
        ld h,0
        ld l,c
        ld de,bank_tab
        add hl,de
        ld a,(hl)
        call bank_set
        ld hl,BANK_HDR
        ld e,0
.scan   ld a,(hl)
        inc hl
        or (hl)
        jr z,.found
        inc hl
        inc e
        ld a,e
        cp 63
        jr c,.scan
.nextb  inc c
        djnz .bank
        pop af
        call bank_set
        pop de
        pop bc
        scf
        ret
.found  ld (hl),#FF
        dec hl
        ld (hl),#FF
        ld hl,(pages_free)
        dec hl
        ld (pages_free),hl
        ld h,c
        ld l,e
        pop af
        call bank_set
        pop de
        pop bc
        or a
        ret

; pg_alloc_run - allocate B contiguous pages inside one bank (terminal
; buffers, the inode table).  out: HL = first page id, CF=1 if impossible.
pg_alloc_run:
        ld a,(cur_bank)
        push af
        ld a,b
        ld (pg_want),a
        ld a,(nbanks)
        ld b,a
        ld c,0
.bank   push bc
        ld h,0
        ld l,c
        ld de,bank_free
        add hl,de
        ld a,(pg_want)
        ld e,a
        ld a,(hl)
        cp e
        jr c,.nextb
        ld h,0
        ld l,c
        ld de,bank_tab
        add hl,de
        ld a,(hl)
        call bank_set
        ld hl,BANK_HDR
        ld e,0                          ; page
        ld d,0                          ; run length
.scan   ld a,(hl)
        inc hl
        or (hl)
        inc hl
        jr nz,.used
        inc d
        ld a,(pg_want)
        cp d
        jr z,.found
        jr .adv
.used   ld d,0
.adv    inc e
        ld a,e
        cp 63
        jr c,.scan
.nextb  pop bc
        inc c
        djnz .bank
        pop af
        call bank_set
        scf
        ret
.found  ld a,e                          ; E = last page of the run
        sub d
        inc a
        ld e,a                          ; first page
        ld b,d
.mark   dec hl
        ld (hl),#FF
        dec hl
        ld (hl),#FF
        djnz .mark
        pop bc
        ld h,0
        ld l,c
        push de
        ld de,bank_free
        add hl,de
        pop de
        ld a,(pg_want)
        ld b,a
        ld a,(hl)
        sub b
        ld (hl),a
        ld hl,(pages_free)
        ld a,l
        sub b
        ld l,a
        jr nc,.nc
        dec h
.nc     ld (pages_free),hl
        ld h,c
        ld l,e
        pop af
        call bank_set
        or a
        ret

; pg_free - release page HL (one page, not the chain)
pg_free:
        push de
        push hl
        call pg_enter
        pop hl
        push hl
        ld a,l
        add a,a
        ld l,a
        ld h,BANK_HDR >> 8
        xor a
        ld (hl),a
        inc hl
        ld (hl),a
        call pg_leave
        pop hl
        push hl
        ld l,h
        ld h,0
        ld de,bank_free
        add hl,de
        inc (hl)
        ld hl,(pages_free)
        inc hl
        ld (pages_free),hl
        pop hl
        pop de
        ret

; pg_free_chain - release page HL and every page linked behind it
pg_free_chain:
        ld a,h
        and l
        inc a
        ret z                           ; #FFFF
        ld a,h
        or l
        ret z
        push hl
        call pg_next
        ex (sp),hl
        call pg_free
        pop hl
        jr pg_free_chain

; pg_next - HL = page id -> HL = next page id (#FFFF = end). Z if end.
pg_next:
        push de
        push hl
        call pg_enter
        pop hl
        ld a,l
        add a,a
        ld l,a
        ld h,BANK_HDR >> 8
        ld e,(hl)
        inc hl
        ld d,(hl)
        call pg_leave
        ex de,hl
        pop de
        ld a,h
        and l
        inc a
        ret

; pg_link - set the next pointer of page HL to DE
pg_link:
        push hl
        push de
        call pg_enter
        pop de
        pop hl
        push hl
        ld a,l
        add a,a
        ld l,a
        ld h,BANK_HDR >> 8
        ld (hl),e
        inc hl
        ld (hl),d
        call pg_leave
        pop hl
        ret

; far_rd - copy from a page to kernel memory.
;   HL = page id, A = offset in page, DE = destination (LOW/HIGH), BC = length
far_rd:
        push hl
        push de
        push af
        call pg_enter
        pop af
        pop de
        pop hl
        ld h,l
        ld l,a
        ld a,h
        add a,WIN_BASE >> 8
        ld h,a
        ldir
        jp pg_leave

; far_wr - copy kernel memory into a page.
;   HL = page id, A = offset in page, DE = source (LOW/HIGH), BC = length
far_wr:
        push hl
        push de
        push af
        call pg_enter
        pop af
        pop de
        pop hl
        ld h,l
        ld l,a
        ld a,h
        add a,WIN_BASE >> 8
        ld h,a
        ex de,hl
        ldir
        jp pg_leave

; pg_zero - fill page HL with zeroes
pg_zero:
        push hl
        call pg_enter
        pop hl
        push hl
        ld a,l
        add a,WIN_BASE >> 8
        ld h,a
        ld l,0
        xor a
.loop   ld (hl),a
        inc l
        jr nz,.loop
        call pg_leave
        pop hl
        ret

; bank_init_hdr - A = bank descriptor, C = number of pages already in use
; at the start of the bank (code). Builds an empty page table.
; out: A = free pages
bank_init_hdr:
        push af
        ld a,(cur_bank)
        ld (pg_old),a
        pop af
        call bank_set
        ld hl,BANK_HDR
        ld b,63
        ld e,0
.loop   ld a,e
        cp c
        ld a,#FF
        jr c,.set
        xor a
.set    ld (hl),a
        inc hl
        ld (hl),a
        inc hl
        inc e
        djnz .loop
        ld (hl),#FF                     ; the header page itself
        inc hl
        ld (hl),#FF
        ld a,63
        sub c
        jp pg_leave

;-----------------------------------------------------------------------------
; Process areas: 256 byte pages of HIGH (#8000-#BFFF), first fit.
; high_map holds the owner slot + 1 per page, 0 = free.
;-----------------------------------------------------------------------------
; area_alloc - B = pages, C = owner tag.  out: A = first page, CF=1 if full
area_alloc:
        ld hl,high_map
        ld e,0                          ; page
        ld d,0                          ; run
.scan   ld a,(hl)
        or a
        jr nz,.used
        inc d
        ld a,d
        cp b
        jr z,.found
        jr .adv
.used   ld d,0
.adv    inc hl
        inc e
        ld a,e
        cp 64
        jr c,.scan
        scf
        ret
.found  ld a,e
        sub b
        inc a
        ld e,a
        push de
.mark   ld (hl),c
        dec hl
        djnz .mark
        pop de
        ld a,e
        or a
        ret

; area_free - release every HIGH page owned by tag C
area_free:
        ld hl,high_map
        ld b,64
.loop   ld a,(hl)
        cp c
        jr nz,.next
        ld (hl),0
.next   inc hl
        djnz .loop
        ret
