;=============================================================================
; chess.asm - what the chess player does at every position (chess.h; plan item 206)
;
; The C++ of chess.h (the PC runs it, and tests/chess.py compares the two) looked at 36
; positions a second on the CPC. This has the inner loops: the moves of a side, a move done and
; undone, whether a square is attacked, and the search through the captures. ch_search and all about
; it stay C++.
;
; The code has to begin at a whole page: first the board, a page of 256 bytes where
; every byte that is no square is 255 (a step over the edge finds one), then the worth of
; the places, + 64, two pages: table k (0 pawn to 5 king, 6 the king in the endgame) begins at
; 256 * (k >> 2) + 128 * (k >> 1 & 1) + 8 * (k & 1), its square s (0x88) at + s.
;
; A move is four bytes: from, to, kind, score. H is the board's page wherever L is a square.
;=============================================================================
PAWN    equ 1
KNIGHT  equ 2
BISHOP  equ 3
ROOK    equ 4
QUEEN   equ 5
KING    equ 6
NOSQ    equ #80
M_DOUBLE equ 1
M_EP    equ 2
M_CASTLE equ 3
M_PROMO equ 4                           ; to 7: knight, bishop, rook, queen
ENDGAME equ 2600
        org BLORG
board:
        repeat 8
        ds 8,0
        ds 8,255
        rend
        ds 128,255
