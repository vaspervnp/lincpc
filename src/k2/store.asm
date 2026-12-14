;=============================================================================
; LinCPC kernel bank 2 - the persistent store
;
; The root file system lives in RAM. fs_save (bank 1) writes it as a stream
; of records to a file in the store, and fs_init finds it there at the next
; boot. This file is the byte stream under both: open, read, write, close,
; erase, and a running checksum of everything that went through.
;
; The store is the M4 Board's SD card, or without an M4 the disc in drive A
; (through cpmfs): the file LINCPC.SAV. LINCPC.NEW is the same image written
; first, so a save that is interrupted never leaves a store without a
; complete one.
;
; Buffers handed to sv_rd / sv_wr must be in LOW or HIGH.
;=============================================================================
SV_SAV          equ 0
SV_NEW          equ 1

; sv_avail - look for a store. A = its kind: 0 none (Z), 1 the M4's SD
; card, 2 a disc in drive A (when there is no M4)
sv_avail:
        xor a
        ld (sv_dead),a
        ld a,(hw_m4)
        or a
        ld a,1
        jr nz,.set
        ld bc,FD_MSR                    ; a disc controller that answers?
        in a,(c)
        inc a
        jr z,.set
        ld a,2
.set    ld (sv_kind),a
        or a
        ret
sv_isdisc:
        ld a,(sv_kind)
        cp 2
        ret

; sv_name - A = file -> HL = its name
sv_name:
        ld hl,sv_n_sav
        or a
        ret z
        ld hl,sv_n_new
        ret
sv_n_sav:
        db "LINCPC.SAV",0
sv_n_new:
        db "LINCPC.NEW",0
sv_n_stop:
        db "STOP.SAV",0

; sv_auto - Z when init may save by itself: an SD card without STOP.SAV on it (sync,
; shutdown and reboot save all the same)
sv_auto:
        call sv_avail
        dec a
        ret nz
        ld hl,sv_n_stop
        call m4fs_stat                  ; CF=1: not there
        ccf
        sbc a,a
        or a
        ret

