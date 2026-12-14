;=============================================================================
; LinCPC user bank 2 - system tools
;   uname free df mount umount date clear dmesg
;   chvt fgconsole openvt ws wmctrl xterm help
;=============================================================================

;-----------------------------------------------------------------------------
; uname [-a | -s | -n | -r | -v | -m]
;-----------------------------------------------------------------------------
cmd_uname:
        push hl
        ld hl,0
        call ivar
        push hl
        ld a,SI_UNAME
        SYS NR_SYSINFO                  ; sysname, release, version, machine
        pop ix
        pop hl
        call u_skip
        cp '-'
        ld a,'s'
        jr nz,.one
        inc hl
        ld a,(hl)
.one    cp 'a'
        jr z,.all
        call .field
.nl     call newline
        xor a
        ret
.all    ld a,'s'
        call .field
        ld a,'n'
        call .sp
        ld a,'r'
        call .sp
        ld a,'v'
        call .sp
        ld a,'m'
        call .sp
        jr .nl
.sp     push af
        ld a,' '
        call putc
        pop af
.field  cp 'n'
        jr z,.node
        ld b,0
        cp 's'
        jr z,.put
        inc b
        cp 'r'
        jr z,.put
        inc b
        cp 'v'
        jr z,.put
        inc b
.put    push ix
        pop hl
        ld a,b
        call field_n
        jp puts
.node   ld hl,64
        call ivar
        push hl
        ex de,hl
        call get_hostname
        pop hl
        jp puts

;-----------------------------------------------------------------------------
; free - the page pool (256 byte pages shared by files, pipes, consoles and
; windows) and the 16K of per-process memory
;-----------------------------------------------------------------------------
cmd_free:
        ld hl,0
        call ivar
        push hl
        xor a
        SYS NR_SYSINFO
        pop ix
        ld hl,fr_s_head
        call puts
        SAY "Pool (K)  "
        ld l,(ix+2)
        ld h,(ix+3)
        ld e,(ix+4)
        ld d,(ix+5)
        call .kb
        ex de,hl
        call .kb
        ex de,hl
        call .row
        SAY "Pool pages"
        ld l,(ix+2)
        ld h,(ix+3)
        ld e,(ix+4)
        ld d,(ix+5)
        call .row
        SAY "Proc pages"
        ld hl,64                        ; 127 with a RAM expansion: the
        ld a,(ix+6)                     ; screen is then in base page 1
        cp 6
        jr c,.ppg
        ld l,127
.ppg    ld e,(ix+7)
        ld d,0
        call .row
        ld a,(ix+9)                     ; swap: 32K for each page of its map
        or a
        jr z,.noswap
        ld l,a
        ld h,0
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,hl
        push hl
        ld e,(ix+10)
        ld d,(ix+11)
        inc de
        inc de
        inc de
        srl d
        rr e
        srl d
        rr e                            ; K in use, rounded up
        or a
        sbc hl,de
        ex de,hl
        pop hl
        push hl
        push de
        SAY "Swap (K)  "
        pop de
        pop hl
        call .row
.noswap SAY "RAM: "
        ld l,(ix+0)
        ld h,(ix+1)
        call put_dec
        SAY "K in the machine, "
        ld l,(ix+6)
        ld h,0
        call put_dec
        SAY " switchable 16K banks\n"
        xor a
        ret
.kb     srl h
        rr l
        srl h
        rr l
        ret
; HL = total, DE = free
.row    ld a,8
        call put_dec_w
        push hl
        or a
        sbc hl,de
        ld a,8
        call put_dec_w
        pop hl
        ex de,hl
        ld a,8
        call put_dec_w
        jp newline
fr_s_head:
        db "             total    used    free",10,0

;-----------------------------------------------------------------------------
; df - mounted file systems
; mount            list them
; mount [-t type] source directory          (root)
; mount directory|device                    (looked up in /etc/fstab; users
;                                            may do this for "user" entries)
; umount directory
;-----------------------------------------------------------------------------
MT_UMOUNT       equ 0
MT_TYPE         equ 1                   ; 2: type name
MT_SRC          equ 3                   ; 2
MT_DIR          equ 5                   ; 2
MT_OPTS         equ 7                   ; 2
MT_INTAB        equ 9                   ; the request came from /etc/fstab
MT_RD           equ 10                  ; 68
MT_LINE         equ 78                  ; 100
MT_BUF          equ 178                 ; 32: mount table entry / sysinfo

