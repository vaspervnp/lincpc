;=============================================================================
; LinCPC user bank 2 - shared helpers and the file utilities
;   ls cat echo pwd cp mv rm mkdir rmdir touch head tail grep wc
;   chmod chown chgrp
;=============================================================================

; u_usage - HL = text: print it on stderr and exit with status 2
u_usage:
        call eputs
        ld a,2
        SYS NR_EXIT

; u_skip - HL = text: skip blanks. A = the character found.
u_skip: ld a,(hl)
        cp ' '
        ret nz
        inc hl
        jr u_skip

; u_strn - copy at most B characters of string HL to DE. DE -> the NUL.
u_strn: ld a,(hl)
        ld (de),a
        or a
        ret z
        inc hl
        inc de
        djnz u_strn
        xor a
        ld (de),a
        ret

; u_wordeq - HL = text, DE = name -> Z if the word at HL is the name
u_wordeq:
        push hl
.loop   ld a,(de)
        or a
        jr z,.end
        cp (hl)
        jr nz,.out
        inc hl
        inc de
        jr .loop
.end    ld a,(hl)
        cp ' '
        jr z,.out
        or a
.out    pop hl
        ret

; u_optn - HL = arguments, DE = default. Takes a leading "-n N" or "-N".
; out: DE = the number, HL behind the option
u_optn: call u_skip
        cp '-'
        ret nz
        inc hl
        ld a,(hl)
        cp 'n'
        jr nz,.num
        inc hl
        call u_skip
.num    jp atoi

;-----------------------------------------------------------------------------
; u_tree - HL = a path, DE = handler (HL = path; CF=1 A=errno): call the
; handler for the path and, if it is a directory, for everything below it.
; The private memory at TW_ENT (16 bytes) and TW_PATH (96) is used; one
; descriptor stays open per level. out: CF=1 A=errno of the first failure
; (the walk goes on). u_optR takes a leading -R off the arguments: Z if so.
;-----------------------------------------------------------------------------
TW_ENT          equ 136
TW_PATH         equ 152
TW_FN           equ 248                 ; 2: the handler
TW_ERR          equ 250

u_tree: push hl
        ld hl,TW_FN
        call ivar
        ld (hl),e
        inc hl
        ld (hl),d
        inc hl
        ld (hl),0
        ld hl,TW_PATH
        call ivar
        ex de,hl
        pop hl
        ld b,80
        call u_strn
        ex de,hl
        call .node
        ld hl,TW_ERR
        call ivar
        ld a,(hl)
        or a
        ret z
        scf
        ret
; the path in TW_PATH, HL = its end
.node   push hl
        ld hl,TW_PATH
        call ivar
        call .call
        call c,.err
        ld hl,TW_PATH
        call ivar
        ld b,O_RDONLY|O_DIR
        SYS NR_OPEN
        pop hl
        ret c                           ; not a directory, or not ours to read
        ld c,a
.loop   push hl
        push bc
        ld hl,TW_ENT
        call ivar
        ld a,c
        SYS NR_READDIR
        pop bc
        pop hl
        jr c,.done
        or a
        jr z,.done
        push hl
        push bc
        ld (hl),'/'
        inc hl
        ex de,hl
        ld hl,TW_ENT
        call ivar
        call strcpy
        ex de,hl
        call .node
        pop bc
        pop hl
        ld (hl),0
        jr .loop
.done   ld a,c
        SYS NR_CLOSE
        ret
.call   push hl
        ld hl,TW_FN
        call ivar
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a
        ex (sp),hl
        ret                             ; -> handler, which returns to .node
.err    push af
        ld hl,TW_ERR
        call ivar
        pop af
        ld (hl),a
        ld hl,TW_PATH
        call ivar
        jp perror

u_optR: call u_skip
        cp '-'
        ret nz
        inc hl
        ld a,(hl)
        cp 'R'
        jr nz,.no
        inc hl
        ld a,(hl)
        cp ' '
        ret z
.no     dec hl
        dec hl
        or 1
        ret

;-----------------------------------------------------------------------------
; each_arg - call a handler for every argument.
;   HL = arguments, BC = handler (HL = word; CF=1 A=errno to report),
;   DE = usage text for "no argument at all"
; out: A = exit status. The handler must keep IX.
;-----------------------------------------------------------------------------
each_arg:
        push bc
        pop ix
        push de
        call arg_next
        pop bc
        jr nz,.first
        ld h,b
        ld l,c
        jp u_usage
.first  ld c,0
.loop   push hl
        push bc
        ex de,hl
        push hl
        call .go
        pop hl
        jr nc,.ok
        call perror
        pop bc
        ld c,1
        push bc
.ok     pop bc
        pop hl
        push bc
        call arg_next
        pop bc
        jr nz,.loop
        ld a,c
        ret
.go     jp (ix)

;-----------------------------------------------------------------------------
; u_streams - run a filter over the named files, or stdin if there is none.
;   HL = arguments (options already taken), BC = handler, called with
;   IX = buffered reader (private data offset 0). out: A = exit status
;-----------------------------------------------------------------------------
US_RD           equ 0                   ; 68
US_H            equ 68                  ; 2
US_NAME         equ 70                  ; 2: file name, 0 for stdin
US_RC           equ 72
US_USER         equ 73

