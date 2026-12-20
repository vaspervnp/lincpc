;=============================================================================
; LinCPC - keyboard matrix scan, key translation, hot keys, SYMBiFACE II
; PS/2 mouse polling (LOW)
;
; The 50 Hz interrupt scans the 10x8 matrix and queues (key, modifiers)
; events. The bottom half translates them, handles the console/desktop hot
; keys and feeds the line discipline of the terminal that has the focus.
;=============================================================================

K_UP            equ #80
K_DOWN          equ #81
K_LEFT          equ #82
K_RIGHT         equ #83
K_CLR           equ #84
K_F0            equ #90         ; #90-#99 = f0-f9
K_FDOT          equ #9A
KEY_CAPS        equ 70          ; matrix line 8, bit 6

MOD_SHIFT       equ 0
MOD_CTRL        equ 1
MOD_COPY        equ 2           ; COPY acts as the Alt / Super key

REP_DELAY       equ 22
REP_RATE        equ 2

; kbd_scan - interrupt context. Uses AF, BC, DE, HL (saved by the handler).
kbd_scan:
        ld hl,kbd_new
        ld bc,#F782
        out (c),c
        ld bc,#F40E
        ld e,b
        out (c),c
        ld bc,#F6C0
        ld d,b
        out (c),c
        xor a
        out (c),a
        ld bc,#F792
        out (c),c
        ld a,#40
        ld c,#4A
.scan   ld b,d
        out (c),a
        ld b,e
        ini
        inc a
        cp c
        jr c,.scan
        ld bc,#F782
        out (c),c
        ; ---- modifier snapshot (matrix bits are active low)
        ld b,0
        ld a,(kbd_new+2)
        bit 5,a
        jr nz,.ns
        set MOD_SHIFT,b
.ns     bit 7,a
        jr nz,.nc
        set MOD_CTRL,b
.nc     ld a,(kbd_new+1)
        bit 1,a
        jr nz,.ncp
        set MOD_COPY,b
.ncp    ld a,b
        ld (kbd_mods),a
        ; ---- edges: bits that went from 1 (up) to 0 (down)
        ld hl,kbd_new
        ld de,kbd_old
        ld c,0                          ; key number of bit 0 of this line
