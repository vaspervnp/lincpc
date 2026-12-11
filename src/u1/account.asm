;=============================================================================
; LinCPC user bank 1 - account administration
;   passwd  useradd  userdel  usermod  groupadd  groupdel
;   id  groups  whoami  who
;
; The databases are the usual colon separated text files. A change never
; edits a file in place: the new contents go to "<file>+", which then takes
; the place of the original (rename), keeping its mode and owner. Whether a
; caller may do that is decided by the kernel from the permissions of /etc -
; passwd is setuid root, the others simply fail with EACCES for non-root.
;=============================================================================
AC_FOUND        equ 0
AC_FD           equ 1
AC_FLAG         equ 2
AC_KEY          equ 3                   ; 2
AC_TEXT         equ 5                   ; 2
AC_PATH         equ 7                   ; 2
AC_STAT         equ 9                   ; 16
AC_NEW          equ 25                  ; 40: "<file>+"
AC_UID          equ 65                  ; 2
AC_GID          equ 67                  ; 2
AC_OPT          equ 69                  ; last option letter
AC_REM          equ 70                  ; the option word had an 'r'
AC_ARG          equ 71                  ; 2: value of the last option
AC_ARGU         equ 73                  ; 2: value of -u
AC_NAMEP        equ 75                  ; 2: the name operand
AC_NF           equ 77
AC_FI           equ 78
AC_MODE         equ 79
AC_RD           equ 80                  ; 68: reader
AC_LINE         equ 148                 ; 130: line being copied
AC_LK           equ 278                 ; 128: record found by a lookup
AC_OUT          equ 406                 ; 130: record being built
AC_X            equ 536                 ; 32 + 100 scratch (passwd: see below)

;-----------------------------------------------------------------------------
; db_update - HL = file, DE = key (first field), BC = new record text
; (0 = delete), A bit 0 = append the record if no line has the key.
; out: A = 1 if a line was replaced or removed. CF=1 A=errno.
;-----------------------------------------------------------------------------
db_update:
        push ix
        ld (iy+AC_FLAG),a
        ld (iy+AC_KEY),e
        ld (iy+AC_KEY+1),d
        ld (iy+AC_TEXT),c
        ld (iy+AC_TEXT+1),b
        ld (iy+AC_PATH),l
        ld (iy+AC_PATH+1),h
        ld (iy+AC_FOUND),0
        push hl
        ld hl,AC_STAT
        call ivar
        ex de,hl
        pop hl
        push hl
        SYS NR_STAT
        pop hl
        jp c,.fail
        push hl
        ld hl,AC_NEW
        call ivar
        ex de,hl
        pop hl
        push hl
        call strcpy
        ex de,hl
        ld (hl),'+'
        inc hl
        ld (hl),0
        pop hl
        ld b,O_RDONLY
        SYS NR_OPEN
        jp c,.fail
        ld hl,AC_RD
        call ivar
        push hl
        pop ix
        ld (ix+0),a
        ld (ix+1),0
        ld hl,AC_NEW
        call ivar
        ld e,(iy+AC_STAT)
        ld a,(iy+AC_STAT+1)
        and #0F
        ld d,a
        ld b,O_WRONLY|O_CREAT|O_TRUNC
        SYS NR_OPEN
        jr nc,.opened
        push af
        ld a,(ix+0)
        SYS NR_CLOSE
        pop af
        jp .fail
.opened ld (iy+AC_FD),a
        ld hl,AC_NEW
        call ivar
        push hl
        ld e,(iy+AC_STAT)               ; the umask must not narrow the mode
        ld a,(iy+AC_STAT+1)
        and #0F
        ld d,a
        SYS NR_CHMOD
        pop hl
        ld e,(iy+AC_STAT+ST_UID)
        ld d,(iy+AC_STAT+ST_UID+1)
        ld c,(iy+AC_STAT+ST_GID)
        ld b,(iy+AC_STAT+ST_GID+1)
        SYS NR_CHOWN
.line   ld hl,AC_LINE
        call ivar
        push hl
        ld b,128
        call rd_line
        pop hl
        jr c,.eof
        push hl
        ld e,(iy+AC_KEY)
        ld d,(iy+AC_KEY+1)
.key    ld a,(de)
        or a
        jr z,.kend
        cp (hl)
        jr nz,.keep
        inc hl
        inc de
        jr .key
.kend   ld a,(hl)
        cp ':'
        jr z,.match
.keep   pop hl
.emit   call .wline
        jr .line
.match  pop hl
        ld (iy+AC_FOUND),1
        ld l,(iy+AC_TEXT)
        ld h,(iy+AC_TEXT+1)
        ld a,h
        or l
        jr z,.line
        jr .emit
.eof    ld a,(iy+AC_FOUND)
        or a
        jr nz,.close
        bit 0,(iy+AC_FLAG)
        jr z,.close
        ld l,(iy+AC_TEXT)
        ld h,(iy+AC_TEXT+1)
        ld a,h
        or l
        call nz,.wline
.close  ld a,(ix+0)
        SYS NR_CLOSE
        ld a,(iy+AC_FD)
        SYS NR_CLOSE
        ld hl,AC_NEW
        call ivar
        ld e,(iy+AC_PATH)
        ld d,(iy+AC_PATH+1)
        SYS NR_RENAME
        jr c,.fail
        ld a,(iy+AC_FOUND)
        or a
        pop ix
        ret
.fail   pop ix
        scf
        ret
