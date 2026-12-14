;=============================================================================
; LinCPC user bank 1 - login, su, sudo and what they share
;
; All three run with effective uid 0 (login is started by getty as root; su
; and sudo are setuid root), check a password against /etc/shadow, write
; /var/log/auth.log and then give up or switch identity for good before the
; user's program starts.
;=============================================================================
LG_TRIES        equ 0
LG_UID          equ 1                   ; 2
LG_GID          equ 3                   ; 2
LG_GRP          equ 5                   ; 8: supplementary groups
LG_FLAG         equ 13
LG_ARGS         equ 14                  ; 2
LG_NAME         equ 16                  ; 32: user name
LG_PASS         equ 48                  ; 64: typed password / line buffer
LG_PW           equ 112                 ; 128: line of /etc/passwd
LG_SH           equ 240                 ; 128: line of /etc/shadow / reader
LG_CR           equ 368                 ; 72: hash work area
LG_TAREA        equ 448                 ; the account tools' work area (lg_tools)

;-----------------------------------------------------------------------------
; ask - HL = prompt, DE = buffer, B = buffer size, C = 1: echo '*' only
; out: A = length, buffer NUL terminated. CF=1 at end of input.
;-----------------------------------------------------------------------------
ask:    push bc
        push de
        call puts
        pop de
        pop bc
        push de
        push bc
        ld a,COOKED
        dec c
        jr nz,.flags
        or 1<<TL_MASK
.flags  ld c,a
        xor a
        ld b,TIOCSFLAGS
        SYS NR_IOCTL
        pop bc
        pop hl
        push hl
        ld c,b
        ld b,0
        dec bc
        xor a
        SYS NR_READ
        push af
        push bc
        xor a
        ld b,TIOCSFLAGS
        ld c,COOKED
        SYS NR_IOCTL
        pop bc
        pop af
        pop hl
        ret c
        ld a,b
        or c
        scf
        ret z
        add hl,bc
        dec hl
        ld a,(hl)
        cp 10
        jr z,.cut
        inc hl
        inc c
.cut    ld (hl),0
        ld a,c
        dec a
        or a
        ret

; ap_strn - copy at most B characters of string HL to DE. DE -> the NUL.
ap_strn:
.loop   ld a,(hl)
        ld (de),a
        or a
        ret z
        inc hl
        inc de
        djnz .loop
        xor a
        ld (de),a
        ret

; ap_stamp - append "dd/MM/yyyy HH:MM:SS " at DE
ap_stamp:
        ld hl,-8
        add hl,sp
        ld sp,hl
        push de
        push hl
        SYS NR_TIME
        pop hl
        pop de
        ld c,(hl)
        inc hl
        ld b,(hl)                       ; BC = year
        inc hl
        ld a,(hl)                       ; month
        inc hl
        push af
        ld a,(hl)                       ; day
        inc hl
        call .two
        ld a,'/'
        call .one
        pop af
        call .two
        ld a,'/'
        call .one
        push hl
        ld h,b
        ld l,c
        call ap_dec
        pop hl
        ld a,' '
        call .one
        ld a,(hl)
        inc hl
        call .two
        ld a,':'
        call .one
        ld a,(hl)
        inc hl
        call .two
        ld a,':'
        call .one
        ld a,(hl)
        call .two
        ld a,' '
        call .one
        ld hl,8
        add hl,sp
        ld sp,hl
        ret
.two    push bc
        ld c,'0'-1
.tens   inc c
        sub 10
        jr nc,.tens
        add a,'0'+10
        ld b,a
        ld a,c
        ld (de),a
        inc de
        ld a,b
        pop bc
.one    ld (de),a
        inc de
        ret

