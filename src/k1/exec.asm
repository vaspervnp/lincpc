;=============================================================================
; LinCPC kernel bank 1 - programs from files
;
; Besides the programs of the system image (/bin, /sbin), exec and spawn run
; an executable file of the RAM file system. Its format, "LX", version 2:
;
;   +0   "LX", 2     magic and version
;   +3   pages       256 byte pages of private memory, stack included (2-48)
;   +4   parts       how many parts the code is in (1-8)
;   +5   0
;   +6   entry       where it starts, as an offset into part 0
;   +8   far         offset in part 0 of its far call records
;   +10  nfar        and how many there are
;   +12  4 bytes     0
;   +16  the parts, one after the other. Each is
;          size      bytes of code and constant data that follow
;          bss       bytes of memory behind them that start as zero
;          nrel      length of the first relocation table
;          ndrel     length of the second
;        then the bytes, assembled for address 0, and the two tables.
;
; Every part goes to a run of pool pages in a bank of its own, so each can
; be as large as a bank (62 pages) and only one of them is in the window at
; a time; part 0 is there when the program starts. The first table names
; the 16 bit words of the part that hold addresses inside it: the load
; address is added to them. The second names the words that hold addresses
; of the program's private memory, which every part sees at the same place:
; the address IY has when the program starts is added to those. A table is
; a string of bytes, one per word: the distance from the end of the word
; before it (from the start, for the first), and 255 for "255 further, and
; no word yet".
;
; Private memory is where a program in several parts keeps what all of them
; use, and its first four bytes belong to the calls between parts: the
; pointer and the limit of the far stack (see ufar in low/core.asm). A far
; call record is 4 bytes, RST #20, the offset of a routine and the number
; of the part it is in; the loader turns the last two into the address and
; the bank. The program keeps the records wherever all its parts can reach
; them, as a rule in its data, which part 0 carries behind its code and
; copies to private memory when it starts.
;
; Version 1 is one part without the second table: at +4 its size, +6 entry,
; +8 the number of relocations, +10 bss, and its table holds the offsets of
; the words as 16 bit numbers.
;
; The program starts like a built-in one: HL = argument string, IY =
; private memory, a RET exits with A as the status. It talks to the kernel
; with RST #08 (and RST #20) only: addresses inside the kernel are not part
; of the interface. The file's setuid and setgid bits are not honoured. The
; pages are freed when the process exits or execs something else.
;
; There is no memory protection on this CPU, so a program in a file can do
; anything. Besides the x bit that every program needs, the owner of the
; file therefore decides who may start it: root starts any executable file;
; another user starts a file that belongs to root (a program root installed,
; in /usr/bin, say) or one of his own - and neither if group or others can
; write it, because then it is anybody's code. chown and chmod are what
; hands a program to a user or takes it away.
;
; tools/mklx.py makes such a file from a program assembled at several
; origins.
;=============================================================================
PG_LOADED       equ #FF                 ; program "index" of what ld_load loaded
LX_MAXPG        equ 96              ; of the 127 pages with a RAM expansion
LX_MAXSEG       equ 8
LD_PEND         equ #FF                 ; owner of what ld_load just loaded

; ld_load - namei found a file on the RAM file system: load it.
; out: A = PG_LOADED (prog_ptr gives ld_prog). CF=1 A=errno
ld_load:
        xor a
        ld (ld_m4),a
        ld hl,(n_ino)
        call ld_check
        ret c
ld_go:  call ld_abort
        xor a
        ld (ld_cut),a
        ld hl,0
        ld (rw_pos),hl
        ld (ld_nfar),hl
        ld bc,16
        call .read
        jp nz,.noexec
        ld hl,(dirbuf)
        ld de,#584C                     ; "LX"
        or a
        sbc hl,de
        jp nz,.noexec
        ld a,(dirbuf+3)
        cp 2
        jp c,.noexec
        cp LX_MAXPG+1
        jp nc,.noexec
        ld (ld_prog+PG_PAGES),a
        ld b,a                          ; where its private memory will be:
        ld a,(ld_tag)                   ; addresses in the code depend on it
        ld c,a
        call area_probe
        jr nc,.room
        ld a,ENOMEM
        ret