; mt_get - C = mount slot: IX = entry. Z if it is not in use.
mt_get: ld hl,MT_BUF
        call ivar
        push hl
        ld a,SI_MOUNT
        SYS NR_SYSINFO
        pop ix
        ld a,(ix+M_INO)
        or (ix+M_INO+1)
        ret

; mt_fsname - name of the file system type of entry IX
mt_fsname:
        ld a,(ix+M_FS)
        dec a
        jr nz,.table
        ld a,(ix+M_PATH+1)              ; ramfs: the root, or a tmpfs
        or a
        ld hl,mt_s_rootfs
        jr z,.put
        xor a
.table  ld hl,mt_s_types
        call field_n
.put    ld a,8
        jp puts_pad

cmd_df: ld hl,df_s_head
        call puts
        ld hl,MT_BUF                    ; the root is not in the mount table
        call ivar
        push hl
        pop ix
        ld (ix+M_FS),FS_RAMFS
        ld (ix+M_PATH),'/'
        ld (ix+M_PATH+1),0
        call .line
        ld c,0
.loop   push bc
        call mt_get
        call nz,.line
        pop bc
        inc c
        ld a,c
        cp NMOUNT
        jr c,.loop
        xor a
        ret
.line   call mt_fsname
        ld a,(ix+M_FS)
        dec a
        jr nz,.nosize
        push ix                         ; ramfs and tmpfs share the page pool
        ld hl,MT_LINE
        call ivar
        push hl
        xor a
        SYS NR_SYSINFO
        pop ix
        ld l,(ix+2)
        ld h,(ix+3)
        ld e,(ix+4)
        ld d,(ix+5)
        srl h
        rr l
        srl h
        rr l
        srl d
        rr e
        srl d
        rr e
        ld a,6
        call put_dec_w
        push hl
        or a
        sbc hl,de
        ld a,6
        call put_dec_w
        pop hl
        ex de,hl
        ld a,6
        call put_dec_w
        pop ix
        jr .path
.nosize SAY "     -     -     -"
.path   ld a,' '
        call putc
        push ix
        pop hl
        ld de,M_PATH
        add hl,de
        call puts
        jp newline
df_s_head:
        db "Type    Size(K)  Used Avail Mounted on",10,0
mt_s_rootfs:
        db "rootfs",0
mt_s_types:
        db "tmpfs",0,"devfs",0,"proc",0,"binfs",0,"m4fs",0,"cpmfs",0

cmd_umount:
        ld a,1
        jr mt_main
cmd_mount:
        xor a
mt_main:
        ld (iy+MT_UMOUNT),a
        xor a
        ld (iy+MT_INTAB),a
        ld (iy+MT_TYPE),a
        ld (iy+MT_TYPE+1),a
        ld (iy+MT_OPTS),a
        ld (iy+MT_OPTS+1),a
        call u_skip
        or a
        jr nz,.args
        bit 0,(iy+MT_UMOUNT)
        jp nz,.usage
        ld hl,mt_s_root
        call puts
        ld c,0                          ; list
.list   push bc
        call mt_get
        jr z,.lnext
        call mt_fsname
        SAY " on "
        push ix
        pop hl
        ld de,M_PATH
        add hl,de
        call puts
        bit 0,(ix+M_FLAGS)
        ld hl,mt_s_rw
        jr z,.lflag
        ld hl,mt_s_ro
.lflag  call puts
.lnext  pop bc
        inc c
        ld a,c
        cp NMOUNT
        jr c,.list
        xor a
        ret
.args   cp '-'
        jr nz,.operands
        call arg_next                   ; "-t"
        call arg_next
        jp z,.usage
        ld (iy+MT_TYPE),e
        ld (iy+MT_TYPE+1),d
.operands
        call arg_next
        jp z,.usage
        ld (iy+MT_SRC),e
        ld (iy+MT_SRC+1),d
        ld (iy+MT_DIR),e
        ld (iy+MT_DIR+1),d
        call arg_next
        jr z,.fstab
        ld (iy+MT_DIR),e
        ld (iy+MT_DIR+1),d
        jr .perm
