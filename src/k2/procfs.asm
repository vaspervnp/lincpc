;=============================================================================
; LinCPC kernel bank 2 - /proc, the text side of a few /dev nodes, and the
; errno message table
;
; A /proc file is a snapshot: open() formats the text into one pool page,
; read() serves it from there, close() frees the page. Text is composed in
; dirbuf (256 bytes of always-mapped kernel memory).
;
;   /proc/meminfo  /proc/uptime  /proc/version  /proc/mounts
;   /proc/consoles /proc/desktops
;   /proc/net/tcp  /proc/net/dev
;   /proc/<pid>/status  /proc/<pid>/cmdline
;=============================================================================

PF_MEMINFO      equ 1
PF_UPTIME       equ 2
PF_CONSOLES     equ 3
PF_DESKTOPS     equ 4
PF_MOUNTS       equ 5
PF_VERSION      equ 6
PF_NETTCP       equ 7
PF_NETDEV       equ 8
PF_STATUS       equ #40         ; + process slot
PF_CMDLINE      equ #80         ; + process slot
PD_ROOT         equ 0           ; directory ids
PD_NET          equ 1
PD_PID          equ 16          ; + process slot

; ---- text builder -------------------------------------------------------------
pb_start:
        ld hl,dirbuf
        ld (pb_ptr),hl
        ret
; pb_str - append the NUL terminated text that follows the CALL
pb_str: pop de
.loop   ld a,(de)
        inc de
        or a
        jr z,.done
        call pb_chr
        jr .loop
.done   push de
        ret
; pb_txt - append the NUL terminated text at HL
pb_txt: ld a,(hl)
        or a
        ret z
        call pb_chr
        inc hl
        jr pb_txt
; pb_chr - append A (silently stops when the page is full)
pb_chr: push hl
        ld hl,(pb_ptr)
        ld (hl),a
        ld a,l
        cp 254
        jr nc,.full
        inc hl
        ld (pb_ptr),hl
.full   pop hl
        ret
; pb_dec - append HL in decimal
pb_dec: push de
        ld de,knum
        call utoa
        call pb_txt
        pop de
        ret
pb_nl:  ld a,10
        jr pb_chr
; pb_a - append A in decimal
pb_a:   ld l,a
        ld h,0
        jr pb_dec

; pf_lookup - HL = path below /proc
; out: CF=0, A = 0 directory / 1 file, E = id.  CF=1 A=ENOENT
pf_lookup:
        ld a,(hl)
        or a
        jr nz,.name
        ld e,PD_ROOT
        xor a
        ret
.name   sub '0'
        cp 10
        jr c,.pid
        ld de,pf_names
.next   ld a,(de)
        or a
        jr z,.nf
        ld c,a                          ; id
        inc de
        push hl
.cmp    ld a,(de)
        cp (hl)
        jr nz,.diff
        or a
        jr z,.hit
        inc hl
        inc de
        jr .cmp
.diff   pop hl
.skip   ld a,(de)
        inc de
        or a
        jr nz,.skip
        jr .next
.hit    pop hl
        ld e,c
        ld a,c
        cp #20
        ld a,1
        ccf
        ret nc                          ; ids below #20 are files
        ld a,e
        sub #20
        ld e,a
        xor a
        ret
.nf     ld a,ENOENT
        scf
        ret
.pid    call atoi                       ; DE = pid, HL after the digits
        ld a,d
        or a
        jr nz,.nf
        ld a,e
        or a
        jr z,.nf
        push hl
        call pf_slot                    ; A = slot of pid E
        pop hl
        jr c,.nf
        ld c,a
        ld a,(hl)
        or a
        jr nz,.sub
        ld a,c
        add a,PD_PID
        ld e,a
        xor a
        ret
.sub    cp '/'
        jr nz,.nf
        inc hl
        push bc
        ld de,str_status
        push hl
        call strcmp
        pop hl
        pop bc
        jr nz,.cmd
        ld a,c
        or PF_STATUS
        ld e,a
        ld a,1
        or a
        ret
.cmd    push bc
        ld de,str_cmdline
        call strcmp
        pop bc
        jr nz,.nf
        ld a,c
        or PF_CMDLINE
        ld e,a
        ld a,1
        or a
        ret
