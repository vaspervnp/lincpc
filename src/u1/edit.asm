;=============================================================================
; LinCPC user bank 1 - edit, a text editor
;       edit file
;
; A process has about a kilobyte to itself, so the text stays in the file:
; the screen shows a page of numbered lines, the cursor keys choose one, and
; every change - a line edited, added or removed - is written at once, by
; copying the file to /tmp/.editNNN with the change made and then back into
; the original, which so keeps its owner and mode. There is nothing to save
; and nothing to lose on a reset beyond the line being typed.
;
;   up, down     the line          SPACE, B   a page on, a page back
;   RETURN, E    edit the line     I   a new line above    A, O   one below
;   D            remove the line   Q   quit
;
; A line is edited with the shell's own line editor (sh_editline), which is
; why the private memory has the shell's layout up to SH_LINE: lines of up
; to 98 characters can be edited, longer ones only removed.
;=============================================================================
ED_TOP          equ 36                  ; 2: first line on the screen
ED_CUR          equ 38                  ; 2: line the mark is on
ED_TOTAL        equ 40                  ; 2: lines in the file
ED_ROWS         equ 42                  ; rows of text on the screen
ED_COLS         equ 43
ED_OP           equ 44                  ; 'r' replace, 'd' delete, 'i', 'a'
ED_N            equ 45                  ; 2: line counter
ED_FI           equ 47
ED_FO           equ 48
ED_OLEN         equ 49
ED_PUT          equ 50                  ; the new line has been written
ED_LONG         equ 51                  ; the line read was cut short
ED_MSG          equ 52                  ; 2: a message for the bottom row
ED_NAME         equ 54                  ; 48
ED_TMP          equ 102                 ; 20
ED_RD           equ 234                 ; 68: reader
ED_OBUF         equ 302                 ; 64: writer
ED_LBUF         equ 366                 ; 100: a line for the screen

cmd_edit:
        ld (iy+SH_TF),#80               ; (the shell's line editor: no names completed in text)
        call arg_next
        jr nz,.name
        ld hl,ed_s_usage
        call eputs
        ld a,2
        ret
.name   call iv_ed_name
        ex de,hl
        ld b,47
.copy   ld a,(hl)
        ld (de),a
        or a
        jr z,.named
        inc hl
        inc de
        djnz .copy
        xor a
        ld (de),a
.named  call iv_ed_name                  ; a file we may not read, or a
        ld b,O_RDONLY
        SYS NR_OPEN
        jr nc,.close
        cp ENOENT
        jr z,.tmp                       ; a new file
.fail   push af
        call iv_ed_name
        pop af
        call perror
        ld a,1
        ret
.close  ld c,a
        call iv_ed_lbuf
        push bc
        ld a,c
        ld bc,1
        SYS NR_READ
        pop bc
        push af
        ld a,c
        SYS NR_CLOSE
        pop af
        jr c,.fail
.tmp    call iv_ed_tmp
        ex de,hl
        ld hl,ed_s_tmp
        call strcpy
        SYS NR_GETPID
        ld l,a
        ld h,0
        call ap_dec
        ld a,1
        ld b,TIOCGWINSZ
        SYS NR_IOCTL
        jr nc,.size
        ld bc,80*256+24
.size   ld (iy+ED_COLS),b
        ld a,c
        sub 2
        ld (iy+ED_ROWS),a
        xor a
        ld (iy+SH_HN),a
        ld (iy+ED_MSG),a
        ld (iy+ED_MSG+1),a
        ld hl,1
        ld (iy+ED_TOP),l
        ld (iy+ED_TOP+1),h
        ld (iy+ED_CUR),l
        ld (iy+ED_CUR+1),h
.redraw call ed_raw
        call ed_count
        call ed_draw
.key    call ed_key
        jp c,.quit
        cp K_UP
        jr z,.up
        cp K_DOWN
        jr z,.down
        cp 13
        jp z,.edit
        cp 10
        jp z,.edit
        cp 3                            ; Ctrl+C
        jp z,.quit
        cp ' '
        jp z,.pgdn
        or #20                          ; letters in either case
        cp 'q'
        jp z,.quit
        cp 'b'
        jp z,.pgup
        cp 'd'
        jp z,.del
        cp 'i'
        jp z,.ins
        cp 'a'
        jp z,.app
        cp 'o'
        jp z,.app
        cp 'e'
        jp z,.edit
        jp .key
.up     ld l,(iy+ED_CUR)
        ld h,(iy+ED_CUR+1)
        dec hl
        ld a,h
        or l
        jr z,.key
        call ed_move
        jr c,.redraw
        jr .key