place:                                  ; (chess.h's ch_place)
        db 64,64,64,64,64,64,64,64,14,30,36,38,38,36,30,14
        db 69,72,70,50,50,74,74,69,28,46,64,68,68,64,46,28
        db 68,64,60,68,68,54,60,68,36,68,76,78,78,76,68,36
        db 64,64,70,86,86,66,64,64,38,64,78,84,84,78,64,38
        db 69,69,74,90,90,74,69,69,38,68,80,86,86,80,68,38
        db 76,76,86,96,96,86,76,76,36,66,78,82,82,78,66,36
        db 114,114,114,114,114,114,114,114,26,46,64,66,66,64,46,26
        db 64,64,64,64,64,64,64,64,14,26,36,36,36,36,26,14
        db 46,54,52,54,54,52,54,46,62,64,68,74,74,70,64,62
        db 56,72,66,66,66,66,72,56,58,64,64,66,66,64,64,58
        db 56,72,74,72,72,74,72,56,58,64,64,64,64,64,64,58
        db 56,66,76,76,76,76,66,56,58,64,64,64,64,64,64,58
        db 56,70,70,76,76,70,70,56,58,64,64,64,64,64,64,58
        db 56,66,70,74,74,70,66,56,60,64,64,64,64,64,64,60
        db 54,64,64,64,64,64,64,54,72,78,78,78,78,78,78,72
        db 46,54,54,54,54,54,54,46,66,68,68,70,70,68,68,66
        db 46,54,56,64,60,56,54,46,82,92,76,58,64,70,98,84
        db 54,64,68,66,66,64,64,54,78,76,58,48,48,56,78,80
        db 54,68,68,68,68,68,64,54,52,44,40,34,34,40,44,52
        db 62,64,68,70,70,68,64,60,40,32,30,20,20,30,32,40
        db 60,64,68,70,70,68,64,60,30,22,20,10,10,20,22,30
        db 56,64,70,70,70,70,64,56,30,20,18,8,8,18,20,30
        db 56,64,66,66,66,66,64,56,28,18,16,6,6,16,18,28
        db 48,56,56,60,60,56,56,48,26,16,14,4,4,14,16,26
        db 14,30,38,42,42,38,30,14,0,0,0,0,0,0,0,0
        db 34,48,60,64,64,60,48,34,0,0,0,0,0,0,0,0
        db 42,60,80,88,88,80,60,42,0,0,0,0,0,0,0,0
        db 44,62,88,98,98,88,62,44,0,0,0,0,0,0,0,0
        db 44,64,90,100,100,90,64,44,0,0,0,0,0,0,0,0
        db 46,70,86,92,92,86,70,46,0,0,0,0,0,0,0,0
        db 38,58,68,72,72,68,58,38,0,0,0,0,0,0,0,0
        db 16,32,42,46,46,42,32,16,0,0,0,0,0,0,0,0
; +768: the entries (chess.h's CA_ constants)
        jp e_hit                        ; hit(sq, by): 1: the side `by` attacks the square
        jp e_gen                        ; gen(caps): the moves, from v_mp on
        jp e_make                       ; make(move): 1 done, 0 not legal
        jp e_back                       ; back(move)
        jp e_pick                       ; pick(move): the best from here to v_mp comes here
        jp e_quiet                      ; quiet(alpha, beta)
v_side: db 0                            ; +18 to move: 0, 8
v_cr:   db 0                            ; +19
v_ep:   db NOSQ                         ; +20
v_fif:  db 0                            ; +21
v_ply:  db 0                            ; +22
v_end:  db 0                            ; +23 1: the endgame's table for the kings
v_kw:   db 0                            ; +24 the kings' squares, white's
        ds 7
v_kb:   db 0                            ; +32 black's
        db 0
v_score: dw 0                           ; +34
v_men:  dw 0                            ; +36
v_mp:   dw 0                            ; +38 where the next move goes
v_lim:  dw 0                            ; +40 no moves are written from here on
v_up:   dw 0                            ; +42 where the next move's undoing goes (8 bytes)
v_nodes: dw 0,0                         ; +44
v_most: db 22                           ; +48 the ply at which quiet stops

t_worth: dw -64,100-64,320-64,330-64,500-64,900-64,-64,-64      ; (less the 64 of the places)
t_place: db 0,0, 0,1, 8,1, 128,1, 136,1, 0,2, 8,2, 128,2        ; by the piece, 7 the king in the endgame
t_line: db 1,-1,16,-16,15,17,-15,-17
t_knight: db 14,18,31,33,-14,-18,-31,-33

; ---- hit: is square L attacked by the side C (0, 8)? CF: yes. H stays, the rest does not ----
hit:    ld a,l
        ld (h_sq+1),a
        ld b,a
        ld a,c                          ; its pawns
        or PAWN
        ld d,a
        ld a,c
        or a
        ld a,b
        jr z,.white
        add a,15
        jr .pawns
.white  sub 17
.pawns  ld l,a
        ld a,(hl)
        cp d
        jr z,.yes
        inc l
        inc l
        ld a,(hl)
        cp d
        jr z,.yes
        inc d                           ; its knights
        ld a,b
        add a,14
        ld l,a
        ld a,(hl)
        cp d
        jr z,.yes
        ld a,b
        add a,18
        ld l,a
        ld a,(hl)
        cp d
        jr z,.yes
        ld a,b
        add a,31
        ld l,a
        ld a,(hl)
        cp d
        jr z,.yes
        inc l
        inc l
        ld a,(hl)
        cp d
        jr z,.yes
        ld a,b
        sub 14
        ld l,a
        ld a,(hl)
        cp d
        jr z,.yes
        ld a,b
        sub 18
        ld l,a
        ld a,(hl)
        cp d
        jr z,.yes
        ld a,b
        sub 31
        ld l,a
        ld a,(hl)
        cp d
        jr z,.yes
        dec l
        dec l
        ld a,(hl)
        cp d
        jr z,.yes
        ld de,t_line                    ; the eight lines: four straight ones, four slanting
        ld a,ROOK
        call h_four
        ret c
        ld a,BISHOP
        jr h_four
.yes    scf
        ret
h_four: ld (h_kind+1),a
        ld a,4
h_ray:  ld (h_n+1),a
        ld a,(de)
        ld b,a
h_sq:   add a,0
        ld l,a
        ld a,(hl)
        or a
        jr z,h_far
        xor c                           ; (the edge, or one of the other side: 8 or more)
        cp KING
        jr z,h_yes
        jr h_look
h_far:  ld a,l
        add a,b
        ld l,a
        ld a,(hl)
        or a
        jr z,h_far
        xor c
h_look: cp QUEEN
        jr z,h_yes
h_kind: cp 0
        jr z,h_yes
        inc de
h_n:    ld a,0
        dec a
        jr nz,h_ray
        or a
        ret
h_yes:  scf
        ret

e_hit:  ld hl,4
        add hl,sp
        ld a,(hl)
        inc hl
        inc hl
        ld c,(hl)
        ld l,a
        ld h,board/256
        call hit
        ld hl,0
        ret nc
        inc l
        ret

; ---- gen --------------------------------------------------------------------
e_gen:  ld hl,4
        add hl,sp
        ld a,(hl)
; gen - A: captures and queens only. DE goes over the moves, C is the square of the piece, HL' its
; steps, B' and C' the page and the low byte of its places' worth. Keeps IX, IY
gen:    ld (g_caps+1),a
        ld (p_caps+1),a
        ld (p_caps2+1),a
        ld a,(v_side)
        ld (g_s1+1),a
        ld (g_s2+1),a
        or a
        ld bc,#1010                     ; (a pawn's step, the rank it starts from)
        ld a,0
        jr z,.wh
        ld bc,#F060
        ld a,#70
.wh     ld (g_f1+1),a
        ld (g_f2+1),a
        ld a,b
        ld (p_dir+1),a
        ld (p_dir2+1),a
        ld a,c
        ld (p_home+1),a
        ld de,(v_mp)
        ld hl,(v_lim)
        or a
        sbc hl,de
        ret c                           ; (no room: 60 moves need not fit any more)
        ld hl,board
g_sq:   ld a,(hl)
        or a
        jp z,g_next
g_s1:   xor 0
        cp 8
        jp nc,g_next                    ; (the other side's)
        ld c,l
        ld (g_att+1),a                  ; what it is
        ld b,a
        exx
        cp KING                         ; (the king has another table in the endgame)
        jr nz,.no
        ld hl,v_end
        add a,(hl)
.no     add a,a
        ld l,a
        ld h,0
        ld de,t_place
        add hl,de
        ld c,(hl)
        inc hl
        ld a,(hl)
        add a,board/256
        ld b,a
        exx
        ld a,c                          ; what its place is worth now
g_f1:   xor 0
        exx
        add a,c
        ld e,a
        ld d,b
        ld a,(de)
        exx
        ld (g_now+1),a
        ld a,b
        cp PAWN
        jp z,g_pawn
        ld b,8                          ; so many steps, HL: the first, A: 1 on and on, 0 once
        cp KNIGHT
        jr z,.kn
        ld hl,t_line
        cp KING
        ld a,0
        jr z,.go
        ld a,(g_att+1)
        cp QUEEN
        ld a,1
        jr z,.go
        ld b,4
        ld a,(g_att+1)
        cp ROOK
        ld a,1
        jr z,.go
        ld hl,t_line+4
        jr .go
.kn     ld hl,t_knight
        xor a
.go     ld (g_more+1),a
        push hl
        exx
        pop hl
        exx
        ld h,board/256
g_ray:  exx
        ld a,(hl)
        inc hl
        exx
        ld (g_step+1),a
        ld l,c
g_on:   ld a,l
g_step: add a,0
        ld l,a
        ld a,(hl)
        or a
        jr nz,g_hit
g_caps: ld a,0
        or a
        jr nz,g_more
        call g_quiet
g_more: ld a,0
        or a
        jr nz,g_on
        djnz g_ray
        jr g_done
g_hit:  call g_take
        djnz g_ray
g_done: ld a,(g_att+1)
        cp KING
        call z,g_castle
g_back: ld l,c
g_next: inc l
        bit 3,l
        jp z,g_sq
        ld a,l
        add a,8
        ld l,a
        jp p,g_sq
        ld (v_mp),de
        ret

; g_quiet - the move from C to L, kind 0 (g_kind: kind A): what its place gains is its score
g_quiet: xor a
g_kind: ld (g_k+1),a
        ld a,c
        ld (de),a
        inc de
        ld a,l
        ld (de),a
        inc de
g_k:    ld a,0
        ld (de),a
        inc de
        ld a,l
g_f2:   xor 0
        exx
        add a,c
        ld e,a
        ld d,b
        ld a,(de)
        exx
g_now:  sub 0
        sra a
        add a,56
        ld (de),a
        inc de
        ret

; g_take - what is on L, not an empty square: A. One of the other side: it is taken
g_take: inc a
        ret z                           ; (the edge)
        dec a
g_s2:   xor 0
        sub 8
        ret c                           ; (its own)
        add a,a                         ; 128 + 8 * what is taken - what takes it
        add a,a
        add a,a
        add a,128
g_att:  sub 0
        ld (g_sc+1),a
        xor a
g_put:  ld (g_k2+1),a                   ; (kind A, the score in g_sc)
        ld a,c
        ld (de),a
        inc de
        ld a,l
        ld (de),a
        inc de
g_k2:   ld a,0
        ld (de),a
        inc de
g_sc:   ld a,0
        ld (de),a
        inc de
        ret

g_pawn: ld h,board/256
        ld a,c
p_dir:  add a,0
        ld l,a
        ld b,a                          ; B = the square before it
        ld a,(hl)
        or a
        jr nz,p_take
        ld a,l
        and #70
        jr z,p_queen
        cp #70
        jr z,p_queen
p_caps: ld a,0
        or a
        jr nz,p_take
        call g_quiet
        ld a,c                          ; two squares, from where it began
        and #70
p_home: cp 0
        jr nz,p_take
        ld a,l
p_dir2: add a,0
        ld l,a
        ld a,(hl)
        or a
        jr nz,p_take
        ld a,M_DOUBLE
        call g_kind
        jr p_take
p_queen: ld a,170
        ld (g_sc+1),a
        ld a,M_PROMO+3
        call g_put
p_caps2: ld a,0
        or a
        jr nz,p_take
        ld a,M_PROMO+2
        call g_kind
        ld a,M_PROMO+1
        call g_kind
        ld a,M_PROMO
        call g_kind
        jr p_take
p_take: ld l,b
        dec l
        call .side
        ld l,b
        inc l
        call .side
        jp g_back
.side   ld a,(hl)
        or a
        jr z,.empty
        call g_take
        ld a,l                          ; did it come to the last rank? (and was something taken)
        and #70
        jr z,.last
        cp #70
        ret nz
.last   ld a,(hl)
        inc a
        ret z
        dec a
        ld hl,v_side
        xor (hl)
        and 8
        ld h,board/256                  ; (L is lost: the square is in the move)
        ret z
        dec de                          ; four moves of the one that was written: to a queen first
        dec de
        ld a,M_PROMO+3
        ld (de),a
        dec de
        ld a,(de)
        ld l,a
        inc de
        inc de
        inc de
        ld a,M_PROMO+2
        call g_put
        ld a,M_PROMO+1
        call g_put
        ld a,M_PROMO
        jp g_put
.empty  ld a,(v_ep)
        cp l
        ret nz
        ld a,135
        ld (g_sc+1),a
        ld a,M_EP
        jp g_put

g_castle:
        ld a,(g_caps+1)
        or a
        ret nz
        ld a,(v_side)
        or a
        ld a,(v_cr)
        jr z,.w
        rrca
        rrca
.w      and 3
        ret z
        ld b,a                          ; B: 1 to the king's side, 2 to the queen's
        bit 0,b
        jr z,.long
        ld l,c
        inc l
        ld a,(hl)
        inc l
        or (hl)
        jr nz,.long
        ld l,c
        call .safe
        jr c,.none                      ; (in check: neither)
        ld l,c
        inc l
        call .safe
        jr c,.long
        ld l,c
        inc l
        inc l
        ld a,M_CASTLE
        push bc
        call g_kind
        pop bc
.long   bit 1,b
        ret z
        ld l,c
        dec l
        ld a,(hl)
        dec l
        or (hl)
        dec l
        or (hl)
        ret nz
        ld l,c
        call .safe
        ret c
        ld l,c
        dec l
        call .safe
        ret c
        ld l,c
        dec l
        dec l
        ld a,M_CASTLE
        jp g_kind
.none   ret
.safe   push bc
        push de
        ld a,(v_side)
        xor 8
        ld c,a
        call hit
        pop de
        pop bc
        ret

; ---- a move done and undone ---------------------------------------------------
; value - what piece A is worth on square E: HL. Keeps BC
value:  ld d,a
        and 7
        cp KING
        jr nz,.no
        ld hl,v_end
        add a,(hl)
.no     bit 3,d
        ld d,a
        jr z,.w
        ld a,e
        xor #70
        ld e,a
.w      push bc
        ld a,d
        add a,a
        ld c,a
        ld b,0
        ld hl,t_place
        add hl,bc
        ld a,(hl)
        add a,e
        ld e,a
        inc hl
        ld a,(hl)
        add a,board/256
        ld d,a
        ld hl,t_worth
        add hl,bc
        ld c,(hl)
        inc hl
        ld b,(hl)
        ld a,(de)
        ld l,a
        ld h,0
        add hl,bc
        pop bc
        ret

; plus, minus - piece A comes to square E, leaves it: v_score. Keep BC
plus:   push af
        call value
        pop af
        and 8
        jr z,s_add
s_sub:  ex de,hl
        ld hl,(v_score)
        or a
        sbc hl,de
        ld (v_score),hl
        ret
minus:  push af
        call value
        pop af
        and 8
        jr z,s_sub
s_add:  ld de,(v_score)
        add hl,de
        ld (v_score),hl
        ret

; worth - the worth of a piece of kind A alone: DE
worth:  add a,a
        ld e,a
        ld d,0
        ld hl,t_worth
        add hl,de
        ld e,(hl)
        inc hl
        ld d,(hl)
        ld hl,64
        add hl,de
        ex de,hl
        ret

setmen: ld (v_men),hl                   ; HL: the men there are now
        ld de,ENDGAME
        or a
        sbc hl,de
        ld a,0
        adc a,a
        ld (v_end),a
        ret

e_make: ld hl,4
        add hl,sp
        ld e,(hl)
        inc hl
        ld d,(hl)
        push ix
        push iy
        push de
        pop ix
        call make
        pop iy
        pop ix
        ld hl,0
        ret c
        inc l
        ret

; make - the move at IX. CF: it is not legal, and undone
make:   ld iy,(v_up)
        ld a,(v_cr)
        ld (iy+1),a
        ld a,(v_ep)
        ld (iy+2),a
        ld a,(v_fif)
        ld (iy+3),a
        inc a
        ld (v_fif),a
        ld hl,(v_score)
        ld (iy+4),l
        ld (iy+5),h
        ld hl,(v_men)
        ld (iy+6),l
        ld (iy+7),h
        ld a,NOSQ
        ld (v_ep),a
        ld c,(ix+0)
        ld b,(ix+1)
        ld h,board/256
        ld l,b
        ld a,(hl)
        ld (iy+0),a                     ; what is taken
        ld l,c
        ld a,(hl)
        ld (hl),0
        ld (m_p+1),a
        ld e,c
        call minus
        ld a,(iy+0)
        or a
        jr z,.empty
        ld e,b
        call minus
        xor a
        ld (v_fif),a
        ld a,(iy+0)
        and 7
        cp KNIGHT
        jr c,.empty
        call worth
        ld hl,(v_men)
        or a
        sbc hl,de
        call setmen
.empty  ld a,(m_p+1)
        and 7
        cp PAWN
        jr z,k_pawn
        cp KING
        jp z,k_king
k_on:   ld h,board/256
        ld l,b
m_p:    ld a,0
        ld (hl),a
        ld e,b
        call plus
        ld a,(v_cr)
        or a
        jr z,.nocr
        ld a,c
        call gone
        ld a,b
        call gone
.nocr   ld hl,v_ply
        inc (hl)
        ld hl,(v_up)
        ld de,8
        add hl,de
        ld (v_up),hl
        ld hl,v_side
        ld a,(hl)
        ld e,a
        xor 8
        ld (hl),a
        ld c,a
        ld hl,v_kw
        ld d,0
        add hl,de
        ld l,(hl)
        ld h,board/256
        call hit
        ret nc
        call back
        scf
        ret
k_pawn: xor a
        ld (v_fif),a
        ld a,(ix+2)
        or a
        jr z,k_on
        cp M_EP
        jr c,.two
        jr z,.ep
        sub 2                           ; another piece: M_PROMO is KNIGHT + 2
        ld hl,v_side
        or (hl)
        ld (m_p+1),a
        and 7
        call worth
        ld hl,(v_men)
        add hl,de
        call setmen
        jp k_on
.two    ld a,b
        add a,c
        srl a
        ld (v_ep),a
        jp k_on
.ep     call behind
        ld a,(hl)
        ld (iy+0),a
        ld (hl),0
        ld e,l
        call minus
        jp k_on
k_king: ld a,(v_side)
        ld e,a
        ld d,0
        ld hl,v_kw
        add hl,de
        ld (hl),b
        ld a,(ix+2)
        cp M_CASTLE
        jp nz,k_on
        call corner                     ; the rook's square in L, where it goes in E
        ld a,(hl)
        ld (hl),0
        ld d,l
        ld l,e
        ld (hl),a
        push af
        push de
        ld e,d
        call minus
        pop de
        pop af
        call plus
        jp k_on

behind: ld a,(v_side)                   ; HL: the square behind B, as the side to move goes
        or a
        ld a,b
        jr z,.w
        add a,32
.w      sub 16
        ld l,a
        ld h,board/256
        ret

corner: ld h,board/256                  ; castling from C to B: L the rook's square, E where it goes
        ld a,b
        cp c
        jr c,.long
        ld l,b
        inc l
        ld e,b
        dec e
        ret
.long   ld l,b
        dec l
        dec l
        ld e,b
        inc e
        ret

gone:   ld e,#FC                        ; A: a square that something left or came to: castling that is over
        cp #04
        jr z,.is
        ld e,#FD
        or a
        jr z,.is
        ld e,#FE
        cp #07
        jr z,.is
        ld e,#F3
        cp #74
        jr z,.is
        ld e,#F7
        cp #70
        jr z,.is
        ld e,#FB
        cp #77
        ret nz
.is     ld hl,v_cr
        ld a,(hl)
        and e
        ld (hl),a
        ret

e_back: ld hl,4
        add hl,sp
        ld e,(hl)
        inc hl
        ld d,(hl)
        push ix
        push iy
        push de
        pop ix
        call back
        pop iy
        pop ix
        ret

; back - the move at IX, the last one made, undone
back:   ld hl,v_ply
        dec (hl)
        ld hl,(v_up)
        ld de,-8
        add hl,de
        ld (v_up),hl
        push hl
        pop iy
        ld hl,v_side
        ld a,(hl)
        xor 8
        ld (hl),a
        ld a,(iy+1)
        ld (v_cr),a
        ld a,(iy+2)
        ld (v_ep),a
        ld a,(iy+3)
        ld (v_fif),a
        ld l,(iy+4)
        ld h,(iy+5)
        ld (v_score),hl
        ld l,(iy+6)
        ld h,(iy+7)
        call setmen
        ld c,(ix+0)
        ld b,(ix+1)
        ld h,board/256
        ld l,b
        ld a,(ix+2)
        cp M_PROMO
        jr c,.same
        ld a,(v_side)
        or PAWN
        jr .p
.same   ld a,(hl)
.p      ld l,c
        ld (hl),a
        ld e,a
        ld l,b
        ld a,(iy+0)
        ld (hl),a
        ld a,(ix+2)
        cp M_EP
        jr nz,.noep
        ld (hl),0
        call behind
        ld a,(iy+0)
        ld (hl),a
        ret
.noep   ld a,e
        and 7
        cp KING
        ret nz
        ld a,(v_side)
        ld e,a
        ld d,0
        ld hl,v_kw
        add hl,de
        ld (hl),c
        ld a,(ix+2)
        cp M_CASTLE
        ret nz
        call corner
        ld d,l
        ld l,e
        ld a,(hl)
        ld (hl),0
        ld l,d
        ld (hl),a
        ret

; ---- pick ---------------------------------------------------------------------
e_pick: ld hl,4
        add hl,sp
        ld e,(hl)
        inc hl
        ld d,(hl)
        ex de,hl
; pick - the move with the highest score from HL to v_mp changes places with the one at HL. Keeps IX, IY
pick:   push hl
        ld de,(v_mp)                    ; so many: (v_mp - HL) / 4 - 1
        ex de,hl
        or a
        sbc hl,de
        srl h
        rr l
        srl h
        rr l
        ex de,hl                        ; HL = the first, E (and D) how many
        ld a,e
        dec a
        jr z,.none
        ld b,a
        inc hl
        inc hl
        inc hl
        ld a,(hl)
        ld (.at+1),hl
        ld de,4
.next   add hl,de
        cp (hl)
        jr nc,.less
        ld a,(hl)
        ld (.at+1),hl
.less   djnz .next
.at     ld hl,0                         ; the score of the best one
        dec hl
        dec hl
        dec hl
        pop de
        push de
        or a
        sbc hl,de
        add hl,de
        jr z,.none
        ld b,4
.swap   ld a,(de)
        ld c,(hl)
        ld (hl),a
        ld a,c
        ld (de),a
        inc hl
        inc de
        djnz .swap
.none   pop hl
        ret

; ---- quiet: the captures to their end -------------------------------------------
e_quiet:
        ld hl,4
        add hl,sp
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld c,(hl)
        inc hl
        ld b,(hl)
        push ix
        push iy
        call quiet
        pop iy
        pop ix
        ret

; quiet - DE = alpha, BC = beta: HL = the worth of the position for the side to move. On the stack,
; at IX: +0 alpha, +2 beta, +4 the worth as it stands, +6 the move that is looked at, +8 the first one
quiet:  push ix
        ld hl,(v_mp)
        push hl
        push hl
        ld hl,(v_score)
        ld a,(v_side)
        or a
        jr z,.w
        ex de,hl                        ; (black's: the other way round)
        push hl
        ld hl,0
        or a
        sbc hl,de
        pop de
.w      push hl
        push bc
        push de
        ld ix,0
        add ix,sp
        ld hl,(v_nodes)
        inc hl
        ld (v_nodes),hl
        ld a,h
        or l
        jr nz,.cnt
        ld hl,(v_nodes+2)
        inc hl
        ld (v_nodes+2),hl
.cnt    ld l,(ix+4)
        ld h,(ix+5)
        push hl
        or a                            ; it is beta or more as it stands
        sbc hl,bc
        pop hl
        jp p,.out
        ld a,(v_most)
        ld b,a
        ld a,(v_ply)
        cp b
        jp nc,.out
        push hl
        or a
        sbc hl,de
        pop hl
        jr z,.gen
        jp m,.gen
        ld (ix+0),l
        ld (ix+1),h
.gen    ld a,1
        call gen
.loop   ld l,(ix+6)
        ld h,(ix+7)
        ld de,(v_mp)
        or a
        sbc hl,de
        jp nc,.alpha
        add hl,de
        call pick
        push hl                         ; would what it takes reach alpha? + 200, for a pawn that becomes a
        pop iy                          ; queen, or takes in passing, + 900
        ld l,(iy+1)
        ld h,board/256
        ld a,(hl)
        and 7
        call worth
        ld l,(ix+4)
        ld h,(ix+5)
        add hl,de
        ld de,200
        ld a,(iy+2)
        or a
        jr z,.plain
        ld de,900
.plain  add hl,de
        ld e,(ix+0)
        ld d,(ix+1)
        ex de,hl
        or a
        sbc hl,de
        jp p,.alpha                     ; (alpha is as much or more: nor would those after it)
        push ix
        push iy
        pop ix
        call make
        pop ix
        jr c,.no
        ld e,(ix+0)                     ; -quiet(-beta, -alpha)
        ld d,(ix+1)
        ld hl,0
        or a
        sbc hl,de
        ld b,h
        ld c,l
        ld e,(ix+2)
        ld d,(ix+3)
        ld hl,0
        or a
        sbc hl,de
        ex de,hl
        call quiet
        ex de,hl
        ld hl,0
        or a
        sbc hl,de
        push hl
        push ix
        ld l,(ix+6)
        ld h,(ix+7)
        push hl
        pop ix
        call back
        pop ix
        pop hl
        ld e,(ix+0)
        ld d,(ix+1)
        push hl
        or a
        sbc hl,de
        pop hl
        jr z,.no
        jp m,.no
        ld (ix+0),l
        ld (ix+1),h
        ld e,(ix+2)
        ld d,(ix+3)
        or a
        sbc hl,de
        jp p,.alpha
.no     ld l,(ix+6)
        ld h,(ix+7)
        ld de,4
        add hl,de
        ld (ix+6),l
        ld (ix+7),h
        jp .loop
.alpha  ld l,(ix+0)
        ld h,(ix+1)
.out    pop de
        pop de
        pop de
        pop de
        pop de                          ; (the first move: v_mp as it was)
        ld (v_mp),de
        pop ix
        ret
