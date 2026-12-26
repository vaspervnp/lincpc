;=============================================================================
; LinCPC kernel - where process areas go, and areas that lie over each other
; with a RAM expansion (kernel code in user bank 2: the kernel banks have no
; room; a plain 6128 gives these pages to the pool, k2/place.asm)
;
; The private memory of a process is an area of HIGH pages (low/page.asm)
; at the address its code was made for (k1/exec.asm), and all processes
; share those pages: 127 with a RAM expansion, 64 without.
;
; A new area goes where no live process has its area, first fit. A small
; one (shells, commands: under AREA_BIG pages) is looked for from the
; bottom, a large one (the editor, cc, a program of the desktop) from the
; top: the many small processes that come and go then leave their holes at
; the bottom, and what is free for a large program stays in one piece.
;
; Two are not so (plan item 209). One of 64 pages or more (the desktop,
; SuperBASIC) goes to the very top, over others if need be. And a service
; (what a process without a terminal starts, under 48 pages) is looked for
; from the bottom.
; With mcpd's 20 pages at the top and the desktop's 86 below them, the 41
; that are left were in two pieces, and no program of more than 21 came from
; the start menu, for a program that the desktop starts may not lie over it;
; and with the desktop over mcpd the two would change places twice a second.
;
; When there is no such run, the new area lies over the areas of processes
; that are not running, where it covers the fewest of their pages (never
; over the running process, whose memory the kernel is using). Their pages
; there go to pool pages first (as_alloc), and before such a process runs
; again the scheduler brings its pages back (as_in), sending the ones in the
; way to the pool in turn. So HIGH has to hold one program at a time, not
; all of them together: what does not fit waits in the pool, which a RAM
; expansion makes large. A program alone in its pages costs nothing; two
; that take turns over the same pages copy them at each turn, and get
; longer turns for it (AS_SLICE).
;
; as_tab (LOW) holds, for each process slot, the pool page of its table, 0
; for none: word p of the table is the pool page that keeps the process's
; copy of HIGH page p, 0 while the page itself is in HIGH (high_map names
; the process whose page is). A process has a table from the moment its area
; and another live one overlap until its area is freed, and as_cnt counts
; its pages that are out, so that a process all in HIGH costs the scheduler
; next to nothing. Bringing pages back
; never needs memory, so it cannot fail: the page that leaves HIGH goes to
; as_spare, a pool page kept for that, and the pool page that held the page
; that came in is the next spare. The pages an area takes from the pool are
; counted before anything moves.
;
; Where an area goes depends only on the areas of the live processes, not
; on which of their pages are in HIGH at the time: the loader asks before it
; reads a program and takes the area afterwards (k1/exec.asm, ld_chk), and
; processes may run in between.
;
; Nothing else reads an area while its process does not run, except a
; debugger: sys_ptrace brings the area of a stopped process back first
; (k1/trace.asm), and answers EBUSY if that would take the debugger's own
; pages.
;=============================================================================
AS_SLICE        equ 25                  ; jiffies of a turn that had to copy
; A process that is woken takes the processor from the one that runs (need_resched), and a
; desktop looks at its joystick five times a second: a program that lay over it got a jiffy
; between two copies of 80 pages, a fortieth of the machine (Mail on the desktop: 10 to 200 s
; for a message, by where the two happened to be in their turns; plan item 134). So the process
; that brought pages in last keeps the processor from any other whose pages are out, for
; AS_KEEP jiffies after the copy and while it is ready to run: as_in gives the scheduler that
; process instead of the one it picked, which stays ready and is picked again. Processes all
; in HIGH get their turns as before.
AS_KEEP         equ 25

; as_tabp - A = slot -> HL = its word in as_tab. Keeps DE, BC.
as_tabp:
        add a,a
        ld hl,as_tab
        jr as_ad

; as_cntp - A = slot -> HL = its byte in as_cnt. Keeps A, DE, BC.
as_cntp:
        push de
        ld e,a
        ld d,0
        ld hl,as_cnt
        add hl,de
        pop de
        ret

; as_tag - HL = a PCB, or 0 -> A = its owner tag (slot + 1), 0 for none
as_tag:
        ld a,h
        or l
        ret z
        ld de,-proctab
        add hl,de
        add hl,hl
        add hl,hl                       ; H = the slot
        ld a,h
        inc a
        ret

; as_who - A = (as_cur) = the tag of the running process, 0 when none
as_who:
        ld hl,(cur_proc)
        call as_tag
        ld (as_cur),a
        ret

; as_map - (as_p) -> HL = its byte in high_map, A = its owner
; as_mapa - the same for HIGH page A
as_map: ld a,(as_p)
as_mapa:
        ld hl,high_map
        add a,l
        ld l,a
        jr nc,.m
        inc h
