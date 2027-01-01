; bars.asm - a screen of Mode 0 drawn by a program in assembly without the C library
;       asm bars.asm        and then        ./bars          (a key ends it)
;
; The kernel's numbers and the macro SYS come from lincpc.inc; docs/API.md says what each call takes.
        include "lincpc.inc"

start:  ld c,0                          ; Mode 0: the screen is ours, and blank
        ld a,GFX_OPEN
        SYS NR_GFX
        jr c,bad
        ld hl,keys                      ; (the keys that typed our name: not meant for us)
        ld a,GFX_PRESS
        SYS NR_GFX
        ld hl,inks
        ld a,GFX_INKS
        SYS NR_GFX

        ld b,16                         ; sixteen bars, one of each pen, five bytes wide
        ld de,0                         ; where on the screen
        ld hl,pens
bar:    push bc
        push de
        push hl
        ld a,(hl)
        ld b,5
        ld c,200
        call GFX_FILL
        pop hl
        inc hl
        pop de
        ex de,hl
        ld bc,5
        add hl,bc
        ex de,hl
        pop bc
        djnz bar

wait:   ld a,GFX_WAIT                   ; the next frame: others run meanwhile
        SYS NR_GFX
        ld hl,keys                      ; the keys that were pressed since the last time
        ld a,GFX_PRESS
        SYS NR_GFX
        ld hl,keys
        ld b,10
        xor a
any:    or (hl)
        inc hl
        djnz any
        or a
        jr z,wait

        ld a,GFX_CLOSE                  ; back to the console
        SYS NR_GFX
        xor a
        ret
bad:    ld a,1                          ; no screen for us (over the network, say): status 1
        ret

; The two pixels of a byte in Mode 0 have their pen's four bits in this order
        macro PEN p
        db ({p}&1)*#C0 + (({p}>>1)&1)*#0C + (({p}>>2)&1)*#30 + (({p}>>3)&1)*#03
        mend
n = 0
pens:   repeat 16
        PEN n
n = n+1
        rend
inks:   db 0,26,24,6,18,2,15,20,9,1,16,22,11,4,12,13
        db 0                            ; the border
keys:   ds 10
