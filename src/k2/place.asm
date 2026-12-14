;=============================================================================
; LinCPC kernel - where process areas go (kernel code in user bank 1)
;
; low/page.asm's area_probe and area_alloc come here. With a RAM expansion
; (127 pages of HIGH: high_npg is odd) k2/area.asm, in user bank 2, does
; the work, and an area that does not fit lies over the areas of processes
; that do not run. A plain 6128 has little pool to hold such pages: there
; the pages of that code go to the pool after the boot (k1/boot.asm), and
; an area is placed first fit as it always was, or not at all.
;
; A small area (shells, commands: under AREA_BIG pages) is looked for from
; the bottom, a large one (a service, a C# program, the editor, cc) from the
; top. The many small processes that come and go then leave their holes at
; the bottom, and what is free for a large program stays in one piece: with
; HellenDB's 32 pages taken at boot by way of /etc/rc, service and their
; shells, a C# program of 24 still finds the 24 that are left.
;=============================================================================
AREA_BIG        equ 16

; pl_probe - area_probe: B = pages, C = owner tag; the pages C holds count as
; free. out: A = first page, CF=1 if there is no room. Keeps BC.
pl_probe:
        ld a,(high_npg)
        rra
        jr nc,.plain
        FARCALL as_probe
        ret
.plain  ld a,b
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
.tfound ld a,e
        or a
        ret

; pl_alloc - area_alloc: B = pages, C = owner tag.
; out: A = first page, CF=1 if there is no room. Keeps BC.
pl_alloc:
        ld a,(high_npg)
        rra
        jr nc,.plain
        FARCALL as_alloc
        ret
.plain  call pl_probe
        ret c
        push af
        push bc
        ld hl,high_map
        add a,l
        ld l,a
        jr nc,.mark
        inc h
.mark   ld (hl),c
        inc hl
        djnz .mark
        pop bc
        pop af
        ret
