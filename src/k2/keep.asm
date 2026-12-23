;=============================================================================
; LinCPC kernel - the code of a program kept in memory between its starts
; (kernel code in user bank 2, behind area_start: with a RAM expansion only)
;
; A program of 64K takes 1.7 s to load: every byte is copied twice and 4,500
; of its addresses are set (k1/exec.asm). A program that is started again and
; again (sb, from the SuperBASIC editor's Check and Run) pays that every time.
; So the code of the last such program stays in its pages when the program
; ends, and the next start of the same file finds it there.
;
; Which programs: those whose file says so (bit 7 of the header's byte 5:
; tools/mklx.py --keep). Such a program is built in parts, so all it keeps
; lives in its private memory, which every start makes anew; what its
; library keeps in the code (scratch for long numbers and the like) is named
; in a list behind its part 0, and is filled with zeroes here before the
; code is used again. The code is then what a load from the file would make.
;
; When it is the same program: the same path, and the same 16 bytes of its
; inode (in the RAM file system) or of what the SD card's board says of the
; file (size, time, mode, owner): a file written again is another program.
; Its private memory must also come to lie where it lay, because the
; addresses in the code are those of that place; it nearly always does (a
; large area goes to the top of HIGH), and if not the program is loaded.
;
; What it costs: nothing a program can miss. The pages are counted as free
; (pages_free: `free`, the desktop's own reckoning), and the moment the pool
; has no page or no run of pages for anything, they are given back: the
; allocator's call of the swap file comes here first (lc_press).
;
; How it gets its turns: bank 1 and LOW are full, so nothing was added there.
; At the boot lc_init (from sv_setup, k2/pace.asm) rewrites, in memory, five
; calls of bank 1 so that they come here through the five bytes behind LOW's
; data, a far call (lc_slot): the loader's first call (ld_go: is it kept?),
; the two that give a loaded program to its process (ld_take), and the two
; that free a process's code (ld_free). lc_entry tells them apart by where
; they return to. A plain 6128 runs the code as it is stored.
;=============================================================================
LD_KEPT         equ #FE                 ; owner, in ld_tab, of the runs of the program that is kept
LC_HOOK         equ bss_end             ; the five bytes behind LOW's data (no label of their own:
                                        ; LOW's stamp, and the modules built for it, stay)
LC_MAXV         equ 25                  ; places of variables in the code (tools/mklx.py, KEEP_MAX)
LC_BLEN         equ ld_prog+PG_SIZE-ld_mode     ; the loader's variables, a run of bank 1's data
LB_M4           equ ld_m4-ld_mode
LB_CUT          equ ld_cut-ld_mode
LB_TAG          equ ld_tag-ld_mode
LB_AREA         equ ld_area-ld_mode
LB_LEN0         equ ld_len0-ld_mode
LB_PROG         equ ld_prog-ld_mode
        assert bss_end+5 <= FONT_BASE, "no room behind LOW's data for the loader's hook"
        assert LC_BLEN <= 126, "the loader's variables are more than keep.asm reads"

lc_st:          db 0            ; 0 none; 1 it runs (lc_who has it); 2 it is kept; 3 kept and just
                                ; taken for a start (its runs are LD_PEND until a process has them)
lc_who:         db 0            ; the process that runs it: its tag in ld_tab (slot + 1)
lc_arg:         db 0            ; A as a call came with it
lc_n:           db 0            ; lc_zero: which of the kept runs it looks for
lc_area:        db 0            ; where its private memory lay
lc_len0:        dw 0            ; its part 0: the length, the first page
lc_pg0:         dw 0
lc_prog:        ds PG_SIZE      ; the loader's entry for it (ld_prog)
lc_id:          ds 16           ; the file: its inode, or the card's word of it
lc_path:        ds PATHMAX+2    ;   and its path (behind lc_id: lc_take fills both in one go)

; lc_init - at the boot: the hook, the calls that go through it, and the allocator's call
lc_init:
        ld hl,lc_slot
        ld de,LC_HOOK
        ld bc,5
        ldir
        ld hl,LC_HOOK
        ld (dirbuf),hl
        ld hl,lc_sites
        ld b,5
.site   push bc
        ld e,(hl)
        inc hl
        ld d,(hl)                       ; DE = a call's return: its operand is two bytes before
        inc hl
        push hl
        dec de
        dec de
        ld a,d
        sub WIN_BASE >> 8
        ld l,a
        ld h,1                          ; (bank 1's index in bank_tab)
        ld a,e
        ld de,dirbuf
        ld bc,2
        call far_wr
        pop hl
        pop bc
        djnz .site
        ld hl,pg_alloc.sw               ; ld a,(sw_on) -> ld a,1: nop, and the far call's target
        ld de,pg_alloc.fc+1
        call .alloc
        ld hl,pg_alloc_run.sw
        ld de,pg_alloc_run.fc+1
.alloc  ld (hl),#3E
        inc hl
        ld (hl),1
        inc hl
        ld (hl),0
        ex de,hl
        ld (hl),lc_press & #FF
        inc hl
        ld (hl),lc_press >> 8
        inc hl
        ld (hl),{page}lc_press & #FF
        ret
lc_slot:
        FARCALL lc_entry
        ret
lc_sites:
        dw ld_go+3, proc_create.lkt+3, exec_go.lkt+3, exec_go.lkf+3, do_exit.lkf+3

; lc_entry - one of the five calls. On the stack: far_call's return and the bank it restores,
; the return into the hook, then the return into bank 1, which says which call it is.
lc_entry:
        ld (lc_arg),a
        ld hl,6
        add hl,sp
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a
        ld de,ld_go+3
        call .is
        jp z,lc_look
        ld de,exec_go.lkf+3
        call .is
        jp z,lc_free
        ld de,do_exit.lkf+3
        call .is
        jr nz,lc_take
        jp lc_free
.is     push hl
        or a
        sbc hl,de
        pop hl
        ret
; ---- ld_take: A = a process slot: the program just loaded, if any, is its own now
lc_take:
        ld a,(lc_arg)
        inc a
        ld b,a
        ld c,LD_PEND
        push bc
        call lc_own
        pop bc
        ld a,d
        or e
        ret z                           ; (a program of the system image: no pages)
        ld a,(lc_st)
        cp 3
        jr z,.again
        push bc
        call lc_get
        pop bc
        ld a,(dirbuf+LB_CUT)            ; may it be kept?
        rla
        ret nc
        push bc
        ld a,(lc_st)
        cp 2
        call z,lc_drop                  ; (one program at a time: the other one goes)
        ld hl,statbuf                   ; which file it is
        ld a,(dirbuf+LB_M4)
        or a
        jr nz,.id
        ld a,(clk_min)                  ; A file of the RAM file system that was written in this
        rrca                            ; very moment is not kept this time (its time's low byte
        rrca                            ; is now's: vfs.asm, istamp). So any file that is written
        rrca                            ; again after it was kept has another time, and is another
        and #E0                         ; program, however alike the two are: the time has two
        ld c,a                          ; seconds to a step.
        ld a,(clk_sec)
        srl a
        or c
        ld hl,ino+I_MTIME
        cp (hl)
        jr z,.not
        ld hl,ino
.id     ld de,lc_id
        ld bc,16
        ldir
        ld hl,kabs
        ld bc,PATHMAX+2
        ldir
        ld a,(dirbuf+LB_AREA)
        ld (lc_area),a
        ld hl,dirbuf+LB_LEN0            ; (ld_len0, ld_pg0)
        ld de,lc_len0
        ld bc,4
        ldir
        ld hl,dirbuf+LB_PROG
        ld c,PG_SIZE                    ; (DE = lc_prog, B = 0)
        ldir
        pop bc
.again  ld a,b
        ld (lc_who),a
        ld a,1
        ld (lc_st),a
        ret
.not    pop bc
        ret
        assert lc_prog == lc_pg0+2 && lc_pg0 == lc_len0+2 && ld_pg0 == ld_len0+2 && lc_path == lc_id+16

; ---- ld_free: A = a process slot: its code is freed, or kept if it is the one that may be
lc_free:
        ld a,(lc_arg)
        inc a
        ld c,a
        ld b,0
        ld hl,lc_st
        ld a,(hl)
        dec a
        jr nz,lc_own
        ld a,(lc_who)
        cp c
        jr nz,lc_own
        ld (hl),2
        ld b,LD_KEPT
        call lc_own                     ; its runs are nobody's,
        ld hl,(pages_free)              ; and count as free
        add hl,de
        ld (pages_free),hl
        ret

; lc_own - the runs of ld_tab that belong to C: give them to B, or free them if B = 0 (ld_own of
; k1/exec.asm). -> DE = how many pages they are
lc_own: ld hl,ld_tab
        ld de,0
        ld a,LD_NRUN
.loop   push af
        ld a,(hl)
        cp c
        jr nz,.next
        ld (hl),b
        push hl
        inc hl
        inc hl
        inc hl
        ld a,(hl)                       ; its pages
        add a,e
        ld e,a
        jr nc,.nc
        inc d
.nc     ld a,b
        or a
        jr nz,.kept
        push bc
        push de
        ld b,(hl)
        dec hl
        ld d,(hl)
        dec hl
        ld e,(hl)
        ex de,hl                        ; HL = the first page
.free   push bc
        push hl
        call pg_free
        pop hl
        pop bc
        inc l
        djnz .free
        pop de
        pop bc
.kept   pop hl
.next   inc hl
        inc hl
        inc hl
        inc hl
        pop af
        dec a
        jr nz,.loop
        ret

; lc_drop - the kept program goes: its pages to the pool. -> A = 0, NC
lc_drop:
        ld bc,LD_KEPT                   ; (B = 0)
        call lc_own
        ld hl,(pages_free)              ; (pg_free counted each; they were counted before)
        or a
        sbc hl,de
        ld (pages_free),hl
        xor a
        ld (lc_st),a
        ret

; lc_press - the pool has no page, or no run of pages (pg_alloc, pg_alloc_run: LOW's far call of
; sw_out comes here instead, and always). NC: try again; CF: there is nothing to give
lc_press:
        ld a,(lc_st)
        cp 2
        jr z,lc_drop
        ld a,(sw_on)                    ; (as the allocator did it itself)
        or a
        scf
        ret z
        FARCALL sw_out
        ret

; lc_get, lc_put - the loader's variables, of bank 1's data, to dirbuf and back
lc_get: ld hl,far_rd
        jr lc_blk
lc_put: ld hl,far_wr
lc_blk: push hl
        ld hl,#100 + ((ld_mode-WIN_BASE) >> 8)
        ld a,ld_mode & #FF
        ld de,dirbuf
        ld bc,LC_BLEN
        ret                             ; (to far_rd or far_wr)

; ---- the loader's first call (ld_abort, in ld_go): is the program that is asked for the one
; that is kept? Then its runs are the loader's as if it had read them, and the call returns
; to where ld_go says "loaded" (ld_go.nend+2).
lc_look:
        ld bc,LD_PEND                   ; what ld_abort does: nothing loaded and not started stays
        call lc_own
        ld hl,lc_st
        ld a,(hl)
        cp 3
        jr nz,.st
        ld (hl),0                       ; (taken, and then not started: its pages went with the rest)
.st     cp 2
        ret nz
        call lc_get
        ld hl,ino                       ; the same file?
        ld a,(dirbuf+LB_M4)
        or a
        jr z,.ram
        ld hl,statbuf
.ram    ld de,lc_id
        ld b,16
.c1     ld a,(de)
        cp (hl)
        jr nz,.other
        inc hl
        inc de
        djnz .c1
        ld hl,kabs
.c2     ld a,(de)
        cp (hl)
        jr nz,.other
        inc hl
        inc de
        or a
        jr nz,.c2
        ld a,(lc_prog+PG_PAGES)         ; and its memory where it was?
        ld b,a
        ld a,(dirbuf+LB_TAG)
        ld c,a
        call area_probe
        ret c
        ld hl,lc_area
        cp (hl)
        ret nz
        call lc_zero                    ; its variables in the code: zeroes, as the file has them
        jp c,lc_drop                    ; (no list where one must be: not used, and not kept)
        ld bc,(LD_PEND << 8) | LD_KEPT
        call lc_own
        ld hl,(pages_free)              ; (in use again)
        or a
        sbc hl,de
        ld (pages_free),hl
        ld a,3
        ld (lc_st),a
        call lc_get
        ld a,(lc_area)
        ld (dirbuf+LB_AREA),a
        ld hl,lc_prog
        ld de,dirbuf+LB_PROG
        ld bc,PG_SIZE
        ldir
        call lc_put
        ld hl,6
        add hl,sp
        ld (hl),(ld_go.nend+2) & #FF
        inc hl
        ld (hl),(ld_go.nend+2) >> 8
        ret
; another program: the kept one stays for its next start, unless the loader's table of runs
; is nearly full (it does not ask the allocator then, and lc_press would not hear of it)
.other  ld hl,ld_tab
        ld bc,LD_NRUN << 8              ; (C = 0: the free entries)
        ld de,4
.cnt    ld a,(hl)
        or a
        jr nz,.used
        inc c
.used   add hl,de
        djnz .cnt
        ld a,c
        cp LX_MAXSEG
        ret nc
        jp lc_drop

; lc_zero - the variables that the kept program's library has in the code: zeroes again. Their
; places are listed in the last bytes of part 0 (tools/mklx.py, link): part, offset, length for
; each, then how many. CF=1: that is no such list
lc_zero:
        ld hl,(lc_len0)
        ld de,-126
        add hl,de                       ; the last 126 bytes of part 0: to dirbuf
        ccf
        ret c
        ld a,(lc_pg0)
        add a,h
        ld e,l
        ld l,a
        ld a,(lc_pg0+1)
        ld h,a
        ld a,e
        ld de,dirbuf
        ld bc,126
        call far_rd
        ld hl,dirbuf+128                ; and 128 zeroes behind them
        ld de,dirbuf+129
        ld bc,127
        ld (hl),b
        ldir
        ld a,(dirbuf+125)
        cp LC_MAXV+1
        ccf
        ret c
        or a
        ret z
        ld b,a
        ld c,a
        add a,a
        add a,a
        add a,c
        neg
        add a,125
        ld l,a
        ld h,dirbuf >> 8                ; HL = the first place of the list
.next   push bc
        ld a,(hl)                       ; the part: the run to look for,
        inc hl
        inc a
        ld (lc_n),a
        ld e,(hl)
        inc hl
        ld d,(hl)                       ; where in it,
        inc hl
        ld c,(hl)
        inc hl
        ld a,(hl)                       ; how many bytes (128 at most)
        inc hl
        or a
        jr nz,.bad
        ld a,c
        dec a
        cp 128
        jr nc,.bad
        push hl
        ld hl,ld_tab-4
        ld b,LD_NRUN
.run    inc hl
        inc hl
        inc hl
        inc hl
        ld a,(hl)
        cp LD_KEPT
        jr nz,.no
        ld a,(lc_n)
        dec a
        ld (lc_n),a
        jr z,.found
.no     djnz .run
        pop hl
.bad    pop bc
        scf
        ret
.found  inc hl
        ld b,(hl)                       ; its first page,
        inc hl
        ld a,(hl)                       ; its bank,
        inc hl
        ld h,(hl)                       ; its pages
        ld l,a
        ld a,d
        cp h
        jr nc,.out                      ; (a place outside the part)
        add a,b
        ld h,l
        ld l,a                          ; HL = the page of the place
        ld a,e
        ld b,0
        ld de,dirbuf+128
        call far_wr
        pop hl
        pop bc
        djnz .next
        or a
        ret
.out    pop hl
        jr .bad

; lc_poked - a debugger writes into the code of the process pt_slot (k1/trace.asm, ptr_poke): if
; that is the program that would be kept, it will not be. Keeps all but A
lc_poked:
        push hl
        ld hl,lc_who
        ld a,(pt_slot)
        inc a
        cp (hl)
        jr nz,.not
        ld hl,lc_st
        ld a,(hl)
        dec a
        jr nz,.not
        ld (hl),a
.not    pop hl
        ret
        print "keep.asm bytes: ",$-lc_st
