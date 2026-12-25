;=============================================================================
; LinCPC user bank 1 - sh, the shell
;
;   line editing     cursor keys, DEL, CLR, Ctrl+U, history with up/down; TAB
;                    completes the name of a file, or of a command when it
;                    is the line's first word, and a second TAB lists
;   syntax           cmd args | cmd | cmd  < in  > out  >> out  &  ;  # comment
;                    a && b (b if a succeeded)   a || b (b if a failed)
;                    'single' and "double" quotes, $NAME $? $$ and ~
;                    * and ? in the last part of a path: the names that fit
;   scripts          sh file, and ". file" for the shell itself; a login
;                    shell (sh -l) runs /etc/profile and ~/.profile first.
;                    In scripts: if LIST; then ... elif LIST; then ... else
;                    ... fi, while LIST; do ... done (until too), for NAME
;                    in WORDS; do ... done, break, continue. A keyword
;                    starts a line or follows a ";". Loops go back in the
;                    file, which must allow it (not a floppy disc's)
;                    With a RAM expansion also at the prompt and in sh -c,
;                    and $((EXPR)) everywhere (u1/shx.asm)
;   job control      every pipeline is a process group; Ctrl+C and Ctrl+Z act
;                    on the foreground group; jobs, fg, bg
;   builtins         cd exit logout umask export unset env set jobs fg bg
;                    history . true false test [ and NAME=value
;
; Programs get their arguments as one string, so the variables live in the
; shell: every shell builds HOME USER UID GID SHELL PATH TTY DESKTOP from the
; kernel's credentials and /etc/passwd when it starts.
;=============================================================================
NJOB            equ 4
JB_STATE        equ 0                   ; 0 free, 1 running, 2 stopped
JB_PGID         equ 1
JB_NLIVE        equ 2
JB_STAT         equ 3
JB_PIDS         equ 4                   ; 4 process ids
JB_NAME         equ 8                   ; 8 characters and a NUL
JB_SIZE         equ 17

HIST_N          equ 4
LMAX            equ 98
CMDMAX          equ 126
VARS_SIZE       equ 200

SH_LEN          equ 0
SH_POS          equ 1
SH_STAT         equ 2                   ; $?
SH_PID          equ 3
SH_PGID         equ 4
SH_UID          equ 5                   ; 2
SH_HN           equ 7                   ; history lines stored
SH_HI           equ 8                   ; history line on show
SH_BG           equ 9
SH_NST          equ 10                  ; stages in the pipeline
SH_LEFT         equ 11
SH_JOB          equ 12                  ; foreground job (#FF none)
SH_PREV         equ 13                  ; read end of the previous pipe
SH_RIN          equ 14
SH_ROUT         equ 15
SH_ATTR         equ 16                  ; 4: spawn attributes
SH_CUR          equ 20                  ; 2
SH_DP           equ 22                  ; 2
SH_ROOM         equ 24
SH_KEY          equ 25
SH_WPID         equ 26
SH_WKIND        equ 27
SH_WSTAT        equ 28
SH_VL           equ 29
SH_VN           equ 30                  ; 2
SH_VV           equ 32                  ; 2
SH_NEXT         equ 34                  ; 2
SH_JOBS         equ 36                  ; NJOB * JB_SIZE
SH_CD           equ 104                 ; blocks open in a script (if, while, until, for)
SH_SKIP         equ 105                 ; segments of the line to pass over (after going back)
SH_FOFF         equ 106                 ; 2: where in the script the next byte is
SH_LOFF         equ 108                 ; 2: where the line being run starts
SH_SEG          equ 110                 ; the segment being run (parts of a line between ;)
SH_JUMP         equ 111                 ; 1: go back to SH_JOFF, segment SH_JSEG; #FF: stop the script
SH_JOFF         equ 112                 ; 2
SH_JSEG         equ 114
SH_LTOP         equ 115                 ; the free end of SH_LIST
SH_GW           equ 116                 ; the next character starts a word
SH_GS           equ 117                 ; 2: a word with wildcards: its start,
SH_GE           equ 119                 ; 2: its end,
SH_GP           equ 121                 ; 2: where its last component begins
SH_GFD          equ 123
SH_GN           equ 124                 ; names that fitted
SH_SRC          equ 125                 ; file being run as a script (#FF none)
SH_OP           equ 126                 ; 1 ; 2 && 3 || before the next command
SH_TF           equ 127                 ; TAB (u1/tab.asm): 0, or 1-63: the characters at SH_CMD-1+it
                                        ; come as if typed; bit 6: the key before was a TAB that added
                                        ; nothing (the next one lists); bit 7: no completion (edit)
SH_TN           equ SH_GN               ; the names that fit what was typed
SH_TL           equ SH_GE               ; the bytes they share
SH_TP           equ SH_GE+1             ; the bytes typed of the name
SH_TC           equ SH_VL               ; 0: a command's name (the line's first word, no slash)
SH_LINE         equ 134                 ; 100
SH_CMD          equ 234                 ; 128
SH_VARS         equ 362                 ; VARS_SIZE
SH_HIST         equ 562                 ; HIST_N * 64
SH_RD           equ 818                 ; 68: reader of a script
SH_SLINE        equ 886                 ; 100: a line of it
SH_GDIR         equ 986                 ; 48: directory searched for names
SH_GENT         equ 1034                ; 16: a name from it
SH_HOST         equ 1050                ; 17
SH_CTL          equ SH_HIST             ; CMAX blocks of CF_SIZE, where the history is: a script that has
SH_LIST         equ SH_HIST+64          ; blocks clears it. LISTMAX: the words of the for loops running

CMAX            equ 8
CF_SIZE         equ 8
CF_KIND         equ 0                   ; K_IF, K_WHILE, K_UNTIL, K_FOR
CF_ST           equ 1                   ; S_RUN ...
CF_OFF          equ 2                   ; 2: the line of while, until or for
CF_SEG          equ 4                   ; its segment
CF_IDX          equ 5                   ; for: the word it is at
CF_LIST         equ 6                   ; where in SH_LIST its words are (for), SH_LTOP before
LISTMAX         equ 160
K_IF            equ 1
K_WHILE         equ 2
K_UNTIL         equ 3
K_FOR           equ 4
S_RUN           equ 0                   ; what is inside runs
S_SEEK          equ 1                   ; if: no branch yet
S_DONE          equ 2                   ; if: a branch has run
S_DEAD          equ 3                   ; inside something that does not run
S_BREAK         equ 4                   ; a loop that ends at its done
S_CONT          equ 5                   ; a loop that goes round again at its done

cmd_sh: push hl
        ld hl,0
        call ivar
        ld b,128
.zero   ld (hl),0
        inc hl
        djnz .zero
        ld (iy+SH_SRC),#FF
        call iv_sh_vars
        ld (hl),0
        ld (iy+SH_JOB),#FF
        SYS NR_GETPID
        ld (iy+SH_PID),a
        ld (iy+SH_PGID),c
        ld c,SIGINT
        ld b,1
        SYS NR_SIGNAL
        ld c,SIGTSTP
        ld b,1
        SYS NR_SIGNAL
        call sh_env
        pop hl
        call sh_skipsp
        ld a,(hl)
        cp '-'
        jr nz,.file
        inc hl
        ld a,(hl)
        cp 'c'
        jr z,.cmd
        cp 'l'
        jr nz,.inter
        ld (iy+SH_GW),1                 ; sh -l: a login shell (see below)
        jr .inter
.cmd    inc hl                          ; sh -c "command line"
        call arg_next
        jp z,sh_exit
        ex de,hl
        call sh_typed
        jp sh_exit
.file   or a
        jr z,.inter
        call arg_next                   ; sh file: its lines, then leave
        ex de,hl
        push hl
        call sh_source
        pop hl
        call c,perror
        jp sh_exit
.inter  xor a                           ; an interactive shell leads its own
        ld b,a                          ; process group and owns the terminal
        SYS NR_SETPGID
        ld a,(iy+SH_PID)
        ld (iy+SH_PGID),a
        call sh_tty
        ld a,(iy+SH_GW)
        ld (iy+SH_GW),0
        or a
        call nz,sh_profile
.loop   call sh_reap
        call sh_prompt
        call sh_readline
        jr c,.eof
        call sh_addhist
        call iv_sh_line
        call sh_typed
        jr .loop
.eof    ld hl,sh_s_exit
        call puts

; sh_typed - HL = a line typed, or given with -c: run it. A block that begins in it (if, while,
; until, for) makes it a script (u1/shx.asm)
sh_typed:
        ld de,x_typed
        call sh_x
        ret nc
        jp sh_run_line

; sh_x - DE = a routine of u1/shloop.asm: call it, or CF=1 on a plain 6128, which has no room
; for it
sh_x:   ld a,(nbanks)
        cp 6
        ret c
        push de
        exx
        pop hl
        exx
        ld a,BANK_K2
        jp ucall

; sh_profile - what a login shell runs first: /etc/profile, then ~/.profile
sh_profile:
        ld hl,sh_p_profile
        call sh_source
        ld de,sh_n_home
        ld b,4
        call sh_find
        ret c
        ld de,5
        add hl,de                       ; the value of HOME
        push hl
        call iv_sh_gdir
        ex de,hl
        pop hl
        push de
        ld b,36
.copy   ld a,(hl)
        or a
        jr z,.name
        ld (de),a
        inc hl
        inc de
        djnz .copy
.name   ld hl,sh_p_dot
        call strcpy
        pop hl
; sh_source - HL = a file: run its lines as commands, here in this shell.
; CF=1 A=errno if it cannot be read. One at a time: a script cannot run
; another with "." (it can with "sh file").
sh_source:
        ld a,(iy+SH_SRC)
        inc a
        ld a,EBUSY
        scf
        ret nz
        ld b,O_RDONLY
        SYS NR_OPEN
        ret c
        ld (iy+SH_SRC),a
        push ix
        ld hl,SH_RD
        call ivar
        ld (hl),a
        inc hl
        ld (hl),0
        ld e,(iy+SH_NEXT)               ; the line that brought us here goes on
        ld d,(iy+SH_NEXT+1)             ; afterwards
        push de
        ld a,(iy+SH_OP)
        push af
        ld hl,SH_CD
        call ivar
        ld b,SH_LTOP+1-SH_CD
.zero   ld (hl),0
        inc hl
        djnz .zero
.line   ld hl,SH_RD
        call ivar
        push hl
        pop ix
        ld l,(iy+SH_FOFF)               ; where this line starts
        ld h,(iy+SH_FOFF+1)
        ld (iy+SH_LOFF),l
        ld (iy+SH_LOFF+1),h
        ld hl,SH_SLINE
        call ivar
        push hl
        call sh_rdl
        pop hl
        jr c,.end
        call sh_ctl_line
        ld a,(iy+SH_JUMP)
        or a
        jr z,.line
        bit 7,(iy+SH_TF)                ; (a loop at the prompt: was it Ctrl+C?)
        ld de,x_poll
        call nz,sh_x
        inc a
        jr z,.eof                       ; (#FF: an error ended it)
        ld (iy+SH_JUMP),0               ; back to a loop's start
        ld a,(iy+SH_JSEG)
        ld (iy+SH_SKIP),a
        ld l,(iy+SH_JOFF)
        ld h,(iy+SH_JOFF+1)
        ld (iy+SH_FOFF),l
        ld (iy+SH_FOFF+1),h
        ld de,SH_RD+1                   ; (the reader reads again from there)
        push hl
        ex de,hl
        call ivar
        ld (hl),0
        pop hl
        ld a,(iy+SH_SRC)
        ld de,0
        SYS NR_SEEK
        jr nc,.line
        ld hl,sh_s_seek
        call eputs
        jr .eof
.end    ld a,(iy+SH_CD)
        or a
        ld hl,sh_s_block
        call nz,eputs
.eof    ld a,(iy+SH_SRC)
        SYS NR_CLOSE
        ld (iy+SH_SRC),#FF
        pop af
        ld (iy+SH_OP),a
        pop de
        ld (iy+SH_NEXT),e
        ld (iy+SH_NEXT+1),d
        pop ix
        or a
        ret

; sh_rdl - one line of the script (IX = its reader) into HL, as rd_line does
; it, counting the bytes it takes in SH_FOFF. CF=1 at the end of the file.
sh_rdl: ld b,LMAX+1
        ld c,0
.loop   call rd_getc
        jr c,.eof
        inc (iy+SH_FOFF)
        jr nz,.n
        inc (iy+SH_FOFF+1)
.n      cp 10
        jr z,.done
        cp 13
        jr z,.loop
        ld e,a
        ld a,c
        inc a
        cp b
        jr nc,.loop                     ; too long: the rest is dropped
        ld (hl),e
        inc hl
        inc c
        jr .loop
.eof    ld a,c
        or a
        scf
        ret z
.done   ld (hl),0
        or a
        ret

; sh_ctl_line - HL = a line of a script: its segments (what ; separates), each
; a keyword of if, while, until and for, or a command that runs if the blocks
; around it let it. A keyword may ask to go back (SH_JUMP), which ends the line.
sh_ctl_line:
        ld (iy+SH_SEG),0
.seg    push hl
        call sh_cut
        ex (sp),hl                      ; HL = the segment, (SP) = what follows
        ld a,(iy+SH_SEG)
        cp (iy+SH_SKIP)
        jr c,.next                      ; (it ran before the loop went back)
        call sh_ctl_seg
        ld a,(iy+SH_JUMP)
        or a
        jr nz,.stop
.next   inc (iy+SH_SEG)
        pop hl
        ld a,h
        or l
        jr nz,.seg
        push hl
.stop   pop hl
        ld (iy+SH_SKIP),0
        ret

; sh_cut - HL = text: cut at the first ; outside quotes, or at a # that starts
; a word (a comment). HL -> what follows the ;, or 0 if nothing does.
sh_cut: ld bc,' '                       ; B = the quote that is open, C = the character before
.loop   ld a,(hl)
        or a
        jr z,.end
        ld e,a
        ld a,b
        or a
        jr z,.plain
        cp e
        jr nz,.next
        ld b,0
        jr .next
.plain  ld a,e
        cp '"'
        jr z,.open
        cp 39
        jr z,.open
        cp ';'
        jr z,.semi
        cp '#'
        jr nz,.next
        ld a,c
        cp ' '
        jr nz,.next
        ld (hl),0
.end    ld hl,0
        ret
.semi   ld (hl),0
        inc hl
        ret
.open   ld b,a
.next   ld c,e
        inc hl
        jr .loop

; sh_ctl_seg - HL = one segment of a script line
sh_ctl_seg:
        call sh_skipsp
        ld de,sh_kw
        call sh_lookup
        jr c,.cmd
        push de
        ret                             ; the keyword's handler: HL = what follows it
.cmd    push hl
        call sh_active
        pop hl
        ret nz
        jp sh_run_line

; sh_lookup - HL = a word, DE = a table (name, 0, handler; a 0 at the end).
; out: NC, DE = the handler, HL behind the word; or CF, HL as it was.
sh_lookup:
.entry  ld a,(de)
        or a
        scf
        ret z
        push hl
.cmp    ld a,(de)
        or a
        jr z,.end
        cp (hl)
        jr nz,.no
        inc hl
        inc de
        jr .cmp
.end    ld a,(hl)
        or a
        jr z,.hit
        cp ' '
        jr z,.hit
.no     pop hl
.skip   ld a,(de)
        inc de
        or a
        jr nz,.skip
        inc de
        inc de
        jr .entry
.hit    pop af
        inc de
        ex de,hl
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a
        ex de,hl
        or a
        ret

; sh_top - IX = the innermost block; Z if there is none
sh_top: ld a,(iy+SH_CD)
        or a
        ret z
        push hl
        push de
        ld l,a
        ld h,0
        add hl,hl
        add hl,hl
        add hl,hl
        ld de,SH_CTL-CF_SIZE
        add hl,de
        call ivar
        push hl
        pop ix
        pop de
        pop hl
        or 1
        ret

; sh_active - Z if commands run here: no block, or the innermost one runs
sh_active:
        call sh_top
        ret z
        ld a,(ix+CF_ST)
        or a
        ret

; sh_push - a new block: A = its kind, C = its state. IX = the block.
sh_push:
        ld b,a
        ld a,(iy+SH_CD)
        cp CMAX
        jr nc,sh_stop
        inc (iy+SH_CD)
        ld (iy+SH_HN),0                 ; (the blocks are where the history was)
        call sh_top
        ld (ix+CF_KIND),b
        ld (ix+CF_ST),c
        ld a,(iy+SH_LOFF)
        ld (ix+CF_OFF),a
        ld a,(iy+SH_LOFF+1)
        ld (ix+CF_OFF+1),a
        ld a,(iy+SH_SEG)
        ld (ix+CF_SEG),a
        ld a,(iy+SH_LTOP)
        ld (ix+CF_LIST),a
        or a
        ret

; sh_pop - the innermost block ends (IX stays at it)
sh_pop: call sh_top
        ld a,(ix+CF_LIST)
        ld (iy+SH_LTOP),a
        dec (iy+SH_CD)
        ret

; sh_stop - an if or a loop that is wrong: say so, and end the script. CF=1.
sh_stop:
        ld hl,sh_s_block
        call eputs
        ld (iy+SH_JUMP),#FF
        scf
        ret

; sh_ifblk - IX = the innermost block, which must be an if (else the script stops)
sh_ifblk:
        call sh_top
        jr z,.bad
        ld a,(ix+CF_KIND)
        cp K_IF
        ret z
.bad    call sh_stop
        pop hl                          ; (not back to the keyword)
        ret

; sh_cond - HL = the commands of a condition: run them. Z if they succeeded.
sh_cond:
        call sh_run_line
        ld a,(iy+SH_STAT)
        or a
        ret

; sh_open - A = the kind of a new block, C = its state if it runs: the block, IX at it, HL kept.
; Where it does not run, or there is no room, it is opened dead (or the script stops) and
; sh_open returns to the keyword's caller: the keyword has nothing more to do.
sh_open:
        push hl
        push af
        call sh_active
        jr z,.run
        ld c,S_DEAD
.run    pop af
        call sh_push
        pop hl
        jr c,.out
        ld a,(ix+CF_ST)
        cp S_DEAD
        ret nz
.out    pop de
        ret

kw_if:  ld a,K_IF
        ld c,S_SEEK
        call sh_open
        call sh_cond
        ret nz
.run    call sh_top
        ld (ix+CF_ST),S_RUN
        ret

kw_elif:
        call sh_ifblk
        ld a,(ix+CF_ST)
        or a
        jr z,kw_done_if
        cp S_SEEK
        ret nz
        call sh_cond
        ret nz
        jr kw_if.run

kw_else:
        call sh_ifblk
        ld a,(ix+CF_ST)
        or a
        jr nz,.n
        ld (ix+CF_ST),S_DONE
        jr kw_do
.n      cp S_SEEK
        jr nz,kw_do
        ld (ix+CF_ST),S_RUN
kw_then:                                ; then, do: what follows is a segment
kw_do:  jp sh_ctl_seg

kw_done_if:
        ld (ix+CF_ST),S_DONE
        ret

kw_fi:  call sh_ifblk
        jp sh_pop

kw_while:
        ld a,K_WHILE
        jr kw_loop
kw_until:
        ld a,K_UNTIL
kw_loop:
        ld c,S_RUN
        call sh_open
        call sh_cond
        call sh_top
        ld a,(iy+SH_STAT)
        or a
        ld a,K_WHILE                    ; it succeeded: a while goes on
        jr z,.k
        ld a,K_UNTIL                    ; it failed: an until goes on
.k      cp (ix+CF_KIND)
        ret z
        ld (ix+CF_ST),S_BREAK
        ret

kw_for: ld a,K_FOR
        ld c,S_RUN
        call sh_open
        call sh_skipsp
        ld d,h
        ld e,l
        ld b,0
.name   ld a,(hl)
        call sh_isname
        jr c,.ne
        inc hl
        inc b
        jr .name
.ne     ld a,b
        or a
        jr z,.bad
        ld a,(hl)
        cp ' '
        jr nz,.bad
        ld (hl),0
        inc hl
        push hl
        ex de,hl
        call sh_lput                    ; the list: the name, the words, an empty word
        pop hl
        jr c,.full
        call sh_skipsp
        ld a,(hl)
        cp 'i'
        jr nz,.bad
        inc hl
        ld a,(hl)
        cp 'n'
        jr nz,.bad
        inc hl
        ld a,(hl)
        or a
        jr z,.words
        cp ' '
        jr nz,.bad
.words  call sh_expand
        call iv_sh_cmd
.w      call arg_next
        jr z,.last
        push hl
        ex de,hl
        call sh_lput
        pop hl
        jr c,.full
        jr .w
.last   ld hl,sh_s_nul
        call sh_lput
        jr c,.full
        call sh_top
        ld (ix+CF_IDX),0
        call sh_fnext
        ret z
        ld (ix+CF_ST),S_BREAK           ; no words: the loop does not run
        ret
.bad
.full   jp sh_stop

; sh_lput - HL = a string: onto SH_LIST, with its NUL. CF=1 if there is no room.
sh_lput:
        push hl
        ld l,(iy+SH_LTOP)
        ld h,0
        ld de,SH_LIST
        add hl,de
        call ivar
        ex de,hl
        pop hl
.c      ld a,(iy+SH_LTOP)
        cp LISTMAX
        ccf
        ret c
        inc (iy+SH_LTOP)
        ld a,(hl)
        ld (de),a
        inc hl
        inc de
        or a
        jr nz,.c
        ret

; sh_fnext - IX = a for block: its variable takes the next word. NZ if none is left.
sh_fnext:
        inc (ix+CF_IDX)
        ld l,(ix+CF_LIST)
        ld h,0
        ld de,SH_LIST
        add hl,de
        call ivar
        push hl                         ; the name
        ld a,(ix+CF_IDX)
        call field_n
        pop de
        ld a,(hl)
        or a
        jr z,.none
        push ix
        call sh_setz
        pop ix
        xor a
        ret
.none   or 1
        ret

kw_done:
        call sh_top
        jr z,.bad
        ld a,(ix+CF_KIND)
        cp K_WHILE
        jr c,.bad
        ld a,(ix+CF_ST)
        or a
        jr z,.again
        cp S_CONT
        jp nz,sh_pop                    ; the loop is over
.again  ld a,(ix+CF_KIND)
        cp K_FOR
        jr z,.for
        call sh_pop                     ; while, until: to the condition again
        ld a,(ix+CF_SEG)
        jr .jump
.for    ld (ix+CF_ST),S_RUN
        call sh_fnext
        jp nz,sh_pop
        ld a,(ix+CF_SEG)                ; for: to what follows it
        inc a
.jump   ld (iy+SH_JSEG),a
        ld a,(ix+CF_OFF)
        ld (iy+SH_JOFF),a
        ld a,(ix+CF_OFF+1)
        ld (iy+SH_JOFF+1),a
        ld (iy+SH_JUMP),1
        ret
.bad    jp sh_stop

kw_break:
        ld c,S_BREAK
        jr kw_brk
kw_continue:
        ld c,S_CONT
kw_brk: push bc
        call sh_active
        pop bc
        ret nz
        call sh_top
        ld b,(iy+SH_CD)
        ld de,-CF_SIZE
        jr z,.none
.find   ld a,(ix+CF_KIND)
        cp K_WHILE
        jr nc,.found
        ld (ix+CF_ST),S_DEAD            ; the ifs inside the loop end without running more
        add ix,de
        djnz .find
.none   jp sh_stop
.found  ld (ix+CF_ST),c
        ret

sh_kw:  db "if",0
        dw kw_if
        db "then",0
        dw kw_then
        db "elif",0
        dw kw_elif
        db "else",0
        dw kw_else
        db "fi",0
        dw kw_fi
        db "while",0
        dw kw_while
        db "until",0
        dw kw_until
        db "for",0
        dw kw_for
        db "do",0
        dw kw_do
        db "done",0
        dw kw_done
        db "break",0
        dw kw_break
        db "continue",0
        dw kw_continue
        db 0

; sh_exit - hang up on the jobs that are left and leave with $?
sh_exit:
        ld hl,SH_JOBS
        call ivar
        push hl
        pop ix
        ld b,NJOB
.loop   ld a,(ix+JB_STATE)
        or a
        jr z,.next
        push bc
        ld a,(ix+JB_PGID)
        ld c,SIGHUP
        ld b,1
        SYS NR_KILL
        ld a,(ix+JB_PGID)
        ld c,SIGCONT
        ld b,1
        SYS NR_KILL
        pop bc
.next   ld de,JB_SIZE
        add ix,de
        djnz .loop
        ld a,(iy+SH_STAT)
        SYS NR_EXIT

sh_tty: xor a
        ld b,TIOCSPGRP
        ld c,(iy+SH_PGID)
        SYS NR_IOCTL
        ret

sh_skipsp:
        ld a,(hl)
        cp ' '
        ret nz
        inc hl
        jr sh_skipsp

;-----------------------------------------------------------------------------
; environment
;-----------------------------------------------------------------------------
sh_env: SYS NR_GETUID
        ld (iy+SH_UID),e
        ld (iy+SH_UID+1),d
        push de
        call iv_sh_cmd
        ex de,hl
        pop hl
        call getpwuid
        jr c,.nouser
        push hl
        ld de,sh_n_user
        call sh_setz
        pop hl
        push hl
        ld a,2
        call field_n
        ld de,sh_n_uid
        call sh_setz
        pop hl
        push hl
        ld a,3
        call field_n
        ld de,sh_n_gid
        call sh_setz
        pop hl
        push hl
        ld a,5
        call field_n
        ld de,sh_n_home
        call sh_setz
        pop hl
        ld a,6
        call field_n
        ld de,sh_n_shell
        call sh_setz
.nouser ld hl,sh_v_path
        ld de,sh_n_path
        call sh_setz
        xor a
        ld b,TIOCGTTY
        SYS NR_IOCTL
        jr c,.notty
        push af
        call iv_sh_cmd
        push hl
        ex de,hl
        ld hl,sh_v_tty
        call strcpy
        pop hl
        pop af
        push af
        ld c,'1'
        cp NVT
        jr c,.con
        dec de
        dec de
        dec de
        ld a,'p'
        ld (de),a
        inc de
        inc de
        ld a,'s'
        ld (de),a
        inc de
        ld c,'0'-NVT
.con    pop af
        push af
        add a,c
        ld (de),a
        inc de
        xor a
        ld (de),a
        ld de,sh_n_tty
        call sh_setz
        pop af
        ld c,a                          ; desktop of the terminal (0: console)
        call iv_sh_cmd
        push hl
        ld a,SI_TERM
        SYS NR_SYSINFO
        pop hl
        push hl
        ld de,T_DESK
        add hl,de
        ld a,(hl)
        and #7F
        add a,'0'
        pop hl
        ld (hl),a
        inc hl
        ld (hl),0
        dec hl
        ld de,sh_n_desktop
        call sh_setz
.notty  ld hl,SH_HOST
        call ivar
        ex de,hl
        jp get_hostname

; sh_setz - DE = name (NUL terminated), HL = value
sh_setz:
        push hl
        ex de,hl
        call strlen
        ex de,hl
        ld b,c
        pop hl

; sh_setvar - DE = name, B = its length, HL = value
sh_setvar:
        ld (iy+SH_VN),e
        ld (iy+SH_VN+1),d
        ld (iy+SH_VL),b
        ld (iy+SH_VV),l
        ld (iy+SH_VV+1),h
        call sh_unset
        call iv_sh_vars                  ; the end of the list
.e1     ld a,(hl)
        or a
        jr z,.add
.e2     ld a,(hl)
        inc hl
        or a
        jr nz,.e2
        jr .e1
.add    ex de,hl
        ld l,(iy+SH_VV)
        ld h,(iy+SH_VV+1)
        call strlen
        ld a,(iy+SH_VL)
        add a,c
        add a,3
        ld c,a
        ld hl,SH_VARS+VARS_SIZE
        call ivar
        or a
        sbc hl,de
        ld a,h
        or a
        jp nz,.fits
        ld a,l
        cp c
        jp nc,.fits
.full   ld hl,sh_s_envfull
        jp eputs
.fits   ld l,(iy+SH_VN)
        ld h,(iy+SH_VN+1)
        ld b,(iy+SH_VL)
.name   ld a,(hl)
        ld (de),a
        inc hl
        inc de
        djnz .name
        ld a,CH_EQ
        ld (de),a
        inc de
        ld l,(iy+SH_VV)
        ld h,(iy+SH_VV+1)
        call strcpy
        inc de
        xor a
        ld (de),a
        ret

; sh_unset - DE = name, B = its length
sh_unset:
        call sh_find
        ret c
        ld d,h
        ld e,l
.skip   ld a,(hl)
        inc hl
        or a
        jr nz,.skip
.move   ld a,(hl)
        or a
        jr z,.moved
.mv1    ld a,(hl)
        ld (de),a
        inc hl
        inc de
        or a
        jr nz,.mv1
        jr .move
.moved  ld (de),a
        ret

; sh_find - DE = name, B = its length -> HL = "NAME=value". CF=1 if unset.
sh_find:
        call iv_sh_vars
.next   ld a,(hl)
        or a
        scf
        ret z
        push hl
        push de
        ld c,b
.cmp    ld a,(de)
        cp (hl)
        jr nz,.no
        inc hl
        inc de
        dec c
        jr nz,.cmp
        ld a,(hl)
        cp CH_EQ
        jr nz,.no
        pop de
        pop hl
        or a
        ret
.no     pop de
        pop hl
.skip   ld a,(hl)
        inc hl
        or a
        jr nz,.skip
        jr .next

; sh_isname - CF=0 if A may be part of a variable name
sh_isname:
        cp '_'
        ret z
        cp '0'
        ret c
        cp '9'+1
        jr c,.yes
        cp 'A'
        ret c
        cp 'Z'+1
        jr c,.yes
        cp 'a'
        ret c
        cp 'z'+1
        ccf
        ret
.yes    or a
        ret

;-----------------------------------------------------------------------------
; prompt and line editor
;-----------------------------------------------------------------------------
sh_prompt:
        ld de,sh_n_user
        ld b,4
        call sh_find
        jr c,.nouser
        ld de,5
        add hl,de
        call puts
.nouser ld a,'@'
        call putc
        ld hl,SH_HOST
        call ivar
        call puts
        ld a,':'
        call putc
        ld hl,UY_CWD
        call ivar
        call puts
        ld a,(iy+SH_UID)
        or (iy+SH_UID+1)
        ld a,'#'
        jr z,.put
        ld a,'$'
.put    call putc
        ld a,' '
        jp putc

; sh_tail - HL = address of the character under the cursor, BC = number of
; characters from there to the end of the line
sh_tail:
        call iv_sh_line
        ld c,(iy+SH_POS)
        ld b,0
        add hl,bc
        ld a,(iy+SH_LEN)
        sub c
        ld c,a
        ret

sh_write:
        ld a,1
        SYS NR_WRITE
        ret

sh_bs_n:                                ; A backspaces
        or a
        ret z
        ld b,a
.loop   ld a,8
        call putc
        djnz .loop
        ret

; sh_nch - A = the characters (UTF-8) in the C bytes at HL
sh_nch: ld b,c
        ld c,0
        inc b
.l      dec b
        jr z,.d
        ld a,(hl)
        inc hl
        and #C0
        cp #80
        jr z,.l
        inc c
        jr .l
.d      ld a,c
        ret

; sh_cprev - A = the bytes of the character left of the cursor
sh_cprev:
        call sh_tail
        ld b,0
.l      dec hl
        inc b
        ld a,b
        cp (iy+SH_POS)
        jr z,.d
        ld a,(hl)
        and #C0
        cp #80
        jr z,.l
.d      ld a,b
        ret

; sh_erase - take the edited line off the screen and empty it
sh_erase:
        call iv_sh_line
        push hl
        ld c,(iy+SH_POS)
        call sh_nch
        call sh_bs_n
        pop hl
        ld c,(iy+SH_LEN)
        call sh_nch
        or a
        ret z
        ld b,a
        push af
.sp     ld a,' '
        call putc
        djnz .sp
        pop af
        call sh_bs_n
        xor a
        ld (iy+SH_LEN),a
        ld (iy+SH_POS),a
        ret

sh_hist_ptr:                            ; A = index -> HL = entry
        ld l,a
        ld h,0
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,hl
        ld de,SH_HIST
        add hl,de
        jp ivar

; sh_readline - edit a line into SH_LINE. CF=1: end of input.
sh_readline:
        xor a
        ld (iy+SH_LEN),a
        ld (iy+SH_POS),a
; sh_editline - the same for a line that is in SH_LINE and on the screen
; already, the cursor behind it: SH_LEN and SH_POS are its length (edit)
sh_editline:
        xor a
        ld b,TIOCSFLAGS
        ld c,a                          ; raw, no echo: the shell draws
        SYS NR_IOCTL
        ld a,(iy+SH_HN)
        ld (iy+SH_HI),a
.key    call sh_edkey
        ret c
        cp 9
        jp z,.tab
        res 6,(iy+SH_TF)
        cp 13
        jp z,.enter
        cp 10
        jp z,.enter
        cp 127
        jp z,.bs
        cp 8
        jp z,.bs
        cp 3
        jp z,.ctrlc
        cp 4
        jp z,.ctrld
        cp 21
        jp z,.kill
        cp K_CLR
        jp z,.del
        cp K_LEFT
        jp z,.left
        cp K_RIGHT
        jp z,.right
        cp K_UP
        jp z,.up
        cp K_DOWN
        jp z,.down
        cp 32
        jr c,.key
        ld c,0
        cp 127
        jr c,.ins
        jr z,.key
        cp #C0                          ; UTF-8: the bytes of a character come together
        jr c,.key
        inc c
        cp #E0
        jr c,.ins
        inc c
        cp #F0
        jr c,.ins
        inc c
.ins    ld a,(iy+SH_POS)                ; insert at the cursor: the key, and C bytes more
        push af
        inc c
.byte   push bc
        ld a,(iy+SH_LEN)
        cp LMAX
        jr nc,.full
        call sh_tail
        push hl
        ld a,c
        or a
        jr z,.noshift
        add hl,bc
        ld d,h
        ld e,l
        dec hl
        lddr
.noshift
        pop hl
        ld a,(iy+SH_KEY)
        ld (hl),a
        inc (iy+SH_LEN)
        inc (iy+SH_POS)
.full   pop bc
        dec c
        jr z,.echo
        push bc
        call sh_edkey
        pop bc
        jr nc,.byte
        pop af
        scf                             ; (the end of input)
        ret
.echo   pop af                          ; from where the character starts to the end,
        ld e,(iy+SH_POS)                ; then back to behind it
        ld (iy+SH_POS),a
        push de
        call sh_tail
        call sh_write
        pop de
        ld (iy+SH_POS),e
        call sh_tail
        call sh_nch
        call sh_bs_n
        jp .key
.del    ld a,(iy+SH_POS)                ; CLR: delete under the cursor
        cp (iy+SH_LEN)
        jp nc,.key
        call .rt
.bs     ld a,(iy+SH_POS)                ; DEL: delete left of the cursor
        or a
        jp z,.key
        call sh_cprev                   ; (all the bytes of the character)
        push af
        call sh_tail
        pop af
        push af
        ld e,a
        ld d,0
        push hl
        or a
        sbc hl,de
        ex de,hl
        pop hl
        ld a,c
        or a
        jr z,.nomove
        ldir
.nomove pop af
        ld b,a
        ld a,(iy+SH_POS)
        sub b
        ld (iy+SH_POS),a
        ld a,(iy+SH_LEN)
        sub b
        ld (iy+SH_LEN),a
        ld a,8
        call putc
        call sh_tail
        ld a,c
        or a
        call nz,sh_write
        ld a,' '
        call putc
        call sh_tail
        call sh_nch
        inc a
        call sh_bs_n
        jp .key
.left   ld a,(iy+SH_POS)
        or a
        jp z,.key
        call sh_cprev
        ld b,a
        ld a,(iy+SH_POS)
        sub b
        ld (iy+SH_POS),a
        ld a,8
        call putc
        jp .key
.right  ld a,(iy+SH_POS)
        cp (iy+SH_LEN)
        call c,.rt
        jp .key
.rt     call sh_tail                    ; the character under the cursor, all its bytes,
        ld b,1                          ; and the cursor behind it
.rl     ld a,b
        cp c
        jr nc,.rw
        push hl
        ld e,b
        ld d,0
        add hl,de
        ld a,(hl)
        pop hl
        and #C0
        cp #80
        jr nz,.rw
        inc b
        jr .rl
.rw     ld c,b
        ld b,0
        push bc
        call sh_write
        pop bc
        ld a,(iy+SH_POS)
        add a,c
        ld (iy+SH_POS),a
        ret
.kill   call sh_erase
        jp .key
.tab    ld a,(nbanks)                   ; (with a RAM expansion: u1/tab.asm is memory
        cp 6                            ; for programs on a plain 6128)
        call nc,sh_tab
        jp .key
.up     ld a,(iy+SH_HI)
        or a
        jp z,.key
        dec (iy+SH_HI)
        jr .show
.down   ld a,(iy+SH_HI)
        cp (iy+SH_HN)
        jp nc,.key
        inc (iy+SH_HI)
.show   call sh_erase
        ld a,(iy+SH_HI)
        cp (iy+SH_HN)
        jp nc,.key                      ; below the newest: an empty line
        call sh_hist_ptr
        push hl
        call iv_sh_line
        ex de,hl
        pop hl
        call strcpy
        call iv_sh_line
        call strlen
        ld (iy+SH_LEN),c
        ld (iy+SH_POS),c
        ld a,c
        or a
        call nz,sh_write
        jp .key
.ctrlc  ld hl,sh_s_ctrlc
        call puts
        xor a
        ld (iy+SH_LEN),a
        ld (iy+SH_POS),a
        jr .done
.ctrld  ld a,(iy+SH_LEN)
        or a
        jp nz,.key
        scf
        ret
.enter  call sh_tail
        ld a,c
        or a
        call nz,sh_write
        call newline
.done   call iv_sh_line
        ld c,(iy+SH_LEN)
        ld b,0
        add hl,bc
        ld (hl),0
        or a
        ret

; sh_edkey - sh_getkey for the line editor: what TAB completed comes first,
; as if typed (SH_TF)
sh_edkey:
        ld a,(iy+SH_TF)
        and #3F
        jr z,sh_getkey
        call iv_sh_cmd
        ld e,a
        ld d,0
        add hl,de
        dec hl
        ld a,(hl)
        inc (iy+SH_TF)
        ld (iy+SH_KEY),a
        or a
        ret nz
        ld (iy+SH_TF),a
        jr sh_getkey

; sh_getkey - A = the next key, also left in SH_KEY. A terminal sends the
; cursor keys and CLR as ESC [ A B D C 3: they come back as K_UP K_DOWN
; K_LEFT K_RIGHT K_CLR. CF=1 at the end of input.
sh_getkey:
        call .byte
        ret c
        cp 27
        jr nz,.ok
        call .byte
        ret c
        cp '['
        jr nz,.ok
        call .byte
        ret c
        ld hl,sh_arrows
        ld b,5
        ld c,K_UP
.find   cp (hl)
        jr z,.arrow
        inc hl
        inc c
        djnz .find
        jr .ok
.arrow  ld a,c
        ld (iy+SH_KEY),a
.ok     or a
        ret
.byte   ld hl,SH_KEY
        call ivar
        ld bc,1
        xor a
        SYS NR_READ
        jr nc,.got
        cp EINTR
        jr z,.byte
        scf
        ret
.got    ld a,b
        or c
        scf
        ret z
        ld a,(iy+SH_KEY)
        or a
        ret
sh_arrows:
        db "ABDC3"

sh_addhist:
        ld a,(iy+SH_LEN)
        or a
        ret z
        cp 64
        ret nc
        ld a,(iy+SH_HN)
        cp HIST_N
        jr c,.room
        ld hl,SH_HIST+64                ; full: the oldest line goes
        call ivar
        push hl
        ld hl,SH_HIST
        call ivar
        ex de,hl
        pop hl
        ld bc,64*(HIST_N-1)
        ldir
        dec (iy+SH_HN)
.room   ld a,(iy+SH_HN)
        call sh_hist_ptr
        ex de,hl
        call iv_sh_line
        call strcpy
        inc (iy+SH_HN)
        ret

;-----------------------------------------------------------------------------
; parsing
;-----------------------------------------------------------------------------
; sh_q - HL = text: A = its next character outside quotes and brackets (those of $((1 & 2))), HL
; behind it. Z: the text has ended, and HL is at its NUL. Takes B.
sh_q:   ld a,(hl)
        or a
        ret z
        inc hl
        cp '('
        jr z,.par
        cp '"'
        jr z,.open
        cp 39
        ret nz
.open   ld b,a
.in     ld a,(hl)
        or a
        ret z
        inc hl
        cp b
        jr nz,.in
        jr sh_q
.par    call sh_q
        ret z
        cp ')'
        jr nz,.par
        jr sh_q

; sh_scan - HL = text, C = character to find outside quotes
; out: NZ and HL at the character, or Z and HL at the terminating NUL. Keeps DE.
sh_scan:
        call sh_q
        ret z
        cp c
        jr nz,sh_scan
        dec hl
        or a
        ret

; sh_run_line - HL = command line: pipelines joined by ; & && ||
sh_run_line:
        ld (iy+SH_OP),1
.seg    call sh_skipsp
        ld a,(hl)
        or a
        ret z
        cp '#'
        ret z
        push hl
        call sh_sep
        ld (iy+SH_NEXT),l
        ld (iy+SH_NEXT+1),h
        ld c,a                          ; what joins this command to the next
        pop hl
        ld a,(iy+SH_OP)                 ; and what joined the last one to it
        dec a
        jr z,.run
        dec a
        ld a,(iy+SH_STAT)
        jr nz,.or
        or a                            ; a && b: b only after a success
        jr nz,.skip
        jr .run
.or     or a                            ; a || b: b only after a failure
        jr z,.skip
.run    push bc
        call sh_pipeline
        pop bc
.skip   ld (iy+SH_OP),c
        ld l,(iy+SH_NEXT)
        ld h,(iy+SH_NEXT+1)
        ld a,h
        or l
        ret z
        jr .seg

; sh_sep - HL = command line: cut it at the first ; & && or || outside quotes, and SH_BG = 1 if that
; was a &. out: HL = what follows (0: nothing), A = 1 ; or & 2 && 3 ||
sh_sep: ld (iy+SH_BG),0
.loop   call sh_q
        ld c,1
        jr z,.none
        cp ';'
        jr z,.cut
        cp '&'
        jr z,.amp
        cp '|'
        jr nz,.loop
        cp (hl)
        jr nz,.loop
        inc c
        jr .two
.amp    cp (hl)
        jr z,.two
        dec hl
        dec hl
        ld a,(hl)
        inc hl
        inc hl
        cp '>'                          ; (2>&1, which is not done here, is no reason to cut)
        jr z,.loop
        ld (iy+SH_BG),c
        jr .cut
.two    inc c
        call .cut
        inc hl
        ret
.cut    dec hl
        ld (hl),0
        inc hl
        ld a,c
        ret
.none   ld h,a
        ld l,a
        ld a,c
        ret

; sh_emit - append A to the command being built
sh_emit:
        push hl
        dec (iy+SH_ROOM)
        jr nz,.ok
        inc (iy+SH_ROOM)
        pop hl
        ret
.ok     call sh_getdp
        ld (hl),a
        inc hl
        call sh_setdp
        pop hl
        ret
sh_getdp:  ld l,(iy+SH_DP)                 ; where the next character goes
        ld h,(iy+SH_DP+1)
        ret
sh_setdp:
        ld (iy+SH_DP),l
        ld (iy+SH_DP+1),h
        ret
sh_emits:                               ; append string DE
        ld a,(de)
        or a
        ret z
        call sh_emit
        inc de
        jr sh_emits

; sh_expand - HL = one stage of a pipeline -> SH_CMD with $NAME, $?, $$ and
; ~ replaced. Nothing is replaced between single quotes. If there is no room for
; all of it that is said, SH_CMD is empty and $? is 1.
sh_expand:
        push hl
        call iv_sh_cmd
        ld (iy+SH_DP),l
        ld (iy+SH_DP+1),h
        ld (iy+SH_ROOM),CMDMAX
        ld (iy+SH_GW),1
        pop hl
        ld c,0
.loop   ld a,(iy+SH_GW)                 ; at the start of a word: if it has
        or a                            ; wildcards, the names that fit take
        jr z,.char                      ; its place
        ld a,c
        and 3                           ; not between quotes
        jr nz,.char
        push bc
        call sh_glob
        pop bc
        jr nc,.loop
.char   ld a,(hl)
        or a
        jp z,.end
        ld (iy+SH_GW),0
        call sh_wend
        jr nz,.word
        ld (iy+SH_GW),1
.word   inc hl
        cp 39
        jr nz,.nq
        ld a,c
        xor 1
        ld c,a
        ld a,39
        jr .put
.nq     bit 0,c
        jr nz,.put
        cp '"'
        jr nz,.nd
        ld a,c
        xor 2
        ld c,a
        ld a,'"'
        jr .put
.nd     cp '$'
        jr z,.var
        cp '%'
        jr z,.job
        cp CH_TILDE
        jr nz,.put
        ld a,(hl)
        or a
        jr z,.home
        cp '/'
        jr z,.home
        cp ' '
        jr z,.home
        ld a,CH_TILDE
.put    call sh_emit
        jr .loop
.home   ld de,sh_n_home
        ld b,4
        jr .lookup
.arith  ld de,x_calc                    ; $((...))
        call sh_x
        jr nc,.loop
        ld a,'$'
        jr .put
.var    ld a,(hl)
        cp '('
        jr z,.arith
        cp '?'
        jr z,.stat
        cp '$'
        jr z,.pid
        call sh_isname
        ld a,'$'
        jr c,.put
        ld d,h
        ld e,l
        ld b,0
.nm     ld a,(hl)
        call sh_isname
        jr c,.lookup
        inc hl
        inc b
        jr .nm
.lookup push hl
        push bc
        call sh_find
        pop bc
        jr c,.none
.eq     ld a,(hl)
        inc hl
        cp CH_EQ
        jr nz,.eq
        ex de,hl
        call sh_emits
.none   pop hl
        jp .loop
.job    ld a,(hl)                       ; %n: the process group of job n
        sub '1'
        cp NJOB
        ld a,'%'
        jr nc,.put
        push ix
        push hl
        push bc
        ld a,(hl)
        sub '1'
        call sh_jobix
        ld e,(ix+JB_STATE)
        ld d,(ix+JB_PGID)
        pop bc
        pop hl
        pop ix
        ld a,e
        or a
        ld a,'%'
        jr z,.put
        inc hl
        ld a,d
        jr .num
.stat   inc hl
        ld a,(iy+SH_STAT)
        jr .num
.pid    inc hl
        ld a,(iy+SH_PID)
.num    push hl
        push bc
        ld e,a
        ld d,0
        ld hl,-6
        add hl,sp
        ld sp,hl
        ex de,hl
        call utoa
        ex de,hl
        call sh_emits
        ld hl,6
        add hl,sp
        ld sp,hl
        pop bc
        pop hl
        jp .loop
.end    call sh_getdp
        ld (hl),0
        ld a,(iy+SH_ROOM)
        dec a
        ret nz
        call iv_sh_cmd                  ; it is too long: cut short it would be another command
        ld (hl),a
        call sh_b_false
        jp sh_setvar.full

; sh_glob - HL = the start of a word. If its last path component has * or ?
; and names in that directory fit, they are emitted (with the directory as
; typed, spaces between) and HL moves behind the word: CF=0. Otherwise CF=1
; and the word is taken as it stands. Words with quotes or $ are left alone,
; and so are names that start with a dot unless the pattern does.
sh_glob:
        ld (iy+SH_GS),l
        ld (iy+SH_GS+1),h
        ld e,l
        ld d,h                          ; DE = start of the last component
        ld b,0                          ; wildcards in it
.scan   ld a,(hl)
        call sh_wend
        jr z,.scanned
        cp '"'
        jr z,.no
        cp 39
        jr z,.no
        cp '$'
        jr z,.no
        inc hl
        cp '/'
        jr nz,.wild
        ld a,b                          ; a wildcard in a directory's name:
        or a                            ; not done
        jr nz,.no
        ld e,l
        ld d,h
        jr .scan
.wild   cp '*'
        jr z,.is
        cp '?'
        jr nz,.scan
.is     inc b
        jr .scan
.no     call sh_getgs
        scf
        ret
.scanned
        ld a,b
        or a
        jr z,.no
        ld (iy+SH_GE),l
        ld (iy+SH_GE+1),h
        ld (iy+SH_GP),e
        ld (iy+SH_GP+1),d
        call sh_gpath                    ; the directory to search
        jr c,.no
        ld b,O_RDONLY
        SYS NR_OPEN
        jr c,.no
        ld (iy+SH_GFD),a
        call sh_getdp
        push hl                         ; the first of the names that fit goes here
.next   call iv_sh_gent
        ld a,(iy+SH_GFD)
        SYS NR_READDIR
        jp c,.done
        or a
        jr z,.done
        call iv_sh_gent
        ex de,hl
        ld l,(iy+SH_GP)
        ld h,(iy+SH_GP+1)
        ld a,(de)
        cp '.'
        jr nz,.try
        cp (hl)
        jr nz,.next
.try    call sh_match
        jr nz,.next
        call sh_getdp
        push hl                         ; the word, and a space, behind those that are there
        call sh_getgs
.pre    ld a,l
        cp (iy+SH_GP)
        jr z,.nm
        ld a,(hl)
        call sh_emit
        inc hl
        jr .pre
.nm     call iv_sh_gent
        ex de,hl
        call sh_emits
        ld a,' '
        call sh_emit
        pop de
        pop hl
        push hl
        ld a,(iy+SH_ROOM)               ; (no room for all of it: the command will not run)
        dec a
        jr z,.done
.cmp    ld a,l                          ; HL = one of the words, DE = the new one: which is first?
        cp e
        jr z,.next
        push de
        push hl
.same   ld a,(de)
        cp (hl)
        inc hl
        inc de
        jr z,.same
        pop bc
        pop de
        jr c,.here
        dec hl
.word   ld a,(hl)
        inc hl
        cp ' '
        jr nz,.word
        jr .cmp
.here   ld a,(de)                       ; it goes in front of that one, at BC: a character at a time,
        push de                         ; the words behind it one place up
        push bc
        ld h,d
        ld l,e
        or a
        sbc hl,bc
        ld b,h
        ld c,l
        ld h,d
        ld l,e
        dec hl
        lddr
        pop bc
        pop de
        ld (bc),a
        inc bc
        inc de
        cp ' '
        jr nz,.here
        jp .next
.done   ld a,(iy+SH_GFD)
        SYS NR_CLOSE
        pop de
        call sh_getdp
        ld a,l
        cp e
        jp z,.no                        ; (none)
        dec hl
        call sh_setdp                   ; the last space goes
        ld l,(iy+SH_GE)
        ld h,(iy+SH_GE+1)
        ld (iy+SH_GW),0
        or a
        ret

sh_getgs:
        ld l,(iy+SH_GS)                 ; the start of the word
        ld h,(iy+SH_GS+1)
        ret

; sh_gpath - the directory of the word at SH_GS whose last component starts at
; SH_GP -> SH_GDIR ("." when it has none), HL = it. CF=1: too long.
sh_gpath:
        ld e,(iy+SH_GP)
        ld d,(iy+SH_GP+1)
        call iv_sh_gdir                  ; the directory to search
        push hl
        ex de,hl                        ; DE = buffer, HL = pattern start
        ld c,l
        ld b,h
        call sh_getgs
        ld a,46
.dir    push af
        ld a,l
        cp c
        jr nz,.dc
        ld a,h
        cp b
        jr z,.dend
.dc     ld a,(hl)
        ld (de),a
        inc hl
        inc de
        pop af
        dec a
        jr nz,.dir
        pop hl
        scf
        ret
.dend   pop af
        pop hl                          ; HL = buffer
        push hl
        or a
        ex de,hl
        sbc hl,de                       ; length of the directory part
        ex de,hl
        ld a,e
        or a
        jr nz,.some
        ld (hl),'.'
        inc hl
        jr .term
.some   add hl,de
        dec a
        jr z,.term                      ; "/" alone stays
        dec hl                          ; drop the last slash
.term   ld (hl),0
        pop hl
        or a
        ret

; sh_wend - Z if A ends a word
sh_wend:
        or a
        ret z
        cp ' '
        ret z
        cp '|'
        ret z
        cp '<'
        ret z
        cp '>'
        ret z
        cp '&'
        ret

; sh_match - HL = pattern (ends where the word does; * any run, ? any one
; character), DE = name. Z if the name fits.
sh_match:
        ld a,(hl)
        call sh_wend
        jr z,.pend
        cp '*'
        jr z,.star
        ld b,a
        ld a,(de)
        or a
        jr z,.fail
        ld a,b
        cp '?'
        jr z,.adv
        ld a,(de)
        cp b
        ret nz
.adv    inc hl
        inc de
        jr sh_match
.pend   ld a,(de)
        or a
        ret
.fail   or 1
        ret
.star   inc hl
.try    push hl
        push de
        call sh_match
        pop de
        pop hl
        ret z
        ld a,(de)
        or a
        jr z,.fail
        inc de
        jr .try

; sh_redir - take "< file", "> file" and ">> file" out of SH_CMD and open
; the files: SH_RIN / SH_ROUT = descriptor or #FF. CF=1 after a failure
; (already reported).
sh_redir:
        ld (iy+SH_RIN),#FF
        ld (iy+SH_ROUT),#FF
        call iv_sh_cmd
        push hl
        ld c,'<'
        call sh_scan
        jr z,.out
        ld b,O_RDONLY
        call .open
        jr nc,.in
        pop hl
        ret
.in     ld (iy+SH_RIN),a
.out    pop hl
        ld c,'>'
        call sh_scan
        ret z
        ld b,O_WRONLY|O_CREAT|O_TRUNC
        inc hl
        ld a,(hl)
        dec hl
        cp '>'
        jr nz,.o1
        ld (hl),' '
        inc hl
        ld b,O_WRONLY|O_CREAT|O_APPEND
.o1     call .open
        ret c
        ld (iy+SH_ROUT),a
        or a
        ret
; HL = the operator, B = open flags -> A = descriptor
.open   ld (hl),' '
.sk     inc hl
        ld a,(hl)
        cp ' '
        jr z,.sk
        or a
        jr z,.syntax
        ld d,h
        ld e,l                          ; DE = file name
.word   ld a,(hl)
        or a
        jr z,.wend
        cp ' '
        jr z,.wend
        inc hl
        jr .word
.wend   ld c,a
        ld (hl),0
        push hl
        push bc
        push de
        ex de,hl
        ld de,#1B6                      ; rw-rw-rw- less the umask
        SYS NR_OPEN
        pop hl
        jr nc,.ok
        call perror
        pop bc
        pop hl
        scf
        ret
.ok     pop bc
        ex de,hl                        ; DE = start of the name
        pop hl
        ld (hl),c
        ex de,hl
        push af
.blank  ld a,l
        cp e
        jr nz,.b1
        ld a,h
        cp d
        jr z,.b2
.b1     ld (hl),' '
        inc hl
        jr .blank
.b2     pop af
        or a
        ret
.syntax ld hl,sh_s_syntax
        call eputs
        scf
        ret

;-----------------------------------------------------------------------------
; sh_pipeline - HL = "cmd | cmd | ...", SH_BG = 1: in the background
;-----------------------------------------------------------------------------
sh_pipeline:
        ld (iy+SH_CUR),l
        ld (iy+SH_CUR+1),h
        call strlen
        add hl,bc
.trim   ld a,b
        or c
        jr z,.trimmed
        dec hl
        dec bc
        ld a,(hl)
        cp ' '
        jr nz,.trimmed
        ld (hl),0
        jr .trim
.trimmed
        call sh_getcur
        ld d,1
.split  ld c,'|'
        call sh_scan
        jr z,.counted
        ld (hl),0
        inc hl
        inc d
        jr .split
.counted
        ld a,d
        cp 5
        jr c,.nst
        ld hl,sh_s_stages
        jp eputs
.nst    ld (iy+SH_NST),a
        ld (iy+SH_LEFT),a
        dec a
        jr nz,.job
        call sh_getcur                  ; one command: perhaps a builtin
        call sh_expand
        call iv_sh_cmd
        call sh_builtin
        ret nc
.job    call sh_newjob
        jr nc,.slot
        ld hl,sh_s_jobs
        jp eputs
.slot   ld (iy+SH_PREV),#FF
        call sh_cooked
.stage  call sh_getcur
        push hl
        call sh_expand
        pop hl
.adv    ld a,(hl)
        inc hl
        or a
        jr nz,.adv
        ld (iy+SH_CUR),l
        ld (iy+SH_CUR+1),h
        call sh_redir
        jp c,.abort
        ld a,(iy+SH_RIN)                ; standard input
        cp #FF
        jr nz,.infile
        ld a,(iy+SH_PREV)
        cp #FF
        jr nz,.in
        xor a
        jr .in
.infile ld e,a
        ld a,(iy+SH_PREV)
        cp #FF
        jr z,.in0
        push de
        SYS NR_CLOSE
        pop de
.in0    ld a,e
.in     ld (iy+SH_ATTR),a
        ld (iy+SH_PREV),#FF
        ld a,(iy+SH_LEFT)               ; standard output
        dec a
        jr z,.last
        SYS NR_PIPE
        jr c,.abort2
        ld (iy+SH_PREV),a
        ld a,(iy+SH_ROUT)
        cp #FF
        jr z,.usepipe
        push af
        ld a,b
        SYS NR_CLOSE
        pop af
        jr .out
.usepipe
        ld a,b
        jr .out
.last   ld a,(iy+SH_ROUT)
        cp #FF
        jr nz,.out
        ld a,1
.out    ld (iy+SH_ATTR+1),a
        ld (iy+SH_ATTR+2),2
        ld a,(ix+JB_NLIVE)
        or a
        ld a,0
        jr nz,.flags
        inc a                           ; the first process leads the group
        bit 0,(iy+SH_BG)                ; and in the foreground has the
        jr nz,.flags                    ; terminal from its start
        ld a,5
.flags  ld (iy+SH_ATTR+3),a
        ld hl,SH_ATTR
        call ivar
        ld b,h
        ld c,l
        call iv_sh_cmd
        xor a
        call run_cmd
        jr c,.error
        call sh_jobadd
        jr .closefds
.error  call sh_cmderr
.closefds
        ld a,(iy+SH_ATTR)
        or a
        jr z,.c1
        SYS NR_CLOSE
.c1     ld a,(iy+SH_ATTR+1)
        cp 1
        jr z,.c2
        SYS NR_CLOSE
.c2     dec (iy+SH_LEFT)
        jp nz,.stage
        jr .started
.abort2 ld a,(iy+SH_ATTR)               ; no pipe: drop what was opened
        or a
        jr z,.a2
        SYS NR_CLOSE
.a2     ld a,(iy+SH_ROUT)
        call sh_closeif
        jr .started
.abort  ld a,(iy+SH_RIN)
        call sh_closeif
        ld a,(iy+SH_PREV)
        call sh_closeif
.started
        ld a,(ix+JB_NLIVE)
        or a
        jr nz,.run
        ld (ix+JB_STATE),a              ; nothing could be started
        ld (iy+SH_JOB),#FF
        ld (iy+SH_STAT),127
        ret
.run    bit 0,(iy+SH_BG)
        jp z,sh_fg
        ld d,(iy+SH_JOB)
        call sh_jobno
        ld l,(ix+JB_PGID)
        ld h,0
        call put_dec
        call newline
        ld (iy+SH_JOB),#FF
        ld (iy+SH_STAT),0
        ret

sh_getcur:
        ld l,(iy+SH_CUR)                ; the stage to look at
        ld h,(iy+SH_CUR+1)
        ret

sh_closeif:
        cp #FF
        ret z
        SYS NR_CLOSE
        ret

; sh_cmderr - A = errno of a failed start, SH_CMD = the command
sh_cmderr:
        push af
        ld hl,sh_s_sh
        call eputs
        call iv_sh_cmd
        call arg_next
        jr nz,.word
        ld de,sh_s_sh+4
.word   ex de,hl
        pop af
        cp ENOENT
        jp nz,perror
        call eputs
        ld hl,sh_s_notfound
        jp eputs

;-----------------------------------------------------------------------------
; jobs
;-----------------------------------------------------------------------------
; sh_jobix - A = job number -> IX
sh_jobix:
        ld l,a
        ld h,0
        ld d,h
        ld e,l
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,de                       ; * JB_SIZE
        assert JB_SIZE == 17
        ld de,SH_JOBS
        add hl,de
        call ivar
        push hl
        pop ix
        ret

; sh_newjob - claim a job slot for the pipeline at SH_CUR: IX = job,
; SH_JOB = its number. CF=1 if all are taken.
sh_newjob:
        xor a
.loop   push af
        call sh_jobix
        pop af
        ld c,a
        ld a,(ix+JB_STATE)
        or a
        jr z,.free
        ld a,c
        inc a
        cp NJOB
        jr c,.loop
        scf
        ret
.free   ld (iy+SH_JOB),c
        ld (ix+JB_STATE),1
        xor a
        ld (ix+JB_NLIVE),a
        ld (ix+JB_PIDS),a
        ld (ix+JB_PIDS+1),a
        ld (ix+JB_PIDS+2),a
        ld (ix+JB_PIDS+3),a
        push ix
        pop hl
        ld bc,JB_NAME
        add hl,bc
        ex de,hl
        call sh_getcur
        ld b,JB_SIZE-JB_NAME-1
        call ap_strn
        or a
        ret

; sh_jobadd - A = pid just started for job IX
sh_jobadd:
        ld c,a
        ld a,(ix+JB_NLIVE)
        or a
        jr nz,.member
        ld (ix+JB_PGID),c
        jr .store
.member push bc
        ld a,c
        ld b,(ix+JB_PGID)
        SYS NR_SETPGID
        pop bc
.store  push ix
        pop hl
        ld de,JB_PIDS
        add hl,de
        ld e,(ix+JB_NLIVE)
        ld d,0
        add hl,de
        ld (hl),c
        inc (ix+JB_NLIVE)
        ret

; sh_jobline - "[n]  <text HL>  <name>" for job IX, number D
sh_jobline:
        call sh_jobno
        call puts
        push ix
        pop hl
        ld bc,JB_NAME
        add hl,bc
        call puts
        jp newline

; sh_jobno - "[n] " for job number D. Keeps all but A.
sh_jobno:
        ld a,'['
        call putc
        ld a,d
        add a,'1'
        call putc
        ld a,']'
        call putc
        ld a,' '
        jp putc

; sh_reaped - wait() reported A = pid, B = 0 exited / 1 stopped, C = status
sh_reaped:
        ld (iy+SH_WPID),a
        ld (iy+SH_WKIND),b
        ld (iy+SH_WSTAT),c
        ld d,0
.job    push de
        ld a,d
        call sh_jobix
        pop de
        ld a,(ix+JB_STATE)
        or a
        jr z,.next
        push ix
        pop hl
        ld bc,JB_PIDS
        add hl,bc
        ld b,4
        ld a,(iy+SH_WPID)
.pid    cp (hl)
        jr z,.found
        inc hl
        djnz .pid
.next   inc d
        ld a,d
        cp NJOB
        jr c,.job
        ret
.found  ld a,(iy+SH_WKIND)
        or a
        jr nz,.stopped
        ld (hl),a
        ld a,(iy+SH_WSTAT)
        ld (ix+JB_STAT),a
        dec (ix+JB_NLIVE)
        ret nz
        ld a,d
        cp (iy+SH_JOB)
        ret z                           ; the foreground job: sh_fg sees it
        ld hl,sh_s_done
        call sh_jobline
        ld (ix+JB_STATE),0
        ret
.stopped
        ld a,(ix+JB_STATE)
        cp 2
        ret z
        ld (ix+JB_STATE),2
        ld hl,sh_s_stopped
        jp sh_jobline

sh_reap:                                ; news from background jobs
.loop   xor a
        ld b,WNOHANG|WUNTRACED
        SYS NR_WAIT
        ret c
        or a
        ret z
        call sh_reaped
        jr .loop

; sh_cooked - line mode for the programs. Done before a job starts: once it
; runs, the terminal modes are its own business (login, su, top change them).
sh_cooked:
        xor a
        ld b,TIOCSFLAGS
        ld c,COOKED
        SYS NR_IOCTL
        ret

; sh_fg - give job IX (number SH_JOB) the terminal and wait until it has
; finished or stopped
sh_fg:  xor a
        ld b,TIOCSPGRP
        ld c,(ix+JB_PGID)
        SYS NR_IOCTL
.wait   xor a
        ld b,WUNTRACED
        SYS NR_WAIT
        jr c,.lost
        call sh_reaped
        ld a,(iy+SH_JOB)
        call sh_jobix
        ld a,(ix+JB_NLIVE)
        or a
        jr z,.finished
        ld a,(ix+JB_STATE)
        cp 2
        jr nz,.wait
        ld (iy+SH_STAT),128+SIGTSTP
        jr .done
.lost   ld a,(iy+SH_JOB)
        call sh_jobix
.finished
        ld a,(ix+JB_STAT)
        ld (iy+SH_STAT),a
        cp 128+SIGINT                   ; Ctrl+C: a script or a loop ends there too
        jr nz,.st
        ld (iy+SH_JUMP),#FF
.st     ld (ix+JB_STATE),0
.done   ld (iy+SH_JOB),#FF
        jp sh_tty

;-----------------------------------------------------------------------------
; builtins. Each gets HL = text behind its name and returns CF=0.
;-----------------------------------------------------------------------------
; sh_builtin - HL = expanded command. CF=1 if it is not a builtin.
sh_builtin:
        call sh_skipsp
        ld a,(hl)
        or a
        ret z
        push hl                         ; NAME=value ?
.an     ld a,(hl)
        call sh_isname
        jr c,.ae
        inc hl
        jr .an
.ae     pop de
        cp CH_EQ
        jr nz,.table
        ld a,l
        cp e
        jr z,.table
        ex de,hl
        jp sh_assign
.table  ex de,hl
        ld de,sh_bt
        call sh_lookup                  ; DE = the handler, HL = the arguments
        ret c
        push de
        ret

sh_bt:  db "cd",0
        dw sh_b_cd
        db "exit",0
        dw sh_b_exit
        db "logout",0
        dw sh_b_exit
        db "umask",0
        dw sh_b_umask
        db "export",0
        dw sh_b_export
        db "unset",0
        dw sh_b_unset
        db "env",0
        dw sh_b_env
        db "set",0
        dw sh_b_env
        db "jobs",0
        dw sh_b_jobs
        db "fg",0
        dw sh_b_fg
        db "bg",0
        dw sh_b_bg
        db "history",0
        dw sh_b_hist
        db ".",0
        dw sh_b_dot
        db "true",0
        dw sh_b_true
        db "false",0
        dw sh_b_false
        db "test",0
        dw sh_b_test
        db "[",0
        dw sh_b_lbr
        db 0

sh_b_true:
        ld (iy+SH_STAT),0
        or a
        ret
sh_b_false:
        ld (iy+SH_STAT),1
        or a
        ret

; test EXPR, [ EXPR ]: $? = 0 if EXPR holds, 1 if not, 2 if it makes no sense.
;   ! EXPR   -e -f -d FILE (is there, a file, a directory)   -z -n TEXT
;   A = B   A != B   A -eq -ne -lt -le -gt -ge B (whole numbers, -32768 to 32767)
sh_b_lbr:
        ld a,1                          ; the last word must be ]
        jr sh_test
sh_b_test:
        xor a
sh_test:
        ld (iy+SH_GN),a
        ld (iy+SH_GW),0                 ; the words, at most 8, their addresses in SH_GENT
.word   call arg_next
        jr z,.got
        push hl
        ld a,(iy+SH_GW)
        cp 8
        jr nc,.many
        inc (iy+SH_GW)
        add a,a
        ld l,a
        ld h,0
        push de
        ld de,SH_GENT
        add hl,de
        call ivar
        pop de
        ld (hl),e
        inc hl
        ld (hl),d
        pop hl
        jr .word
.many   pop hl
        jr .bad
.got    ld a,(iy+SH_GN)                 ; [ ... ]: the ] goes
        or a
        jr z,.none
        ld a,(iy+SH_GW)
        or a
        jr z,.bad
        dec a
        call .arg
        ld a,(hl)
        cp ']'
        jr nz,.bad
        inc hl
        ld a,(hl)
        or a
        jr nz,.bad
        dec (iy+SH_GW)
.none   ld (iy+SH_GN),0                 ; 1: not
        ld b,0                          ; B = the first word
        xor a
        call .arg
        ld a,(hl)
        cp '!'
        jr nz,.n1
        inc hl
        ld a,(hl)
        or a
        jr nz,.n1
        inc (iy+SH_GN)
        inc b
.n1     ld a,(iy+SH_GW)
        sub b                           ; A = words left
        jr z,.false
        dec a
        jr z,.one
        dec a
        jr z,.unary
        dec a
        jr z,.binary
.bad    ld (iy+SH_STAT),2
        or a
        ret
.one    ld a,b                          ; TEXT: not empty
        call .arg
        jr .n
.false  or 1
        jr .res
.unary  ld a,b                          ; -X ARG
        call .arg
        ld a,(hl)
        cp '-'
        jr nz,.bad
        inc hl
        ld e,(hl)
        inc hl
        ld a,(hl)
        or a
        jr nz,.bad
        ld a,b
        inc a
        call .arg                       ; HL = ARG
        ld a,e
        cp 'z'
        jr z,.z
        cp 'n'
        jr z,.n
        push bc
        push de
        call iv_sh_gdir
        ex de,hl
        ld a,b
        inc a
        call .arg
        push de
        SYS NR_STAT
        pop hl
        pop de
        pop bc
        jr c,.false
        inc hl
        ld a,(hl)                       ; the high byte of the mode
        and S_IFMT >> 8
        ld d,a
        ld a,e
        cp 'e'
        jr z,.true
        cp 'd'
        ld a,d
        jr z,.dir
        cp S_IFREG >> 8
        jr .res
.dir    cp S_IFDIR >> 8
        jr .res
.n      ld a,(hl)
        or a
        jr z,.false
.true   xor a
        jr .res
.z      ld a,(hl)
        or a
.res    ld a,0                          ; Z: it holds
        jr z,.r1
        inc a
.r1     xor (iy+SH_GN)              ; (!)
        ld (iy+SH_STAT),a
        or a
        ret
.binary ld a,b                          ; A OP B
        inc a
        call .arg
        ld de,sh_ops
        call sh_lookup                  ; DE = what holds: 4 less, 2 equal, 1 more; D = 1: text
        jr c,.bad
        push de
        ld a,b
        add a,2
        call .arg
        push hl                         ; B
        ld a,b
        call .arg
        ex de,hl                        ; DE = A
        pop hl
        pop bc                          ; C = what holds, B = text
        djnz .num
        call strcmp
        ld a,2
        jr z,.cmp
        dec a
        jr .cmp
.num    call op_nums
        ld a,2
        jr z,.cmp
        ld a,4
        jr c,.cmp
        ld a,1
.cmp    and c
        jp z,.false
        jr .true
.arg    push de                         ; A = a word's number -> HL = it
        add a,a
        ld l,a
        ld h,0
        ld de,SH_GENT
        add hl,de
        call ivar
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a
        pop de
        ret

; op_nums - DE, HL = two numbers as text: compared (Z equal, CF the first is less);
; the test is 2 if one is not a number (op_num leaves sh_test then)
op_nums:
        push hl
        ex de,hl
        call op_num
        pop hl
        push de
        call op_num
        pop hl                          ; HL = A, DE = B
        ld a,h
        xor #80
        ld h,a
        ld a,d
        xor #80
        ld d,a
        or a
        sbc hl,de
        ret
op_num: ld a,(hl)                       ; HL = text -> DE = its value
        cp '-'
        push af
        jr nz,.p
        inc hl
.p      call atoi
        jr c,.no
        ld a,(hl)
        or a
        jr nz,.no
        pop af
        ret nz
        ld hl,0
        or a
        sbc hl,de
        ex de,hl
        ret
.no     pop af
        pop af                          ; (out of op_nums too)
        pop af
        pop af
        jp sh_test.bad

sh_ops: db "=",0
        dw #0102
        db "!=",0
        dw #0105
        db "-eq",0
        dw 2
        db "-ne",0
        dw 5
        db "-lt",0
        dw 4
        db "-le",0
        dw 6
        db "-gt",0
        dw 1
        db "-ge",0
        dw 3
        db 0

; . file - run the file's lines in this shell
sh_b_dot:
        call arg_next
        jr z,.ok
        ex de,hl
        push hl
        call sh_source
        pop hl
.said                                   ; CF=1: A = errno, about HL
        jr nc,.ok
        ld (iy+SH_STAT),1
        call perror
.ok     or a
        ret

sh_b_cd:
        call arg_next
        jr nz,.go
        ld de,sh_n_home
        ld b,4
        call sh_find
        jr c,sh_b_dot.ok
        ld de,5
        add hl,de
        ex de,hl
.go     ex de,hl
        push hl
        SYS NR_CHDIR
        pop hl
        ld (iy+SH_STAT),0
        jr sh_b_dot.said

sh_b_exit:
        call sh_skipsp
        call atoi
        jp c,sh_exit
        ld (iy+SH_STAT),e
        jp sh_exit

sh_b_umask:
        call sh_skipsp
        ld a,(hl)
        or a
        jr z,.show
        call atoo
        ex de,hl
        SYS NR_UMASK
        or a
        ret
.show   ld hl,0
        SYS NR_UMASK
        push hl
        SYS NR_UMASK
        pop hl
        ld a,'0'
        call putc
        ld a,l
        rlca
        rlca
        and 3
        ld b,a
        ld a,h
        and 1
        rlca
        rlca
        or b
        call .digit
        ld a,l
        rrca
        rrca
        rrca
        call .digit
        ld a,l
        call .digit
        call newline
        or a
        ret
.digit  and 7
        add a,'0'
        jp putc

sh_b_export:
        call sh_skipsp
        ld a,(hl)
        or a
        jr z,sh_b_env

; sh_assign - HL = "NAME=value", value optionally quoted
sh_assign:
        ld d,h
        ld e,l
        ld b,0
.name   ld a,(hl)
        or a
        ret z
        cp CH_EQ
        jr z,.eq
        inc hl
        inc b
        jr .name
.eq     inc hl
        ld a,(hl)
        cp '"'
        jr z,.quoted
        cp 39
        jr nz,.plain
.quoted ld c,a
        inc hl
        push hl
.q1     ld a,(hl)
        or a
        jr z,.end
        cp c
        jr z,.end
        inc hl
        jr .q1
.plain  push hl
.p1     ld a,(hl)
        or a
        jr z,.end
        cp ' '
        jr z,.end
        inc hl
        jr .p1
.end    ld (hl),0
        pop hl
        call sh_setvar
        or a
        ret

sh_b_unset:
        call arg_next
        jr z,.ret
        ex de,hl
        call strlen
        ex de,hl
        ld b,c
        call sh_unset
.ret    or a
        ret

sh_b_env:
        call iv_sh_vars
.loop   ld a,(hl)
        or a
        ret z
        call puts
        call newline
        jr .loop

sh_b_hist:
        ld c,0
.loop   ld a,c
        cp (iy+SH_HN)
        jr nc,.done
        push bc
        call sh_hist_ptr
        call puts
        call newline
        pop bc
        inc c
        jr .loop
.done   or a
        ret

sh_b_jobs:
        ld d,0
.loop   push de
        ld a,d
        call sh_jobix
        pop de
        ld a,(ix+JB_STATE)
        or a
        jr z,.next
        ld hl,sh_s_running
        dec a
        jr z,.print
        ld hl,sh_s_stopped
.print  call sh_jobline
.next   inc d
        ld a,d
        cp NJOB
        jr c,.loop
        or a
        ret

; sh_jobarg - HL = "[%]n" or nothing (the newest job) -> A = number, IX = job
sh_jobarg:
        call sh_skipsp
        ld a,(hl)
        cp '%'
        jr nz,.digit
        inc hl
        ld a,(hl)
.digit  or a
        jr z,.newest
        sub '1'
        cp NJOB
        jr nc,.none
        jr .check
.newest ld a,NJOB
.down   dec a
        jp m,.none
        push af
        call sh_jobix
        pop af
        ld c,a
        ld a,(ix+JB_STATE)
        or a
        ld a,c
        jr z,.down
        ret
.check  push af
        call sh_jobix
        pop af
        ld c,a
        ld a,(ix+JB_STATE)
        or a
        ld a,c
        ret nz
.none   ld hl,sh_s_nojob
        call eputs
        scf
        ret

sh_cont:                                ; let job IX run again
        ld (ix+JB_STATE),1
        ld a,(ix+JB_PGID)
        ld c,SIGCONT
        ld b,1
        SYS NR_KILL
        ret

sh_b_fg:
        call sh_jobarg
        jr c,.ret
        ld (iy+SH_JOB),a
        push ix
        pop hl
        ld bc,JB_NAME
        add hl,bc
        call puts
        call newline
        call sh_cooked
        call sh_cont
        call sh_fg
.ret    or a
        ret

sh_b_bg:
        call sh_jobarg
        call nc,sh_cont
        or a
        ret

sh_n_user:      db "USER",0
sh_n_uid:       db "UID",0
sh_n_gid:       db "GID",0
sh_n_home:      db "HOME",0
sh_n_shell:     db "SHELL",0
sh_n_path:      db "PATH",0
sh_n_tty:       db "TTY",0
sh_n_desktop:   db "DESKTOP",0
sh_v_path:      db "/bin:/sbin",0
sh_p_profile:   db "/etc/profile",0
sh_p_dot:       db "/.profile",0
sh_v_tty:       db "/dev/tty",0
sh_s_exit:      db "exit",10,0
sh_s_ctrlc:     db "^C",10,0
sh_s_sh:        db "sh: ",0
sh_s_notfound:  db ": command not found",10,0
sh_s_syntax:    db "sh: file name expected",10,0
sh_s_stages:    db "sh: at most 4 commands",10,0
sh_s_jobs:      db "sh: too many jobs",10,0
sh_s_envfull:   db "sh: no room for it",10,0
sh_s_seek:      db "sh: no loops on floppy",10,0
sh_s_block:     db "sh: if or loop wrong",10
sh_s_nul:       db 0
sh_s_nojob:     db "sh: no such job",10,0
sh_s_done:      db " Done     ",0
sh_s_running:   db " Running  ",0
sh_s_stopped:   db " Stopped  ",0