;-----------------------------------------------------------------------------
; authlog - HL = text, DE = second text or 0. Appends
;     dd/MM/yyyy HH:MM:SS <text><second text> [uid N]
; to /var/log/auth.log; N is the real uid of the caller. The log is 0640
; root, so only root and the setuid tools can write it.
;-----------------------------------------------------------------------------
authlog:
        push ix
        ld ix,0
        add ix,sp
        push de                         ; (ix-2)
        push hl                         ; (ix-4)
        ld hl,-176
        add hl,sp
        ld sp,hl
        push hl                         ; start of the line
        ex de,hl
        call ap_stamp
        ld l,(ix-4)
        ld h,(ix-3)
        ld b,44
        call ap_strn
        ld l,(ix-2)
        ld h,(ix-1)
        ld a,h
        or l
        ld b,90
        call nz,ap_strn
        ld hl,lg_s_uid
        call strcpy
        push de
        SYS NR_GETUID
        pop de
        call ap_dec
        ld a,']'
        ld (de),a
        inc de
        ld a,10
        ld (de),a
        inc de
        pop hl
        push hl
        ex de,hl
        or a
        sbc hl,de
        push hl                         ; length
        ld hl,lg_p_authlog
        ld b,O_WRONLY|O_APPEND|O_CREAT
        ld de,#1A0
        SYS NR_OPEN
        pop bc
        pop hl
        jr c,.out
        push af
        SYS NR_WRITE
        pop af
        SYS NR_CLOSE
.out    ld sp,ix
        pop ix
        ret

; grp_split - HL = "name:x:gid:members" -> DE = gid text, HL = member list.
; CF=1 if the line has fewer than four fields.
grp_split:
        ld b,2
.c1     ld a,(hl)
        or a
        scf
        ret z
        inc hl
        cp ':'
        jr nz,.c1
        djnz .c1
        ld d,h
        ld e,l
.c2     ld a,(hl)
        or a
        scf
        ret z
        inc hl
        cp ':'
        jr nz,.c2
        dec hl
        ld (hl),0
        inc hl
        or a
        ret

;-----------------------------------------------------------------------------
; helpers on the LG_ work area
;-----------------------------------------------------------------------------
lg_getpw:                               ; passwd line of LG_NAME -> LG_PW
        call iv_lg_pw
        ex de,hl
        call iv_lg_name
        jp getpwnam

lg_field:                               ; A = field number -> HL
        push af
        call iv_lg_pw
        pop af
        jp field_n

lg_wipe:                                ; forget the typed password
        call iv_lg_pass
        ld b,64
.loop   ld (hl),0
        inc hl
        djnz .loop
        ret

lg_log: push hl                         ; authlog(HL, LG_NAME)
        call iv_lg_name
        ex de,hl
        pop hl
        jp authlog

; lg_auth - is LG_PASS the password of user LG_NAME?
; out: Z = yes, and the user's passwd line is in LG_PW
lg_auth:
        call lg_getpw
        jr c,.bad
        call iv_lg_sh
        ex de,hl
        call iv_lg_name
        ld b,h
        ld c,l
        ld hl,lg_p_shadow
        xor a
        call db_lookup
        jr c,.bad
        ld a,1
        call field_n
        push hl                         ; the stored hash
        ld hl,LG_CR
        call ivar
        push hl
        pop ix
        call iv_lg_pass
        pop de
        call pw_check
        push af
        call lg_wipe
        pop af
        ret
.bad    call lg_wipe
        or 1
        ret

; lg_tools - call the routine HL of the account tools (account.asm) for the
; user LG_NAME, with their work area placed above ours. Its flags come back.
lg_tools:
        push hl
        call iv_lg_name
        ex de,hl
        pop hl
        push iy
        ld bc,LG_TAREA
        add iy,bc
        call .go
        pop iy
        ret
.go     jp (hl)

; lg_ids - LG_UID, LG_GID and the supplementary groups of the user whose
; passwd line is in LG_PW (name in LG_NAME)
lg_ids: ld a,2
        call lg_field
        call atoi
        ld (iy+LG_UID),e
        ld (iy+LG_UID+1),d
        ld a,3
        call lg_field
        call atoi
        ld (iy+LG_GID),e
        ld (iy+LG_GID+1),d
        call lg_nogroups
        ld hl,lg_p_group
        ld b,O_RDONLY
        SYS NR_OPEN
        ret c
        call iv_lg_sh
        push hl
        pop ix
        ld (ix+0),a
        ld (ix+1),0
        ld (iy+LG_TRIES),0              ; groups found