.room   ld (ld_area),a
        add a,HIGH_BASE >> 8
        ld h,a
        ld l,U_USER
        ld (ld_dbase),hl
        ld hl,(dirbuf+6)
        ld (ld_entry),hl
        xor a
        ld (ld_seg),a
        ld a,(dirbuf+2)
        ld (ld_ver),a
        dec a
        jr z,.v1
        dec a
        jp nz,.noexec
        ld a,(dirbuf+4)
        or a
        jp z,.noexec
        cp LX_MAXSEG+1
        jp nc,.noexec
        ld (ld_nseg),a
        ld hl,(dirbuf+8)
        ld (ld_far),hl
        ld hl,(dirbuf+10)
        ld (ld_nfar),hl
        ld a,(dirbuf+5)
        ld (ld_cut),a
.part   ld a,(ld_cut)                   ; ---- the next part: a program of
        or a                            ; more than 64K has its last ones in
        jr z,.here                      ; a second file
        ld hl,ld_seg
        cp (hl)
        jr nz,.here
        call ld_second
        jp c,.bad
.here   ld bc,8                         ; what the part is
        call .read
        jp nz,.bad
        ld hl,dirbuf
        ld de,ld_size
        ld bc,8
        ldir
        jr .have
.v1     ld a,1                          ; one part, and the header says it all
        ld (ld_nseg),a
        ld hl,(dirbuf+4)
        ld (ld_size),hl
        ld hl,(dirbuf+10)
        ld (ld_bss),hl
        ld hl,(dirbuf+8)
        ld (ld_nrel),hl
.have   ld hl,(ld_size)                 ; pages for the code and what follows it
        ld de,(ld_bss)
        add hl,de
        jp c,.bad
        ld (ld_len),hl
        ld a,h
        or l
        jp z,.bad
        ld de,255
        add hl,de
        jp c,.bad
        ld a,h
        cp 63
        jp nc,.bad
        ld b,a
        call ld_run
        jr nc,.mem
        call ld_abort
        ld a,ENOMEM
        scf
        ret
.mem    ld (ld_dst),hl
        ld a,l
        add a,WIN_BASE >> 8
        ld (ld_base+1),a
        ld c,a
        xor a
        ld (ld_base),a
        ld (ld_off),a
        ld a,(ld_seg)
        or a
        jr nz,.notfirst
        ld (ld_pg0),hl
        ld de,(ld_len)
        ld (ld_len0),de
.notfirst
        ld l,h
        ld h,0
        ld de,bank_tab
        add hl,de
        ld a,(hl)
        ld (ld_bank),a
        ld b,a
        ld a,(ld_seg)                   ; where the part is, for the far records
        add a,a
        ld e,a
        ld d,0
        ld hl,ld_segs
        add hl,de
        ld (hl),c
        inc hl
        ld (hl),b
.code   ld hl,(ld_size)                 ; ---- its bytes, 256 at a time
        ld a,h
        or l
        jr z,.relocs
        ld bc,256
        ld a,h
        or a
        jr nz,.c1
        ld b,a
        ld c,l
.c1     ld a,(rw_pos)                   ; to the end of the file's page at most: the
        neg                             ; reads after it then take a page each, not
        jr z,.c3                        ; the halves of two
        ld e,a
        ld a,b
        or a
        jr nz,.c2
        ld a,e
        cp c
        jr nc,.c3
.c2     ld b,0
        ld c,e
.c3     or a
        sbc hl,bc
        ld (ld_size),hl
        push bc
        ex de,hl                        ; DE = what is left of the code after this piece
        ld hl,m4_ok                     ; From the SD card, where m4_pgput is (a RAM expansion):
        ld a,(ld_m4)                    ; the board's read brings this piece and all that is left,
        and (hl)                        ; straight into the pages (m4f_read, k2/m4.asm; m4_code,
        ld (m4_pm),a                    ; k2/m4put.asm), and leaves m4_pm as it was
        call .read
        pop bc
        ld hl,m4_pm
        ld a,(hl)
        ld (hl),0
        jp nz,.bad                      ; the file is shorter than it says
        or a
        jr nz,.relocs
        ld hl,(ld_dst)
        ld a,(ld_off)
        ld de,dirbuf
        push bc
        call far_wr
        pop bc
        ld hl,(ld_off)                  ; (the place and, behind it, the page: one number)
        add hl,bc
        ld (ld_off),hl
        jr .code
