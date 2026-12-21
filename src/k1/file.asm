;=============================================================================
; LinCPC kernel bank 1 - open files: descriptors, pipes, devfs, binfs,
; read/write dispatch, ioctl, mount, sysinfo
;=============================================================================

; ---- devices (/dev) ----------------------------------------------------------
DEV_NULL        equ 0
DEV_ZERO        equ 1
DEV_TTY         equ 2
DEV_CONSOLE     equ 3
DEV_TTY0        equ 4
DEV_TTY1        equ 5           ; 5-10 = tty1-6, 11-18 = pts0-7
DEV_PTS0        equ 11
DEV_RTC         equ 19
DEV_MEM         equ 20
DEV_M4          equ 21
DEV_FD0         equ 22
DEV_NET0        equ 23
DEV_KMSG        equ 24
DEV_MOUSE       equ 25
NDEV            equ 26

macro DEVNAME name
        db {name}
        ds (8-($ & 7)) & 7              ; the table is 8 byte aligned
mend

        align 8
dev_names:
        DEVNAME "null"
        DEVNAME "zero"
        DEVNAME "tty"
        DEVNAME "console"
        DEVNAME "tty0"
        DEVNAME "tty1"
        DEVNAME "tty2"
        DEVNAME "tty3"
        DEVNAME "tty4"
        DEVNAME "tty5"
        DEVNAME "tty6"
        DEVNAME "pts0"
        DEVNAME "pts1"
        DEVNAME "pts2"
        DEVNAME "pts3"
        DEVNAME "pts4"
        DEVNAME "pts5"
        DEVNAME "pts6"
        DEVNAME "pts7"
        DEVNAME "rtc"
        DEVNAME "mem"
        DEVNAME "m4"
        DEVNAME "fd0"
        DEVNAME "net0"
        DEVNAME "kmsg"
        DEVNAME "mouse"
        db 0
dev_modes:
        dw S_IFCHR | #1B6             ; crw-rw-rw-
        dw S_IFCHR | #1B6
        dw S_IFCHR | #1B6
        dw S_IFCHR | #180             ; crw-------
        dw S_IFCHR | #180
        dw S_IFCHR | #190             ; crw--w----
        dw S_IFCHR | #190
        dw S_IFCHR | #190
        dw S_IFCHR | #190
        dw S_IFCHR | #190
        dw S_IFCHR | #190
        dw S_IFCHR | #190
        dw S_IFCHR | #190
        dw S_IFCHR | #190
        dw S_IFCHR | #190
        dw S_IFCHR | #190
        dw S_IFCHR | #190
        dw S_IFCHR | #190
        dw S_IFCHR | #190
        dw S_IFCHR | #124             ; cr--r--r--
        dw S_IFCHR | #1A0             ; crw-r-----
        dw S_IFCHR | #1B0             ; crw-rw----
        dw S_IFCHR | #1B0
        dw S_IFCHR | #1A4             ; crw-r--r--
        dw S_IFCHR | #1A4
        dw S_IFCHR | #124