; names: db id, "name", 0   (id >= #20: directory id + #20)
pf_names:
        db PF_MEMINFO,"meminfo",0
        db PF_UPTIME,"uptime",0
        db PF_CONSOLES,"consoles",0
        db PF_DESKTOPS,"desktops",0
        db PF_MOUNTS,"mounts",0
        db PF_VERSION,"version",0
        db #20+PD_NET,"net",0
        db PF_NETTCP,"net/tcp",0
        db PF_NETDEV,"net/dev",0
        db 0
str_status:  db "status",0
str_cmdline: db "cmdline",0

; pf_slot - E = pid -> A = process slot. CF=1 if there is no such process.
pf_slot:
        ld hl,proctab
        ld b,NPROC
        ld c,0
.loop   ld a,(hl)
        or a
        jr z,.next
        inc hl
        ld a,(hl)
        dec hl
        cp e
        jr nz,.next
        ld a,c
        or a
        ret
.next   push de
        ld de,P_SIZE
        add hl,de
        pop de
        inc c
        djnz .loop
        scf
        ret

; procfs_stat - HL = path below /proc -> statbuf
procfs_stat:
        call pf_lookup
        ret c
        push af
        ld hl,statbuf
        ld b,16
.zero   ld (hl),0
        inc hl
        djnz .zero
        ld a,FS_PROCFS
        ld (statbuf+ST_FS),a
        ld a,1
        ld (statbuf+ST_NLINK),a
        pop af
        ld hl,S_IFDIR | #16D            ; dr-xr-xr-x
        or a
        jr z,.set
        ld hl,S_IFREG | #124            ; -r--r--r--
.set    ld (statbuf+ST_MODE),hl
        or a
        ret

; procfs_open - HL = path below /proc
; out: directory: HL = #FF00 | id, C = 0; file: HL = snapshot page, C = size
procfs_open:
        call pf_lookup
        ret c
        or a
        jr nz,.file
        ld l,e
        ld h,#FF
        ld c,0
        ret
.file   call pb_start
        ld a,e
        cp PF_CMDLINE
        jp nc,gen_cmdline
        cp PF_STATUS
        jp nc,gen_status
        dec a
        jp z,gen_meminfo
        dec a
        jp z,gen_uptime
        dec a
        jp z,gen_consoles
        dec a
        jp z,gen_desktops
        dec a
        jp z,gen_mounts
        dec a
        jp z,gen_version
        dec a
        jp z,gen_nettcp
        jp gen_netdev
; pf_commit - store the composed text in a pool page
pf_commit:
        call pg_alloc
        jr nc,.ok
        ld a,ENOMEM
        ret
.ok     push hl
        ld de,(pb_ptr)
        ld a,e                          ; dirbuf is page aligned: E = length
        ld (pf_len),a
        ld c,a
        ld b,0
        ld de,dirbuf
        xor a
        call far_wr
        pop hl
        ld a,(pf_len)
        ld c,a
        or a
        ret

; procfs_readdir - HL = directory id (#FF00 | id), A = index
; out: CF=1 end; else A = 0 and the name in kbuf, or A = 1 "skip this index"
procfs_readdir:
        ld c,a
        ld a,l
        or a
        jr z,.root
        dec a
        jr z,.net
        ld a,c                          ; a pid directory
        ld hl,str_status
        or a
        jr z,.copy
        ld hl,str_cmdline
        dec a
        jr z,.copy
.end    scf
        ret
.net    ld a,c
        ld hl,str_tcp
        or a
        jr z,.copy
        ld hl,str_pdev
        dec a
        jr z,.copy
        jr .end
.root   ld a,c
        cp 7
        jr nc,.pids
        ld hl,pf_names
        or a
        jr z,.entry
        ld b,a
.skip   ld a,(hl)
        inc hl
        or a
        jr nz,.skip
        djnz .skip
.entry  inc hl                          ; over the id byte
.copy   ld de,kbuf
        call strcpy
        xor a
        ret
.pids   sub 7
        cp NPROC
        jr nc,.end
        call proc_ix
        ld a,(ix+P_STATE)
        or a
        ld a,1
        ret z                           ; free slot: skip
        ld l,(ix+P_PID)
        ld h,0
        ld de,knum
        call utoa
        jr .copy
str_tcp: db "tcp",0
str_pdev: db "dev",0

; ---- generators ---------------------------------------------------------------
gen_meminfo:
        call pb_str
        db "MemTotal:   ",0
        ld hl,(ram_kb)
        call pb_dec
        call pb_str
        db " kB",10,"MemFree:    ",0
        ld hl,(pages_free)
        srl h
        rr l
        srl h
        rr l
        call pb_dec
        call pb_str
        db " kB",10,"Base:       128 kB",10,"Expansion:  ",0
        ld hl,(ram_kb)
        ld de,-128
        add hl,de
        call pb_dec
        call pb_str
        db " kB",10,"Banks:      ",0
        ld a,(nbanks)
        call pb_a
        call pb_str
        db 10,"PagesTotal: ",0
        ld hl,(pages_total)
        call pb_dec
        call pb_str
        db 10,"PagesFree:  ",0
        ld hl,(pages_free)
        call pb_dec
        call pb_str
        db 10,"ProcPages:  ",0
        ld hl,high_map
        ld a,(high_npg)
        ld b,a
        ld c,0
.cnt    ld a,(hl)
        or a
        jr z,.free
        inc c
.free   inc hl
        djnz .cnt
        ld a,c
        call pb_a
        call pb_str
        db " of ",0
        ld a,(high_npg)
        call pb_a
        call pb_str
        db " used",10,0
        jp pf_commit

gen_uptime:
        ld hl,(uptime_sec)
        call pb_dec
        call pb_str
        db " seconds, ",0
        ld a,(nprocs)
        call pb_a
        call pb_str
        db " processes, idle ticks ",0
        ld hl,(idle_ticks)
        call pb_dec
        call pb_nl
        jp pf_commit

gen_version:
        call pb_str
        db "LinCPC version 0.9.0 (rasm) #1 PREEMPT Z80 Amstrad CPC Mode 2",10,0
        jp pf_commit

; one line per virtual console that exists
gen_consoles:
        xor a
.loop   push af
        call term_ix
        bit TF_USED,(ix+T_FLAGS)
        jr z,.next
        call pb_str
        db "tty",0
        pop af
        push af
        add a,'1'
        call pb_chr
        call pb_str
        db "  80x24  ",0
        ld a,(ix+T_LOGIN)
        or a
        jr nz,.user
        call pb_str
        db "login",0
        jr .pg
.user   call pb_str
        db "uid ",0
        ld l,(ix+T_UID)
        ld h,(ix+T_UID+1)
        call pb_dec
.pg     call pb_str
        db "  pgrp ",0
        ld a,(ix+T_PGID)
        call pb_a
        pop af
        push af
        ld hl,disp_cur
        cp (hl)
        jr nz,.nl
        call pb_str
        db "  (active)",0
.nl     call pb_nl
.next   pop af
        inc a
        cp NVT
        jr c,.loop
        jp pf_commit

; one line per desktop: its windows
gen_desktops:
        ld a,1
.desk   ld (pf_tmp),a
        call pb_str
        db "ws",0
        ld a,(pf_tmp)
        add a,'0'
        call pb_chr
        ld a,':'
        call pb_chr
        ld a,NVT
.win    push af
        call term_ix
        bit TF_USED,(ix+T_FLAGS)
        jr z,.wn
        ld a,(pf_tmp)
        cp (ix+T_DESK)
        jr nz,.wn
        call pb_str
        db " pts",0
        pop af
        push af
        sub NVT-'0'
        call pb_chr
        bit TF_MINIMIZED,(ix+T_FLAGS)
        jr z,.wn
        ld a,'-'
        call pb_chr
.wn     pop af
        inc a
        cp NTERM
        jr c,.win
        ld a,(disp_cur)
        sub NVT-1
        ld hl,pf_tmp
        cp (hl)
        jr nz,.nl
        call pb_str
        db "  (active)",0
.nl     call pb_nl
        ld a,(pf_tmp)
        inc a
        cp NDESK+1
        jr c,.desk
        jp pf_commit

; like /proc/mounts: device mountpoint type options
gen_mounts:
        call pb_str
        db "ramfs / ramfs rw",10,0
        xor a
.loop   push af
        FARCALL mnt_copy                ; mount entry A -> kbuf, CF if unused
        jr c,.next
        ld a,(kbuf+M_FS)
        call fs_name
        push hl
        call pb_txt
        ld a,' '
        call pb_chr
        ld hl,kbuf+M_PATH
        call pb_txt
        ld a,' '
        call pb_chr
        pop hl
        call pb_txt
        call pb_str
        db " rw",10,0
.next   pop af
        inc a
        cp NMOUNT
        jr c,.loop
        jp pf_commit
; fs_name - A = file system type -> HL = its name
fs_name:
        ld hl,fs_names
        dec a
        ret z
        ld b,a
.skip   ld a,(hl)
        inc hl
        or a
        jr nz,.skip
        djnz .skip
        ret
fs_names:
        db "ramfs",0,"devfs",0,"procfs",0,"binfs",0,"m4fs",0,"cpmfs",0

; one line per M4 socket in use
gen_nettcp:
        call pb_str
        db "sock state       bytes-waiting remote",10,0
        ld a,(hw_m4)
        or a
        jp z,pf_commit
        ld a,1
.loop   ld (pf_tmp),a
        add a,a
        add a,a
        add a,a
        add a,a
        ld e,a
        ld d,0
        call m4_acquire
        ld hl,(m4_sock)
        add hl,de
        ld de,kbuf
        ld bc,16
        call m4_rom_copy
        call m4_done
        ld a,(pf_tmp)
        add a,'0'
        call pb_chr
        call pb_str
        db "    ",0
        ld a,(kbuf)
        ld hl,str_sk_err
        cp SK_ERROR
        jr nc,.st
        ld hl,str_sk
        or a
        jr z,.st
        ld b,a
.sk     ld a,(hl)
        inc hl
        or a
        jr nz,.sk
        djnz .sk
.st     call pb_txt
        ld a,' '
        call pb_chr
        ld hl,(kbuf+2)
        call pb_dec
        ld a,' '
        call pb_chr
        ld a,(kbuf+7)
        call pb_a
        ld a,'.'
        call pb_chr
        ld a,(kbuf+6)
        call pb_a
        ld a,'.'
        call pb_chr
        ld a,(kbuf+5)
        call pb_a
        ld a,'.'
        call pb_chr
        ld a,(kbuf+4)
        call pb_a
        ld a,':'
        call pb_chr
        ld hl,(kbuf+8)
        call pb_dec
        call pb_nl
        ld a,(pf_tmp)
        inc a
        cp 5
        jp c,.loop
        jp pf_commit
str_sk: db "ESTABLISHED",0,"CONNECTING ",0,"SENDING    ",0,"CLOSED     ",0
        db "LISTEN     ",0,"LOOKUP     ",0
str_sk_err:
        db "ERROR      ",0

gen_netdev:
        call pb_str
        db "iface rx_packets rx_bytes tx_packets tx_bytes",10,"net0  ",0
        ld hl,(net_rxp)
        call pb_dec
        ld a,' '
        call pb_chr
        ld hl,(net_rxb)
        call pb_dec
        ld a,' '
        call pb_chr
        ld hl,(net_txp)
        call pb_dec
        ld a,' '
        call pb_chr
        ld hl,(net_txb)
        call pb_dec
        call pb_nl
        jp pf_commit

; /proc/<pid>/status
gen_status:
        and #3F
        call proc_ix
        call pb_str
        db "Name:",9,0
        call pb_pname
        call pb_str
        db 10,"State:",9,0
        ld a,(ix+P_STATE)
        ld hl,str_states
        dec a
        jr z,.st
        ld b,a
.sk     ld a,(hl)
        inc hl
        or a
        jr nz,.sk
        djnz .sk
.st     bit PF_STOPPED,(ix+P_FLAGS)
        jr z,.st2
        ld hl,str_stopped
.st2    call pb_txt
        call pb_str
        db 10,"Pid:",9,0
        ld a,(ix+P_PID)
        call pb_a
        call pb_str
        db 10,"PPid:",9,0
        ld a,(ix+P_PPID)
        call pb_a
        call pb_str
        db 10,"Pgrp:",9,0
        ld a,(ix+P_PGID)
        call pb_a
        call pb_str
        db 10,"Uid:",9,0
        ld l,(ix+P_RUID)
        ld h,(ix+P_RUID+1)
        call pb_dec
        ld a,9
        call pb_chr
        ld l,(ix+P_EUID)
        ld h,(ix+P_EUID+1)
        call pb_dec
        call pb_str
        db 10,"Gid:",9,0
        ld l,(ix+P_RGID)
        ld h,(ix+P_RGID+1)
        call pb_dec
        ld a,9
        call pb_chr
        ld l,(ix+P_EGID)
        ld h,(ix+P_EGID+1)
        call pb_dec
        call pb_str
        db 10,"Tty:",9,0
        ld a,(ix+P_TTY)
        cp #FF
        jr nz,.tty
        ld a,'-'
        call pb_chr
        jr .ws
.tty    cp NVT
        jr nc,.pts
        push af
        call pb_str
        db "tty",0
        pop af
        inc a
        call pb_a
        jr .ws
.pts    push af
        call pb_str
        db "pts",0
        pop af
        sub NVT
        call pb_a
.ws     call pb_str
        db 10,"Desktop:",9,0
        ld a,(ix+P_WSID)
        call pb_a
        call pb_str
        db 10,"Nice:",9,0
        ld a,(ix+P_NICE)
        sub 20
        jr nc,.pos
        neg
        push af
        ld a,'-'
        call pb_chr
        pop af
.pos    call pb_a
        call pb_str
        db 10,"MemPages:",9,0
        ld a,(ix+P_APAGES)
        call pb_a
        call pb_str
        db 10,"Bank:",9,"#",0
        ld a,(ix+P_BANK)
        call pb_hex
        call pb_str
        db 10,"CpuTicks:",9,0
        ld l,(ix+P_TIME)
        ld h,(ix+P_TIME+1)
        call pb_dec
        call pb_nl
        jp pf_commit
str_states:
        db "R (running)",0,"R (ready)",0,"S (sleeping)",0,"S (blocked)",0,"Z (zombie)",0
str_stopped:
        db "T (stopped)",0

gen_cmdline:
        and #3F
        call proc_ix
        call pb_pname
        call pb_nl
        jp pf_commit

; pb_pname - append the name of process IX
pb_pname:
        push ix
        pop hl
        ld de,P_NAME
        add hl,de
        ld b,8
.loop   ld a,(hl)
        or a
        ret z
        call pb_chr
        inc hl
        djnz .loop
        ret

; pb_hex - append A as two hex digits
pb_hex: push af
        rrca
        rrca
        rrca
        rrca
        call .nib
        pop af
.nib    and 15
        add a,'0'
        cp '9'+1
        jr c,.out
        add a,7
.out    jp pb_chr

;-----------------------------------------------------------------------------
; devtext_read - the readable side of /dev/rtc, /dev/m4, /dev/net0,
; /dev/mouse, /dev/fd0.  A = device, E = file position, HL = user buffer,
; BC = length.  out: BC = bytes
;-----------------------------------------------------------------------------
devtext_read:
        ld (dt_pos),a                   ; (reused below; device kept in D)
        ld d,a
        ld a,e
        ld (dt_pos),a
        push hl
        push bc
        ld a,d
        push af
        call pb_start
        pop af
        cp DEV_RTC
        jr z,.rtc
        cp DEV_M4
        jp z,.m4
        cp DEV_NET0
        jp z,.net
        cp DEV_MOUSE
        jp z,.mouse
        call pb_str
        db "fd0: drive A (uPD765). mount -t cpmfs /dev/fd0 /media/fd0",10,0
        jp .send
.rtc    ld hl,(pb_ptr)                  ; yyyy-mm-dd hh:mm:ss
        push hl
        ld hl,(clk_year)
        call pb_dec
        ld a,'-'
        call pb_chr
        ld hl,(pb_ptr)
        ld a,(clk_month)
        call fmt2
        ld (hl),'-'
        inc hl
        ld a,(clk_day)
        call fmt2
        ld (hl),' '
        inc hl
        call fmt_time
        ld (hl),10
        inc hl
        ld (pb_ptr),hl
        pop hl
        ld a,(clk_src)
        dec a
        jr nz,.soft
        call pb_str
        db "source: SYMBiFACE II RTC",10,0
        jp .send
.soft   call pb_str
        db "source: software clock (set by hand)",10,0
        jp .send
.m4     ld a,(hw_m4)
        or a
        jr nz,.m4y
        call pb_str
        db "M4 Board: not present",10,0
        jp .send
.m4y    call pb_str
        db "M4 Board: ROM slot ",0
        ld a,(hw_m4)
        dec a
        call pb_a
        call pb_str
        db ", SD card + TCP sockets",10,0
        jr .send
.net    call pb_str
        db "net0: ",0
        ld a,(hw_m4)
        or a
        jr nz,.nety
        call pb_str
        db "no M4 Board",10,0
        jr .send
.nety   ld a,(net_up)
        or a
        ld hl,str_up
        jr nz,.nu
        ld hl,str_down
.nu     call pb_txt
        call pb_nl
        jr .send
.mouse  ld a,(ptr_x)
        call pb_a
        ld a,' '
        call pb_chr
        ld a,(ptr_y)
        call pb_a
        ld a,' '
        call pb_chr
        ld a,(mouse_btn)
        call pb_a
        call pb_nl
.send   ld a,(pb_ptr)                   ; total length (dirbuf page aligned)
        ld e,a
        ld a,(dt_pos)
        ld d,a
        ld a,e
        sub d
        jr c,.none
        jr z,.none
        ld e,a                          ; available
        pop bc
        ld a,b
        or a
        jr nz,.cap
        ld a,c
        cp e
        jr nc,.cap
        ld e,a
.cap    ld a,e
        cp 129
        jr c,.len
        ld e,128
.len    ld c,e
        ld b,0
        pop de                          ; user buffer
        push bc
        ld hl,dirbuf
        ld a,(dt_pos)
        ld l,a
        call uto
        pop bc
        xor a
        ret
.none   pop bc
        pop hl
        ld bc,0
        xor a
        ret
str_up:   db "UP",0
str_down: db "DOWN",0

;-----------------------------------------------------------------------------
; strerror_copy - A = errno, DE = user buffer (40 bytes): message text
;-----------------------------------------------------------------------------
strerror_copy:
        push de
        ld c,a
        ld hl,err_table
.find   ld a,(hl)
        or a
        jr z,.unknown
        inc hl
        cp c
        jr z,.found
.skip   ld a,(hl)
        inc hl
        or a
        jr nz,.skip
        jr .find
.unknown
        ld hl,err_unknown
.found  ld de,kbuf
        call strcpy
        pop de
        ld hl,kbuf
        ld bc,40
        call uto
        xor a
        ret
err_unknown:
        db "Unknown error",0
err_table:
        db EPERM,"Operation not permitted",0
        db ENOENT,"No such file or directory",0
        db ESRCH,"No such process",0
        db EINTR,"Interrupted system call",0
        db EIO,"Input/output error",0
        db ENXIO,"No such device or address",0
        db E2BIG,"Argument list too long",0
        db ENOEXEC,"Exec format error",0
        db EBADF,"Bad file descriptor",0
        db ECHILD,"No child processes",0
        db EAGAIN,"Resource temporarily unavailable",0
        db ENOMEM,"Cannot allocate memory",0
        db EACCES,"Permission denied",0
        db EBUSY,"Device or resource busy",0
        db EEXIST,"File exists",0
        db EXDEV,"Invalid cross-device link",0
        db ENODEV,"No such device",0
        db ENOTDIR,"Not a directory",0
        db EISDIR,"Is a directory",0
        db EINVAL,"Invalid argument",0
        db ENFILE,"Too many open files in system",0
        db EMFILE,"Too many open files",0
        db ENOTTY,"Inappropriate ioctl for device",0
        db ENOSPC,"No space left on device",0
        db ESPIPE,"Illegal seek",0
        db EROFS,"Read-only file system",0
        db EPIPE,"Broken pipe",0
        db ENAMETOOLONG,"File name too long",0
        db ENOSYS,"Function not implemented",0
        db ENOTEMPTY,"Directory not empty",0
        db ENETDOWN,"Network is down",0
        db ECONNREFUSED,"Connection refused",0
        db ETIMEDOUT,"Connection timed out",0
        db EHOSTUNREACH,"No route to host",0
        db EPROTO,"Protocol not supported",0
        db EADDRINUSE,"Address already in use",0
        db ENOTCONN,"Transport endpoint is not connected",0
        db 0