.m      ld a,(hl)
        ret

; as_occa - A = HIGH page -> HL = its byte in as_occ
as_occa:
        ld hl,as_occ
as_ad:  add a,l
        ld l,a
        ret nc
        inc h
        ret

; as_get - HL = table, A = HIGH page -> DE = its word. Keeps HL, BC.
as_get: push hl
        push bc
        add a,a
        ld de,as_w
        ld bc,2
        call far_rd
        pop bc
        pop hl
        ld de,(as_w)
        ret

; as_put - HL = table, A = HIGH page, DE = its word. Keeps HL, BC.
as_put: ld (as_w),de
        push hl
        push bc
        add a,a
        ld de,as_w
        ld bc,2
        call far_wr
        pop bc
        pop hl
        ret

; as_save - HIGH page A -> pool page HL;  as_load - pool page HL -> HIGH page A
as_save:
        call as_hi
        jp far_wr
as_load:
        call as_hi
        jp far_rd
as_hi:  add a,HIGH_BASE >> 8
        ld d,a
        ld e,0
        ld bc,256
        xor a
        ret

;-----------------------------------------------------------------------------
; as_probe - area_probe (k2/place.asm): where would B pages for owner tag C
; go, once the pages C holds now are free again (exec)?
; out: A = first page, CF=1 if there is no room. Nothing changes but as_occ,
; which then holds, per HIGH page, 0 where no other live process has its
; area, 1 where one has, #FF where the running one has. Keeps BC, DE, IX.
;-----------------------------------------------------------------------------
as_probe:
        push bc
        push de
        push ix
        ld a,c
        ld (as_k),a
        ld a,b
        ld (as_n),a
        call as_who
        cp c
        jr nz,.k
        xor a                           ; exec: its own pages are free
        ld (as_cur),a
.k      ld hl,as_occ                    ; ---- whose areas lie where
        ld de,as_occ+1
        ld bc,HIGH_MAXPG-1
        ld (hl),0
        ldir
        ld ix,proctab
        ld c,1                          ; C = the tag of the slot
.pcb    ld a,(ix+P_STATE)
        or a
        jr z,.np
        cp ST_ZOMBIE
        jr z,.np
        ld a,(as_k)
        cp c
        jr z,.np                        ; its own
        ld b,(ix+P_APAGES)
        ld a,b
        or a
        jr z,.np
        ld d,1
        ld a,(as_cur)
        cp c
        jr nz,.mk
        ld d,#FF                        ; the running one's
.mk     ld a,(ix+P_AREA)
        call as_occa