.down   ld l,(iy+ED_CUR)
        ld h,(iy+ED_CUR+1)
        ld e,(iy+ED_TOTAL)
        ld d,(iy+ED_TOTAL+1)
        or a
        sbc hl,de
        jr nc,.key
        add hl,de
        inc hl
        call ed_move
        jr c,.redraw
        jr .key
.pgdn   ld l,(iy+ED_CUR)
        ld h,(iy+ED_CUR+1)
        ld e,(iy+ED_ROWS)
        ld d,0
        add hl,de
        jr .page
.pgup   ld l,(iy+ED_CUR)
        ld h,(iy+ED_CUR+1)
        ld e,(iy+ED_ROWS)
        ld d,0
        or a
        sbc hl,de
        jr z,.first
        jr nc,.page
.first  ld hl,1
.page   ld (iy+ED_CUR),l
        ld (iy+ED_CUR+1),h
        ld (iy+ED_TOP),l
        ld (iy+ED_TOP+1),h
        jp .redraw
.del    ld a,(iy+ED_TOTAL)
        or (iy+ED_TOTAL+1)
        jp z,.key
        ld a,'d'
        jr .apply
.ins    ld a,'i'
        jr .new
.app    ld a,'a'
.new    ld (iy+ED_OP),a
        ld a,(iy+ED_ROWS)               ; typed on the bottom row
        add a,2
        call ed_at
        ld hl,ed_s_new
        call puts
        call sh_readline
        jp c,.redraw
        ld a,(iy+SH_KEY)
        cp 3
        jp z,.redraw
        ld a,(iy+ED_OP)
        jr .apply
.edit   ld a,(iy+ED_TOTAL)
        or (iy+ED_TOTAL+1)
        jr z,.app                       ; an empty file: the first line
        call ed_fetch                   ; the line -> SH_LINE
        ld hl,ed_s_long
        ld a,(iy+ED_LONG)
        or a
        jr nz,.msg
        call ed_currow
        call ed_at
        call iv_sh_line
        call puts
        call iv_sh_line
        call strlen
        ld (iy+SH_LEN),c
        ld (iy+SH_POS),c
        call sh_editline
        jp c,.redraw
        ld a,(iy+SH_KEY)
        cp 3
        jp z,.redraw
        ld a,'r'
.apply  ld (iy+ED_OP),a
        call ed_apply
        jp nc,.redraw
        ld hl,ed_s_nowrite
.msg    ld (iy+ED_MSG),l
        ld (iy+ED_MSG+1),h
        jp .redraw
.quit   xor a
        ld b,TIOCSFLAGS
        ld c,COOKED
        SYS NR_IOCTL
        ld hl,ed_s_cls
        call puts
        xor a
        ret

; ed_raw - keys one by one, no echo
ed_raw: xor a
        ld b,TIOCSFLAGS
        ld c,a
        SYS NR_IOCTL
        ret

; ed_key - A = the next key (cursor keys as K_UP, K_DOWN). CF=1 at the end
ed_key: jp sh_getkey

; ed_at - cursor to the start of screen row A (from 1), and clear the row
ed_at:  push af
        ld hl,ed_s_csi
        call puts
        pop af
        ld l,a
        ld h,0
        call put_dec
        ld hl,ed_s_home
        jp puts

; ed_currow - A = screen row of the current line
ed_currow:
        ld a,(iy+ED_CUR)
        sub (iy+ED_TOP)
        add a,2
        ret

; ed_move - HL = the line to go to. If it is on the screen only the mark
; moves (CF=0); if not, the window does and the screen must be redrawn (CF=1)
ed_move:
        push hl
        call ed_currow
        call ed_mark0
        pop hl
        ld (iy+ED_CUR),l
        ld (iy+ED_CUR+1),h
        ld e,(iy+ED_TOP)
        ld d,(iy+ED_TOP+1)
        or a
        sbc hl,de
        jr c,.above
        ld a,h
        or a
        jr nz,.below
        ld a,l
        cp (iy+ED_ROWS)
        jr nc,.below
        call ed_currow
        call ed_mark1
        call ed_head
        or a
        ret
.above  ld l,(iy+ED_CUR)                ; scroll: the line becomes the top
        ld h,(iy+ED_CUR+1)
        jr .top
.below  ld l,(iy+ED_CUR)                ; or the middle of the screen
        ld h,(iy+ED_CUR+1)
        ld a,(iy+ED_ROWS)
        srl a
        ld e,a
        ld d,0
        or a
        sbc hl,de