u_streams:
        ld (iy+US_H),c
        ld (iy+US_H+1),b
        ld (iy+US_RC),0
        push iy
        pop ix
        call arg_next
        jr nz,.loop
        xor a
        ld (ix+0),a
        ld (ix+1),a
        ld (iy+US_NAME),a
        ld (iy+US_NAME+1),a
        call .call
        jr .ret
.loop   push hl
        ld (iy+US_NAME),e
        ld (iy+US_NAME+1),d
        ex de,hl
        push hl
        ld b,O_RDONLY
        SYS NR_OPEN
        pop hl
        jr nc,.opened
        call perror
        ld (iy+US_RC),1
        jr .next
.opened ld (ix+0),a
        ld (ix+1),0
        call .call
        ld a,(ix+0)
        SYS NR_CLOSE
.next   pop hl
        call arg_next
        jr nz,.loop
.ret    ld a,(iy+US_RC)
        ret
.call   ld l,(iy+US_H)
        ld h,(iy+US_H+1)
        jp (hl)

; put_u32 - HL -> 32 bit value, A = field width (right aligned)
put_u32:
        ld c,a
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a
        ld b,0
.div    push bc
        xor a
        ld b,32
.bit    sla e
        rl d
        rl l
        rl h
        rla
        cp 10
        jr c,.nosub
        sub 10
        inc e
.nosub  djnz .bit
        pop bc
        add a,'0'
        push af
        inc b
        ld a,h
        or l
        or d
        or e
        jr nz,.div
        ld a,c
        sub b
        jr c,.out
        jr z,.out
        ld c,a
.pad    ld a,' '
        call putc
        dec c
        jr nz,.pad
.out    pop af
        call putc
        djnz .out
        ret

; put_fdate - HL -> FAT style time word and date word: "dd/MM/yyyy HH:MM"
put_fdate:
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld c,(hl)
        inc hl
        ld b,(hl)
        ld a,b
        or c
        jr nz,.dated
        ld hl,u_s_nodate
        jp puts
.dated  push de
        ld a,c
        and 31
        call put_dec2
        ld a,'/'
        call putc
        ld a,c
        rlca
        rlca
        rlca
        and 7
        ld l,a
        ld a,b
        and 1
        rlca
        rlca
        rlca
        or l
        call put_dec2
        ld a,'/'
        call putc
        ld a,b
        srl a
        ld l,a
        ld h,0
        ld de,1980
        add hl,de
        call put_dec
        ld a,' '
        call putc
        pop de
        ld a,d
        rrca
        rrca
        rrca
        and 31
        call put_dec2
        ld a,':'
        call putc
        ld a,e
        rlca
        rlca
        rlca
        and 7
        ld l,a
        ld a,d
        and 7
        rlca
        rlca
        rlca
        or l
        jp put_dec2
u_s_nodate:
        db "--/--/---- --:--",0

;-----------------------------------------------------------------------------
; ls [-l] [-a] [path...]
;-----------------------------------------------------------------------------
LS_FLAGS        equ 0                   ; bit 0 -l, bit 1 -a, bit 2 -d
LS_COL          equ 1
LS_PER          equ 2                   ; names per row
LS_FD           equ 3
LS_CNT          equ 4
LS_END          equ 5                   ; 2
LS_ST           equ 8                   ; 16
LS_ENT          equ 24                  ; 16
LS_PATH         equ 40                  ; 80
LS_NB           equ 120                 ; 128

cmd_ls: xor a
        ld (iy+LS_FLAGS),a
        ld (iy+LS_CNT),a
        push hl
        ld a,1
        ld b,TIOCGWINSZ
        SYS NR_IOCTL
        ld a,1                          ; not a terminal: one name per line
        jr c,.per
        ld a,b
        rrca
        rrca
        rrca
        rrca
        and 15
.per    ld (iy+LS_PER),a
        pop hl
.args   call arg_next
        jr z,.done
        ld a,(de)
        cp '-'
        jr nz,.path
.opt    inc de
        ld a,(de)
        or a
        jr z,.args
        cp 'l'
        jr nz,.o1
        set 0,(iy+LS_FLAGS)
.o1     cp 'd'
        jr nz,.o2
        set 2,(iy+LS_FLAGS)
.o2     cp 'a'
        jr nz,.opt
        set 1,(iy+LS_FLAGS)
        jr .opt
.path   push hl
        inc (iy+LS_CNT)
        ex de,hl
        call ls_one
        pop hl
        jr .args
.done   ld a,(iy+LS_CNT)
        or a
        jr nz,.ret
        ld hl,ls_s_dot
        call ls_one
.ret    xor a
        ret

ls_one: ex de,hl
        ld hl,LS_PATH
        call ivar
        ex de,hl
        push de
        ld b,62
        call u_strn
        ld (iy+LS_END),e
        ld (iy+LS_END+1),d
        call ls_stat
        pop hl
        jp c,perror
        bit 2,(iy+LS_FLAGS)             ; -d: a directory as itself
        jr nz,.self
        ld a,(iy+LS_ST+ST_MODE+1)
        and #F0
        cp S_IFDIR >> 8
        jr z,.dir
.self   call ls_entry
        jp ls_eol