.wline  call strlen
        ld a,(iy+AC_FD)
        SYS NR_WRITE
        ld a,(iy+AC_FD)
        ld hl,str_nl
        ld bc,1
        SYS NR_WRITE
        ret

;-----------------------------------------------------------------------------
; db_setfield - HL = file, DE = key, B = fields per record, C = field to
; replace, AC_ARG = its new text. CF=1 A=errno (ENOENT: no such record).
;-----------------------------------------------------------------------------
db_setfield:
        ld (iy+AC_NF),b
        ld (iy+AC_FI),c
        push hl
        push de
        ld b,d
        ld c,e
        call ac_lkbuf
        xor a
        call db_lookup
        jr nc,.have
        pop de
        pop hl
        ld a,ENOENT
        scf
        ret
.have   ex de,hl                        ; DE = the old fields
        ld hl,AC_OUT
        call ivar
        ld c,0
.field  ld a,c
        cp (iy+AC_FI)
        jr nz,.copy
        push de
        ld e,(iy+AC_ARG)
        ld d,(iy+AC_ARG+1)
        call .cp
        pop de
.skip   ld a,(de)
        inc de
        or a
        jr nz,.skip
        jr .sep
.copy   call .cp
.sep    inc c
        ld a,c
        cp (iy+AC_NF)
        jr nc,.done
        ld (hl),':'
        inc hl
        jr .field
.done   ld (hl),0
        ld hl,AC_OUT
        call ivar
        ld b,h
        ld c,l
        pop de
        pop hl
        xor a
        jp db_update
.cp     ld a,(de)
        inc de
        or a
        ret z
        ld (hl),a
        inc hl
        jr .cp

;-----------------------------------------------------------------------------
; small helpers
;-----------------------------------------------------------------------------
ac_lkbuf:  push hl                         ; DE = lookup buffer. Keeps HL, BC.
        ld hl,AC_LK
        call ivar
        ex de,hl
        pop hl
        ret

ac_name:                                ; HL = the name operand
        ld l,(iy+AC_NAMEP)
        ld h,(iy+AC_NAMEP+1)
        ret

ac_getpwnam:                            ; passwd record of the operand
        call ac_name
        call ac_lkbuf
        jp getpwnam

ac_fail:                                ; HL = message: stderr, exit 1
        call eputs
        ld a,1
        SYS NR_EXIT

ac_log: push hl                         ; authlog(HL, operand)
        call ac_name
        ex de,hl
        pop hl
        jp authlog

; ac_idfree - HL = number -> Z if it is neither a uid nor a gid in use
ac_idfree:
        call ac_lkbuf
        push hl
        call getpwuid
        pop hl
        jr nc,.used
        call ac_lkbuf
        call getgrgid
        jr nc,.used
        xor a
        ret
.used   or 1
        ret

; ac_fmt - HL = format -> HL = AC_OUT.  %n operand, %u AC_UID, %g AC_GID,
; %a AC_ARG
ac_fmt: push hl
        ld hl,AC_OUT
        call ivar
        ex de,hl
        pop hl
.loop   ld a,(hl)
        inc hl
        or a
        jr z,.end
        cp '%'
        jr z,.spec
        ld (de),a
        inc de
        jr .loop
.spec   ld a,(hl)
        inc hl
        push hl
        cp 'n'
        jr z,.n
        cp 'u'
        jr z,.u
        cp 'g'
        jr z,.g
        ld l,(iy+AC_ARG)
        ld h,(iy+AC_ARG+1)
        jr .str
.n      call ac_name
.str    call strcpy
        pop hl
        jr .loop
.u      ld l,(iy+AC_UID)
        ld h,(iy+AC_UID+1)
        jr .num
.g      ld l,(iy+AC_GID)
        ld h,(iy+AC_GID+1)
.num    call ap_dec
        pop hl
        jr .loop
.end    ld (de),a
        ld hl,AC_OUT
        jp ivar

; ac_add - HL = record format, DE = file: add (or replace) the operand's record
ac_add: push de
        call ac_fmt
        ld b,h
        ld c,l
        pop hl
        ld e,(iy+AC_NAMEP)
        ld d,(iy+AC_NAMEP+1)
        ld a,1
        jp db_update

; ac_del - HL = file: remove the operand's record
ac_del: ld e,(iy+AC_NAMEP)
        ld d,(iy+AC_NAMEP+1)
        ld bc,0
        xor a
        jp db_update

; ac_parse - HL = arguments: "-x value" for x in u g G d s, other options are
; flags; the first other word is the operand.
ac_parse:
        xor a
        ld (iy+AC_OPT),a
        ld (iy+AC_REM),a
        ld (iy+AC_NAMEP),a
        ld (iy+AC_NAMEP+1),a
        ld (iy+AC_ARG),a
        ld (iy+AC_ARG+1),a
        ld (iy+AC_ARGU),a
        ld (iy+AC_ARGU+1),a
.next   call arg_next
        ret z
        ld a,(de)
        cp '-'
        jr z,.opt
        ld (iy+AC_NAMEP),e
        ld (iy+AC_NAMEP+1),d
        jr .next
.opt    inc de
        ld c,0
.letter ld a,(de)
        or a
        jr z,.last
        ld c,a
        inc de
        cp 'r'
        jr nz,.letter
        ld (iy+AC_REM),1
        jr .letter
.last   ld a,c
        cp 'u'
        jr z,.argu
        ld (iy+AC_OPT),a
        cp 'g'
        jr z,.arg
        cp 'G'
        jr z,.arg
        cp 'd'
        jr z,.arg
        cp 's'
        jr nz,.next
