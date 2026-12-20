;=============================================================================
; LinCPC kernel bank 1 - what only the boot runs: kinit (the memory, the
; pool, PID 1), the root file system unpacked from the seed or restored from
; LINCPC.SAV. It is the end of the bank, behind its data: kmain gives its
; whole pages to the pool before init starts (K1_STAY, init.asm). Nothing
; here may be called after that.
;=============================================================================

; kinit - entered from kboot: interrupts off, interrupt stack, window = K1
kinit:
        ld hl,k1_bss
        ld de,k1_bss+1
        ld bc,k1_bss_end-k1_bss-1
        ld (hl),0
        ldir
        ld a,#FF
        ld (kbd_rep),a
        ld (kbd_focus),a
        ld a,1
        ld (next_pid),a
        ld hl,str_hostname
        ld de,hostname
        call strcpy
        ; ---- RAM banks and the page pool -----------------------------------
        call mem_detect
        ld a,(nbanks)
        ld b,a
        ld c,0                          ; bank index
.pool   push bc
        ld a,c
        ld e,0                          ; pages used by code
        ld d,0                          ; owner: pool
        or a
        jr nz,.n0
        ld e,INITRD_PAGES               ; base page 1 starts with the seed
        inc d                           ; (with a RAM expansion it becomes
        ld a,(nbanks)                   ; the screen: none of it for the pool)
        cp 6
        ld a,c
        jr nc,.scr
        dec d
        jr .n0
.scr    ld e,63
.n0     cp 1
        jr nz,.n1
        ld e,K1_PAGES
        inc d
.n1     cp 2
        jr nz,.n2
        ld e,K2_PAGES
        inc d
.n2     cp 3
        jr nz,.n3
        ld e,U1_PAGES
        ld d,2
.n3     cp 4
        jr nz,.n4
        ld e,U2_PAGES
        ld d,2
        ld a,(nbanks)                   ; without a RAM expansion the pages of
        cp 6                            ; k2/area.asm, at its end, are pool
        jr nc,.n4
        ld e,U2_AREA
.n4     ld h,0
        ld l,c
        push hl
        ld bc,bank_own
        add hl,bc
        ld (hl),d
        pop hl
        push hl
        ld bc,bank_tab
        add hl,bc
        ld a,(hl)
        ld c,e
        call bank_init_hdr              ; A = free pages
        pop hl
        ld bc,bank_free
        add hl,bc
        ld (hl),a
        ld e,a
        ld d,0
        ld hl,(pages_free)
        add hl,de
        ld (pages_free),hl
        pop bc
        inc c
        djnz .pool
        ld hl,(pages_free)
        ld (pages_total),hl
        ; ---- with a RAM expansion the screen moves to base page 1, and the
        ; seed root file system out of it, to pages of the pool -------------
        ld a,(nbanks)
        cp 6
        jr c,.plain
        ld b,INITRD_PAGES
        call pg_alloc_run
        jr c,.plain                     ; (cannot happen: the banks are empty)
        ld (seed_pg),hl
        ld de,INITRD_PAGE
        ld b,INITRD_PAGES
.seed   push bc
        push hl
        push de
        ex de,hl
        xor a
        ld de,dirbuf
        ld bc,256
        call far_rd
        pop de
        pop hl
        push hl
        push de
        xor a
        ld de,dirbuf
        ld bc,256
        call far_wr
        pop de
        pop hl
        pop bc
        inc e
        inc l
        djnz .seed
        call scr_move
.plain
        ld a,(nbanks)                   ; RAM size: base 64K + 16K per bank
        dec a
        ld l,a
        ld h,0
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,hl
        ld de,64
        add hl,de
        ld (ram_kb),hl
        ; ---- kernel log, tty1 as the boot console ---------------------------
        ld b,2
        call pg_alloc_run
        ld (klog_page),hl
        xor a
        call vt_create
        xor a
        call term_ix
        set TF_VISIBLE,(ix+T_FLAGS)
        xor a
        ld (kbd_focus),a
        ld (disp_cur),a
        inc a
        ld (kcon_on),a
        call scr_clear_all
        ld hl,status_line
        ld b,80
.sl     ld (hl),' '
        inc hl
        djnz .sl
        call status_draw
        ld a,0                        ; "LinCPC 0.9 (Z80) - preemptive multi-user..." (K2: k2_msg)
        FARCALL k2_msg
        KMSG "memory: "
        ld hl,(ram_kb)
        call kput_dec
        KMSG "K RAM, "
        ld a,(nbanks)
        ld l,a
        ld h,0
        call kput_dec
        KMSG " 16K banks, "
        ld hl,(pages_free)
        call kput_dec
        KMSG " free pages\n"
        ld hl,fixn_src
        ld de,ld_fixn
        ld bc,FIXN_LEN
        ldir
        FARCALL k2_init                 ; M4, SYMBiFACE II, clock, display
        call proc_init1                 ; PID 1 as a kernel thread
        di
        ld sp,irq_stack_top
        jp sched

