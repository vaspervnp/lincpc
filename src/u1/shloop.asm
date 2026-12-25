;=============================================================================
; LinCPC - the shell's loops at the prompt (plan item 214): with a RAM
; expansion only, at the end of kernel bank 2 (see u1/shx.asm)
;=============================================================================
XV_FD           equ SH_ATTR                     ; a typed loop's file, and the blocks open in it
XV_DEPTH        equ SH_ATTR+1

; xu - a routine of the shell in user bank 1: call xu / dw routine. HL, DE and BC go to it,
; and all but A as the caller had it, which is lost, comes back as it leaves it
xu:     exx
        pop de
        ld a,(de)
        ld l,a
        inc de
        ld a,(de)
        ld h,a
        inc de
        push de
        exx
        ld a,BANK_U1
        jp ucall

; x_calc - x_arith (u1/shx.asm), which lies in the other bank
x_calc: exx
        ld hl,x_arith
        exx
        ld a,BANK_K1
        jp ucall

;-----------------------------------------------------------------------------
; if, while, until and for at the prompt, and in sh -c
;-----------------------------------------------------------------------------
; x_typed - HL = the line typed. CF=1: no block begins in it, it is run as it is. Otherwise it
; goes to a file of /tmp, with the lines after it (asked for with "> ") until every block is
; closed, and the shell runs that as a script: its loops go back in the file. The blocks lie
; where the history is, which waits in a second file.
x_typed:
        push hl
        ld de,0
        call x_scan
        pop hl
        ld a,e
        or a
        scf
        ret z
        ld (iy+XV_DEPTH),d
        push hl
        call x_name
        ld b,O_WRONLY|O_CREAT|O_TRUNC
        ld de,#180                      ; rw-------
        SYS NR_OPEN
        pop de
        jr nc,.opened
        push af
        call x_name
        pop af
        call perror
        jr .fail
.opened ld (iy+XV_FD),a
        ex de,hl
.line   push hl
        call strlen
        add hl,bc
        ld (hl),10
        inc bc
        pop hl
        ld a,(iy+XV_FD)
        SYS NR_WRITE
        ld a,(iy+XV_DEPTH)
        dec a
        jp m,.run
        ld a,(iy+SH_KEY)                ; (sh -c: nothing was typed, there is nobody to ask)
        or a
        jr z,.open
        ld hl,x_s_more
        call puts
        call xu
        dw sh_readline
        jr c,.open
        ld a,(iy+SH_KEY)
        cp 3
        jr z,.stop
        ld hl,SH_LINE
        call ivar
        push hl
        ld d,(iy+XV_DEPTH)
        call x_scan
        ld (iy+XV_DEPTH),d
        pop hl
        jr .line
.open   ld hl,x_s_open
        call eputs
.stop   ld a,(iy+XV_FD)
        SYS NR_CLOSE
        call x_gone
.fail   ld (iy+SH_STAT),1
        or a
        ret
.run    ld a,(iy+XV_FD)
        SYS NR_CLOSE
        ld b,O_WRONLY|O_CREAT|O_TRUNC
        call x_hist
        jr c,.nh
        push af
        SYS NR_WRITE
        pop af
        SYS NR_CLOSE
.nh     ld a,(iy+SH_HN)
        push af
        ld a,(iy+SH_KEY)
        or a
        jr z,.go                        ; (sh -c: the terminal is another's)
        ld (iy+SH_TF),#80               ; between two rounds: x_poll
.go     call x_name
        call xu
        dw sh_source
        ld (iy+SH_TF),0
        pop af
        ld (iy+SH_HN),a
        ld b,O_RDONLY
        call x_hist
        jr nc,.back
        ld (iy+SH_HN),0                 ; (there was no room to keep it)
        jr .end
.back   push af
        SYS NR_READ
        pop af
        SYS NR_CLOSE
        call x_hname
        SYS NR_UNLINK
.end
x_gone: call x_name                     ; the shell's file goes
        SYS NR_UNLINK
        or a
        ret

; x_name - HL = the name of this shell's file, DE = its end
x_name: ld hl,SH_GDIR
        call ivar
        push hl
        ex de,hl
        ld hl,x_s_tmp
        call strcpy
        ld l,(iy+SH_PID)
        ld h,0
        call utoa                       ; (its five digits, and DE at the end)
        pop hl
        ret

; x_hist - B = flags: the history's file -> A = it, HL = the history, BC = its size. CF: errno
x_hist: push bc
        call x_hname
        pop bc
        ld de,#180
        SYS NR_OPEN
        push af
        ld hl,SH_HIST
        call ivar
        pop af
        ld bc,HIST_N*64
        ret

x_hname:                                ; its name
        call x_name
        ex de,hl
        ld (hl),'h'
        inc hl
        ld (hl),0
        ex de,hl
        ret

; x_scan - HL = a line: D goes up by the blocks its keywords open and down by those they close;
; E = 1 if one opens. A keyword starts the line or follows a ";" or then, do, else.
x_scan: ld a,(hl)
        cp ' '
        jr nz,.word
        inc hl
        jr x_scan
.word   push de
        ld de,x_kw
.try    push hl
.cmp    ld a,(de)
        or a
        jp m,.end                       ; all its letters
        cp (hl)
        inc hl
        inc de
        jr z,.cmp
        pop hl
.skip   ld a,(de)
        inc de
        rla
        jr nc,.skip
.next   ld a,(de)
        or a
        jr nz,.try
        pop de
        jr .rest
.end    ld c,a
        inc de
        ld a,(hl)
        or a
        jr z,.hit
        cp ' '
        jr z,.hit
        cp ';'
        jr z,.hit
        pop hl
        jr .next
.hit    pop af
        pop de
        bit 1,c
        jr nz,.no
        inc d                           ; #80: it opens
        ld e,1
        jr .rest
.no     bit 0,c
        jr nz,x_scan                    ; #83: another may follow
        dec d                           ; #82: it closes
.rest   ld c,';'
        push de
        call xu
        dw sh_scan
        pop de
        ret z
        inc hl
        jr x_scan
x_kw:   db "if",#80,"while",#80,"until",#80,"for",#80
        db "fi",#82,"done",#82,"then",#83,"do",#83,"else",#83,0

; x_poll - before a loop at the prompt goes back: Ctrl+C ends it. A program that ran had the
; terminal, and a Ctrl+C was its own (sh_fg sees that); in a loop of builtins the key waits here
x_poll: xor a
        ld b,TIOCGFLAGS
        SYS NR_IOCTL
        and 1<<TL_ISIG
        jr nz,.raw
        ld c,1<<TL_NDELAY
        call .flags
        ld hl,SH_KEY
        call ivar
        ld (hl),a
        ld bc,1
        xor a
        SYS NR_READ
        ld a,(iy+SH_KEY)
        cp 3
        jr nz,.raw
        ld (iy+SH_JUMP),#FF
        ld (iy+SH_STAT),128+SIGINT
        ld hl,x_s_int
        call puts
.raw    ld c,0
        call .flags
        ld a,(iy+SH_JUMP)
        ret
.flags  xor a
        ld b,TIOCSFLAGS
        SYS NR_IOCTL
        xor a
        ret

x_s_open:       db "sh: no fi or done",10,0
x_s_more:       db "> ",0
x_s_int:        db "^C",10,0
x_s_tmp:        db "/tmp/.sh",0