.arg    call arg_next
        ret z
        ld (iy+AC_ARG),e
        ld (iy+AC_ARG+1),d
        jr .next
.argu   call arg_next
        ret z
        ld (iy+AC_ARGU),e
        ld (iy+AC_ARGU+1),d
        jr .next

; ac_need - parse the arguments; without an operand print usage DE and quit
ac_need:
        push de
        call ac_parse
        pop de
        ld a,(iy+AC_NAMEP)
        or (iy+AC_NAMEP+1)
        ret nz
        ex de,hl
        call eputs
        ld a,2
        SYS NR_EXIT

; ac_strip - HL = member list, DE = output: the list without the operand.
; out: DE -> the NUL, C = members written
ac_strip:
        ld c,0
.tok    ld a,(hl)
        or a
        jr z,.end
        push de
        push hl
        ld e,(iy+AC_NAMEP)
        ld d,(iy+AC_NAMEP+1)
.cmp    ld a,(de)
        or a
        jr z,.nend
        cp (hl)
        jr nz,.keep
        inc hl
        inc de
        jr .cmp
.nend   ld a,(hl)
        or a
        jr z,.drop
        cp ','
        jr z,.drop
.keep   pop hl
        pop de
        ld a,c
        or a
        jr z,.first
        ld a,','
        ld (de),a
        inc de
.first  inc c
.cp     ld a,(hl)
        or a
        jr z,.end
        inc hl
        cp ','
        jr z,.tok
        ld (de),a
        inc de
        jr .cp
.drop   pop hl
        pop de
.sk     ld a,(hl)
        or a
        jr z,.end
        inc hl
        cp ','
        jr nz,.sk
        jr .tok
.end    xor a
        ld (de),a
        ret

; ac_member - HL = group name, A = 0: add the operand to its members,
; 1: remove it. CF=1 A=errno.
ac_member:
        ld (iy+AC_MODE),a
        push hl
        call ac_lkbuf
        call getgrnam
        pop bc
        jr nc,.have
        ld a,ENOENT
        ret
.have   push bc                         ; the group's name (key)
        ld a,3
        call field_n
        push hl
        ld hl,AC_X+32
        call ivar
        ex de,hl
        pop hl
        push de
        call ac_strip
        ld a,(iy+AC_MODE)
        or a
        jr nz,.set
        ld a,c
        or a
        jr z,.first
        ld a,','
        ld (de),a
        inc de
.first  call ac_name
        call strcpy
.set    pop hl
        ld (iy+AC_ARG),l
        ld (iy+AC_ARG+1),h
        pop de
        ld hl,path_group
        ld bc,#0403
        jp db_setfield

; ac_purge - take the operand out of the member list of every group
ac_purge:
.again  ld hl,path_group
        ld b,O_RDONLY
        SYS NR_OPEN
        ret c
        ld hl,AC_RD
        call ivar
        push hl
        pop ix
        ld (ix+0),a
        ld (ix+1),0
.line   ld hl,AC_LINE
        call ivar
        push hl
        ld b,128
        call rd_line
        pop hl
        jr c,.eof
        push hl
        call grp_split
        pop bc
        jr c,.line
        push bc
        ld e,(iy+AC_NAMEP)
        ld d,(iy+AC_NAMEP+1)
        call in_list
        pop hl
        jr nz,.line
        push hl
        ld hl,AC_X
        call ivar
        ex de,hl
        pop hl
.name   ld a,(hl)
        cp ':'
        jr z,.nend
        ld (de),a
        inc hl
        inc de
        jr .name
.nend   xor a
        ld (de),a
        ld a,(ix+0)
        SYS NR_CLOSE
        ld hl,AC_X
        call ivar
        ld a,1
        call ac_member
        ret c
        jr .again
.eof    ld a,(ix+0)
        SYS NR_CLOSE
        or a
        ret

;-----------------------------------------------------------------------------
; passwd [user]       a new password (at least PASS_MIN_LEN characters)
; passwd -e user      (root) the user must choose a new one at the next login
;-----------------------------------------------------------------------------
PWD_P1          equ AC_X                ; 64
PWD_P2          equ AC_X+64             ; 64 (later: the new shadow field)
PWD_CR          equ AC_X+128            ; 72
PWD_NAME        equ AC_X+200            ; 32

cmd_passwd:
        push hl
        SYS NR_GETUID
        ld (iy+AC_UID),l
        ld (iy+AC_UID+1),h
        pop hl
        ld (iy+AC_OPT),0
        call arg_next
        jr nz,.named
        call ac_lkbuf
        ld l,(iy+AC_UID)
        ld h,(iy+AC_UID+1)
        call getpwuid
        jp c,.unknown
        ex de,hl
        jr .name
.named  ld a,(de)
        cp '-'
        jr nz,.name
        inc de
        ld a,(de)
        cp 'e'
        jp nz,.usage
        ld (iy+AC_OPT),a
        call arg_next
        jp z,.usage
