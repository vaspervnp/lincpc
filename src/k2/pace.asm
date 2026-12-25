;=============================================================================
; LinCPC - the whole image written with a part of the Z80's time (plan item 153)
;
; fs_save (k1/vfs.asm) writes the root file system in one system call, and the
; kernel is not preemptible: the machine stood still until it ended, which is
; also what made the image one moment of the tree. Here the save sleeps
; sv_idle jiffies for every sv_work it worked (1 and 2: a third of the time;
; `ram -p`), and until it ends the system calls that would change the RAM
; file system wait, so that the tree stays as it was when the save began.
;
; With a RAM expansion only (kernel code after area_start: a plain 6128 gives
; these pages to the pool, and saves as before). sv_setup, at the boot, puts
; sync and reboot's gates into sys_table; a save puts in the others while it
; is written (sv_gates). fs_walk comes to sv_pause at the end of every page
; of a file it has written and before every file and directory (sv_idle <> 0).
;
;   - only what goes through sync() to an SD card: shutdown and reboot save
;     at once (sv_fast), and a disc as it always did
;   - with a swap file in use pages leave memory under the walk: after a
;     pause within a file fs_walk finds its page again from the first one
;   - a signal for the saving process ends the pauses, not the save
;   - what waits: open for writing, mkdir, unlink, rmdir, rename, chmod, chown
;     of a path on the RAM file system (/tmp too: it has the same inodes and
;     pages), write to a file there, mount, umount, swap, sync, reboot
;=============================================================================

