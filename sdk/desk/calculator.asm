;=============================================================================
; calculator - a calculator for the desktop, in assembler (plan item 164)
;
;       calculator              its window on the desktop (startx)
;       calculator -e KEYS      on the console: the keys as if typed, then what the display shows
;
;       tools/mklx.py sdk/desk/calculator.asm -o CALCULAT
;
; Three calculators in one window, as the one of Windows has them:
;   Standard    + - x / = % 1/x x^2 sqrt +/-, CE C and backspace, a memory (MC MR M+ M- MS);
;               each operation is done as it is keyed (2 + 3 x 4 = 20)
;   Scientific  the same with precedence and parentheses, x^y, mod, n!, pi, e, EE; sin cos tan,
;               ln, log, with inv their inverses (and x^3, cube root, y-th root, e^x, 10^x), with
;               hyp the hyperbolic ones; degrees, radians or grads; int, frac, abs
;   Programmer  whole numbers of 32 bits in HEX, DEC, OCT or BIN: + - x / mod, AND OR XOR NOT,
;               Lsh Rsh, parentheses
; and the last six calculations (History).
;
; The numbers of the first two are decimal, as a pocket calculator's: a sign, an exponent of ten
; and 14 digits, a byte each (d0.d1d2...d13 x 10^exp); 12 are shown, rounded. Sums, products and
; quotients are done digit by digit, the functions with series on them. Nothing of the C
; library's float (binary, 7 digits) is used: 0.1 + 0.2 is 0.3 here.
;
; The window is one grid of 36 x 19 cells: the calculation, the display and the state on its
; first three rows, the keys below, a row of text and a row of space each. A click on a key
; gives the grid's row and column; a key has the code of a key of the keyboard (the table at
; dtab), so the two are one path.
;=============================================================================
        include "crt0.asm"

DIG     equ 14                          ; digits of a number
NUM     equ 16                          ; its bytes: sign, exponent, the digits
MAXSTK    equ 12                          ; pending operations and parentheses
SENT    equ 18                          ; one of them: operation (0: a parenthesis), precedence, the number
HLEN    equ 37                          ; a line of the history
HENT    equ 2*HLEN
NHIST   equ 6

macro FMOV dst,src
        ld hl,{src}
        ld de,{dst}
        call nmov
mend
macro FLD src                           ; fx = src
        ld hl,{src}
        call ldx
mend
macro FLDY src                          ; fy = src
        ld hl,{src}
        call ldy
mend
macro FST dst                           ; dst = fx
        ld de,{dst}
        call stx
mend

;---- main ---------------------------------------------------------------------
; int main(int argc, char **argv)
_main:  ld hl,2
        add hl,sp
        ld e,(hl)
        inc hl
        inc hl
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a                          ; argv
        ld a,e
        cp 3
        jp c,gui
        inc hl
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)                       ; argv[1]
        inc hl
        ld a,(de)
        cp '-'
        jp nz,gui
        inc de
        ld a,(de)
        cp 'e'
        jp nz,gui
        ld e,(hl)
        inc hl
        ld d,(hl)                       ; argv[2]: the keys
        push de
        ld a,1                          ; (the scientific one)
        ld (mode),a
        call reset
        pop hl
.key    ld a,(hl)
        or a
        jr z,.end
        push hl
        call dokey
        pop hl
        inc hl
        jr .key
.end    call mkdisp
        ld hl,disptxt
        push hl
        call _puts
        pop bc
        ld hl,0
        ret

;---- the window ---------------------------------------------------------------
gui:    ld a,4                          ; join the desktop, with a mailbox of a page
        ld hl,0
        ld de,0
        ld bc,#0100
        SYS NR_DESK
        jp c,.none
        ld a,8
        ld hl,0
        ld de,0
        ld bc,0
        SYS NR_DESK
        jp c,.none
        ld a,h
        or l
        jp z,.none
        ld a,1
        ld (guion),a
        ld hl,m_win
        ld de,msg
        ld bc,m_wine-m_win
        ldir
        ld b,m_wine-m_win
        call dsend
        ld b,100                        ; its number comes back
.wait   push bc
        ld de,50
        call recv
        pop bc
        jp c,.bye
        ld a,l
        cp 3
        jr c,.wn
        ld a,(evb+1)
        cp 'w'
        jr z,.got
.wn     djnz .wait
        jp .bye
.got    ld a,(evb+2)
        or a
        jp z,.bye
        ld (win),a
        ld hl,msg                       ; a grid with styles: G win 1 x y cols rows 1
        ld (hl),'G'
        inc hl
        ld (hl),a
        inc hl
        ld (hl),1
        inc hl
        ld (hl),1
        inc hl
        ld (hl),2
        inc hl
        ld (hl),36
        inc hl
        ld (hl),19
        inc hl
        ld (hl),1
        ld b,8
        call dsend
        ld hl,m_menu
        ld de,msg+2
        ld bc,m_menue-m_menu
        ldir
        ld a,'M'
        ld (msg),a
        ld a,(win)
        ld (msg+1),a
        ld b,m_menue-m_menu+2
        call dsend
        call reset
        call drawkeys
        call redisp
        ld a,'S'
        ld (msg),a
        ld a,(win)
        ld (msg+1),a
        ld b,2
        call dsend
.loop   xor a
        ld (evb+5),a
        ld de,-1
        call recv
        jp c,.bye
        ld a,h
        or a
        jr nz,.ev
        ld a,l
        cp 2
        jr c,.loop
.ev     ld a,(evb+1)
        cp 'Q'
        jp z,.bye
        cp 'q'
        jp z,.close
        cp 'k'
        jr z,.keys
        cp 'g'
        jr z,.grid
        cp 'm'
        jp z,.menu
        jr .loop
