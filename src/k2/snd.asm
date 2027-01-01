;=============================================================================
; LinCPC kernel code in user bank 1 (bank 2 is full) - snd: notes for the AY chip's three channels
;
; The sound is one program's at a time: the first SND_PLAY makes it the
; caller's, until SND_CLOSE or the program's end or exec (snd_gone, through
; gfx_gone); another program gets EBUSY meanwhile. Notes go into the queues
; in LOW and the 50 Hz tick plays them (low/snd.asm), so a program queues a
; tune or an effect and goes on at once. Nothing here touches the chip.
;=============================================================================

; sys_snd - A = request, C = channel(s), HL = notes, B = count
; out: BC = the answer; CF=1 A = errno
sys_snd:
        ld (sn_hl),hl
        ld d,a
        ld e,c
        ld a,b
        ld (sn_b),a
        call gx_slot
        ld b,a                          ; B = the caller's slot + 1
        ld a,(snd_owner)
        or a
        jr z,.free
        cp b
        jr z,.mine
        ld a,EBUSY
        scf
        ret
.free   ld a,d                          ; playing makes it the caller's
        or a
        jr nz,.mine
        ld a,b
        ld (snd_owner),a
.mine   ld a,d
        or a
        jr z,sn_play
        dec a
        jr z,sn_stop
        dec a
        jp z,sn_busy
        dec a
        jp z,sn_close
sn_inval:
        ld a,EINVAL
        scf
        ret

; sn_play - channel E: as many of the notes as its queue has room for
sn_play:
        ld a,e
        cp 3
        jr nc,sn_inval
        ld bc,0                         ; C: how many went in
.note   ld a,(sn_b)
        cp c
        jr z,.done
        ld hl,snd_qn                    ; room?
        ld d,0
        add hl,de
        ld a,(hl)
        cp SQ_N
        jr nc,.done
        push hl
        di                              ; (the tick takes a note and changes both: between the two reads
        ld a,(hl)                       ; the place was one too far, and an old note was played: item 240)
        dec hl                          ; snd_qh + E
        dec hl
        dec hl
        add a,(hl)                      ; the free slot: (head + waiting) & 7
        ei
        and SQ_N-1
        ld l,e
        ld h,0
        add hl,hl
        add hl,hl
        add hl,hl
        add a,l
        ld l,a
        add hl,hl                       ; * 6
        push de
        ld d,h
        ld e,l
        add hl,hl
        add hl,de
        ld de,snd_q
        add hl,de
        ex de,hl                        ; DE = the slot
        push bc
        ld hl,(sn_hl)
        ld bc,6
        call ufrom                      ; (HL: behind it, the next note)
        ld (sn_hl),hl
        pop bc
        pop de
        pop hl
        inc (hl)                        ; now the tick may take it
        inc c
        ld a,1
        ld (snd_act),a
        jr .note
.done   xor a
        ret

; sn_stop - the channels of the bits of E: their queues dropped, silent
sn_stop:
        ld a,e
        ld hl,snd_qn
        ld de,snd_ch+6
        ld b,3
.ch     rrca
        jr nc,.next
        ld (hl),0                       ; first nothing waits, then nothing
        ex de,hl                        ; plays: the tick never starts a
        ld (hl),0                       ; note in between
        ex de,hl
.next   inc hl
        push af
        ld a,e
        add a,8
        ld e,a
        jr nc,.nc
        inc d
.nc     pop af
        djnz .ch
        ld a,1
        ld (snd_act),a                  ; (the silence is written)
        ld bc,0
        xor a
        ret

; sn_busy - channel E: BC = the notes it still has, the one playing counted
sn_busy:
        ld a,e
        cp 3
        jp nc,sn_inval
        ld hl,snd_qn
        ld d,0
        add hl,de
        ld c,(hl)
        add a,a                         ; snd_ch + 8 E + 6
        add a,a
        add a,a
        add a,6
        ld e,a
        ld hl,snd_ch
        add hl,de
        ld a,(hl)
        or a
        jr z,.idle
        inc c
.idle   ld b,0
        xor a
        ret

; sn_close - silence, and the sound is nobody's
sn_close:
        ld e,7
        call sn_stop
        xor a
        ld (snd_owner),a
        ld bc,0
        ret

; snd_gone - the current process ends or execs (gfx_gone)
snd_gone:
        call gx_slot
        ld b,a
        ld a,(snd_owner)
        cp b
        ret nz
        jr sn_close

; their data (they are in user bank 1, as kernel code, since bank 2 is full)
gx_hl:          ds 2            ; (sys_gfx)
gx_c:           ds 1
sn_hl:          ds 2            ; (sys_snd)
sn_b:           ds 1
gx_echo:        ds 1            ; the console's TL_ECHO bit before GFX_OPEN