.fstab  call mt_fstab                   ; one operand: /etc/fstab knows the rest
        jr nc,.perm
        bit 0,(iy+MT_UMOUNT)
        jr nz,.perm                     ; umount of something not in fstab
        ld hl,mt_s_nofstab
        jp .fail
.perm   SYS NR_GETUID                   ; HL = real uid
        ld a,h
        or l
        jr z,.go
        ld a,(iy+MT_INTAB)              ; a user: only "user" fstab entries
        or a
        jr z,.denied
        ld l,(iy+MT_OPTS)
        ld h,(iy+MT_OPTS+1)
        ld a,h
        or l
        jr z,.denied
        ld de,mt_s_user
        call in_list
        jr z,.go
.denied ld hl,mt_s_denied
        jp .fail
.go     bit 0,(iy+MT_UMOUNT)
        jr z,.mount
        ld l,(iy+MT_DIR)
        ld h,(iy+MT_DIR+1)
        SYS NR_UMOUNT
        jr .done
.mount  ld l,(iy+MT_TYPE)
        ld h,(iy+MT_TYPE+1)
        ld a,h
        or l
        jr nz,.type
        ld hl,mt_s_m4fs                 ; no type given: /dev/m4 means m4fs,
        ld e,(iy+MT_SRC)                ; anything else a tmpfs
        ld d,(iy+MT_SRC+1)
        push hl
        ld hl,mt_s_devm4
        call strcmp
        pop hl
        jr z,.type
        ld hl,mt_s_tmpfs
.type   ld de,mt_t_types
.tloop  ld a,(de)
        or a
        jr z,.badtype
        push de
        call u_wordeq
        pop de
        push af
.tskip  ld a,(de)
        inc de
        or a
        jr nz,.tskip
        pop af
        jr z,.tfound
        inc de
        jr .tloop
.tfound ld a,(de)
        ld b,a
        ld c,0
        ld l,(iy+MT_OPTS)
        ld h,(iy+MT_OPTS+1)
        ld a,h
        or l
        jr z,.call
        push bc
        ld de,mt_s_roopt
        call in_list
        pop bc
        jr nz,.call
        inc c                           ; read-only
.call   ld l,(iy+MT_SRC)
        ld h,(iy+MT_SRC+1)
        ld e,(iy+MT_DIR)
        ld d,(iy+MT_DIR+1)
        SYS NR_MOUNT
.done   ld hl,mt_s_mount
        jp c,die
        xor a
        ret
.badtype
        ld hl,mt_s_badtype
.fail   call eputs
        ld a,1
        ret
.usage  ld hl,mt_s_usage
        jp u_usage

; mt_fstab - find the /etc/fstab line whose device or directory is MT_SRC
; and take source, directory, type and options from it. CF=1 if none.
mt_fstab:
        ld hl,mt_s_fstab
        ld b,O_RDONLY
        SYS NR_OPEN
        ret c
        ld hl,MT_RD
        call ivar
        push hl
        pop ix
        ld (ix+0),a
        ld (ix+1),0
.line   ld hl,MT_LINE
        call ivar
        push hl
        ld b,100
        call rd_line
        pop hl
        jr c,.eof
        ld a,(hl)
        cp '#'
        jr z,.line
        call arg_next                   ; device
        jr z,.line
        push de
        call arg_next                   ; directory
        pop bc
        jr z,.line
        push hl
        push bc
        push de
        ld l,(iy+MT_SRC)
        ld h,(iy+MT_SRC+1)
        call strcmp                     ; the directory?
        pop de
        pop bc
        jr z,.hit
        push bc
        push de
        ld d,b
        ld e,c
        ld l,(iy+MT_SRC)
        ld h,(iy+MT_SRC+1)
        call strcmp                     ; the device?
        pop de
        pop bc
        jr z,.hit
        pop hl
        jr .line
.hit    ld (iy+MT_SRC),c
        ld (iy+MT_SRC+1),b
        ld (iy+MT_DIR),e
        ld (iy+MT_DIR+1),d
        pop hl
        call arg_next
        jr z,.found
        ld (iy+MT_TYPE),e
        ld (iy+MT_TYPE+1),d
        call arg_next
        jr z,.found
        ld (iy+MT_OPTS),e
        ld (iy+MT_OPTS+1),d