str_hostname:
        db "lincpc",0

; ld_fixn, the loader's (k1/exec.asm), as it is copied to LOW at the boot (this
; bank and a program's are never in the window together, and LOW's stored part
; is full): a relocation table's bytes at IX, B of them (0: 256),
; HL = where the table has come to in the window, DE = what it adds, A = the
; part's bank, fx_lim = where a word may not start. out: HL further, CF=1 if a
; word lies outside the part. Relative jumps only: it runs where it is copied.
; (A word at a time through ld_fix, two bank switches each, was a quarter of
; the time a program took to load: plan item 135.)
fixn_src:
        ld c,a
        ld a,(cur_bank)
        push af
        ld a,c
        call bank_set
.l      ld a,(ix+0)
        inc ix
        ld c,a
        add a,l
        ld l,a
        jr nc,.n
        inc h
.n      inc c
        jr z,.s                         ; 255: further, and no word yet
        push hl
        push de
        ex de,hl
        ld hl,(fx_lim)
        scf
        sbc hl,de
        pop de
        pop hl
        jr c,.out
        ld a,(hl)
        add a,e
        ld (hl),a
        inc hl
        ld a,(hl)
        adc a,d
        ld (hl),a
        inc hl
.s      djnz .l
        or a
.out    pop bc                          ; B = the bank that was there
        push af
        ld a,b
        call bank_set
        pop af
        ret
FIXN_LEN        equ $-fixn_src
        assert FIXN_LEN <= 56, "ld_fixn is larger than its place in LOW"


; proc_init1 - build PID 1: a kernel thread that finishes the boot (clock)
; and then turns into /sbin/init
proc_init1:
        ld ix,proctab
        ld b,3
        ld c,1
        call area_alloc
        ld (ix+P_AREA),a
        ld (ix+P_APAGES),3
        ld (ix+P_PID),1
        ld (ix+P_PGID),1
        ld (ix+P_NICE),20
        ld (ix+P_TTY),0
        ld (ix+P_INK),1
        ld a,BANK_K1
        ld (ix+P_BANK),a
        ld (ix+P_UBANK),a
        ld a,#12                        ; umask 022
        ld (ix+P_UMASK),a
        ld hl,#FFFF
        ld (ix+P_GROUPS),l
        ld (ix+P_GROUPS+1),h
        ld (ix+P_GROUPS+2),l
        ld (ix+P_GROUPS+3),h
        ld (ix+P_GROUPS+4),l
        ld (ix+P_GROUPS+5),h
        ld (ix+P_GROUPS+6),l
        ld (ix+P_GROUPS+7),h
        ld b,NFD
        push ix
        pop hl
        ld de,P_FDS
        add hl,de
.fd     ld (hl),#FF
        inc hl
        djnz .fd
        push ix
        pop hl
        ld de,P_NAME
        add hl,de
        ex de,hl
        ld hl,str_kthread
        ld bc,6
        ldir
        ld a,(ix+P_AREA)                ; cwd = "/"
        add a,HIGH_BASE >> 8
        ld h,a
        ld l,U_CWD
        ld (hl),'/'
        ld a,(ix+P_AREA)                ; kernel frame: resume in kmain
        add a,(ix+P_APAGES)
        add a,HIGH_BASE >> 8
        ld h,a
        ld l,0
        dec hl
        ld (hl),kmain >> 8
        dec hl
        ld (hl),kmain & #FF
        ld b,20
.zf     dec hl
        ld (hl),0
        djnz .zf
        ld (ix+P_SP),l
        ld (ix+P_SP+1),h
        ld (ix+P_STATE),ST_READY
        ld a,1
        ld (nprocs),a
        inc a
        ld (next_pid),a
        ret
str_kthread:
        db "kinit",0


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
        ld a,2                        ; "vfs: root ramfs ready; devfs, procfs, bi..." (K2: k2_msg)
        FARCALL k2_msg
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
        jr z,.type
        cp 'X'                          ; (a batch: a path gone)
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
        jp nz,.bad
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
        jr nc,.there
        ld a,(ird_hdr)
        cp 'X'
        jr z,.skip
        ld de,(ird_hdr+1)
        call create_node
        jr c,.skip
        call iget                       ; (create_node leaves the parent loaded)