.top    ld (iy+ED_TOP),l
        ld (iy+ED_TOP+1),h
        scf
        ret
ed_mark0:
        ld c,' '
        jr ed_mark
ed_mark1:
        ld c,'>'
ed_mark:
        ld b,a                          ; the row
        push bc
        ld hl,ed_s_csi
        call puts
        pop bc
        push bc
        ld l,b
        ld h,0
        call put_dec
        ld hl,ed_s_col1
        call puts
        pop bc
        ld a,c
        jp putc

; ed_head - the top row: name, where the mark is, how many lines
ed_head:
        ld hl,ed_s_head
        call puts
        call iv_ed_name
        call puts
        ld hl,ed_s_line
        call puts
        ld l,(iy+ED_CUR)
        ld h,(iy+ED_CUR+1)
        call put_dec
        ld hl,ed_s_of
        call puts
        ld l,(iy+ED_TOTAL)
        ld h,(iy+ED_TOTAL+1)
        call put_dec
        ld hl,ed_s_eol
        jp puts

; ed_open - open the file for reading and start the reader on it.
; CF=1 if it cannot be opened (a new file has no lines)
ed_open:
        call iv_ed_name
ed_open_hl:
        ld b,O_RDONLY
        SYS NR_OPEN
        ret c
        ld (iy+ED_FI),a
        ld hl,ED_RD
        call ivar
        ld (hl),a
        inc hl
        ld (hl),0
        or a
        ret
ed_rdix:
        ld hl,ED_RD
        call ivar
        push hl
        pop ix
        ret
ed_closein:
        ld a,(iy+ED_FI)
        SYS NR_CLOSE
        ret

; ed_count - ED_TOTAL = lines in the file; the mark and the window are
; brought back inside it
ed_count:
        push ix
        ld hl,0
        ld (iy+ED_TOTAL),l
        ld (iy+ED_TOTAL+1),h
        call ed_open
        jr c,.done
        call ed_rdix
        ld bc,0                         ; B: characters since the last newline
.next   call rd_getc
        jr c,.eof
        ld b,1
        cp 10
        jr nz,.next
        ld b,0
        call .line
        jr .next
.eof    ld a,b
        or a
        call nz,.line                   ; a last line without a newline
        call ed_closein
.done   pop ix
        ld l,(iy+ED_TOTAL)
        ld h,(iy+ED_TOTAL+1)
        ld a,h
        or l
        jr nz,.some
        inc hl
.some   ld e,(iy+ED_CUR)
        ld d,(iy+ED_CUR+1)
        or a
        sbc hl,de
        jr nc,.curok
        add hl,de
        ld (iy+ED_CUR),l
        ld (iy+ED_CUR+1),h
.curok  ld l,(iy+ED_CUR)
        ld h,(iy+ED_CUR+1)
        ld e,(iy+ED_TOP)
        ld d,(iy+ED_TOP+1)
        or a
        sbc hl,de
        jr c,.settop
        ld a,h
        or a
        jr nz,.settop
        ld a,l
        cp (iy+ED_ROWS)
        ret c
.settop ld l,(iy+ED_CUR)
        ld h,(iy+ED_CUR+1)
        ld (iy+ED_TOP),l
        ld (iy+ED_TOP+1),h
        ret
.line   inc (iy+ED_TOTAL)
        ret nz
        inc (iy+ED_TOTAL+1)
        ret

; ed_skip - the reader is at line 1: move it to line HL. CF=1 if the file
; ends first
ed_skip:
        dec hl
.line   ld a,h
        or l
        ret z
.char   call rd_getc
        ret c
        cp 10
        jr nz,.char
        dec hl
        jr .line

; ed_draw - the whole screen
ed_draw:
        push ix
        ld hl,ed_s_cls
        call puts
        call ed_head
        call ed_open
        jr c,.foot
        call ed_rdix
        ld l,(iy+ED_TOP)
        ld h,(iy+ED_TOP+1)
        call ed_skip
        jr c,.close
        ld l,(iy+ED_TOP)
        ld h,(iy+ED_TOP+1)
        ld b,(iy+ED_ROWS)
.row    push bc
        push hl
        call iv_ed_lbuf
        ld a,(iy+ED_COLS)
        sub 6
        cp 99
        jr c,.w
        ld a,99