.dir    push hl
        ld b,O_RDONLY
        SYS NR_OPEN
        pop hl
        jp c,perror
        ld (iy+LS_FD),a
        ld (iy+LS_COL),0
        ld l,(iy+LS_END)
        ld h,(iy+LS_END+1)
        dec hl
        ld a,(hl)
        inc hl
        cp '/'
        jr z,.loop
        ld (hl),'/'
        inc hl
        ld (iy+LS_END),l
        ld (iy+LS_END+1),h
.loop   ld hl,LS_ENT
        call ivar
        push hl
        ld a,(iy+LS_FD)
        SYS NR_READDIR
        pop hl
        jr c,.end
        or a
        jr z,.end
        ld a,(hl)
        cp '.'
        jr nz,.show
        bit 1,(iy+LS_FLAGS)
        jr z,.loop
.show   bit 0,(iy+LS_FLAGS)
        jr z,.entry
        push hl
        ld e,(iy+LS_END)
        ld d,(iy+LS_END+1)
        call strcpy
        call ls_stat
        pop hl
.entry  call ls_entry
        jr .loop
.end    ld a,(iy+LS_FD)
        SYS NR_CLOSE
        jp ls_eol

ls_stat:
        ld hl,LS_ST
        call ivar
        push hl
        ex de,hl
        ld hl,LS_PATH
        call ivar
        SYS NR_STAT
        pop hl
        ret nc
        push af
        ld b,16
.zero   ld (hl),0
        inc hl
        djnz .zero
        pop af
        ret

; ls_entry - HL = name; the stat data is in LS_ST
ls_entry:
        bit 0,(iy+LS_FLAGS)
        jr nz,.long
        ld a,(iy+LS_PER)
        cp 2
        jr c,.single
        ld a,16
        call puts_pad
        inc (iy+LS_COL)
        ld a,(iy+LS_COL)
        cp (iy+LS_PER)
        ret c
        ld (iy+LS_COL),0
        jp newline
.single call puts
        jp newline
.long   push hl
        call ls_mode
        ld l,(iy+LS_ST+ST_NLINK)
        ld h,0
        ld a,3
        call put_dec_w
        ld a,' '
        call putc
        ld l,(iy+LS_ST+ST_UID)
        ld h,(iy+LS_ST+ST_UID+1)
        call ls_namebuf
        call uid_name
        ld a,9
        call puts_pad
        ld l,(iy+LS_ST+ST_GID)
        ld h,(iy+LS_ST+ST_GID+1)
        call ls_namebuf
        call gid_name
        ld a,9
        call puts_pad
        ld hl,LS_ST+ST_SIZE
        call ivar
        ld a,7
        call put_u32
        ld a,' '
        call putc
        ld hl,LS_ST+ST_MTIME
        call ivar
        call put_fdate
        ld a,' '
        call putc
        pop hl
        call puts
        jp newline

ls_namebuf:  push hl
        ld hl,LS_NB
        call ivar
        ex de,hl
        pop hl
        ret

ls_eol: bit 0,(iy+LS_FLAGS)
        ret nz
        ld a,(iy+LS_COL)
        or a
        ret z
        ld (iy+LS_COL),0
        jp newline

; ls_mode - "drwxr-xr-x " with s / t for setuid, setgid and sticky
ls_mode:
        ld hl,LS_NB
        call ivar
        push hl
        ld e,(iy+LS_ST+ST_MODE)
        ld d,(iy+LS_ST+ST_MODE+1)
        ld a,d
        and #F0
        ld c,'d'
        cp S_IFDIR >> 8
        jr z,.type
        ld c,'c'
        cp S_IFCHR >> 8
        jr z,.type
        ld c,'p'
        cp S_IFIFO >> 8
        jr z,.type
        ld c,'-'
.type   ld (hl),c
        inc hl
        push de
        ld a,e                          ; BC = mode << 7: bit 8 on top
        srl a
        ld b,a
        ld a,d
        rrca
        and #80
        or b
        ld b,a
        ld a,e
        rrca
        and #80
        ld c,a
        ex de,hl
        ld h,b
        ld l,c
        ld bc,ls_s_rwx
        ld a,9
.bit    push af
        add hl,hl
        ld a,(bc)
        jr c,.set
        ld a,'-'
.set    ld (de),a
        inc de
        inc bc
        pop af
        dec a
        jr nz,.bit
        ld a,' '
        ld (de),a
        inc de
        xor a
        ld (de),a
        pop de
        pop hl
        bit 3,d
        ld a,3
        ld c,'s'
        call nz,.special
        bit 2,d
        ld a,6
        call nz,.special
        bit 1,d
        ld a,9
        ld c,'t'
        call nz,.special
        jp puts
.special
        push hl
        add a,l
        ld l,a
        jr nc,.nc
        inc h
.nc     ld a,(hl)
        cp 'x'
        ld a,c
        jr z,.store
        and #DF
.store  ld (hl),a
        pop hl
        ret
ls_s_rwx:
        db "rwxrwxrwx"
ls_s_dot:
        db ".",0

;-----------------------------------------------------------------------------
; cat [file...]      echo [-n] text      pwd
;-----------------------------------------------------------------------------
cmd_cat:
        call u_skip
        or a
        jr nz,.files
        call cat_fd
        xor a
        ret
