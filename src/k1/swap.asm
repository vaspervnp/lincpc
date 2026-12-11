;=============================================================================
; LinCPC kernel bank 1 - swap: more file data than there is memory
;
; With a swap file (swapon: LINCPC.SWP on the M4's SD card), a pool with no
; free page does not mean "No space left": pg_alloc calls sw_out, which
; writes one page of a regular file's data to the file and frees it. In the
; file's chain the page is replaced by a swap id (see low/page.asm). When
; rf_page later walks into a swap id, sw_in brings the page back, which may
; send another one out. Only file data moves: directories, the inode table,
; pipes, terminals and the process areas stay in memory.
;
; Nothing here sleeps or touches kbuf, so it can run in the middle of any
; file system operation. The page rf_page stands on is pinned (sw_pin), and
; so the one file that is being read or written can be the one that gives
; up pages: a file can be larger than memory.
;
; The saved image (fs_save) reads swapped pages straight from the swap file
; without bringing them back. If a saved system no longer fits in memory,
; fs_load starts the swap file by itself before unpacking it.
;=============================================================================
SW_DEFAULT      equ 4                   ; map pages: 512 slots, 128K

; sw_iget - read inode HL into sw_i without loading it (ino stays)
sw_iget:
        ld (sw_n),hl
        call ino_loc
        ld (sw_iloc),hl
        ld (sw_ioff),a
        ld de,sw_i
        ld bc,I_SIZEOF
        jp far_rd

; sw_first - HL = the new first element of the chain of inode sw_n: into
; the inode table, and into the loaded inode if it is that one
sw_first:
        ld (sw_i+I_FIRST),hl
        ld hl,(sw_iloc)
        ld a,(sw_ioff)
        add a,I_FIRST
        ld de,sw_i+I_FIRST
        ld bc,2
        call far_wr
        ld hl,(sw_n)
        ld de,(ino_n)
        or a
        sbc hl,de
        ret nz
        ld hl,(sw_i+I_FIRST)
        ld (ino+I_FIRST),hl
        ret

; sw_out - send one page of file data to the swap file and free it.
; CF=1: there is nothing that can go, or the card refused it
sw_out: ld b,NINODE
.ino    push bc
        ld hl,(sw_hand)
        call sw_iget
        ld a,(sw_i+I_MODE+1)
        and #F0
        cp S_IFREG >> 8
        jr nz,.nexti
        ld hl,0
        ld (sw_pred),hl
        ld hl,(sw_i+I_FIRST)
.walk   ld a,h
        or l
        jr z,.nexti
        ld a,h
        and l
        inc a
        jr z,.nexti
        bit 7,l
        jr nz,.step                     ; in the file already
        ld de,(sw_pin)
        ld a,l
        cp e
        jr nz,.take
        ld a,h
        cp d
        jr nz,.take
.step   ld (sw_pred),hl
        call pg_next
        jr .walk
.nexti  ld hl,(sw_hand)                 ; this file has nothing more to give
        inc hl
        ld a,l
        cp NINODE
        jr c,.hand
        ld hl,2
.hand   ld (sw_hand),hl
        pop bc
        djnz .ino
        scf
        ret
.take   pop bc
        ld (sw_page),hl
        call sw_slot
        ret c
        ld (sw_id),hl
        ld hl,(sw_page)
        xor a
        ld de,sw_buf
        ld bc,256
        call far_rd
        ld hl,(sw_id)
        ld a,1
        FARCALL sw_xfer
        jr c,.fail
        ld hl,(sw_page)
        call pg_next
        ex de,hl
        ld hl,(sw_id)
        call pg_link                    ; the slot takes the page's place in
        ld hl,(sw_pred)                 ; the chain
        ld a,h
        or l
        jr z,.first
        ld de,(sw_id)
        call pg_link
        jr .gone
.first  ld hl,(sw_id)
        call sw_first
.gone   ld de,(sw_page)                 ; rf_page must not remember it
        ld hl,rp_tab
        ld b,RP_N
.rp     push hl
        inc hl
        inc hl
        ld a,(hl)
        cp e
        jr nz,.rpn
        inc hl
        ld a,(hl)
        cp d
        jr nz,.rpn
        pop hl
        push hl
        xor a
        ld (hl),a
        inc hl
        ld (hl),a
.rpn    pop hl
        ld a,l
        add a,5
        ld l,a
        jr nc,.rpc
        inc h
.rpc    djnz .rp
        ld hl,(sw_page)
        call pg_free
        or a
        ret
.fail   ld hl,(sw_id)
        call pg_free
        scf
        ret

; sw_in - HL = a swap id in the chain of the loaded inode, DE = the page
; before it (0: it is the first). Bring the page back.
; out: HL = its page, linked where the swap id was. CF=1 A=errno
sw_in:  push hl
        ld hl,(ino_n)
        ld (sw_who),hl
        pop hl
sw_in_who:
        ld (sw_id2),hl
        ld (sw_pred2),de
        ld (sw_pin),de
        call pg_alloc
        ld de,0
        ld (sw_pin),de
        ld a,ENOMEM
        ret c
        ld (sw_page2),hl
        ld hl,(sw_id2)
        xor a
        FARCALL sw_xfer
        jr c,.fail
        ld hl,(sw_page2)
        xor a
        ld de,sw_buf
        ld bc,256
        call far_wr
        ld hl,(sw_id2)
        call pg_next
        ex de,hl
        ld hl,(sw_page2)
        call pg_link
        ld hl,(sw_pred2)
        ld a,h
        or l
        jr z,.first
        ld de,(sw_page2)
        call pg_link
        jr .linked
.first  ld hl,(sw_who)
        call sw_iget
        ld hl,(sw_page2)
        call sw_first
.linked ld hl,(sw_id2)
        call pg_free                    ; the slot is free again
        ld hl,(sw_page2)
        or a
        ret
.fail   ld hl,(sw_page2)
        call pg_free
        ld a,EIO
        scf
        ret

;-----------------------------------------------------------------------------
; swap(A = 1: on, HL = size in K (0: 128K; 32K to 1024K)
;      A = 0: off - every page comes back first, so it needs the memory)
; root only. CF=1 A=errno
;-----------------------------------------------------------------------------
sys_swap:
        push af
        push hl
        call is_root
        pop hl
        pop bc
        jp nz,vfs_eperm
        ld a,b
        or a
        jr z,sw_stop
        ld a,h
        or l
        jr z,sw_start
        ld b,5
.k      srl h
        rr l
        djnz .k
        ld a,h
        or a
        jr nz,.max
        ld a,l
        cp 33
        jr c,sw_start
.max    ld a,32
; sw_start - A = pages of the map (0: the usual size)
sw_start:
        or a
        jr nz,.size
        ld a,SW_DEFAULT
.size   ld b,a
        ld a,(sw_on)
        or a
        ld a,EBUSY
        scf
        ret nz
        push bc
        FARCALL sw_open
        pop bc
        ret c
        push bc
        call pg_alloc_run
        pop bc
        jr nc,.map
        FARCALL sw_close
        ld a,ENOMEM
        scf
        ret
.map    ld (sw_map),hl
        ld a,b
        ld (sw_pages),a
.zero   push bc
        push hl
        call pg_zero
        pop hl
        pop bc
        inc l
        djnz .zero
        ld hl,0
        ld (sw_used),hl
        ld (sw_pin),hl
        ld l,2
        ld (sw_hand),hl
        ld a,1
        ld (sw_on),a
        xor a
        ret

sw_stop:
        ld a,(sw_on)
        or a
        ld a,EINVAL
        scf
        ret z
        xor a
        ld (sw_on),a                    ; from here on nothing goes out
        ld hl,2
.ino    ld (sw_who),hl
        call sw_iget
        ld a,(sw_i+I_MODE+1)
        and #F0
        cp S_IFREG >> 8
        jr nz,.nexti
        ld de,0
        ld hl,(sw_i+I_FIRST)
.walk   ld a,h
        or l
        jr z,.nexti
        ld a,h
        and l
        inc a
        jr z,.nexti
        bit 7,l
        jr z,.step
        call sw_in_who
        jr c,.nomem
.step   ld d,h
        ld e,l
        push de
        call pg_next
        pop de
        jr .walk
.nexti  ld hl,(sw_who)
        inc hl
        ld a,l
        cp NINODE
        jr c,.ino
        FARCALL sw_close
        ld hl,(sw_map)
        ld a,(sw_pages)
        ld b,a
.free   push bc
        push hl
        call pg_free
        pop hl
        pop bc
        inc l
        djnz .free
        xor a
        ld (sw_pages),a
        jp rp_flush
.nomem  ld a,1                          ; not everything fits: swap stays
        ld (sw_on),a
        ld a,ENOMEM
        scf
        ret
