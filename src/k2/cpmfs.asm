;=============================================================================
; LinCPC kernel bank 2 - cpmfs: the file system of CPC discs (AMSDOS, CP/M 2.2)
;       mount -t cpmfs /dev/fd0 /media/fd0
;
; A disc has 1K blocks (two sectors); blocks 0 and 1 are the directory: 64
; entries of 32 bytes. An entry is one extent, up to 16K of a file:
;       +0 user (#E5: unused)   +1 name (8)   +9 type (3; bit 7 of its first
;       letter: read-only)   +12 extent number   +15 records of 128 bytes in
;       this extent   +16 the numbers of its 16 blocks (0: none)
;
; What a Unix program sees: one flat directory of user 0's files, names in
; capitals (any case finds them), owner root:users as on the SD card. A
; file's contents are exactly what is on the disc, an AMSDOS header included
; if it has one. CP/M knows a file's length only in records: text is padded
; with #1A to the end of its last record, so that padding is cut off when a
; file is read and put back when one is written. stat() gives whole records.
; Files are read and written from start to end (no seek); opening one for
; writing empties it unless it is opened for appending.
;
; The directory is kept in eight pages of the pool while a disc is in use
; and written back when a file is closed or removed. There is no way to
; notice a disc being changed: unmount first.
;=============================================================================
CPM_NF          equ 4                   ; files open at a time
CF_MODE         equ 0                   ; 0 free, 1 reading, 2 writing
CF_NAME         equ 1                   ; 11 bytes
CF_POS          equ 12                  ; position (3)
CF_LEN          equ 15                  ; length (3)
CF_EXT          equ 18                  ; directory entry in use (#FF: none)
CF_EXTN         equ 19                  ; and the extent number it holds
CF_SIZEOF       equ 20

cw_mode         equ cw+CF_MODE
cw_name         equ cw+CF_NAME
cw_pos          equ cw+CF_POS
cw_len          equ cw+CF_LEN
cw_ext          equ cw+CF_EXT
cw_extn         equ cw+CF_EXTN

;-----------------------------------------------------------------------------
; the directory
;-----------------------------------------------------------------------------
; cpm_dloc - entry cpm_dn -> HL = page id, A = offset in the page
cpm_dloc:
        ld a,(cpm_dn)
        ld c,a
        rrca
        rrca
        rrca
        and 7
        ld hl,(cpm_dir)
        add a,l
        ld l,a
        ld a,c
        and 7
        rrca
        rrca
        rrca
        ret
; cpm_dget - entry cpm_dn -> fd_de
cpm_dget:
        call cpm_dloc
        ld de,fd_de
        ld bc,32
        jp far_rd
; cpm_dput - fd_de -> entry cpm_dn; its directory sector must be written
cpm_dput:
        ld a,(cpm_dn)
        rrca
        rrca
        rrca
        rrca
        and 3
        ld b,a
        ld a,1
        jr z,.bit
.sh     add a,a
        djnz .sh
.bit    ld hl,cpm_ddirty
        or (hl)
        ld (hl),a
        call cpm_dloc
        ld de,fd_de
        ld bc,32
        jp far_wr

; cpm_dflush - write the directory sectors that changed. CF=1 A=errno
cpm_dflush:
        xor a
.next   ld (cpm_ds),a
        ld b,a
        inc b
        ld a,(cpm_ddirty)
.sh     rrca
        djnz .sh
        jr nc,.clean
        ld a,(cpm_ds)
        ld l,a
        ld h,0
        call fd_new
        ret c
        ld a,(cpm_ds)
        add a,a
        ld hl,(cpm_dir)
        add a,l
        ld l,a
        push hl
        xor a
        ld de,fd_buf
        ld bc,256
        call far_rd
        pop hl
        inc l
        xor a
        ld de,fd_buf+256
        ld bc,256
        call far_rd
        call fd_flush
        ret c
.clean  ld a,(cpm_ds)
        inc a
        cp 4
        jr c,.next
        xor a
        ld (cpm_ddirty),a
        ret

; cpm_attach - make the disc in the drive the one in use: find its format,
; read its directory, work out which blocks are free. CF=1 A=errno
cpm_attach:
        ld a,(cpm_on)
        or a
        ret nz
        call fd_login
        ret c
        ld b,8
        call pg_alloc_run
        ld a,ENOMEM
        ret c
        ld (cpm_dir),hl
        xor a
        ld (cpm_ddirty),a
.next   ld (cpm_ds),a
        ld l,a
        ld h,0
        call fd_get
        jr c,.fail
        ld a,(cpm_ds)
        add a,a
        ld hl,(cpm_dir)
        add a,l
        ld l,a
        push hl
        xor a
        ld de,fd_buf
        ld bc,256
        call far_wr
        pop hl
        inc l
        xor a
        ld de,fd_buf+256
        ld bc,256
        call far_wr
        ld a,(cpm_ds)
        inc a
        cp 4
        jr c,.next
        ld a,1
        ld (cpm_on),a
        ld hl,cpm_map                   ; the block map: the directory's two
        ld b,23                         ; blocks, and every block an entry
.zero   ld (hl),0                       ; names
        inc hl
        djnz .zero
        ld a,3
        ld (cpm_map),a
        xor a
.ent    ld (cpm_dn),a
        call cpm_dget
        ld a,(fd_de)
        cp #E5
        jr z,.skip
        ld hl,fd_de+16
        ld b,16
.blk    ld a,(hl)
        push hl
        push bc
        call cpm_bvalid
        jr c,.nb
        call cpm_bit
        or (hl)
        ld (hl),a
.nb     pop bc
        pop hl
        inc hl
        djnz .blk
.skip   ld a,(cpm_dn)
        inc a
        cp 64
        jr c,.ent
        or a
        ret
.fail   push af
        call cpm_free
        pop af
        scf
        ret

; cpm_drop - forget the disc (after a flush). cpm_free only gives the
; directory's pages back.
cpm_drop:
        ld a,(cpm_on)
        or a
        ret z
        xor a
        ld (cpm_on),a
        ld hl,#FFFF
        ld (fd_cur),hl
cpm_free:
        ld hl,(cpm_dir)
        ld b,8
.next   push bc
        push hl
        call pg_free
        pop hl
        pop bc
        inc l
        djnz .next
        ret

;-----------------------------------------------------------------------------
; blocks
;-----------------------------------------------------------------------------
; cpm_bvalid - CF=1 unless A is a block number of this disc (not 0)
cpm_bvalid:
        or a
        scf
        ret z
        push hl
        ld hl,fd_blocks
        cp (hl)
        pop hl
        ccf
        ret
; cpm_bit - A = block -> HL = its byte in the map, A = its bit
cpm_bit:
        ld c,a
        rrca
        rrca
        rrca
        and 31
        ld l,a
        ld h,0
        ld de,cpm_map
        add hl,de
        ld a,c
        and 7
        ld b,a
        ld a,1
        ret z
.sh     add a,a
        djnz .sh
        ret
; cpm_balloc - A = a free block, now marked used. CF=1 if the disc is full
cpm_balloc:
        ld a,2
.next   ld (cpm_bn),a
        call cpm_bit
        ld b,a
        and (hl)
        jr z,.take
        ld a,(cpm_bn)
        inc a
        ld hl,fd_blocks
        cp (hl)
        jr c,.next
        scf
        ret
.take   ld a,b
        or (hl)
        ld (hl),a
        ld a,(cpm_bn)
        or a
        ret

;-----------------------------------------------------------------------------
; names
;-----------------------------------------------------------------------------
; cpm_parse - HL = path inside the mount -> cpm_nm, cpm_np.
; CF=1 A=ENOENT if it cannot be the name of a file on a CP/M disc
cpm_parse:
        push hl
        ld hl,cpm_nm
        ld b,11
.pad    ld (hl),' '
        inc hl
        djnz .pad
        pop hl
        ld de,cpm_nm
        ld b,8
        call .part
        ret c
        ld a,(hl)
        or a
        jr z,.done
        inc hl                          ; the dot
        ld de,cpm_nm+8
        ld b,3
        call .part
        ret c
        ld a,(hl)
        or a
        jr nz,.bad
.done   ld hl,cpm_nm
        ld (cpm_np),hl
        ld a,(hl)
        cp ' '
        jr z,.bad
        or a
        ret
.bad    ld a,ENOENT
        scf
        ret
.part   ld a,(hl)                       ; up to B characters, in capitals
        or a
        ret z
        cp '.'
        ret z
        cp '!'
        jr c,.bad
        cp '/'
        jr z,.bad
        cp 127
        jr nc,.bad
        cp 'a'
        jr c,.put
        cp 'z'+1
        jr nc,.put
        sub 32
.put    ld (de),a
        inc hl
        inc de
        djnz .part
        ld a,(hl)
        or a
        ret z
        cp '.'
        ret z
        jr .bad

; cpm_match - Z if fd_de is an entry of user 0 with the name at cpm_np
cpm_match:
        ld a,(fd_de)
        or a
        ret nz
        ld hl,fd_de+1
        ld de,(cpm_np)
        ld b,11
.cmp    ld a,(hl)
        and #7F
        ld c,a
        ld a,(de)
        cp c
        ret nz
        inc hl
        inc de
        djnz .cmp
        ret

; cpm_find - C = extent number: the entry of that extent of the file at
; cpm_np -> cpm_dn, fd_de. CF=1 if it has none
cpm_find:
        ld a,c
        ld (cpm_fx),a
        xor a
.next   ld (cpm_dn),a
        call cpm_dget
        call cpm_match
        jr nz,.no
        ld a,(fd_de+14)
        or a
        jr nz,.no
        ld a,(fd_de+12)
        ld hl,cpm_fx
        cp (hl)
        ret z
.no     ld a,(cpm_dn)
        inc a
        cp 64
        jr c,.next
        scf
        ret

; cpm_size - cpm_sz = length in bytes (whole records) of the file at cpm_np,
; cpm_attr = its first type letter (bit 7: read-only). CF=1 if it is not there
cpm_size:
        xor a
        ld (cpm_found),a
        ld (cpm_maxe),a
        ld (cpm_rc),a
.next   ld (cpm_dn),a
        call cpm_dget
        call cpm_match
        jr nz,.no
        ld a,1
        ld (cpm_found),a
        ld a,(fd_de+12)
        or a
        jr nz,.ext
        ld a,(fd_de+9)
        ld (cpm_attr),a
        xor a
.ext    ld hl,cpm_maxe
        cp (hl)
        jr c,.no
        ld (hl),a
        ld a,(fd_de+15)
        ld (cpm_rc),a
.no     ld a,(cpm_dn)
        inc a
        cp 64
        jr c,.next
        ld a,(cpm_found)
        or a
        scf
        ret z
        ld a,(cpm_rc)                   ; records * 128 + extent * 16384
        ld h,a
        ld l,0
        srl h
        rr l
        ld c,0
        ld a,(cpm_maxe)
        and 3
        rrca
        rrca
        add a,h
        ld h,a
        jr nc,.nc
        inc c
.nc     ld (cpm_sz),hl
        ld a,(cpm_maxe)
        srl a
        srl a
        add a,c
        ld (cpm_sz+2),a
        or a
        ret

; cpm_newext - C = extent number: a new, empty entry for the file at cpm_np
; -> cpm_dn, fd_de. CF=1 A=ENOSPC if the directory is full
cpm_newext:
        ld a,c
        ld (cpm_fx),a
        xor a
.next   ld (cpm_dn),a
        call cpm_dget
        ld a,(fd_de)
        cp #E5
        jr z,.take
        ld a,(cpm_dn)
        inc a
        cp 64
        jr c,.next
        ld a,ENOSPC
        scf
        ret
.take   ld hl,fd_de
        ld b,32
.zero   ld (hl),0
        inc hl
        djnz .zero
        ld hl,(cpm_np)
        ld de,fd_de+1
        ld bc,11
        ldir
        ld a,(cpm_fx)
        ld (fd_de+12),a
        call cpm_dput
        or a
        ret

; cpm_erase - remove every extent of the file at cpm_np and free its blocks.
; CF=1 if there was no such file
cpm_erase:
        xor a
        ld (cpm_found),a
.next   ld (cpm_dn),a
        call cpm_dget
        call cpm_match
        jr nz,.no
        ld a,1
        ld (cpm_found),a
        ld hl,fd_de+16
        ld b,16
.blk    ld a,(hl)
        push hl
        push bc
        call cpm_bvalid
        jr c,.nb
        call cpm_bit
        cpl
        and (hl)
        ld (hl),a
.nb     pop bc
        pop hl
        inc hl
        djnz .blk
        ld a,#E5
        ld (fd_de),a
        call cpm_dput
.no     ld a,(cpm_dn)
        inc a
        cp 64
        jr c,.next
        ld a,(cpm_found)
        or a
        ret nz
        scf
        ret

;-----------------------------------------------------------------------------
; open files
;-----------------------------------------------------------------------------
; cpm_hload - A = handle: cpm_hp = its entry, cw = a copy to work on.
; CF=1 A=EBADF if it is not open
cpm_hload:
        cp CPM_NF
        jr nc,.bad
        ld l,a
        ld h,0
        add hl,hl
        add hl,hl
        ld e,l
        ld d,h
        add hl,hl
        add hl,hl
        add hl,de                       ; * 20
        ld de,cpm_ft
        add hl,de
        ld (cpm_hp),hl
        ld a,(hl)
        or a
        jr z,.bad
        ld de,cw
        ld bc,CF_SIZEOF
        ldir
        or a
        ret
.bad    ld a,EBADF
        scf
        ret
cpm_hsave:
        ld hl,cw
        ld de,(cpm_hp)
        ld bc,CF_SIZEOF
        ldir
        ret

; cpm_opened - A = how the file at cpm_np is open: bit 0 somebody reads it,
; bit 1 somebody writes it
cpm_opened:
        ld hl,cpm_ft
        ld b,CPM_NF
        ld c,0
.next   push bc
        push hl
        ld a,(hl)
        or a
        jr z,.no
        inc hl
        ld de,(cpm_np)
        ld b,11
.cmp    ld a,(de)
        cp (hl)
        jr nz,.no
        inc hl
        inc de
        djnz .cmp
        pop hl
        pop bc
        ld a,(hl)
        or c
        ld c,a
        jr .adv
.no     pop hl
        pop bc
.adv    ld de,CF_SIZEOF
        add hl,de
        djnz .next
        ld a,c
        ret

; cpm_sector - HL = the logical sector that holds byte cw_pos of the file
; in cw. With cpm_grow set, extents and blocks that are missing are made.
; CF=1 A=errno (EIO: the file has a hole there; ENOSPC)
cpm_sector:
        ld hl,cw_name
        ld (cpm_np),hl
        ld a,(cw_pos+1)                 ; extent = position / 16384
        rlca
        rlca
        and 3
        ld c,a
        ld a,(cw_pos+2)
        add a,a
        add a,a
        or c
        ld c,a
        ld a,(cw_ext)
        inc a
        jr z,.look
        ld a,(cw_extn)
        cp c
        jr z,.have
        ld a,(cpm_grow)                 ; writing on into the next extent:
        or a                            ; the one behind is full
        jr z,.look
        push bc
        ld a,(cw_ext)
        ld (cpm_dn),a
        call cpm_dget
        ld a,#80
        ld (fd_de+15),a
        call cpm_dput
        pop bc
.look   push bc
        call cpm_find
        pop bc
        jr nc,.found
        ld a,(cpm_grow)
        or a
        jr z,.hole
        push bc
        call cpm_newext
        pop bc
        ret c
.found  ld a,(cpm_dn)
        ld (cw_ext),a
        ld a,c
        ld (cw_extn),a
        jr .block
.have   ld a,(cw_ext)
        ld (cpm_dn),a
        call cpm_dget
.block  ld a,(cw_pos+1)                 ; which of the extent's 16 blocks
        rrca
        rrca
        and 15
        ld e,a
        ld d,0
        ld hl,fd_de+16
        add hl,de
        ld a,(hl)
        or a
        jr nz,.sect
        ld a,(cpm_grow)
        or a
        jr z,.hole
        push hl
        call cpm_balloc
        pop hl
        jr c,.full
        ld (hl),a
        push af
        call cpm_dput
        pop af
.sect   ld l,a
        ld h,0
        add hl,hl                       ; two sectors a block
        ld a,(cw_pos+1)
        rrca
        and 1
        ld e,a
        ld d,0
        add hl,de
        or a
        ret
.hole   ld a,EIO
        scf
        ret
.full   ld a,ENOSPC
        scf
        ret

; cpm_trim - take the #1A padding of the last record off cw_len
cpm_trim:
        ld hl,(cw_len)
        ld a,(cw_len+2)
        or h
        or l
        ret z
        ld a,(cw_len+2)
        ld de,1
        or a
        sbc hl,de
        sbc a,0
        ld (cw_pos),hl
        ld (cw_pos+2),a
        xor a
        ld (cpm_grow),a
        call cpm_sector
        ret c
        call fd_get
        ret c
        ld hl,(cw_pos)
        ld a,h
        and 1
        ld h,a
        ld de,fd_buf
        add hl,de
        ld b,128
.back   ld a,(hl)
        cp #1A
        jr nz,.done
        dec hl
        djnz .back
.done   ld a,128
        sub b                           ; bytes of padding
        ld e,a
        ld d,0
        ld hl,(cw_len)
        or a
        sbc hl,de
        ld (cw_len),hl
        ld a,(cw_len+2)
        sbc a,0
        ld (cw_len+2),a
        or a
        ret

;-----------------------------------------------------------------------------
; the file system calls (bank 1 reaches these with FARCALL)
;-----------------------------------------------------------------------------
; cpmfs_stat - HL = path inside the mount -> statbuf
cpmfs_stat:
        ld (cpm_path),hl
        ld hl,statbuf
        ld b,16
.zero   ld (hl),0
        inc hl
        djnz .zero
        ld a,FS_CPMFS
        ld (statbuf+ST_FS),a
        ld a,1
        ld (statbuf+ST_NLINK),a
        ld a,100                        ; gid "users"
        ld (statbuf+ST_GID),a
        ld hl,(cpm_path)
        ld a,(hl)
        or a
        jr nz,.file
        ld hl,S_IFDIR | #1FD
        ld (statbuf+ST_MODE),hl
        ret
.file   call cpm_parse
        ret c
        call cpm_size
        ld a,ENOENT
        ret c
        ld hl,(cpm_sz)
        ld (statbuf+ST_SIZE),hl
        ld a,(cpm_sz+2)
        ld (statbuf+ST_SIZE+2),a
        ld hl,S_IFREG | #1B4            ; rw-rw-r--
        ld a,(cpm_attr)
        rla
        jr nc,.rw
        ld hl,S_IFREG | #124            ; r--r--r--
.rw     ld (statbuf+ST_MODE),hl
        ld hl,(cpm_path)                ; the store's own files are root's
        call sv_guard
        jr nz,.done
        ld hl,S_IFREG | #180
        ld (statbuf+ST_MODE),hl
        xor a
        ld (statbuf+ST_GID),a
.done   xor a
        ret

; cpmfs_open - HL = path inside the mount, C = open flags.
; out: A = FT_CPM and HL = handle, or A = FT_CPMDIR. CF=1 A=errno
cpmfs_open:
        ld a,c
        ld (cpm_fl),a
        ld a,(hl)
        or a
        jr nz,.file
        ld a,c
        and O_WRONLY
        ld a,EISDIR
        scf
        ret nz
        ld hl,0
        ld a,FT_CPMDIR
        or a
        ret
.file   call cpm_parse
        ret c
        call cpm_opened                 ; one writer, or any number of readers
        ld c,a
        ld a,(cpm_fl)
        and O_WRONLY
        jr z,.rd
        ld a,c
        or a
        jr nz,.busy
        jr .slot
.rd     bit 1,c
        jr nz,.busy
.slot   ld hl,cpm_ft
        ld b,CPM_NF
        ld de,CF_SIZEOF
.free   ld a,(hl)
        or a
        jr z,.got
        add hl,de
        djnz .free
        ld a,ENFILE
        scf
        ret
.busy   ld a,EBUSY
        scf
        ret
.got    ld (cpm_hp),hl
        ld a,CPM_NF
        sub b
        ld (cpm_hn),a
        ld hl,cw                        ; the new handle, in cw
        ld b,CF_SIZEOF
.zero   ld (hl),0
        inc hl
        djnz .zero
        ld hl,cpm_nm
        ld de,cw_name
        ld bc,11
        ldir
        ld a,#FF
        ld (cw_ext),a
        ld a,1
        ld (cw_mode),a
        call fd_spin
        ld hl,cpm_nm
        ld (cpm_np),hl
        call cpm_size
        jr c,.missing
        ld hl,(cpm_sz)
        ld (cw_len),hl
        ld a,(cpm_sz+2)
        ld (cw_len+2),a
        ld a,(cpm_fl)
        and O_WRONLY
        jr nz,.write
        call cpm_trim                   ; reading: up to the padding
        ret c
        jr .start
.write  ld a,2
        ld (cw_mode),a
        ld a,(cpm_fl)
        and O_APPEND
        jr z,.empty
        call cpm_trim                   ; appending: go on where the text ends
        ret c
        ld hl,(cw_len)
        ld (cw_pos),hl
        ld a,(cw_len+2)
        ld (cw_pos+2),a
        ld a,#FF
        ld (cw_ext),a
        jr .ready
.empty  ld hl,cpm_nm                    ; writing: start the file again
        ld (cpm_np),hl
        call cpm_erase
        jr .create
.missing
        ld a,(cpm_fl)
        and O_CREAT
        ld a,ENOENT
        scf
        ret z
        ld a,(cpm_fl)
        and O_WRONLY
        jr z,.create
        ld a,2
        ld (cw_mode),a
.create ld hl,cpm_nm
        ld (cpm_np),hl
        ld c,0
        call cpm_newext
        ret c
        ld hl,0
        ld (cw_len),hl
        xor a
        ld (cw_len+2),a
.start  ld hl,0
        ld (cw_pos),hl
        xor a
        ld (cw_pos+2),a
        ld a,#FF
        ld (cw_ext),a
.ready  call cpm_hsave
        ld a,(cpm_hn)
        ld l,a
        ld h,0
        ld a,FT_CPM
        or a
        ret

; cpm_read - A = handle, HL = user buffer, BC = length -> BC = bytes read
cpm_read:
        ld (cpm_ubuf),hl
        ld (cpm_ulen),bc
        ld hl,0
        ld (cpm_ucnt),hl
        call cpm_hload
        ret c
        ld a,(cw_mode)
        dec a
        ld a,EBADF
        scf
        ret nz
        call fd_spin
        xor a
        ld (cpm_grow),a
.loop   ld hl,(cw_len)                  ; left in the file, 16 bits at most
        ld de,(cw_pos)
        ld a,(cw_len+2)
        or a
        sbc hl,de
        ld e,a
        ld a,(cw_pos+2)
        ld d,a
        ld a,e
        sbc a,d
        jr z,.small
        ld hl,#FFFF
.small  call cpm_piece                  ; BC = what this pass moves
        jr z,.done
        push bc
        call cpm_sector
        call nc,fd_get
        pop bc
        jr c,.fail
        push bc
        call cpm_inbuf
        ld de,(cpm_ubuf)
        call uto
        pop bc
        call cpm_adv
        jr .loop
.done   call cpm_hsave
        ld bc,(cpm_ucnt)
        xor a
        ret
.fail   push af
        call cpm_hsave
        pop af
        scf
        ret

; cpm_write - A = handle, HL = user buffer, BC = length -> BC = written
cpm_write:
        ld (cpm_ubuf),hl
        ld (cpm_ulen),bc
        ld hl,0
        ld (cpm_ucnt),hl
        call cpm_hload
        ret c
        ld a,(cw_mode)
        cp 2
        ld a,EBADF
        scf
        ret nz
        call fd_spin
        ld a,1
        ld (cpm_grow),a
.loop   ld hl,#FFFF
        call cpm_piece
        jr z,.done
        push bc
        call cpm_sector
        jr c,.fail1
        ld a,(cw_pos)                   ; a sector written from its start
        ld e,a                          ; need not be read first
        ld a,(cw_pos+1)
        and 1
        or e
        jr nz,.old
        call fd_new
        jr .have
.old    call fd_get
.have   jr c,.fail1
        pop bc
        push bc
        call cpm_inbuf
        ex de,hl
        ld hl,(cpm_ubuf)
        call ufrom
        ld a,1
        ld (fd_dirty),a
        pop bc
        call cpm_adv
        ld hl,(cw_pos)                  ; the file ends where it was written
        ld (cw_len),hl
        ld a,(cw_pos+2)
        ld (cw_len+2),a
        jr .loop
.done   call cpm_hsave
        ld bc,(cpm_ucnt)
        xor a
        ret
.fail1  pop bc
        push af
        call cpm_hsave
        pop af
        scf
        ret

; cpm_piece - BC = min(cpm_ulen, HL, bytes to the end of the sector). Z if 0
cpm_piece:
        ld a,(cw_pos+1)
        and 1
        ld d,a
        ld a,(cw_pos)
        ld e,a
        push hl
        ld hl,512
        or a
        sbc hl,de
        ex de,hl                        ; DE = room in the sector
        pop hl
        call .min
        ld hl,(cpm_ulen)
        call .min
        ld b,d
        ld c,e
        ld a,b
        or c
        ret
.min    push hl                         ; DE = min(DE, HL)
        or a
        sbc hl,de
        pop hl
        ret nc
        ex de,hl
        ret
; cpm_inbuf - HL = where byte cw_pos is in fd_buf. Keeps BC.
cpm_inbuf:
        ld hl,(cw_pos)
        ld a,h
        and 1
        ld h,a
        ld de,fd_buf
        add hl,de
        ret
; cpm_adv - BC bytes were moved
cpm_adv:
        ld hl,(cw_pos)
        add hl,bc
        ld (cw_pos),hl
        jr nc,.nc
        ld hl,cw_pos+2
        inc (hl)
.nc     ld hl,(cpm_ubuf)
        add hl,bc
        ld (cpm_ubuf),hl
        ld hl,(cpm_ucnt)
        add hl,bc
        ld (cpm_ucnt),hl
        ld hl,(cpm_ulen)
        or a
        sbc hl,bc
        ld (cpm_ulen),hl
        ret

; cpm_close - A = handle. A file that was written gets its record count,
; its padding and its place in the directory on the disc. CF=1 A=errno
cpm_close:
        call cpm_hload
        ret c
        ld a,(cw_mode)
        cp 2
        jr nz,.free
        call fd_spin
        xor a
        ld (cpm_grow),a
        ld a,(cw_ext)
        inc a
        jr z,.dir                       ; nothing was written
        ld a,(cw_pos+1)                 ; the extent the position is in
        rlca
        rlca
        and 3
        ld c,a
        ld a,(cw_pos+2)
        add a,a
        add a,a
        or c
        ld hl,cw_extn
        cp (hl)
        ld b,#80
        jr nz,.rc                       ; just past it: the extent is full
        ld a,(cw_pos+1)
        and #3F
        add a,a
        ld b,a
        ld a,(cw_pos)
        or a
        jr z,.rc
        inc b
        cp 129
        jr c,.rc
        inc b
.rc     push bc
        ld a,(cw_ext)
        ld (cpm_dn),a
        call cpm_dget
        pop bc
        ld a,b
        ld (fd_de+15),a
        call cpm_dput
        ld a,(cw_pos)                   ; pad the last record
        and 127
        jr z,.dir
        call cpm_sector
        call nc,fd_get
        jr c,.fail
        call cpm_inbuf
        ld a,(cw_pos)                   ; (by the place in the file, not by the address: fd_buf is not
.pad    ld (hl),#1A                     ; at a multiple of 128, and up to 24 bytes behind it were
        inc hl                          ; written over, ld_tab among them, until base 0.9.12)
        inc a
        and 127
        jr nz,.pad
        ld a,1
        ld (fd_dirty),a
.dir    call fd_flush
        call nc,cpm_dflush
        jr c,.fail
.free   ld hl,(cpm_hp)
        ld (hl),0
        xor a
        ret
.fail   ld hl,(cpm_hp)
        ld (hl),0
        scf
        ret

; cpmfs_readdir - A = where the listing is: the next name -> kbuf, A = where
; it is then. CF=1 at the end
cpmfs_readdir:
.next   cp 64
        ccf
        ret c
        ld (cpm_dn),a
        call cpm_dget
        ld a,(fd_de)                    ; user 0, first extent
        ld hl,fd_de+12
        or (hl)
        ld hl,fd_de+14
        or (hl)
        jr z,.name
        ld a,(cpm_dn)
        inc a
        jr .next
.name   ld hl,fd_de+1
        ld de,kbuf
        ld b,8
        call .copy
        ld a,(fd_de+9)
        and #7F
        cp ' '
        jr z,.end
        ld a,'.'
        ld (de),a
        inc de
        ld hl,fd_de+9
        ld b,3
        call .copy
.end    xor a
        ld (de),a
        ld a,(cpm_dn)
        inc a
        or a
        ret
.copy   ld a,(hl)
        and #7F
        cp ' '
        ret z
        ld (de),a
        inc hl
        inc de
        djnz .copy
        ret

; cpmfs_unlink - HL = path inside the mount
cpmfs_unlink:
        ld a,(hl)
        or a
        ld a,EISDIR
        scf
        ret z
        call cpm_parse
        ret c
        call cpm_opened
        or a
        ld a,EBUSY
        scf
        ret nz
        call fd_spin
        call cpm_erase
        ld a,ENOENT
        ret c
        jp cpm_dflush

; cpm_mount - a disc is being mounted: read it in. cpm_umount - it goes
; away: EBUSY while files on it are open.
cpm_mount:
        ld a,(cpm_mounted)
        or a
        ld a,EBUSY
        scf
        ret nz
        call cpm_drop
        call cpm_attach
        ret c
        ld a,1
        ld (cpm_mounted),a
        or a
        ret
cpm_umount:
        ld hl,cpm_ft
        ld b,CPM_NF
        ld de,CF_SIZEOF
.open   ld a,(hl)
        or a
        ld a,EBUSY
        scf
        ret nz
        add hl,de
        djnz .open
        call cpm_dflush
        xor a
        ld (cpm_mounted),a
        call cpm_drop
        or a
        ret