.files  ld bc,cat_file
        ld de,0
        jp each_arg

cmd_echo:
        ld (iy+0),0
        call arg_next
        jr z,.end
        ld a,(de)
        cp '-'
        jr nz,.word
        inc de
        ld a,(de)
        dec de
        cp 'n'
        jr nz,.word
        ld (iy+0),1
        call arg_next
        jr z,.end
.word   push hl
        ex de,hl
        call puts
        pop hl
        call arg_next
        jr z,.end
        ld a,' '
        call putc
        jr .word
.end    ld a,(iy+0)
        or a
        call z,newline
        xor a
        ret

cmd_pwd:
        ld hl,UY_CWD
        call ivar
        call puts
        call newline
        xor a
        ret

;-----------------------------------------------------------------------------
; cp source destination      mv source destination
;-----------------------------------------------------------------------------
CP_SRC          equ 0
CP_DST          equ 2
CP_FD1          equ 4
CP_FD2          equ 5
CP_ST           equ 6                   ; 16
CP_PATH         equ 22                  ; 80
CP_BUF          equ 102                 ; 128

cp_args:                                ; DE = usage text
        push de
        call arg_next
        jr z,.usage
        ld (iy+CP_SRC),e
        ld (iy+CP_SRC+1),d
        call arg_next
        jr z,.usage
        ld (iy+CP_DST),e
        ld (iy+CP_DST+1),d
        pop de
        ret
.usage  pop hl
        jp u_usage

; cp_target - HL = the destination; a file moved or copied into a directory
; keeps its name
cp_target:
        ld hl,CP_ST
        call ivar
        ex de,hl
        ld l,(iy+CP_DST)
        ld h,(iy+CP_DST+1)
        push hl
        SYS NR_STAT
        pop hl
        ret c
        ld a,(iy+CP_ST+ST_MODE+1)
        and #F0
        cp S_IFDIR >> 8
        ret nz
        ex de,hl
        ld hl,CP_PATH
        call ivar
        push hl
        ex de,hl
        ld b,62
        call u_strn
        dec de
        ld a,(de)
        inc de
        cp '/'
        jr z,.slash
        ld a,'/'
        ld (de),a
        inc de
.slash  ld l,(iy+CP_SRC)
        ld h,(iy+CP_SRC+1)
        ld b,h
        ld c,l
.base   ld a,(hl)
        or a
        jr z,.based
        inc hl
        cp '/'
        jr nz,.base
        ld b,h
        ld c,l
        jr .base
.based  ld h,b
        ld l,c
        ld b,15
        call u_strn
        pop hl
        ret

cmd_cp: ld de,cp_s_usage
        call cp_args
        call cp_target
        push hl
        ld l,(iy+CP_SRC)
        ld h,(iy+CP_SRC+1)
        push hl
        ld b,O_RDONLY
        SYS NR_OPEN
        pop hl
        jp c,die
        ld (iy+CP_FD1),a
        ld hl,CP_ST
        call ivar
        ex de,hl
        SYS NR_FSTAT
        pop hl
        push hl
        ld e,(iy+CP_ST)
        ld a,(iy+CP_ST+1)
        and 1
        ld d,a
        ld b,O_WRONLY|O_CREAT|O_TRUNC
        SYS NR_OPEN
        pop hl
        jp c,die
        ld (iy+CP_FD2),a
.loop   ld hl,CP_BUF
        call ivar
        push hl
        ld a,(iy+CP_FD1)
        ld bc,128
        SYS NR_READ
        pop hl
        jr c,.error
        ld a,b
        or c
        ret z                           ; A = 0: done
        ld a,(iy+CP_FD2)
        SYS NR_WRITE
        jr nc,.loop
.error  ld hl,cp_s_cp
        jp die

cmd_mv: ld de,mv_s_usage
        call cp_args
        call cp_target
        ex de,hl
        ld l,(iy+CP_SRC)
        ld h,(iy+CP_SRC+1)
        SYS NR_RENAME
        ld hl,mv_s_mv
        jp c,die
        xor a
        ret

;-----------------------------------------------------------------------------
; rm [-r] [-f] file...    mkdir dir...    rmdir dir...    touch file...
;-----------------------------------------------------------------------------
RM_FLAGS        equ 0                   ; bit 0 -r, bit 1 -f
RM_ENT          equ 4                   ; 16
RM_PATH         equ 20                  ; 96

cmd_rm: ld (iy+RM_FLAGS),0
.opt    call u_skip
        cp '-'
        jr nz,.go
.letter inc hl
        ld a,(hl)
        or a
        jr z,.go
        cp ' '
        jr z,.opt
        cp 'r'
        jr nz,.f
        set 0,(iy+RM_FLAGS)
.f      cp 'f'
        jr nz,.letter
        set 1,(iy+RM_FLAGS)
        jr .letter
.go     ld bc,rm_one
        ld de,rm_s_usage
        jp each_arg

rm_one: push hl
        SYS NR_UNLINK
        pop hl
        ret nc
        cp ENOENT
        jr nz,.other
        bit 1,(iy+RM_FLAGS)
        scf
        ret z
        or a                            ; -f: a missing file is fine
        ret