.found  ld (iy+MT_INTAB),1
        ld a,(ix+0)
        SYS NR_CLOSE
        or a
        ret
.eof    ld a,(ix+0)
        SYS NR_CLOSE
        scf
        ret
mt_t_types:
        db "tmpfs",0,FS_RAMFS
        db "ramfs",0,FS_RAMFS
        db "devfs",0,FS_DEVFS
        db "proc",0,FS_PROCFS
        db "m4fs",0,FS_M4FS
        db "cpmfs",0,FS_CPMFS
        db 0
mt_s_fstab:     db "/etc/fstab",0
mt_s_devm4:     db "/dev/m4",0
mt_s_m4fs:      db "m4fs",0
mt_s_tmpfs:     db "tmpfs",0
mt_s_user:      db "user",0
mt_s_roopt:     db "ro",0
mt_s_root:      db "rootfs   on / (rw)",10,0
mt_s_rw:        db " (rw)",10,0
mt_s_ro:        db " (ro)",10,0
mt_s_mount:     db "mount",0
mt_s_nofstab:   db "mount: not in /etc/fstab - give source and directory",10,0
mt_s_denied:    db "mount: only root can do that (no 'user' entry in /etc/fstab)",10,0
mt_s_badtype:   db "mount: unknown file system type",10,0
mt_s_usage:     db "usage: mount [[-t type] source] directory    umount directory",10,0

;-----------------------------------------------------------------------------
; date                         show the clock
; date dd/MM/yyyy HH:MM[:SS]   set it (root). The kernel refuses anything
;                              before 11/12/2026 or not a real date.
;-----------------------------------------------------------------------------
cmd_date:
        call u_skip
        or a
        jr nz,.set
        ld hl,0
        call ivar
        push hl
        SYS NR_TIME
        pop ix
        ld a,(ix+3)
        call put_dec2
        ld a,'/'
        call putc
        ld a,(ix+2)
        call put_dec2
        ld a,'/'
        call putc
        ld l,(ix+0)
        ld h,(ix+1)
        call put_dec
        ld a,' '
        call putc
        ld a,(ix+4)
        call put_dec2
        ld a,':'
        call putc
        ld a,(ix+5)
        call put_dec2
        ld a,':'
        call putc
        ld a,(ix+6)
        call put_dec2
        ld a,(ix+7)
        dec a
        ld hl,dt_s_rtc
        jr z,.src
        ld hl,dt_s_soft
.src    call puts
        xor a
        ret
.set    push hl
        ld hl,0
        call ivar
        push hl
        pop ix
        pop hl
        call atoi                       ; day
        jr c,.bad
        ld (ix+3),e
        call .sep
        call atoi                       ; month
        jr c,.bad
        ld (ix+2),e
        call .sep
        call atoi                       ; year
        jr c,.bad
        ld (ix+0),e
        ld (ix+1),d
        call u_skip
        call atoi                       ; hour
        jr c,.bad
        ld (ix+4),e
        call .sep
        call atoi                       ; minute
        jr c,.bad
        ld (ix+5),e
        ld (ix+6),0
        ld a,(hl)
        cp ':'
        jr nz,.stime
        inc hl
        call atoi
        jr c,.bad
        ld (ix+6),e
.stime  push ix
        pop hl
        SYS NR_STIME
        jr nc,.ok
        cp EINVAL
        jr z,.bad
        ld hl,dt_s_date
        jp die
.ok     xor a
        ret
.bad    ld hl,dt_s_bad
        call eputs
        ld a,1
        ret
.sep    ld a,(hl)                       ; '/', '-', '.' or ':' between numbers
        or a
        ret z
        inc hl
        ret
dt_s_rtc:       db " (SYMBiFACE II RTC)",10,0
dt_s_soft:      db " (software clock)",10,0
dt_s_date:      db "date",0
dt_s_bad:       db "date: need dd/MM/yyyy HH:MM[:SS], a real date, 11/12/2026 or later",10,0

;-----------------------------------------------------------------------------
; clear        dmesg
;-----------------------------------------------------------------------------
cmd_clear:
        ld hl,u_s_cls
        call puts
        xor a
        ret

