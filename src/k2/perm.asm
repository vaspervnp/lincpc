;=============================================================================
; LinCPC kernel bank 2 - the SD card as a Unix file system (plan item 61):
; owners and modes in PERM.SAV, mv there, folders of the card mounted at
; their own path (/usr), and programs started from the card
;
; FAT has no owners or modes. Every directory of the card may have a
; PERM.SAV that keeps them for its entries that chmod or chown changed:
; records of 64 bytes, the entry's name (at most 57 characters, NUL
; terminated; a record that starts with 0 is free), then mode, uid and gid.
; A file or directory without a record has those of the nearest directory
; above it that has one; with none at all, root:users rw-rw-r-- (rwxrwxr-x
; for a directory), as the card always had. A directory's own record is in
; its parent's PERM.SAV, so mv of a directory takes everything below along.
; The files are read at every lookup, nothing of them is kept in memory.
; Listings do not show them (m4fs_readdir), they are root's alone (sv_guard),
; and rmdir takes a directory's along.
;
; mount /dev/m4 DIR mounts the top of the card; any longer source
; (/dev/m4/usr in /etc/fstab) mounts the card's folder that has DIR's own
; path: /usr is the card's /usr, made if it is not there, and root's
; (rwxr-xr-x) unless it has a record already.
;=============================================================================
PMR_SIZE        equ 64                  ; a record
PMR_PATH        equ 57                  ; its longest name; then mode, uid, gid
PM_RW           equ FA_REALMODE|FA_READ|FA_WRITE|FA_OPEN_ALWAYS ; (1984's M4 empties a file
                                        ; opened for writing without OPEN_ALWAYS)
PM_RONLY           equ FA_REALMODE|FA_READ

pm_n:   db "PERM.SAV",0

; pm_is - HL = a name: Z if it is PERM.SAV (any case)
pm_is:  ld de,pm_n
.c      ld a,(hl)
        call pm_up
        ld c,a
        ld a,(de)
        cp c
        ret nz
        or a
        ret z
        inc hl
        inc de
        jr .c

; pm_open - open the PERM.SAV of pm_path's directory (pm_dlen), A = the
; board's open mode -> pm_fd, pm_cnt (records). CF=1: it is not there
pm_open:
        ld (m4buf+3),a
        ld de,m4buf+4
        ld a,'/'
        ld (de),a
        inc de
        ld a,(pm_dlen)
        or a
        jr z,.top
        ld c,a
        ld b,0
        ld hl,(pm_path)
        ldir
        ld a,'/'
        ld (de),a
        inc de
.top    ld hl,pm_n
        ld bc,9
        ldir
        ex de,hl                        ; the payload: mode and path
        ld de,m4buf+3
        or a
        sbc hl,de
        ld a,l
        ld hl,C_OPEN
        call m4_cmd
        inc hl
        inc hl
        inc hl
        ld a,(hl)
        call m4_done
        cp #FF
        scf
        ret z
        ld (pm_fd),a
        ld (m4buf+3),a
        ld a,1
        ld hl,C_FSIZE
        call m4_cmd
        inc hl
        inc hl
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        call m4_done
        ex de,hl                        ; size / 64
        xor a
        add hl,hl
        rla
        add hl,hl
        rla
        ld l,h
        ld h,a
        ld (pm_cnt),hl
        or a
        ret

pm_close:
        ld a,(pm_fd)
        call m4f_close
        xor a
        ret

; pm_seek - to record HL
pm_seek:
        xor a
        ld b,6
.sh     add hl,hl
        rla
        djnz .sh
        ld (m4buf+4),hl
        ld (m4buf+6),a
        xor a
        ld (m4buf+7),a
        ld a,(pm_fd)
        ld (m4buf+3),a
        ld a,5
        ld hl,C_SEEK
        jp m4_cmd1

; pm_wr - pm_rec where the file is; pm_rd - the next record to pm_rec
pm_wr:  ld hl,pm_rec
        ld de,m4buf+4
        ld bc,PMR_SIZE
        ldir
        ld a,(pm_fd)
        ld (m4buf+3),a
        ld a,PMR_SIZE+1
        ld hl,C_WRITE
        jp m4_cmd1