.other  cp EISDIR
        scf
        ret nz
        bit 0,(iy+RM_FLAGS)
        scf
        ret z
        ex de,hl                        ; -r: the directory and its contents
        ld hl,RM_PATH
        call ivar
        ex de,hl
        ld b,80
        call u_strn
        ex de,hl

; rm_tree - remove the directory in RM_PATH; HL = the end of its path
rm_tree:
        push hl
        ld hl,RM_PATH
        call ivar
        ld b,O_RDONLY
        SYS NR_OPEN
        pop hl
        ret c
        ld c,a
.loop   push hl
        push bc
        ld hl,RM_ENT
        call ivar
        ld a,c
        SYS NR_READDIR
        pop bc
        pop hl
        jr c,.done
        or a
        jr z,.done
        push hl
        ld hl,RM_ENT
        call ivar
        ld a,(hl)
        cp '.'
        jr nz,.name
        inc hl
        ld a,(hl)
        or a
        jr z,.skip
        cp '.'
        jr nz,.name
        inc hl
        ld a,(hl)
        or a
        jr z,.skip
.name   pop hl
        push hl
        push bc
        ld (hl),'/'
        inc hl
        ex de,hl
        ld hl,RM_ENT
        call ivar
        call strcpy
        push de
        ld hl,RM_PATH
        call ivar
        SYS NR_UNLINK
        pop hl
        jr nc,.next
        cp EISDIR
        call z,rm_tree
.next   pop bc
        pop hl
        ld (hl),0
        jr .loop
.skip   pop hl
        jr .loop
.done   push hl
        ld a,c
        SYS NR_CLOSE
        ld hl,RM_PATH
        call ivar
        SYS NR_RMDIR
        pop hl
        ret

cmd_mkdir:
        ld bc,.one
        ld de,mk_s_usage
        jp each_arg
.one    ld de,#1FF
        SYS NR_MKDIR
        ret

cmd_rmdir:
        ld bc,.one
        ld de,rd_s_usage
        jp each_arg
.one    SYS NR_RMDIR
        ret

cmd_touch:
        ld bc,.one
        ld de,to_s_usage
        jp each_arg
.one    ld b,O_WRONLY|O_CREAT
        ld de,#1B6
        SYS NR_OPEN
        ret c
        SYS NR_CLOSE
        or a
        ret

;-----------------------------------------------------------------------------
; head [-n N] [file...]
;-----------------------------------------------------------------------------
HD_N            equ US_USER
HD_LEFT         equ US_USER+1
HD_LINE         equ US_USER+2           ; 128

cmd_head:
        ld de,10
        call u_optn
        ld (iy+HD_N),e
        ld bc,.one
        jp u_streams
.one    ld a,(iy+HD_N)
        ld (iy+HD_LEFT),a
.loop   ld a,(iy+HD_LEFT)
        or a
        ret z
        ld hl,HD_LINE
        call ivar
        push hl
        ld b,128
        call rd_line
        pop hl
        ret c
        call puts
        call newline
        dec (iy+HD_LEFT)
        jr .loop

;-----------------------------------------------------------------------------
; tail [-n N] [file...]   (works on the last 512 bytes of the input)
;-----------------------------------------------------------------------------
TL_N            equ US_USER
TL_L            equ US_USER+1
TL_W            equ US_USER+2           ; 2: write index
TL_TOT          equ US_USER+4           ; 2: bytes held (up to 512)
TL_RING         equ US_USER+6           ; 512

cmd_tail:
        ld de,10
        call u_optn
        ld (iy+TL_N),e
        ld bc,.one
        jp u_streams
.one    xor a
        ld (iy+TL_W),a
        ld (iy+TL_W+1),a
        ld (iy+TL_TOT),a
        ld (iy+TL_TOT+1),a
.read   call rd_getc
        jr c,.eof
        ld e,(iy+TL_W)
        ld d,(iy+TL_W+1)
        ld hl,TL_RING
        call ivar
        add hl,de
        ld (hl),a
        inc de
        res 1,d
        ld (iy+TL_W),e
        ld (iy+TL_W+1),d
        bit 1,(iy+TL_TOT+1)
        jr nz,.read
        inc (iy+TL_TOT)
        jr nz,.read
        inc (iy+TL_TOT+1)
        jr .read
.eof    ld c,(iy+TL_TOT)                ; BC = characters not yet looked at
        ld b,(iy+TL_TOT+1)
        ld e,(iy+TL_W)                  ; DE = index, walking backwards
        ld d,(iy+TL_W+1)
        ld a,(iy+TL_N)
        ld (iy+TL_L),a
.scan   ld a,b
        or c
        jr z,.print
        dec de
        ld a,d
        and 1
        ld d,a
        ld hl,TL_RING
        call ivar
        add hl,de
        ld a,(hl)
        cp 10
        jr nz,.count
        ld l,(iy+TL_TOT)
        ld h,(iy+TL_TOT+1)
        or a
        sbc hl,bc
        ld a,h
        or l
        jr z,.count                     ; the newline that ends the input
        dec (iy+TL_L)
        jr nz,.count
        inc de                          ; start behind this newline
        res 1,d
        jr .print
.count  dec bc
        jr .scan