cmd_dmesg:
        ld de,0
.loop   push de
        ld hl,0
        call ivar
        push hl
        ld bc,128
        SYS NR_KLOG
        pop hl
        pop de
        jr c,.fail
        ld a,b
        or c
        ret z
        push de
        push bc
        ld a,1
        SYS NR_WRITE
        pop bc
        pop hl
        add hl,bc
        ex de,hl
        jr .loop
.fail   ld hl,dm_s_dmesg
        jp die
dm_s_dmesg:
        db "dmesg",0

;-----------------------------------------------------------------------------
; chvt N            show console N (1-6) or desktop N-6 (7-10)
; fgconsole         number of the console or desktop on screen
;-----------------------------------------------------------------------------
cmd_chvt:
        call u_skip
        call atoi
        jr c,.usage
        ld a,e
        dec a
        cp NVT+NDESK
        jr nc,.usage
        ld b,a
        ld a,1
        SYS NR_VT
        xor a
        ret
.usage  ld hl,cv_s_usage
        jp u_usage
cv_s_usage:
        db "usage: chvt N   (1-6 consoles, 7-10 desktops 1-4)",10,0

cmd_fgconsole:
        xor a
        SYS NR_VT
        inc a
        ld l,a
        ld h,0
        call put_dec
        call newline
        xor a
        ret

;-----------------------------------------------------------------------------
; term_setup - HL = "/dev/..." of the terminal this process was attached to:
; open it as descriptors 0-2, own it as foreground group, cooked mode
;-----------------------------------------------------------------------------
term_setup:
        ld b,O_RDWR
        SYS NR_OPEN
        ret c
        xor a
        ld b,1
        SYS NR_DUP2
        xor a
        ld b,2
        SYS NR_DUP2
        SYS NR_GETPID
        xor a
        ld b,TIOCSPGRP
        SYS NR_IOCTL
        xor a
        ld b,TIOCSFLAGS
        ld c,COOKED
        SYS NR_IOCTL
        ld hl,u_s_reset
        call puts
        or a
        ret
u_s_reset:
        db 27,"c",0

; term_child - second, hidden stage of openvt / xterm, running detached:
;   HL = "N [command]", DE = device name ending in a digit, A = VT operation
; Attaches to terminal N, opens it, drops any privilege and runs the
; command (default: the shell).
TC_PATH         equ 0                   ; 16
TC_OP           equ 16
TC_N            equ 17
TC_CMD          equ 18                  ; 2
term_child:
        ld (iy+TC_OP),a
        push de
        call u_skip
        call atoi
        ld (iy+TC_N),e
        call u_skip
        ld (iy+TC_CMD),l
        ld (iy+TC_CMD+1),h
        ld hl,TC_PATH
        call ivar
        ex de,hl
        pop hl
        push de
        call strcpy
        dec de                          ; the digit of the device name
        ld a,(iy+TC_N)
        cp NVT
        jr c,.con
        sub NVT+1
.con    add a,'1'
        ld (de),a
        ld b,(iy+TC_N)
        ld a,(iy+TC_OP)
        SYS NR_VT
        pop hl
        jr c,.fail
        call term_setup
        jr c,.fail
        SYS NR_GETUID                   ; HL = real uid
        push hl
        xor a
        ld b,TIOCSLOGIN                 ; (root only: openvt marks the owner)
        ld c,1
        SYS NR_IOCTL
        pop hl
        SYS NR_SETUID                   ; no privileges beyond this point
        ld l,(iy+TC_CMD)
        ld h,(iy+TC_CMD+1)
        ld a,(hl)
        or a
        jr nz,.run
        ld hl,tc_s_sh
.run    ld bc,0
        ld a,1
        call run_cmd
.fail   ld a,1
        SYS NR_EXIT
tc_s_sh:
        db "/bin/sh",0
tc_s_tty:
        db "/dev/tty1",0
tc_s_pts:
        db "/dev/pts0",0
tc_attr:
        db #FF,#FF,#FF,1

