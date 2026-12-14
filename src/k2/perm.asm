;=============================================================================
; LinCPC kernel bank 2 - the SD card as a Unix file system (plan item 61):
; owners and modes in PERM.SAV, mv there, folders of the card mounted at
; their own path (/usr), and programs started from the card
;
; FAT has no owners or modes. PERM.SAV, at the top of the card, keeps them
; for what chmod and chown changed: records of 64 bytes, the path from the
; top of the card (at most 57 characters, NUL terminated; a record that
; starts with 0 is free), then mode, uid and gid. A file or directory
; without a record of its own has those of the nearest directory above it
; that has one; with none at all, root:users rw-rw-r-- (rwxrwxr-x for a
; directory), as the card always had. PERM.SAV is read through at every
; lookup, nothing of it is kept in memory. It is root's alone, as
; LINCPC.SAV is (sv_guard).
;
; mount /dev/m4 DIR mounts the top of the card; any longer source
; (/dev/m4/usr in /etc/fstab) mounts the card's folder that has DIR's own
; path: /usr is the card's /usr, made if it is not there, and root's
; (rwxr-xr-x) unless PERM.SAV says otherwise.
;=============================================================================
PMR_SIZE        equ 64                  ; a record
PMR_PATH        equ 57                  ; its longest path; then mode, uid, gid
PM_RW           equ FA_REALMODE|FA_READ|FA_WRITE|FA_OPEN_ALWAYS ; (1984's M4 empties a file
                                        ; opened for writing without OPEN_ALWAYS)

pm_n:   db "PERM.SAV",0

; pm_open - open PERM.SAV, A = the board's open mode -> pm_fd, pm_cnt
; (records). CF=1: it is not there
pm_open:
        ld (m4buf+3),a
        ld hl,pm_n
        ld de,m4buf+4
        call m4_path
        ld a,c
        inc a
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

; pm_scan - HL = path, A = open mode: PERM.SAV read through. pm_at = the
; path's own record (#FFFF: none), pm_free = the first free one (#FFFF:
; none), pm_best = the length of the nearest record (0: none) and pm_hit its
; mode, uid and gid. pm_hook, if not 0, is called for every record in use
; with B = the length the path and the record have in common, E = the
; path's character there and C = the record's. The file stays open (CF=0);
; CF=1: there is no PERM.SAV
pm_scan:
        ld (pm_path),hl
        ld hl,#FFFF
        ld (pm_at),hl
        call pm_open
        ret c
        ld hl,#FFFF
        ld (pm_free),hl
        inc hl
        ld (pm_i),hl
        xor a
        ld (pm_best),a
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
.used   ld hl,(pm_path)                 ; how far do they agree (any case)?
        ld de,pm_rec
        ld b,0
.cmp    ld a,(de)
        call pm_up
        ld c,a
        ld a,(hl)
        call pm_up
        cp c
        jr nz,.cmpd
        or a
        jr z,.cmpd
        inc hl
        inc de
        inc b
        jr .cmp
.cmpd   ld e,a
        ld a,c
        or a
        jr nz,.hook                     ; the record goes on: not the path or above it
        ld a,e
        or a
        jr z,.own
        cp '/'
        jr nz,.hook
        ld a,(pm_best)                  ; a directory above it: the nearest counts
        cp b
        jr nc,.hook
        jr .hit
.own    ld hl,(pm_i)
        ld (pm_at),hl
.hit    ld a,b
        ld (pm_best),a
        push bc
        push de
        ld hl,pm_rec+PMR_PATH+1
        ld de,pm_hit
        ld bc,6
        ldir
        pop de
        pop bc
.hook   ld hl,(pm_hook)
        ld a,h
        or l
        call nz,pm_jp
.next   ld hl,(pm_i)
        inc hl
        ld (pm_i),hl
        jp .loop
pm_jp:  jp (hl)

; pm_get - HL = path: the owner and mode PERM.SAV gives it, if any, into
; statbuf (the type in the mode stays)
pm_get:
        ld de,0
        ld (pm_hook),de
        ld a,FA_REALMODE|FA_READ
        call pm_scan
        ret c
        call pm_close
        ld a,(pm_best)
        or a
        ret z
        ld hl,(pm_hit)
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
        ret

; pm_put - HL = path: the mode, uid and gid in statbuf become its record
; (chmod, chown). CF=1 A=errno
pm_put:
        push hl
        ld de,0
        ld (pm_hook),de
        ld a,PM_RW
        call pm_scan
        pop hl
        ld a,EIO
        ret c
        ld de,pm_rec
        ld b,PMR_PATH+1
.cp     ld a,(hl)
        ld (de),a
        inc hl
        inc de
        or a
        jr z,.end
        djnz .cp
        call pm_close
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
        jr nz,.at
        ld hl,(pm_free)
        ld a,h
        and l
        inc a
        jr nz,.at
        ld hl,(pm_cnt)
.at     call pm_seek
        call pm_wr
        jp pm_close

; pm_del - HL = path: its record goes (rm, rmdir). CF=0
pm_del:
        ld de,0
        ld (pm_hook),de
        ld a,PM_RW
        call pm_scan
        ccf
        ret nc
        ld hl,(pm_at)
        ld a,h
        and l
        inc a
        jp z,pm_close
        call pm_seek
        xor a
        ld (pm_rec),a
        call pm_wr
        jp pm_close

; m4fs_unlink - HL = path inside the mount; its record in PERM.SAV goes too
m4fs_unlink:
        push hl
        ld bc,C_ERASEFILE
        call m4fs_nameop
        pop hl
        ret c
        jr pm_del

; m4fs_rename - HL = old path, DE = new one (from the top of the card). A
; file of the new name is replaced; the records of the old name and of what
; is below it get the new name. CF=1 A=errno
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
        ld de,pm_ren
        ld (pm_hook),de
        ld a,PM_RW
        call pm_scan
        ccf
        ret nc
        jp pm_close
; the hook: a record of the old path or below it -> the new path in front
pm_ren: ld a,e
        or a
        ret nz
        ld a,c
        or a
        jr z,.yes
        cp '/'
        ret nz
.yes    ld hl,(pm_new)                  ; new path + the rest of the record, in kbuf
        ld de,kbuf
.new    ld a,(hl)
        or a
        jr z,.rest
        ld (de),a
        inc hl
        inc de
        jr .new
.rest   ld hl,pm_rec
        ld c,b
        ld b,0
        add hl,bc
        ld bc,PMR_PATH+1
        ldir
        ld hl,kbuf                      ; longer than a record holds: it goes
        ld bc,PMR_PATH+1
        xor a
        cpir
        jr z,.fits
        ld (kbuf),a
.fits   ld hl,kbuf
        ld de,pm_rec
        ld bc,PMR_PATH+1
        ldir
        ld hl,(pm_i)                    ; back where it was read
        push hl
        call pm_seek
        call pm_wr
        pop hl                          ; and on to the next one: a read right
        inc hl                          ; after a write needs a seek between
        jp pm_seek                      ; them in 1984 (C's stdio)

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
        call m4fs_stat                  ; root's, rwxr-xr-x: what is below is
        jr c,.done                      ; the system's, as on the RAM file system
        ld hl,(pm_at)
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
.done   ld hl,1
        xor a
        ret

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