.relocs ld hl,(ld_base)                 ; ---- the addresses inside the part
        ld (ld_add),hl
        ld a,(ld_ver)
        dec a
        jr z,.words
        call .table
        jp c,.bad
        ld hl,(ld_nreld)                ; ---- and those of private memory
        ld (ld_nrel),hl
        ld hl,(ld_dbase)
        ld (ld_add),hl
        call .table
        jp c,.bad
        ld hl,ld_seg
        inc (hl)
        ld a,(ld_nseg)
        cp (hl)
        jp nz,.part
        jr .fars
.words  ld hl,(ld_nrel)                 ; version 1: a table of offsets
        ld a,h
        or l
        jr z,.fars
        ld bc,256
        ld a,h
        or a
        jr nz,.w1
        ld a,l
        cp 128
        jr nc,.w1
        add a,a
        ld c,a
        ld b,0
.w1     push bc
        call .read
        pop bc
        jp nz,.bad
        srl b
        rr c
        ld b,c
        ld e,c
        ld d,0
        ld hl,(ld_nrel)
        or a
        sbc hl,de
        ld (ld_nrel),hl
        ld hl,dirbuf
.w2     ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        push hl
        push bc
        call .fixw
        pop bc
        pop hl
        jp c,.bad
        djnz .w2
        jr .words
.fars   ld hl,(ld_nfar)                 ; ---- the far call records: they
        ld a,h                          ; must all lie in part 0
        or l
        jr z,.done
        ld a,h
        and #C0
        jp nz,.bad
        add hl,hl
        add hl,hl
        ld de,(ld_far)
        add hl,de
        jp c,.bad
        ex de,hl
        ld hl,(ld_len0)
        or a
        sbc hl,de
        jp c,.bad
.far    ld hl,(ld_nfar)
        ld a,h
        or l
        jr z,.done
        dec hl
        ld (ld_nfar),hl
        ld de,(ld_far)
        ld hl,(ld_pg0)
        ld a,l
        add a,d
        ld l,a
        ld a,e
        push hl
        push af
        ld de,dirbuf
        ld bc,4
        call far_rd
        ld a,(dirbuf+3)                 ; the part the routine is in
        ld hl,ld_nseg
        cp (hl)
        jp nc,.badf
        add a,a
        ld e,a
        ld d,0
        ld hl,ld_segs
        add hl,de
        ld a,(dirbuf+2)
        add a,(hl)
        ld (dirbuf+2),a                 ; its address
        inc hl
        ld a,(hl)
        ld (dirbuf+3),a                 ; and its bank
        pop af
        pop hl
        ld de,dirbuf
        ld bc,4
        call far_wr
        ld hl,(ld_far)
        ld de,4
        add hl,de
        ld (ld_far),hl
        jr .far
.done   ld hl,(ld_len0)                 ; ---- its entry, as if of the table
        dec hl
        ld de,(ld_entry)
        or a
        sbc hl,de
        jr c,.bad
        ld a,(ld_segs+1)
        ld (ld_prog+PG_BANK),a
        ld a,(ld_segs)
        add a,d
        ld d,a
        ld (ld_prog+PG_ENTRY),de
        ld hl,(ld_mode)
        ld a,h
        and #F3                         ; neither setuid nor setgid
        ld h,a
        ld (ld_prog+PG_MODE),hl
        ld hl,kabs                      ; the name: the last part of the path
        ld d,h
        ld e,l
.nm     ld a,(hl)
        inc hl
        or a
        jr z,.nmend
        cp '/'
        jr nz,.nm
        ld d,h
        ld e,l
        jr .nm
.nmend  ld hl,ld_prog
        ld b,8
.nc     ld a,(de)
        ld (hl),a
        inc hl
        or a
        jr z,.npad
        inc de
        djnz .nc
        jr .nend
.npad   dec b
        jr z,.nend
.np     ld (hl),0
        inc hl
        djnz .np
