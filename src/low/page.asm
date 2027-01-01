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
;
; A chain can also hold swap ids: pages of file data that were written to
; the swap file to make room (see k1/swap.asm). A swap id has bit 7 of L
; set and names slot H*128 + (L and 127) of the file. Its chain entry is in
; the swap map, a run of pool pages laid out so that the entry of (H, L) is
; word (L and 127) of map page H. pg_next, pg_link and pg_free take either
; kind; the data behind a swap id is reached only through sw_in.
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
; Preserves BC, DE. With a swap file, a full pool sends a page of file data
; there first.
pg_alloc:
        call pg_take
        ret nc
.sw     ld a,(sw_on)                    ; (.sw and .fc, here and in pg_alloc_run: with a RAM
        or a                            ; expansion the boot rewrites them, and a program's code
        scf                             ; that is kept in memory is given back first: lc_press,
        ret z                           ; k2/keep.asm)
        push bc
        push de
.fc     FARCALL sw_out
        pop de
        pop bc
        ret c
        jr pg_alloc
; Single pages (files, directories, pipes) go to the fullest bank with room
; (the last of them on a tie), to its last free page. Runs of pages (the
; code of programs, terminals: pg_alloc_run) come from the bottom of a bank,
; best fit too. So files fill what is left of banks that are nearly full and
; keep out of banks that are nearly empty: a program that ends leaves its
; pages in one piece, not as holes between pages of files, and the next
; large program (cc, csc) still finds a run in one bank. (The last bank with
; room first, as it was, put the files written while cc or csc ran between
; the runs of their code, and the banks were in pieces once they ended.)
; The bank chosen is kept: while it has room and has gained no pages since
; (a file deleted, a program ended there), the next page comes from it
; without a look through every bank (255 of them with 4MB).
pg_take:
        push bc
        push de
        ld a,(cur_bank)
        push af
        ld a,(pg_sb)
        ld c,a
        ld e,a
        ld d,0
        ld hl,bank_free
        add hl,de
        ld a,(hl)
        or a
        jr z,.pick
        ld b,a
        ld a,(pg_sf)
        cp b
        jr nc,.take                     ; (no more free pages than it had)
.pick   ld a,(nbanks)
        ld b,a                          ; bank index + 1
        ld e,a
        ld d,0
        ld hl,bank_free-1
        add hl,de
        ld d,64                         ; the fewest free pages seen
        ld c,0                          ; and the index + 1 of that bank
.cand   ld a,(hl)
        or a
        jr z,.cn
        cp d
        jr nc,.cn                       ; (as many: the later bank stays)
        ld d,a
        ld c,b
.cn     dec hl
        djnz .cand
        ld a,c
        or a
        jr z,.none
        dec c
        ld h,0
        ld l,c
        ld de,bank_free
        add hl,de
.take   dec (hl)
        ld a,(hl)
        ld (pg_sf),a
        ld a,c
        ld (pg_sb),a
        ld h,0
        ld l,c
        ld de,bank_tab
        add hl,de
        ld a,(hl)
        call bank_set
        ld hl,BANK_HDR+62*2+1           ; the high byte of the entry of page 62
        ld e,62
.scan   ld a,(hl)
        dec hl
        or (hl)
        jr z,.found                     ; (HL at the low byte of entry E)
        dec hl
        dec e
        jp p,.scan
        jr .pick                        ; (its count was wrong: another)
.none   pop af
        call bank_set
        pop de
        pop bc
        scf
        ret
.found  ld (hl),#FF
        inc hl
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
; With a swap file a few pages are sent there before giving up.
pg_alloc_run:
        ld c,24
.again  push bc
        call pg_take_run
        pop bc
        ret nc
.sw     ld a,(sw_on)
        or a
        scf
        ret z
        push bc
.fc     FARCALL sw_out
        pop bc
        ret c
        dec c
        jr nz,.again
        scf
        ret
pg_take_run:
        ld a,(cur_bank)
        push af
        ld a,b
        ld (pg_want),a
        dec a
        ld (pg_lc),a                    ; nothing tried yet
        ld a,255
        ld (pg_li),a
; Best fit: of the banks with enough free pages, the one with the fewest (the first of them on a
; tie) is tried first, so that a run leaves the large free areas to large runs. csc's parts need
; nearly a whole bank each, and the first bank with room, as it was, could take a small part
; there and leave a large one none. If its free pages are not in one run, the next fewest.
.round  ld a,255
        ld (pg_bc),a
        ld a,(nbanks)
        ld b,a
        ld c,0
        ld hl,bank_free
.cand   ld a,(pg_want)
        ld e,a
        ld a,(hl)
        cp e
        jr c,.cn                        ; too few
        ld d,a
        ld a,(pg_lc)                    ; after the last one tried, in that order?
        cp d
        jr c,.after
        jr nz,.cn
        ld a,(pg_li)
        cp c
        jr nc,.cn
.after  ld a,(pg_bc)
        inc a
        jr z,.take                      ; (none yet)
        ld a,(pg_bf)
        cp d
        jr c,.cn
        jr z,.cn                        ; (as few: the first stays)