.name   ld hl,PWD_NAME
        call ivar
        ld (iy+AC_NAMEP),l
        ld (iy+AC_NAMEP+1),h
        ex de,hl
        ld b,31
        call ap_strn
        call ac_getpwnam
        jp c,.unknown
        ld a,2
        call field_n
        call atoi                       ; DE = uid of the account
        ld a,(iy+AC_OPT)
        or a
        jp nz,.expire
        ld l,(iy+AC_UID)
        ld h,(iy+AC_UID+1)
        ld a,h
        or l
        jr z,.new                       ; root asks nothing
        or a
        sbc hl,de
        ld hl,pwd_s_other
        jp nz,ac_fail
        ld hl,PWD_P1
        call ivar
        ex de,hl
        ld hl,pwd_s_cur
        ld bc,#4001
        call ask
        call ac_name
        ld b,h
        ld c,l
        call ac_lkbuf
        ld hl,lg_p_shadow
        xor a
        call db_lookup
        jr c,.denied
        ld a,1
        call field_n
        push hl
        call .work
        ld hl,PWD_P1
        call ivar
        pop de
        call pw_check
        jr z,.new
.denied ld hl,pwd_s_logfail
        call ac_log
        ld hl,HZ
        SYS NR_SLEEP
        ld hl,pwd_s_denied
        jp ac_fail
.new    ld hl,PWD_P1
        call ivar
        ex de,hl
        ld hl,pwd_s_new
        ld bc,#4001
        call ask
        jp c,.abort
        or a
        ld hl,pwd_s_empty
        jp z,ac_fail
        push af
        ld hl,pol_k_minlen
        ld de,6
        call pol_def
        pop af
        cp l
        jp c,.short
        ld hl,PWD_P2
        call ivar
        ex de,hl
        ld hl,pwd_s_again
        ld bc,#4001
        call ask
        jr c,.abort
        ld hl,PWD_P1
        call ivar
        push hl
        ld hl,PWD_P2
        call ivar
        ex de,hl
        pop hl
        call strcmp
        ld hl,pwd_s_mismatch
        jp nz,ac_fail
        call .work
        ld hl,PWD_P2
        call ivar
        ld (iy+AC_ARG),l
        ld (iy+AC_ARG+1),h
        ex de,hl
        ld hl,PWD_P1
        call ivar
        call pw_make
        call ac_name
        ex de,hl
        ld hl,lg_p_shadow
        ld bc,#0301
        call db_setfield
        jr nc,.done
        cp ENOENT
        jr nz,.err
        ld hl,pwd_f_shadow              ; no record yet
        ld de,lg_p_shadow
        call ac_add
        jr c,.err
.done   call pol_today                  ; set today, and no failed logins
        ld e,(iy+AC_NAMEP)
        ld d,(iy+AC_NAMEP+1)
        xor a
        call pol_store
        ld hl,pwd_s_logok
        call ac_log
        ld hl,pwd_s_ok
        call puts
        xor a
        ret
.err    ld hl,pwd_s_passwd
        jp die
.abort  ld a,1
        ret
.short  push hl                         ; L = the least it may have
        ld hl,pwd_s_short
        call eputs
        ld hl,PWD_P2
        call ivar
        pop bc
        push hl
        ex de,hl
        ld l,c
        ld h,0
        call ap_dec
        pop hl
        call eputs
        ld hl,pwd_s_chars
        jp ac_fail
.expire ld a,(iy+AC_UID)
        or (iy+AC_UID+1)
        ld hl,pwd_s_other
        jp nz,ac_fail
        call pol_look
        jp c,.unknown
        ld a,2
        call field_n
        call pol_parse                  ; the failed logins stay as they are
        ld hl,0
        ld e,(iy+AC_NAMEP)
        ld d,(iy+AC_NAMEP+1)
        call pol_store
        jr c,.err
        ld hl,pwd_s_expired
        call puts
        xor a
        ret
.usage  ld hl,pwd_s_usage
        call eputs
        ld a,2
        ret
.unknown
        ld hl,pwd_s_unknown
        jp ac_fail
.work   ld hl,PWD_CR
        call ivar
        push hl
        pop ix
        ret

;-----------------------------------------------------------------------------
; useradd [-u uid] [-g group] name
; Without -g the user gets a private group of the same name and number.
; The account is locked ("!") until root gives it a password.
;-----------------------------------------------------------------------------
cmd_useradd:
        ld de,ua_s_usage
        call ac_need
        call ac_name                    ; letters, digits and '_' only
        ld b,0
.check  ld a,(hl)
        or a
        jr z,.checked
        call sh_isname
        jr c,.badname
        inc hl
        inc b
        jr .check
.checked
        ld a,b
        cp 17
        jr c,.nameok
.badname
        ld hl,ua_s_badname
        jp ac_fail
.nameok call ac_getpwnam
        ld hl,ua_s_exists
        jp nc,ac_fail
        ld l,(iy+AC_ARGU)
        ld h,(iy+AC_ARGU+1)
        ld a,h
        or l
        jr z,.auto
        call atoi
        jr .uid
.auto   ld de,1000
.scan   push de
        ex de,hl
        call ac_idfree
        pop de
        jr z,.uid
        inc de
        jr .scan
.uid    ld (iy+AC_UID),e
        ld (iy+AC_UID+1),d
        ld (iy+AC_GID),e
        ld (iy+AC_GID+1),d
        ld l,(iy+AC_ARG)
        ld h,(iy+AC_ARG+1)
        ld a,h
        or l
        jr z,.owngroup
        call ac_lkbuf
        call getgrnam
        ld hl,ac_s_nogroup
        jp c,ac_fail
        call ac_lkbuf
        ex de,hl
        ld a,2
        call field_n
        call atoi
        ld (iy+AC_GID),e
        ld (iy+AC_GID+1),d
        jr .records
