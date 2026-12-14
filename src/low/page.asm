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
        ld a,(sw_on)
        or a
        scf
        ret z
        push bc
        push de
        FARCALL sw_out
        pop de
        pop bc
        ret c
        jr pg_alloc
; Single pages (files, directories, pipes) come from the top: the last bank
; first, and the last free page of it. Runs of pages (the code of programs,
; terminals: pg_alloc_run) come from the bottom. So a program that ends
; leaves its pages in one piece, not as holes between pages of files, and
; the next large program (cc, csc) still finds a run in one bank.
pg_take:
        push bc
        push de
        ld a,(cur_bank)
        push af
        ld a,(nbanks)
        ld c,a                          ; bank index + 1
.bank   ld a,c
        or a
        jr z,.none
        dec c
        ld h,0
        ld l,c
        ld de,bank_free
        add hl,de
        ld a,(hl)
        or a
        jr z,.bank
        dec (hl)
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
        jr .bank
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
        ld a,(sw_on)
        or a
        scf
        ret z
        push bc
        FARCALL sw_out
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

; ld_fix - add DE to the word at HL in the bank of descriptor A (the loader
; relocating a program, see k1/exec.asm)
ld_fix: push bc
        ld c,a
        ld a,(cur_bank)
        ld b,a
        ld a,c
        call bank_set
        ld a,(hl)
        add a,e
        ld (hl),a
        inc hl
        ld a,(hl)
        adc a,d
        ld (hl),a
        ld a,b
        call bank_set
        pop bc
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
; Process areas: 256 byte pages of HIGH, first fit: #8000-#BFFF, or up to
; #FEFF when the screen is in base page 1 (high_npg pages; the last page
; stays out, so the top of an area is never #0000).
; high_map holds the owner slot + 1 per page, 0 = free.
; A small area (shells, commands: under AREA_BIG pages) is looked for from
; the bottom, a large one (a service, a C# program, the editor, cc) from the
; top. The many small processes that come and go then leave their holes at
; the bottom, and what is free for a large program stays in one piece: with
; HellenDB's 32 pages taken at boot by way of /etc/rc, service and their
; shells, a C# program of 24 still finds the 24 that are left.
;-----------------------------------------------------------------------------
AREA_BIG        equ 16
; area_probe - where would B pages for owner tag C go, once the pages C
; holds now are free again?  out: A = first page, CF=1 if there is no room.
; Nothing changes. (HL = the map entry of the last of them.)
area_probe:
        ld a,b
        cp AREA_BIG
        jr nc,.top
        ld hl,high_map
        ld e,0                          ; page
        ld d,0                          ; run
.scan   ld a,(hl)
        or a
        jr z,.free
        cp c
        jr nz,.used
.free   inc d
        ld a,d
        cp b
        jr z,.found
        jr .adv
.used   ld d,0
.adv    inc hl
        inc e
        ld a,(high_npg)
        cp e
        jr nz,.scan
        scf
        ret
.found  ld a,e
        sub b
        inc a
        or a
        ret
.top    ld a,(high_npg)                 ; (from the top: E the page, D the run)
        dec a
        ld e,a
        ld d,0
        ld hl,high_map
        add hl,de
.tscan  ld a,(hl)
        or a
        jr z,.tfree
        cp c
        jr nz,.tused
.tfree  inc d
        ld a,d
        cp b
        jr z,.tfound
        jr .tadv
.tused  ld d,0
.tadv   dec hl
        ld a,e
        sub 1
        ld e,a
        jr nc,.tscan
        ret                             ; (CF=1: page 0 was looked at)
.tfound ld d,0                          ; the area is E .. E+B-1: HL at its last
        ld hl,high_map-1
        add hl,de
        ld a,b
        add a,l
        ld l,a
        jr nc,.tf1
        inc h
.tf1    ld a,e
        or a
        ret

; area_alloc - B = pages, C = owner tag.  out: A = first page, CF=1 if full
area_alloc:
        call area_probe
        ret c
.mark   ld (hl),c
        dec hl
        djnz .mark
        ret

; area_free - release every HIGH page owned by tag C
area_free:
        ld hl,high_map
        ld a,(high_npg)
        ld b,a
.loop   ld a,(hl)
        cp c
        jr nz,.next
        ld (hl),0
.next   inc hl
        djnz .loop
        ret