.w      ld b,a
        call rd_line
        pop hl
        jr c,.end
        push hl
        ld e,(iy+ED_CUR)
        ld d,(iy+ED_CUR+1)
        or a
        sbc hl,de
        ld a,' '
        jr nz,.mark
        ld a,'>'
.mark   call putc
        pop hl
        push hl
        ld a,4
        call put_dec_w
        ld a,' '
        call putc
        call iv_ed_lbuf
        call puts
        call newline
        pop hl
        inc hl
        pop bc
        djnz .row
        jr .close
.end    pop bc
.close  call ed_closein
.foot   ld a,(iy+ED_ROWS)
        add a,2
        call ed_at
        ld l,(iy+ED_MSG)
        ld h,(iy+ED_MSG+1)
        ld a,h
        or l
        jr nz,.say
        ld hl,ed_s_keys
        ld a,(iy+ED_COLS)
        cp 60
        jr nc,.say
        ld hl,ed_s_keys2                ; a window: the short form
.say    call puts
        xor a
        ld (iy+ED_MSG),a
        ld (iy+ED_MSG+1),a
        pop ix
        ret

; ed_fetch - the current line -> SH_LINE. ED_LONG <> 0 if it does not fit
ed_fetch:
        push ix
        xor a
        ld (iy+ED_LONG),a
        call iv_sh_line
        ld (hl),a
        call ed_open
        jr c,.done
        call ed_rdix
        ld l,(iy+ED_CUR)
        ld h,(iy+ED_CUR+1)
        call ed_skip
        jr c,.close
        call iv_sh_line
        ld b,LMAX
.char   call rd_getc
        jr c,.end
        cp 10
        jr z,.end
        cp 13
        jr z,.char
        ld (hl),a
        inc hl
        djnz .char
        call rd_getc                    ; LMAX characters and still no end?
        jr c,.end
        cp 10
        jr z,.end
        ld (iy+ED_LONG),1
.end    ld (hl),0
.close  call ed_closein
.done   pop ix
        ret

;-----------------------------------------------------------------------------
; ed_apply - make the change ED_OP at line ED_CUR, with the text in SH_LINE.
; CF=1 if the file could not be written (it is then as it was)
;-----------------------------------------------------------------------------
ed_apply:
        push ix
        call iv_ed_tmp
        ld b,O_WRONLY|O_CREAT|O_TRUNC
        ld de,#180
        SYS NR_OPEN
        jp c,.fail
        ld (iy+ED_FO),a
        xor a
        ld (iy+ED_OLEN),a
        ld (iy+ED_PUT),a
        ld hl,1
        ld (iy+ED_N),l
        ld (iy+ED_N+1),h
        call ed_open
        jr c,.tail                      ; no file yet: only the new line
        call ed_rdix
.line   call .here                      ; Z: this is the line
        jr nz,.copy
        ld a,(iy+ED_OP)
        cp 'i'
        call z,.new
        ld a,(iy+ED_OP)
        cp 'a'
        jr z,.copy
        cp 'i'
        jr z,.copy
.drop   call rd_getc                    ; replace, delete: the old line goes
        jr c,.rep
        cp 10
        jr nz,.drop
.rep    ld a,(iy+ED_OP)
        cp 'r'
        call z,.new
        jr .next
.copy   ld b,0
.char   call rd_getc
        jr c,.last
        ld b,1
        call ed_putc
        cp 10
        jr nz,.char
        jr .after
.last   ld a,b
        or a
        jr z,.eof
        ld a,10                         ; the last line had no newline
        call ed_putc
        call .a
        jr .eof
.after  call .a
.next   inc (iy+ED_N)
        jr nz,.line
        inc (iy+ED_N+1)
        jr .line
.eof    call ed_closein
.tail   ld a,(iy+ED_OP)                 ; adding to an empty file, or below
        cp 'd'                          ; its end
        jr z,.flush
        ld a,(iy+ED_PUT)
        or a
        call z,.new
.flush  call ed_flush
        ld a,(iy+ED_FO)
        SYS NR_CLOSE
        call iv_ed_name                  ; and back into the file itself
        ld b,O_WRONLY|O_CREAT|O_TRUNC
        ld de,#1B6
        SYS NR_OPEN
        jr c,.undo
        ld (iy+ED_FO),a
        xor a
        ld (iy+ED_OLEN),a
        call iv_ed_tmp
        call ed_open_hl
        jr c,.back
        call ed_rdix
.back1  call rd_getc
        jr c,.back2
        call ed_putc
        jr .back1