; term_spawn - A = terminal number, HL = command text (may be empty),
; DE = program path: start "<program> -: N command" detached.
TS_ARGS         equ 16                  ; 100
term_spawn:
        push de
        push hl
        ld hl,TS_ARGS
        call ivar
        push hl
        ld (hl),'-'
        inc hl
        ld (hl),':'
        inc hl
        ld (hl),' '
        inc hl
        ex de,hl
        ld l,a
        ld h,0
        call ap_dec
        ld a,' '
        ld (de),a
        inc de
        pop bc                          ; argument buffer
        pop hl                          ; command
        push bc
        ld b,90
        call u_strn
        pop de
        pop hl
        ld bc,tc_attr
        SYS NR_SPAWN
        ret

;-----------------------------------------------------------------------------
; openvt [-s] [command]     run a command (default: a shell) on the first
;                           unused console; -s also switches to it.
; setuid root (creating a console is a root operation); the command itself
; runs with the caller's identity.
;-----------------------------------------------------------------------------
OV_SW           equ 120
OV_TERM         equ 121

cmd_openvt:
        call u_skip
        cp '-'
        jr nz,.find
        inc hl
        ld a,(hl)
        cp ':'
        jr nz,.opts
        inc hl                          ; second stage, on the new console
        ld de,tc_s_tty
        ld a,3
        jp term_child
.opts   ld (iy+OV_SW),0
        cp 's'
        jr nz,.skipo
        ld (iy+OV_SW),1
.skipo  ld a,(hl)
        or a
        jr z,.find0
        inc hl
        cp ' '
        jr nz,.skipo
        jr .find0
.find   ld (iy+OV_SW),0
.find0  call u_skip
        push hl
        ld a,6
        SYS NR_VT                       ; A = a console nothing runs on
        pop hl
        jr nc,.free
        ld hl,ov_s_none
        call eputs
        ld a,1
        ret
.free   ld (iy+OV_TERM),a
        ld de,ov_s_path
        call term_spawn
        jr nc,.started
        ld hl,ov_s_openvt
        jp die
.started
        SAY "openvt: using tty"
        ld a,(iy+OV_TERM)
        add a,'1'
        call putc
        call newline
        bit 0,(iy+OV_SW)
        jr z,.ret
        ld hl,HZ/5                      ; let the console come to life first
        SYS NR_SLEEP
        ld b,(iy+OV_TERM)
        ld a,1
        SYS NR_VT
.ret    xor a
        ret
ov_s_path:      db "/bin/openvt",0
ov_s_openvt:    db "openvt",0
ov_s_none:      db "openvt: all six consoles are in use",10,0

;-----------------------------------------------------------------------------
; xterm [command]     a new terminal window on the current desktop running
;                     a shell (or the command) as the caller
;-----------------------------------------------------------------------------
cmd_xterm:
        call u_skip
        cp '-'
        jr nz,.open
        inc hl
        ld a,(hl)
        cp ':'
        jr nz,.open
        inc hl
        ld de,tc_s_pts
        ld a,5
        jp term_child
.open   push hl
        xor a
        ld c,a
        SYS NR_WM                       ; open a window -> A = pts number
        pop hl
        jr nc,.window
        ld hl,xt_s_xterm
        jp die
.window push af
        add a,NVT
        ld de,xt_s_path
        call term_spawn
        pop bc
        jr nc,.started
        push af
        ld a,1
        SYS NR_WM                       ; no process for it: close it again
        pop af
        ld hl,xt_s_xterm
        jp die
.started
        SAY "xterm: window pts/"
        ld a,b
        add a,'0'
        call putc
        SAY " opened - CTRL+f7..f0 show the desktops\n"
        xor a
        ret
xt_s_path:      db "/bin/xterm",0
xt_s_xterm:     db "xterm",0

;-----------------------------------------------------------------------------
; ws [N]            show desktop N (1-4), or tell which one is current
; wmctrl -l | -s N | -a W | -c W | -m W | -u W | -t W N | -e W X Y
;-----------------------------------------------------------------------------
cmd_ws: call u_skip
        call atoi
        jr c,.show
        ld c,e
.switch ld a,6
        SYS NR_WM
        ld hl,ws_s_ws
        jp c,die
        xor a
        ret
