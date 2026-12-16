;=============================================================================
; LinCPC - other languages in the console (LOW)
;
; Output is UTF-8. tputc decodes it here; a character beyond ASCII needs the
; language module, else it shows as '?'. A byte #80-#9F outside a sequence is
; still a glyph of the CPC's own graphics (ROM characters 128-159, glyphs
; 0-31), as before: neofetch's logo.
;
; The language module is code and data in a run of pool pages, loaded by
; `lang` (sdk/lang, root) through system call 60 (sys_lang, below) from the packs chosen
; (/usr/share/lang/*.lp): the glyphs of their characters, sorted by code
; point, and their keyboard layouts. Nothing of it is in memory before.
; src/lang/kmod.asm is its code; this is what calls it, through lg_call.
;
; A glyph of the module is glyph number G (0 up). The cell holds G & 127 (and
; bit 7, inverse video) as for any character, and a second byte, (G >> 7) + 1,
; says it is not the console's own font (0). The second bytes follow the cells
; in the terminal's far block; once a language is on (lg_ext), every terminal
; has them: the module's init gives the terminals that exist bigger blocks,
; vt_create and the window manager allocate bigger ones from then on.
;=============================================================================
LM_INIT         equ 0           ; entries of the module (src/lang/kmod.asm)
LM_FIND         equ 3           ; DE = code point -> HL = glyph, CF = none
LM_FETCH        equ 6           ; HL = glyph -> lg_glyph (keeps BC, DE)
LM_KEY          equ 9           ; C = a key's character -> lg_keys
LM_NEXT         equ 12          ; CTRL+SPACE: the next layout

lg_bank:        db 0            ; the module's bank, 0: there is none
lg_base:        dw 0            ; its address in the window (page aligned)
lg_ext:         db 0            ; terminals have second bytes (set once, by the module)
lg_page:        dw 0            ; its run of pages: the first id
lg_npg:         db 0            ; and how many
lg_old:         db 0
lg_tag:         db "  "         ; the layout on the status bar (the module sets it)
lg_glyph:       ds 8            ; what LM_FETCH found
lg_keys:        ds 8            ; what LM_KEY typed: a count, the bytes
lg_patch:       dw vt_npg+1     ; what the module's init makes bigger: a console's pages,
                dw wm_npg+1     ; a window's (both in K2: where it is allocated and freed)
                dw wm_fpg+1

; lg_call - A = entry of the module. HL, DE, BC and IX go in; A, F and what the entry says
; come back. The window's bank is the caller's again after.
lg_call:
        push hl
        ld hl,(lg_base)
        ld l,a
        ld (lg_jp+1),hl
        ld a,(cur_bank)
        ld (lg_old),a
        ld a,(lg_bank)
        call bank_set
        pop hl
        call lg_jp
        push af
        ld a,(lg_old)
        call bank_set
        pop af
        ret
lg_jp:  jp 0

; t_ext - HL = a cell of terminal IX -> HL = its second byte (W*H further). Keeps BC, DE.
t_ext:  push de
        push bc
        ld e,(ix+T_W)
        ld d,0
        ld b,(ix+T_H)
.m      add hl,de
        djnz .m
        pop bc
        pop de
        ret

; t_ext0 - B cells from HL: their second bytes to 0, if there are any. Keeps BC, DE, HL.
t_ext0: ld a,(lg_ext)
        or a
        ret z
        push hl
        push bc
        call t_ext
.z      ld (hl),0
        inc hl
        djnz .z
        pop bc
        pop hl
        ret

;-----------------------------------------------------------------------------
; UTF-8. T_ESC = #40 + the bytes still to come (bit 4: more than the console
; shows, U+10000 up); the code point so far in T_P1, T_P2.
;-----------------------------------------------------------------------------
; tp_utf - A = E = a byte from #80 up, outside a sequence
tp_utf: cp #A0
        jr c,.cpc                       ; #80-#9F alone: the CPC's graphics, glyphs 0-31
        cp #C0
        jr c,tp_bad                     ; another continuation byte alone
        ld d,#41
        ld b,#1F
        cp #E0
        jr c,.lead
        ld d,#42
        ld b,#0F
        cp #F0
        jr c,.lead
        ld d,#53
        ld b,#07
        cp #F8
        jr nc,tp_bad
.lead   and b
        ld (ix+T_P1),a
        ld (ix+T_P2),0
        ld (ix+T_ESC),d
        ret
.cpc    and #1F
        jr tp_asc
tp_bad: ld a,'?'
tp_asc: or (ix+T_ATTR)
        ld d,0
        jp tp_put

; tp_utfc - A = T_ESC, E = the next byte of a sequence
tp_utfc:
        ld d,a
        ld a,e
        and #C0
        cp #80
        jr z,.cont
        ld (ix+T_ESC),0                 ; broken off: '?', then the byte for itself
        push de
        call tp_bad
        pop de
        ld a,e
        jp tputc
.cont   ld l,(ix+T_P1)
        ld h,(ix+T_P2)
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,hl
        ld a,e
        and #3F
        or l
        ld (ix+T_P1),a
        ld (ix+T_P2),h
        dec d
        ld (ix+T_ESC),d
        ld a,d
        and #0F
        ret nz
        ld (ix+T_ESC),a
        bit 4,d
        jr nz,tp_bad
        ld e,(ix+T_P1)
        ld d,(ix+T_P2)                  ; DE = the code point
        ld a,(lg_bank)
        or a
        jr z,tp_bad
        ld a,LM_FIND
        call lg_call
        jr c,tp_bad
        push hl
        ld a,LM_FETCH
        call lg_call
        pop hl
        ld a,l
        add hl,hl                       ; H = glyph >> 7
        and #7F
        or (ix+T_ATTR)
        inc h
        ld d,h
        jp tp_put

;-----------------------------------------------------------------------------
; the keyboard: lg_input instead of term_input for a character from 32 up
;-----------------------------------------------------------------------------
lg_input:
        ld a,(lg_bank)
        or a
        ld a,c
        jp z,term_input
        ld a,LM_KEY
        call lg_call
        ld hl,lg_keys
        ld b,(hl)
        inc b
        dec b
        ret z
.loop   inc hl
        push hl
        push bc
        ld a,(hl)
        call term_input
        pop bc
        pop hl
        djnz .loop
        ret

; lg_next - CTRL+SPACE: the next layout of the languages on (English after the last)
lg_next:
        ld a,(lg_bank)
        or a
        ret z
        ld a,LM_NEXT
        jp lg_call

;-----------------------------------------------------------------------------
; sys_lang - system call 60, root only. A = operation:
;   0  B pages for the module (the old one goes): HL = their address in the window
;   1  BC bytes (at most 128) from user HL to offset DE of those pages
;   2  on: the module's init (the terminals get second bytes), then it is used;
;      ENOEXEC: it was built for another kernel (km_check, k2/disp.asm)
;   3  off: the module goes (the terminals keep their second bytes)
;-----------------------------------------------------------------------------
sys_lang:
        push af
        ld a,(ix+P_EUID)
        or (ix+P_EUID+1)
        jr z,.root
        pop af
        ld a,EPERM
        scf
        ret
.root   pop af
        dec a
        jr z,.put
        jp p,.onoff
        push bc                         ; 0: the pages
        call lg_off
        pop bc
        push bc
        call pg_alloc_run
        pop bc
        ld a,ENOMEM
        ret c
        ld (lg_page),hl
        ld a,b
        ld (lg_npg),a
        ld a,l
        add a,WIN_BASE >> 8
        ld h,a
        ld l,0
        ld (lg_base),hl
        xor a
        ret
.put    push de
        ld de,kbuf
        push bc
        call ufrom
        pop bc
        pop de
        ld hl,(lg_page)
        ld a,l
        add a,d
        ld l,a
        ld a,e
        ld de,kbuf
        call far_wr
        xor a
        ret
.onoff  dec a
        jr nz,lg_off
        ld hl,(lg_page)                 ; built for this LOW? (else it would jump
        ld a,15                         ; into the wrong code; k2/disp.asm)
        FARCALL km_check
        jr nc,.ours
        push af
        call lg_off
        pop af
        ret
.ours   ld a,(lg_page+1)                ; on: the bank of the pages
        ld e,a
        ld d,0
        ld hl,bank_tab
        add hl,de
        ld a,(hl)
        ld (lg_bank),a
        ld a,LM_INIT
        call lg_call
        ret nc
        call lg_off                     ; no memory for the terminals
        ld a,ENOMEM
        scf
        ret
lg_off: xor a
        ld (lg_bank),a
        ld hl,"  "
        ld (lg_tag),hl
        ld hl,(lg_page)
        ld a,(lg_npg)
        or a
        jr z,.none
        ld b,a
.free   call pg_free
        inc l
        djnz .free
        xor a
        ld (lg_npg),a
.none   xor a
        ret