; sv_setup - at the boot, with a RAM expansion: sync and reboot come here
; from sys_table, and the save takes a third of the time
sv_setup:
        call m4put_init                 ; (and the loader's read of the SD card: k2/m4put.asm)
        call lc_init                    ; (and a program's code kept between its starts: k2/keep.asm)
        ld hl,sg_sync
        ld (sys_table+3*NR_SYNC),hl
        ld hl,sg_reboot
        ld (sys_table+3*NR_REBOOT),hl
        ld a,{page}sv_setup & #FF
        ld (sys_table+3*NR_SYNC+2),a
        ld (sys_table+3*NR_REBOOT+2),a
        ld hl,#0201                     ; 1 jiffy worked, 2 asleep
        ld (sv_work),hl
        ret

; sv_gates - A = 1: the gates below before their system calls in sys_table,
; while a save is written; 0: the calls themselves again (nothing of this
; in the way of a write at any other time)
sv_gates:
        ld c,a
        ld hl,sv_gtab
.l      ld a,(hl)
        inc hl
        cp #FF
        ret z
        push hl
        ld l,a
        ld h,0
        ld e,l
        ld d,h
        add hl,hl
        add hl,de
        ld de,sys_table
        add hl,de
        pop de                          ; DE = the gate, then the call and its bank
        ld a,c
        or a
        ld b,{page}sv_setup & #FF
        jr nz,.put
        inc de
        inc de
        inc de
        inc de
        ld a,(de)
        ld b,a
        dec de
        dec de
.put    ld a,(de)
        ld (hl),a
        inc de
        inc hl
        ld a,(de)
        ld (hl),a
        inc de
        inc hl
        ld (hl),b
        ld a,c
        or a
        ex de,hl
        jr z,.orig                      ; (to the next row)
        inc hl
        inc hl
.orig   inc hl
        jr .l
macro GATE nr,gate,call
        db {nr}
        dw {gate},{call}
        db {page}{call} & #FF
mend
sv_gtab:
        GATE NR_OPEN,sg_open,sys_open
        GATE NR_WRITE,sg_write,sys_write
        GATE NR_MKDIR,sg_mkdir,sys_mkdir
        GATE NR_UNLINK,sg_unlink,sys_unlink
        GATE NR_RMDIR,sg_rmdir,sys_rmdir
        GATE NR_RENAME,sg_rename,sys_rename
        GATE NR_CHMOD,sg_chmod,sys_chmod
        GATE NR_CHOWN,sg_chown,sys_chown
        GATE NR_MOUNT,sg_mount,sys_mount
        GATE NR_UMOUNT,sg_umount,sys_umount
        GATE NR_SWAP,sg_swap,sys_swap
        db #FF

sv_busy:        db 0                    ; a save is being written (sync)
sv_fast:        db 0                    ; no pauses: the machine is going down
sv_t0:          db 0                    ; the jiffy the work began
sv_keep:        ds PATHMAX              ; kpath1 while the save sleeps

; sv_pause - from fs_walk (fs_rest), a page of a file written, or a record: asleep
; sv_idle jiffies once sv_work have gone by. The walk's own state is in its variables but for
; the path so far, in kpath1, which every other system call uses.
sv_pause:
        ld a,(sv_busy)
        or a
        ret z
        ld a,(sv_fast)
        or a
        ret nz
        ld a,(jiffies)
        ld hl,sv_t0
        sub (hl)
        ld hl,sv_work
        cp (hl)
        ret c
        ld hl,kpath1
        ld de,sv_keep
        ld bc,PATHMAX
        ldir
        ld hl,sv_work
        ld a,(sv_idle)
        ld e,a
        ld d,0
        call ksleep
        ld hl,sv_keep
        ld de,kpath1
        ld bc,PATHMAX
        ldir
        ld a,(jiffies)
        ld (sv_t0),a
        ret

; sg_wait - until no save is being written. Keeps the registers. CF=1 A=EINTR
; on a signal.
sg_wait:
        push hl
        push de
        push bc
        push af
.w      ld a,(sv_busy)
        or a
        jr z,sg_go
        call sg_sleep
        jr nc,.w
sg_intr:
        pop bc
        pop bc
        pop de
        pop hl
        ld a,EINTR
        scf
        ret
sg_go:  pop af
        pop bc
        pop de
        pop hl
        or a
        ret
sg_sleep:
        ld hl,sv_idle
        ld de,0
        jp ksleep

; sg_path - HL = a path of the user's: the same when it is on the RAM file
; system (or cannot be told: the call itself says why)
sg_path:
        push hl
        push de
        push bc
        push af
.w      ld a,(sv_busy)
        or a
        jr z,sg_go
        ld hl,6
        add hl,sp
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a                          ; (the path again)
        FARCALL lookup_user
        jr c,.ram
        FARCALL ramfs_only
        jr c,sg_go
.ram    call sg_sleep
        jr nc,.w
        jr sg_intr

sg_open:
        ld a,b
        and O_WRONLY|O_CREAT|O_TRUNC|O_APPEND
        jr z,.go
        call sg_path
        ret c
.go     FARCALL sys_open
        ret
sg_mkdir:
        call sg_path
        ret c
        FARCALL sys_mkdir
        ret
sg_unlink:
        call sg_path
        ret c
        FARCALL sys_unlink
        ret
sg_rmdir:
        call sg_path
        ret c
        FARCALL sys_rmdir
        ret
sg_rename:
        call sg_path
        ret c
        FARCALL sys_rename
        ret
sg_chmod:
        call sg_path
        ret c
        FARCALL sys_chmod
        ret
sg_chown:
        call sg_path
        ret c
        FARCALL sys_chown
        ret
sg_mount:
        call sg_wait
        ret c
        FARCALL sys_mount
        ret
sg_umount:
        call sg_wait
        ret c
        FARCALL sys_umount
        ret
sg_swap:
        call sg_wait
        ret c
        FARCALL sys_swap
        ret

; write(A = descriptor): to a file of the RAM file system it waits (the
; file table is in kernel bank 1: its entry's kind through far_rd)
sg_write:
        push hl
        push de
        push bc
        push af
.w      ld a,(sv_busy)
        or a
        jr z,.go
        pop af
        push af
        FARCALL fd_file                 ; IY = the entry (the call says EBADF itself)
        jr c,.go
        push iy
        pop hl
        ld a,l
        add a,F_TYPE
        ld e,a                          ; (entries do not lie across pages' ends by a byte
        ld a,h                          ; more than this takes into account)
        adc a,0
        sub WIN_BASE >> 8
        ld l,a
        ld h,1                          ; kernel bank 1
        ld a,e
        ld de,kpath2
        ld bc,1
        call far_rd
        ld a,(kpath2)
        cp FT_RAMFS
        jr nz,.go
        call sg_sleep
        jr nc,.w
        jp sg_intr
.go     pop af
        pop bc
        pop de
        pop hl
        FARCALL sys_write
        ret

; sync(A): 4 sets the save's pace, B jiffies worked (1-255) and C asleep
; (0: no pauses), root only; 5 -> B and C as they are. Else the save, with
; everybody else's changes waiting for its end.
sg_sync:
        cp 4
        jr z,.set
        cp 5
        jr z,.get
        call sg_wait
        ret c
        push af
        FARCALL sv_avail                ; (an SD card only: a disc's save stops the machine
        dec a                           ; by itself, and nobody else may use the drive meanwhile)
        jr z,.card
        pop af
        FARCALL sys_sync
        ret
.card   ld a,1
        ld (sv_busy),a
        call sv_gates
        ld a,(jiffies)
        ld (sv_t0),a
        pop af
        FARCALL sys_sync
        push af
        push hl
        push de
        push bc
        xor a
        ld (sv_busy),a
        call sv_gates
        ld hl,sv_idle
        call wakeup
        pop bc
        pop de
        pop hl
        pop af
        ret
.set    call is_root
        ld a,EPERM
        scf
        ret nz
        ld a,b
        or a
        ld a,EINVAL
        scf
        ret z
        ld a,b
        ld (sv_work),a
        ld a,c
        ld (sv_idle),a
.get    ld bc,(sv_work)                 ; C = worked, B = asleep
        ld a,b
        ld b,c
        ld c,a
        xor a
        ret

; reboot: its save at once, with no pauses
sg_reboot:
        call sg_wait
        ret c
        push af
        ld a,1
        ld (sv_fast),a
        pop af
        FARCALL sys_reboot
        push af                         ; (back here: it was not root's)
        xor a
        ld (sv_fast),a
        pop af
        ret