.owngroup
        ld hl,ua_f_group
        ld de,path_group
        call ac_add
        jr c,.err
.records
        ld hl,ua_f_passwd
        ld de,path_passwd
        call ac_add
        jr c,.err
        ld hl,ua_f_shadow
        ld de,lg_p_shadow
        call ac_add
        jr c,.err
        ld hl,ua_f_home
        call ac_fmt
        push hl
        ld de,#1C0
        SYS NR_MKDIR
        pop hl
        call ua_own
        call ua_skel
        ld hl,ua_s_log
        call ac_log
        xor a
        ret
.err    ld hl,ua_s_name
        jp die

; ua_own - the path at HL belongs to the new user
ua_own: ld e,(iy+AC_UID)
        ld d,(iy+AC_UID+1)
        ld c,(iy+AC_GID)
        ld b,(iy+AC_GID+1)
        SYS NR_CHOWN
        ret

; ua_skel - the new home (its path is in AC_OUT) is made after /etc/skel:
; it gets that directory's mode - 0700 as shipped, chmod it to choose
; another - and a copy of every file in it. Without /etc/skel: 0700, empty.
ua_skel:
        ld hl,AC_STAT
        call ivar
        ex de,hl
        ld hl,ua_p_skel
        SYS NR_STAT
        ret c
        ld e,(iy+AC_STAT+ST_MODE)
        ld a,(iy+AC_STAT+ST_MODE+1)
        and 1
        ld d,a
        ld hl,AC_OUT
        call ivar
        SYS NR_CHMOD
        ld hl,ua_p_skel
        ld b,O_RDONLY
        SYS NR_OPEN
        ret c
        ld (iy+AC_FD),a
.next   ld hl,AC_NEW                    ; a name
        call ivar
        ld a,(iy+AC_FD)
        SYS NR_READDIR
        jp c,.done
        or a
        jp z,.done
        ld hl,AC_LK                     ; "/etc/skel/name"
        call ivar
        push hl
        ex de,hl
        ld hl,ua_p_skel
        call strcpy
        call .name
        ld hl,AC_STAT
        call ivar
        ex de,hl
        pop hl
        push hl
        SYS NR_STAT
        pop hl
        jr c,.next
        ld a,(iy+AC_STAT+ST_MODE+1)
        and #F0
        cp S_IFREG >> 8
        jr nz,.next                     ; plain files only
        ld b,O_RDONLY
        SYS NR_OPEN
        jr c,.next
        ld (iy+AC_FI),a
        ld hl,AC_LINE                   ; "/home/user/name"
        call ivar
        push hl
        ex de,hl
        ld hl,AC_OUT
        call ivar
        call strcpy
        call .name
        pop hl
        push hl
        ld b,O_WRONLY|O_CREAT|O_TRUNC
        ld de,#180
        SYS NR_OPEN
        pop hl
        jr c,.close
        ld (iy+AC_NF),a
        push hl
.copy   ld hl,AC_X
        call ivar
        ld bc,128
        ld a,(iy+AC_FI)
        SYS NR_READ
        jr c,.copied
        ld a,b
        or c
        jr z,.copied
        ld hl,AC_X
        call ivar
        ld a,(iy+AC_NF)
        SYS NR_WRITE
        jr nc,.copy
.copied ld a,(iy+AC_NF)
        SYS NR_CLOSE
        pop hl
        push hl
        call ua_own
        pop hl
        ld e,(iy+AC_STAT+ST_MODE)       ; the copy keeps the file's mode
        ld a,(iy+AC_STAT+ST_MODE+1)
        and #0F
        ld d,a
        SYS NR_CHMOD
.close  ld a,(iy+AC_FI)
        SYS NR_CLOSE
        jp .next
.done   ld a,(iy+AC_FD)
        SYS NR_CLOSE
        ret
.name   ld a,'/'                        ; DE -> the NUL of a path: add /name
        ld (de),a
        inc de
        ld hl,AC_NEW
        call ivar
        jp strcpy

;-----------------------------------------------------------------------------
; userdel [-r] name      (-r also removes the home directory if it is empty)
;-----------------------------------------------------------------------------
cmd_userdel:
        ld de,ud_s_usage
        call ac_need
        call ac_getpwnam
        ld hl,ac_s_nouser
        jp c,ac_fail
        call ac_lkbuf
        ex de,hl
        ld a,2
        call field_n
        call atoi
        ld a,d
        or e
        ld hl,ud_s_root
        jp z,ac_fail
        ld hl,path_passwd
        call ac_del
        jr c,.err
        ld hl,lg_p_shadow
        call ac_del
        ld hl,path_group                ; the private group, if there is one
        call ac_del
        call ac_purge
        bit 0,(iy+AC_REM)
        jr z,.log
        ld hl,ua_f_home
        call ac_fmt
        push hl
        SYS NR_RMDIR
        pop hl
        call c,perror
.log    ld hl,ud_s_log
        call ac_log
        xor a
        ret
.err    ld hl,ud_s_name
        jp die

;-----------------------------------------------------------------------------
; usermod -aG group | -rG group | -L | -U | -s shell | -d home   name
;-----------------------------------------------------------------------------
cmd_usermod:
        ld de,um_s_usage
        call ac_need
        call ac_getpwnam
        ld hl,ac_s_nouser
        jp c,ac_fail
        ld a,(iy+AC_OPT)
        cp 'G'
        jr z,.group
        cp 'L'
        jr z,.lock
        cp 'U'
        jr z,.lock
        ld c,6
        cp 's'
        jr z,.field
        dec c
        cp 'd'
        jr z,.field
        ld hl,um_s_usage
        call eputs
        ld a,2
        ret