.nend   ld (hl),0
        ld a,PG_LOADED
        or a
        ret
.badf   pop af
        pop hl
.bad    call ld_abort
.noexec ld a,ENOEXEC
        scf
        ret
; BC bytes of the file, from where the last read ended, to dirbuf.
; NZ if there are not that many
.read   ld (rw_len),bc
        push bc
        ld a,(ld_m4)                    ; from the SD card
        or a
        jr z,.rram
        dec a
        ld hl,dirbuf
        FARCALL m4f_read
        ld (rw_cnt),bc
        jr .rhave
.rram   ld hl,dirbuf
        ld (rw_buf),hl
        ld hl,(ld_ino)
        ld (rw_ino),hl
        ld a,1                          ; (dirbuf is the kernel's: straight into it)
        ld (rf_kern),a
        call rf_read
        xor a
        ld (rf_kern),a
.rhave  pop bc
        ld hl,(rw_cnt)
        or a
        sbc hl,bc
        ret
; a relocation table of (ld_nrel) bytes: add (ld_add) to the words it names.
; CF=1: the file ends before it does, or a word lies outside the part
.table  ld hl,(ld_base)                 ; (ld_p: the address in the window)
        ld (ld_p),hl
        ld de,(ld_len)
        add hl,de
        dec hl
        ld (fx_lim),hl                  ; a word starts below this
        ld a,h
        ld (ld_fixn+FIXN_LIM),a
.t1     ld hl,(ld_nrel)
        ld a,h
        or l
        ret z
        ld bc,256
        ld a,h
        or a
        jr nz,.t2
        ld b,a
        ld c,l
.t2     or a
        sbc hl,bc
        ld (ld_nrel),hl
        push bc
        call .read
        pop bc
        jr nz,.terr
        ld b,c                          ; (256: 0)
        ld ix,dirbuf
        ld hl,(ld_p)
        ld de,(ld_add)
        ld a,(ld_bank)
        call ld_fixn                    ; (LOW; u2/lowx.asm) the part's bank mapped once
        ld (ld_p),hl
        jr nc,.t1
.terr   scf
        ret
; add (ld_add) to the word at offset DE of the part. CF=1: it is not in it
.fixw   ld hl,(ld_len)
        dec hl
        or a
        sbc hl,de
        jr c,.f1
        jr z,.f1
        ld hl,#FF00                     ; (through ld_fixn, as a table of one byte, 0: LOW has no
        ld (fx_lim),hl                  ; room for a routine of version 1's own; that byte is
        ld ix,fx_lim                    ; fx_lim's first, and no word starts as high as #FF00)
        ld a,h
        ld (ld_fixn+FIXN_LIM),a
        ld hl,(ld_base)
        add hl,de
        ld de,(ld_add)
        ld b,1
        ld a,(ld_bank)
        jp ld_fixn
.f1     scf
        ret

; ld_run - B pages in one bank for the program that is being loaded: those
; the file does not fill (ld_size) filled with zeroes.
; out: HL = the first; CF=1 if there is no room
ld_run: ld hl,ld_tab
        ld c,LD_NRUN
.find   ld a,(hl)
        or a
        jr z,.got
        inc hl
        inc hl
        inc hl
        inc hl
        dec c
        jr nz,.find
        scf
        ret
.got    push hl
        push bc
        call pg_alloc_run
        pop bc
        pop de
        ret c
        ex de,hl
        ld (hl),LD_PEND
        inc hl
        ld (hl),e
        inc hl
        ld (hl),d
        inc hl
        ld (hl),b
        ex de,hl
        push hl
        ld a,(ld_size+1)                ; (whole pages of code: not these)
        ld c,a
        add a,l
        ld l,a
        ld a,b
        sub c
        jr z,.zend
        ld b,a
.zero   push bc
        push hl
        call pg_zero
        pop hl
        pop bc
        inc l
        djnz .zero
.zend   pop hl
        or a
        ret

; ld_check - HL = the inode of a file with machine code: may the caller
; start it? out: ld_ino = the inode. CF=1 A=errno
ld_check:
        ld (ld_ino),hl
        call iget
        ld a,(ino+I_MODE+1)
        and #F0
        cp S_IFREG >> 8
        ld a,ENOEXEC
        scf
        ret nz
        ld a,1
        call iperm
        ret c
        ld hl,(ino+I_MODE)
        ld de,(ino+I_UID)
ld_trust:                               ; HL = mode, DE = owner
        ld (ld_mode),hl
        call is_root                    ; machine code has the run of the
        jr z,.trusted                   ; machine, so besides root's own files
        ld a,l                          ; a user starts only his: never one
        and #12                         ; that group or others can write,
        jr nz,.denied
        ld a,d
        or e
        jr z,.trusted                   ; installed by root,
        push ix
        ld ix,(cur_proc)
        ld l,(ix+P_EUID)
        ld h,(ix+P_EUID+1)
        pop ix
        sbc hl,de
        jr z,.trusted                   ; or the caller's own
.denied ld a,EACCES
        scf
        ret
.trusted
        or a
        ret
; ld_second - the parts that are left are in a second file: the one beside
; the program that has its name with ".1" behind it (namei left the directory
; and the name). It is read from its beginning. CF=1: there is no such file,
; or it may not be started
ld_second:
        ld a,(ld_m4)
        or a
        jr nz,.card
        ld hl,(n_name)
        ld de,ld_cont
        ld b,12
.name   ld a,(hl)
        or a
        jr z,.end
        ld (de),a
        inc hl
        inc de
        djnz .name
.end    ex de,hl
        ld (hl),'.'
        inc hl
        ld (hl),'1'
        inc hl
        ld (hl),0
        ld hl,(n_dir)
        ld de,ld_cont
        call dir_lookup
        ret c
        call ld_check
        ret c
        ld hl,0
        ld (rw_pos),hl
        ret
.card   dec a                           ; on the SD card: that file instead
        FARCALL m4f_close
        ld hl,(n_rest)
        FARCALL m4_open1
        ret c
        inc a
        ld (ld_m4),a
        ret

; ld_card - namei found a file on the SD card: load it as ld_load does,
; through the board. Its owner and mode come from PERM.SAV (k2/perm.asm).
ld_card:
        ld hl,(n_rest)
        FARCALL m4_xopen                ; A = handle, statbuf = owner and mode
        ret c
        inc a
        ld (ld_m4),a
        ld a,1
        call st_perm                    ; may the caller execute it?
        jr c,.out
        ld hl,(statbuf+ST_MODE)
        ld de,(statbuf+ST_UID)
        call ld_trust
        call nc,ld_go
.out    push af
        ld a,(ld_m4)
        dec a
        FARCALL m4f_close
        pop af
        ret

; ld_tab holds the runs of pages of every loaded program: owner (process
; slot + 1, LD_PEND while ld_load's work has not been started, 0 = unused
; entry), first page, pages.
; ld_abort - what ld_load loaded was not started: free it
ld_abort:
        ld bc,LD_PEND
        jr ld_own
; ld_take - A = process slot: the program just loaded, if any, is its own now
ld_take:
        inc a
        ld b,a
        ld c,LD_PEND
        jr ld_own
; ld_free - A = process slot: free the pages of the program it loaded
ld_free:
        inc a
        ld c,a
        ld b,0
; ld_own - the runs that belong to C: give them to B, or free them if B = 0
ld_own: ld hl,ld_tab
        ld a,LD_NRUN
.loop   push af
        ld a,(hl)
        cp c
        jr nz,.next
        ld (hl),b
        ld a,b
        or a
        jr nz,.next
        push hl
        push bc
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld b,(hl)
        ex de,hl
.free   push bc
        push hl
        call pg_free
        pop hl
        pop bc
        inc l
        djnz .free
        pop bc
        pop hl
.next   inc hl
        inc hl
        inc hl
        inc hl
        pop af
        dec a
        jr nz,.loop
        ret

; ld_chk - E = first page of the area a process got. NZ if the program that
; ld_load loaded was relocated for another place (nothing runs between the
; two, so it does not happen; if it ever did, the program must not start)
ld_chk: ld a,(sp_prog)
        cp PG_LOADED
        jr nz,.ok
        ld a,(ld_area)
        cp e
        ret
.ok     xor a
        ret