.print  ld l,(iy+TL_TOT)
        ld h,(iy+TL_TOT+1)
        or a
        sbc hl,bc
        ld b,h
        ld c,l                          ; BC = characters to print
.out    ld a,b
        or c
        ret z
        push bc
        ld hl,512                       ; how many lie before the ring wraps?
        or a
        sbc hl,de
        pop bc
        push hl
        or a
        sbc hl,bc
        pop hl
        jr c,.part
        ld h,b
        ld l,c
.part   push bc                         ; HL = length of this piece
        push hl
        ld b,h
        ld c,l
        ld hl,TL_RING
        call ivar
        add hl,de
        ld a,1
        SYS NR_WRITE
        pop de                          ; piece
        pop hl                          ; total
        or a
        sbc hl,de
        ld b,h
        ld c,l
        ld de,0                         ; the rest starts at the ring's base
        jr .out

;-----------------------------------------------------------------------------
; grep [-i] [-v] [-n] [-c] text [file...]     (plain text, no patterns)
;-----------------------------------------------------------------------------
GR_FLAGS        equ US_USER             ; bit 0 -v, 1 -i, 2 -n, 3 -c
GR_PAT          equ US_USER+1           ; 2
GR_CNT          equ US_USER+3           ; 2
GR_LN           equ US_USER+5           ; 2
GR_ANY          equ US_USER+7
GR_LINE         equ US_USER+8           ; 128

cmd_grep:
        xor a
        ld (iy+GR_FLAGS),a
        ld (iy+GR_ANY),a
.opt    call u_skip
        cp '-'
        jr nz,.pattern
.letter inc hl
        ld a,(hl)
        or a
        jr z,.pattern
        cp ' '
        jr z,.opt
        ld c,1
        cp 'v'
        jr z,.set
        ld c,2
        cp 'i'
        jr z,.set
        ld c,4
        cp 'n'
        jr z,.set
        ld c,8
        cp 'c'
        jr nz,.letter
.set    ld a,(iy+GR_FLAGS)
        or c
        ld (iy+GR_FLAGS),a
        jr .letter
.pattern
        call arg_next
        jr nz,.have
        ld hl,gr_s_usage
        jp u_usage
.have   ld (iy+GR_PAT),e
        ld (iy+GR_PAT+1),d
        bit 1,(iy+GR_FLAGS)
        jr z,.run
.lower  ld a,(de)
        or a
        jr z,.run
        call gr_fold
        ld (de),a
        inc de
        jr .lower
.run    ld bc,gr_file
        call u_streams
        or a
        ret nz                          ; 1: a file could not be read
        ld a,(iy+GR_ANY)
        xor 1                           ; 0 if something matched
        ret

gr_file:
        xor a
        ld (iy+GR_CNT),a
        ld (iy+GR_CNT+1),a
        ld (iy+GR_LN),a
        ld (iy+GR_LN+1),a
.line   ld hl,GR_LINE
        call ivar
        push hl
        ld b,128
        call rd_line
        pop hl
        jr c,.eof
        inc (iy+GR_LN)
        jr nz,.nc
        inc (iy+GR_LN+1)
.nc     push hl
        call gr_match
        pop hl
        ld a,0
        jr nz,.sel
        inc a
.sel    xor (iy+GR_FLAGS)               ; -v turns the answer round
        rrca
        jr nc,.line
        ld (iy+GR_ANY),1
        inc (iy+GR_CNT)
        jr nz,.nc2
        inc (iy+GR_CNT+1)
.nc2    bit 3,(iy+GR_FLAGS)
        jr nz,.line
        bit 2,(iy+GR_FLAGS)
        jr z,.text
        push hl
        ld l,(iy+GR_LN)
        ld h,(iy+GR_LN+1)
        call put_dec
        ld a,':'
        call putc
        pop hl
.text   call puts
        call newline
        jr .line
.eof    bit 3,(iy+GR_FLAGS)
        ret z
        ld l,(iy+GR_CNT)
        ld h,(iy+GR_CNT+1)
        call put_dec
        jp newline

; gr_match - HL = line -> Z if it contains the text
gr_match:
.pos    ld e,(iy+GR_PAT)
        ld d,(iy+GR_PAT+1)
        push hl
.cmp    ld a,(de)
        or a
        jr z,.hit
        ld c,a
        ld a,(hl)
        or a
        jr z,.end
        call gr_fold
        cp c
        jr nz,.miss
        inc hl
        inc de
        jr .cmp
.miss   pop hl
        inc hl
        jr .pos
.end    pop hl
        or 1
        ret
.hit    pop hl
        xor a
        ret

gr_fold:                                ; with -i: A in lower case
        bit 1,(iy+GR_FLAGS)
        ret z
        cp 'A'
        ret c
        cp 'Z'+1
        ret nc
        or #20
        ret

;-----------------------------------------------------------------------------
; wc [-l] [-w] [-c] [file...]
;-----------------------------------------------------------------------------
WC_FLAGS        equ US_USER             ; bit 0 lines, 1 words, 2 characters
WC_L            equ US_USER+1           ; 2
WC_W            equ US_USER+3           ; 2
WC_C            equ US_USER+5           ; 4
WC_INW          equ US_USER+9

cmd_wc: ld (iy+WC_FLAGS),0
.opt    call u_skip
        cp '-'
        jr nz,.run
