;=============================================================================
; crc.asm - cpk's CRC-32 (zlib's) over a buffer, the loop that a package's every byte goes
; through (sdk/cpk/cpk.cpp, crc_add). In C it was most of the time of unpacking.
;
; Only relative jumps: cpk copies the bytes (crc.h, tools/mkblob.py) into an array of its
; data and calls them there through desk_call(address, arguments ...) of the library, which
; jumps here with its own first argument still on the stack:
;
;   desk_call(g_crcx, crc, p, n, tlo, thi)
;     crc  the CRC so far: 4 bytes, the low byte first (cpk's g_clo, g_chi)
;     p, n the bytes (n 1-32767)
;     tlo, thi  cpk's tables: 256 words each, the CRC's low and high halves for an index
;
; Keeps IX (the C++ frame) and IY.
;=============================================================================
        org BLORG
        push ix
        ld ix,0
        add ix,sp                       ; (ix+2) back, (ix+4) the address, (ix+6) crc ...
        ld l,(ix+6)
        ld h,(ix+7)
        ld c,(hl)                       ; C B E D = the CRC's bytes, low first
        inc hl
        ld b,(hl)
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        ld l,(ix+8)                     ; HL = p
        ld h,(ix+9)
.byte   ld a,(hl)
        inc hl
        push hl
        xor c                           ; the index: the low byte with the byte
        ld l,a
        ld h,0
        add hl,hl
        push hl
        ld a,l
        add a,(ix+12)
        ld l,a
        ld a,h
        adc a,(ix+13)
        ld h,a
        ld a,(hl)                       ; the CRC >> 8, with tlo and thi
        xor b
        ld c,a
        inc hl
        ld a,(hl)
        xor e
        ld b,a
        pop hl
        ld a,l
        add a,(ix+14)
        ld l,a
        ld a,h
        adc a,(ix+15)
        ld h,a
        ld a,(hl)
        xor d
        ld e,a
        inc hl
        ld d,(hl)
        pop hl
        ld a,(ix+10)                    ; n - 1
        or a
        jr nz,.low
        dec (ix+11)
.low    dec (ix+10)
        ld a,(ix+10)
        or (ix+11)
        jr nz,.byte
        ld l,(ix+6)
        ld h,(ix+7)
        ld (hl),c
        inc hl
        ld (hl),b
        inc hl
        ld (hl),e
        inc hl
        ld (hl),d
        pop ix
        ret