.show   xor a
        SYS NR_VT                       ; A = on screen, C = current desktop
        push af
        SAY "desktop "
        ld a,c
        add a,'1'
        call putc
        pop af
        cp NVT
        jr nc,.nl
        SAY " (not shown: tty"
        add a,'1'
        call putc
        SAY " is on screen)"
.nl     call newline
        xor a
        ret
ws_s_ws:        db "ws",0

WC_BUF          equ 0                   ; 32: terminal entry
WC_NB           equ 32                  ; 128: passwd lookup

cmd_wmctrl:
        call u_skip
        cp '-'
        jp nz,.usage
        inc hl
        ld a,(hl)
        inc hl
        cp 'l'
        jr z,.list
        push af
        call u_skip
        call atoi                       ; E = first number
        ld b,e
        push bc
        call u_skip
        call atoi                       ; second number (column)
        ld c,e
        push bc
        call u_skip
        call atoi                       ; third number (row)
        pop bc                          ; C = second
        ld l,e                          ; L = third
        ld a,c
        pop bc                          ; B = first
        ld c,a
        pop af
        cp 's'
        jr nz,.n1
        ld c,b
        ld a,6
        jr .call
.n1     cp 'c'
        ld d,1
        jr z,.op
        cp 'e'
        ld d,2
        jr z,.op
        cp 'a'
        ld d,3
        jr z,.op
        cp 't'
        ld d,5
        jr z,.op
        ld d,4
        ld c,1
        cp 'm'
        jr z,.op
        ld c,0
        cp 'u'
        jp nz,.usage
.op     ld a,d
.call   SYS NR_WM
        ld hl,wc_s_wmctrl
        jp c,die
        xor a
        ret
.list   ld c,NVT
.lloop  push bc
        ld hl,WC_BUF
        call ivar
        push hl
        ld a,SI_TERM
        SYS NR_SYSINFO
        pop ix
        pop bc
        bit TF_USED,(ix+T_FLAGS)
        jr z,.lnext
        bit 7,(ix+T_DESK)               ; a remote terminal: not a window
        jr nz,.lnext
        push bc
        ld a,c
        add a,'0'-NVT
        call putc
        SAY "  pts/"
        call putc
        SAY "  desktop "
        ld a,(ix+T_DESK)
        add a,'0'
        call putc
        SAY "  at "
        ld l,(ix+T_SX)
        ld h,0
        call put_dec
        ld a,','
        call putc
        ld l,(ix+T_SY)
        call put_dec
        SAY "  "
        ld hl,WC_NB
        call ivar
        ex de,hl
        ld l,(ix+T_UID)
        ld h,(ix+T_UID+1)
        call uid_name
        call puts
        bit TF_MINIMIZED,(ix+T_FLAGS)
        jr z,.lnl
        SAY "  (minimised)"
.lnl    call newline
        pop bc
.lnext  inc c
        ld a,c
        cp NTERM
        jp c,.lloop
        xor a
        ret
.usage  ld hl,wc_s_usage
        jp u_usage
wc_s_wmctrl:    db "wmctrl",0
wc_s_usage:
        db "usage: wmctrl -l            list the windows",10
        db "       wmctrl -s N          show desktop N (1-4)",10
        db "       wmctrl -a W | -c W   raise / close window W",10
        db "       wmctrl -m W | -u W   minimise / restore",10
        db "       wmctrl -t W N        send window W to desktop N",10
        db "       wmctrl -e W X Y      move it to column X, row Y",10,0

;-----------------------------------------------------------------------------
; help
;-----------------------------------------------------------------------------
;-----------------------------------------------------------------------------
; sync                  write the root file system to the SD card now
; shutdown [-r | -h]    save, then halt (-h, the default) or restart (-r)
; reboot                save, then restart the CPC
;-----------------------------------------------------------------------------
cmd_sync:
        xor a
        SYS NR_SYNC
        ld hl,sy_s_sync
        jp c,die
        xor a
        ret

cmd_reboot:
        ld c,1
        ld de,sy_s_reboot
        jr sd_go
cmd_shutdown:
        call u_skip
        ld de,sy_s_down
        ld c,0
        ld a,(hl)
        or a
        jr z,sd_go
        cp '-'
        jr nz,.usage
        inc hl
        ld a,(hl)
        cp 'h'
        jr z,sd_go
        inc c
        cp 'r'
        jr z,sd_go