.meta   ld hl,(ird_hdr+3)               ; owner, exact mode and time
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
.there  ld a,(fs_replay)                ; there already: a batch changes it, the seed
        or a                            ; and the image leave it
        jr z,.skip
        call fs_redo
        jr nc,.meta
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
.done   ld a,(fs_file)                  ; LINCPC.SAV whole: batches may follow it (from .NEW:
        xor 1                           ; the first save is the whole image again)
        ld (fs_base),a
        or a
        call nz,fs_relog
        xor a
        call fs_clean0                  ; (what came back is not to be saved again)
        ld a,3                        ; "vfs: root file system restored from LINC..." (K2: k2_msg)
        FARCALL k2_msg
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
        ld a,4                        ; "vfs: the saved system is larger than mem..." (K2: k2_msg)
        FARCALL k2_msg
.fits   xor a
.pass   ld (fs_dry),a
        ld a,(fs_file)
        ld c,O_RDONLY
        FARCALL sv_open
        ret c
        call fs_batch
        jr c,.fail
        FARCALL sv_close
        or a
        ret
.fail   FARCALL sv_close
        ld a,(fs_dry)
        or a
        scf
        ret z
        ld a,5                        ; "vfs: a damaged LINCPC.SAV or LINCPC.NEW ..." (K2: k2_msg)
        FARCALL k2_msg
        scf
        ret

; fs_batch - the open store file: its head, its records (fs_unpack, as fs_dry and fs_replay
; say), its checksum. CF=1 if it is not there whole
fs_batch:
        ld hl,kpath2
        ld bc,8
        FARCALL sv_rd
        ret c
        ld hl,kpath2
        ld de,fs_magic
        ld b,5
.cmp    ld a,(de)
        cp (hl)
        scf
        ret nz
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
        ret c
        FARCALL sv_getsum
        push hl
        ld hl,kpath2
        ld bc,2
        FARCALL sv_rd
        pop de
        ret c
        ld hl,(kpath2)
        or a
        sbc hl,de
        ret z
        scf
        ret

; fs_relog - the batches of LINCPC.LOG, after the image: read through once to count the whole
; ones (a save cut short leaves one torn at the end), then replayed. With batches there, the
; first save is the whole image (fs_full): it puts them in it and LINCPC.LOG goes
fs_relog:
        ld a,SV_LOG
        ld c,O_RDONLY
        FARCALL sv_open
        ret c                           ; none
        ld a,1
        ld (fs_full),a
        ld (fs_dry),a
        xor a
        ld (fs_nbatch),a
.count  call fs_batch
        jr c,.again
        ld hl,fs_nbatch
        inc (hl)
        jr .count
.again  FARCALL sv_close
        ld a,(fs_nbatch)
        or a
        ret z
        ld a,SV_LOG
        ld c,O_RDONLY
        FARCALL sv_open
        ret c
        xor a
        ld (fs_dry),a
        inc a
        ld (fs_replay),a
.redo   call fs_batch
        ld hl,fs_nbatch
        dec (hl)
        jr nz,.redo
        xor a
        ld (fs_replay),a
        FARCALL sv_close
        ret

; fs_redo - replaying a batch, its record's path is there (n_ino, n_dir, n_name). 'X': it goes
; (a file, or a directory that is empty); 'F' over a file: its data goes and the record's comes;
; 'D' over a directory: its owner, mode and time. NC: the inode is loaded for the record (fs_unpack
; goes on at .meta); CF: nothing more (also for a record of another kind than what is there)
fs_redo:
        ld hl,(n_ino)
        call iget
        ld a,(ino+I_MODE+1)
        and #F0
        cp S_IFDIR >> 8
        ld a,(ird_hdr)
        jr z,.dir
        cp 'F'
        jr z,.file
        cp 'X'
        scf
        ret nz
.rm     ld hl,(n_dir)
        ld de,(n_name)
        call dir_lookup
        call dir_remove
        ld hl,(n_ino)
        call iget
        call ifree
        scf
        ret
.file   call rp_flush
        ld hl,(ino+I_FIRST)
        call pg_free_chain
        ld hl,0
        ld (ino+I_FIRST),hl
        ld (ino+I_SIZE),hl
        or a
        ret
.dir    cp 'D'
        ret z
        cp 'X'
        scf
        ret nz
        ld hl,(n_ino)                   ; a directory goes only when it is empty
        ld de,str_nomatch
        call dir_lookup
        ld a,(dl_used)
        or a
        scf
        ret nz
        jr .rm