.line   ld a,(de)
        xor (hl)
        jr z,.same
        ld b,a                          ; changed bits
        ld a,(hl)
        ld (de),a
        cpl
        and b                           ; newly pressed
        jr z,.same
        ld b,a
        push hl                         ; (for GFX_KEYS: a key that was down for less
        ld hl,kbd_hit-kbd_old           ; than a game's turn still counts)
        add hl,de
        or (hl)
        ld (hl),a
        pop hl
        ld a,b
        push hl
        push de
        ld e,a
        ld d,c
        ld b,8
.bit    srl e
        jr nc,.nb
        push bc
        push de
        ld a,d
        ld (kbd_rep),a
        ld a,REP_DELAY
        ld (kbd_rcnt),a
        ld a,d
        call kev_put
        pop de
        pop bc
.nb     inc d
        djnz .bit
        pop de
        pop hl
.same   inc hl
        inc de
        ld a,c
        add a,8
        ld c,a
        cp 80
        jr c,.line
        ; ---- auto repeat of the last key while it stays down
        ld a,(kbd_rep)
        cp #FF
        ret z
        ld c,a
        srl a
        srl a
        srl a
        ld e,a
        ld d,0
        ld hl,kbd_new
        add hl,de
        ld a,c
        and 7
        ld b,a
        ld a,(hl)
        inc b
.sh     rrca
        djnz .sh
        jr c,.up                        ; released
        ld hl,kbd_rcnt
        dec (hl)
        ret nz
        ld (hl),REP_RATE
        ld a,c
        jr kev_put
.up     ld a,#FF
        ld (kbd_rep),a
        ret

; kev_put - queue key A with the current modifiers
kev_put:
        ld c,a
        ld a,(kev_head)
        ld e,a
        add a,2
        and 31
        ld hl,kev_tail
        cp (hl)
        ret z                           ; ring full
        ld b,a
        ld d,0
        ld hl,kev_buf
        add hl,de
        ld (hl),c
        inc hl
        ld a,(kbd_mods)
        ld (hl),a
        ld a,b
        ld (kev_head),a
        ret

; mouse_poll - interrupt context. SYMBiFACE II PS/2 mouse at #FD10:
;   01xxxxxx X movement, 10xxxxxx Y movement (up positive),
;   110xxxxx buttons, 111xxxxx wheel, 0 = no more data
mouse_poll:
        ld d,8
.loop   ld bc,#FD10
        in a,(c)
        or a
        ret z
        ld e,a
        and #C0
        cp #40
        jr z,.x
        cp #80
        jr z,.y
        bit 5,e
        jr nz,.next                     ; wheel: ignored
        ld a,e
        and 7
        ld (mouse_btn),a
        jr .evt
.x      ld hl,mouse_dx
        jr .acc
.y      ld hl,mouse_dy
.acc    ld a,e
        and #3F
        bit 5,a
        jr z,.pos
        or #C0                          ; sign extend 6 bits
.pos    add a,(hl)
        ld (hl),a
.evt    ld a,1
        ld (mouse_evt),a
.next   dec d
        jr nz,.loop
        ret

;-----------------------------------------------------------------------------
; kbd_process - bottom half: translate and deliver queued key events
;-----------------------------------------------------------------------------
kbd_process:
        ld hl,(cur_pend)                ; a terminal's cursor that waits to be drawn (term_out)
        ld a,h
        or l
        call nz,cur_due
.loop   ld a,(kev_tail)
        ld hl,kev_head
        cp (hl)
        ret z
        ld e,a
        ld d,0
        ld hl,kev_buf
        add hl,de
        ld c,(hl)
        inc hl
        ld b,(hl)
        add a,2
        and 31
        ld (kev_tail),a
        call key_event
        jr .loop

; cur_due - HL = the terminal whose cursor waits: drawn, and none waits. Keeps IX.
cur_due:
        push ix
        push hl
        pop ix
        call cur_show
        ld hl,0
        ld (cur_pend),hl
        pop ix
        ret

; key_event - C = matrix key number, B = modifiers
key_event:
        ld hl,(in_wake)                 ; the desktop asleep for its messages: up, as for the
        ld a,h                          ; mouse (k1/proc.asm gx_macc), so that it takes the key at
        or l                            ; once and can sleep long while nothing happens (wakeup
        call nz,wakeup                  ; keeps BC, DE, HL). For every key that goes down, the
        ld a,c                          ; joystick's too, which type nothing: desk no longer
        cp KEY_CAPS                     ; wakes to look at it (plan item 138)
        jr nz,.xl
        ld a,(kbd_caps)
        xor 1
        ld (kbd_caps),a
        ret
.xl     ld hl,keymap_n
        bit MOD_SHIFT,b
        jr z,.tab
        ld hl,keymap_s
.tab    ld e,c
        ld d,0
        add hl,de
        ld a,(hl)
        or a
        ret z
        ld c,a                          ; C = translated key
        ; ---- function keys with CTRL or COPY: consoles and desktops
        ld a,b
        and (1<<MOD_CTRL)|(1<<MOD_COPY)
        jr z,.plain
        ld a,c
        sub K_F0
        jr c,.notf
        cp 10
        jr nc,.notf
        or a
        jr nz,.f19
        ld a,10                         ; f0 = desktop 4
.f19    ld (vt_request),a               ; 1-6 consoles, 7-10 desktops 1-4
        ret
.notf   bit MOD_COPY,b
        jr z,.ctrl
        ld a,c                          ; COPY + key: window manager
        FARCALL wm_key
        ret
.ctrl   ld a,c
        cp ' '
        jp z,lg_next                    ; CTRL+SPACE: the keyboard's next language
        cp '@'
        jr c,.plain
        cp 'z'+1
        jr nc,.plain
        and #1F
        ld c,a
.plain  ld a,(kbd_caps)
        or a
        jr z,.deliver
        ld a,c
        cp 'a'
        jr c,.deliver
        cp 'z'+1
        jr nc,.deliver
        and #5F
        ld c,a
.deliver
        ld a,(kbd_focus)
        cp #FF
        ret z
        call term_ix
        ld a,c
        cp #80
        jr nc,.special
        cp 32
        jp nc,lg_input                  ; (a language's layout: low/lang.asm)
        jp term_input
.special
        cp K_F0                         ; keypad f0-f9 and '.' type digits
        jr c,.arrow
        sub K_F0-'0'
        cp '9'+1
        jr c,.dig
        ld a,'.'
.dig    jp term_input
.arrow  bit TL_ICANON,(ix+T_LFLAGS)     ; cursor keys only reach raw readers
        ret nz
        sub K_UP
        ld e,a
        ld d,0
        ld hl,arrow_codes
        add hl,de
        ld a,(hl)
        push af
        ld a,27
        call term_input
        ld a,'['
        call term_input
        pop af
        jp term_input
arrow_codes:
        db "ABDC3"                      ; up, down, left, right, clr (ESC [ 3)

; Matrix translation tables (UK layout), index = line*8 + bit
keymap_n:
        db K_UP,K_RIGHT,K_DOWN,K_F0+9,K_F0+6,K_F0+3,13,K_FDOT
        db K_LEFT,0,K_F0+7,K_F0+8,K_F0+5,K_F0+1,K_F0+2,K_F0
        db K_CLR,'[',13,']',K_F0+4,0,92,0
        db '^','-','@','p',';',':','/','.'
        db '0','9','o','i','l','k','m',','
        db '8','7','u','y','h','j','n',' '
        db '6','5','r','t','g','f','b','v'
        db '4','3','e','w','s','d','c','x'
        db '1','2',27,'q',9,'a',0,'z'
        db K_UP,K_DOWN,K_LEFT,K_RIGHT,13,13,0,127       ; the joystick (both fire buttons: RETURN)
keymap_s:
        db K_UP,K_RIGHT,K_DOWN,K_F0+9,K_F0+6,K_F0+3,13,K_FDOT
        db K_LEFT,0,K_F0+7,K_F0+8,K_F0+5,K_F0+1,K_F0+2,K_F0
        db K_CLR,'{',13,'}',K_F0+4,0,'`',0
        db '~','=','|','P','+','*','?','>'
        db '_',')','O','I','L','K','M','<'
        db '(',39,'U','Y','H','J','N',' '
        db '&','%','R','T','G','F','B','V'
        db '$','#','E','W','S','D','C','X'
        db '!','"',27,'Q',9,'A',0,'Z'
        db K_UP,K_DOWN,K_LEFT,K_RIGHT,13,13,0,127
