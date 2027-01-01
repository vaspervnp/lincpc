;=============================================================================
; pt3tick.asm - a 50th of one channel of a ProTracker 3 module: p3_tick of pt3.h (plan item 238)
;
; In assembler because it is needed 150 times a second and took 6 ms each in C++: more time than there is. 0.5 here.
; tools/mkblob.py makes it relocatable; desk_call(tick, channel, registers, its number, globals): the channel is struct P3Chan,
; the globals are the notes' periods, the volumes, the module, what is added to the noise and to the envelope.
;=============================================================================
        org BLORG
NOTE    equ 2
VOL     equ 4
ON      equ 6
ENV     equ 8
SAM     equ 10
ORN     equ 12
PSAM    equ 14
PORN    equ 16
AMP     equ 22
NOISE   equ 24
ENVS    equ 26
ACC     equ 28
SLIDE   equ 30
STEP    equ 32
DELAY   equ 34
COUNT   equ 36
GLISS   equ 38
TO      equ 40
DELTA   equ 42
ONOFF   equ 44
ONFOR   equ 46
OFFFOR  equ 48

tick:   push ix
        ld hl,6
        add hl,sp
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        push de
        pop ix
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld (t_r),de
        ld a,(hl)
        ld (t_k),a
        inc hl
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        ld (t_g),de
        ex de,hl                        ; the first three of the globals here
        ld de,t_notes
        ld bc,6
        ldir
        xor a
        ld (t_a),a
        ld a,9
        ld (t_mix),a
        ld a,(ix+ON)
        or a
        jp z,t_out
        ld l,(ix+PSAM)                  ; the sample's step: B0, B1, what is added to the tone
        ld h,0
        add hl,hl
        add hl,hl
        ld e,(ix+SAM)
        ld d,(ix+SAM+1)
        add hl,de
        inc hl
        inc hl
        ld de,(t_m)
        add hl,de
        ld c,(hl)                       ; C = B0
        inc hl
        ld b,(hl)                       ; B = B1
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        ld l,(ix+ACC)
        ld h,(ix+ACC+1)
        add hl,de
        bit 6,b
        jr z,t_noacc
        ld (ix+ACC),l
        ld (ix+ACC+1),h
t_noacc:
        push hl
        ld l,(ix+PORN)                  ; the ornament's half tones
        ld h,0
        ld e,(ix+ORN)
        ld d,(ix+ORN+1)
        add hl,de
        inc hl
        inc hl
        ld de,(t_m)
        add hl,de
        ld e,(hl)
        ld a,(ix+NOTE)
        add a,e
        bit 7,e
        jr z,t_up
        jr c,t_note                     ; (down: no carry is below the first)
        xor a
        jr t_note
t_up:   cp 96
        jr c,t_note
        ld a,95
t_note: ld l,a
        ld h,0
        add hl,hl
        ld de,(t_notes)
        add hl,de
        ld e,(hl)
        inc hl
        ld d,(hl)
        pop hl
        add hl,de
        ld e,(ix+SLIDE)
        ld d,(ix+SLIDE+1)
        add hl,de
        ex de,hl                        ; DE = the period
        ld a,(t_k)
        add a,a
        call t_reg
        ld (hl),e
        inc hl
        ld a,d
        and 15
        ld (hl),a
        ld a,(ix+COUNT)                 ; the tone's slide
        or a
        jr z,t_slid
        dec (ix+COUNT)
        jr nz,t_slid
        ld a,(ix+DELAY)
        ld (ix+COUNT),a
        ld l,(ix+SLIDE)
        ld h,(ix+SLIDE+1)
        ld e,(ix+STEP)
        ld d,(ix+STEP+1)
        add hl,de
        ld (ix+SLIDE),l
        ld (ix+SLIDE+1),h
        ld a,(ix+GLISS)
        or a
        jr nz,t_slid
        ld a,d
        ld e,(ix+DELTA)                 ; is it there?
        ld d,(ix+DELTA+1)
        rla
        jr nc,t_cmp
        ex de,hl
