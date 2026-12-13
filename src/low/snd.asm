;=============================================================================
; LinCPC - sound: the AY-3-8912 played from note queues (LOW)
;
; The PSG sits behind the PPI, which the 50 Hz keyboard scan drives, so the
; chip is only ever touched here, in the interrupt, right after kbd_scan.
; The system call (k2/snd.asm) and the terminal's bell (BEL, tp_ctrl) only
; put notes into the queues. A note is 6 bytes:
;       +0 +1  tone period (1 MHz / 16 / Hz; 0: no tone)
;       +2     noise period (1-31; 0: no noise)
;       +3     volume 0-15 in the low nibble; the high nibble n: one step
;              quieter every n frames (0: it stays)
;       +4     frames (50ths of a second)
;       +5     slide: added to the tone period every frame (signed)
; Each channel (A, B, C) has a queue of SQ_N notes and the note it plays,
; 8 bytes in snd_ch:
;       +0 +1 period, +2 noise, +3 volume, +4 steps, +5 step count,
;       +6 frames left (0: silent), +7 slide
;=============================================================================

; snd_tick - interrupt context, 50 Hz. Uses AF, BC, DE, HL (IX is saved).
snd_tick:
        ld a,(snd_act)
        or a
        ret z
        push ix
        ld ix,snd_ch                    ; a channel that is silent takes its
        ld c,0                          ; next note
.load   ld a,(ix+6)
        or a
        call z,snd_next
        ld de,8
        add ix,de
        inc c
        ld a,c
        cp 3
        jr c,.load
        call snd_out
        ld ix,snd_ch                    ; and every one goes a frame on
        ld b,3
        ld c,0                          ; (C: something still plays)
.step   call snd_step
        ld a,(ix+6)
        or c
        ld c,a
        ld de,8
        add ix,de
        djnz .step
        ld a,c                          ; nothing plays any more: the silence
        or a                            ; to the chip, then rest
        jr nz,.on
        call snd_out
        pop ix
        ld hl,snd_qn
        or (hl)
        inc hl
        or (hl)
        inc hl
        or (hl)
        ld (snd_act),a
        ret
.on     pop ix
        ret

; snd_next - channel C, its state at IX: the next note of its queue, if any.
; Keeps BC, IX.
snd_next:
        ld hl,snd_qn
        ld a,l
        add a,c
        ld l,a
        jr nc,.nc
        inc h
.nc     ld a,(hl)
        or a
        ret z
        dec (hl)
        dec hl                          ; snd_qh is just before snd_qn:
        dec hl                          ; snd_qh + C = snd_qn + C - 3
        dec hl
        ld a,(hl)                       ; the head
        ld e,a
        inc a
        and SQ_N-1
        ld (hl),a
        ld l,c                          ; the note: snd_q + (C * SQ_N + head) * 6
        ld h,0
        add hl,hl
        add hl,hl
        add hl,hl                       ; * SQ_N (8)
        ld a,l
        add a,e
        ld l,a
        add hl,hl                       ; * 6
        ld d,h
        ld e,l
        add hl,hl
        add hl,de
        ld de,snd_q
        add hl,de
        ld a,(hl)                       ; period
        ld (ix+0),a
        inc hl
        ld a,(hl)
        ld (ix+1),a
        inc hl
        ld a,(hl)                       ; noise
        ld (ix+2),a
        inc hl
        ld a,(hl)                       ; volume, steps
        and 15
        ld (ix+3),a
        ld a,(hl)
        rrca
        rrca
        rrca
        rrca
        and 15
        ld (ix+4),a
        ld (ix+5),a
        inc hl
        ld e,(hl)                       ; frames (at least 1)
        inc hl
        ld a,(hl)                       ; slide
        ld (ix+7),a
        ld a,e
        or a
        jr nz,.fr
        inc a
.fr     ld (ix+6),a
        ret

; snd_step - the state at IX, one frame on. Keeps BC, IX.
snd_step:
        ld a,(ix+6)
        or a
        ret z
        dec (ix+6)
        ld a,(ix+7)                     ; the slide
        or a
        jr z,.vol
        ld e,a
        ld d,0
        bit 7,a
        jr z,.pos
        dec d
.pos    ld l,(ix+0)
        ld h,(ix+1)
        add hl,de
        ld a,h                          ; 1 to 4095
        and #F0
        jr z,.ok
        ld hl,#0FFF
        bit 7,d
        jr z,.ok
        ld hl,1
.ok     ld a,h
        or l
        jr nz,.nz
        inc l
.nz     ld (ix+0),l
        ld (ix+1),h
.vol    ld a,(ix+4)                     ; quieter by steps
        or a
        ret z
        dec (ix+5)
        ret nz
        ld (ix+5),a
        ld a,(ix+3)
        or a
        ret z
        dec (ix+3)
        ret

; snd_out - the state of the three channels to the chip. Keeps IX.
snd_out:
        push ix
        ld ix,snd_ch
        ld d,%00111111                  ; the mixer: all off (bit 6: port A
        ld c,0                          ; stays an input, the keyboard's)
.ch     ld e,0                          ; silent: volume 0
        ld a,(ix+6)
        or a
        jr z,.vol
        ld a,c                          ; the tone period
        add a,a
        ld e,(ix+0)
        call psg_w
        ld a,c
        add a,a
        inc a
        ld e,(ix+1)
        call psg_w
        ld a,(ix+0)
        or (ix+1)
        jr z,.nt
        ld a,c                          ; tone on: bit C off
        call snd_bit
        cpl
        and d
        ld d,a
.nt     ld a,(ix+2)
        or a
        jr z,.nn
        ld e,a
        ld a,6
        call psg_w                      ; noise period
        ld a,c
        add a,3
        call snd_bit
        cpl
        and d
        ld d,a
.nn     ld e,(ix+3)
.vol    ld a,c
        add a,8
        call psg_w
        ld a,c
        ld bc,8
        add ix,bc
        ld c,a
        inc c
        ld a,c
        cp 3
        jr c,.ch
        pop ix
        ld e,d
        ld a,7
; psg_w - AY register A = E. Keeps HL, DE, C.
psg_w:  push bc
        ld b,#F4
        out (c),a
        ld bc,#F6C0
        out (c),c
        xor a
        out (c),a
        ld b,#F4
        out (c),e
        ld bc,#F680
        out (c),c
        xor a
        out (c),a
        pop bc
        ret

; snd_bit - A = 1 << A
snd_bit:
        push bc
        ld b,a
        ld a,1
        inc b
.sh     dec b
        jr z,.done
        add a,a
        jr .sh
.done   pop bc
        ret

; snd_beep - the terminal's bell (BEL): a short beep on channel A, if no
; program has the sound and A is silent. Any context: the note's frames are
; written last, and that byte is what makes the tick play it.
snd_beep:
        ld a,(snd_owner)
        ld hl,snd_qn
        or (hl)
        ld hl,snd_ch+6
        or (hl)
        ret nz
        ld hl,78                        ; 800 Hz
        ld (snd_ch),hl
        xor a
        ld (snd_ch+2),a                 ; no noise
        ld (snd_ch+7),a                 ; no slide
        ld a,12
        ld (snd_ch+3),a
        ld a,2                          ; quieter every 2 frames
        ld (snd_ch+4),a
        ld (snd_ch+5),a
        ld a,8
        ld (snd_ch+6),a
        ld (snd_act),a
        ret