; sv_disc - the disc's directory must be current: unless a disc is mounted
; (then it is the user's business not to swap it), read it again.
; sv_undisc - and let go of it afterwards.
sv_disc:
        ld a,(cpm_mounted)
        or a
        ret nz
        call cpm_drop
        call cpm_attach
        ret nc
        push af
        ld a,1                          ; no disc, or not one of ours: say so
        ld (sv_dead),a                  ; once, not for every file
        pop af
        ret
sv_undisc:
        ld a,(cpm_mounted)
        or a
        ret nz
        jp cpm_drop

; sv_open - A = file (SV_SAV, SV_NEW), C = open flags. CF=1 A=errno
sv_open:
        ld b,a
        call sv_isdisc
        ld a,b
        jr z,.disc
        call sv_name
        call m4fs_open
        ret c
        cp FT_M4
        jr z,.file
        call m4d_close                  ; a directory of that name
        ld a,EISDIR
        scf
        ret
.disc   ld a,(sv_dead)
        or a
        ld a,ENXIO
        scf
        ret nz
        push bc
        call sv_disc
        pop bc
        ret c
        ld a,b
        call sv_name
        call cpmfs_open
        jr nc,.file
        push af
        call sv_undisc
        pop af
        ret
.file   ld a,l
        ld (sv_fd),a
; sv_sum0 - restart the checksum
sv_sum0:
        ld hl,0
        ld (sv_sum),hl
        xor a
        ret

; sv_getsum - HL = checksum of the bytes read or written since sv_sum0
sv_getsum:
        ld hl,(sv_sum)
        ret

; sv_rd - read exactly BC bytes to HL. CF=1 A=errno (EIO if the file ends)
sv_rd:
        ld (sv_ptr),hl
        ld (sv_len),bc
        call sv_isdisc
        ld a,(sv_fd)
        jr z,.disc
        call m4f_read
        jr .got
.disc   call cpm_read
.got    ret c
        ld hl,(sv_len)
        or a
        sbc hl,bc
        jr z,sv_add
        ld a,EIO
        scf
        ret

; sv_wr - write BC bytes from HL. CF=1 A=errno
sv_wr:
        ld (sv_ptr),hl
        ld (sv_len),bc
        call sv_isdisc
        ld a,(sv_fd)
        jr z,.disc
        call m4f_write
        jr .got
.disc   call cpm_write
.got    ret c
; sv_add - Fletcher sum of the bytes that just passed
sv_add:
        ld hl,(sv_ptr)
        ld bc,(sv_len)
        ld de,(sv_sum)
        ld a,b
        or c
        jr z,.done
        ld a,c                          ; B: the bytes of the first round (0: 256), C: the rounds
        ld c,b
        ld b,a
        or a
        jr z,.loop
        inc c
.loop   ld a,(hl)
        add a,e
        ld e,a
        add a,d
        ld d,a
        inc hl
        djnz .loop
        dec c
        jr nz,.loop
.done   ld (sv_sum),de
        xor a
        ret

; sv_close - CF=1 A=errno if the last of the file could not be written
sv_close:
        call sv_isdisc
        ld a,(sv_fd)
        jr z,.disc
        call m4f_close
        xor a
        ret
.disc   call cpm_close
        push af
        call sv_undisc
        pop af
        ret

; sv_commit - LINCPC.NEW, written whole, becomes LINCPC.SAV: the old one erased, the new
; renamed (the boot takes a whole .NEW when there is no .SAV). Boards differ in the order of
; C_RENAME's names (new, old: the RVM add-on; old, new: 1984) and in what they answer: with
; .SAV gone the wrong order fails, so both are tried, and .SAV being there again is what
; counts. CF=1 when neither did it, or on a disc: the caller writes .SAV again.
sv_commit:
        call sv_isdisc
        scf
        ret z
        ld a,SV_SAV
        call sv_erase
        ld hl,sv_n_sav
        ld de,sv_n_new
        call .ren
        ret nc
        ld hl,sv_n_new
        ld de,sv_n_sav
.ren    push de                         ; C_RENAME HL, DE -> CF=0 when .SAV is there now
        ld de,m4buf+3
        call m4_path
        ld a,c
        pop hl
        push af
        call m4_path
        pop af
        add a,c
        ld hl,C_RENAME
        call m4_cmd1
        ld hl,sv_n_sav
        jp m4fs_stat

; sv_erase - A = file
sv_erase:
        ld b,a
        call sv_isdisc
        ld a,b
        jr z,.disc
        call sv_name
        jp m4fs_unlink
.disc   push bc
        call sv_disc
        pop bc
        ret c
        ld a,b
        call sv_name
        call cpmfs_unlink
        push af
        call sv_undisc
        pop af
        ret

; sv_guard - HL = path inside the SD card mount. Z if it names one of the
; store's files or the swap file: they hold /etc/shadow and everybody's
; data, so bank 1 lets only root touch them. FAT ignores case and drops
; trailing dots and spaces, so every name that begins with LINCPC.SAV,
; LINCPC.NEW or LINCPC.SWP counts.
sv_guard:
        push hl
        ld de,sv_n_sav
        ld b,10
        call .cmp
        pop hl
        ret z
        push hl
        ld de,sw_n_swp
        ld b,10
        call .cmp
        pop hl
        ret z
        ld de,sv_n_new
        ld b,10
.cmp    ld a,(hl)
        and #DF
        ld c,a
        ld a,(de)
        and #DF
        cp c
        ret nz
        inc hl
        inc de
        djnz .cmp
        ret

;-----------------------------------------------------------------------------
; The swap file (see k1/swap.asm): LINCPC.SWP on the SD card, 256 bytes a
; slot. These talk to the board themselves instead of going through
; m4f_read / m4f_write, because those pass the data through kbuf, which the
; file system code that runs into a missing page is using.
;-----------------------------------------------------------------------------
sw_n_swp:
        db "LINCPC.SWP",0

; sw_open - start the file anew. CF=1 A=errno (ENODEV: no M4 Board)
sw_open:
        ld a,(hw_m4)
        or a
        ld a,ENODEV
        scf
        ret z
        ld hl,sw_n_swp
        ld c,O_RDWR|O_CREAT|O_TRUNC
        call m4fs_open
        ret c
        cp FT_M4
        jr z,.file
        call m4d_close
        ld a,EISDIR
        scf
        ret
.file   ld a,l
        ld (sw_fd),a
        or a
        ret

; sw_close - close the file and remove it
sw_close:
        ld a,(sw_fd)
        call m4f_close
        ld hl,sw_n_swp
        jp m4fs_unlink

; sw_xfer - A = 0: read the slot of swap id HL into sw_buf; A = 1: write
; sw_buf there. CF=1 A=EIO
sw_xfer:
        ld (sw_dir),a
        ld a,l
        and #7F
        ld e,a
        ld d,0
        ld l,d
        srl h
        rr l
        add hl,de                       ; the slot; it starts at byte slot * 256
        ld a,(sw_fd)
        ld (m4buf+3),a
        xor a
        ld (m4buf+4),a
        ld (m4buf+5),hl
        ld (m4buf+7),a
        ld a,5
        ld hl,C_SEEK
        call m4_cmd1
        or a
        jr nz,.err
        ld hl,sw_buf
        call .half
        ret c
        ld hl,sw_buf+128
.half   ld a,(sw_dir)
        or a
        jr nz,.wr
        push hl
        ld a,(sw_fd)
        ld (m4buf+3),a
        ld hl,128
        ld (m4buf+4),hl
        ld a,3
        ld hl,C_READ
        call m4_cmd
        inc hl
        inc hl
        inc hl
        ld a,(hl)
        inc hl
        pop de
        or a
        jr nz,.rerr
        ld bc,128
        ldir
        call m4_done
        or a
        ret
.rerr   call m4_done
.err    ld a,EIO
        scf
        ret
.wr     ld de,m4buf+4
        ld bc,128
        ldir
        ld a,(sw_fd)
        ld (m4buf+3),a
        ld a,129
        ld hl,C_WRITE
        call m4_cmd1
        or a
        ret z
        jr .err