; dev_lookup - HL = name -> A = device. "" = the directory itself (A=#FF).
; CF=1 A=ENOENT
dev_lookup:
        ld a,(hl)
        or a
        jr nz,.find
        ld a,#FF
        ret
.find   ex de,hl
        ld hl,dev_names
        ld c,0
.loop   ld a,(hl)
        or a
        jr z,.nf
        push hl
        push de
        call name8_eq
        pop de
        pop hl
        jr z,.found
        ld a,8
        add a,l
        ld l,a
        jr nc,.nc
        inc h
.nc     inc c
        jr .loop
.found  ld a,c
        or a
        ret
.nf     ld a,ENOENT
        scf
        ret

; dev_term - A = device -> IX = its terminal. CF=1 A=ENOTTY if not a tty,
; or ENXIO if the caller has no controlling terminal / it does not exist.
dev_term:
        cp DEV_TTY
        jr z,.ctty
        cp DEV_CONSOLE
        jr z,.active
        cp DEV_TTY0
        jr z,.active
        cp DEV_TTY1
        jr c,.notty
        cp DEV_RTC
        jr nc,.notty
        sub DEV_TTY1
.term   call term_ix
        bit TF_USED,(ix+T_FLAGS)
        jr z,.nxio
        or a
        ret
.ctty   ld ix,(cur_proc)
        ld a,(ix+P_TTY)
        cp #FF
        jr nz,.term
.nxio   ld a,ENXIO
        scf
        ret
.active ld a,(cur_vt)
        jr .term
.notty  ld a,ENOTTY
        scf
        ret

; dev_stat - A = device (#FF = /dev itself) -> statbuf
dev_stat:
        push af
        ld hl,statbuf
        ld b,16
.zero   ld (hl),0
        inc hl
        djnz .zero
        ld a,FS_DEVFS
        ld (statbuf+ST_FS),a
        ld a,1
        ld (statbuf+ST_NLINK),a
        pop af
        cp #FF
        jr nz,.dev
        ld hl,S_IFDIR | #16D            ; dr-xr-xr-x
        ld (statbuf+ST_MODE),hl
        ret
.dev    push af
        ld l,a
        ld h,0
        add hl,hl
        ld de,dev_modes
        add hl,de
        ld e,(hl)
        inc hl
        ld d,(hl)
        ld (statbuf+ST_MODE),de
        pop af
        call dev_term                   ; terminals: live owner and mode
        ret c
        ld l,(ix+T_UID)
        ld h,(ix+T_UID+1)
        ld (statbuf+ST_UID),hl
        ld a,(ix+T_MODE)
        ld (statbuf+ST_MODE),a
        ld a,(ix+T_MODE+1)
        and 1
        or S_IFCHR >> 8
        ld (statbuf+ST_MODE+1),a
        or a
        ret

; dev_perm - A = device, C = wanted access: check against its mode/owner
dev_perm:
        push bc
        call dev_stat
        pop bc
        ld hl,(statbuf+ST_UID)
        ld (pc_uid),hl
        ld hl,(statbuf+ST_GID)
        ld (pc_gid),hl
        ld de,(statbuf+ST_MODE)
        ld a,c
        jp perm_check

;-----------------------------------------------------------------------------
; special file system glue used by the path system calls
;-----------------------------------------------------------------------------
; spec_stat - stat the special node namei found -> statbuf
spec_stat:
        ld a,(n_fs)
        cp FS_DEVFS
        jr nz,.n1
        ld hl,(n_rest)
        call dev_lookup
        ret c
        call dev_stat
        or a
        ret
.n1     cp FS_BINFS
        jr nz,.n2
        ld hl,statbuf
        ld b,16
.zero   ld (hl),0
        inc hl
        djnz .zero
        ld a,FS_BINFS
        ld (statbuf+ST_FS),a
        ld a,1
        ld (statbuf+ST_NLINK),a
        ld hl,(n_rest)
        ld a,(hl)
        or a
        jr nz,.prog
        ld hl,S_IFDIR | #1ED
        ld (statbuf+ST_MODE),hl
        ret
.prog   ld a,(n_mroot)
        ld c,a
        call bin_lookup
        ret c
        call prog_ptr
        ld de,PG_MODE
        add hl,de
        ld e,(hl)
        inc hl
        ld d,(hl)
        ld (statbuf+ST_MODE),de
        or a
        ret
.n2     cp FS_PROCFS
        jr nz,.n3
        ld hl,(n_rest)
        FARCALL procfs_stat
        ret
.n3     cp FS_CPMFS
        jr nz,.n4
        ld hl,(n_rest)
        FARCALL cpmfs_stat
        ret
.n4     ld hl,(n_rest)
        FARCALL m4fs_stat
        ret

; spec_isdir - CF=0 if the special node is a directory
spec_isdir:
        call spec_stat
        ret c
        ld a,(statbuf+ST_MODE+1)
        and #F0
        cp S_IFDIR >> 8
        ret z
        ld a,ENOTDIR
        scf
        ret

; m4_chmod / m4_chown - the SD card: the owner and mode go to PERM.SAV
; (K2's perm.asm). chmod: its owner or root; chown: root.
m4_chmod:
        push de
        call spec_stat
        pop de
        ret c
        ld hl,(statbuf+ST_UID)
        ld (ino+I_UID),hl               ; (iget always reads it again)
        push de
        call is_owner
        pop de
        jp nz,vfs_eperm
        ld hl,statbuf+ST_MODE
        ld (hl),e
        inc hl
        ld a,(hl)
        and #F0
        ld b,a
        ld a,d
        and #0F
        or b
        ld (hl),a
        jr m4_put
m4_chown:
        call is_root
        jp nz,vfs_eperm
        call spec_stat
        ret c
        ld hl,(co_uid)
        ld a,h
        and l
        inc a
        jr z,.gid
        ld (statbuf+ST_UID),hl
.gid    ld hl,(co_gid)
        ld a,h
        and l
        inc a
        jr z,m4_put
        ld (statbuf+ST_GID),hl
m4_put: ld hl,(n_rest)
        FARCALL pm_put
        ret

; spec_chmod - DE = mode. Only binfs keeps mode bits (root only): this is
; how setuid programs can be disarmed, e.g. chmod u-s /bin/su.
spec_chmod:
        ld a,(n_fs)
        cp FS_M4FS
        jr z,m4_chmod
        cp FS_BINFS
        jr nz,spec_ro
        push de
        call is_root
        pop de
        jp nz,vfs_eperm
        push de
        ld hl,(n_rest)
        ld a,(n_mroot)
        ld c,a
        call bin_lookup
        pop de
        ret c
        call prog_ptr
        push de
        ld de,PG_MODE
        add hl,de
        pop de
        ld (hl),e
        inc hl
        ld a,d
        and #0F
        or S_IFREG >> 8
        ld (hl),a
        xor a
        ret
spec_ro:
        ld a,EROFS
        scf
        ret

; spec_chown - only terminals can change owner (login does it, root only)
spec_chown:
        ld a,(n_fs)
        cp FS_M4FS
        jr z,m4_chown
        cp FS_DEVFS
        jr nz,spec_ro
        call is_root
        jp nz,vfs_eperm
        ld hl,(n_rest)
        call dev_lookup
        ret c
        call dev_term
        jr c,spec_ro
        ld hl,(co_uid)
        ld a,h
        and l
        inc a
        jr z,.done
        ld (ix+T_UID),l
        ld (ix+T_UID+1),h
.done   xor a
        ret

;-----------------------------------------------------------------------------
; file table
;-----------------------------------------------------------------------------
; file_ptr - A = file table index -> HL = entry
file_ptr:
        ld l,a
        ld h,0
        add hl,hl
        add hl,hl
        add hl,hl
        ld de,filetab
        add hl,de
        ret

; fd_file - A = descriptor of the current process -> IY = file entry,
; A = file table index. CF=1 A=EBADF. Preserves HL, BC.
fd_file:
        cp NFD
        jr nc,.bad
        push hl
        push de
        ld hl,(cur_proc)
        ld de,P_FDS
        add hl,de
        ld e,a
        ld d,0
        add hl,de
        ld a,(hl)
        cp #FF
        jr z,.bad2
        push af
        call file_ptr
        push hl
        pop iy
        pop af
        pop de
        pop hl
        or a
        ret
.bad2   pop de
        pop hl
.bad    ld a,EBADF
        scf
        ret

; file_new - open a file object and a descriptor for it.
;   A = type, HL = id, DE = position, C = aux, (op_flags) = flags
; out: A = fd. CF=1 A=errno
file_new:
        ld (fn_type),a
        ld (fn_id),hl
        ld (fn_pos),de
        ld a,c
        ld (fn_aux),a
        ld hl,(cur_proc)                ; lowest free descriptor
        ld de,P_FDS
        add hl,de
        ld b,NFD
        ld c,0
.fd     ld a,(hl)
        cp #FF
        jr z,.gotfd
        inc hl
        inc c
        djnz .fd
        ld a,EMFILE
        scf
        ret
.gotfd  push hl
        push bc
        ld iy,filetab
        ld b,NFILE
        ld c,0
        ld de,F_SIZE
.ft     ld a,(iy+F_TYPE)
        or a
        jr z,.gotft
        add iy,de
        inc c
        djnz .ft
        pop bc
        pop hl
        ld a,ENFILE
        scf
        ret
.gotft  ld a,(fn_type)
        ld (iy+F_TYPE),a
        ld a,(op_flags)
        ld (iy+F_FLAGS),a
        ld (iy+F_REF),1
        ld hl,(fn_id)
        ld (iy+F_ID),l
        ld (iy+F_ID+1),h
        ld hl,(fn_pos)
        ld (iy+F_POS),l
        ld (iy+F_POS+1),h
        ld a,(fn_aux)
        ld (iy+F_AUX),a
        ld a,c
        pop bc
        pop hl
        ld (hl),a
        ld a,c
        or a
        ret

; fd_close - close descriptor A of the current process (no error if closed)
fd_close:
        cp NFD
        ret nc
        ld hl,(cur_proc)
        ld de,P_FDS
        add hl,de
        ld e,a
        ld d,0
        add hl,de
        ld a,(hl)
        ld (hl),#FF
        cp #FF
        ret z
; file_unref - drop one reference to file table entry A
file_unref:
        call file_ptr
        push hl
        pop iy
        dec (iy+F_REF)
        ret nz
        ld a,(iy+F_TYPE)
        ld (iy+F_TYPE),0
        cp FT_PIPE
        jr z,.pipe
        cp FT_PROC
        jr z,.proc
        cp FT_M4
        jr z,.m4
        cp FT_SOCK
        jr z,.sock
        cp FT_CPM
        jr z,.cpm
        cp FT_M4DIR
        ret nz
        FARCALL m4d_close
        ret
.cpm    ld a,(iy+F_ID)
        FARCALL cpm_close
        ret
.proc   ld l,(iy+F_ID)
        ld h,(iy+F_ID+1)
        ld a,h
        inc a
        ret z                           ; a /proc directory: no snapshot page
        jp pg_free
.m4     ld a,(iy+F_ID)
        FARCALL m4f_close
        ret
.sock   ld a,(iy+F_ID)
        FARCALL sock_close
        ret
.pipe   ld a,(iy+F_ID)
        call pipe_ix
        bit 1,(iy+F_FLAGS)              ; O_WRONLY
        jr nz,.wr
        dec (ix+PP_RD)
        jr .pw
.wr     dec (ix+PP_WR)
.pw     push ix
        pop hl
        call wakeup
        ld a,(ix+PP_RD)
        or (ix+PP_WR)
        ret nz
        ld l,(ix+PP_PAGE)
        ld h,(ix+PP_PAGE+1)
        ld (ix+PP_PAGE),0
        ld (ix+PP_PAGE+1),0
        jp pg_free

sys_close:
        push af
        call fd_file
        pop bc
        ret c
        ld a,b
        call fd_close
        xor a
        ret

; dup2(A = old fd, B = new fd)
sys_dup2:
        ld c,a
        ld a,b
        cp NFD
        jr nc,.bad
        ld a,c
        push bc
        call fd_file                    ; A = file index
        pop bc
        ret c
        ld d,a
        ld a,b
        cp c
        jr z,.same
        push de
        push bc
        call fd_close
        pop bc
        pop de
        ld hl,(cur_proc)
        ld a,P_FDS
        add a,b
        ld e,a
        ld a,d
        ld d,0
        add hl,de
        ld (hl),a
        call file_ptr
        inc hl
        inc hl
        inc (hl)
.same   xor a
        ret
.bad    ld a,EBADF
        scf
        ret

;-----------------------------------------------------------------------------
; open(HL = path, B = flags, DE = mode for O_CREAT) -> A = fd
;-----------------------------------------------------------------------------
sys_open:
        ld a,b
        ld (op_flags),a
        ld (op_mode),de
        call lookup_user
        jp c,.missing
        ld a,(n_fs)
        cp FS_RAMFS
        jp z,.ram
        cp FS_DEVFS
        jr z,.dev
        cp FS_BINFS
        jr z,.bin
        cp FS_PROCFS
        jr z,.proc
        push af
        call .want                      ; m4fs (PERM.SAV), cpmfs (root:users
        ld a,c                          ; rwxrwxr-x)
        call m4_perm
        pop de
        ret c
        ld hl,(n_rest)
        ld a,(op_flags)
        ld c,a
        ld a,d
        cp FS_CPMFS
        jr z,.cpm
        FARCALL m4fs_open               ; -> A = type, HL = id; CF = error
        jr .spec
.cpm    FARCALL cpmfs_open
.spec   ret c
        ld de,0
        ld c,0
        jp file_new
.proc   ld hl,(n_rest)
        FARCALL procfs_open             ; -> HL = page (or dir id), C = size
        ret c
        ld a,FT_PROC
        ld de,0
        jp file_new
.bin    ld a,(op_flags)
        and O_WRONLY
        jp nz,spec_ro
        ld hl,(n_rest)
        ld a,(hl)
        or a
        ld c,#FF                        ; the directory
        jr z,.binok
        ld a,(n_mroot)
        ld c,a
        call bin_lookup
        ret c
        ld c,a
.binok  ld hl,(n_mroot)
        ld a,FT_BIN
        ld de,0
        jp file_new
.dev    ld hl,(n_rest)
        call dev_lookup
        ret c
        cp #FF
        jr z,.devdir
        push af
        call .want
        pop af
        push af
        call dev_perm
        pop bc
        ret c
        ld a,b                          ; a terminal must exist
        push af
        call dev_term
        pop bc
        jr nc,.devok
        cp ENOTTY
        scf
        ret nz
.devok  ld l,b
        ld h,0
        ld a,FT_DEV
        ld de,0
        ld c,0
        jp file_new
.devdir ld hl,0
        ld a,FT_DEV
        ld de,0
        ld c,#FF
        jp file_new
.ram    ld a,(op_flags)
        and O_EXCL
        ld a,EEXIST
        scf
        ret nz
        ld hl,(n_ino)
        call iget
        ld a,(ino+I_MODE+1)
        and #F0
        cp S_IFDIR >> 8
        jr nz,.file
        ld a,(op_flags)
        and O_WRONLY
        ld a,EISDIR
        scf
        ret nz
        ld hl,op_flags                  ; remembered in the file object:
        set 7,(hl)                      ; read() refuses directories
.file   call .want
        ld a,c
        call iperm
        ret c
        ld a,(op_flags)
        and O_TRUNC|O_WRONLY
        cp O_TRUNC|O_WRONLY
        call z,rf_trunc
        ld de,0
        ld a,(op_flags)
        and O_APPEND
        jr z,.mk
        ld de,(ino+I_SIZE)
.mk     ld hl,(n_ino)
        ld a,(op_flags)
        rlca
        and 1
        ld c,a                          ; aux = 1 for a directory
        ld a,(op_flags)
        and #7F
        ld (op_flags),a
        ld a,FT_RAMFS
        jp file_new
.missing
        cp ENOENT
        scf
        ret nz
        ld a,(n_last)
        or a
        ld a,ENOENT
        scf
        ret z
        ld a,(op_flags)
        and O_CREAT
        ld a,ENOENT
        scf
        ret z
        ld de,(op_mode)
        ld a,d
        and #0F
        or S_IFREG >> 8
        ld d,a
        call create_node
        ret c
        ld (n_ino),hl
        ld de,0
        jr .mk
.want   ld c,0                          ; access bits from the open flags
        ld a,(op_flags)
        bit 0,a
        jr z,.w1
        ld c,4
.w1     bit 1,a
        ret z
        inc c
        inc c
        ret

;-----------------------------------------------------------------------------
; read(A = fd, HL = buffer, BC = length) -> BC = bytes read
;-----------------------------------------------------------------------------
sys_read:
        call fd_file
        ret c
        bit 0,(iy+F_FLAGS)
        jp z,io_ebadf
        ld a,(iy+F_TYPE)
        cp FT_RAMFS
        jr z,.ram
        cp FT_DEV
        jp z,dev_read
        cp FT_PIPE
        jp z,pipe_read
        cp FT_PROC
        jr z,.proc
        cp FT_M4
        jr z,.m4
        cp FT_SOCK
        jr z,.sock
        cp FT_CPM
        jr z,.cpm
        ld bc,0                         ; binfs entries have no contents
        xor a
        ret
.cpm    ld a,(iy+F_ID)
        FARCALL cpm_read
        ret
.m4     ld a,(iy+F_ID)
        FARCALL m4f_read
        ret
.sock   call sock_limit
        FARCALL sock_read
        ret
.ram    bit 0,(iy+F_AUX)
        ld a,EISDIR
        scf
        ret nz
        ld (rw_buf),hl
        ld (rw_len),bc
        ld l,(iy+F_ID)
        ld h,(iy+F_ID+1)
        ld (rw_ino),hl
        ld l,(iy+F_POS)
        ld h,(iy+F_POS+1)
        ld (rw_pos),hl
        push iy
        call rf_read
        pop iy
        ld hl,(rw_pos)
        ld (iy+F_POS),l
        ld (iy+F_POS+1),h
        ld bc,(rw_cnt)
        xor a
        ret
.proc   ld a,(iy+F_AUX)                 ; snapshot page: F_AUX = text length
        sub (iy+F_POS)
        jr z,.pe
        ld e,a                          ; available
        ld a,b
        or a
        jr nz,.pa
        ld a,c
        cp e
        jr nc,.pa
        ld e,a
.pa     ld a,e
        cp 129
        jr c,.pb
        ld e,128
.pb     ld c,e
        ld b,0
        push hl
        push bc
        ld l,(iy+F_ID)
        ld h,(iy+F_ID+1)
        ld a,(iy+F_POS)
        ld de,kbuf
        call far_rd
        pop bc
        pop de
        ld a,(iy+F_POS)
        add a,c
        ld (iy+F_POS),a
        push bc
        ld hl,kbuf
        call uto
        pop bc
        xor a
        ret
.pe     ld bc,0
        xor a
        ret
io_ebadf:
        ld a,EBADF
        scf
        ret

;-----------------------------------------------------------------------------
; write(A = fd, HL = buffer, BC = length) -> BC = bytes written
;-----------------------------------------------------------------------------
sys_write:
        call fd_file
        ret c
        bit 1,(iy+F_FLAGS)
        jr z,io_ebadf
        ld a,(iy+F_TYPE)
        cp FT_RAMFS
        jr z,.ram
        cp FT_DEV
        jp z,dev_write
        cp FT_PIPE
        jp z,pipe_write
        cp FT_M4
        jr z,.m4
        cp FT_SOCK
        jr z,.sock
        cp FT_CPM
        jp nz,io_ebadf
        ld a,(iy+F_ID)
        FARCALL cpm_write
        ret
.m4     ld a,(iy+F_ID)
        FARCALL m4f_write
        ret
.sock   push hl                         ; the time limit of a write: F_AUX units of 16 jiffies
        ld l,(iy+F_AUX)
        ld h,0
        ld a,l
        or a
        jr z,.wlim
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,hl
        inc hl
.wlim   ld (ns_left),hl
        pop hl
        ld a,(iy+F_ID)
        FARCALL sock_write
        ret
.ram    ld (rw_buf),hl
        ld (rw_len),bc
        ld l,(iy+F_ID)
        ld h,(iy+F_ID+1)
        ld (rw_ino),hl
        ld l,(iy+F_POS)
        ld h,(iy+F_POS+1)
        ld (rw_pos),hl
        bit 4,(iy+F_FLAGS)              ; O_APPEND: always at the end
        jr z,.go
        push iy
        ld hl,(rw_ino)
        call iget
        pop iy
        ld hl,(ino+I_SIZE)
        ld (rw_pos),hl
.go     push iy
        call rf_write
        pop iy
        ret c
        ld hl,(rw_pos)
        ld (iy+F_POS),l
        ld (iy+F_POS+1),h
        ld bc,(rw_cnt)
        xor a
        ret

; seek(A = fd, HL = absolute position; for a file of the SD card DE:HL, which
; may be beyond 64K)
sys_seek:
        call fd_file
        ret c
        ld a,(iy+F_TYPE)
        cp FT_RAMFS
        jr z,.ok
        cp FT_PROC
        jr z,.ok
        cp FT_M4
        jr z,.m4
        ld a,ESPIPE
        scf
        ret
.m4     ld a,(iy+F_ID)
        FARCALL m4f_seek
        ret
.ok     ld (iy+F_POS),l
        ld (iy+F_POS+1),h
        xor a
        ret

; fstat(A = fd, DE = 16 byte buffer)
sys_fstat:
        call fd_file
        ret c
        push de
        ld a,(iy+F_TYPE)
        cp FT_RAMFS
        jr nz,.n1
        ld l,(iy+F_ID)
        ld h,(iy+F_ID+1)
        call stat_inode
        jr .out
.n1     cp FT_DEV
        jr nz,.n2
        ld a,(iy+F_AUX)
        cp #FF
        jr z,.dd
        ld a,(iy+F_ID)
.dd     call dev_stat
        jr .out
.n2     ld hl,statbuf                   ; pipes, sockets, snapshots
        ld b,16
.zero   ld (hl),0
        inc hl
        djnz .zero
        ld hl,S_IFIFO | #180
        ld (statbuf+ST_MODE),hl
.out    pop de
        jp stat_out

;-----------------------------------------------------------------------------
; readdir(A = fd, HL = 15 byte buffer) -> A = 1 and a name, or A = 0 at end
;-----------------------------------------------------------------------------
sys_readdir:
        call fd_file
        ret c
        push hl                         ; user buffer
        ld a,(iy+F_TYPE)
        cp FT_RAMFS
        jp z,.ram
        cp FT_DEV
        jr z,.dev
        cp FT_BIN
        jr z,.bin
        cp FT_PROC
        jr z,.proc
        cp FT_M4DIR
        jr z,.m4
        cp FT_CPMDIR
        jr z,.cpm
        pop hl
        ld a,ENOTDIR
        scf
        ret
.cpm    ld a,(iy+F_POS)                 ; where the listing is
        FARCALL cpmfs_readdir           ; name -> kbuf, CF=1 at the end
        jp c,.named
        ld (iy+F_POS),a
        or a
        jp .named
.m4     FARCALL m4fs_readdir            ; name -> kbuf, CF=1 at the end
        jp .named
.proc   ld l,(iy+F_ID)                  ; directory id
        ld h,(iy+F_ID+1)
        ld a,(iy+F_POS)
        inc (iy+F_POS)
        FARCALL procfs_readdir          ; name in kbuf; CF = end, A = 1 skip
        jp c,.named
        or a
        jr nz,.proc                     ; an unused process slot: next index
        jp .named
.dev    ld a,(iy+F_POS)
        cp NDEV
        jp nc,.end
        inc (iy+F_POS)
        ld l,a
        ld h,0
        add hl,hl
        add hl,hl
        add hl,hl
        ld de,dev_names
        add hl,de
        jr .copy8
.bin    ld a,(iy+F_POS)                 ; next program of this directory
        inc (iy+F_POS)
        call prog_ptr
        ld a,(hl)
        or a
        jp z,.end
        push hl
        ld de,PG_DIR
        add hl,de
        ld a,(hl)
        pop hl
        cp (iy+F_ID)
        jr nz,.bin
        ld de,kbuf                      ; program names: nine characters
        ld bc,9
        ldir
        xor a
        ld (de),a
        jr .named
.copy8  ld de,kbuf
        ld bc,8
        ldir
        xor a
        ld (de),a
        jr .named
.ram    ld l,(iy+F_ID)
        ld h,(iy+F_ID+1)
        push iy
        call iget
        pop iy
.rnext  ld l,(iy+F_POS)
        ld h,(iy+F_POS+1)
        ld de,(ino+I_SIZE)
        or a
        sbc hl,de
        jr nc,.end
        ld c,(iy+F_POS+1)
        ld b,0
        push iy
        call rf_page
        pop iy
        jr c,.end
        ld a,(iy+F_POS)
        ld de,kbuf
        ld bc,16
        call far_rd
        ld l,(iy+F_POS)
        ld h,(iy+F_POS+1)
        ld de,16
        add hl,de
        ld (iy+F_POS),l
        ld (iy+F_POS+1),h
        ld hl,(kbuf+14)
        ld a,h
        or l
        jr z,.rnext
        xor a
        ld (kbuf+14),a
        or a                            ; CF = 0
.named  jr c,.end
        pop de
        ld hl,kbuf
        ld bc,15
        call uto
        ld a,1
        or a
        ret
.end    pop hl
        xor a
        ret

;-----------------------------------------------------------------------------
; pipes: a 256 byte ring in one pool page
;-----------------------------------------------------------------------------
PP_PAGE         equ 0
PP_HEAD         equ 2
PP_CNT          equ 3           ; 0..256 (2 bytes)
PP_RD           equ 5
PP_WR           equ 6
PP_SIZE         equ 8

pipe_ix:
        ld l,a
        ld h,0
        add hl,hl
        add hl,hl
        add hl,hl
        ld de,pipes
        add hl,de
        push hl
        pop ix
        ret

; pipe() -> A = read fd, B = write fd
sys_pipe:
        ld ix,pipes
        ld b,NPIPE
        ld c,0
        ld de,PP_SIZE
.find   ld a,(ix+PP_PAGE)
        or (ix+PP_PAGE+1)
        jr z,.got
        add ix,de
        inc c
        djnz .find
        ld a,ENFILE
        scf
        ret
.got    push bc
        call pg_alloc
        pop bc
        jr nc,.page
        ld a,ENOMEM
        ret
.page   ld (ix+PP_PAGE),l
        ld (ix+PP_PAGE+1),h
        xor a
        ld (ix+PP_HEAD),a
        ld (ix+PP_CNT),a
        ld (ix+PP_CNT+1),a
        inc a
        ld (ix+PP_RD),a
        ld (ix+PP_WR),a
        ld a,O_RDONLY
        ld (op_flags),a
        ld l,c
        ld h,0
        push hl
        ld a,FT_PIPE
        ld de,0
        ld c,0
        call file_new
        pop hl
        jr c,.fail
        push af
        ld a,O_WRONLY
        ld (op_flags),a
        ld a,FT_PIPE
        ld de,0
        ld c,0
        call file_new
        jr c,.fail2
        ld b,a
        pop af
        or a
        ret
.fail2  pop bc
        push af
        ld a,b
        call fd_close
        pop af
        scf
        ret
.fail   ld (ix+PP_PAGE),0
        ld (ix+PP_PAGE+1),0
        scf
        ret

; pipe_read - IY = file, HL = user buffer, BC = length
pipe_read:
        ld a,(iy+F_ID)
        push hl
        call pipe_ix
        pop hl
.wait   ld a,(ix+PP_CNT)
        or (ix+PP_CNT+1)
        jr nz,.data
        ld a,(ix+PP_WR)
        or a
        jr nz,.sleep
        ld bc,0                         ; no writers left: end of file
        xor a
        ret
.sleep  push hl
        push bc
        push ix
        pop hl
        ld de,0
        call ksleep
        pop bc
        pop hl
        jr nc,.wait
        ret
.data   ld a,b                          ; n = min(len, count, 128, to ring end)
        or a
        jr z,.l1
        ld c,128
.l1     ld a,c
        cp 129
        jr c,.l2
        ld c,128
.l2     ld a,(ix+PP_CNT+1)
        or a
        jr nz,.l3
        ld a,(ix+PP_CNT)
        cp c
        jr nc,.l3
        ld c,a
.l3     ld a,(ix+PP_HEAD)
        neg
        jr z,.l4
        cp c
        jr nc,.l4
        ld c,a
.l4     ld b,0
        push hl
        push bc
        ld l,(ix+PP_PAGE)
        ld h,(ix+PP_PAGE+1)
        ld a,(ix+PP_HEAD)
        ld de,kbuf
        call far_rd
        pop bc
        ld a,(ix+PP_HEAD)
        add a,c
        ld (ix+PP_HEAD),a
        ld l,(ix+PP_CNT)
        ld h,(ix+PP_CNT+1)
        or a
        sbc hl,bc
        ld (ix+PP_CNT),l
        ld (ix+PP_CNT+1),h
        pop de
        push bc
        ld hl,kbuf
        call uto
        push ix
        pop hl
        call wakeup
        pop bc
        xor a
        ret

; pipe_write - IY = file, HL = user buffer, BC = length. Blocks until all
; is written; a pipe without readers raises SIGPIPE (fatal) and EPIPE.
pipe_write:
        ld a,(iy+F_ID)
        push hl
        call pipe_ix
        pop hl
        ld (pw_total),bc                ; safe: reloaded only before sleeping
        push bc                         ; total, returned at the end
.loop   ld a,b
        or c
        jp z,.done
        ld a,(ix+PP_RD)
        or a
        jp z,.epipe
        ld a,(ix+PP_CNT+1)
        or a
        jr z,.room
        push hl                         ; full: wait for a reader
        push bc
        push ix
        pop hl
        ld de,0
        call ksleep
        pop bc
        pop hl
        jr nc,.loop
        pop de
        ret
.room   push bc                         ; n = min(len, free, 128, to ring end)
        ld a,b
        or a
        jr z,.r1
        ld c,128
.r1     ld a,c
        cp 129
        jr c,.r2
        ld c,128
.r2     ld a,(ix+PP_CNT)                ; free = 256 - count
        neg
        jr z,.r3
        cp c
        jr nc,.r3
        ld c,a
.r3     ld a,(ix+PP_HEAD)               ; tail = head + count
        add a,(ix+PP_CNT)
        ld e,a
        neg
        jr z,.r4
        cp c
        jr nc,.r4
        ld c,a
.r4     ld b,0
        push de                         ; E = tail
        push hl
        push bc
        ld de,kbuf
        call ufrom
        pop bc
        pop hl
        pop de
        push hl
        push bc
        ld a,e
        ld l,(ix+PP_PAGE)
        ld h,(ix+PP_PAGE+1)
        ld de,kbuf
        call far_wr
        pop bc
        ld l,(ix+PP_CNT)
        ld h,(ix+PP_CNT+1)
        add hl,bc
        ld (ix+PP_CNT),l
        ld (ix+PP_CNT+1),h
        push bc
        push ix
        pop hl
        call wakeup
        pop bc                          ; chunk
        pop hl                          ; user address
        add hl,bc
        ex (sp),hl                      ; HL = remaining before this chunk
        or a
        sbc hl,bc
        ld b,h
        ld c,l
        pop hl
        jp .loop
.done   pop bc
        xor a
        ret
.epipe  pop bc
        ld ix,(cur_proc)
        ld (ix+P_SIG),13                ; SIGPIPE
        ld a,EPIPE
        scf
        ret

;-----------------------------------------------------------------------------
; character devices
;-----------------------------------------------------------------------------
; dev_read - IY = file, HL = user buffer, BC = length
dev_read:
        ld a,(iy+F_AUX)
        cp #FF
        ld a,EISDIR
        scf
        ret z
        ld a,(iy+F_ID)
        cp DEV_NULL
        jr z,.eof
        cp DEV_ZERO
        jr z,.zero
        cp DEV_MEM
        jr z,.mem
        cp DEV_KMSG
        jr z,.kmsg
        push hl
        push bc
        call dev_term
        pop bc
        pop hl
        jp nc,tty_read
        ld a,(iy+F_ID)                  ; rtc, m4, net0, mouse, fd0: text
        ld e,(iy+F_POS)
        FARCALL devtext_read
        ret c
        ld a,(iy+F_POS)
        add a,c
        ld (iy+F_POS),a
        xor a
        ret
.eof    ld bc,0
        xor a
        ret
.zero   push bc
        push hl
        ld hl,kbuf
        ld b,128
.zl     ld (hl),0
        inc hl
        djnz .zl
        pop de
        pop bc
        ld a,b
        or a
        jr nz,.z128
        ld a,c
        cp 129
        jr c,.zc
.z128   ld bc,128
.zc     push bc
        ld hl,kbuf
        call uto
        pop bc
        xor a
        ret
.mem    ld a,b                          ; /dev/mem: kernel address space at
        or a                            ; the file position (root: mode 0640)
        jr nz,.m128
        ld a,c
        cp 129
        jr c,.mc
.m128   ld bc,128
.mc     push bc
        ex de,hl
        ld l,(iy+F_POS)
        ld h,(iy+F_POS+1)
        push hl
        push de
        ld de,kbuf
        ldir
        pop de
        pop hl
        pop bc
        add hl,bc
        ld (iy+F_POS),l
        ld (iy+F_POS+1),h
        push bc
        ld hl,kbuf
        call uto
        pop bc
        xor a
        ret
.kmsg   ld e,(iy+F_POS)
        ld d,(iy+F_POS+1)
        push iy
        call klog_read
        pop iy
        ld l,(iy+F_POS)
        ld h,(iy+F_POS+1)
        add hl,bc
        ld (iy+F_POS),l
        ld (iy+F_POS+1),h
        xor a
        ret

; dev_write - IY = file, HL = user buffer, BC = length
dev_write:
        ld a,(iy+F_ID)
        cp DEV_NULL
        jr z,.sink
        cp DEV_ZERO
        jr z,.sink
        cp DEV_KMSG
        jr z,.kmsg
        push hl
        push bc
        call dev_term
        pop bc
        pop hl
        jp nc,tty_write
        ld a,EINVAL
        scf
        ret
.sink   xor a
        ret
.kmsg   push bc                         ; a line for the kernel log
        ld a,b
        or a
        jr nz,.k120
        ld a,c
        cp 121
        jr c,.kc
.k120   ld bc,120
.kc     push bc
        ld de,kbuf
        call ufrom
        pop bc
        ld hl,kbuf
        add hl,bc
        ld (hl),0
        ld hl,kbuf
        call kputs
        pop bc
        xor a
        ret

; m4_perm - A = access wanted to n_rest on the SD card or the disc;
; m4_dperm - to its directory, to make or remove the name there. K2's
; m4_access gives the owner and mode: the card's from PERM.SAV (perm.asm),
; the disc's root:users rwxrwxr-x.
m4_dperm:
        ld a,#83
m4_perm:
        ld c,a
        ld a,(n_fs)
        ld hl,(n_rest)
        FARCALL m4_access
        ret c
st_perm:                                ; A = access to the owner and mode in statbuf
        ld hl,(statbuf+ST_UID)
        ld (pc_uid),hl
        ld hl,(statbuf+ST_GID)
        ld (pc_gid),hl
        ld de,(statbuf+ST_MODE)
        jp perm_check

; mnt_copy - A = mount table index: copy the entry to kbuf (for /proc/mounts,
; which is composed in kernel bank 2). CF=1 if the slot is unused.
mnt_copy:
        ld l,a
        ld h,0
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,hl
        ld de,mounts
        add hl,de
        ld a,(hl)
        inc hl
        or (hl)
        scf
        ret z
        dec hl
        ld de,kbuf
        ld bc,M_SIZE
        ldir
        or a
        ret

; klog_read - HL = user buffer, BC = max, DE = offset in the log.
; out: BC = bytes copied
klog_read:
        push hl
        ld hl,(klog_len)
        or a
        sbc hl,de
        jr c,.none
        jr z,.none
        ld a,h                          ; available -> at most 128, at most BC
        or a
        jr z,.a1
        ld l,128
.a1     ld a,l
        cp 129
        jr c,.a2
        ld a,128
.a2     ld l,a
        ld a,b
        or a
        jr nz,.a3
        ld a,c
        cp l
        jr nc,.a3
        ld l,a
.a3     ld c,l
        ld b,0
        ld a,c
        or a
        jr z,.none
        ld a,e
        neg                             ; do not cross the page seam
        jr z,.a4
        cp c
        jr nc,.a4
        ld c,a
.a4     push bc
        ld hl,(klog_page)
        ld a,l
        add a,d
        ld l,a
        ld a,e
        ld de,kbuf
        call far_rd
        pop bc
        pop de
        push bc
        ld hl,kbuf
        call uto
        pop bc
        ret
.none   pop hl
        ld bc,0
        ret

; klog(HL = buffer, BC = max, DE = offset) -> BC = bytes (dmesg)
sys_klog:
        call klog_read
        xor a
        ret

;-----------------------------------------------------------------------------
; ioctl(A = fd, B = request, C = argument, HL = argument) on terminals
;-----------------------------------------------------------------------------
sys_ioctl:
        push bc
        push hl
        call fd_file
        pop hl
        pop bc
        ret c
        ld a,(iy+F_TYPE)
        cp FT_SOCK
        jr nz,.nsock
        ld a,b
        cp SIOCSTIMEO
        jr nz,.swt
        ld (iy+F_POS),l                 ; the time limit of connect, accept and read on this
        ld (iy+F_POS+1),h               ; socket: HL jiffies (1: do not wait), 0: none
        xor a
        ret
.swt    cp SIOCSWTIMEO
        jr nz,.sstat
        ld (iy+F_AUX),c                 ; and of write: C units of 16 jiffies, 0: none
        xor a
        ret
.sstat  ld a,(iy+F_ID)                  ; sockets: FIONREAD style status
        FARCALL sock_ioctl
        ret
.nsock  cp FT_DEV
        jr nz,.notty
        ld a,(iy+F_ID)
        push bc
        push hl
        call dev_term
        pop hl
        pop bc
        ret c
        ld a,b
        cp TIOCGFLAGS
        jr z,.gflags
        cp TIOCSFLAGS
        jr z,.sflags
        cp TIOCSPGRP
        jr z,.spgrp
        cp TIOCGPGRP
        jr z,.gpgrp
        cp TIOCGWINSZ
        jr z,.winsz
        cp TIOCSLOGIN
        jr z,.login
        cp TIOCGTTY
        jr z,.gtty
        cp TIOCFLUSH
        jr z,.flush
        cp TIOCRDOUT
        jr z,.remote
        cp TIOCSTI
        jr z,.remote
.einval ld a,EINVAL
        scf
        ret
.remote bit 7,(ix+T_DESK)               ; the two ends of a remote terminal's
        jr z,.einval                    ; line, for its server: its owner, root
        push hl
        push bc
        FARCALL wm_owner                ; CF: neither
        pop bc
        pop hl
        jp c,vfs_eperm
        ld a,b
        cp TIOCSTI
        jp nz,rt_take
        ld a,c
        call term_input
        xor a
        ret
.notty  ld a,ENOTTY
        scf
        ret
.gflags ld a,(ix+T_LFLAGS)
        or a
        ret
.sflags ld (ix+T_LFLAGS),c
        bit TL_ICANON,c
        call z,canon_unedit
        call canon_drain
        xor a
        ret
.spgrp  ld (ix+T_PGID),c
        xor a
        ret
.gpgrp  ld a,(ix+T_PGID)
        or a
        ret
.winsz  ld b,(ix+T_W)
        ld c,(ix+T_H)
        xor a
        ret
.flush  xor a
        ld (ix+T_IQH),a
        ld (ix+T_IQT),a
        ld (ix+T_LLEN),a
        ld (ix+T_LRDY),a
        ret
.gtty   push ix
        pop hl
        ld de,-terms
        add hl,de
        add hl,hl
        add hl,hl
        add hl,hl
        ld a,h                          ; / 32
        or a
        ret
.login  push hl                         ; C = 1: session of uid HL starts
        push bc                         ; here; C = 0: it ends. Root only.
        call is_root
        pop bc
        pop hl
        jp nz,vfs_eperm
        ld a,c
        or a
        jr z,.logout
        ld (ix+T_UID),l
        ld (ix+T_UID+1),h
        ld (ix+T_LOGIN),1
        ld (ix+T_MODE),#90              ; 0620
        ld a,1
        ld (status_dirty),a
        xor a
        ret
.logout ld (ix+T_UID),a
        ld (ix+T_UID+1),a
        ld (ix+T_LOGIN),a
        ld (ix+T_PGID),a
        ld (ix+T_LFLAGS),(1<<TL_ICANON)|(1<<TL_ECHO)|(1<<TL_ISIG)
        ld a,1
        ld (status_dirty),a
        xor a
        ret

;-----------------------------------------------------------------------------
; vt(A = operation, B = argument) - virtual consoles
;   0  -> A = what the screen shows (0-5 tty1-6, 6-9 desktop 1-4),
;         B = last console, C = last desktop
;   1  switch to B (0-9)
;   2  -> A = bit mask of consoles activated without a session; cleared
;   3  create console B (0-5) and make it this process's terminal (root)
;   4  detach: this process gets no controlling terminal
;   5  attach: terminal B (0-5 tty, 6-13 pts) becomes the controlling terminal
;   6  -> A = first console that no process is using (openvt)
;-----------------------------------------------------------------------------
sys_vt:
        or a
        jr z,.get
        dec a
        jr z,.switch
        dec a
        jp z,.wanted
        dec a
        jp z,.setup
        dec a
        jp z,.detach
        dec a
        jr z,.attach
        dec a
        jr z,.unused
        ld a,EINVAL
        scf
        ret
.unused ld b,0                          ; 6: first console nothing runs on
.ul     call tty_busy
        jr z,.ufound
        inc b
        ld a,b
        cp NVT
        jr c,.ul
        ld a,EBUSY
        scf
        ret
.ufound ld a,b
        or a
        ret
.attach ld a,b                          ; 5: make terminal B (0-13) this
        cp NTERM                        ; process's controlling terminal.
        jp nc,.inval                    ; Only its owner or root may.
        push ix
        call term_ix
        bit TF_USED,(ix+T_FLAGS)
        jr z,.anone
        ld e,(ix+T_UID)
        ld d,(ix+T_UID+1)
        ld a,(ix+T_DESK)
        and #7F                         ; (a remote terminal: no desktop)
        ld c,a
        pop ix
        call is_root
        jr z,.aok
        ld a,(ix+P_RUID)
        cp e
        jp nz,vfs_eperm
        ld a,(ix+P_RUID+1)
        cp d
        jp nz,vfs_eperm
.aok    ld (ix+P_TTY),b
        ld (ix+P_WSID),c
        xor a
        ret
.anone  pop ix
        ld a,ENXIO
        scf
        ret
.get    ld a,(cur_vt)
        ld b,a
        ld a,(cur_desk)
        ld c,a
        ld a,(disp_cur)
        or a
        ret
.switch ld a,b
        cp NVT+NDESK
        jr nc,.inval
        inc a
        ld (vt_request),a
        ld a,1
        ld (softirq_pend),a
        xor a
        ret
.wanted ld a,(vt_wanted)
        ld b,a
        xor a
        ld (vt_wanted),a
        ld a,b
        or a
        ret
.setup  call is_root
        jp nz,vfs_eperm
        ld a,b
        cp NVT
        jr nc,.inval
        call tty_busy
        ld a,EBUSY
        scf
        ret nz
        ld a,b
        push bc
        call vt_create
        pop bc
        jr c,.nomem
        ld ix,(cur_proc)
        ld (ix+P_TTY),b
        ld (ix+P_WSID),0
        xor a
        ret
.detach ld (ix+P_TTY),#FF
        xor a
        ret
.nomem  ld a,ENOMEM
        scf
        ret
.inval  ld a,EINVAL
        scf
        ret

; tty_busy - B = terminal -> NZ if some process has it as controlling tty
tty_busy:
        ld hl,proctab
        ld de,P_SIZE
        ld c,NPROC
.loop   ld a,(hl)
        or a
        jr z,.next
        push hl
        push de
        ld de,P_TTY
        add hl,de
        ld a,(hl)
        pop de
        pop hl
        cp b
        jr nz,.next
        or 1
        ret
.next   add hl,de
        dec c
        jr nz,.loop
        xor a
        ret

sys_wm:
        FARCALL wm_call
        ret

;-----------------------------------------------------------------------------
; mount(HL = source, DE = directory, B = fs type, C = flags) - root only.
; (mount(8) is setuid root and enforces the "user" option of /etc/fstab.)
;-----------------------------------------------------------------------------
sys_mount:
        ld (ma_src),hl
        push bc
        push de
        call is_root
        pop hl                          ; directory
        pop bc
        jp nz,vfs_eperm
        push bc
        call lookup_user
        pop bc
        jr nc,.have
        ret                             ; mount point must exist
.have   ld a,(n_fs)
        cp FS_RAMFS
        ld a,EBUSY
        scf
        ret nz
        ld a,b
        cp FS_RAMFS
        jr z,.tmpfs
        cp FS_M4FS
        jr z,.m4
        cp FS_CPMFS
        jr z,.cpm
        cp FS_DEVFS
        jr z,.plain
        cp FS_PROCFS
        jr z,.plain
        ld a,ENODEV
        scf
        ret
.cpm    push bc
        FARCALL cpm_mount               ; the disc in drive A: read it in
        pop bc
        ret c
        ld a,FS_CPMFS
        ld hl,0
        call mnt_add
        ret nc
        push af
        FARCALL cpm_umount
        pop af
        ret
.m4     ld hl,(ma_src)                  ; the top of the card or a folder of it
        push bc
        FARCALL m4_mnt
        pop bc
        ret c
        ld a,FS_M4FS
        jp mnt_add
.plain  ld hl,0
        jp mnt_add
.tmpfs  push bc
        ld de,S_IFDIR | #3FF
        call ialloc
        pop bc
        ret c
        ld a,FS_RAMFS
        jp mnt_add

; umount(HL = directory) - root only
sys_umount:
        push hl
        call is_root
        pop hl
        jp nz,vfs_eperm
        ld de,kpath1
        call ustr
        ret c
        call path_abs
        ret c
        ld iy,mounts
        ld b,NMOUNT
.find   ld a,(iy+M_INO)
        or (iy+M_INO+1)
        jr z,.next
        push iy
        pop hl
        ld de,M_PATH
        add hl,de
        ld de,kabs
        push bc
        call strcmp
        pop bc
        jr z,.found
.next   ld de,M_SIZE
        add iy,de
        djnz .find
        ld a,EINVAL
        scf
        ret
.found  ld a,(iy+M_FS)
        cp FS_CPMFS
        jr nz,.notfd
        push iy
        FARCALL cpm_umount              ; EBUSY while files on it are open
        pop iy
        ret c
        jr .drop
.notfd  cp FS_RAMFS
        jr nz,.drop
        ld l,(iy+M_ROOT)                ; tmpfs: must be empty
        ld h,(iy+M_ROOT+1)
        push hl
        ld de,str_nomatch
        call dir_lookup
        pop hl
        ld a,(dl_used)
        or a
        ld a,EBUSY
        scf
        ret nz
        call iget
        call ifree
.drop   ld (iy+M_INO),0
        ld (iy+M_INO+1),0
        xor a
        ret

;-----------------------------------------------------------------------------
; sysinfo(A = selector, C = index, HL = buffer)
;-----------------------------------------------------------------------------
sys_sysinfo:
        ex de,hl                        ; DE = user buffer
        or a
        jr z,.mem
        dec a
        jr z,.proc
        dec a
        jp z,.term
        dec a
        jp z,.uname
        dec a
        jp z,.bank
        dec a
        jp z,.mount
        dec a
        jp z,.hw
        dec a
        jp z,.load
        ld a,c                          ; SI_STRERR
        FARCALL strerror_copy
        ret
.mem    ld hl,si_buf                    ; ram_kb, pages total/free, banks,
        push de                         ; free HIGH pages, processes
        ld de,(ram_kb)
        call .w
        ld de,(pages_total)
        call .w
        ld de,(pages_free)
        call .w
        ld a,(nbanks)
        ld (hl),a
        inc hl
        push hl
        ld hl,high_map
        ld a,(high_npg)
        ld b,a
        ld c,0
.hc     ld a,(hl)
        or a
        jr nz,.hn
        inc c
.hn     inc hl
        djnz .hc
        pop hl
        ld (hl),c
        inc hl
        ld a,(nprocs)
        ld (hl),a
        inc hl
        ld a,(sw_pages)                 ; swap: pages of the map (32K each),
        ld (hl),a                       ; slots in use
        inc hl
        ld de,(sw_used)
        call .w
        pop de
        ld hl,si_buf
        ld bc,12
        jp .out
.w      ld (hl),e
        inc hl
        ld (hl),d
        inc hl
        ret
.proc   ld a,c
        cp NPROC
        jp nc,.inval
        push de
        call proc_ix
        pop de
        push ix
        pop hl
        ld bc,P_SIZE
        jp .out
.term   ld a,c
        cp NTERM
        jp nc,.inval
        call term_ix
        push ix
        pop hl
        ld bc,T_SIZE
        jp .out
.uname  ld hl,str_uname
        ld bc,str_uname_end-str_uname
        jp .out
.bank   ld a,(nbanks)                   ; descriptor, owner, free pages
        ld b,a
        ld a,c
        cp b
        jp nc,.inval
        ld b,0
        ld hl,bank_tab
        add hl,bc
        ld a,(hl)
        ld (si_buf),a
        ld hl,bank_own
        add hl,bc
        ld a,(hl)
        ld (si_buf+1),a
        ld hl,bank_free
        add hl,bc
        ld a,(hl)
        ld (si_buf+2),a
        ld hl,si_buf
        ld bc,3
        jr .out
.mount  ld a,c
        cp NMOUNT
        jr nc,.inval
        ld l,a
        ld h,0
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,hl
        ld bc,mounts
        add hl,bc
        ld bc,M_SIZE
        jr .out
.hw     ld hl,hw_m4                     ; hw_m4, hw_sf2, mouse, clock source
        ld a,(hl)
        ld (si_buf),a
        ld a,(hw_sf2)
        ld (si_buf+1),a
        ld a,(mouse_on)
        ld (si_buf+2),a
        ld a,(clk_src)
        ld (si_buf+3),a
        ld a,(boot_dev)
        ld (si_buf+4),a
        ld hl,si_buf
        ld bc,5
        jr .out
.load   di                              ; jiffies and idle ticks, for top
        ld hl,(jiffies)
        ld (si_buf),hl
        ld hl,(jiffies+2)
        ld (si_buf+2),hl
        ld hl,(idle_ticks)
        ld (si_buf+4),hl
        ei
        ld hl,si_buf
        ld bc,6
.out    push de                         ; the source may be inside this bank:
        ld de,kbuf                      ; bounce it through kernel memory
        push bc
        ldir
        pop bc
        pop de
        ld hl,kbuf
        call uto
        xor a
        ret
.inval  ld a,EINVAL
        scf
        ret
str_uname:
        db "LinCPC",0                   ; sysname
        include "../release.asm"        ; release: package base's version
        db "#1 PREEMPT Z80 Mode-2",0    ; version
        db "z80",0                      ; machine
str_uname_end:

; time(HL = buffer for year(2) month day hour min sec src) / stime (root)
sys_time:
        ex de,hl
        ld hl,clock
        ld bc,8
        call uto
        ld hl,(uptime_sec)
        xor a
        ret
sys_stime:
        push hl
        call is_root
        pop hl
        jp nz,vfs_eperm
        ld de,kpath2
        ld bc,7
        call ufrom
        FARCALL clock_set               ; validates kpath2, sets clock + RTC
        ret

; ---- network: descriptors here, the M4 socket work in kernel bank 2 ----------
; fd_sock - A = fd -> A = M4 socket number, and its time limit in ns_left.
; CF=1 A=errno
fd_sock:
        call fd_file
        ret c
        ld a,(iy+F_TYPE)
        cp FT_SOCK
        ld a,EBADF
        scf
        ret nz
; sock_limit - the time limit of socket IY to ns_left -> A = M4 socket number.
; Keeps the other registers.
sock_limit:
        push hl
        ld l,(iy+F_POS)
        ld h,(iy+F_POS+1)
        ld (ns_left),hl
        pop hl
        ld a,(iy+F_ID)
        or a
        ret
; socket(A = type: 1 TCP stream, 2 UDP datagram, 3 raw) -> A = fd
sys_socket:
        FARCALL net_socket              ; -> A = M4 socket
        ret c
        ld l,a
        ld h,0
        push hl
        ld a,O_RDWR
        ld (op_flags),a
        ld a,FT_SOCK
        ld de,0
        ld c,0
        call file_new
        pop hl
        ret nc
        push af                         ; no descriptor: give the socket back
        ld a,l
        FARCALL sock_close
        pop af
        scf
        ret
; connect(A = fd, HL = 4 byte address, DE = port)
sys_connect:
        push hl
        push de
        call fd_sock
        pop de
        pop hl
        ret c
        FARCALL net_connect
        ret
; bind(A = fd, DE = port)
sys_bind:
        push de
        call fd_sock
        pop de
        ret c
        FARCALL net_bind
        ret
sys_listen:
        call fd_sock
        ret c
        FARCALL net_listen
        ret
; accept(A = fd): waits for a peer; the listening socket becomes the
; connection (as on the M4), so the same fd is returned
sys_accept:
        push af
        call fd_sock
        pop bc
        ret c
        push bc
        FARCALL net_accept
        pop bc
        ret c
        ld a,b
        or a
        ret
sys_resolve:  FARCALL net_resolve
              ret
sys_netinfo:  FARCALL net_info
              ret
sys_netcfg:   FARCALL net_config
              ret