.take   ld a,d
        ld (pg_bf),a
        ld a,c
        ld (pg_bc),a
.cn     inc hl
        inc c
        djnz .cand
        ld a,(pg_bc)
        cp 255
        jr z,.none
        ld c,a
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
        ld a,(pg_bf)                    ; not in one run: the next
        ld (pg_lc),a
        ld a,(pg_bc)
        ld (pg_li),a
        jr .round
.none   pop af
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

; pg_ent - HL = page id or swap id: map the bank that holds its chain entry
; and point HL at the entry. Uses A, DE. Leave with pg_leave.
pg_ent: bit 7,l
        jr nz,.swap
        push hl
        call pg_enter
        pop hl
        ld a,l
        add a,a
        ld l,a
        ld h,BANK_HDR >> 8
        ret
.swap   ld a,l
        add a,a
        push af
        ld a,(sw_map)
        add a,h
        ld l,a
        ld a,(sw_map+1)
        ld h,a
        push hl
        call pg_enter
        pop hl
        ld a,l
        add a,WIN_BASE >> 8
        ld h,a
        pop af
        ld l,a
        ret

; pg_free - release page HL (one page, not the chain), or the slot of a
; swap id
pg_free:
        push de
        push hl
        call pg_ent
        xor a
        ld (hl),a
        inc hl
        ld (hl),a
        call pg_leave
        pop hl
        push hl
        bit 7,l
        jr nz,.swap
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
.swap   ld hl,(sw_used)
        dec hl
        ld (sw_used),hl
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
        call pg_ent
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
        call pg_ent
        pop de
        ld (hl),e
        inc hl
        ld (hl),d
        call pg_leave
        pop hl
        ret

; sw_slot - HL = the swap id of a free slot of the swap file, marked as the
; end of a chain. CF=1: the file is full. (Here in LOW because it maps the
; pages of the swap map.)
sw_slot:
        ld a,(sw_pages)
        ld b,a
        ld c,0
.page   push bc
        ld hl,(sw_map)
        ld a,l
        add a,c
        ld l,a
        push hl
        call pg_enter
        pop hl
        ld a,l
        add a,WIN_BASE >> 8
        ld h,a
        ld l,0
        ld b,128
.scan   ld a,(hl)
        inc hl
        or (hl)
        jr z,.found
        inc hl
        djnz .scan
        call pg_leave
        pop bc
        inc c
        djnz .page
        scf
        ret
.found  ld (hl),#FF
        dec hl
        ld (hl),#FF
        call pg_leave
        ld a,l
        srl a
        or #80
        ld l,a
        pop bc
        ld h,c
        push hl
        ld hl,(sw_used)
        inc hl
        ld (sw_used),hl
        pop hl
        or a
        ret

; far_rd - copy from a page to kernel memory.
;   HL = page id, A = offset in page, DE = destination (LOW/HIGH), BC = length
; far_wr - copy kernel memory into a page.
;   HL = page id, A = offset in page, DE = source (LOW/HIGH), BC = length
; (By eights of LDI, 17.3 T-states a byte for LDIR's 21, what is no whole eight
; first: a program that starts spent 0.23 of its 0.53 s here: plan item 243.)
far_wr:
        call far_at
        ex de,hl
        jr far_cp
far_rd:
        call far_at
far_cp:
        xor a
        sub c
        and 7
        add a,a
        ld (.j+1),a
.j      jr .l
.l      repeat 8
        ldi
        rend
        jp pe,.l
        jp pg_leave

; far_at - page HL into the window; HL = the address there of its byte A.
; Keeps BC, DE.
far_at:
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
        ret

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
.loop   repeat 4
        ld (hl),a
        inc l
        rend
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
; Process areas: 256 byte pages of HIGH: #8000-#BFFF, or up to #FEFF when
; the screen is in base page 1 (high_npg pages; the last page stays out, so
; the top of an area is never #0000). high_map holds, per page, the owner
; slot + 1 of the area whose page is in HIGH, 0 = free. Where an area goes
; is k2/place.asm (in user bank 1); with a RAM expansion, areas that do not
; all fit take turns in HIGH (k2/area.asm, in user bank 2).
;-----------------------------------------------------------------------------
; area_probe - where would B pages for owner tag C go, once the pages C
; holds now are free again?  out: A = first page, CF=1 if there is no room.
; Nothing changes. Keeps BC, DE.
area_probe:
        FARCALL pl_probe
        ret

; area_alloc - B = pages, C = owner tag.  out: A = first page, CF=1 if there
; is no room, in HIGH or in the pool for the pages it lies over. Keeps BC.
area_alloc:
        FARCALL pl_alloc
        ret

; area_free - release every HIGH page owned by tag C, and the copies of its
; pages that wait in the pool
area_free:
        ld a,(high_npg)                 ; (odd: a RAM expansion, k2/area.asm)
        rra
        jr nc,.free
        FARCALL as_drop
.free   ld hl,high_map
        ld a,(high_npg)
        ld b,a
.loop   ld a,(hl)
        cp c
        jr nz,.next
        ld (hl),0
.next   inc hl
        djnz .loop
        ret