.usage  ld hl,sy_s_usage
        jp u_usage
sd_go:  push bc                         ; C = 1 to restart, DE = our name
        push de
        SYS NR_GETUID
        ld a,d
        or e
        pop hl
        pop bc
        ld a,EPERM
        jp nz,die
        push hl
        push bc
        ld hl,sy_s_halt
        dec c
        jr nz,.say
        ld hl,sy_s_boot
.say    call puts
        pop bc
        ld a,c
        SYS NR_REBOOT
        pop hl
        jp die
sy_s_sync:
        db "sync",0
sy_s_down:
        db "shutdown",0
sy_s_reboot:
        db "reboot",0
sy_s_usage:
        db "usage: shutdown [-h | -r]   (halt, the default, or restart)",10,0
sy_s_halt:
        db 10,"System halted: the CPC can be switched off.",10,0
sy_s_boot:
        db 10,"Restarting the CPC...",10,0

;-----------------------------------------------------------------------------
; swapon [K]      (root) when memory is full, file data goes to LINCPC.SWP
;                 on the M4's SD card: K kilobytes of it (128; 32 to 1024)
; swapoff         (root) bring everything back and remove the file
;-----------------------------------------------------------------------------
cmd_swapon:
        call u_skip
        call atoi
        jr nc,.size
        ld de,0
.size   ex de,hl
        ld a,1
        SYS NR_SWAP
        ld hl,swc_s_on
        jp c,die
        xor a
        ret
cmd_swapoff:
        xor a
        SYS NR_SWAP
        ld hl,swc_s_off
        jp c,die
        xor a
        ret
swc_s_on:       db "swapon",0
swc_s_off:      db "swapoff",0

cmd_help:                               ; (the text: a byte #80 + n is n spaces)
        ld hl,-82
        add hl,sp
        ld sp,hl
        ex de,hl                        ; DE = a line
        ld hl,help_text
.line   push de
.ch     ld a,(hl)
        inc hl
        or a
        jr z,.end
        jp p,.put
        and #7F
        ld b,a
        ld a,' '
.sp     ld (de),a
        inc de
        djnz .sp
        jr .ch
.put    ld (de),a
        inc de
        cp 10
        jr nz,.ch
        xor a
        ld (de),a
        ex (sp),hl
        push hl
        call puts
        pop de
        pop hl
        jr .line
.end    pop de
        ld hl,82
        add hl,sp
        ld sp,hl
        xor a
        ret
help_text:
        db "LinCPC commands",10
        db " files",#85,"ls cat cp mv rm mkdir rmdir touch head tail grep wc edit",10
        db #8B,"chmod chown chgrp",#83,"(-R: a whole tree)",10
        db " processes ps top kill nice sleep watch",#84,"shell: jobs fg bg",10
        db " users",#85,"su sudo passwd id whoami who groups login logout",10
        db #8B,"useradd userdel usermod groupadd groupdel",#83,"(root)",10
        db " system",#84,"uname free df mount umount date dmesg clear echo pwd",10
        db #8B,"sync shutdown reboot swapon swapoff",10
        db " screens",#83,"chvt openvt fgconsole ws wmctrl xterm",10
        db " network",#83,"ifconfig ping nc wget telnetd",#83,"(needs an M4 Board)",10
        db " shell",#85,"a | b",#83,"< in",#83,"> out",#83,">> out",#83,"cmd &",#83,"a ; b",#83,"$VAR",10
        db #8B,"a && b",#83,"a || b",#83,"* ?",#83,"sh file",#83,". file",#83,"in files: if while for",10
        db #8B,"cd export unset env umask history true false test [ exit",10
        db "Keys",#82,"CTRL+f1..f6 consoles",#84,"CTRL+f7 f8 f9 f0 desktops 1-4",10
        db #86,"CTRL+C interrupt",#83,"CTRL+Z suspend",#83,"CTRL+D end of input",10
        db #86,"COPY+RETURN new window",#83,"COPY+TAB next",#83,"COPY+arrows move",10
        db #86,"COPY+Q close",#83,"COPY+M minimise",#83,"COPY+R restore all",10
        db #86,"COPY+1..4 desktop",#83,"COPY+SHIFT+1..4 send window there",10,0
