;=============================================================================
; LinCPC kernel bank 1 - VFS: path resolution, mounts, permissions, and the
; ramfs that carries the root tree (/ /etc /home /var /root /tmp ...)
;
; ramfs: inodes of 16 bytes in an inode table, file data and directories in
; 256 byte pages chained through the bank page tables, 16 byte directory
; entries (14 character name + inode number).
;=============================================================================

M_INO           equ 0           ; inode the file system is mounted on (0 free)
M_FS            equ 2
M_FLAGS         equ 3           ; bit 0 read-only
M_ROOT          equ 4           ; ramfs: root inode, binfs: 0 /bin, 1 /sbin
M_UID           equ 6           ; owner shown for m4fs files
M_GID           equ 8
M_PATH          equ 10          ; mount point, for mount/df (22 bytes)
M_SIZE          equ 32


;-----------------------------------------------------------------------------
; path_abs - HL = path (kernel memory) -> kabs = absolute, normalised path
; ("." and ".." resolved against the caller's cwd, no trailing slash).
; out: CF=1 A=ENAMETOOLONG
;-----------------------------------------------------------------------------
path_abs:
        xor a
        ld (pa_ovf),a
        ld de,kabs
        ld a,(hl)
        cp '/'
        jr z,.comp
        push hl                         ; relative: start from the cwd
        push ix
        ld ix,(cur_proc)
        call area_base
        pop ix
        inc hl
        ld a,(hl)
        dec hl
        or a
        jr z,.cwdroot
.cwd    ld a,(hl)
        or a
        jr z,.cwdroot
        ld (de),a
        inc hl
        inc de
        jr .cwd
.cwdroot
        pop hl
.comp   ld a,(hl)
        or a
        jr z,.done
        cp '/'
        jr nz,.c1
        inc hl
        jr .comp
.c1     cp '.'
        jr nz,.name
        inc hl
        ld a,(hl)
        or a
        jr z,.comp                      ; "."
        cp '/'
        jr z,.comp
        cp '.'
        jr nz,.dot1
        inc hl
        ld a,(hl)
        or a
        jr z,.up                        ; ".."
        cp '/'
        jr z,.up
        dec hl
.dot1   dec hl
.name   ld a,'/'
        call .put
.nl     ld a,(hl)
        or a
        jr z,.comp
        cp '/'
        jr z,.comp
        call .put
        inc hl
        jr .nl
.up     push hl
        ld hl,kabs
        or a
        sbc hl,de
        jr z,.upd
.ul     dec de
        ld a,(de)
        cp '/'
        jr nz,.ul
.upd    pop hl
        jr .comp
.done   ld hl,kabs
        or a
        sbc hl,de
        jr nz,.term
        ld a,'/'
        ld (de),a
        inc de
.term   xor a
        ld (de),a
        ld a,(pa_ovf)
        or a
        ret z
        ld a,ENAMETOOLONG
        scf
        ret
.put    push hl
        ld hl,kabs+PATHMAX-2
        or a
        sbc hl,de
        pop hl
        jr c,.ovf
        ld (de),a
        inc de
        ret
.ovf    ld a,1
        ld (pa_ovf),a
        ret

;-----------------------------------------------------------------------------
; namei - resolve kabs.
; out: CF=0: n_fs = FS_RAMFS and n_ino = inode, or n_fs = special file
;            system with n_mnt/n_mroot and n_rest = path inside it
;      CF=1: A = errno. For ENOENT, n_last = 1 means only the last component
;            is missing: n_dir / n_name then describe where to create it.
; Every directory on the way is checked for search permission.
;-----------------------------------------------------------------------------
namei:
        xor a
        ld (n_last),a
        ld a,FS_RAMFS
        ld (n_fs),a
        ld hl,1
        ld (nm_cur),hl
        ld hl,kabs+1
.loop   ld (nm_p),hl
        ld a,(hl)
        or a
        jr z,.done
        ld hl,(nm_cur)
        call iget
        ld a,(ino+I_MODE+1)
        and #F0
        cp S_IFDIR >> 8
        jr nz,.notdir
        ld a,1
        call iperm
        ret c
        ld hl,(nm_cur)
        ld (n_dir),hl
        ld hl,(nm_p)
        ld (n_name),hl
.skip   ld a,(hl)
        or a
        jr z,.lastc
        cp '/'
        jr z,.more
        inc hl
        jr .skip
.lastc  ld a,1
        jr .lk
.more   inc hl
        xor a
.lk     ld (n_last),a
        ld (nm_next),hl
        ld hl,(nm_cur)
        ld de,(n_name)
        call dir_lookup
        jr c,.enoent
        ld (nm_cur),hl
        call mnt_find                   ; IY = mount entry if mounted
        jr c,.plain
        ld a,(iy+M_FS)
        cp FS_RAMFS
        jr nz,.special
        ld l,(iy+M_ROOT)
        ld h,(iy+M_ROOT+1)
        ld (nm_cur),hl
.plain  ld hl,(nm_next)
        jr .loop
.special
        ld (n_fs),a
        ld (n_mnt),iy
        ld l,(iy+M_ROOT)
        ld h,(iy+M_ROOT+1)
        ld (n_mroot),hl
        ld hl,(nm_next)
        ld (n_rest),hl
        or a
        ret
.done   ld hl,(nm_cur)
        ld (n_ino),hl
        or a
        ret
.enoent ld hl,0
        ld (n_ino),hl
        ld a,ENOENT
        scf
        ret
.notdir ld a,ENOTDIR
        scf
        ret

; mnt_find - HL = inode -> IY = mount entry covering it. CF=1 if none.
mnt_find:
        ld iy,mounts
        ld b,NMOUNT
        ld de,M_SIZE
.loop   ld a,(iy+M_INO)
        cp l
        jr nz,.next
        ld a,(iy+M_INO+1)
        cp h
        jr nz,.next
        or l
        ret nz                          ; found (inode <> 0), CF = 0
.next   add iy,de
        djnz .loop
        scf
        ret

;-----------------------------------------------------------------------------
; permissions
;-----------------------------------------------------------------------------
; iperm - check the loaded inode for access A (4 read, 2 write, 1 execute)
iperm:
        ld hl,(ino+I_UID)
        ld (pc_uid),hl
        ld hl,(ino+I_GID)
        ld (pc_gid),hl
        ld de,(ino+I_MODE)
; perm_check - DE = mode bits, pc_uid/pc_gid = owner, A = wanted access.
; The effective uid/gid and supplementary groups of the caller decide.
; out: CF=1 A=EACCES when denied. Preserves IX, IY.
perm_check:
        push ix
        ld c,a
        ld ix,(cur_proc)
        ld a,(ix+P_EUID)
        or (ix+P_EUID+1)
        jr nz,.user
        bit 0,c                         ; root: all but executing a file
        jr z,.ok                        ; that nobody may execute
        ld a,d
        and S_IFDIR >> 8
        jr nz,.ok
        ld a,e
        and #49
        jr nz,.ok
        jr .deny
.user   ld hl,(pc_uid)
        ld a,(ix+P_EUID)
        cp l
        jr nz,.grp
        ld a,(ix+P_EUID+1)
        cp h
        jr nz,.grp
        ld a,e                          ; owner class: bits 8-6
        rlca
        rlca
        and 3
        ld b,a
        ld a,d
        and 1
        rlca
        rlca
        or b
        jr .test
.grp    ld hl,(pc_gid)
        call in_group
        ld a,e
        jr nz,.other
        rrca                            ; group class: bits 5-3
        rrca
        rrca
.other  and 7
.test   and c
        cp c
        jr nz,.deny
.ok     pop ix
        or a
        ret
.deny   pop ix
        ld a,EACCES
        scf
        ret

; in_group - HL = gid: Z if it is the caller's effective or a supplementary
; group (IX = current process). Preserves DE, C.
in_group:
        ld a,(ix+P_EGID)
        cp l
        jr nz,.sup
        ld a,(ix+P_EGID+1)
        cp h
        ret z
.sup    push ix
        ld b,4
.loop   ld a,(ix+P_GROUPS)
        cp l
        jr nz,.next
        ld a,(ix+P_GROUPS+1)
        cp h
        jr z,.yes
.next   inc ix
        inc ix
        djnz .loop
        pop ix
        or 1
        ret
.yes    pop ix
        xor a
        ret

; is_owner - Z if the caller is root or owns the loaded inode
is_owner:
        call is_root
        ret z
        push ix
        ld ix,(cur_proc)
        ld hl,(ino+I_UID)
        ld a,(ix+P_EUID)
        cp l
        jr nz,.no
        ld a,(ix+P_EUID+1)
        cp h
.no     pop ix
        ret

;-----------------------------------------------------------------------------
; inodes
;-----------------------------------------------------------------------------
; The inode table is a page for each 16 inodes (itab_pgs), taken when the first inode of the 16 is
; (ialloc): until then they are free, and read as 0. A plain 6128 needs only 3 of the 6 pages.
; ifree gives a page back when the last of its 16 inodes is freed.
; ino_slot - HL = inode number -> HL -> its page's word in itab_pgs, C = its offset in the page
ino_slot:
        ld a,l
        and 15
        rlca
        rlca
        rlca
        rlca
        ld c,a
        ld a,l
        rrca
        rrca
        rrca
        and #1E                         ; (n >> 4) * 2
        ld l,a
        ld h,0
        push de
        ld de,itab_pgs
        add hl,de
        pop de
        ret
; ino_loc - HL = inode number -> HL = page id (0: not taken yet), A = offset
ino_loc:
        call ino_slot
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a
        ld a,c
        ret
; ino_page - HL = inode number: its page, taken and cleared if it is not there. CF=1 A=ENOSPC
ino_page:
        call ino_slot
        ld a,(hl)
        inc hl
        or (hl)
        ret nz
        push hl
        ld b,1                          ; a run of one: from the bottom, as the table of 6 pages was,
        call pg_alloc_run               ; not from the top of the last bank, where a page of it would
        jr c,.full                      ; keep a bank from ever being wholly free (csc's parts need them)
        push hl
        call pg_zero
        pop de
        pop hl
        ld (hl),d
        dec hl
        ld (hl),e
        or a
        ret
.full   pop hl
        ld a,ENOSPC
        ret
; ino_rd - as far_rd (BC bytes from page HL at A to DE), but an inode in a page not
; taken yet reads as 0
ino_rd: inc h
        dec h
        jr nz,.rd
        inc l
        dec l
        jr z,.zero
.rd     jp far_rd
.zero   xor a
.z      ld (de),a
        inc de
        dec c
        jr nz,.z
        ret
iget:   ld (ino_n),hl
        call ino_loc
        ld de,ino
        ld bc,I_SIZEOF
        jr ino_rd
iput:   ld a,1
        ld (fs_dirty),a                 ; something to save (see fs_save)
        ld hl,(ino_n)
        call ino_loc
        inc h                           ; (no page: the inode is free and stays free)
        dec h
        jr nz,.wr
        inc l
        dec l
        ret z
.wr     ld de,ino
        ld bc,I_SIZEOF
        jp far_wr

; ialloc - DE = mode -> HL = new inode (loaded, owned by the caller).
; CF=1 A=ENOSPC
ialloc:
        ld (ia_mode),de
        ld hl,2
.loop   push hl
        call iget
        pop hl
        ld a,(ino+I_MODE)
        ld b,a
        ld a,(ino+I_MODE+1)
        or b
        jr z,.got
        inc hl
        ld a,l
        cp NINODE
        jr c,.loop
        ld a,ENOSPC
        scf
        ret
.got    ld hl,(ino_n)
        call ino_page
        ret c
        ld hl,ino
        ld b,I_SIZEOF
.zero   ld (hl),0
        inc hl
        djnz .zero
        ld hl,(ia_mode)
        ld (ino+I_MODE),hl
        push ix
        ld ix,(cur_proc)
        ld l,(ix+P_EUID)
        ld h,(ix+P_EUID+1)
        ld (ino+I_UID),hl
        ld l,(ix+P_EGID)
        ld h,(ix+P_EGID+1)
        ld (ino+I_GID),hl
        pop ix
        ld a,1
        ld (ino+I_NLINK),a
        call istamp
        call iput
        ld hl,(ino_n)
        or a
        ret

; ifree - release the loaded inode and its data
ifree:
        call rp_flush
        ld hl,(ino+I_FIRST)
        call pg_free_chain
        ld hl,ino
        ld b,I_SIZEOF
.zero   ld (hl),0
        inc hl
        djnz .zero
        call iput
; The page goes back to the pool when none of its 16 inodes is used any more. Pages taken while
; the pool was full lie in the middle of it, and kept there for good they split the runs that
; large programs need (csc's code: 105K).
        ld hl,(ino_n)
        call ino_loc                    ; HL = the page (0: none)
        ld a,h
        or l
        ret z
        ld b,16
        xor a                           ; the offset of each inode's mode
.chk    push hl
        push bc
        push af
        ld de,ino                       ; (far_rd writes to LOW/HIGH only; ino is zeros now)
        ld bc,2
        call far_rd
        pop af
        pop bc
        ld hl,(ino+I_MODE)
        ld d,a
        ld a,h
        or l
        ld hl,0
        ld (ino+I_MODE),hl
        ld a,d
        pop hl
        ret nz                          ; an inode in use: the page stays
        add a,I_SIZEOF
        djnz .chk
        call pg_free
        ld hl,(ino_n)
        call ino_slot
        xor a
        ld (hl),a
        inc hl
        ld (hl),a
        ret

; fs_restamp - give every inode that has no time yet the current one.
; Called once, when the clock has been set: the root file system was
; unpacked before that. Files restored from the store keep their times.
fs_restamp:
        ld hl,1
.loop   push hl
        call iget
        ld hl,(ino+I_MODE)
        ld a,h
        or l
        jr z,.next
        ld hl,(ino+I_MTIME)
        ld a,h
        or l
        ld hl,(ino+I_MTIME+2)
        or h
        or l
        jr nz,.next
        call istamp
        call iput
.next   pop hl
        inc hl
        ld a,l
        cp NINODE
        jr c,.loop
        xor a
        ld (fs_dirty),a                 ; nothing has changed since boot
        ret

; istamp - set the modification time of the loaded inode to now.
; Stored FAT style: time = h<<11 | m<<5 | s/2, date = (y-1980)<<9 | m<<5 | d
istamp:
        ld a,(fs_nostamp)               ; unpacking: times come from the records
        or a
        ret nz
        ld a,(clk_sec)
        srl a
        ld b,a
        ld a,(clk_min)
        rrca
        rrca
        rrca
        ld c,a
        and #E0
        or b
        ld (ino+I_MTIME),a
        ld a,c
        and 7
        ld b,a
        ld a,(clk_hour)
        rlca
        rlca
        rlca
        or b
        ld (ino+I_MTIME+1),a
        ld a,(clk_month)
        rrca
        rrca
        rrca
        ld c,a
        and #E0
        ld b,a
        ld a,(clk_day)
        or b
        ld (ino+I_MTIME+2),a
        ld a,c
        and 1
        ld b,a
        ld hl,(clk_year)
        ld de,-1980
        add hl,de
        ld a,l
        add a,a
        or b
        ld (ino+I_MTIME+3),a
        ret

;-----------------------------------------------------------------------------
; directories
;-----------------------------------------------------------------------------
; dir_lookup - HL = directory inode, DE = name (ends at NUL or '/')
; out: CF=0 HL = inode of the entry (dl_page/dl_off locate it)
;      CF=1 not found; dl_hole/dl_hoff = a reusable slot (0 = none),
;      dl_last = last page of the directory, dl_used = live entries seen
dir_lookup:
        ld (dl_name),de
        call iget
        ld hl,0
        ld (dl_hole),hl
        ld (dl_last),hl
        xor a
        ld (dl_used),a
        ld hl,(ino+I_SIZE)
        ld (dl_left),hl
        ld hl,(ino+I_FIRST)
.page   ld a,h
        or l
        jr z,.nf
        ld a,h
        and l
        inc a
        jr z,.nf
        ld (dl_page),hl
        ld (dl_last),hl
        xor a
        ld de,dirbuf
        ld bc,256
        call far_rd
        ld hl,dirbuf
.ent    ld de,(dl_left)
        ld a,d
        or e
        jr z,.nf
        push hl
        ld de,14
        add hl,de
        ld a,(hl)
        inc hl
        or (hl)
        pop hl
        jr nz,.used
        ld de,(dl_hole)                 ; free slot: remember the first
        ld a,d
        or e
        jr nz,.adv
        ld de,(dl_page)
        ld (dl_hole),de
        ld a,l
        ld (dl_hoff),a
        jr .adv
.used   ld a,(dl_used)
        inc a
        ld (dl_used),a
        push hl
        ld de,(dl_name)
        call name_eq
        pop hl
        jr z,.found
.adv    push hl
        ld hl,(dl_left)
        ld de,-16
        add hl,de
        ld (dl_left),hl
        pop hl
        ld a,l
        add a,16
        ld l,a
        jr nz,.ent                      ; dirbuf is page aligned
        ld hl,(dl_page)
        call pg_next
        jr .page
.found  ld a,l
        ld (dl_off),a
        ld de,14
        add hl,de
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a
        or a
        ret
.nf     scf
        ret

; name_eq - HL = 14 byte entry name, DE = path component -> Z if equal
name_eq:
        ld b,14
.loop   ld a,(de)
        cp '/'
        jr nz,.c
        xor a
.c      cp (hl)
        ret nz
        or a
        ret z
        inc hl
        inc de
        djnz .loop
        ld a,(de)
        or a
        ret z
        cp '/'
        ret

; dir_add - HL = directory inode, DE = name, BC = inode of the new entry.
; CF=1 A=errno (EEXIST, ENOSPC, ENAMETOOLONG)
dir_add:
        ld (da_child),bc
        ld (da_dir),hl
        ld (da_name),de
        call dir_lookup
        jr c,.free
        ld a,EEXIST
        scf
        ret
.free   ld hl,dent
        ld b,16
.zero   ld (hl),0
        inc hl
        djnz .zero
        ld hl,(da_name)
        ld de,dent
        ld b,14
.copy   ld a,(hl)
        or a
        jr z,.named
        cp '/'
        jr z,.named
        ld (de),a
        inc hl
        inc de
        djnz .copy
        ld a,(hl)
        or a
        jr z,.named
        cp '/'
        jr z,.named
        ld a,ENAMETOOLONG
        scf
        ret
.named  ld hl,(da_child)
        ld (dent+14),hl
        ld hl,(da_dir)
        call iget
        ld hl,(dl_hole)
        ld a,h
        or l
        jr z,.append
        ld a,(dl_hoff)
        jr .write
.append ld a,(ino+I_SIZE)               ; room left in the last page?
        or a
        jr z,.newpage
        ld hl,(dl_last)
        jr .grow
.newpage
        call pg_alloc
        jr nc,.gotpage
        ld a,ENOSPC
        ret
.gotpage
        call pg_zero
        ex de,hl                        ; DE = new page
        ld hl,(dl_last)
        ld a,h
        or l
        jr nz,.link
        ld (ino+I_FIRST),de
        jr .linked
.link   call pg_link
.linked ex de,hl
.grow   push hl
        ld hl,(ino+I_SIZE)
        ld a,l
        ld de,16
        add hl,de
        ld (ino+I_SIZE),hl
        pop hl
.write  ld de,dent
        ld bc,16
        call far_wr
        call istamp
        call iput
        or a
        ret

; dir_remove - delete the entry found by the last successful dir_lookup
dir_remove:
        ld hl,dent
        ld b,16
.zero   ld (hl),0
        inc hl
        djnz .zero
        ld hl,(dl_page)
        ld a,(dl_off)
        ld de,dent
        ld bc,16
        jp far_wr

;-----------------------------------------------------------------------------
; file data.  rw_ino, rw_pos, rw_buf (user address), rw_len describe the
; transfer; rw_cnt returns the byte count.  These never sleep.
;-----------------------------------------------------------------------------
; rf_page - C = page index in the loaded inode's chain, B <> 0 to extend the
; chain when it is too short.  out: HL = page id, CF=1 if missing / no space
; The page found last is remembered for the RP_N files used most recently
; (rp_tab: inode, page, index), so reading or writing a file from start to
; end - or copying one to another - does not walk the chains again for every
; piece. rp_flush forgets everything when a chain is freed.
; Elements of the chain that are in the swap file are passed like the others;
; only the page that is wanted is brought back (sw_in).
RP_N            equ 4                   ; a power of two

rf_page:
        ld hl,(ino+I_FIRST)
        ld a,h
        or l
        jr nz,.start
        ld a,b
        or a
        scf
        ret z
        push bc
        call pg_alloc
        pop bc
        ret c
        ld (ino+I_FIRST),hl
.start  push bc
        push hl                         ; first page of the chain
        ld hl,rp_tab
        ld de,(ino_n)
        ld b,RP_N
.find   ld a,(hl)
        cp e
        jr nz,.nx
        inc hl
        ld a,(hl)
        dec hl
        cp d
        jr z,.found
.nx     ld a,l
        add a,5
        ld l,a
        jr nc,.nc
        inc h
.nc     djnz .find
        ld a,(rp_turn)                  ; a new file: it takes the next entry
        inc a
        and RP_N-1
        ld (rp_turn),a
        ld l,a
        add a,a
        add a,a
        add a,l
        ld l,a
        ld h,0
        ld bc,rp_tab
        add hl,bc
        ld (rp_ent),hl
        ld (hl),e
        inc hl
        ld (hl),d
        inc hl
        pop de                          ; the first page, index 0
        ld (hl),e
        inc hl
        ld (hl),d
        inc hl
        ld (hl),0
        ex de,hl
        pop bc
        xor a
        jr .from
.found  ld (rp_ent),hl
        inc hl
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)                       ; DE = the remembered page
        inc hl
        ld a,(hl)                       ; and its index
        pop hl                          ; HL = first page
        pop bc
        cp c
        jr z,.use
        jr c,.use
        xor a                           ; it lies behind the page wanted
        jr .from
.use    ex de,hl
.from   ld (rp_cur),a                   ; index of the page in HL
        cp c
        jr nz,.walk
        bit 7,l
        jr z,.walk
        push bc                         ; the page wanted is the first, and it
        ld de,0                         ; is in the swap file
        call sw_in
        pop bc
        ret c
        push hl
        ex de,hl
        ld hl,(rp_ent)
        inc hl
        inc hl
        ld (hl),e
        inc hl
        ld (hl),d
        pop hl
.walk   ld a,(rp_cur)
        cp c
        jr z,.done
        push bc
        push hl
        call pg_next
        pop de                          ; DE = current, HL = next
        pop bc
        jr nz,.next
        ld a,b
        or a
        scf
        ret z
        push bc
        push de
        ld (sw_pin),de                  ; the page we stand on stays
        call pg_alloc
        ld de,0
        ld (sw_pin),de
        pop de
        pop bc
        ret c
        ex de,hl
        call pg_link                    ; current -> new
        ex de,hl
.next   ld a,(rp_cur)
        inc a
        ld (rp_cur),a
        cp c
        jr nz,.walk                     ; only passing: swapped or not
        bit 7,l
        jr z,.walk
        push bc                         ; the page wanted is in the swap file
        call sw_in                      ; (DE = the element before it)
        pop bc
        ret c
        jr .walk
.done   ex de,hl
        ld hl,(rp_ent)
        inc hl
        inc hl
        ld (hl),e
        inc hl
        ld (hl),d
        inc hl
        ld (hl),c
        ex de,hl
        or a
        ret
rp_flush:
        push hl
        push bc
        ld hl,rp_tab
        ld b,RP_N*5
.zero   ld (hl),0
        inc hl
        djnz .zero
        pop bc
        pop hl
        ret

; rf_chunk - BC = min(rw_len, bytes to the end of the page, 128)
rf_chunk:
        ld a,(rw_pos)
        neg                             ; 256 - offset (0 means 256)
        ld c,a
        ld b,0
        or a
        jr nz,.lim
        ld c,128
.lim    ld a,c
        cp 129
        jr c,.len
        ld c,128
.len    ld hl,(rw_len)
        ld a,h
        or a
        ret nz
        ld a,l
        cp c
        ret nc
        ld c,a
        ret

; rf_advance - account for BC transferred bytes
rf_advance:
        ld hl,(rw_buf)
        add hl,bc
        ld (rw_buf),hl
        ld hl,(rw_pos)
        add hl,bc
        ld (rw_pos),hl
        ld hl,(rw_cnt)
        add hl,bc
        ld (rw_cnt),hl
        ld hl,(rw_len)
        or a
        sbc hl,bc
        ld (rw_len),hl
        ret

rf_read:
        ld hl,0
        ld (rw_cnt),hl
        ld hl,(rw_ino)
        call iget
        ld hl,(ino+I_SIZE)
        ld de,(rw_pos)
        or a
        sbc hl,de
        jr c,.none
        jr z,.none
        ex de,hl                        ; DE = bytes available
        ld hl,(rw_len)
        or a
        sbc hl,de
        jr c,.loop
        ld (rw_len),de
.loop   ld hl,(rw_len)
        ld a,h
        or l
        ret z
        ld a,(rw_pos+1)
        ld c,a
        ld b,0
        call rf_page
        jr c,.none
        push hl
        call rf_chunk
        pop hl
        push bc
        ld a,(rw_pos)
        ld de,kbuf
        call far_rd
        pop bc
        push bc
        ld hl,kbuf
        ld de,(rw_buf)
        call uto
        pop bc
        call rf_advance
        jr .loop
.none   or a
        ret

rf_write:
        ld hl,0
        ld (rw_cnt),hl
        ld hl,(rw_ino)
        call iget
        ld hl,(ino+I_SIZE)              ; no holes: clamp the position
        ld de,(rw_pos)
        or a
        sbc hl,de
        jr nc,.loop
        ld hl,(ino+I_SIZE)
        ld (rw_pos),hl
.loop   ld hl,(rw_len)
        ld a,h
        or l
        jr z,.done
        ld a,(rw_pos+1)
        ld c,a
        ld b,1
        call rf_page
        jr c,.full
        push hl
        call rf_chunk
        push bc
        ld hl,(rw_buf)
        ld de,kbuf
        call ufrom
        pop bc
        pop hl
        push bc
        ld a,(rw_pos)
        ld de,kbuf
        call far_wr
        pop bc
        call rf_advance
        jr .loop
.full   ld hl,(rw_cnt)
        ld a,h
        or l
        jr nz,.done
        call .done
        ld a,ENOSPC
        scf
        ret
.done   ld hl,(ino+I_SIZE)
        ld de,(rw_pos)
        or a
        sbc hl,de
        jr nc,.keep
        ld (ino+I_SIZE),de
.keep   call istamp
        call iput
        or a
        ret

; rf_trunc - empty the loaded inode
rf_trunc:
        call rp_flush
        ld hl,(ino+I_FIRST)
        call pg_free_chain
        ld hl,0
        ld (ino+I_FIRST),hl
        ld (ino+I_SIZE),hl
        call istamp
        jp iput

;-----------------------------------------------------------------------------
; path system calls on the ramfs tree
;-----------------------------------------------------------------------------
; lookup_user - HL = user path -> kabs resolved by namei
lookup_user:
        ld de,kpath1
        call ustr
        ret c
lookup_k:
        call path_abs
        ret c
        jp namei

; ramfs_only - CF=1 A=EROFS/EPERM unless the resolved node is on ramfs
ramfs_only:
        ld a,(n_fs)
        cp FS_RAMFS
        ret z
        ld a,EROFS
        scf
        ret

; chdir(HL = path)
sys_chdir:
        call lookup_user
        ret c
        ld a,(n_fs)
        cp FS_RAMFS
        jr nz,.special
        ld hl,(n_ino)
        call iget
        ld a,(ino+I_MODE+1)
        and #F0
        cp S_IFDIR >> 8
        jr nz,.notdir
        ld a,1
        call iperm
        ret c
.set    ld ix,(cur_proc)
        call area_base
        ex de,hl
        ld hl,kabs
        ld b,47
.copy   ld a,(hl)
        ld (de),a
        or a
        ret z
        inc hl
        inc de
        djnz .copy
        ld a,ENAMETOOLONG
        scf
        ret
.special
        call spec_isdir                 ; special file systems: directories only
        jr nc,.set
        ret
.notdir ld a,ENOTDIR
        scf
        ret

; mkdir(HL = path, DE = mode)
sys_mkdir:
        push de
        call lookup_user
        pop de
        jr nc,.exists
        cp ENOENT
        scf
        ret nz
        ld a,(n_last)
        or a
        ld a,ENOENT
        scf
        ret z
        ld a,d
        and #0F
        or S_IFDIR >> 8
        ld d,a
        call create_node
        ret c
        xor a
        ret
.exists ld a,(n_fs)
        cp FS_M4FS
        jr z,.m4
        ld a,EEXIST
        scf
        ret
.m4     ld a,2
        call m4_perm
        ret c
        ld hl,(n_rest)
        FARCALL m4fs_mkdir
        ret

; create_node - make an inode of mode DE (file type included, umask applied)
; in directory n_dir under the name n_name. out: HL = inode. CF=1 A=errno.
; A setgid directory passes its group on, as on Linux.
create_node:
        push de
        ld hl,(n_dir)
        call iget
        ld a,3
        call iperm                      ; write + search on the parent
        pop de
        ret c
        ld hl,(ino+I_GID)
        ld (cn_gid),hl
        ld a,(ino+I_MODE+1)
        ld (cn_pmode),a
        push ix
        ld ix,(cur_proc)
        ld a,(ix+P_UMASK)
        cpl
        and e
        ld e,a
        ld a,(ix+P_UMASK+1)
        cpl
        or #FE
        and d
        ld d,a
        pop ix
        call ialloc
        ret c
        ld a,(cn_pmode)
        and S_ISGID >> 8
        jr z,.nogid
        ld hl,(cn_gid)
        ld (ino+I_GID),hl
        call iput
.nogid  ld bc,(ino_n)
        push bc
        ld hl,(n_dir)
        ld de,(n_name)
        call dir_add
        pop hl
        ret nc
        push af                         ; could not link it: undo
        call iget
        call ifree
        pop af
        scf
        ret

; unlink(HL = path)
sys_unlink:
        call lookup_user
        ret c
        ld a,(n_fs)
        cp FS_CPMFS
        jr nz,.sd
        ld a,2
        call m4_perm
        ret c
        ld hl,(n_rest)
        FARCALL cpmfs_unlink
        ret
.sd     cp FS_M4FS
        jp nz,.ram
        ld a,2
        call m4_perm
        ret c
        ld hl,(n_rest)
        FARCALL m4fs_unlink
        ret
.ram    call ramfs_only
        ret c
        ld hl,(n_ino)
        call iget
        ld a,(ino+I_MODE+1)
        and #F0
        cp S_IFDIR >> 8
        ld a,EISDIR
        scf
        ret z
        call remove_check
        ret c
        call dir_remove
        ld hl,(n_ino)
        call iget
        call ifree
        xor a
        ret

; remove_check - may the caller remove the loaded inode from n_dir?
; Needs write+search on the directory; in a sticky directory (/tmp) only
; the owner of the file, the owner of the directory or root may.
remove_check:
        ld hl,(ino+I_UID)
        ld (rc_owner),hl
        ld hl,(n_dir)
        call iget
        ld a,3
        call iperm
        ret c
        ld a,(ino+I_MODE+1)
        and S_ISVTX >> 8
        jr z,.ok
        call is_owner                   ; owner of the directory, or root
        jr z,.ok
        push ix
        ld ix,(cur_proc)
        ld hl,(rc_owner)
        ld a,(ix+P_EUID)
        cp l
        jr nz,.deny
        ld a,(ix+P_EUID+1)
        cp h
        jr nz,.deny
        pop ix
.ok     ld hl,(n_dir)                   ; re-find the entry for dir_remove
        ld de,(n_name)
        call dir_lookup
        or a
        ret
.deny   pop ix
        ld a,EPERM
        scf
        ret

; rmdir(HL = path)
sys_rmdir:
        call lookup_user
        ret c
        ld a,(n_fs)
        cp FS_M4FS
        jr nz,.ram
        ld hl,(n_rest)                  ; on the SD card: the board's "erase file"
        ld a,(hl)                       ; also removes a directory that is empty
        or a
        ld a,EBUSY
        scf
        ret z                           ; (the mount point itself)
        ld a,2
        call m4_perm
        ret c
        call spec_stat
        ret c
        ld a,(statbuf+ST_MODE+1)
        and #F0
        cp S_IFDIR >> 8
        ld a,ENOTDIR
        scf
        ret nz
        ld hl,(n_rest)
        FARCALL m4fs_unlink
        ret nc
        cp EACCES                       ; what the board says of one that is not empty
        scf
        ret nz
        ld a,ENOTEMPTY
        ret
.ram    call ramfs_only
        ret c
        ld hl,(n_ino)
        ld a,h
        or a
        jr nz,.go
        ld a,l
        cp 2
        ld a,EBUSY
        ret c                           ; the root directory
.go     call mnt_find
        ld a,EBUSY
        ccf
        ret c                           ; a mount point
        ld hl,(n_ino)
        call iget
        ld a,(ino+I_MODE+1)
        and #F0
        cp S_IFDIR >> 8
        ld a,ENOTDIR
        scf
        ret nz
        ld hl,(n_ino)                   ; must be empty
        ld de,str_nomatch
        call dir_lookup
        ld a,(dl_used)
        or a
        ld a,ENOTEMPTY
        scf
        ret nz
        ld hl,(n_ino)
        call iget
        call remove_check
        ret c
        call dir_remove
        ld hl,(n_ino)
        call iget
        call ifree
        xor a
        ret
str_nomatch:
        db 0

; rename(HL = old path, DE = new path) - within the ramfs tree
sys_rename:
        push de
        call lookup_user
        pop hl
        ret c
        call ramfs_only
        ret c
        push hl
        ld hl,(n_ino)
        ld (rn_ino),hl
        call iget
        call remove_check               ; may we take it out of its directory?
        pop hl
        ret c
        ld de,(dl_page)
        ld (rn_page),de
        ld a,(dl_off)
        ld (rn_off),a
        call lookup_user                ; the target
        jr c,.newname
        call ramfs_only
        ret c
        ld hl,(n_ino)                   ; exists: replace a plain file
        call iget
        ld a,(ino+I_MODE+1)
        and #F0
        cp S_IFDIR >> 8
        ld a,EISDIR
        scf
        ret z
        call remove_check
        ret c
        call dir_remove
        ld hl,(n_ino)
        call iget
        call ifree
        jr .link
.newname
        cp ENOENT
        scf
        ret nz
        ld a,(n_last)
        or a
        ld a,ENOENT
        scf
        ret z
        ld hl,(n_dir)
        call iget
        ld a,3
        call iperm
        ret c
.link   ld hl,(n_dir)
        ld de,(n_name)
        ld bc,(rn_ino)
        call dir_add
        ret c
        ld hl,dent
        ld b,16
.zero   ld (hl),0
        inc hl
        djnz .zero
        ld hl,(rn_page)
        ld a,(rn_off)
        ld de,dent
        ld bc,16
        call far_wr
        xor a
        ret

; chmod(HL = path, DE = mode): owner or root
sys_chmod:
        push de
        call lookup_user
        pop de
        ret c
        ld a,(n_fs)
        cp FS_RAMFS
        jr z,.ram
        jp spec_chmod
.ram    push de
        ld hl,(n_ino)
        call iget
        call is_owner
        pop de
        jr nz,vfs_eperm
        ld a,e
        ld (ino+I_MODE),a
        ld a,(ino+I_MODE+1)
        and #F0
        ld b,a
        ld a,d
        and #0F
        or b
        ld (ino+I_MODE+1),a
        call iput
        xor a
        ret
vfs_eperm:
        ld a,EPERM
        scf
        ret

; chown(HL = path, DE = uid, BC = gid; #FFFF leaves a field alone)
; Only root may give a file away; the owner may change the group to one
; of the groups he belongs to.
sys_chown:
        ld (co_uid),de
        ld (co_gid),bc
        call lookup_user
        ret c
        ld a,(n_fs)
        cp FS_RAMFS
        jr z,.ram
        jp spec_chown
.ram    ld hl,(n_ino)
        call iget
        call is_root
        jr z,.apply
        ld hl,(co_uid)                  ; non-root: uid must stay
        ld a,h
        and l
        inc a
        jr nz,vfs_eperm
        call is_owner
        jr nz,vfs_eperm
        ld hl,(co_gid)
        ld a,h
        and l
        inc a
        jr z,.apply
        push ix
        ld ix,(cur_proc)
        call in_group
        pop ix
        jr nz,vfs_eperm
.apply  ld hl,(co_uid)
        ld a,h
        and l
        inc a
        jr z,.nouid
        ld (ino+I_UID),hl
.nouid  ld hl,(co_gid)
        ld a,h
        and l
        inc a
        jr z,.nogid
        ld (ino+I_GID),hl
.nogid  ld a,(ino+I_MODE+1)             ; giving a file away drops set-id bits
        and #F3
        ld (ino+I_MODE+1),a
        call iput
        xor a
        ret

; stat(HL = path, DE = 16 byte buffer)
sys_stat:
        push de
        call lookup_user
        pop de
        ret c
        ld a,(n_fs)
        cp FS_RAMFS
        jr z,.ram
        push de
        call spec_stat                  ; fills statbuf
        pop de
        ret c
        jr stat_out
.ram    push de
        ld hl,(n_ino)
        call stat_inode
        pop de
stat_out:
        ld hl,statbuf
        ld bc,16
        call uto
        xor a
        ret

; stat_inode - HL = inode -> statbuf
stat_inode:
        call iget
        ld hl,(ino+I_MODE)
        ld (statbuf+ST_MODE),hl
        ld hl,(ino+I_UID)
        ld (statbuf+ST_UID),hl
        ld hl,(ino+I_GID)
        ld (statbuf+ST_GID),hl
        ld hl,(ino+I_SIZE)
        ld (statbuf+ST_SIZE),hl
        ld hl,0
        ld (statbuf+ST_SIZE+2),hl
        ld hl,(ino+I_MTIME)
        ld (statbuf+ST_MTIME),hl
        ld hl,(ino+I_MTIME+2)
        ld (statbuf+ST_MTIME+2),hl
        ld a,(ino+I_NLINK)
        ld (statbuf+ST_NLINK),a
        ld a,FS_RAMFS
        ld (statbuf+ST_FS),a
        ret

;-----------------------------------------------------------------------------
; mount table
;-----------------------------------------------------------------------------
; mnt_add - mount file system A on the directory kabs resolves to.
;   HL = root value (M_ROOT), C = flags.  out: IY = entry, CF=1 A=errno
mnt_add:
        ld (ma_fs),a
        ld (ma_root),hl
        ld a,c
        ld (ma_flags),a
        call namei
        ret c
        ld a,(n_fs)
        cp FS_RAMFS
        ld a,EBUSY
        scf
        ret nz
        ld hl,(n_ino)
        call iget
        ld a,(ino+I_MODE+1)
        and #F0
        cp S_IFDIR >> 8
        ld a,ENOTDIR
        scf
        ret nz
        ld hl,(n_ino)
        call mnt_find
        ld a,EBUSY
        ccf
        ret c
        ld iy,mounts
        ld b,NMOUNT
        ld de,M_SIZE
.find   ld a,(iy+M_INO)
        or (iy+M_INO+1)
        jr z,.slot
        add iy,de
        djnz .find
        ld a,ENOMEM
        scf
        ret
.slot   ld hl,(n_ino)
        ld (iy+M_INO),l
        ld (iy+M_INO+1),h
        ld a,(ma_fs)
        ld (iy+M_FS),a
        ld a,(ma_flags)
        ld (iy+M_FLAGS),a
        ld hl,(ma_root)
        ld (iy+M_ROOT),l
        ld (iy+M_ROOT+1),h
        push iy
        pop hl
        ld de,M_PATH
        add hl,de
        ex de,hl
        ld hl,kabs
        ld b,21
.path   ld a,(hl)
        ld (de),a
        or a
        jr z,.done
        inc hl
        inc de
        djnz .path
        xor a
        ld (de),a
.done   or a
        ret

; kmount - boot time mount: HL = path (kernel string), A = type, DE = root
kmount:
        push af
        push de
        call lookup_k
        pop hl
        pop bc
        ret c
        ld a,b
        ld c,0
        jp mnt_add

;-----------------------------------------------------------------------------
; fs_init - build the root file system and mount the kernel file systems.
; Runs in PID 1 (kernel thread) with root credentials.
;
; The tree comes from the store if it holds a good image (fs_restore), else
; from the seed image the loader left in memory. When the stored image was
; written by a different system image, the seed is unpacked on top of it:
; records whose path exists are skipped, so that only adds what is new.
;
; Records, in the seed and in the store alike:
;       db type ('D' directory, 'F' file, 0 end)
;       dw mode, uid, gid, length
;       dw time, date (FAT style; 0,0 = the time of this boot)
;       db n ; n bytes of path, NUL included ; data
;-----------------------------------------------------------------------------
fs_init:
        ld a,1
        ld (fs_nostamp),a
        ld hl,itab_pgs
        ld b,NINODE/8
.zt     ld (hl),0
        inc hl
        djnz .zt
        ld hl,1                         ; inode 1 = "/"
        ld (ino_n),hl
        call ino_page
        ld hl,S_IFDIR | #1ED            ; drwxr-xr-x
        ld (ino+I_MODE),hl
        ld a,2
        ld (ino+I_NLINK),a
        call iput
        call seed_id
        call fs_restore
        cp 2
        jr z,.mounts                    ; restored, and the seed is the same
        xor a
        ld (ird_src),a
        ld (fs_dry),a
        ld (ird_off),a
        ld hl,(seed_pg)                 ; base RAM page 1, or pages kinit
        ld (ird_page),hl                ; moved it to
        call fs_unpack
.mounts ld b,INITRD_PAGES               ; the seed is no longer needed: give
        ld hl,(seed_pg)                 ; its pages to the pool - except page
.fr     ld a,h                          ; id 0, which means "no page"
        or l
        jr z,.fr0
        push bc
        push hl
        call pg_free
        pop hl
        pop bc
.fr0    inc l
        djnz .fr
        ld hl,str_dev
        ld a,FS_DEVFS
        ld de,0
        call kmount
        ld hl,str_proc
        ld a,FS_PROCFS
        ld de,0
        call kmount
        ld hl,str_bin
        ld a,FS_BINFS
        ld de,0
        call kmount
        ld hl,str_sbin
        ld a,FS_BINFS
        ld de,1
        call kmount
        ld hl,str_tmp                   ; tmpfs: a fresh ramfs directory
        call lookup_k
        jr c,.done
        ld de,S_IFDIR | #3FF            ; drwxrwxrwt
        push ix
        ld ix,(cur_proc)
        ld l,(ix+P_UMASK)
        ld (ix+P_UMASK),0
        push hl
        call ialloc
        pop de
        ld (ix+P_UMASK),e
        pop ix
        jr c,.done
        ld a,FS_RAMFS
        ld c,0
        call mnt_add
        KMSG "vfs: root ramfs ready; devfs, procfs, binfs and tmpfs mounted\n"
.done   xor a
        ld (fs_nostamp),a
        ret

; seed_id - fs_seed = checksum of the seed image: it tells a stored image
; written by this system image from one written by another version.
seed_id:
        ld hl,0
        ld (fs_seed),hl
        ld hl,(seed_pg)
        ld b,INITRD_PAGES
.page   push bc
        push hl
        xor a
        ld de,dirbuf
        ld bc,256
        call far_rd
        ld hl,dirbuf
        ld de,(fs_seed)
        ld b,0
.sum    ld a,(hl)
        add a,e
        ld e,a
        add a,d
        ld d,a
        inc l
        djnz .sum
        ld (fs_seed),de
        pop hl
        inc l
        pop bc
        djnz .page
        ret

; fs_unpack - create what a stream of records describes. ird_src selects the
; stream: 0 the seed image, 1 the open store file. With fs_dry set nothing is
; created: the stream is only read through (to check it).
; out: CF=1 if the stream is cut short or is not made of records
fs_unpack:
.rec    ld bc,1                         ; the end record is this byte alone
        ld de,ird_hdr
        call ird_read
        ret c
        ld a,(ird_hdr)
        or a
        ret z
        cp 'D'
        jr z,.type
        cp 'F'
        jp nz,.bad
.type   ld bc,13
        ld de,ird_hdr+1
        call ird_read
        ret c
        ld a,(ird_hdr+13)               ; the path
        or a
        jp z,.bad
        cp PATHMAX
        jp nc,.bad
        ld c,a
        ld b,0
        push bc
        ld de,kpath1
        call ird_read
        pop bc
        ret c
        ld hl,kpath1-1
        add hl,bc
        ld a,(hl)
        or a
        jr nz,.bad
        ld a,(fs_dry)
        or a
        jr z,.make
        ld a,(ird_hdr+8)                ; count the pages it will take
        inc a
        ld hl,(fs_need)
        add a,l
        ld l,a
        jr nc,.cnt
        inc h
.cnt    ld (fs_need),hl
        jr .skip
.make   ld hl,kpath1
        call lookup_k                   ; expect ENOENT with a valid parent
        jr nc,.skip
        ld de,(ird_hdr+1)
        call create_node
        jr c,.skip
        call iget                       ; (create_node leaves the parent loaded)
        ld hl,(ird_hdr+3)               ; owner, exact mode and time
        ld (ino+I_UID),hl
        ld hl,(ird_hdr+5)
        ld (ino+I_GID),hl
        ld hl,(ird_hdr+1)
        ld (ino+I_MODE),hl
        ld hl,(ird_hdr+9)
        ld (ino+I_MTIME),hl
        ld hl,(ird_hdr+11)
        ld (ino+I_MTIME+2),hl
        call iput
        ld hl,(ino_n)
        ld (rw_ino),hl
        ld hl,0
        ld (rw_pos),hl
.data   call .chunk
        ret c
        jp z,.rec
        ld hl,kpath2
        ld (rw_buf),hl
        ld (rw_len),bc
        call rf_write
        jr .data
.skip   call .chunk                     ; read past the data of a record
        ret c
        jp z,.rec
        jr .skip
.bad    scf
        ret
; next piece of the record's data -> kpath2, BC = its length. Z when the
; record has no more; CF=1 if the stream ended
.chunk  ld hl,(ird_hdr+7)
        ld a,h
        or l
        ret z
        ld bc,64
        ld a,h
        or a
        jr nz,.c1
        ld a,l
        cp 64
        jr nc,.c1
        ld c,a
.c1     or a
        sbc hl,bc
        ld (ird_hdr+7),hl
        push bc
        ld de,kpath2
        call ird_read
        pop bc
        ret c
        or 1                            ; NZ, CF = 0
        ret

str_dev:  db "/dev",0
str_proc: db "/proc",0
str_bin:  db "/bin",0
str_sbin: db "/sbin",0
str_tmp:  db "/tmp",0

; ird_read - BC bytes of the record stream -> DE (LOW). CF=1 if it ends.
ird_read:
        ld a,(ird_src)
        or a
        jr z,.loop
        ex de,hl
        FARCALL sv_rd
        ret
.loop   ld a,b
        or c
        ret z
        push bc
        push de
        ld hl,(ird_page)
        ld a,(ird_off)
        ld bc,1
        call far_rd
        pop de
        pop bc
        inc de
        dec bc
        ld a,(ird_off)
        inc a
        ld (ird_off),a
        jr nz,.loop
        ld hl,(ird_page)
        inc l
        ld (ird_page),hl
        jr .loop

;-----------------------------------------------------------------------------
; The store: the root file system on the SD card (see k2/store.asm)
;
; File:  db "LCSV",1 ; dw checksum of the seed image ; db 0
;        records as above, with the end record
;        dw checksum of the records
; Everything on the root file system is written; what is mounted over a
; directory (/dev /proc /bin /sbin /tmp /mnt) is not, only the directory.
;-----------------------------------------------------------------------------
WK_MAX          equ 8                   ; directory levels fs_walk follows

fs_magic:
        db "LCSV",1

; fs_restore - rebuild the tree from the store.
; out: A = 0 nothing there, 1 restored, 2 restored and written by this same
; system image
fs_restore:
        FARCALL sv_avail
        ret z
        ld a,SV_NEW                     ; left behind by an interrupted save
        call fs_load
        jr nc,.done
        ld a,SV_SAV
        call fs_load
        jr nc,.done
        xor a
        ret
.done   KMSG "vfs: root file system restored from LINCPC.SAV\n"
        ld hl,(fs_hseed)
        ld de,(fs_seed)
        or a
        sbc hl,de
        ld a,2
        ret z
        dec a
        ret

; fs_load - A = store file: read it through once to check it, then unpack
; it. CF=1 if it is missing or damaged.
fs_load:
        ld (fs_file),a
        ld hl,0
        ld (fs_need),hl
        ld a,1
        call .pass
        ret c
        ld hl,(fs_need)                 ; a system that grew larger than
        ld de,24                        ; memory while it had a swap file
        add hl,de                       ; gets one again to come back
        ex de,hl
        ld hl,(pages_free)
        or a
        sbc hl,de
        jr nc,.fits
        xor a
        call sw_start
        jr c,.fits
        KMSG "vfs: the saved system is larger than memory: swap file started\n"
.fits   xor a
.pass   ld (fs_dry),a
        ld a,(fs_file)
        ld c,O_RDONLY
        FARCALL sv_open
        ret c
        ld hl,kpath2
        ld bc,8
        FARCALL sv_rd
        jr c,.fail
        ld hl,kpath2
        ld de,fs_magic
        ld b,5
.cmp    ld a,(de)
        cp (hl)
        jr nz,.fail
        inc hl
        inc de
        djnz .cmp
        ld e,(hl)
        inc hl
        ld d,(hl)
        ld (fs_hseed),de
        FARCALL sv_sum0
        ld a,1
        ld (ird_src),a
        call fs_unpack
        jr c,.fail
        FARCALL sv_getsum
        push hl
        ld hl,kpath2
        ld bc,2
        FARCALL sv_rd
        pop de
        jr c,.fail
        ld hl,(kpath2)
        or a
        sbc hl,de
        jr nz,.fail
        FARCALL sv_close
        or a
        ret
.fail   FARCALL sv_close
        ld a,(fs_dry)
        or a
        scf
        ret z
        KMSG "vfs: a damaged LINCPC.SAV or LINCPC.NEW was ignored\n"
        scf
        ret

; fs_save - write the root file system to the store. CF=1 A=errno
; (ENODEV: this machine has none). The kernel is not preemptible and the
; store never sleeps, so the image is one consistent moment of the tree.
fs_save:
        FARCALL sv_avail
        ld a,ENODEV
        scf
        ret z
        ld a,SV_NEW
        call fs_dump
        ret c
        FARCALL sv_commit               ; .NEW renamed to .SAV: written once
        jr nc,.done
        ld a,SV_SAV                     ; (a disc: written twice)
        call fs_dump
        ret c
        ld a,SV_NEW
        FARCALL sv_erase
.done   xor a
        ld (fs_dirty),a
        ret

; fs_dump - A = store file: write the whole image to it
fs_dump:
        ld c,O_WRONLY|O_CREAT|O_TRUNC
        FARCALL sv_open
        ret c
        ld hl,fs_magic
        ld de,kpath2
        ld bc,5
        ldir
        ld hl,(fs_seed)
        ld (kpath2+5),hl
        xor a
        ld (kpath2+7),a
        ld hl,kpath2
        ld bc,8
        FARCALL sv_wr
        jr c,.fail
        FARCALL sv_sum0
        call fs_walk
        jr c,.fail
        xor a                           ; the end record, then the checksum
        ld (kpath2),a
        ld hl,kpath2
        ld bc,1
        FARCALL sv_wr
        jr c,.fail
        FARCALL sv_getsum
        ld (kpath2),hl
        ld hl,kpath2
        ld bc,2
        FARCALL sv_wr
        jr c,.fail
        FARCALL sv_close                ; (a disc writes its last sector now)
        ret
.fail   push af
        FARCALL sv_close
        pop af
        scf
        ret

; fs_walk - write one record for every directory and file below "/".
; No recursion: wk_dir / wk_idx / wk_plen are the stack of directories being
; listed, kpath1 holds the path of the entry at hand.
fs_walk:
        xor a
        ld (wk_depth),a
        ld (wk_idx),a
        ld (wk_plen),a
        ld hl,1
        ld (wk_dir),hl
.next   ld a,(wk_depth)
        ld e,a
        ld d,0
        ld hl,wk_idx
        add hl,de
        ld a,(hl)
        inc (hl)
        ld (wk_k),a                     ; entry number in this directory
        ld hl,wk_dir
        add hl,de
        add hl,de
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a
        call iget
        ld a,(wk_k)
        ld l,a
        ld h,0
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,hl
        ld de,(ino+I_SIZE)
        or a
        sbc hl,de
        jr c,.have
        ld a,(wk_depth)                 ; this directory is done
        or a
        ret z
        dec a
        ld (wk_depth),a
        jr .next
.have   ld a,(wk_k)
        rrca
        rrca
        rrca
        rrca
        and 15
        ld c,a
        ld b,0
        call rf_page
        jr c,.next
        ld a,(wk_k)
        and 15
        rlca
        rlca
        rlca
        rlca
        ld de,dent
        ld bc,16
        call far_rd
        ld hl,(dent+14)
        ld a,h
        or l
        jr z,.next                      ; an unused slot
        ld (wk_child),hl
        ld a,(wk_depth)                 ; path = directory + "/" + name
        ld e,a
        ld d,0
        ld hl,wk_plen
        add hl,de
        ld e,(hl)
        ld hl,kpath1
        add hl,de
        ld (hl),'/'
        inc hl
        ld de,dent
        ld b,14
.name   ld a,(de)
        or a
        jr z,.named
        ld (hl),a
        inc hl
        inc de
        djnz .name
.named  ld (hl),0
        ld de,kpath1
        or a
        sbc hl,de
        ld a,l
        ld (wk_len),a
        ld hl,(wk_child)
        call iget
        ld a,(ino+I_MODE+1)
        and #F0
        cp S_IFDIR >> 8
        ld a,'F'
        ld hl,(ino+I_SIZE)
        jr nz,.hdr
        ld a,'D'
        ld hl,0
.hdr    ld (kpath2),a
        ld (kpath2+7),hl
        ld (wk_left),hl
        ld hl,(ino+I_MODE)
        ld (kpath2+1),hl
        ld hl,(ino+I_UID)
        ld (kpath2+3),hl
        ld hl,(ino+I_GID)
        ld (kpath2+5),hl
        ld hl,(ino+I_MTIME)
        ld (kpath2+9),hl
        ld hl,(ino+I_MTIME+2)
        ld (kpath2+11),hl
        ld a,(wk_len)
        inc a
        ld (kpath2+13),a
        ld hl,kpath2
        ld bc,14
        FARCALL sv_wr
        ret c
        ld a,(wk_len)
        inc a
        ld c,a
        ld b,0
        ld hl,kpath1
        FARCALL sv_wr
        ret c
        ld a,(kpath2)
        cp 'D'
        jr nz,.file
        ld hl,(wk_child)                ; a directory: list it next, unless
        push iy                         ; something is mounted on it or it
        call mnt_find                   ; is too deep
        pop iy
        jp nc,.next
        ld a,(wk_depth)
        cp WK_MAX-1
        jp nc,.next
        ld a,(wk_len)
        cp PATHMAX-17
        jp nc,.next
        ld a,(wk_depth)
        inc a
        ld (wk_depth),a
        ld e,a
        ld d,0
        ld hl,wk_idx
        add hl,de
        ld (hl),0
        ld hl,wk_plen
        add hl,de
        ld a,(wk_len)
        ld (hl),a
        ld hl,wk_dir
        add hl,de
        add hl,de
        ld de,(wk_child)
        ld (hl),e
        inc hl
        ld (hl),d
        jp .next
.file   ld hl,(ino+I_FIRST)
        ld (wk_page),hl
        xor a
        ld (wk_off),a
.chunk  ld hl,(wk_left)
        ld a,h
        or l
        jp z,.next
        ld bc,128
        ld a,h
        or a
        jr nz,.c1
        ld a,l
        cp 128
        jr nc,.c1
        ld c,a
.c1     or a
        sbc hl,bc
        ld (wk_left),hl
        ld hl,(wk_page)
        ld a,h                          ; (a chain shorter than the size
        and l                           ; would be a kernel bug: write
        inc a                           ; whatever kbuf holds)
        jr z,.wr
        ld a,h
        or l
        jr z,.wr
        bit 7,l
        jr nz,.swapped
        push bc
        ld a,(wk_off)
        ld de,kbuf
        call far_rd
        pop bc
.wr     ld hl,kbuf
.put    push bc
        FARCALL sv_wr
        pop bc
        ret c
        ld a,(wk_off)
        add a,c
        ld (wk_off),a
        jr nz,.chunk
        ld hl,(wk_page)
        call pg_next
        ld (wk_page),hl
        jr .chunk
.swapped
        ld a,(wk_off)                   ; a page that is in the swap file is
        or a                            ; read from there, not brought back
        jr nz,.half
        push bc
        xor a
        FARCALL sw_xfer
        pop bc
        ret c
.half   ld hl,sw_buf
        ld a,(wk_off)
        add a,l
        ld l,a
        jr nc,.put
        inc h
        jr .put

; sync(A) - write the root file system to the store if it changed since the
; last time. A = 1 is init's call every few seconds: that one writes to an
; SD card only, because nobody wants a disc drive to start on its own, and
; not while STOP.SAV is on the card.
sys_sync:
        ld c,a
        ld a,(fs_dirty)
        or a
        ret z
        dec c
        jp nz,fs_save
        FARCALL sv_auto                 ; an SD card, and no STOP.SAV on it
        jp z,fs_save
        xor a
        ret

; reboot(A = 0 halt, 1 restart the CPC) - root only. Saves the root file
; system first; a machine without a store goes down all the same.
sys_reboot:
        ld c,a
        push bc
        call is_root
        pop bc
        jp nz,vfs_eperm
        push bc
        xor a
        call sys_sync
        pop bc
        di
        ld a,c
        or a
        jr z,.halt
        ld hl,.stub                     ; the firmware's reset entry is in
        ld de,#BF00                     ; the lower ROM, which covers the
        ld bc,.stubend-.stub            ; kernel core: leave from HIGH
        ldir
        jp #BF00
.halt   halt
        jr .halt
.stub   ld bc,#7FC0                     ; (position independent)
        out (c),c
        ld bc,#7F89
        out (c),c
        rst 0
.stubend