t_cmp:  or a
        sbc hl,de
        bit 7,h
        jr nz,t_slid
        ld a,(ix+TO)
        ld (ix+NOTE),a
        xor a
        ld (ix+COUNT),a
        ld (ix+SLIDE),a
        ld (ix+SLIDE+1),a
t_slid: bit 7,c                         ; how loud: louder or quieter each time
        jr z,t_amp
        ld a,(ix+AMP)
        bit 6,c
        jr z,t_down
        cp 15
        jr z,t_amp
        inc a
        jr t_seta
t_down: cp -15
        jr z,t_amp
        dec a
t_seta: ld (ix+AMP),a
t_amp:  ld a,b
        and 15
        add a,(ix+AMP)
        bit 7,a
        jr z,t_pos
        xor a
t_pos:  cp 16
        jr c,t_loud
        ld a,15
t_loud: ld e,a
        ld a,(ix+VOL)
        add a,a
        add a,a
        add a,a
        add a,a
        or e
        ld l,a
        ld h,0
        ld de,(t_vol)
        add hl,de
        ld a,(hl)
        bit 0,c
        jr nz,t_noenv
        ld e,a
        ld a,(ix+ENV)
        or a
        ld a,e
        jr z,t_noenv
        or 16
t_noenv:
        ld (t_a),a
        ld hl,(t_g)
        ld de,6
        add hl,de                       ; HL -> what is added to the noise, and behind it to the envelope
        ld a,c
        rra
        bit 7,b
        jr z,t_noise
        and 15
        bit 5,c
        jr z,t_plus
        or #F0
t_plus: ld e,a
        rla
        sbc a,a
        ld d,a
        push hl
        ld l,(ix+ENVS)
        ld h,(ix+ENVS+1)
        add hl,de
        bit 5,b
        jr z,t_nokeep
        ld (ix+ENVS),l
        ld (ix+ENVS+1),h
t_nokeep:
        ex de,hl
        pop hl
        inc hl
        inc hl
        ld a,(hl)
        add a,e
        ld (hl),a
        inc hl
        ld a,(hl)
        adc a,d
        ld (hl),a
        jr t_mixer
t_noise:
        and 31
        add a,(ix+NOISE)
        ld (hl),a
        bit 5,b
        jr z,t_mixer
        ld (ix+NOISE),a
t_mixer:
        ld a,b
        rrca
        rrca
        rrca
        rrca
        and 9
        ld (t_mix),a
        ld e,(ix+SAM)                   ; the sample's next step, the ornament's
        ld d,(ix+SAM+1)
        ld a,(ix+PSAM)
        call t_step
        ld (ix+PSAM),a
        ld e,(ix+ORN)
        ld d,(ix+ORN+1)
        ld a,(ix+PORN)
        call t_step
        ld (ix+PORN),a
t_out:  ld a,(t_k)
        ld b,a
        add a,8
        call t_reg
        ld a,(t_a)
        ld (hl),a
        ld a,(t_mix)
        inc b
t_sh:   dec b
        jr z,t_or
        add a,a
        jr t_sh
t_or:   ld e,a
        ld a,7
        call t_reg
        ld a,(hl)
        or e
        ld (hl),a
        ld a,(ix+ONOFF)                 ; now and then silent
        or a
        jr z,t_ret
        dec (ix+ONOFF)
        jr nz,t_ret
        ld a,(ix+ON)
        xor 1
        ld (ix+ON),a
        ld a,(ix+ONFOR)
        jr nz,t_seto
        ld a,(ix+OFFFOR)
t_seto: ld (ix+ONOFF),a
t_ret:  pop ix
        ret

t_reg:  ld hl,(t_r)                     ; HL -> register A. Keeps the others
        add a,l
        ld l,a
        ret nc
        inc h
        ret
t_step: ld hl,(t_m)                     ; A + 1, or where the sample (the ornament) at DE goes on from after its last
        add hl,de
        inc a
        inc hl
        cp (hl)
        ret c
        dec hl
        ld a,(hl)
        ret
t_r:    dw 0
t_k:    db 0
t_g:    dw 0
t_notes:
        dw 0
t_vol:  dw 0
t_m:    dw 0
t_a:    db 0
t_mix:  db 0
