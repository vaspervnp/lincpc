;=============================================================================
; LinCPC kernel - more routines of LOW that its stored part has no room for
; (see u2/lowx.asm, whose bank has no room either): copied into LOW's data by
; lowx1_init at the boot (k1/boot.asm). Relative jumps inside a routine only.
;=============================================================================
lowx1_init:
        ld hl,rtt_src
        ld de,lx_rttake
        ld bc,RTT_LEN
        ldir
        ret

; rt_take (low/term.asm) - HL = user buffer, C = its size: what waits on the ring of remote
; terminal IX goes there, in one piece or two (the ring's end), not a byte at a time.
; A = bytes moved (0: nothing waits). Writers that waited for room go on.
rtt_src:
        push hl
        ld a,c
        cp 129
        jr c,.n
        ld c,128
.n      call tmap
        ld a,(ix+T_OH)
        sub (ix+T_OT)                   ; what waits
        cp c
        jr nc,.k
        ld c,a
.k      ld b,0
        push bc                         ; BC = how many go
        ld a,c
        or a
        jr z,.done
        ld a,(ix+T_OT)
        inc a
        call rt_slot                    ; HL = the first of them (keeps BC)
        ld de,kbuf
        ld a,(ix+T_OT)
        neg                             ; places up to the ring's end (0: 256)
        jr z,.one
        cp c
        jr nc,.one
        ld b,a                          ; two pieces: that many,
        ld a,c
        sub b
        push af
        ld c,b
        ld b,0
        ldir
        dec h                           ; and the rest from the ring's start
        pop af
        ld c,a
.one    ldir
.done   pop bc
        ld a,(ix+T_OT)
        add a,c
        ld (ix+T_OT),a
        call tunmap
        pop de                          ; user buffer
        push bc
        ld a,c
        or a
        jr z,.none
        ld hl,kbuf
        call uto
.none   push ix
        pop hl
        inc hl
        call wakeup
        pop bc
        ld a,c
        or a
        ret
RTT_LEN         equ $-rtt_src
        print "rt_take bytes: ",RTT_LEN
        assert RTT_LEN <= 100, "lx_rttake is larger than its place in LOW"