.group  ld l,(iy+AC_ARG)
        ld h,(iy+AC_ARG+1)
        ld a,(iy+AC_REM)
        call ac_member
        jr .check
.field  ld b,7
        ld hl,path_passwd
        jr .set
.lock   call ac_lock
        jr .check
.set    ld e,(iy+AC_NAMEP)
        ld d,(iy+AC_NAMEP+1)
        call db_setfield
.check  jr c,.err
        ld hl,um_s_log
        call ac_log
        xor a
        ret
.err    ld hl,um_s_name
        jp die

;-----------------------------------------------------------------------------
; password policy
;
;   /etc/login.defs   PASS_MIN_LEN n    the shortest password passwd accepts
;                     PASS_MAX_DAYS n   days a password lasts (0: for ever)
;                     LOGIN_RETRIES n   failed logins in a row that lock an
;                                       account (0: never)
;   /etc/shadow       name:hash:fails,changed
;     fails     failed logins since the last good one
;     changed   the day the password was set, in days since 1/1/2000;
;               0 = it must be changed at the next login; absent = not
;               known, and such a password does not expire
;
; login calls pol_fail and pol_good with this file's work area placed above
; its own (lg_tools).
;-----------------------------------------------------------------------------
; ac_lock - AC_OPT = 'L': lock the operand's account ('!' in front of the
; hash), anything else: unlock it. CF=1 A=errno
ac_lock:
        call pol_look
        ret c
        ld a,1
        call field_n
        ld a,(hl)
        cp '!'
        jr nz,.nobang
        inc hl
.nobang ex de,hl                        ; DE = the bare hash
        ld hl,AC_X+32
        call ivar
        push hl
        ld a,(iy+AC_OPT)
        cp 'L'
        jr nz,.copy
        ld (hl),'!'
        inc hl
.copy   ex de,hl
        call strcpy
        pop hl
        ld (iy+AC_ARG),l
        ld (iy+AC_ARG+1),h
        ld bc,#0301
        ld hl,lg_p_shadow
        ld e,(iy+AC_NAMEP)
        ld d,(iy+AC_NAMEP+1)
        jp db_setfield

; pol_look - HL = the fields of the operand's shadow record. CF=1: none
pol_look:
        call ac_name
        ld b,h
        ld c,l
        call ac_lkbuf
        ld hl,lg_p_shadow
        xor a
        jp db_lookup

; pol_def - HL = a key of /etc/login.defs, DE = what to take if the file
; does not set it -> HL = its number
pol_def:
        push ix
        push de
        ld (iy+AC_KEY),l
        ld (iy+AC_KEY+1),h
        ld hl,pol_p_defs
        ld b,O_RDONLY
        SYS NR_OPEN
        jr c,.dflt
        ld hl,AC_RD
        call ivar
        push hl
        pop ix
        ld (ix+0),a
        ld (ix+1),0
.line   ld hl,AC_LINE
        call ivar
        push hl
        ld b,128
        call rd_line
        pop hl
        jr c,.eof
        ld e,(iy+AC_KEY)
        ld d,(iy+AC_KEY+1)
.cmp    ld a,(de)
        or a
        jr z,.kend
        cp (hl)
        jr nz,.line
        inc hl
        inc de
        jr .cmp
.kend   ld a,(hl)
        cp ' '
        jr z,.val
        cp 9
        jr nz,.line
.val    inc hl
        ld a,(hl)
        cp ' '
        jr z,.val
        cp 9
        jr z,.val
        call atoi
        jr c,.line
        pop hl                          ; the file's value, not ours
        push de
.eof    ld a,(ix+0)
        SYS NR_CLOSE
.dflt   pop hl
        pop ix
        or a
        ret

; pol_today - HL = today in days since 1/1/2000
pol_today:
        ld hl,AC_LINE
        call ivar
        push hl
        SYS NR_TIME                     ; year (2), month, day ...
        pop hl
        ld a,(hl)
        sub 2000 & 255                  ; years since 2000 (never 0: the
        ld c,a                          ; clock does not go below 2026)
        inc hl
        inc hl
        ld b,(hl)                       ; month
        inc hl
        ld e,(hl)                       ; day
        push de
        push bc
        ld hl,0
        ld de,365
        ld b,c
.year   add hl,de
        djnz .year
        ld a,c
        add a,3
        srl a
        srl a                           ; leap days of the years before
        ld e,a
        ld d,0
        add hl,de
        pop bc
        ld a,b
        dec a
        add a,a
        ld e,a
        push hl
        ld hl,pol_cum
        add hl,de
        ld e,(hl)
        inc hl
        ld d,(hl)
        pop hl
        add hl,de
        ld a,c
        and 3
        jr nz,.plain
        ld a,b
        cp 3
        jr c,.plain
        inc hl                          ; past February of a leap year
.plain  pop de
        ld d,0
        add hl,de
        dec hl
        ret
pol_cum:
        dw 0,31,59,90,120,151,181,212,243,273,304,334