.line   call iv_lg_pass
        push hl
        ld b,64
        call rd_line
        pop hl
        jr c,.eof
        call grp_split                  ; DE = gid text, HL = members
        jr c,.line
        push de
        push hl
        call iv_lg_name
        ex de,hl
        pop hl
        call in_list
        pop hl
        jr nz,.line
        call atoi                       ; DE = gid
        ld a,(iy+LG_TRIES)
        cp 4
        jr nc,.line
        add a,a
        ld c,a
        ld b,0
        call iv_lg_grp
        add hl,bc
        ld (hl),e
        inc hl
        ld (hl),d
        inc (iy+LG_TRIES)
        jr .line
.eof    ld a,(ix+0)
        SYS NR_CLOSE
        ret

lg_nogroups:
        call iv_lg_grp
        ld b,8
.loop   ld (hl),#FF
        inc hl
        djnz .loop
        ret

; lg_become - switch to LG_UID / LG_GID / LG_GRP for good and run the shell
; named in LG_PW. A = 1: start in the home directory, which is made first
; (the user's, 0700) if it is not there: /home is on the SD card, where a
; user's home appears at the first login.
lg_become:
        push af
        or a
        jr z,.mkh
        ld a,5
        call lg_field
        ld a,(hl)
        or a
        jr z,.mkh
        push hl
        call iv_lg_pass                 ; (the password is done with)
        ex de,hl
        pop hl
        push hl
        SYS NR_STAT
        pop hl
        jr nc,.mkh
        push hl
        ld de,#1C0
        SYS NR_MKDIR
        pop hl
        jr c,.mkh
        push hl
        ld de,#1C0
        SYS NR_CHMOD
        pop hl
        ld e,(iy+LG_UID)
        ld d,(iy+LG_UID+1)
        ld c,(iy+LG_GID)
        ld b,(iy+LG_GID+1)
        SYS NR_CHOWN
.mkh    call iv_lg_grp
        SYS NR_SETGROUPS
        ld l,(iy+LG_GID)
        ld h,(iy+LG_GID+1)
        SYS NR_SETGID
        ld l,(iy+LG_UID)
        ld h,(iy+LG_UID+1)
        SYS NR_SETUID
        jr nc,.ids
        pop bc
        ld a,1                          ; never go on as root by accident
        ret
.ids    pop af
        or a
        jr z,.shell
        ld a,5
        call lg_field
        SYS NR_CHDIR
        jr nc,.shell
        ld hl,lg_s_slash
        SYS NR_CHDIR
.shell  ld a,6
        call lg_field
        ld a,(hl)
        or a
        jr nz,.exec
        ld hl,lg_s_sh
.exec   ld de,lg_s_dashl               ; a login shell: it runs the profiles
        SYS NR_EXEC
        ld hl,lg_s_sh
        jp die

;-----------------------------------------------------------------------------
; login [-f uid]
;-----------------------------------------------------------------------------
cmd_login:
        push hl
        SYS NR_GETUID
        pop hl
        ld a,d
        or e
        jr z,.root
        ld hl,lg_s_notroot
        call eputs
        ld a,1
        ret
.root   ld (iy+LG_FLAG),0
        call arg_next
        jr z,.ask
        call arg_next                   ; "-f uid": already authenticated
        jr z,.ask
        ex de,hl
        call atoi
        push de
        call iv_lg_pw
        ex de,hl
        pop hl
        call getpwuid
        jp nc,.session
.ask    ld (iy+LG_FLAG),1
        ld (iy+LG_TRIES),3
.again  call iv_lg_pass
        push hl
        ex de,hl
        call get_hostname
        pop hl
        call puts
        call iv_lg_name
        ex de,hl
        ld hl,lg_s_login
        ld bc,#2000
        call ask
        jr c,.quit
        or a
        jr z,.again
        call iv_lg_pass
        ex de,hl
        ld hl,lg_s_pass
        ld bc,#4001
        call ask
        jr c,.quit
        call lg_auth
        jr z,.good
        ld hl,lg_s_failed
        call lg_log
        ld hl,pol_fail                  ; too many in a row lock the account
        call lg_tools
        jr nz,.wait
        ld hl,lg_s_locked
        call lg_log
.wait   ld hl,2*HZ
        SYS NR_SLEEP
        ld hl,lg_s_incorrect
        call puts
        dec (iy+LG_TRIES)
        jr nz,.again
.quit   ld a,1
        ret
.good   ld hl,pol_good
        call lg_tools
        jr z,.session
        ld hl,lg_s_expired              ; the password is too old: a new one
        call puts                       ; first, or no session
        call iv_lg_name
        ex de,hl
        ld hl,lg_p_passwd
        ld bc,0
        SYS NR_SPAWN
        jr c,.quit
        ld b,0
        SYS NR_WAIT
        ld a,c
        or a
        jr nz,.quit
.session
        xor a
        call lg_field
        push hl
        call iv_lg_name
        ex de,hl
        pop hl
        ld b,31
        call ap_strn
        ld c,(iy+LG_FLAG)
        push bc
        call lg_ids
        xor a
        ld b,TIOCSLOGIN                 ; the terminal belongs to the user
        ld c,1
        ld l,(iy+LG_UID)
        ld h,(iy+LG_UID+1)
        SYS NR_IOCTL
        ld hl,lg_s_opened
        call lg_log
        pop bc
        dec c
        jr nz,.go
        ld hl,lg_p_motd
        call cat_file
.go     ld a,1
        jp lg_become

;-----------------------------------------------------------------------------
; su [-] [user]     (default: root; "-" starts in the user's home)
;-----------------------------------------------------------------------------
cmd_su: ld (iy+LG_FLAG),0
        call arg_next
        jr z,.root
        ld a,(de)
        cp '-'
        jr nz,.named
        ld (iy+LG_FLAG),1
        call arg_next
        jr nz,.named
.root   ld de,lg_s_rootname
.named  call iv_lg_name
        ex de,hl
        ld b,31
        call ap_strn
        call lg_getpw
        jr nc,.known
        ld hl,lg_s_nouser
        call eputs
        ld a,1
        ret
.known  SYS NR_GETUID
        ld a,h
        or l
        jr z,.ok                        ; root asks nobody
        call iv_lg_pass
        ex de,hl
        ld hl,lg_s_pass
        ld bc,#4001
        call ask
        call lg_auth
        jr z,.ok
        ld hl,lg_s_sufail
        call lg_log
        ld hl,HZ
        SYS NR_SLEEP
        ld hl,lg_s_denied
        call eputs
        ld a,1
        ret
.ok     ld hl,lg_s_suok
        call lg_log
        call lg_ids
        ld a,(iy+LG_FLAG)
        jp lg_become

;-----------------------------------------------------------------------------
; sudo command [arguments]
; /etc/sudoers lists who may: one "user" or "%group" per line. The caller
; proves who they are with their own password.
;-----------------------------------------------------------------------------
cmd_sudo:
        ld (iy+LG_ARGS),l
        ld (iy+LG_ARGS+1),h
        ld a,(hl)
        or a
        jr nz,.have
        ld hl,lg_s_sudouse
        call eputs
        ld a,2
        ret
.have   SYS NR_GETUID
        ld a,h
        or l
        jr z,.run
        push hl
        call iv_lg_pw
        ex de,hl
        pop hl
        call getpwuid
        jr c,.deny
        push hl
        call iv_lg_name
        ex de,hl
        pop hl
        ld b,31
        call ap_strn
        call sd_allowed
        jr nz,.deny
        ld hl,lg_s_sudopw
        call puts
        call iv_lg_name
        call puts
        call iv_lg_pass
        ex de,hl
        ld hl,lg_s_colon
        ld bc,#4001
        call ask
        call lg_auth
        jr z,.run
        ld hl,lg_s_sudofail
        call lg_log
        ld hl,HZ
        SYS NR_SLEEP
        ld hl,lg_s_denied+4
        call eputs
        ld a,1
        ret
.deny   ld hl,lg_s_sudono
        call lg_log
        call iv_lg_name
        call eputs
        ld hl,lg_s_notsudoer
        call eputs
        ld a,1
        ret
.run    ld l,(iy+LG_ARGS)
        ld h,(iy+LG_ARGS+1)
        ex de,hl
        ld hl,lg_s_sudocmd
        call authlog
        ld hl,0
        SYS NR_SETUID                   ; real and effective uid 0
        ld hl,0
        SYS NR_SETGID
        call lg_nogroups
        call iv_lg_grp
        SYS NR_SETGROUPS
        ld l,(iy+LG_ARGS)
        ld h,(iy+LG_ARGS+1)
        ld bc,0
        ld a,1
        call run_cmd
        ld hl,lg_s_sudo
        jp die

; sd_allowed - Z if /etc/sudoers lets user LG_NAME (the caller) in
sd_allowed:
        ld hl,lg_p_sudoers
        ld b,O_RDONLY
        SYS NR_OPEN
        jr c,.no
        call iv_lg_sh
        push hl
        pop ix
        ld (ix+0),a
        ld (ix+1),0
        ld (iy+LG_TRIES),1
.line   call iv_lg_pass
        push hl
        ld b,64
        call rd_line
        pop hl
        jr c,.eof
        push hl                         ; only the first word counts
.word   ld a,(hl)
        cp 33
        jr c,.cut
        inc hl
        jr .word
.cut    ld (hl),0
        pop hl
        ld a,(hl)
        or a
        jr z,.line
        cp '#'
        jr z,.line
        cp '%'
        jr z,.group
        ex de,hl
        call iv_lg_name
        call strcmp
        jr nz,.line
.yes    ld (iy+LG_TRIES),0
.eof    ld a,(ix+0)
        SYS NR_CLOSE
        ld a,(iy+LG_TRIES)
        or a
        ret
.group  inc hl
        call sd_ingroup
        jr z,.yes
        jr .line
.no     or 1
        ret

; sd_ingroup - HL = group name -> Z if the caller's real gid or one of its
; supplementary groups (as the kernel knows them) is that group
sd_ingroup:
        push hl
        call iv_lg_pw
        ex de,hl
        pop hl
        call getgrnam
        jr c,.no
        ld a,2
        call field_n
        call atoi                       ; DE = gid
        push de
        SYS NR_GETGID
        pop de
        or a
        sbc hl,de
        ret z
        push de
        call iv_lg_grp
        push hl
        SYS NR_GETGROUPS
        pop hl
        pop de
        ld b,4
.loop   ld a,(hl)
        inc hl
        cp e
        jr nz,.next
        ld a,(hl)
        cp d
        ret z
.next   inc hl
        djnz .loop
.no     or 1
        ret

lg_p_shadow:    db "/etc/shadow",0
lg_p_group:     db "/etc/group",0
lg_p_sudoers:   db "/etc/sudoers",0
lg_p_motd:      db "/etc/motd",0
lg_p_authlog:   db "/var/log/auth.log",0
lg_s_uid:       db " [uid ",0
lg_s_slash:     db "/",0
lg_s_sh:        db "/bin/sh",0
lg_s_dashl:     db "-l",0
lg_s_rootname:  db "root",0
lg_s_login:     db " login: ",0
lg_s_pass:      db "Password: ",0
lg_s_incorrect: db "Login incorrect",10,10,0
lg_s_notroot:   db "login: must be run by root",10,0
lg_s_failed:    db "login: FAILED LOGIN for ",0
lg_s_locked:    db "login: too many failed logins, LOCKED ",0
lg_s_expired:   db "Your password has expired. Choose a new one.",10,0
lg_p_passwd:    db "/bin/passwd",0
lg_s_opened:    db "login: session opened for ",0
lg_s_nouser:    db "su: unknown user",10,0
lg_s_sufail:    db "su: FAILED su to ",0
lg_s_suok:      db "su: session opened for ",0
lg_s_denied:    db "su: Authentication failure",10,0
lg_s_sudouse:   db "usage: sudo command [arguments]",10,0
lg_s_sudopw:    db "[sudo] password for ",0
lg_s_colon:     db ": ",0
lg_s_sudofail:  db "sudo: FAILED password for ",0
lg_s_sudono:    db "sudo: NOT in sudoers: ",0
lg_s_notsudoer: db " is not in the sudoers file. This incident will be reported.",10,0
lg_s_sudocmd:   db "sudo: COMMAND=",0
lg_s_sudo:      db "sudo",0