.keys   ld hl,evb+5                     ; the keys of this turn; a cursor key is ESC [ letter
        ld a,(hl)
        or a
        jr nz,.kl
        ld a,(evb+4)
        call dokey
        jr .upd
.kl     ld a,(hl)
        or a
        jr z,.upd
        inc hl
        cp 27
        jr nz,.kk
        ld a,(hl)
        cp '['
        jr nz,.esc
        inc hl
        ld a,(hl)
        or a
        jr z,.upd
        inc hl
        jr .kl
.esc    ld a,27
.kk     push hl
        call dokey
        pop hl
        jr .kl
.upd    call redisp
        jp .loop
.grid   ld a,(hview)                    ; a click: on the history, back to the keys
        or a
        jr z,.g1
        xor a
        call dokey
        jr .upd
.g1     ld a,(evb+4)
        sub 4
        jp c,.loop
        rra
        jp c,.loop                      ; (the row between two rows of keys)
        cp 8
        jp nc,.loop
        ld b,a
        ld a,(evb+5)
        dec a
        cp 36
        jp nc,.loop
        ld c,0
.d6     cp 6
        jr c,.d6e
        sub 6
        inc c
        jr .d6
.d6e    cp 5
        jp nc,.loop                     ; (the column between two keys)
        call keyat
        or a
        jp z,.loop
        call dokey
        jr .upd
.menu   ld a,(evb+4)
        cp 4
        jr z,.close
        cp 3
        jr z,.hist
        ld hl,m_modes
        ld e,a
        ld d,0
        add hl,de
        ld a,(hl)
        call dokey
        jr .upd
.hist   call showhist
        jp .loop
.close
.bye    ld a,(win)
        or a
        jr z,.left
        ld a,'X'
        ld (msg),a
        ld a,(win)
        ld (msg+1),a
        ld b,2
        call dsend
.left   ld a,5
        ld hl,0
        ld de,0
        ld bc,0
        SYS NR_DESK
        ld hl,0
        ret
.none   ld hl,m_none
        push hl
        call _puts
        pop bc
        ld hl,1
        ret

; the message in msg, B bytes, to the desktop; its mailbox may be full while it draws
dsend:  ld c,250
.try    push bc
        ld c,0
        ld hl,msg
        ld de,0
        ld a,6
        SYS NR_DESK
        pop bc
        ret nc
        push bc
        ld hl,20
        push hl
        call _msleep
        pop hl
        pop bc
        dec c
        jr nz,.try
        ret

; the next message into evb, waiting DE ticks (-1: for ever): HL its length; carry: no desktop
recv:   ld hl,evb
        ld bc,0
        ld a,7
        SYS NR_DESK
        ret

; row A of the grid: the text at HL (36 characters at most)
gput:   push hl
        ld hl,msg
        ld (hl),'R'
        inc hl
        push af
        ld a,(win)
        ld (hl),a
        pop af
        inc hl
        ld (hl),1
        inc hl
        ld (hl),a
        inc hl
        ld (hl),0
        inc hl
        ex de,hl
        pop hl
        ld b,5
.c      ld a,(hl)
        ld (de),a
        inc hl
        inc de
        inc b
        or a
        jr nz,.c
        jp dsend

; line = 36 spaces and a 0
spline: push hl
        ld hl,line
        ld b,36
.l      ld (hl),' '
        inc hl
        djnz .l
        ld (hl),0
        pop hl
        ret

; A = the length of the text at HL (HL kept)
slen:   push hl
        ld b,0
.l      ld a,(hl)
        or a
        jr z,.e
        inc hl
        inc b
        jr .l
.e      ld a,b
        pop hl
        ret

; line = the text at HL to the right of 36 cells (its end, if it is longer)
ralign: call spline
        call slen
        cp 37
        jr c,.fit
        sub 36
        ld e,a
        ld d,0
        add hl,de
        ld a,36
.fit    or a
        ret z
        ld c,a
        ld a,36
        sub c
        ld e,a
        ld d,0
        ex de,hl
        ld bc,line
        add hl,bc
        ex de,hl                        ; DE = where it starts, HL = the text
.c      ld a,(hl)
        or a
        ret z
        ld (de),a
        inc hl
        inc de
        jr .c

; line = the text at HL from the left, spaces after it
lalign: call spline
        ld de,line
        ld b,36
.c      ld a,(hl)
        or a
        ret z
        ld (de),a
        inc hl
        inc de
        djnz .c
        ret

; the three rows on top: the calculation, the display, the state
redisp: ld a,(guion)
        or a
        ret z
        ld a,(hview)
        or a
        ret nz
        ld hl,trail
        call ralign
        xor a
        ld hl,line
        call gput
        call mkdisp
        ld hl,disptxt
        call ralign
        ld a,1
        ld hl,line
        call gput
        call mkstat
        ld hl,stat
        call lalign
        ld a,2
        ld hl,line
        jp gput

; the state: the calculator, the unit of angles, inv, hyp, the base, M when the memory holds a number
mkstat: ld de,stat
        ld a,(mode)
        ld hl,s_std
        or a
        jr z,.m
        ld hl,s_sci
        dec a
        jr z,.m
        ld hl,s_prg
.m      call scopy
        ld a,(mode)
        cp 1
        jr nz,.np
        ld a,(angle)
        ld hl,s_deg
        or a
        jr z,.a
        ld hl,s_rad
        dec a
        jr z,.a
        ld hl,s_grad
.a      call scopy
        ld a,(inv)
        or a
        jr z,.ni
        ld hl,s_inv
        call scopy
.ni     ld a,(hyp)
        or a
        jr z,.mem
        ld hl,s_hyp
        call scopy
        jr .mem
.np     cp 2
        jr nz,.mem
        ld a,(base)
        ld hl,s_hex
        cp 16
        jr z,.b
        ld hl,s_dec
        cp 10
        jr z,.b
        ld hl,s_oct
        cp 8
        jr z,.b
        ld hl,s_bin
.b      call scopy
.mem    ld a,(memset)
        or a
        jr z,.e
        ld hl,s_mem
        call scopy
.e      xor a
        ld (de),a
        ret

; the text at HL to DE, without its 0 (DE after it)
scopy:  ld a,(hl)
        or a
        ret z
        ld (de),a
        inc hl
        inc de
        jr scopy

; HL = the keys of this calculator: 8 rows of 6, each 5 characters and its code (0: no key)
layptr: ld a,(mode)
        ld hl,lay_std
        or a
        ret z
        ld hl,lay_sci
        dec a
        ret z
        ld hl,lay_prg
        ret

; A = the code of the key in row B, place C
keyat:  call layptr
        ld a,b
        add a,a
        ld e,a
        add a,a
        add a,e
        add a,c
        ld e,a
        ld d,0
        push hl
        ld h,d
        ld l,e
        add hl,hl
        add hl,de
        add hl,hl
        pop de
        add hl,de
        ld de,5
        add hl,de
        ld a,(hl)
        ret

; the keys: their text, then their colours (digits and = pale on blue, the rest black on orange)
drawkeys:
        ld a,(guion)
        or a
        ret z
        ld a,(hview)                    ; after the history: its lines between the rows of keys go
        or a
        jr z,.keys
        xor a
        ld (hview),a
        call spline
        ld c,5
.cl     push bc
        ld a,c
        ld hl,line
        call gput
        pop bc
        inc c
        inc c
        ld a,c
        cp 19
        jr c,.cl
.keys   call layptr
        ld c,0
.row    push bc
        push hl
        call spline
        ld de,line
        ld b,6
.k      push bc
        push hl
        ld bc,5
        add hl,bc
        ld a,(hl)
        pop hl
        or a
        jr z,.nokey
        ld bc,5
        ldir
        inc hl
        inc de
        jr .kn
.nokey  ld bc,6
        add hl,bc
        ex de,hl
        add hl,bc
        ex de,hl
.kn     pop bc
        djnz .k
        pop hl
        pop bc
        push bc
        push hl
        ld a,c
        add a,a
        add a,4
        ld hl,line
        call gput
        pop hl
        pop bc
        push bc
        push hl
        ld de,msg+5
        xor a
        ld (cnt),a
        ld b,6
        ld c,0
.s      push bc
        push hl
        ld bc,5
        add hl,bc
        ld a,(hl)
        pop hl
        pop bc
        or a
        jr z,.sn
        push af
        ld a,c
        ld (de),a
        inc de
        ld a,5
        ld (de),a
        inc de
        pop af
        push bc
        call keystyle
        pop bc
        ld (de),a
        inc de
        push hl
        ld hl,cnt
        inc (hl)
        pop hl
.sn     push bc
        ld bc,6
        add hl,bc
        pop bc
        ld a,c
        add a,6
        ld c,a
        djnz .s
        pop hl
        pop bc
        push bc
        push hl
        ld a,(cnt)
        or a
        jr z,.nos
        ld hl,msg
        ld (hl),'E'
        inc hl
        ld a,(win)
        ld (hl),a
        inc hl
        ld (hl),1
        inc hl
        ld a,c
        add a,a
        add a,4
        ld (hl),a
        inc hl
        ld a,(cnt)
        ld (hl),a
        ld b,a
        add a,a
        add a,b
        add a,5
        ld b,a
        call dsend
.nos    pop hl
        ld de,36
        add hl,de
        pop bc
        inc c
        ld a,c
        cp 8
        jp nz,.row
        ret

; the style of the key with code A: 4 (a heading's colours) for digits and =, 3 for the rest
keystyle:
        cp '='
        jr z,.d
        cp '.'
        jr z,.d
        cp '0'
        jr c,.o
        cp '9'+1
        jr c,.d
        ld b,a
        ld a,(mode)
        cp 2
        ld a,b
        jr nz,.o
        cp 'A'
        jr c,.o
        cp 'F'+1
        jr c,.d
.o      ld a,3
        ret
.d      ld a,4
        ret

; the history in place of the keys: a calculation and its result, the last one first
showhist:
        ld a,1
        ld (hview),a
        ld hl,s_hist
        call lalign
        ld a,4
        ld hl,line
        call gput
        ld hl,hist
        ld c,5
.l      push bc
        push hl
        call lalign
        pop hl
        pop bc
        push bc
        push hl
        ld a,c
        ld hl,line
        call gput
        pop hl
        ld de,HLEN
        add hl,de
        pop bc
        inc c
        ld a,c
        cp 17
        jr nz,.l
        ld hl,s_none
        call lalign
        ld a,17
        ld hl,line
        call gput
        ld a,18
        ld hl,line
        jp gput

;---- the keys -------------------------------------------------------------------
; the key A: a character of the keyboard, or the code of a key of the window
dokey:  ld (key),a
        ld a,(hview)
        or a
        jr z,.nh
        call drawkeys                   ; (any key: the keys again)
        ld a,(key)
        or a
        ret z
.nh     ld a,(key)
        or a
        ret z
        cp 'G'
        jr nz,.n1
        xor a
        jp setmode
.n1     cp 'J'
        jr nz,.n2
        ld a,1
        jp setmode
.n2     cp 'P'
        jr nz,.n3
        ld a,2
        jp setmode
.n3     cp 27
        jp z,reset
        cp 'Z'
        jp z,reset
        ld a,(err)
        or a
        jr z,.ok
        ld a,(key)                      ; after a mistake: only CE and C
        cp 'z'
        ret nz
        jp reset
.ok     ld a,(mode)
        cp 2
        jp z,pkey
        ld a,(key)
        cp '0'
        jr c,.tab
        cp '9'+1
        jp c,k_digit
.tab    ld hl,dtab
; the handler of the key in the table at HL: key, address ... 0
dispatch:
        ld a,(key)
        ld b,a
.l      ld a,(hl)
        or a
        ret z
        inc hl
        cp b
        jr z,.go
        inc hl
        inc hl
        jr .l
.go     ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a
        jp (hl)

dtab:   db '.'
        dw k_point
        db 'e'
        dw k_ee
        db '_'
        dw k_neg
        db 127
        dw k_bs
        db 8
        dw k_bs
        db 'u'
        dw k_bs
        db 'z'
        dw k_ce
        db '+'
        dw k_bin
        db '-'
        dw k_bin
        db '*'
        dw k_bin
        db '/'
        dw k_bin
        db '^'
        dw k_bin
        db 'm'
        dw k_bin
        db '='
        dw k_eq
        db 13
        dw k_eq
        db '('
        dw k_open
        db ')'
        dw k_close
        db '%'
        dw k_pct
        db 'p'
        dw k_pi
        db 'k'
        dw k_e
        db 'i'
        dw k_inv
        db 'j'
        dw k_hyp
        db 'd'
        dw k_angle
        db '['
        dw k_ms
        db ']'
        dw k_mr
        db '{'
        dw k_mplus
        db '}'
        dw k_mminus
        db 92
        dw k_mc
        db '!'
        dw k_un
        db 'x'
        dw k_un
        db 'q'
        dw k_un
        db 'r'
        dw k_un
        db 'a'
        dw k_un
        db 'I'
        dw k_un
        db 'F'
        dw k_un
        db 'n'
        dw k_un
        db 'l'
        dw k_un
        db 's'
        dw k_un
        db 'c'
        dw k_un
        db 't'
        dw k_un
        db 'X'
        dw k_un
        db 'Q'
        dw k_un
        db 'N'
        dw k_un
        db 'L'
        dw k_un
        db 'S'
        dw k_un
        db 'C'
        dw k_un
        db 'T'
        dw k_un
        db 0

ptab:   db '_'
        dw p_neg
        db '~'
        dw p_not
        db 127
        dw p_bs
        db 8
        dw p_bs
        db 'u'
        dw p_bs
        db 'z'
        dw k_ce
        db '+'
        dw k_bin
        db '-'
        dw k_bin
        db '*'
        dw k_bin
        db '/'
        dw k_bin
        db 'm'
        dw k_bin
        db '&'
        dw k_bin
        db '|'
        dw k_bin
        db '#'
        dw k_bin
        db '<'
        dw k_bin
        db '>'
        dw k_bin
        db '='
        dw k_eq
        db 13
        dw k_eq
        db '('
        dw k_open
        db ')'
        dw k_close
        db 'h'
        dw p_base
        db 'w'
        dw p_base
        db 'o'
        dw p_base
        db 'y'
        dw p_base
        db 0

; C, and the start: everything but the memory, the calculator and its settings
reset:  xor a
        ld (nstk),a
        ld (trlen),a
        ld (trail),a
        ld (trdone),a
        ld (err),a
        ld (entering),a
        ld (lastop),a
        ld (lastwasop),a
        ld (opshown),a
        ld (lbl),a
        ld hl,cur
        jp fclr

; another calculator (A): the number goes along, whole in the programmer's
setmode:
        ld c,a
        ld a,(mode)
        cp c
        ret z
        push bc
        call getval
        pop bc
        ld a,(mode)
        cp 2
        jr nz,.fromdec
        push bc
        ld hl,cur
        ld de,ia
        ld bc,4
        ldir
        call itof
        FST cur
        pop bc
        jr .set
.fromdec
        ld a,c
        cp 2
        jr nz,.set
        push bc
        FLD cur
        call ftoi
        jr nc,.fits
        ld hl,0
        ld (ia),hl
        ld (ia+2),hl
.fits   ld hl,cur
        call fclr
        ld hl,ia
        ld de,cur
        ld bc,4
        ldir
        pop bc
.set    ld a,c
        ld (mode),a
        xor a
        ld (nstk),a
        ld (trlen),a
        ld (trail),a
        ld (trdone),a
        ld (err),a
        ld (lastop),a
        ld (lastwasop),a
        ld (opshown),a
        ld (lbl),a
        jp drawkeys

; the number that was being typed is the number now
getval: ld a,(entering)
        or a
        ret z
        xor a
        ld (entering),a
        ld a,(mode)
        cp 2
        ret z
        call fparse
        FST cur
        ret

; a calculation that ended with = is no longer shown when the next one begins
newcalc:
        ld a,(trdone)
        or a
        ret z
        xor a
        ld (trdone),a
        ld (trlen),a
        ld (trail),a
        ret

; typing begins: an empty number
startent:
        ld a,(entering)
        or a
        ret nz
        call newcalc
        ld a,1
        ld (entering),a
        xor a
        ld (entlen),a
        ld (entdig),a
        ld (entpt),a
        ld (entexp),a
        ld (entneg),a
        ld (entxneg),a
        ld (lastwasop),a
        ld (opshown),a
        ld (lbl),a
        ret

; the character A at the end of what is typed
entapp: ld c,a
        ld a,(entlen)
        cp 30
        ret nc
        ld e,a
        ld d,0
        ld hl,ent
        add hl,de
        ld (hl),c
        inc a
        ld (entlen),a
        ret

k_digit:
        call startent
        ld a,(entexp)
        or a
        jr nz,.exp
        ld a,(entdig)
        cp 12
        ret nc
        ld a,(entlen)                   ; a 0 alone is replaced, not added to
        cp 1
        jr nz,.app
        ld a,(ent)
        cp '0'
        jr nz,.app
        xor a
        ld (entlen),a
        ld (entdig),a
.app    ld hl,entdig
        inc (hl)
        ld a,(key)
        jp entapp
.exp    cp 3                            ; two digits of exponent
        ret nc
        inc a
        ld (entexp),a
        ld a,(key)
        jp entapp

k_point:
        call startent
        ld a,(entexp)
        or a
        ret nz
        ld a,(entpt)
        or a
        ret nz
        ld a,(entlen)
        or a
        jr nz,.pt
        ld a,'0'
        call entapp
        ld hl,entdig
        inc (hl)
.pt     ld a,1
        ld (entpt),a
        ld a,'.'
        jp entapp

k_ee:   ld a,(entering)                 ; EE: the exponent of ten follows
        or a
        ret z
        ld a,(entexp)
        or a
        ret nz
        ld a,(entlen)
        or a
        ret z
        ld a,1
        ld (entexp),a
        ld a,'e'
        jp entapp

k_neg:  ld a,(entering)
        or a
        jp z,k_un                       ; (a number that is there: as a function)
        ld a,(entexp)
        or a
        jr nz,.x
        ld a,(entneg)
        xor 1
        ld (entneg),a
        ret
.x      ld a,(entxneg)
        xor 1
        ld (entxneg),a
        ret

k_bs:   ld a,(entering)
        or a
        ret z
        ld a,(entlen)
        or a
        ret z
        dec a
        ld (entlen),a
        ld e,a
        ld d,0
        ld hl,ent
        add hl,de
        ld a,(hl)
        cp 'e'
        jr nz,.n1
        xor a
        ld (entexp),a
        ld (entxneg),a
        ret
.n1     cp '.'
        jr nz,.n2
        xor a
        ld (entpt),a
        ret
.n2     ld a,(entexp)
        or a
        jr z,.n3
        dec a
        ld (entexp),a
        ret
.n3     ld hl,entdig
        dec (hl)
        ld a,(entlen)
        or a
        ret nz
        ld (entneg),a
        ret

k_ce:   xor a
        ld (entering),a
        ld (lbl),a
        ld hl,cur
        jp fclr

; the precedence of the operation A, in C (the standard calculator has one for all)
prec:   ld c,1
        ld b,a
        ld a,(mode)
        or a
        ret z
        ld hl,prectab
.l      ld a,(hl)
        or a
        ret z
        inc hl
        cp b
        jr z,.f
        inc hl
        jr .l
.f      ld c,(hl)
        ret
prectab:
        db '|',1,'#',2,'&',3,'<',4,'>',4,'+',5,'-',5,'*',6,'/',6,'m',6,'^',7,'R',7,0

; HL = the entry on top of the stack (nstk > 0)
stktop: ld a,(nstk)
        ld hl,stk-SENT
        ld de,SENT
.l      add hl,de
        dec a
        jr nz,.l
        ret

; an operation between two numbers
k_bin:  call getval
        call newcalc
        ld a,(key)
        cp '^'                          ; with inv: the y-th root
        jr nz,.op
        ld a,(inv)
        or a
        ld a,'^'
        jr z,.op
        ld a,'R'
.op     ld (op),a
        ld a,(lastwasop)
        or a
        jr z,.fresh
        ld a,(nstk)                     ; an operation after an operation: this one in its place
        or a
        jr z,.fresh
        call stktop
        ld a,(hl)
        or a
        jr z,.fresh
        push hl
        ld a,(op)
        call prec
        pop hl
        ld a,(op)
        ld (hl),a
        inc hl
        ld (hl),c
        ld a,(trpos)
        ld (trlen),a
        jr .name
.fresh  call tr_opnd
        ld a,(op)
        call prec
        call reduce
        ld a,(err)
        or a
        ret nz
        ld a,(nstk)
        cp MAXSTK
        ret nc
        inc a
        ld (nstk),a
        ld a,(op)
        call prec
        push bc
        call stktop
        pop bc
        ld a,(op)
        ld (hl),a
        inc hl
        ld (hl),c
        inc hl
        ex de,hl
        ld hl,cur
        ld bc,NUM
        ldir
        ld a,(trlen)
        ld (trpos),a
.name   ld a,(trlen)                    ; (cut where the operation's name begins)
        ld e,a
        ld d,0
        ld hl,trail
        add hl,de
        ld (hl),0
        ld hl,s_sp
        call tr_app
        ld a,(op)
        call opname
        call tr_app
        ld hl,s_sp
        call tr_app
        ld a,1
        ld (lastwasop),a
        ret

; the operations on top of the stack that bind as strongly as C or more are done
reduce: ld a,(nstk)
        or a
        ret z
        push bc
        call stktop
        pop bc
        ld a,(hl)
        or a
        ret z
        inc hl
        ld a,(hl)
        cp c
        ret c
        push bc
        call popapply
        pop bc
        ld a,(err)
        or a
        ret nz
        jr reduce

; the operation on top of the stack, between its number and cur: the result in cur
popapply:
        call stktop
        ld a,(hl)
        inc hl
        inc hl
        push af
        ld a,(nstk)
        dec a
        ld (nstk),a
        pop af
; cur = (the number at HL) A cur
apply:  ld (aop),a
        ld a,(mode)
        cp 2
        jp z,papply
        call ldx
        FLDY cur
        call fop
        FST cur
        ret
fop:    ld a,(aop)
        cp '+'
        jp z,fadd
        cp '-'
        jp z,fsub
        cp '*'
        jp z,fmul
        cp '/'
        jp z,fdiv
        cp '^'
        jp z,fpow
        cp 'm'
        jr z,fmod
        cp 'R'
        ret nz
        FST h_a                         ; the y-th root: x^(1/y)
        FLD fy
        call xtoy
        FLD c_one
        call fdiv
        call xtoy
        FLD h_a
        jp fpow
fmod:   FST h_a                         ; x - y * trunc(x / y)
        call fdiv
        call fint
        call fmul
        call xtoy
        FLD h_a
        jp fsub

k_eq:   call getval
        ld a,(nstk)
        or a
        jr nz,.have
        ld a,(lastop)                   ; = again: the last operation again
        or a
        ret z
        xor a
        ld (trdone),a
        ld (trlen),a
        ld (trail),a
        ld (opshown),a
        call tr_opnd
        ld hl,s_sp
        call tr_app
        ld a,(lastop)
        call opname
        call tr_app
        ld hl,s_sp
        call tr_app
        ld hl,cur                       ; (the operand: shown, then cur again)
        ld de,h_c
        ld bc,NUM
        ldir
        ld hl,lastarg
        ld de,cur
        ld bc,NUM
        ldir
        ld de,numtxt
        call fmtcur
        ld hl,numtxt
        call tr_app
        ld hl,s_eq
        call tr_app
        ld hl,lastarg
        ld de,cur
        ld bc,NUM
        ldir
        ld hl,h_c
        ld a,(lastop)
        call apply
        jr .fin
.have   call tr_opnd
        ld hl,s_eq
        call tr_app
        call stktop
        ld a,(hl)
        or a
        jr z,.all
        ld (lastop),a
        ld hl,cur
        ld de,lastarg
        ld bc,NUM
        ldir
.all    ld a,(nstk)
        or a
        jr z,.fin
        call stktop
        ld a,(hl)
        or a
        jr nz,.do
        ld hl,nstk                      ; (a parenthesis left open)
        dec (hl)
        jr .all
.do     call popapply
        ld a,(err)
        or a
        jr z,.all
        xor a
        ld (nstk),a
.fin    ld a,1
        ld (trdone),a
        xor a
        ld (lastwasop),a
        ld (opshown),a
        ld (lbl),a
        ld a,(err)
        or a
        ret nz
        jp hadd

k_open: call newcalc
        ld a,(nstk)
        cp MAXSTK
        ret nc
        inc a
        ld (nstk),a
        call stktop
        ld (hl),0
        inc hl
        ld (hl),0
        ld hl,s_open
        call tr_app
        xor a
        ld (lastwasop),a
        ret

k_close:
        ld a,(nstk)                     ; is there one open?
        or a
        ret z
        ld b,a
        ld hl,stk
        ld de,SENT
.find   ld a,(hl)
        or a
        jr z,.yes
        add hl,de
        djnz .find
        ret
.yes    call getval
        call tr_opnd
        ld hl,s_close
        call tr_app
.l      call stktop
        ld a,(hl)
        or a
        jr z,.pop
        call popapply
        ld a,(err)
        or a
        ret nz
        jr .l
.pop    ld hl,nstk
        dec (hl)
        ld a,1
        ld (opshown),a
        xor a
        ld (lastwasop),a
        ret

; % : of the number before + or -, a hundredth of it otherwise
k_pct:  call getval
        ld a,(nstk)
        or a
        jr z,.plain
        call stktop
        ld a,(hl)
        cp '+'
        jr z,.of
        cp '-'
        jr nz,.plain
.of     inc hl
        inc hl
        call ldx
        FLDY cur
        call fmul
        jr .h
.plain  FLD cur
.h      ld a,100
        call fdiva
        FST cur
        xor a
        ld (lastwasop),a
        ret

k_pi:   ld hl,c_pi
        ld de,s_pi
        jr konst
k_e:    ld hl,c_e
        ld de,s_e
konst:  push hl
        push de
        call newcalc
        pop hl
        ld de,lbl
        call scopy
        xor a
        ld (de),a
        ld (entering),a
        ld (lastwasop),a
        ld (opshown),a
        pop hl
        ld de,cur
        jp nmov

k_inv:  ld a,(inv)
        xor 1
        ld (inv),a
        ret
k_hyp:  ld a,(hyp)
        xor 1
        ld (hyp),a
        ret
k_angle:
        ld a,(angle)
        inc a
        cp 3
        jr c,.s
        xor a
.s      ld (angle),a
        ret

k_ms:   call getval
        FMOV mem,cur
        ld a,1
        ld (memset),a
        ret
k_mr:   ld a,(memset)
        or a
        ret z
        call newcalc
        xor a
        ld (entering),a
        ld (lastwasop),a
        ld (opshown),a
        ld (lbl),a
        FMOV cur,mem
        ret
k_mplus:
        call getval
        FLD mem
        FLDY cur
        call fadd
        jr mst
k_mminus:
        call getval
        FLD mem
        FLDY cur
        call fsub
mst:    FST mem
        ld a,1
        ld (memset),a
        xor a
        ld (err),a
        ret
k_mc:   xor a
        ld (memset),a
        ld hl,mem
        jp fclr

; a function of the number: the key, with inv and hyp, says which
k_un:   call getval
        call newcalc
        ld a,(key)
        ld b,a
        ld a,(inv)
        or a
        jr z,.ni
        ld hl,invtab
.il     ld a,(hl)
        or a
        jr z,.ni
        inc hl
        cp b
        jr z,.if
        inc hl
        jr .il
.if     ld b,(hl)
.ni     ld a,(hyp)
        or a
        jr z,.nh
        ld hl,hyptab
.hl     ld a,(hl)
        or a
        jr z,.nh
        inc hl
        cp b
        jr z,.hf
        inc hl
        jr .hl
.hf     ld b,(hl)
.nh     ld hl,untab                     ; code, routine, name
.s      ld a,(hl)
        or a
        ret z
        cp b
        jr z,.f
        ld de,5
        add hl,de
        jr .s
.f      inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        push de                         ; the routine
        ld e,(hl)
        inc hl
        ld d,(hl)                       ; its name
        ex de,hl
        ld de,tmpl
        call scopy
        ld a,'('
        ld (de),a
        inc de
        push de
        call opndtxt
        pop de
        ld b,34
.c      ld a,(hl)
        or a
        jr z,.ce
        ld (de),a
        inc hl
        inc de
        djnz .c
.ce     ld a,')'
        ld (de),a
        inc de
        xor a
        ld (de),a
        ld hl,tmpl
        ld de,lbl
        ld bc,47
        ldir
        xor a
        ld (lbl+47),a
        ld (lastwasop),a
        ld (opshown),a
        FLD cur
        pop hl
        call jphl
        call fchk
        FST cur
        ret
jphl:   jp (hl)

invtab: db 'x','X','q','Q','n','N','l','L','s','S','c','C','t','T',0
hyptab: db 's',1,'c',2,'t',3,'S',4,'C',5,'T',6,0
untab:  db 'x'
        dw u_sqr,n_sqr
        db 'X'
        dw u_cube,n_cube
        db 'q'
        dw fsqrt,n_sqrt
        db 'Q'
        dw u_cbrt,n_cbrt
        db 'r'
        dw u_recip,n_recip
        db 'a'
        dw u_abs,n_abs
        db '!'
        dw ffact,n_fact
        db 'I'
        dw fint,n_int
        db 'F'
        dw u_frac,n_frac
        db 'n'
        dw fln,n_ln
        db 'N'
        dw fexp,n_exp
        db 'l'
        dw u_log,n_log
        db 'L'
        dw u_p10,n_p10
        db 's'
        dw fsin,n_sin
        db 'c'
        dw fcos,n_cos
        db 't'
        dw ftan,n_tan
        db 'S'
        dw u_asin,n_asin
        db 'C'
        dw u_acos,n_acos
        db 'T'
        dw u_atan,n_atan
        db 1
        dw u_sinh,n_sinh
        db 2
        dw u_cosh,n_cosh
        db 3
        dw u_tanh,n_tanh
        db 4
        dw u_asinh,n_asinh
        db 5
        dw u_acosh,n_acosh
        db 6
        dw u_atanh,n_atanh
        db '_'
        dw u_neg,n_neg
        db 0

u_sqr:  call xtoy
        jp fmul
u_cube: FST h_a
        call xtoy
        call fmul
        FLDY h_a
        jp fmul
u_cbrt: ld a,(fx+2)
        or a
        ret z
        ld a,(fx)
        push af
        xor a
        ld (fx),a
        call fln
        ld a,3
        call fdiva
        call fexp
        pop af
        ld (fx),a
        ret
u_recip:
        call xtoy
        FLD c_one
        jp fdiv
u_abs:  xor a
        ld (fx),a
        ret
u_neg:  ld a,(fx+2)
        or a
        ret z
        ld a,(fx)
        xor 1
        ld (fx),a
        ret
u_frac: FST h_a
        call fint
        call xtoy
        FLD h_a
        jp fsub
u_log:  call fln
        FLDY c_ln10
        jp fdiv
u_p10:  call xtoy
        FLD c_ten
        jp fpow
u_asin: call fasinr
        jp fromrad
u_acos: call fasinr
        call xtoy
        FLD c_pih
        call fsub
        jp fromrad
u_atan: call fatanr
        jp fromrad
; e^x in h_b, e^-x in h_c
hexp:   call fexp
        FST h_b
        call xtoy
        FLD c_one
        call fdiv
        FST h_c
        ret
u_sinh: call hexp
        FLD h_b
        FLDY h_c
        call fsub
        FLDY c_half
        jp fmul
u_cosh: call hexp
        FLD h_b
        FLDY h_c
        call fadd
        FLDY c_half
        jp fmul
u_tanh: call hexp
        FLD h_b
        FLDY h_c
        call fadd
        FST h_a
        FLD h_b
        FLDY h_c
        call fsub
        FLDY h_a
        jp fdiv
u_asinh:
        FST h_a                         ; ln(x + sqrt(x^2 + 1))
        call xtoy
        call fmul
        FLDY c_one
        call fadd
        jr hln
u_acosh:
        FST h_a                         ; ln(x + sqrt(x^2 - 1))
        call xtoy
        call fmul
        FLDY c_one
        call fsub
hln:    call fsqrt
        FLDY h_a
        call fadd
        jp fln
u_atanh:
        FST h_a                         ; ln((1 + x) / (1 - x)) / 2
        call xtoy
        FLD c_one
        call fsub
        FST h_b
        FLD h_a
        FLDY c_one
        call fadd
        FLDY h_b
        call fdiv
        call fln
        FLDY c_half
        jp fmul

;---- the programmer's calculator --------------------------------------------------
pkey:   ld a,(key)
        call hexval
        jr c,.cmd
        ld c,a
        ld a,(base)
        ld b,a
        ld a,c
        cp b
        ret nc
        jp p_digit
.cmd    ld hl,ptab
        jp dispatch

; A = the value of the digit A (0-9, a-f, A-F); carry: not one
hexval: cp '0'
        ret c
        cp '9'+1
        jr nc,.l
        sub '0'
        ret
.l      or 32
        cp 'a'
        ret c
        cp 'f'+1
        ccf
        ret c
        sub 'a'-10
        or a
        ret

p_digit:
        push bc
        ld a,(entering)
        or a
        jr nz,.go
        call newcalc
        ld a,1
        ld (entering),a
        xor a
        ld (entdig),a
        ld (lastwasop),a
        ld (opshown),a
        ld (lbl),a
        ld hl,cur
        call fclr
.go     ld a,(base)                     ; as many digits as 32 bits hold
        ld b,8
        cp 16
        jr z,.max
        ld b,9
        cp 10
        jr z,.max
        ld b,10
        cp 8
        jr z,.max
        ld b,32
.max    ld a,(entdig)
        cp b
        jr c,.room
        pop bc
        ret
.room   inc a
        ld (entdig),a
        ld hl,cur
        ld de,ia
        ld bc,4
        ldir
        ld a,(base)
        cp 10
        jr nz,.sh
        call imul10
        jr .add
.sh     ld b,4
        cp 16
        jr z,.shl
        ld b,3
        cp 8
        jr z,.shl
        ld b,1
.shl    push bc
        call ishl
        pop bc
        djnz .shl
.add    pop bc
        ld a,c
        call iadda
iacur:  ld hl,ia
        ld de,cur
        ld bc,4
        ldir
        ret

p_bs:   ld a,(entering)
        or a
        ret z
        ld a,(entdig)
        or a
        ret z
        dec a
        ld (entdig),a
        ld hl,cur
        ld de,ia
        ld bc,4
        ldir
        ld a,(base)
        ld c,a
        call idivs
        jr iacur

p_neg:  ld hl,cur
        jp ineg
p_not:  xor a
        ld (entering),a
        ld hl,cur
        ld b,4
.l      ld a,(hl)
        cpl
        ld (hl),a
        inc hl
        djnz .l
        ret

p_base: call getval
        ld a,(key)
        ld b,16
        cp 'h'
        jr z,.s
        ld b,10
        cp 'w'
        jr z,.s
        ld b,8
        cp 'o'
        jr z,.s
        ld b,2
.s      ld a,b
        ld (base),a
        ret

; cur = (the whole number at HL) aop cur
papply: ld de,ia
        ld bc,4
        ldir
        ld hl,cur
        ld de,ib
        ld bc,4
        ldir
        call .op
        jp iacur
.op     ld a,(aop)
        ld hl,ia
        ld de,ib
        cp '+'
        jp z,add4
        cp '-'
        jp z,sub4
        cp '*'
        jp z,imul
        cp '/'
        jp z,idiv
        cp 'm'
        jr z,.mod
        cp '&'
        jr z,.and
        cp '|'
        jr z,.or
        cp '#'
        jr z,.xor
        cp '<'
        jr z,.lsh
        cp '>'
        ret nz
        ld a,(ib)
        and 31
        ret z
        ld b,a
.r      ld hl,ia+3
        sra (hl)
        dec hl
        rr (hl)
        dec hl
        rr (hl)
        dec hl
        rr (hl)
        djnz .r
        ret
.lsh    ld a,(ib)
        and 31
        ret z
        ld b,a
.l      push bc
        call ishl
        pop bc
        djnz .l
        ret
.mod    call idiv
        ld hl,ir
        ld de,ia
        ld bc,4
        ldir
        ret
.and    ld b,4
.a1     ld a,(de)
        and (hl)
        ld (hl),a
        inc hl
        inc de
        djnz .a1
        ret
.or     ld b,4
.o1     ld a,(de)
        or (hl)
        ld (hl),a
        inc hl
        inc de
        djnz .o1
        ret
.xor    ld b,4
.x1     ld a,(de)
        xor (hl)
        ld (hl),a
        inc hl
        inc de
        djnz .x1
        ret

; whole numbers of 32 bits: ia, ib; ir the remainder
add4:   ld b,4                          ; (HL) += (DE)
        or a
.l      ld a,(de)
        adc a,(hl)
        ld (hl),a
        inc hl
        inc de
        djnz .l
        ret
sub4:   ld b,4                          ; (HL) -= (DE): carry when it went below 0
        or a
.l      ld a,(de)
        ld c,a
        ld a,(hl)
        sbc a,c
        ld (hl),a
        inc hl
        inc de
        djnz .l
        ret
ineg:   ld b,4                          ; (HL) = -(HL)
        scf
.l      ld a,(hl)
        cpl
        adc a,0
        ld (hl),a
        inc hl
        djnz .l
        ret
ishl:   ld hl,ia                        ; ia <<= 1: carry its top bit
        sla (hl)
        inc hl
        rl (hl)
        inc hl
        rl (hl)
        inc hl
        rl (hl)
        ret
iadda:  ld hl,ia                        ; ia += A
        add a,(hl)
        ld (hl),a
        ret nc
        inc hl
        inc (hl)
        ret nz
        inc hl
        inc (hl)
        ret nz
        inc hl
        inc (hl)
        ret
imul10: ld hl,ia                        ; ia *= 10 (ib is used)
        ld de,ib
        ld bc,4
        ldir
        call ishl
        call ishl
        ld hl,ia
        ld de,ib
        call add4
        jp ishl
imul:   ld hl,0                         ; ia *= ib
        ld (ir),hl
        ld (ir+2),hl
        ld b,32
.l      push bc
        ld hl,ir
        sla (hl)
        inc hl
        rl (hl)
        inc hl
        rl (hl)
        inc hl
        rl (hl)
        call ishl
        jr nc,.nx
        ld hl,ir
        ld de,ib
        call add4
.nx     pop bc
        djnz .l
        ld hl,ir
        ld de,ia
        ld bc,4
        ldir
        ret
idivu:  ld hl,0                         ; ia /= ib, both without a sign: the remainder in ir
        ld (ir),hl
        ld (ir+2),hl
        ld b,32
.l      push bc
        call ishl
        ld hl,ir
        rl (hl)
        inc hl
        rl (hl)
        inc hl
        rl (hl)
        inc hl
        rl (hl)
        ld hl,ir
        ld de,ib
        call sub4
        jr nc,.ok
        ld hl,ir
        ld de,ib
        call add4
        jr .nx
.ok     ld hl,ia
        inc (hl)
.nx     pop bc
        djnz .l
        ret
idiv:   ld hl,(ib)                      ; ia /= ib with signs: the remainder in ir, with ia's sign
        ld a,h
        or l
        ld hl,(ib+2)
        or h
        or l
        jr nz,.go
        ld a,1
        ld (err),a
        ret
.go     ld a,(ia+3)
        ld (sg_a),a
        rla
        jr nc,.p1
        ld hl,ia
        call ineg
.p1     ld a,(ib+3)
        ld (sg_b),a
        rla
        jr nc,.p2
        ld hl,ib
        call ineg
.p2     call idivu
        ld a,(sg_b)
        ld b,a
        ld a,(sg_a)
        xor b
        rla
        jr nc,.p3
        ld hl,ia
        call ineg
.p3     ld a,(sg_a)
        rla
        ret nc
        ld hl,ir
        jp ineg
idivs:  ld hl,ia+3                      ; ia /= C (2-16), without a sign: A the remainder
        ld b,4
        xor a
.byte   push bc
        ld e,(hl)
        ld b,8
.bit    sla e
        rla
        cp c
        jr c,.no
        sub c
        inc e
.no     djnz .bit
        ld (hl),e
        dec hl
        pop bc
        djnz .byte
        ret

; the whole number in cur as text at DE, in the base (DEC with its sign): DE at its 0
ifmt:   push de
        ld hl,cur
        ld de,ia
        ld bc,4
        ldir
        pop de
        ld a,(base)
        cp 10
        jr nz,.pos
        ld a,(ia+3)
        rla
        jr nc,.pos
        ld a,'-'
        ld (de),a
        inc de
        push de
        ld hl,ia
        call ineg
        pop de
.pos    ld hl,tmpl+40                   ; the digits, the last one first
        ld (hl),0
.d      push hl
        push de
        ld a,(base)
        ld c,a
        call idivs
        pop de
        pop hl
        cp 10
        jr c,.n
        add a,'A'-'0'-10
.n      add a,'0'
        dec hl
        ld (hl),a
        push hl
        ld hl,(ia)
        ld a,h
        or l
        ld hl,(ia+2)
        or h
        or l
        pop hl
        jr nz,.d
.c      ld a,(hl)
        ld (de),a
        or a
        ret z
        inc hl
        inc de
        jr .c

;---- what is shown ----------------------------------------------------------------
; disptxt: a mistake, the number being typed, or the number
mkdisp: ld de,disptxt
        ld a,(err)
        or a
        jr z,.ne
        ld hl,e_div
        dec a
        jr z,.m
        ld hl,e_inv
        dec a
        jr z,.m
        ld hl,e_ovf
.m      call scopy
        jr .end
.ne     ld a,(mode)
        cp 2
        jp z,ifmt
        ld a,(entering)
        or a
        jr z,.val
        ld a,(entneg)
        or a
        jr z,.e1
        ld a,'-'
        ld (de),a
        inc de
.e1     ld a,(entlen)
        or a
        jr nz,.e2
        ld a,'0'
        ld (de),a
        inc de
        jr .end
.e2     ld b,a
        ld hl,ent
.e3     ld a,(hl)
        ld (de),a
        inc hl
        inc de
        cp 'e'
        jr nz,.e4
        ld a,(entxneg)
        or a
        ld a,'+'
        jr z,.e5
        ld a,'-'
.e5     ld (de),a
        inc de
.e4     djnz .e3
.end    xor a
        ld (de),a
        ret
.val    push de
        FLD cur
        pop de
        jp ffmt

; cur as text at DE
fmtcur: ld a,(mode)
        cp 2
        jp z,ifmt
        push de
        FLD cur
        pop de
        jp ffmt

; HL = the text of the number that an operation takes: what a function made of it, or its digits
opndtxt:
        ld a,(lbl)
        or a
        ld hl,lbl
        ret nz
        ld de,numtxt
        call fmtcur
        ld hl,numtxt
        ret

; the number into the calculation shown, unless a ) put it there already
tr_opnd:
        ld a,(opshown)
        or a
        jr z,.go
        xor a
        ld (opshown),a
        ld (lbl),a
        ret
.go     call opndtxt
        call tr_app
        xor a
        ld (lbl),a
        ret

; the text at HL to the end of the calculation shown (its start goes when there is no room)
tr_app: ld a,(hl)
        or a
        ret z
        push hl
        ld a,(trlen)
        cp 76
        jr c,.ok
        ld hl,trail+20
        ld de,trail
        ld bc,60
        ldir
        ld a,(trpos)
        sub 20
        jr nc,.tp
        xor a
.tp     ld (trpos),a
        ld a,(trlen)
        sub 20
        ld (trlen),a
.ok     ld e,a
        ld d,0
        ld hl,trail
        add hl,de
        pop de
        ld a,(de)
        ld (hl),a
        inc hl
        ld (hl),0
        ld hl,trlen
        inc (hl)
        ex de,hl
        inc hl
        jr tr_app

; HL = the name of the operation A
opname: ld hl,optab
        ld b,a
.l      ld a,(hl)
        or a
        jr z,.q
        inc hl
        cp b
        ret z
.s      ld a,(hl)
        inc hl
        or a
        jr nz,.s
        jr .l
.q      ld hl,s_q
        ret
optab:  db '+',"+",0,'-',"-",0,'*',"x",0,'/',"/",0,'m',"mod",0,'^',"^",0,'R',"yroot",0
        db '&',"AND",0,'|',"OR",0,'#',"XOR",0,'<',"Lsh",0,'>',"Rsh",0,0

; the calculation and its result into the history, the others one down
hadd:   ld hl,hist+(NHIST-1)*HENT-1
        ld de,hist+NHIST*HENT-1
        ld bc,(NHIST-1)*HENT
        lddr
        ld hl,trail
        call slen
        cp 37
        jr c,.fit
        sub 36
        ld e,a
        ld d,0
        add hl,de
.fit    ld de,hist
        ld b,36
.c      ld a,(hl)
        ld (de),a
        or a
        jr z,.r
        inc hl
        inc de
        djnz .c
        xor a
        ld (de),a
.r      call mkdisp
        ld de,hist+HLEN
        ld hl,s_res
        call scopy
        ld hl,disptxt
        ld b,30
.c2     ld a,(hl)
        ld (de),a
        or a
        ret z
        inc hl
        inc de
        djnz .c2
        xor a
        ld (de),a
        ret

;---- decimal numbers ----------------------------------------------------------------
nmov:   ld bc,NUM
        ldir
        ret
ldx:    ld de,fx
        jr nmov
ldy:    ld de,fy
        jr nmov
stx:    ld hl,fx
        jr nmov
xtoy:   ld hl,fx
        ld de,fy
        jr nmov

; the number at HL = 0
fclr:   ld b,NUM
zerob:  xor a
.z      ld (hl),a
        inc hl
        djnz .z
        ret

; HL = A with its sign, as 16 bits
sext:   ld l,a
        rlca
        sbc a,a
        ld h,a
        ret

; the mantissa of the number at HL a digit to the right (the last digit goes)
mshr:   ld de,NUM-1
        add hl,de
        ld d,h
        ld e,l
        dec hl
        ld bc,DIG-1
        lddr
        xor a
        ld (de),a
        ret
; and a digit to the left
mshl:   inc hl
        inc hl
        ld d,h
        ld e,l
        inc hl
        ld bc,DIG-1
        ldir
        xor a
        ld (de),a
        ret
; 14 digits ending at HL += those ending at DE: carry out of the first (HL then before it)
madd:   ld b,DIG
        or a
.l      ld a,(de)
        adc a,(hl)
        cp 10
        ccf
        jr nc,.s
        sub 10
        scf
.s      ld (hl),a
        dec hl
        dec de
        djnz .l
        ret
; and -= (the first not smaller than the second)
msub:   ld b,DIG
        or a
.l      ld a,(de)
        ld c,a
        ld a,(hl)
        sbc a,c
        jr nc,.s
        add a,10
        scf
.s      ld (hl),a
        dec hl
        dec de
        djnz .l
        ret
; 14 digits from HL against those from DE: carry when the first are less, Z when the same
mcmp:   ld b,DIG
.l      ld a,(de)
        ld c,a
        ld a,(hl)
        cp c
        ret nz
        inc hl
        inc de
        djnz .l
        ret
; the number at HL with its first digit not 0 (or all of it 0)
fnorm:  ld b,DIG
.l      inc hl
        inc hl
        ld a,(hl)
        dec hl
        dec hl
        or a
        ret nz
        push hl
        push bc
        call mshl
        pop bc
        pop hl
        inc hl
        dec (hl)
        dec hl
        djnz .l
        jp fclr
; 16 bytes at HL and at DE the same: Z
feq:    ld b,NUM
.l      ld a,(de)
        cp (hl)
        ret nz
        inc hl
        inc de
        djnz .l
        ret
; wa and wb change places (HL kept)
wswap:  push hl
        ld hl,wa
        ld de,wb
        ld b,NUM
.l      ld a,(de)
        ld c,(hl)
        ld (hl),a
        ld a,c
        ld (de),a
        inc hl
        inc de
        djnz .l
        pop hl
        ret

; fx's exponent = HL, kept in a byte: too large or too small stays so for fchk
setexp: bit 7,h
        jr nz,.neg
        ld a,h
        or a
        jr nz,.big
        ld a,l
        cp 121
        jr c,.st
.big    ld a,120
        jr .st
.neg    ld a,h
        inc a
        jr nz,.small
        ld a,l
        cp 136
        jr nc,.st
.small  ld a,136
.st     ld (fx+1),a
        ret

; fx after an operation: 0 is +0, an exponent over 99 a mistake, under -99 the number 0
fchk:   ld a,(fx+2)
        or a
        jr nz,.nz
        ld hl,fx
        jp fclr
.nz     ld a,(fx+1)
        cp 100
        ret c
        cp 157
        ret nc
        cp 128
        jr c,.ov
        ld hl,fx
        jp fclr
.ov     ld a,3
        ld (err),a
        ld a,99
        ld (fx+1),a
        ret

; fx -= fy, fx += fy (fy is kept)
fsub:   ld a,(fy)
        xor 1
        ld (fy),a
        call fadd
        ld a,(fy)
        xor 1
        ld (fy),a
        ret
fadd:   ld a,(fy+2)
        or a
        ret z
        ld a,(fx+2)
        or a
        jr nz,.go
        FMOV fx,fy
        ret
.go     FMOV wa,fx
        FMOV wb,fy
        ld a,(wa+1)
        call sext
        ex de,hl
        ld a,(wb+1)
        call sext
        ex de,hl
        or a
        sbc hl,de                       ; how many digits apart
        bit 7,h
        jr z,.ord
        call wswap                      ; wa is the one with the larger exponent
        ld a,h
        cpl
        ld h,a
        ld a,l
        cpl
        ld l,a
        inc hl
.ord    ld a,h
        or a
        jp nz,.done
        ld a,l
        cp DIG
        jp nc,.done                     ; (the small one does not reach)
        or a
        jr z,.al
        ld b,a
.sh     push bc
        ld hl,wb
        call mshr
        pop bc
        djnz .sh
.al     ld a,(wa)
        ld hl,wb
        cp (hl)
        jr nz,.diff
        ld hl,wa+NUM-1
        ld de,wb+NUM-1
        call madd
        jr nc,.done
        ld hl,wa
        call mshr
        ld a,1
        ld (wa+2),a
        ld hl,wa+1
        inc (hl)
        jr .done
.diff   ld hl,wa+2
        ld de,wb+2
        call mcmp
        jr nc,.sub
        call wswap
.sub    ld hl,wa+NUM-1
        ld de,wb+NUM-1
        call msub
        ld hl,wa
        call fnorm
.done   FMOV fx,wa
        jp fchk

; fx *= fy: fx's digits added into the product as many times as each digit of fy says
fmul:   ld a,(fx+2)
        or a
        ret z
        ld a,(fy+2)
        or a
        jr nz,.go
        ld hl,fx
        jp fclr
.go     ld hl,pbuf
        ld b,2*DIG
        call zerob
        ld c,DIG
.dig    ld hl,fy+1
        ld b,0
        add hl,bc
        ld a,(hl)
        or a
        jr z,.next
        ld b,a
.rep    push bc
        ld hl,pbuf+DIG-1
        ld b,0
        add hl,bc
        ld de,fx+NUM-1
        call madd
        jr nc,.nc
        inc (hl)
.nc     pop bc
        djnz .rep
.next   dec c
        jr nz,.dig
        ld a,(fx+1)
        call sext
        ex de,hl
        ld a,(fy+1)
        call sext
        add hl,de
        ld a,(pbuf)
        or a
        ld de,pbuf+1
        jp z,mdtail
        inc hl
        dec de
; the end of a product or a quotient: HL the exponent, DE its 14 digits
mdtail: push de
        call setexp
        pop hl
        ld de,fx+2
        ld bc,DIG
        ldir
        ld a,(fy)
        ld hl,fx
        xor (hl)
        ld (hl),a
        jp fchk

; fx /= fy: a digit of the quotient is how many times the divisor comes off the remainder
fdiv:   ld a,(fy+2)
        or a
        jr nz,.go
        ld a,1
        ld (err),a
        ret
.go     ld a,(fx+2)
        or a
        ret z
        xor a
        ld (rbuf),a
        ld (dbuf),a
        ld hl,fx+2
        ld de,rbuf+1
        ld bc,DIG
        ldir
        ld hl,fy+2
        ld de,dbuf+1
        ld bc,DIG
        ldir
        ld hl,qbuf
        ld a,DIG+1
.q      ld (cnt),a
        push hl
        ld c,0                          ; this digit
.try    ld hl,rbuf
        ld de,dbuf
        ld b,DIG+1
.cmp    ld a,(de)
        cp (hl)
        jr c,.ge
        jr nz,.lt
        inc hl
        inc de
        djnz .cmp
.ge     push bc
        ld hl,rbuf+DIG
        ld de,dbuf+DIG
        ld b,DIG+1
        or a
.sb     ld a,(de)
        ld c,a
        ld a,(hl)
        sbc a,c
        jr nc,.s2
        add a,10
        scf
.s2     ld (hl),a
        dec hl
        dec de
        djnz .sb
        pop bc
        inc c
        jr .try
.lt     pop hl
        ld (hl),c
        inc hl
        push hl
        ld hl,rbuf+1
        ld de,rbuf
        ld bc,DIG
        ldir
        xor a
        ld (de),a
        pop hl
        ld a,(cnt)
        dec a
        jr nz,.q
        ld a,(fx+1)
        call sext
        ex de,hl
        ld a,(fy+1)
        call sext
        ex de,hl
        or a
        sbc hl,de
        ld a,(qbuf)
        or a
        ld de,qbuf
        jp nz,mdtail
        dec hl
        inc de
        jp mdtail

; fx = its whole part
fint:   ld a,(fx+2)
        or a
        ret z
        ld a,(fx+1)
        bit 7,a
        jr z,.pos
        ld hl,fx
        jp fclr
.pos    cp DIG-1
        ret nc
        ld c,a
        ld b,0
        ld hl,fx+3
        add hl,bc
        ld a,DIG-1
        sub c
        ld b,a
        jp zerob
; fx = the nearest whole number
fround: FLDY c_half
        ld a,(fx)
        ld (fy),a
        call fadd
        jr fint

; fx = HL, a number without a sign; = A; = A with its sign
fseti:  push hl
        ld hl,fx
        call fclr
        pop hl
        ld a,h
        or l
        ret z
        ld de,fx+2
        ld bc,-10000
        call .d
        ld bc,-1000
        call .d
        ld bc,-100
        call .d
        ld bc,-10
        call .d
        ld a,l
        ld (de),a
        ld a,4
        ld (fx+1),a
        ld hl,fx
        jp fnorm
.d      xor a
.dl     add hl,bc
        jr nc,.dd
        inc a
        jr .dl
.dd     sbc hl,bc
        ld (de),a
        inc de
        ret
fseta:  ld l,a
        ld h,0
        jr fseti
fsetsa: or a
        jp p,fseta
        neg
        call fseta
        ld a,1
        ld (fx),a
        ret

; fx /= A, fx *= A, fx /= HL
fdiva:  ld l,a
        ld h,0
fdivhl: push hl
        FST t_x
        pop hl
        call fseti
        call xtoy
        FLD t_x
        jp fdiv
fmula:  push af
        FST t_x
        pop af
        call fseta
        call xtoy
        FLD t_x
        jp fmul

; ia = fx's whole part, with its sign; carry when 32 bits do not hold it
ftoi:   ld hl,0
        ld (ia),hl
        ld (ia+2),hl
        ld a,(fx+2)
        or a
        ret z
        ld a,(fx+1)
        bit 7,a
        jr z,.p
        or a
        ret
.p      cp 10
        ccf
        ret c
        cp 9
        jr nz,.cv
        push af
        ld hl,c_imax
        ld de,fx+2
        ld b,10
.c      ld a,(de)
        ld c,a
        ld a,(hl)
        cp c
        jr c,.ovp
        jr nz,.okp
        inc hl
        inc de
        djnz .c
.okp    pop af
        jr .cv
.ovp    pop af
        scf
        ret
.cv     inc a
        ld b,a
        ld hl,fx+2
.l      push hl
        push bc
        call imul10
        pop bc
        pop hl
        ld a,(hl)
        inc hl
        push hl
        push bc
        call iadda
        pop bc
        pop hl
        djnz .l
        ld a,(fx)
        or a
        ret z
        ld hl,ia
        call ineg
        or a
        ret
c_imax: db 2,1,4,7,4,8,3,6,4,7

; fx = ia, a whole number with a sign
itof:   ld hl,fx
        call fclr
        ld a,(ia+3)
        rla
        jr nc,.pos
        ld hl,ia
        call ineg
        ld a,1
        ld (fx),a
.pos    ld hl,fx+2+9
        ld b,10
.l      push hl
        push bc
        ld c,10
        call idivs
        pop bc
        pop hl
        ld (hl),a
        dec hl
        djnz .l
        ld a,9
        ld (fx+1),a
        ld hl,fx
        jp fnorm

; fx as text at DE, 12 digits of it, rounded: 1234.5, 0.00012, 1.5e+20. DE at its 0
ffmt:   ld a,(fx+2)
        or a
        jr nz,.nz
        ld a,'0'
        ld (de),a
        inc de
        xor a
        ld (de),a
        ret
.nz     push de
        FMOV wa,fx
        ld a,(wa+2+12)
        cp 5
        jr c,.rd
        ld hl,wa+2+11
        ld b,12
.inc    inc (hl)
        ld a,(hl)
        cp 10
        jr c,.rd
        ld (hl),0
        dec hl
        djnz .inc
        ld a,1
        ld (wa+2),a
        ld hl,wa+1
        inc (hl)
.rd     ld hl,wa+2+11                   ; how many digits without the zeroes at the end
        ld b,12
.tz     ld a,(hl)
        or a
        jr nz,.gn
        dec hl
        djnz .tz
        ld b,1
.gn     ld a,b
        ld (fm_n),a
        pop de
        ld a,(wa)
        or a
        jr z,.pos
        ld a,'-'
        ld (de),a
        inc de
.pos    ld hl,wa+2
        ld a,(wa+1)
        bit 7,a
        jr nz,.neg
        cp 12
        jr nc,.sci
        inc a
        ld c,a
        ld b,a
        call .emit
        ld a,(fm_n)
        sub c
        jr z,.end
        jr c,.end
        ld b,a
        ld a,'.'
        ld (de),a
        inc de
        call .emit
.end    xor a
        ld (de),a
        ret
.neg    cp 247
        jr c,.sci
        neg
        ld b,a
        ld a,'0'
        ld (de),a
        inc de
        ld a,'.'
        ld (de),a
        inc de
        jr .zt
.zl     ld a,'0'
        ld (de),a
        inc de
.zt     djnz .zl
        ld a,(fm_n)
        ld b,a
        call .emit
        jr .end
.sci    ld b,1
        call .emit
        ld a,(fm_n)
        dec a
        jr z,.se
        ld b,a
        ld a,'.'
        ld (de),a
        inc de
        call .emit
.se     ld a,'e'
        ld (de),a
        inc de
        ld a,(wa+1)
        ld c,'+'
        bit 7,a
        jr z,.sp
        neg
        ld c,'-'
.sp     push af
        ld a,c
        ld (de),a
        inc de
        pop af
        ld c,0
.h      cp 100
        jr c,.t
        sub 100
        inc c
        jr .h
.t      push af
        ld a,c
        or a
        jr z,.t2
        add a,'0'
        ld (de),a
        inc de
.t2     pop af
        ld b,0
.tl     cp 10
        jr c,.u
        sub 10
        inc b
        jr .tl
.u      push af
        ld a,b
        or c
        jr z,.u2
        ld a,b
        add a,'0'
        ld (de),a
        inc de
.u2     pop af
        add a,'0'
        ld (de),a
        inc de
        jr .end
.emit   ld a,(hl)
        add a,'0'
        ld (de),a
        inc hl
        inc de
        djnz .emit
        ret

; fx = the number typed: ent, with its signs apart
fparse: ld hl,fx
        call fclr
        ld a,(entlen)
        or a
        ret z
        ld b,a
        ld hl,ent
        ld c,0                          ; the digits before the point, less the zeroes after it
        ld de,fx+2
        xor a
        ld (ps_st),a
        ld (ps_pt),a
        ld (ps_ee),a
        ld (ps_nd),a
.l      ld a,(hl)
        inc hl
        cp '.'
        jr nz,.np
        ld a,1
        ld (ps_pt),a
        jr .nx
.np     cp 'e'
        jr z,.ee
        sub '0'
        jr nz,.nzd
        ld a,(ps_st)                    ; a 0 before the first digit: it only moves the point
        or a
        jr nz,.zst
        ld a,(ps_pt)
        or a
        jr z,.nx
        dec c
        jr .nx
.zst    xor a
.nzd    push af
        ld a,1
        ld (ps_st),a
        ld a,(ps_nd)
        cp DIG
        jr nc,.full
        inc a
        ld (ps_nd),a
        pop af
        ld (de),a
        inc de
        jr .cnt
.full   pop af
.cnt    ld a,(ps_pt)
        or a
        jr nz,.nx
        inc c
.nx     djnz .l
        jr .fin
.ee     dec b
        jr z,.fin
        xor a
.el     push bc
        ld c,a
        add a,a
        add a,a
        add a,c
        add a,a
        ld c,a
        ld a,(hl)
        inc hl
        sub '0'
        add a,c
        pop bc
        djnz .el
        ld (ps_ee),a
.fin    ld a,(ps_st)
        or a
        ret z
        ld a,c
        dec a
        call sext
        ld a,(ps_ee)
        ld e,a
        ld d,0
        ld a,(entxneg)
        or a
        jr z,.pe
        or a
        sbc hl,de
        jr .se
.pe     add hl,de
.se     call setexp
        ld a,(entneg)
        ld (fx),a
        jp fchk

;---- functions ------------------------------------------------------------------------
; a term of a series, in fx, into the sum t_s: carry when it no longer changes it
addterm:
        ld a,(fx+2)
        or a
        scf
        ret z
        ld a,(t_s+2)
        or a
        jr z,.add
        ld a,(t_s+1)
        ld b,a
        ld a,(fx+1)
        sub b
        add a,15
        rla
        ret c
.add    FLDY t_s
        call fadd
        FST t_s
        or a
        ret

; the square root: Newton's steps from a first guess, on the number with its exponent halved
fsqrt:  ld a,(fx+2)
        or a
        ret z
        ld a,(fx)
        or a
        jr z,.ok
        ld a,2
        ld (err),a
        ret
.ok     ld a,(fx+1)
        ld c,0
        bit 0,a
        jr z,.even
        dec a
        inc c
.even   sra a
        ld (q_e),a
        ld a,c
        ld (fx+1),a
        FST q_m
        FLD c_two
        ld a,(q_m+1)
        or a
        jr z,.g
        ld a,6
        ld (fx+2),a
.g      ld b,8
.it     push bc
        FST q_g
        call xtoy
        FLD q_m
        call fdiv
        FLDY q_g
        call fadd
        FLDY c_half
        call fmul
        pop bc
        djnz .it
        ld a,(q_e)
        ld hl,fx+1
        add a,(hl)
        ld (hl),a
        ret

; e^x: x = k ln 10 + r; the series of e^(r/4), squared twice; the exponent goes up by k
fexp:   ld a,(fx+2)
        or a
        jr nz,.go
        FLD c_one
        ret
.go     ld a,(fx+1)
        bit 7,a
        jr nz,.small
        cp 3
        jr c,.small
        ld a,(fx)                       ; 1000 and more: too large, or 0
        or a
        jr z,.ov
.zero   ld hl,fx
        jp fclr
.ov     ld a,3
        ld (err),a
        ret
.small  FST t_a
        FLDY c_ln10
        call fdiv
        call fround
        call ftoi
        ld hl,(ia)
        ld a,h
        or a
        jr z,.kp
        bit 7,a
        jr z,.ov
        inc a
        jr nz,.zero
        ld a,l
        cp 136
        jr c,.zero
        jr .k
.kp     ld a,l
        cp 121
        jr nc,.ov
.k      ld (t_k),a
        FLDY c_ln10
        call fmul
        call xtoy
        FLD t_a
        call fsub
        FLDY c_qtr
        call fmul
        FST t_r
        FLD c_one
        FST t_s
        FST t_t
        ld a,1
        ld (t_n),a
.loop   FLD t_t
        FLDY t_r
        call fmul
        ld a,(t_n)
        call fdiva
        FST t_t
        call addterm
        jr c,.sum
        ld hl,t_n
        inc (hl)
        ld a,(hl)
        cp 40
        jr c,.loop
.sum    FLD t_s
        call xtoy
        call fmul
        call xtoy
        call fmul
        ld a,(fx+1)
        call sext
        ex de,hl
        ld a,(t_k)
        call sext
        add hl,de
        call setexp
        jp fchk

; ln x: x = m 10^e; m halved until it is near 1; ln m = 2 (z + z^3/3 + ...), z = (m-1)/(m+1)
fln:    ld a,(fx+2)
        or a
        jr z,.bad
        ld a,(fx)
        or a
        jr z,.ok
.bad    ld a,2
        ld (err),a
        ret
.ok     ld a,(fx+1)
        ld (t_k),a
        xor a
        ld (fx+1),a
        ld (t_n2),a
.red    ld a,(fx+1)
        or a
        jr nz,.m
        ld hl,c_1p4+2
        ld de,fx+2
        call mcmp
        jr nc,.m
        FLDY c_half
        call fmul
        ld hl,t_n2
        inc (hl)
        jr .red
.m      FST t_a
        FLDY c_one
        call fadd
        FST t_b
        FLD t_a
        FLDY c_one
        call fsub
        FLDY t_b
        call fdiv
        FST t_r
        FST t_s
        FST t_t
        call xtoy
        call fmul
        FST t_r2
        ld a,3
        ld (t_n),a
.loop   FLD t_t
        FLDY t_r2
        call fmul
        FST t_t
        ld a,(t_n)
        call fdiva
        call addterm
        jr c,.end
        ld hl,t_n
        inc (hl)
        inc (hl)
        ld a,(hl)
        cp 60
        jr c,.loop
.end    FLD t_s
        call xtoy
        call fadd
        FST t_s
        ld a,(t_n2)
        call fseta
        FLDY c_ln2
        call fmul
        FLDY t_s
        call fadd
        FST t_s
        ld a,(t_k)
        call fsetsa
        FLDY c_ln10
        call fmul
        FLDY t_s
        jp fadd

; x^y, fx to the power fy: a whole y by squaring, the rest e^(y ln x)
fpow:   FST p_x
        FMOV p_y,fy
        FLD p_y
        call fint
        ld hl,fx
        ld de,p_y
        call feq
        jp nz,.gen
        call ftoi
        jp c,.gen
        ld a,(p_y)
        or a
        jr z,.abs
        ld hl,ia
        call ineg
.abs    ld hl,(ia+2)
        ld a,h
        or l
        jp nz,.gen
        ld hl,(ia)
        ld a,h
        cp 8
        jp nc,.gen
        ld (p_n),hl
        FLD c_one
        FST p_r
.sq     ld hl,(p_n)
        ld a,h
        or l
        jr z,.done
        srl h
        rr l
        ld (p_n),hl
        jr nc,.nomul
        FLD p_r
        FLDY p_x
        call fmul
        FST p_r
.nomul  ld hl,(p_n)
        ld a,h
        or l
        jr z,.done
        FLD p_x
        call xtoy
        call fmul
        FST p_x
        ld a,(err)
        or a
        jr z,.sq
        ret
.done   FLD p_r
        ld a,(p_y)
        or a
        ret z
        call xtoy
        FLD c_one
        jp fdiv
.gen    FLD p_x
        ld a,(fx+2)
        or a
        jr nz,.nz
        ld a,(p_y)                      ; 0 to a power: 0, but not to a negative one
        or a
        ret z
.bad    ld a,2
        ld (err),a
        ret
.nz     ld a,(fx)
        or a
        jr nz,.bad
        call fln
        FLDY p_y
        call fmul
        jp fexp

; n!: n whole, 0 to 69
ffact:  FST p_x
        call fint
        ld hl,fx
        ld de,p_x
        call feq
        jr nz,.bad
        ld a,(fx)
        or a
        jr nz,.bad
        call ftoi
        jr c,.ov
        ld hl,(ia+2)
        ld a,h
        or l
        jr nz,.ov
        ld hl,(ia)
        ld a,h
        or a
        jr nz,.ov
        ld a,l
        cp 70
        jr nc,.ov
        ld (p_n),a
        FLD c_one
        ld a,(p_n)
        cp 2
        ret c
.l      ld a,(p_n)
        call fmula
        ld hl,p_n
        dec (hl)
        ld a,(hl)
        cp 1
        jr nz,.l
        ret
.bad    ld a,2
        ld (err),a
        ret
.ov     ld a,3
        ld (err),a
        ret

; an angle in fx, in the unit chosen: t_q = the nearest quarter turn, t_r = what is left of
; it, in radians (in degrees and grads the quarters come off exactly: sin 180 is 0)
treduce:
        FST t_a
        call quarter
        push hl
        call ldy
        call fdiv
        call fround
        call ftoi
        pop hl
        jr nc,.ok
        ld a,2
        ld (err),a
        ld hl,fx
        call fclr
        xor a
        ld (t_q),a
        jr .rad
.ok     ld a,(ia)
        ld (t_q),a
        call ldy
        call fmul
        call xtoy
        FLD t_a
        call fsub
        ld a,(angle)
        cp 1
        jr z,.rad
        ld hl,c_d2r
        or a
        jr z,.cv
        ld hl,c_g2r
.cv     call ldy
        call fmul
.rad    FST t_r
        ret
; HL = a quarter turn in the unit chosen
quarter:
        ld a,(angle)
        ld hl,c_90
        or a
        ret z
        ld hl,c_pih
        dec a
        ret z
        ld hl,c_100
        ret
; fx = radians as an angle in the unit chosen
fromrad:
        ld a,(angle)
        cp 1
        ret z
        ld hl,c_r2d
        or a
        jr z,.cv
        ld hl,c_r2g
.cv     call ldy
        jp fmul

; the series of t_r: A = 0 its sine, 1 its cosine, 2 and 3 those with the other sign
tser:   ld (t_k),a
        FLD t_r
        call xtoy
        call fmul
        FST t_r2
        ld a,(t_k)
        rra
        jr c,.cos
        FLD t_r
        ld a,2
        jr .st
.cos    FLD c_one
        ld a,1
.st     ld (t_n),a
        FST t_s
        FST t_t
.loop   FLD t_t
        ld a,(fx+2)
        or a
        jr z,.end
        FLDY t_r2
        call fmul
        ld a,(t_n)                      ; / n (n + 1)
        ld b,a
        inc a
        ld e,a
        ld d,0
        ld hl,0
.mu     add hl,de
        djnz .mu
        call fdivhl
        ld a,(fx+2)
        or a
        jr z,.end
        ld a,(fx)
        xor 1
        ld (fx),a
        FST t_t
        call addterm
        jr c,.end
        ld hl,t_n
        inc (hl)
        inc (hl)
        ld a,(hl)
        cp 40
        jr c,.loop
.end    FLD t_s
        ld a,(t_k)
        and 2
        ret z
        ld a,(fx+2)
        or a
        ret z
        ld a,(fx)
        xor 1
        ld (fx),a
        ret
fsin:   call treduce
        ld a,(t_q)
        and 3
        jp tser
fcos:   call treduce
        ld a,(t_q)
        inc a
        and 3
        jp tser
ftan:   call treduce
        ld a,(t_q)
        and 3
        call tser
        FST t_b
        ld a,(t_q)
        inc a
        and 3
        call tser
        ld a,(fx+2)
        or a
        jr nz,.d
        ld a,2
        ld (err),a
        ret
.d      call xtoy
        FLD t_b
        jp fdiv

; atan x in radians: 1/x when x is 1 or more, the angle halved twice, then x - x^3/3 + ...
fatanr: ld a,(fx)
        ld (t_sg),a
        xor a
        ld (fx),a
        ld (t_iv),a
        ld a,(fx+2)
        or a
        ret z
        ld a,(fx+1)
        bit 7,a
        jr nz,.small
        ld a,1
        ld (t_iv),a
        call xtoy
        FLD c_one
        call fdiv
.small  ld b,2
.half   push bc
        FST t_a
        call xtoy
        call fmul
        FLDY c_one
        call fadd
        call fsqrt
        FLDY c_one
        call fadd
        call xtoy
        FLD t_a
        call fdiv
        pop bc
        djnz .half
        FST t_r
        FST t_s
        FST t_t
        call xtoy
        call fmul
        FST t_r2
        ld a,3
        ld (t_n),a
.loop   FLD t_t
        ld a,(fx+2)
        or a
        jr z,.end
        FLDY t_r2
        call fmul
        ld a,(fx+2)
        or a
        jr z,.end
        ld a,(fx)
        xor 1
        ld (fx),a
        FST t_t
        ld a,(t_n)
        call fdiva
        call addterm
        jr c,.end
        ld hl,t_n
        inc (hl)
        inc (hl)
        ld a,(hl)
        cp 80
        jr c,.loop
.end    FLD t_s
        ld a,4
        call fmula
        ld a,(t_iv)
        or a
        jr z,.sg
        call xtoy
        FLD c_pih
        call fsub
.sg     ld a,(fx+2)
        or a
        ret z
        ld a,(t_sg)
        ld (fx),a
        ret

; asin x in radians: atan(x / sqrt(1 - x^2))
fasinr: ld a,(fx+2)
        or a
        ret z
        ld a,(fx+1)
        bit 7,a
        jr nz,.in
        or a
        jr nz,.bad
        ld hl,fx+2
        ld de,c_one+2
        call mcmp
        jr nz,.bad
        ld a,(fx)                       ; 1 or -1: a quarter turn
        push af
        FLD c_pih
        pop af
        ld (fx),a
        ret
.in     FST t_b
        call xtoy
        call fmul
        call xtoy
        FLD c_one
        call fsub
        call fsqrt
        call xtoy
        FLD t_b
        call fdiv
        jp fatanr
.bad    ld a,2
        ld (err),a
        ret

;---- texts and tables -------------------------------------------------------------------
m_win:  db 'W',20,0,6,0,38,137,"Calculator",0
m_wine:
m_menu: db "Calculator|Standard|Scientific|Programmer|History|Quit",0
m_menue:
m_modes: db "GJP"
m_none: db "calculator: no desktop runs (startx); calculator -e KEYS works on the console",0
s_std:  db "Standard",0
s_sci:  db "Scientific",0
s_prg:  db "Programmer",0
s_deg:  db "  DEG",0
s_rad:  db "  RAD",0
s_grad: db "  GRAD",0
s_inv:  db "  INV",0
s_hyp:  db "  HYP",0
s_hex:  db "  HEX",0
s_dec:  db "  DEC",0
s_oct:  db "  OCT",0
s_bin:  db "  BIN",0
s_mem:  db "  M",0
s_hist: db "History: a key or a click, back",0
s_none: db 0
s_sp:   db " ",0
s_eq:   db " =",0
s_open: db "(",0
s_close: db ")",0
s_res:  db "  = ",0
s_q:    db "?",0
s_pi:   db "pi",0
s_e:    db "e",0
e_div:  db "Cannot divide by zero",0
e_inv:  db "Invalid input",0
e_ovf:  db "Overflow",0
n_sqr:  db "sqr",0
n_cube: db "cube",0
n_sqrt: db "sqrt",0
n_cbrt: db "cbrt",0
n_recip: db "1/",0
n_abs:  db "abs",0
n_fact: db "fact",0
n_int:  db "int",0
n_frac: db "frac",0
n_ln:   db "ln",0
n_exp:  db "e^",0
n_log:  db "log",0
n_p10:  db "10^",0
n_sin:  db "sin",0
n_cos:  db "cos",0
n_tan:  db "tan",0
n_asin: db "asin",0
n_acos: db "acos",0
n_atan: db "atan",0
n_sinh: db "sinh",0
n_cosh: db "cosh",0
n_tanh: db "tanh",0
n_asinh: db "asinh",0
n_acosh: db "acosh",0
n_atanh: db "atanh",0
n_neg:  db "negate",0

; the keys: 8 rows of 6; 5 characters and the code (a key of the keyboard does the same)
lay_std:
        db " MC  ",92," MR  ",']'," M+  ",'{'," M-  ",'}'," MS  ",'[',"     ",0
        db "  %  ",'%'," CE  ",'z',"  C  ",'Z'," <-  ",127,"  /  ",'/',"     ",0
        db " 1/x ",'r'," x^2 ",'x',"sqrt ",'q'," +/- ",'_',"  x  ",'*',"     ",0
        db "  7  ",'7',"  8  ",'8',"  9  ",'9',"  -  ",'-',"     ",0,"     ",0
        db "  4  ",'4',"  5  ",'5',"  6  ",'6',"  +  ",'+',"     ",0,"     ",0
        db "  1  ",'1',"  2  ",'2',"  3  ",'3',"  =  ",'=',"     ",0,"     ",0
        db "  0  ",'0',"  .  ",'.',"     ",0,"     ",0,"     ",0,"     ",0
        db "     ",0,"     ",0,"     ",0,"     ",0,"     ",0,"     ",0
lay_sci:
        db " MC  ",92," MR  ",']'," M+  ",'{'," M-  ",'}'," MS  ",'[',"angle",'d'
        db " sin ",'s'," cos ",'c'," tan ",'t',"  ln ",'n'," log ",'l'," inv ",'i'
        db " x^2 ",'x'," x^y ",'^',"sqrt ",'q'," 1/x ",'r',"  n! ",'!'," hyp ",'j'
        db "  (  ",'(',"  )  ",')'," mod ",'m'," CE  ",'z',"  C  ",'Z'," <-  ",127
        db "  7  ",'7',"  8  ",'8',"  9  ",'9',"  /  ",'/',"  %  ",'%',"  pi ",'p'
        db "  4  ",'4',"  5  ",'5',"  6  ",'6',"  x  ",'*',"  EE ",'e',"  e  ",'k'
        db "  1  ",'1',"  2  ",'2',"  3  ",'3',"  -  ",'-'," +/- ",'_'," abs ",'a'
        db "  0  ",'0',"  .  ",'.',"  =  ",'=',"  +  ",'+'," int ",'I',"frac ",'F'
lay_prg:
        db " HEX ",'h'," DEC ",'w'," OCT ",'o'," BIN ",'y',"     ",0,"     ",0
        db "  A  ",'A',"  B  ",'B',"  C  ",'C',"  D  ",'D',"  E  ",'E',"  F  ",'F'
        db " AND ",'&',"  OR ",'|'," XOR ",'#'," NOT ",'~'," Lsh ",'<'," Rsh ",'>'
        db "  (  ",'(',"  )  ",')'," mod ",'m'," CE  ",'z',"  C  ",'Z'," <-  ",127
        db "  7  ",'7',"  8  ",'8',"  9  ",'9',"  /  ",'/',"     ",0,"     ",0
        db "  4  ",'4',"  5  ",'5',"  6  ",'6',"  x  ",'*',"     ",0,"     ",0
        db "  1  ",'1',"  2  ",'2',"  3  ",'3',"  -  ",'-',"     ",0,"     ",0
        db "  0  ",'0'," +/- ",'_',"  =  ",'=',"  +  ",'+',"     ",0,"     ",0

; the constants: sign, exponent, 14 digits
c_one:  db 0,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0
c_two:  db 0,0,2,0,0,0,0,0,0,0,0,0,0,0,0,0
c_ten:  db 0,1,1,0,0,0,0,0,0,0,0,0,0,0,0,0
c_half: db 0,255,5,0,0,0,0,0,0,0,0,0,0,0,0,0
c_qtr:  db 0,255,2,5,0,0,0,0,0,0,0,0,0,0,0,0
c_1p4:  db 0,0,1,4,0,0,0,0,0,0,0,0,0,0,0,0
c_90:   db 0,1,9,0,0,0,0,0,0,0,0,0,0,0,0,0
c_100:  db 0,2,1,0,0,0,0,0,0,0,0,0,0,0,0,0
c_pi:   db 0,0,3,1,4,1,5,9,2,6,5,3,5,8,9,8
c_pih:  db 0,0,1,5,7,0,7,9,6,3,2,6,7,9,4,9
c_e:    db 0,0,2,7,1,8,2,8,1,8,2,8,4,5,9,0
c_ln10: db 0,0,2,3,0,2,5,8,5,0,9,2,9,9,4,0
c_ln2:  db 0,255,6,9,3,1,4,7,1,8,0,5,5,9,9,5
c_d2r:  db 0,254,1,7,4,5,3,2,9,2,5,1,9,9,4,3
c_g2r:  db 0,254,1,5,7,0,7,9,6,3,2,6,7,9,4,9
c_r2d:  db 0,1,5,7,2,9,5,7,7,9,5,1,3,0,8,2
c_r2g:  db 0,1,6,3,6,6,1,9,7,7,2,3,6,7,5,8

;---- what changes -------------------------------------------------------------------------
base:   db 16                           ; the programmer's
mode:   db 0                            ; 0 standard, 1 scientific, 2 programmer
angle:  db 0                            ; 0 degrees, 1 radians, 2 grads
inv:    db 0
hyp:    db 0
guion:  db 0                            ; 1: there is a window
win:    db 0
hview:  db 0                            ; 1: the history is shown where the keys are
err:    db 0                            ; 1 division by 0, 2 not a number for this, 3 too large
key:    db 0
op:     db 0
aop:    db 0
cnt:    db 0
entering: db 0                          ; a number is being typed: ent, entlen
entlen: db 0
entdig: db 0                            ; its digits
entpt:  db 0                            ; it has a point
entexp: db 0                            ; 1 + the digits of its exponent (0: no EE)
entneg: db 0
entxneg: db 0
lastwasop: db 0                         ; the last key was an operation
opshown: db 0                           ; the number is in the calculation shown already
trdone: db 0                            ; the calculation shown ended with =
trlen:  db 0
trpos:  db 0                            ; where the last operation's name starts in it
nstk:   db 0
lastop: db 0                            ; for = again
memset: db 0
fm_n:   db 0
ps_st:  db 0
ps_pt:  db 0
ps_ee:  db 0
ps_nd:  db 0
t_k:    db 0
t_n:    db 0
t_n2:   db 0
t_q:    db 0
t_sg:   db 0
t_iv:   db 0
q_e:    db 0
sg_a:   db 0
sg_b:   db 0
p_n:    dw 0
ia:     ds 4
ib:     ds 4
ir:     ds 4
ent:    ds 32
cur:    ds NUM                          ; the number shown (the programmer's: 4 bytes of it)
mem:    ds NUM
lastarg: ds NUM
fx:     ds NUM
fy:     ds NUM
wa:     ds NUM
wb:     ds NUM
t_x:    ds NUM
t_a:    ds NUM
t_b:    ds NUM
t_r:    ds NUM
t_r2:   ds NUM
t_s:    ds NUM
t_t:    ds NUM
q_m:    ds NUM
q_g:    ds NUM
h_a:    ds NUM
h_b:    ds NUM
h_c:    ds NUM
p_x:    ds NUM
p_y:    ds NUM
p_r:    ds NUM
pbuf:   ds 2*DIG
rbuf:   ds DIG+1
dbuf:   ds DIG+1
qbuf:   ds DIG+1
stk:    ds MAXSTK*SENT
trail:  ds 82
lbl:    ds 48
tmpl:   ds 64
numtxt: ds 48
disptxt: ds 48
line:   ds 40
stat:   ds 48
msg:    ds 64
evb:    ds 68
hist:   ds NHIST*HENT

        include "libc.asm"