; pol_parse - HL = third field of a shadow record -> A = failed logins,
; DE = day the password was set (#FFFF: not known)
pol_parse:
        call atoi
        ld c,0
        jr c,.day
        ld c,e
.day    ld de,#FFFF
        ld a,(hl)
        cp ','
        jr nz,.done
        inc hl
        push bc
        call atoi
        pop bc
        jr nc,.done
        ld de,#FFFF
.done   ld a,c
        ret

; pol_store - DE = user, A = failed logins, HL = day the password was set
; (#FFFF: not known): write the third field of the shadow record.
; CF=1 A=errno
pol_store:
        ld b,d
        ld c,e
        ex de,hl                        ; DE = the day
        ld hl,-14
        add hl,sp
        ld sp,hl                        ; room for "fails,day"
        ld (iy+AC_ARG),l
        ld (iy+AC_ARG+1),h
        push bc
        push de
        ex de,hl
        ld l,a
        ld h,0
        call ap_dec
        pop hl
        ld a,h
        and l
        inc a
        jr z,.set
        ld a,','
        ld (de),a
        inc de
        call ap_dec
.set    pop de
        ld hl,lg_p_shadow
        ld bc,#0302
        call db_setfield
        push af
        pop bc
        ld hl,14
        add hl,sp
        ld sp,hl
        push bc
        pop af
        ret

; pol_fail - DE = user: one more failed login. After LOGIN_RETRIES in a row
; the account is locked - never root's: anyone who can reach a login prompt
; could lock the administrator out. Z if it was locked just now.
pol_fail:
        ld (iy+AC_NAMEP),e
        ld (iy+AC_NAMEP+1),d
        ex de,hl
        ld de,lg_s_rootname
        call strcmp
        jr z,.no
        ld hl,pol_k_retries
        ld de,5
        call pol_def
        ld a,h
        or a
        jr nz,.no
        or l
        jr z,.no
        ld (iy+AC_REM),l
        call pol_look
        jr c,.no
        push hl
        ld a,1
        call field_n
        ld a,(hl)
        pop hl
        cp '!'
        jr z,.no                        ; locked already
        ld a,2
        call field_n
        call pol_parse
        inc a
        cp (iy+AC_REM)
        jr nc,.lock
        call .put
.no     or 1
        ret
.lock   xor a                           ; the count starts again, so that
        call .put                       ; usermod -U gives all the tries back
        ld (iy+AC_OPT),'L'
        call ac_lock
        xor a
        ret
.put    ex de,hl
        ld e,(iy+AC_NAMEP)
        ld d,(iy+AC_NAMEP+1)
        jp pol_store

; pol_good - DE = user: a good login; the failed ones are forgotten.
; NZ if the password has expired and must be changed before the session.
pol_good:
        ld (iy+AC_NAMEP),e
        ld (iy+AC_NAMEP+1),d
        call pol_look
        jr c,.fine
        ld a,2
        call field_n
        call pol_parse
        push de
        or a
        jr z,.kept
        ex de,hl
        ld e,(iy+AC_NAMEP)
        ld d,(iy+AC_NAMEP+1)
        xor a
        call pol_store
.kept   pop de                          ; the day it was set
        ld a,d
        and e
        inc a
        jr z,.fine
        ld a,d
        or e
        jr z,.old
        push de
        ld hl,pol_k_maxdays
        ld de,0
        call pol_def
        pop de
        ld a,h
        or l
        jr z,.fine
        add hl,de                       ; the last day it is good
        push hl
        call pol_today
        pop de
        ex de,hl
        or a
        sbc hl,de
        jr c,.old
.fine   xor a
        ret
.old    or 1
        ret
pol_p_defs:     db "/etc/login.defs",0
pol_k_minlen:   db "PASS_MIN_LEN",0
pol_k_maxdays:  db "PASS_MAX_DAYS",0
pol_k_retries:  db "LOGIN_RETRIES",0

;-----------------------------------------------------------------------------
; groupadd [-g gid] name          groupdel name
;-----------------------------------------------------------------------------
cmd_groupadd:
        ld de,ga_s_usage
        call ac_need
        call ac_name
        call ac_lkbuf
        call getgrnam
        ld hl,ga_s_exists
        jp nc,ac_fail
        ld l,(iy+AC_ARG)
        ld h,(iy+AC_ARG+1)
        ld a,h
        or l
        jr z,.auto
        call atoi
        jr .gid
.auto   ld de,200
.scan   push de
        ex de,hl
        call ac_idfree
        pop de
        jr z,.gid
        inc de
        jr .scan
.gid    ld (iy+AC_GID),e
        ld (iy+AC_GID+1),d
        ld hl,ga_f_group
        ld de,path_group
        call ac_add
        jr c,gd_err
        ld hl,ga_s_log
        call ac_log
        xor a
        ret

cmd_groupdel:
        ld de,gd_s_usage
        call ac_need
        call ac_name
        call ac_lkbuf
        call getgrnam
        ld hl,ac_s_nogroup
        jp c,ac_fail
        ld a,2                          ; somebody's primary group?
        call field_n
        push hl
        ld hl,AC_OUT
        call ivar
        ex de,hl
        pop bc
        ld hl,path_passwd
        ld a,3
        call db_lookup
        ld hl,gd_s_primary
        jp nc,ac_fail
        ld hl,path_group
        call ac_del
        jr c,gd_err
        ld hl,gd_s_log
        call ac_log
        xor a
        ret
gd_err: ld hl,gd_s_name
        jp die

;-----------------------------------------------------------------------------
; id / groups / whoami / who
;-----------------------------------------------------------------------------
ID_BUF          equ 0                   ; 128
ID_GRP          equ 128                 ; 8 (who: 32)

; id_put - HL = id, A = 0 user / 1 group: "number(name)"
id_put: push af
        call put_dec
        ld a,'('
        call putc
        pop af
        call id_getname
        call puts
        ld a,')'
        jp putc

; id_getname - HL = id, A = 0 user / 1 group -> HL = name
id_getname:
        push af
        push hl
        ld hl,ID_BUF
        call ivar
        ex de,hl
        pop hl
        pop af
        or a
        jp z,uid_name
        jp gid_name

cmd_id: SYS NR_GETUID
        push de
        SAY "uid="
        xor a
        call id_put
        pop de
        SYS NR_GETUID
        or a
        sbc hl,de
        jr z,.gid
        SAY " euid="
        ex de,hl
        xor a
        call id_put
.gid    SAY " gid="
        SYS NR_GETGID
        ld a,1
        call id_put
        SAY " groups="
        SYS NR_GETGID
        ld a,1
        call id_put
        ld hl,ID_GRP
        call ivar
        push hl
        SYS NR_GETGROUPS
        pop hl
        ld b,4
.loop   ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld a,d
        and e
        inc a
        jr z,.next
        push hl
        push bc
        ld a,','
        call putc
        ex de,hl
        ld a,1
        call id_put
        pop bc
        pop hl
.next   djnz .loop
        call newline
        xor a
        ret

cmd_groups:
        SYS NR_GETGID
        ld a,1
        call id_getname
        call puts
        ld hl,ID_GRP
        call ivar
        push hl
        SYS NR_GETGROUPS
        pop hl
        ld b,4
.loop   ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld a,d
        and e
        inc a
        jr z,.next
        push hl
        push bc
        ld a,' '
        call putc
        ex de,hl
        ld a,1
        call id_getname
        call puts
        pop bc
        pop hl
.next   djnz .loop
        call newline
        xor a
        ret

cmd_whoami:
        SYS NR_GETUID
        ex de,hl
        xor a
        call id_getname
        call puts
        call newline
        xor a
        ret

cmd_who:
        ld c,0
.loop   push bc
        ld hl,ID_GRP
        call ivar
        push hl
        ld a,SI_TERM
        SYS NR_SYSINFO
        pop ix
        pop bc
        bit TF_USED,(ix+T_FLAGS)
        jr z,.next
        ld a,(ix+T_LOGIN)
        or a
        jr z,.next
        push bc
        ld l,(ix+T_UID)
        ld h,(ix+T_UID+1)
        xor a
        call id_getname
        ld a,10
        call puts_pad
        pop bc
        push bc
        ld a,c
        cp NVT
        jr nc,.pts
        SAY "tty"
        add a,'1'
        jr .num
.pts    SAY "pts/"
        add a,'0'-NVT
.num    call putc
        call newline
        pop bc
.next   inc c
        ld a,c
        cp NTERM
        jr c,.loop
        xor a
        ret

pwd_f_shadow:   db "%n:%a:",0
pwd_s_cur:      db "Current password: ",0
pwd_s_new:      db "New password: ",0
pwd_s_again:    db "Retype new password: ",0
pwd_s_other:    db "passwd: only root may change another user's password",10,0
pwd_s_denied:   db "passwd: Authentication failure",10,0
pwd_s_empty:    db "passwd: an empty password is not allowed",10,0
pwd_s_mismatch: db "passwd: the passwords do not match",10,0
pwd_s_unknown:  db "passwd: unknown user",10,0
pwd_s_ok:       db "passwd: password updated",10,0
pwd_s_logok:    db "passwd: password changed for ",0
pwd_s_logfail:  db "passwd: FAILED password change for ",0
pwd_s_passwd:   db "passwd",0
pwd_s_short:    db "passwd: use at least ",0
pwd_s_chars:    db " characters",10,0
pwd_s_expired:  db "passwd: a new password will be asked for at the next login",10,0
pwd_s_usage:    db "usage: passwd [user] | passwd -e user",10,0
ua_f_group:     db "%n:x:%u:",0
ua_f_passwd:    db "%n:x:%u:%g:%n:/home/%n:/bin/sh",0
ua_f_shadow:    db "%n:!:",0
ua_f_home:      db "/home/%n",0
ua_p_skel:      db "/etc/skel",0
ua_s_usage:     db "usage: useradd [-u uid] [-g group] name",10,0
ua_s_badname:   db "useradd: use up to 16 letters, digits or '_'",10,0
ua_s_exists:    db "useradd: the user exists already",10,0
ua_s_log:       db "useradd: new user ",0
ua_s_name:      db "useradd",0
ud_s_usage:     db "usage: userdel [-r] name",10,0
ud_s_root:      db "userdel: root stays",10,0
ud_s_log:       db "userdel: removed user ",0
ud_s_name:      db "userdel",0
um_s_usage:     db "usage: usermod -aG group|-rG group|-L|-U|-s shell|-d home name",10,0
um_s_log:       db "usermod: changed user ",0
um_s_name:      db "usermod",0
ga_f_group:     db "%n:x:%g:",0
ga_s_usage:     db "usage: groupadd [-g gid] name",10,0
ga_s_exists:    db "groupadd: the group exists already",10,0
ga_s_log:       db "groupadd: new group ",0
gd_s_usage:     db "usage: groupdel name",10,0
gd_s_primary:   db "groupdel: it is the primary group of a user",10,0
gd_s_log:       db "groupdel: removed group ",0
gd_s_name:      db "groupdel",0
ac_s_nouser:    db "no such user",10,0
ac_s_nogroup:   db "no such group",10,0