.letter inc hl
        ld a,(hl)
        or a
        jr z,.run
        cp ' '
        jr z,.opt
        ld c,1
        cp 'l'
        jr z,.set
        ld c,2
        cp 'w'
        jr z,.set
        ld c,4
        cp 'c'
        jr nz,.letter
.set    ld a,(iy+WC_FLAGS)
        or c
        ld (iy+WC_FLAGS),a
        jr .letter
.run    ld a,(iy+WC_FLAGS)
        or a
        jr nz,.go
        ld (iy+WC_FLAGS),7
.go     ld bc,wc_file
        jp u_streams

wc_file:
        push hl
        ld hl,WC_L
        call ivar
        ld b,9
.zero   ld (hl),0
        inc hl
        djnz .zero
        pop hl
.char   call rd_getc
        jr c,.eof
        inc (iy+WC_C)
        jr nz,.c1
        inc (iy+WC_C+1)
        jr nz,.c1
        inc (iy+WC_C+2)
.c1     cp 10
        jr nz,.c2
        inc (iy+WC_L)
        jr nz,.c2
        inc (iy+WC_L+1)
.c2     cp 33
        jr nc,.inword
        ld (iy+WC_INW),0
        jr .char
.inword ld a,(iy+WC_INW)
        or a
        jr nz,.char
        ld (iy+WC_INW),1
        inc (iy+WC_W)
        jr nz,.char
        inc (iy+WC_W+1)
        jr .char
.eof    bit 0,(iy+WC_FLAGS)
        jr z,.w
        ld l,(iy+WC_L)
        ld h,(iy+WC_L+1)
        ld a,7
        call put_dec_w
.w      bit 1,(iy+WC_FLAGS)
        jr z,.c
        ld l,(iy+WC_W)
        ld h,(iy+WC_W+1)
        ld a,7
        call put_dec_w
.c      bit 2,(iy+WC_FLAGS)
        jr z,.name
        ld hl,WC_C
        call ivar
        ld a,8
        call put_u32
.name   ld l,(iy+US_NAME)
        ld h,(iy+US_NAME+1)
        ld a,h
        or l
        jr z,.nl
        ld a,' '
        call putc
        call puts
.nl     jp newline

;-----------------------------------------------------------------------------
; chmod mode file...   mode: octal, or [ugoa][+-=][rwxst]
;-----------------------------------------------------------------------------
CM_MODE         equ 0                   ; 2
CM_WHO          equ 2                   ; 2
CM_BITS         equ 4                   ; 2
CM_OP           equ 6
CM_SYM          equ 7
CM_ST           equ 8                   ; 16

cmd_chmod:
        call u_optR
        ld bc,cm_one
        jr nz,.mode
        ld bc,cm_tree
.mode   push bc
        call arg_next
        pop bc
        jr z,.usage
        push bc
        push hl
        ex de,hl
        call cm_parse
        pop hl
        pop bc
        jr c,.usage
        ld de,cm_s_usage
        jp each_arg
.usage  ld hl,cm_s_usage
        jp u_usage

cm_parse:
        xor a
        ld (iy+CM_SYM),a
        ld (iy+CM_WHO),a
        ld (iy+CM_WHO+1),a
        ld (iy+CM_BITS),a
        ld (iy+CM_BITS+1),a
        ld a,(hl)
        sub '0'
        cp 8
        jr nc,.who
        call atoo
        ld (iy+CM_MODE),e
        ld (iy+CM_MODE+1),d
        ld a,(hl)
        or a
        ret z
        scf
        ret
.who    ld (iy+CM_SYM),1
.w1     ld a,(hl)
        push hl
        ld hl,CM_WHO
        call ivar
        ex de,hl
        ld hl,cm_t_who
        call cm_or
        pop hl
        jr c,.op
        inc hl
        jr .w1
.op     ld a,(iy+CM_WHO)
        or (iy+CM_WHO+1)
        jr nz,.haswho
        ld (iy+CM_WHO),#FF
        ld (iy+CM_WHO+1),#0F
.haswho ld a,(hl)
        cp 43                           ; +
        jr z,.opok
        cp 45                           ; -
        jr z,.opok
        cp CH_EQ
        scf
        ret nz
.opok   ld (iy+CM_OP),a
        inc hl
.perm   ld a,(hl)
        or a
        ret z
        push hl
        ld hl,CM_BITS
        call ivar
        ex de,hl
        ld hl,cm_t_perm
        call cm_or
        pop hl
        ret c
        inc hl
        jr .perm

; cm_or - A = letter, HL = table, DE -> word: or the letter's mask into it.
; CF=1 if the table does not know the letter.
cm_or:  ld c,a
.loop   ld a,(hl)
        or a
        scf
        ret z
        cp c
        jr z,.hit
        inc hl
        inc hl
        inc hl
        jr .loop
.hit    inc hl
        ld a,(de)
        or (hl)
        ld (de),a
        inc hl
        inc de
        ld a,(de)
        or (hl)
        ld (de),a
        or a
        ret
cm_t_who:
        db "u"
        dw #9C0
        db "g"
        dw #438
        db "o"
        dw #207
        db "a"
        dw #FFF
        db 0