pm_rd:  ld a,(pm_fd)
        ld (m4buf+3),a
        ld hl,PMR_SIZE
        ld (m4buf+4),hl
        ld a,3
        ld hl,C_READ
        call m4_cmd
        inc hl
        inc hl
        inc hl
        ld a,(hl)                       ; the board's status: not 0, no record
        inc hl
        ld de,pm_rec
        ld bc,PMR_SIZE
        ldir
        call m4_done
        add a,#FF                       ; CF = it failed
        ret

pm_up:  cp 'a'
        ret c
        cp 'z'+1
        ret nc
        sub 32
        ret

; pm_scan - HL = path: its record in its directory's PERM.SAV. pm_name =
; its last name, pm_dlen = the length of the directory in front (0: the
; top). pm_at = the record (#FFFF: none; then pm_rec holds it and pm_hit
; its mode, uid and gid), pm_free = a free one (#FFFF: none), pm_cnt = how
; many. The file stays open (CF=0); CF=1: there is no PERM.SAV
pm_scan:
        ld (pm_path),hl
        ld (pm_name),hl
        ld d,h
        ld e,l
.f      ld a,(hl)
        or a
        jr z,.e
        inc hl
        cp '/'
        jr nz,.f
        ld (pm_name),hl
        jr .f
.e      ld hl,(pm_name)
        or a
        sbc hl,de
        ld a,l
        or a
        jr z,.d
        dec a
.d      ld (pm_dlen),a
        ld hl,#FFFF
        ld (pm_at),hl
        ld (pm_free),hl
        inc hl
        ld (pm_cnt),hl
        ld (pm_i),hl
        ld a,PM_RONLY
        call pm_open
        ret c
.loop   ld hl,(pm_i)
        ld de,(pm_cnt)
        or a
        sbc hl,de
        ret nc
        call pm_rd
        ccf
        ret nc                          ; (a read that fails ends it)
        ld a,(pm_rec)
        or a
        jr nz,.used
        ld hl,(pm_free)
        inc hl
        ld a,h
        or l
        jr nz,.next
        ld hl,(pm_i)
        ld (pm_free),hl
        jr .next
.used   ld hl,(pm_name)                 ; the same name (any case)?
        ld de,pm_rec
.cmp    ld a,(de)
        call pm_up
        ld c,a
        ld a,(hl)
        call pm_up
        cp c
        jr nz,.next
        or a
        jr z,.own
        inc hl
        inc de
        jr .cmp
.own    ld hl,(pm_i)
        ld (pm_at),hl
        ld hl,pm_rec+PMR_PATH+1
        ld de,pm_hit
        ld bc,6
        ldir
        ret
.next   ld hl,(pm_i)
        inc hl
        ld (pm_i),hl
        jr .loop

; pm_find - HL = path -> pm_at (#FFFF: no record), pm_hit; the file closed
pm_find:
        call pm_scan
        ret c
        jp pm_close

; pm_get - HL = path: the owner and mode its record gives it, or the
; nearest directory's above it, into statbuf (the type in the mode stays).
; The path is cut at each '/' in turn while the directories are looked at,
; and made whole again at the end.
pm_get:
        ld (pm_full),hl
        call strlen
        ld (pm_flen),bc
.level  ld hl,(pm_full)
        call pm_find
        ld hl,(pm_at)
        ld a,h
        and l
        inc a
        jr nz,.found
        ld a,(pm_dlen)                  ; none: the directory it is in
        or a
        jr z,.whole
        ld hl,(pm_name)
        dec hl
        ld (hl),0
        jr .level
.found  ld hl,(pm_hit)
        ld a,(statbuf+ST_MODE+1)
        and #F0
        ld b,a
        ld a,h
        and #0F
        or b
        ld h,a
        ld (statbuf+ST_MODE),hl
        ld hl,pm_hit+2
        ld de,statbuf+ST_UID
        ld bc,4
        ldir
.whole  ld hl,(pm_full)
        ld bc,(pm_flen)
.r      ld a,b
        or c
        ret z
        ld a,(hl)
        or a
        jr nz,.rn
        ld (hl),'/'
.rn     inc hl
        dec bc
        jr .r

; pm_put - HL = path: the mode, uid and gid in statbuf become its record
; (chmod, chown). CF=1 A=errno
pm_put:
        call pm_find
        ld hl,(pm_name)
        ld de,pm_rec
        ld b,PMR_PATH+1
.cp     ld a,(hl)
        ld (de),a
        inc hl
        inc de
        or a
        jr z,.end
        djnz .cp
        ld a,ENAMETOOLONG
        scf
        ret
.end    ld hl,statbuf+ST_MODE
        ld de,pm_rec+PMR_PATH+1
        ld bc,6
        ldir
        ld hl,(pm_at)                   ; its own record, a free one, or a new one
        ld a,h
        and l
        inc a
        jr nz,pm_wrat
        ld hl,(pm_free)
        ld a,h
        and l
        inc a
        jr nz,pm_wrat
        ld hl,(pm_cnt)
; pm_wrat - pm_rec to record HL of the PERM.SAV that pm_scan looked at
; (made if it is not there). CF=1 A=errno
pm_wrat:
        push hl
        ld a,PM_RW
        call pm_open
        pop hl
        ld a,EIO
        ret c
        call pm_seek
        call pm_wr
        jp pm_close

; pm_del - HL = path: its record goes (rm, rmdir). CF=0
pm_del:
        call pm_find
        ld hl,(pm_at)
        ld a,h
        and l
        inc a
        ret z
        xor a
        ld (pm_rec),a
        jr pm_wrat

; m4fs_unlink - HL = path inside the mount; its record goes too
m4fs_unlink:
        push hl
        ld bc,C_ERASEFILE
        call m4fs_nameop
        pop hl
        ret c
        call pm_del
        xor a
        ret

; m4fs_rmdir - HL = a directory: removed when nothing is in it but its
; PERM.SAV, which goes first. CF=1 A=errno
m4fs_rmdir:
        push hl
        ld c,O_RDONLY                   ; a listing of it
        call m4fs_open
        jr c,.pop
.l      call m4fs_readdir               ; (which leaves PERM.SAV out)
        jr c,.empty
        ld hl,kbuf                      ; . and .. are no contents
        ld a,(hl)
        cp '.'
        jr nz,.full
        inc hl
        ld a,(hl)
        or a
        jr z,.l
        cp '.'
        jr nz,.full
        inc hl
        ld a,(hl)
        or a
        jr z,.l
.full   call m4d_close
        ld a,ENOTEMPTY
        scf
.pop    pop hl
        ret
.empty  pop hl
        push hl
        ld de,kbuf                      ; its PERM.SAV
        call strcpy
        ex de,hl
        ld (hl),'/'
        inc hl
        ex de,hl
        ld hl,pm_n
        call strcpy
        ld hl,kbuf
        ld bc,C_ERASEFILE
        call m4fs_nameop
        pop hl
        jr m4fs_unlink

; m4fs_rename - HL = old path, DE = new one (from the top of the card). A
; file of the new name is replaced; the old name's record becomes the new
; name's. CF=1 A=errno
m4fs_rename:
        call m4_need
        ret c
        ld (pm_new),de
        push hl
        ex de,hl
        call m4fs_stat                  ; is the new name taken?
        jr c,.free
        ld a,(statbuf+ST_MODE+1)
        and #F0
        cp S_IFDIR >> 8
        ld a,EISDIR
        scf
        jr z,.pop
        ld hl,(pm_new)
        call m4fs_unlink
        jr c,.pop
.free   pop hl
        push hl
        ld de,(pm_new)
        call m4_ren
.pop    pop hl
        ret c
        call pm_find                    ; the old name's record
        ld hl,(pm_at)
        ld a,h
        and l
        inc a
        ret z
        ld hl,pm_hit
        ld de,statbuf+ST_MODE
        ld bc,6
        ldir
        xor a
        ld (pm_rec),a
        ld hl,(pm_at)
        call pm_wrat                    ; gone from the old directory,
        ld hl,(pm_new)
        jp pm_put                       ; in the new one

; m4_ren - rename HL to DE on the card. Boards take C_RENAME's names in
; either order (new, old: the M4 and the RVM add-on; old, new: 1984) and
; answer differently: the old name gone is what counts. FatFs never renames
; onto a name that is there, so the wrong order does nothing. CF=1 A=errno
m4_ren:
        push de
        push hl
        call .send                      ; old, new
        pop hl
        push hl
        call m4fs_stat                  ; is the old one still there?
        pop de                          ; old
        pop hl                          ; new
        ccf
        ret nc
        push de
        call .send                      ; new, old
        pop hl
        call m4fs_stat
        ccf
        ret nc
        ld a,EACCES
        ret
.send   push de
        ld de,m4buf+3
        call m4_path
        ld a,c
        pop hl
        push af
        call m4_path
        pop af
        add a,c
        ld hl,C_RENAME
        jp m4_cmd1

; m4_access - A = file system (m4fs or cpmfs), C = access wanted (bit 7: on
; the directory of the name, to make or remove it), HL = path inside it.
; out: statbuf = owner and mode, A = the access to check them for. A file
; that is not there: its directory's, for writing, when writing was wanted,
; else nothing to check (the open fails). CF=1 A=errno
m4_access:
        cp FS_M4FS
        jr z,.card
        ld hl,S_IFDIR | #1FD            ; a disc: root:users rwxrwxr-x
        ld (statbuf+ST_MODE),hl
        ld hl,0
        ld (statbuf+ST_UID),hl
        ld l,100
        ld (statbuf+ST_GID),hl
        ld a,c
        and 7
        ret
.card   ld a,c
        ld (pm_acc),a
        rla
        jr c,.dir
        push hl
        call m4fs_stat
        pop hl
        jr c,.none
        ld a,(pm_acc)
        and 7
        ret
.none   cp ENOENT
        scf
        ret nz
        ld a,(pm_acc)
        and 2
        ret z
.dir    ld d,h                          ; the directory: the path cut at its last '/'
        ld e,l
        ld bc,0
.f      ld a,(hl)
        or a
        jr z,.e
        cp '/'
        jr nz,.n
        ld b,h
        ld c,l
.n      inc hl
        jr .f
.e      ld a,b
        or c
        jr z,.top                       ; none: the top of the card ("" at HL)
        xor a
        ld (bc),a
        push bc
        ex de,hl
        call m4fs_stat
        pop bc
        ld a,'/'
        ld (bc),a
        jr .chk
.top    call m4fs_stat
.chk    ret c
        ld a,3
        ret

; m4_mnt - mount of the card: HL = the source (user memory), kabs = the
; mount point. out: HL = 0 the top of the card, 1 the folder of the mount
; point's path (made if it is not there). CF=1 A=errno
m4_mnt: call m4_need
        ret c
        ld de,kbuf
        call ustr
        ret c
        ld a,(kbuf+7)                   ; "/dev/m4" and no more
        ld hl,0
        or a
        ret z
        ld hl,kabs+1
        call m4fs_mkdir
        ld hl,kabs+1                    ; without a record of its own it becomes
        call pm_find                    ; root's, rwxr-xr-x: what is below is
        ld hl,(pm_at)                   ; the system's, as on the RAM file system
        ld a,h
        and l
        inc a
        jr nz,.done
        ld hl,S_IFDIR | #1ED
        ld (statbuf+ST_MODE),hl
        ld hl,0
        ld (statbuf+ST_UID),hl
        ld (statbuf+ST_GID),hl
        ld hl,kabs+1
        call pm_put
.done   ld hl,kabs+1                    ; /usr: its bin too, which the card's
        ld de,m4_usr                    ; folder would hide (programs are
        call strcmp                     ; copied there: cp x /usr/bin made a
        jr nz,.ok                       ; file "bin" on a new card)
        ld hl,m4_ubin
        call m4fs_mkdir                 ; (there already: an error, no matter)
.ok     ld hl,1
        xor a
        ret
m4_usr: db "usr",0
m4_ubin: db "usr/bin",0

; m4_xopen - HL = a program on the card: open it for exec's loader -> A =
; board handle, statbuf = its owner and mode. CF=1 A=errno
m4_xopen:
        push hl
        call m4fs_stat
        pop hl
        ret c
        ld a,(statbuf+ST_MODE+1)
        and #F0
        cp S_IFREG >> 8
        ld a,ENOEXEC
        scf
        ret nz
m4_ropen:
        ld c,O_RDONLY
        call m4fs_open
        ret c
        ld a,l
        ret
; m4_open1 - HL = a program on the card: open the file of its last parts,
; the same name with ".1" behind it -> A = handle. CF=1 A=errno
m4_open1:
        ld de,kbuf
.c      ld a,(hl)
        ld (de),a
        inc hl
        inc de
        or a
        jr nz,.c
        ex de,hl
        dec hl
        ld (hl),'.'
        inc hl
        ld (hl),'1'
        inc hl
        ld (hl),0
        ld hl,kbuf
        jr m4_ropen