.m      ld a,(hl)
        inc a
        jr z,.m1                        ; (#FF stays)
        ld (hl),d
.m1     inc hl
        djnz .m
.np     ld de,P_SIZE
        add ix,de
        inc c
        ld a,c
        cp NPROC+1
        jr c,.pcb
        ld a,(as_n)                     ; ---- a free run, first fit
        ld b,a
        cp AREA_BIG
        jr c,.low
        cp 48                           ; (cpk, from /etc/rc: 60 pages, and what it starts
        jr nc,.big                      ; wants as much beside its shell)
        ld ix,(cur_proc)
        ld a,(ix+P_TTY)                 ; a service: whoever starts it has no terminal
        inc a
        jr z,.low
.big    ld a,(high_npg)
        bit 6,b
        jr z,.top
        sub b                           ; half of HIGH or more: the very top
        ld e,a
        call as_occa
        push bc
.huge   ld a,(hl)
        inc a
        jr z,.hno                       ; (not over the running one)
        inc hl
        djnz .huge
.hno    pop bc
        ld a,e
        jp nz,.ok
        ld a,(high_npg)
.top    dec a                           ; (from the top: E the page, D the run)
        ld e,a
        ld d,0
        call as_occa
.tscan  ld a,(hl)
        or a
        jr nz,.tused
        inc d
        ld a,d
        cp b
        ld a,e
        jr z,.ok
        jr .tadv
.tused  ld d,0
.tadv   dec hl
        ld a,e
        sub 1
        ld e,a
        jr nc,.tscan
        jr .over
.low    ld hl,as_occ
        ld de,0                         ; E the page, D the run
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
        ld a,(high_npg)
        cp e
        jr nz,.scan
        jr .over
.found  ld a,e
        sub b
        inc a
        jr .ok
.over   ld a,#FF                        ; ---- none: over the fewest pages of
        ld (as_bc),a                    ; others, none of the running one's
        xor a
        ld (as_p),a
.start  ld a,(as_p)
        add a,b
        ld hl,high_npg
        cp (hl)
        jr z,.fits
        jr nc,.done
.fits   ld a,(as_p)
        call as_occa
        push bc
        ld e,0                          ; pages of others
.pg     ld a,(hl)
        inc a
        jr z,.bad
        dec a
        add a,e
        ld e,a
        inc hl
        djnz .pg
        pop bc
        ld a,(as_bc)
        cp e
        jr c,.next
        jr z,.next
        ld a,e
        ld (as_bc),a
        ld a,(as_p)
        ld (as_q),a
        jr .next
.bad    pop bc
.next   ld hl,as_p
        inc (hl)
        jr .start
.done   ld a,(as_bc)
        inc a
        scf
        jr z,.out
        ld a,(as_q)
.ok     or a
.out    pop ix
        pop de
        pop bc
        ret

;-----------------------------------------------------------------------------
; as_alloc - area_alloc (k2/place.asm): B = pages, C = owner tag.
; out: A = first page, CF=1 if there is no room (in HIGH, or in the pool for
; what has to go there). Keeps BC, IX.
;-----------------------------------------------------------------------------
as_alloc:
        call as_probe
        ret c
        push bc
        ld (as_p),a
        call as_occa                    ; over another live area?
        ld a,(as_n)
        ld b,a
.ov     ld a,(hl)
        or a
        jr nz,.over
        inc hl
        djnz .ov
        jr .take                        ; no: as always
.over   ld de,0                         ; DE: pool pages it takes
        ld a,(as_k)
        call .want                      ; a table of its own
        ld hl,(as_spare)
        ld a,h
        or l
        jr nz,.cnt
        inc de                          ; the spare
.cnt    ld a,(as_p)
        ld (as_q),a
        ld a,(as_n)
        ld b,a
.c1     ld a,(as_q)
        call as_mapa
        call .other
        jr z,.c2
        inc de                          ; a page of another one to the pool,
        call .want                      ; and a table for that one
.c2     ld hl,as_q
        inc (hl)
        djnz .c1
        ld hl,(pages_free)
        or a
        sbc hl,de
        jr nc,.room
        ld b,NPROC                      ; the pool is short: no marks left
        ld hl,as_tab
.u      ld a,(hl)
        inc hl
        and (hl)
        inc a
        jr nz,.u1
        ld (hl),a
        dec hl
        ld (hl),a
        inc hl
.u1     inc hl
        djnz .u
        pop bc
        scf
        ret
.room   ld b,NPROC                      ; the tables that were marked
        ld hl,as_tab
.t      ld a,(hl)
        inc hl
        and (hl)
        inc a
        jr nz,.t1
        push hl
        push bc
        call pg_alloc                   ; (counted: there is one)
        call pg_zero
        ex de,hl
        pop bc
        pop hl
        ld (hl),d
        dec hl
        ld (hl),e
        inc hl
.t1     inc hl
        djnz .t
        ld hl,(as_spare)
        ld a,h
        or l
        jr nz,.take
        call pg_alloc
        ld (as_spare),hl
.take   ld a,(as_p)                     ; the pages of others to the pool,
        ld (as_q),a                     ; and all of the run its own
        ld a,(as_n)
        ld b,a
.e1     push bc
        ld a,(as_q)
        call as_mapa
        call .other
        jr z,.e2
        dec a
        call as_cntp
        inc (hl)                        ; one more of its pages out
        call as_tabp
        ld e,(hl)
        inc hl
        ld d,(hl)
        push de                         ; its table
        call pg_alloc
        push hl
        ld a,(as_q)
        call as_save
        pop de
        pop hl
        ld a,(as_q)
        call as_put                     ; names the pool page from now on
.e2     ld a,(as_q)
        call as_mapa
        ld a,(as_k)
        ld (hl),a
        ld hl,as_q
        inc (hl)
        pop bc
        djnz .e1
        ld a,(as_k)                     ; and it keeps them as one that brought them in (AS_KEEP):
        ld (as_hold),a                  ; a program started over another's area got one turn before
        ld a,(jiffies)                  ; that one took its pages back, and the pages went round
        add a,AS_KEEP                   ; once more (plan item 145)
        ld (as_holdt),a
        ld a,(as_p)
        pop bc
        or a
        ret
; .other - A = the owner of a page in HIGH: NZ if that is another process
.other  or a
        ret z
        push bc
        ld b,a
        ld a,(as_k)
        cp b
        ld a,b
        pop bc
        ret
; .want - A = an owner tag: if it has no table, mark one to make (#FFFF)
; and count it in DE
.want   dec a
        call as_tabp
        ld a,(hl)
        inc hl
        or (hl)
        ret nz
        ld (hl),#FF
        dec hl
        ld (hl),#FF
        inc de
        ret

;-----------------------------------------------------------------------------
; as_drop - low/page.asm's area_free, C = owner tag: the copies of its pages
; and its table go back to the pool. Keeps BC.
;-----------------------------------------------------------------------------
as_drop:
        ld a,c
        dec a
        call as_cntp
        ld (hl),0
        call as_tabp
        ld e,(hl)
        inc hl
        ld d,(hl)
        ld a,d
        or e
        ret z
        xor a
        ld (hl),a
        dec hl
        ld (hl),a
        ld (as_t),de
        ld (as_p),a
        push bc
        ld a,(high_npg)
        ld b,a
.page   ld hl,(as_t)
        ld a,(as_p)
        call as_get
        ld a,d
        or e
        ex de,hl
        call nz,pg_free
        ld hl,as_p
        inc (hl)
        djnz .page
        ld hl,(as_t)
        call pg_free
        pop bc
        ret

;-----------------------------------------------------------------------------
; as_in - IX = a process that is about to run (sched), or one a debugger
; reads (sys_ptrace): every page of its area back in HIGH. Keeps IX, or for
; the scheduler: IX = the process to run instead (AS_KEEP).
; CF=1: a page is the running process's, and stays where it is.
;-----------------------------------------------------------------------------
as_in:  push ix
        pop hl
        call as_tag
        ld (as_k),a
        dec a
        call as_cntp
        ld a,(hl)
        or a
        ret z                           ; none of its pages is out
        ld hl,(cur_proc)                ; (a debugger's: the pages, now)
        ld a,h
        or l
        jr nz,.in
        ld hl,as_hold                   ; the one that brought its pages in last, less
        ld a,(hl)                       ; than AS_KEEP jiffies ago and ready to go on,
        or a                            ; runs in its place: see AS_KEEP
        jr z,.in
        dec a
        ld c,a                          ; C = its slot
        inc hl
        ld a,(jiffies)
        sub (hl)                        ; (as_holdt: -AS_KEEP..-1 while it lasts)
        cp -AS_KEEP
        jr c,.in
        push ix
        ld a,c
        call proc_ix
        ld a,(ix+P_STATE)
        cp ST_READY
        jr nz,.mine0
        bit PF_STOPPED,(ix+P_FLAGS)
        jr nz,.mine0
        ld a,c
        call as_cntp
        ld a,(hl)
        or a
        jr nz,.mine0
        pop hl                          ; IX = that one, all in HIGH
        ret
.mine0  pop ix
.in     ld a,(as_k)
        dec a
        call as_tabp
        ld e,(hl)
        inc hl
        ld d,(hl)
        ld a,d
        or e
        ret z                           ; (no table: cannot be)
        ld (as_t),de
        call as_who
        ld a,(ix+P_AREA)
        ld (as_p),a
        ld a,(ix+P_APAGES)
        ld (as_n),a
.page   call as_map
        ld hl,as_k
        cp (hl)
        jp z,.next                      ; in HIGH
        ld hl,(as_t)
        ld a,(as_p)
        call as_get                     ; DE = the pool page that keeps it
        ld a,d
        or e
        jr z,.next
        push de
        call as_map
        or a
        jr z,.free
        ld hl,as_cur
        cp (hl)
        jr z,.busy
        dec a                           ; another process has the page: it
        call as_cntp                    ; goes to the spare, which that one's
        inc (hl)                        ; table names from now on
        call as_tabp
        ld e,(hl)
        inc hl
        ld d,(hl)
        ld a,d
        or e
        jr z,.busy                      ; (no table: cannot be)
        push de
        ld hl,(as_spare)
        ld a,(as_p)
        call as_save
        pop hl
        ld de,(as_spare)
        ld a,(as_p)
        call as_put
        pop hl                          ; ours comes in, and the pool page
        ld (as_spare),hl                ; that kept it is the next spare
        ld a,(as_p)
        call as_load
        jr .mine
.free   pop hl
        push hl
        ld a,(as_p)
        call as_load
        pop hl
        call pg_free
.mine   ld a,(as_k)
        dec a
        call as_cntp
        dec (hl)                        ; one fewer of ours out
        ld hl,(as_t)
        ld de,0
        ld a,(as_p)
        call as_put
        call as_map
        ld a,(as_k)
        ld (hl),a
        ld a,AS_SLICE
        ld (slice),a
        ld a,(as_k)
        ld (as_hold),a
        ld a,(jiffies)
        add a,AS_KEEP
        ld (as_holdt),a
.next   ld hl,as_p
        inc (hl)
        ld hl,as_n
        dec (hl)
        jp nz,.page
        or a
        ret
.busy   pop de
        scf
        ret