cm_t_perm:
        db "r"
        dw #124
        db "w"
        dw #092
        db "x"
        dw #049
        db "s"
        dw #C00
        db "t"
        dw #200
        db 0

cm_tree:
        ld de,cm_one                    ; -R: the argument and all below it
        jp u_tree
cm_one: bit 0,(iy+CM_SYM)
        jr z,.plain
        push hl
        ex de,hl
        ld hl,CM_ST
        call ivar
        ex de,hl
        SYS NR_STAT
        pop hl
        ret c
        ld a,(iy+CM_BITS)
        and (iy+CM_WHO)
        ld e,a
        ld a,(iy+CM_BITS+1)
        and (iy+CM_WHO+1)
        ld d,a                          ; DE = the bits meant
        ld c,(iy+CM_ST)
        ld a,(iy+CM_ST+1)
        and #0F
        ld b,a                          ; BC = the mode now
        ld a,(iy+CM_OP)
        cp 43
        jr z,.add
        cp 45
        jr z,.sub
        ld a,(iy+CM_WHO)
        cpl
        and c
        ld c,a
        ld a,(iy+CM_WHO+1)
        cpl
        and b
        ld b,a
.add    ld a,c
        or e
        ld e,a
        ld a,b
        or d
        ld d,a
        jr .set
.sub    ld a,e
        cpl
        and c
        ld e,a
        ld a,d
        cpl
        and b
        ld d,a
.set    SYS NR_CHMOD
        ret
.plain  ld e,(iy+CM_MODE)
        ld d,(iy+CM_MODE+1)
        SYS NR_CHMOD
        ret

;-----------------------------------------------------------------------------
; chown owner[:group] file...        chgrp group file...
;-----------------------------------------------------------------------------
OW_UID          equ 0                   ; 2 (#FFFF: leave alone)
OW_GID          equ 2                   ; 2
OW_REC          equ 4                   ; -R was given
OW_BUF          equ 5                   ; 128

; co_id - HL = name or number, A = 0 user / 1 group -> DE = id. CF=1 unknown.
co_id:  ld c,a
        ld a,(hl)
        sub '0'
        cp 10
        jp c,atoi
        push hl
        ld hl,OW_BUF
        call ivar
        ex de,hl
        pop hl
        ld a,c
        or a
        jr nz,.group
        call getpwnam
        jr .found
.group  call getgrnam
.found  ret c
        ld a,2
        call field_n
        jp atoi

cmd_chown:
        call co_none
        call arg_next
        jp z,co_usage
        push hl
        ex de,hl
        push hl
.find   ld a,(hl)
        or a
        jr z,.owner
        cp ':'
        jr z,.colon
        inc hl
        jr .find
.colon  ld (hl),0
        inc hl
        ld a,(hl)
        or a
        jr z,.owner
        ld a,1
        call co_id
        jr c,co_unknown
        ld (iy+OW_GID),e
        ld (iy+OW_GID+1),d
.owner  pop hl
        ld a,(hl)
        or a
        jr z,co_files
        xor a
        call co_id
        jr c,co_unknown
        ld (iy+OW_UID),e
        ld (iy+OW_UID+1),d
co_files:
        pop hl
        ld bc,co_one
        ld a,(iy+OW_REC)
        or a
        jr z,.go
        ld bc,co_tree
.go     ld de,co_s_usage
        jp each_arg
co_tree:
        ld de,co_one
        jp u_tree
co_usage:
        ld hl,co_s_usage
        jp u_usage
co_unknown:
        ld hl,co_s_unknown
        call eputs
        ld a,1
        SYS NR_EXIT

cmd_chgrp:
        call co_none
        call arg_next
        jr z,co_usage
        push hl
        ex de,hl
        ld a,1
        call co_id
        jr c,co_unknown
        ld (iy+OW_GID),e
        ld (iy+OW_GID+1),d
        jr co_files

co_none:                                ; (also takes a leading -R)
        call u_optR
        ld a,0
        jr nz,.flat
        inc a
.flat   ld (iy+OW_REC),a
        ld a,#FF
        ld (iy+OW_UID),a
        ld (iy+OW_UID+1),a
        ld (iy+OW_GID),a
        ld (iy+OW_GID+1),a
        ret

co_one: ld e,(iy+OW_UID)
        ld d,(iy+OW_UID+1)
        ld c,(iy+OW_GID)
        ld b,(iy+OW_GID+1)
        SYS NR_CHOWN
        ret

cp_s_usage:     db "usage: cp source destination",10,0
cp_s_cp:        db "cp",0
mv_s_usage:     db "usage: mv source destination",10,0
mv_s_mv:        db "mv",0
rm_s_usage:     db "usage: rm [-r] [-f] file...",10,0
mk_s_usage:     db "usage: mkdir directory...",10,0
rd_s_usage:     db "usage: rmdir directory...",10,0
to_s_usage:     db "usage: touch file...",10,0
gr_s_usage:     db "usage: grep [-i] [-v] [-n] [-c] text [file...]",10,0
cm_s_usage:     db "usage: chmod [-R] mode file...   (octal, or [ugoa][+-=][rwxst])",10,0
co_s_usage:     db "usage: chown [-R] owner[:group] file...   chgrp [-R] group file...",10,0
co_s_unknown:   db "unknown user or group",10,0