.back2  call ed_closein
.back   call ed_flush
        ld a,(iy+ED_FO)
        SYS NR_CLOSE
        call .rm
        ld a,(iy+ED_OP)                 ; where the mark belongs now
        cp 'a'
        jr nz,.ok
        ld a,(iy+ED_TOTAL)
        or (iy+ED_TOTAL+1)
        jr z,.ok
        inc (iy+ED_CUR)
        jr nz,.ok
        inc (iy+ED_CUR+1)
.ok     pop ix
        or a
        ret
.undo   call .rm
.fail   pop ix
        scf
        ret
.rm     call iv_ed_tmp
        SYS NR_UNLINK
        ret
; Z if the line about to be read is the current one
.here   ld a,(iy+ED_N)
        cp (iy+ED_CUR)
        ret nz
        ld a,(iy+ED_N+1)
        cp (iy+ED_CUR+1)
        ret
; after a copied line: the new one, if it goes below this
.a      call .here
        ret nz
        ld a,(iy+ED_OP)
        cp 'a'
        ret nz
; the new line
.new    ld (iy+ED_PUT),1
        call iv_sh_line
.nc     ld a,(hl)
        or a
        jr z,.nl
        call ed_putc
        inc hl
        jr .nc
.nl     ld a,10
; ed_putc - A -> the output file, through ED_OBUF. Keeps A, BC, HL.
ed_putc:
        push hl
        push de
        push af
        ld hl,ED_OBUF
        call ivar
        ld e,(iy+ED_OLEN)
        ld d,0
        add hl,de
        pop af
        ld (hl),a
        inc (iy+ED_OLEN)
        pop de
        pop hl
        bit 6,(iy+ED_OLEN)
        ret z
ed_flush:
        push af
        push bc
        push de
        push hl
        ld a,(iy+ED_OLEN)
        or a
        jr z,.none
        ld c,a
        ld b,0
        ld hl,ED_OBUF
        call ivar
        ld a,(iy+ED_FO)
        SYS NR_WRITE
        ld (iy+ED_OLEN),0
.none   pop hl
        pop de
        pop bc
        pop af
        ret

ed_s_usage:     db "usage: edit file",10,0
ed_s_tmp:       db "/tmp/.edit",0
ed_s_cls:       db 27,"[H",27,"[J",0
ed_s_csi:       db 27,"[",0
ed_s_home:      db ";1H",27,"[K",0
ed_s_col1:      db ";1H",0
ed_s_head:      db 27,"[H",27,"[7m edit ",0
ed_s_line:      db "  line ",0
ed_s_of:        db " of ",0
ed_s_eol:       db " ",27,"[0m",27,"[K",10,0
ed_s_new:       db "new line: ",0
ed_s_keys:      db "arrows move  RETURN edit  I A new line  D delete  SPACE B page  Q quit",0
ed_s_keys2:     db "RET edit I A new D del Q quit",0
ed_s_long:      db "This line is too long to edit here.",0
ed_s_nowrite:   db "The file cannot be written.",0

; HL = the address of a variable of the private memory (ld hl,X / call ivar, shared)
iv_ac_line: ld hl,AC_LINE
        jp ivar
iv_ac_new: ld hl,AC_NEW
        jp ivar
iv_ac_out: ld hl,AC_OUT
        jp ivar
iv_ac_rd: ld hl,AC_RD
        jp ivar
iv_ac_stat: ld hl,AC_STAT
        jp ivar
iv_ac_x: ld hl,AC_X
        jp ivar
iv_ed_lbuf: ld hl,ED_LBUF
        jp ivar
iv_ed_name: ld hl,ED_NAME
        jp ivar
iv_ed_tmp: ld hl,ED_TMP
        jp ivar
iv_id_grp: ld hl,ID_GRP
        jp ivar
iv_lg_grp: ld hl,LG_GRP
        jp ivar
iv_lg_name: ld hl,LG_NAME
        jp ivar
iv_lg_pass: ld hl,LG_PASS
        jp ivar
iv_lg_pw: ld hl,LG_PW
        jp ivar
iv_lg_sh: ld hl,LG_SH
        jp ivar
iv_pwd_p1: ld hl,PWD_P1
        jp ivar
iv_pwd_p2: ld hl,PWD_P2
        jp ivar
iv_sh_cmd: ld hl,SH_CMD
        jp ivar
iv_sh_gdir: ld hl,SH_GDIR
        jp ivar
iv_sh_gent: ld hl,SH_GENT
        jp ivar
iv_sh_line: ld hl,SH_LINE
        jp ivar
iv_sh_vars: ld hl,SH_VARS
        jp ivar
