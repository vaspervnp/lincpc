;=============================================================================
; LinCPC kernel bank 2 - M4 Board driver: SD card file system (m4fs) and
; TCP/IP sockets
;
; Protocol (M4 firmware): a command packet [size][cmd lo][cmd hi][data...]
; is written byte by byte to port #FE00 and started with a write to #FC00.
; The answer appears in the M4 ROM (upper ROM, slot 6 by default) at the
; address stored at #FF02: [size][cmd lo][cmd hi][data...]. The socket
; status table is at the address stored at #FF06, 16 bytes per socket:
; status, last command, bytes waiting (2), IP (4, reversed), port (2).
;
; The board is one shared device: every command runs between m4_acquire and
; m4_release (a kernel mutex), and a command plus the reading of its answer
; never sleeps, so concurrent processes cannot interleave packets.
;
; User buffers are reached through kbuf (kernel memory): this code sits in
; the bank window, which is switched while user memory is copied.
;
; What the M4 firmware does not offer, LinCPC cannot offer either: there are
; no UDP and no raw/ICMP sockets. socket() reports that as EPROTO.
;
; A socket may have time limits (ioctl SIOCSTIMEO for connect, accept and
; read, SIOCSWTIMEO for write; kept in its file entry): the call then gives
; ETIMEDOUT instead of waiting on. The caller in bank 1 leaves the limit of
; the call in ns_left; sock_wait counts it down.
;=============================================================================

C_OPEN          equ #4301
C_READ          equ #4302
C_WRITE         equ #4303
C_CLOSE         equ #4304
C_SEEK          equ #4305
C_READDIR       equ #4306
C_CD            equ #4308
C_ERASEFILE     equ #430E
C_RENAME        equ #430F
C_MAKEDIR       equ #4310
C_FSIZE         equ #4311
C_FSTAT         equ #4316
C_SETNETWORK    equ #4321
C_DIRSETARGS    equ #4325
C_NETSOCKET     equ #4331
C_NETCONNECT    equ #4332
C_NETCLOSE      equ #4333
C_NETSEND       equ #4334
C_NETRECV       equ #4335
C_NETHOSTIP     equ #4336
C_NETBIND       equ #4338
C_NETLISTEN     equ #4339
C_NETACCEPT     equ #433A
C_GETNETWORK    equ #433B
C_WIFIPOW       equ #433C

FA_READ         equ 1
FA_WRITE        equ 2
FA_CREATE_ALWAYS equ 8
FA_OPEN_ALWAYS  equ #10
FA_OPEN_APPEND  equ #30
FA_REALMODE     equ #80

SK_CONNECTING   equ 1
SK_SENDING      equ 2
SK_CLOSED       equ 3
SK_ACCEPTING    equ 4
SK_LOOKUP       equ 5
SK_ERROR        equ #F0

M4_NFD          equ 13

; m4_acquire / m4_release - the mutex around the board
m4_acquire:
.wait   ld a,(m4_lock)
        or a
        jr z,.take
        ld hl,m4_lock
        ld de,5
        call ksleep
        jr .wait
.take   inc a
        ld (m4_lock),a
        ret
m4_release:
        xor a
        ld (m4_lock),a
        ld hl,m4_lock
        jp wakeup

; m4_cmd - run a command.  HL = command code, A = payload length; the
; payload is already at m4buf+3.
; out: HL = the answer's fourth byte (its status, or what stands there): the
; answer was copied out of the ROM to m4_ans (LOW), mutex held.
; Finish with m4_done after reading the answer.
;
; The answer is in the M4's ROM, which covers #C000-#FFFF while it is in.
; With a RAM expansion that is process memory (the screen moved to base
; page 1), and a system call runs on the stack in its process's area: a RET,
; a POP or the return from an interrupt there would read the ROM. So the ROM
; is in only inside m4_rom_copy, which touches no stack and lets no
; interrupt in.
m4_cmd:
        ld de,256                       ; the whole answer
m4_cmdn:                                ; DE = how much of the answer is wanted
        add a,2
        ld (m4buf),a
        ld (m4buf+1),hl
        push de
        call m4_acquire                 ; (it may wait for another process: then set it)
        pop de
        ld (m4_alen),de
        ld hl,m4buf
        ld bc,#FE00
        ld d,(hl)
        inc d
.send   inc b
        outi
        dec d
        jr nz,.send
        ld bc,#FC00
        out (c),c
        ld hl,(m4_resp)
        ld de,m4_ans
        ld bc,(m4_alen)
        call m4_rom_copy
        ld hl,m4_ans+3                  ; (where every caller looks first: the status)
        ret
m4_eio2: pop bc                         ; (with two words on the stack)
        pop hl
m4_eio: ld a,EIO
        scf
        ret
m4_done:                                ; keeps every register
        push af
        push bc
        push hl
        call m4_release
        pop hl
        pop bc
        pop af
        ret

; m4_rom_copy - BC bytes at HL in the M4's ROM to DE (below #C000)
; SP leaves the process's area while the ROM is in: an emulator (1984, and
; the 1985 fork, for SymbOS's sake) takes a read at SP or SP+1 for a POP and
; answers it from RAM, not from the board. A process whose stack stood in
; #E800-#F3FF (cpk under a program of 16 pages: Apps) got two bytes of its
; stack in every answer: a package "damaged", or an HTTP head that never
; ended. Nothing is pushed here.
m4_rom_copy:
        ld (m4_cnt),bc
        ld a,i                          ; P/V: were interrupts on?
        push af
        di
        ld (m4_sp),sp
        ld sp,#C000                     ; (below the board's window)
        ld bc,#7F00
        ld a,(ga_mode)                  ; the screen's mode (a game's), upper ROM in
        and #F7
        out (c),a
        ld bc,(m4_cnt)
        ldir
        ld bc,#7F00
        ld a,(ga_mode)
        out (c),a
        ld sp,(m4_sp)
        pop af
        ret po
        ei
        ret

; m4d_close - a directory listing was closed: free the board's cursor
m4d_close:
        xor a
        ld (m4d_busy),a
        ret

; m4_cmd1 - a command with a one byte answer. HL = code, A = payload length
; out: A = the answer byte
m4_cmdb:                                ; m4_cmdb: a command whose payload is one byte, A
        ld (m4buf+3),a
        ld a,1
m4_cmd1:
        ld de,4                         ; [size][command][status]: no more is wanted
        call m4_cmdn
        ld a,(hl)
        jr m4_done

; m4_need - CF=1 A=ENODEV when there is no M4 board
m4_need:
        ld a,(hw_m4)
        or a
        ret nz
        ld a,ENODEV
        scf
        ret

; m4_path - "/" + path HL -> DE (inside m4buf). DE -> behind the NUL,
; C = bytes written.
m4_path:
        ld a,'/'
        ld (de),a
        inc de
        ld c,1
.copy   ld a,(hl)
        ld (de),a
        inc hl
        inc de
        inc c
        or a
        jr nz,.copy
        ret

; fr_errno - A = FatFs result of the board -> A = errno, CF=1 (A=0: CF=0)
fr_errno:
        or a
        ret z
        cp 4
        jr z,.noent
        cp 5
        jr z,.noent
        cp 7
        jr z,.acces
        cp 8
        jr z,.exist
        cp 18
        jr z,.nfile
        jp m4_eio
.noent  ld a,ENOENT
        scf
        ret
.acces  ld a,EACCES
        scf
        ret
.exist  ld a,EEXIST
        scf
        ret
.nfile  ld a,ENFILE
        scf
        ret

;-----------------------------------------------------------------------------
; m4fs - the SD card, mounted with "mount -t m4fs /dev/m4 /mnt"
;-----------------------------------------------------------------------------
; m4fs_stat - HL = path inside the mount -> statbuf
; FAT has no owners: files appear as root:users, rw-rw-r-- / rwxrwxr-x.
m4fs_stat:
        call m4_need
        ret c
        push hl
        ld hl,statbuf
        ld b,16
.zero   ld (hl),0
        inc hl
        djnz .zero
        ld a,FS_M4FS
        ld (statbuf+ST_FS),a
        ld a,1
        ld (statbuf+ST_NLINK),a
        ld a,100                        ; gid "users"
        ld (statbuf+ST_GID),a
        pop hl
        ld (mo_stat),hl
        ld a,(hl)
        or a
        jr nz,.file
        ld hl,S_IFDIR | #1FD
        ld (statbuf+ST_MODE),hl
        ret
.file   ld de,m4buf+3
        call m4_path
        ld a,c
        ld hl,C_FSTAT
        call m4_cmd
        ld a,(hl)
        or a
        jr nz,.nf
        inc hl
        ld de,statbuf+ST_SIZE
        ld bc,4
        ldir                            ; size
        ld a,(hl)                       ; date
        ld (statbuf+ST_MTIME+2),a
        inc hl
        ld a,(hl)
        ld (statbuf+ST_MTIME+3),a
        inc hl
        ld a,(hl)                       ; time
        ld (statbuf+ST_MTIME),a
        inc hl
        ld a,(hl)
        ld (statbuf+ST_MTIME+1),a
        inc hl
        ld a,(hl)                       ; attributes
        ld de,S_IFREG | #1B4            ; rw-rw-r--
        bit 4,a
        jr z,.reg
        ld de,S_IFDIR | #1FD            ; rwxrwxr-x
.reg    bit 0,a
        jr z,.rw
        ld a,e
        and #6D                         ; read-only file: drop the w bits
        ld e,a
.rw     ld (statbuf+ST_MODE),de
        call m4_done
        ld hl,(mo_stat)                 ; the store's own files are root's,
        call sv_guard                   ; the others what PERM.SAV says
        jr z,.guard
        call pm_get
        jr .done
.guard
        ld hl,S_IFREG | #180
        ld (statbuf+ST_MODE),hl
        xor a
        ld (statbuf+ST_GID),a
.done   xor a
        ret
.nf     call m4_done
        ld a,ENOENT
        scf
        ret

; m4fs_open - HL = path inside the mount, C = open flags
; out: A = FT_M4 and HL = board file handle, or A = FT_M4DIR for a
; directory.  CF=1 A=errno
m4fs_open:
        ld a,c
        ld (mo_flags),a
        ld (mo_path),hl
        call m4fs_stat                  ; does it exist, is it a directory?
        jr c,.missing
        ld a,(statbuf+ST_MODE+1)
        and #F0
        cp S_IFDIR >> 8
        jr nz,.file
        ld a,(mo_flags)
        and O_WRONLY
        ld a,EISDIR
        scf
        ret nz
        ld a,(m4d_busy)                 ; one listing at a time: the board
        or a                            ; has a single directory cursor
        ld a,EBUSY
        scf
        ret nz
        ld hl,(mo_path)
        ld de,m4buf+3
        call m4_path
        ld a,c                          ; into the directory, then list it with
        ld hl,C_CD                      ; no argument, as the M4 ROM's |DIR does
        call m4_cmd1                    ; (1984 lists nothing for a path)
        xor a
        ld (m4buf+3),a
        inc a
        ld hl,C_DIRSETARGS
        call m4_cmd1
        ld a,1
        ld (m4d_busy),a
        ld hl,0
        ld a,FT_M4DIR
        or a
        ret
.missing
        cp ENOENT
        scf
        ret nz
        ld a,(mo_flags)
        and O_CREAT
        ld a,ENOENT
        scf
        ret z
.file   ld b,FA_REALMODE                ; open mode for the board
        ld a,(mo_flags)
        bit 0,a
        jr z,.m1
        set 0,b
.m1     bit 1,a
        jr z,.m2
        set 1,b
.m2     ld a,(mo_flags)                 ; truncate: start a new file;
        and O_TRUNC                     ; create: open it or make it
        jr z,.m25
        ld a,b
        or FA_CREATE_ALWAYS
        ld b,a
        jr .m3
.m25    ld a,(mo_flags)
        and O_CREAT
        jr z,.m3
        ld a,b
        or FA_OPEN_ALWAYS
        ld b,a
.m3     ld a,(mo_flags)
        and O_APPEND
        jr z,.m4
        ld a,b
        or FA_OPEN_APPEND
        ld b,a
.m4     ld a,b
        ld (m4buf+3),a
        ld hl,(mo_path)
        ld de,m4buf+4
        call m4_path
        ld a,c
        inc a
        ld hl,C_OPEN
        call m4_cmd
        ld e,(hl)                       ; handle or #FF
        inc hl
        ld d,(hl)                       ; error code
        call m4_done
        ld a,e
        cp #FF
        jr nz,.ok
        ld a,d
        call fr_errno
        ret c
        jp m4_eio
.ok     ld (mo_fd),a
        ld (m4buf+3),a                  ; its size: reads stop there
        ld a,1
        ld hl,C_FSIZE
        call m4_cmd
        push hl
        ld a,(mo_fd)
        add a,a
        add a,a
        ld e,a
        ld d,0
        ld hl,m4_left
        add hl,de
        ex de,hl
        pop hl
        ld bc,4
        ldir
        call m4_done
        ld a,(mo_flags)                 ; appending: nothing left to read
        and O_APPEND
        jr z,.done
        ld a,(mo_fd)
        add a,a
        add a,a
        ld e,a
        ld d,0
        ld hl,m4_left
        add hl,de
        xor a
        ld (hl),a
        inc hl
        ld (hl),a
        inc hl
        ld (hl),a
        inc hl
        ld (hl),a
.done   ld a,(mo_fd)
        ld l,a
        ld h,0
        ld a,FT_M4
        or a
        ret

; m4f_close - A = board file handle
m4f_close:
        ld hl,C_CLOSE
        jp m4_cmdb

; m4d_close is implicit: the listing ends when readdir reaches the end, or
; when the next directory is opened after it was abandoned.

; m4f_read - A = handle, HL = user buffer, BC = length -> BC = bytes read
; A command of the board's gives 252 bytes at most: with the answer's head
; that is m4_ans, whole. (It was 128, and the 132 bytes of every answer
; whatever the read asked for.)
; The loader (k1/exec.asm) sets m4_pm when it asks for a piece of a
; program's code, with what is left of the part's code after that piece in
; DE: all of it is taken off what is left of the file here, and m4_code
; (k2/m4put.asm, with a RAM expansion only) has the board read it into the
; program's pages. The loader takes m4_pm away after the read. Plan items
; 144 and 187.
m4f_read:
        ld (mo_fd),a
        ld (m4buf+3),a                  ; (the handle: every command of this read has it)
        xor a
        ld (mr_cnt),a
        ld (mr_cnt+1),a
        ld a,(m4_pm)
        or a
        jr z,.loop
        ex de,hl                        ; the loader's code: all of it in DE,
        add hl,bc
        ex de,hl
        call m4_leftp                   ; less in the file: nothing is read, and the
        ld a,(hl)                       ; loader says that it is shorter than it says
        sub e
        ld (hl),a
        inc hl
        ld a,(hl)
        sbc a,d
        ld (hl),a
        inc hl
        ld a,(hl)
        sbc a,0
        ld (hl),a
        inc hl
        ld a,(hl)
        sbc a,0
        ld (hl),a
        jp c,m4_rdone
        ld a,(mo_fd)
        FARCALL m4_code
        ret
.loop   ld a,b
        or c
        jp z,m4_rdone
        push hl
        push bc
        ld a,b                          ; chunk = min(len, 252, left)
        or a
        ld a,252
        jr nz,.c1
        cp c
        jr nc,.c2
.c1     ld c,a
.c2     call m4_leftp
        ld (mr_left),hl
        inc hl
        ld a,(hl)
        inc hl
        or (hl)
        inc hl
        or (hl)
        jr nz,.c3                       ; 256 bytes or more left
        ld hl,(mr_left)
        ld a,(hl)
        cp c
        jr nc,.c3
        ld c,a
.c3     ld a,c
        or a
        jr z,.eof
        ld (mr_n),a
        ld b,0
        ld (m4buf+4),bc                 ; how many
        ld d,b                          ; of the answer: its head and those bytes
        ld e,c
        inc de
        inc de
        inc de
        inc de
        ld a,3
        ld hl,C_READ
        call m4_cmdn
        ld a,(hl)
        or a
        jr nz,.err
        call m4_done                    ; (the bytes stay in m4_ans: nothing sleeps before uto)
        ld hl,(mr_left)                 ; left -= n (32 bit)
        ld a,(mr_n)
        ld c,a
        ld a,(hl)
        sub c
        ld (hl),a
        jr nc,.nb
.bw     inc hl                          ; (a borrow: the next byte one down, and on while it was 0)
        ld a,(hl)
        dec (hl)
        or a
        jr z,.bw
.nb     pop bc                          ; requested
        pop de                          ; user buffer
        push de
        push bc
        ld a,(mr_n)
        ld c,a
        ld b,0
        ld hl,m4_ans+4
        call uto
        ld a,(mr_n)
        ld e,a
        ld d,0
        ld hl,(mr_cnt)
        add hl,de
        ld (mr_cnt),hl
        pop hl                          ; requested
        or a
        sbc hl,de
        ld b,h
        ld c,l
        pop hl                          ; user buffer
        add hl,de
        jp .loop
.err    call m4_done
        jp m4_eio2
.eof    pop bc
        pop hl
m4_rdone:                               ; (sock_read ends here too)
        ld bc,(mr_cnt)
        xor a
        ret
; HL -> what is left of the file of handle (mo_fd): 4 bytes. Keeps BC, DE.
m4_leftp:
        ld a,(mo_fd)
        add a,a
        add a,a
        ld l,a
        ld h,0
        push de
        ld de,m4_left
        add hl,de
        pop de
        ret

; m4f_write - A = handle, HL = user buffer, BC = length -> BC = written
m4f_write:
        ld (mo_fd),a
        ld (mr_cnt),bc
.loop   ld a,b
        or c
        jp z,.done
        push hl
        push bc
        ld a,b
        or a
        jr z,.c1
        ld c,128
.c1     ld a,c
        cp 129
        jr c,.c2
        ld c,128
.c2     ld b,0
        ld a,c
        ld (mr_n),a
        ld a,h                          ; kernel memory below the window (the store's
        cp #40                          ; kbuf): straight into the packet
        jr c,.low
        ld de,kbuf
        call ufrom
        ld hl,kbuf
.low    ld de,m4buf+4
        ld a,(mr_n)
        ld c,a
        ld b,0
        ldir
        ld a,(mo_fd)
        ld (m4buf+3),a
        ld a,(mr_n)
        inc a
        ld hl,C_WRITE
        call m4_cmd1
        or a
        jp nz,.err
        call m4_less                    ; written over what was there: that much less to read
        ld a,(mr_n)
        ld e,a
        ld d,0
        pop hl                          ; remaining
        or a
        sbc hl,de
        ld b,h
        ld c,l
        pop hl
        add hl,de
        jr .loop
.done   ld bc,(mr_cnt)
        xor a
        ret
.err    jp m4_eio2

; m4_less - what is left to read of file mo_fd, less mr_n bytes (not below 0)
m4_less:
        ld a,(mo_fd)
        add a,a
        add a,a
        ld e,a
        ld d,0
        ld hl,m4_left
        add hl,de
        ld a,(mr_n)
        ld c,a
        ld a,(hl)
        sub c
        ld (hl),a
        ret nc
        ld b,3
.up     inc hl
        ld a,(hl)
        sub 1
        ld (hl),a
        ret nc
        djnz .up
        ld b,4                          ; there was less than that: nothing is left
.zero   ld (hl),0
        dec hl
        djnz .zero
        ret

; m4f_seek - A = handle, DE:HL = position from the start of the file.
; The board is asked for the size again (the file may have grown by what was
; written); what is left to read is the size less the position.
m4f_seek:
        ld (mo_fd),a
        ld (m4buf+3),a
        ld (m4buf+4),hl
        ld (m4buf+6),de
        ld a,1
        ld hl,C_FSIZE                   ; (sends the handle alone: the position stays in the packet)
        call m4_cmd
        ld de,kbuf
        ld bc,4
        ldir
        call m4_done
        ld a,5
        ld hl,C_SEEK
        call m4_cmd1
        or a
        jr nz,.err
        ld a,(mo_fd)
        add a,a
        add a,a
        ld e,a
        ld d,0
        ld hl,m4_left
        add hl,de
        ex de,hl                        ; DE -> what is left of this file
        ld hl,(kbuf)
        ld bc,(m4buf+4)
        or a
        sbc hl,bc
        push hl
        ld hl,(kbuf+2)
        ld bc,(m4buf+6)
        sbc hl,bc
        pop bc                          ; HL:BC = size - position
        jr nc,.keep
        ld hl,0                         ; beyond the end: nothing to read
        ld b,h
        ld c,l
.keep   ex de,hl
        ld (hl),c
        inc hl
        ld (hl),b
        inc hl
        ld (hl),e
        inc hl
        ld (hl),d
        xor a
        ret
.err    jp m4_eio

; m4fs_readdir - next name of the open listing -> kbuf. CF=1 at the end.
m4fs_readdir:
        ld a,14                         ; long names, at most 14 characters
        ld (m4buf+3),a
        ld a,1
        ld hl,C_READDIR
        call m4_cmd
        ld a,(m4_ans)
        cp 3
        jr c,.end                       ; no data: end of the listing
        ld a,(hl)
        cp '>'                          ; directories are marked with '>'
        jr nz,.name
        inc hl
.name   ld de,kbuf
        ld b,14
.copy   ld a,(hl)
        or a
        jr z,.term
        ld (de),a
        inc hl
        inc de
        djnz .copy
.term   xor a
        ld (de),a
        call m4_done
        ld hl,kbuf                      ; a directory's PERM.SAV is not shown
        call pm_is
        jr z,m4fs_readdir
        or a
        ret
.end    call m4_done
        xor a
        ld (m4d_busy),a
        scf
        ret

; m4fs_mkdir / m4fs_unlink - HL = path inside the mount
; (m4fs_unlink: perm.asm)
m4fs_mkdir:
        ld bc,C_MAKEDIR
m4fs_nameop:
        call m4_need
        ret c
        push bc
        ld de,m4buf+3
        call m4_path
        ld a,c
        pop hl
        call m4_cmd1
        jp fr_errno

;-----------------------------------------------------------------------------
; sockets
;-----------------------------------------------------------------------------
; net_need - CF=1 unless the board is there and the interface is up
net_need:
        call m4_need
        ret c
        ld a,(net_up)
        or a
        ret nz
        ld a,ENETDOWN
        scf
        ret

; sock_stat - A = socket -> A = status, HL = bytes waiting
sock_stat:
        add a,a
        add a,a
        add a,a
        add a,a
        ld e,a
        ld d,0
        call m4_acquire
        ld hl,(m4_sock)
        add hl,de
        ld de,m4_ans
        ld bc,16
        call m4_rom_copy
        ld hl,m4_ans
        ld a,(hl)
        inc hl
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        ex de,hl
        jp m4_done

; net_nap - sleep DE jiffies between polls. CF=1 A=EINTR on a signal.
net_nap:
        ld hl,net_nap
        jp ksleep

; sock_nap - net_nap for the routines that keep their socket in ns_sock and
; their counts in mr_cnt and mr_n. While one process sleeps here another may
; wait for a socket of its own (two services, each in accept) and puts its
; numbers in the same places: so they are saved over the sleep and put back.
; Without that, both woke up looking at the socket of whoever came last.
sock_nap:
        ld hl,(ns_left)
        push hl
        ld hl,(mr_cnt)
        push hl
        ld a,(mr_n)
        ld h,a
        ld a,(ns_sock)
        ld l,a
        push hl
        call net_nap
        pop hl
        push af
        ld a,l
        ld (ns_sock),a
        ld a,h
        ld (mr_n),a
        pop af
        pop hl
        ld (mr_cnt),hl
        pop hl
        ld (ns_left),hl
        ret

; sock_wait - sock_nap for a wait that the socket's time limit ends: DE jiffies
; are slept, and as many as went by meanwhile (more, when others had work: a save
; of the system) are taken off ns_left (jiffies still to wait, plus 1; 0: no limit).
; CF=1: A = ETIMEDOUT when nothing is left, EINTR on a signal. A limit of 1
; means "do not wait at all".
sock_wait:
        ld hl,(ns_left)
        ld a,h
        or l
        jr z,sock_nap
        dec hl
        ld a,h
        or l
        jr z,.up
        sbc hl,de                       ; (no longer than what is left)
        jr nc,.nap
        add hl,de
        ex de,hl
.nap    ld hl,(jiffies)
        push hl
        call sock_nap
        pop de
        ret c
        ld hl,(jiffies)
        sbc hl,de
        ex de,hl
        ld hl,(ns_left)
        dec hl
        sbc hl,de
        jr nc,.keep
        ld hl,0
.keep   inc hl
        ld (ns_left),hl
        or a
        ret
.up     ld a,ETIMEDOUT
        scf
        ret

; acc_flag - HL -> the byte that says an accept is on for socket ns_sock
acc_flag:
        ld a,(ns_sock)
        and 7
        ld e,a
        ld d,0
        ld hl,ns_acc
        add hl,de
        ret

; net_socket - A = type (1 stream, 2 datagram, 3 raw) -> A = socket number
net_socket:
        ld b,a
        call net_need
        ret c
        ld a,b
        dec a
        jr z,.tcp
        dec a
        jr z,.unsup
        call is_root                    ; raw sockets are root only
        ld a,EPERM
        scf
        ret nz
.unsup  ld a,EPROTO                     ; the M4 firmware only does TCP
        scf
        ret
.tcp    ld hl,m4buf+3
        ld (hl),0                       ; domain
        inc hl
        ld (hl),0                       ; type
        inc hl
        ld (hl),6                       ; protocol: TCP
        ld a,3
        ld hl,C_NETSOCKET
        call m4_cmd1
        cp #FF
        ccf
        ret nc
        ld a,EMFILE
        ret

; net_connect - A = socket, HL = user 4 byte address (a.b.c.d), DE = port
net_connect:
        ld (ns_sock),a
        ld (ns_port),de
        ld de,kbuf
        ld bc,4
        call ufrom
        ld a,(ns_sock)
        ld hl,m4buf+3
        ld (hl),a
        inc hl
        ld a,(kbuf+3)                   ; the board wants the address reversed
        ld (hl),a
        inc hl
        ld a,(kbuf+2)
        ld (hl),a
        inc hl
        ld a,(kbuf+1)
        ld (hl),a
        inc hl
        ld a,(kbuf)
        ld (hl),a
        inc hl
        ld de,(ns_port)
        ld (hl),e
        inc hl
        ld (hl),d
        ld a,7
        ld hl,C_NETCONNECT
        call m4_cmd1
        or a
        jr nz,.refused
        ld hl,(ns_left)                 ; no limit of the socket's own: 10 seconds
        ld a,h
        or l
        jr nz,.wait
        ld hl,10*HZ+1
        ld (ns_left),hl
.wait   ld a,(ns_sock)
        call sock_stat
        or a
        ret z                           ; connected
        cp SK_CONNECTING
        jr nz,.refused
        ld de,2
        call sock_wait
        jr nc,.wait
        ret                             ; a signal, or the time is up
.refused
        ld a,ECONNREFUSED
        scf
        ret

; net_bind - A = socket, DE = port. Ports below 1024 are for root.
net_bind:
        ld (ns_sock),a
        ld (ns_port),de
        ld a,d
        cp 4
        jr nc,.ok
        call is_root
        ld a,EACCES
        scf
        ret nz
.ok     ld a,(ns_sock)
        ld hl,m4buf+3
        ld (hl),a
        inc hl
        xor a
        ld (hl),a
        inc hl
        ld (hl),a
        inc hl
        ld (hl),a
        inc hl
        ld (hl),a
        inc hl
        ld de,(ns_port)
        ld (hl),e
        inc hl
        ld (hl),d
        ld a,7
        ld hl,C_NETBIND
        call m4_cmd1
        or a
        ret z
        ld a,EADDRINUSE
        scf
        ret

net_listen:
        ld hl,C_NETLISTEN
        call m4_cmdb
        or a
        ret z
        jp m4_eio

; net_accept - A = socket: wait until a peer connects (the listening socket
; then is the connection). With a time limit the wait may end with ETIMEDOUT:
; the accept stays on at the board, and the next call goes on waiting for it
; without asking the board again (a peer that came in between is not lost).
net_accept:
        ld (ns_sock),a
        call acc_flag
        ld a,(hl)
        or a
        jr nz,.wait
        ld (hl),1
        ld a,(ns_sock)
        ld hl,C_NETACCEPT
        call m4_cmdb
        ld a,3                          ; (a nap that grows: 3 jiffies, then 6, 12, 24 - a
        ld (acc_nap),a                  ; server that waits for clients costs the desktop
.wait   ld a,(ns_sock)                  ; and the others little; a client waits half a
        call sock_stat                  ; second at most)
        or a
        jr z,.got
        cp SK_ACCEPTING
        jr nz,.err
        ld a,(acc_nap)
        ld e,a
        ld d,0
        add a,a
        cp 25
        jr c,.nap
        ld a,24
.nap    ld (acc_nap),a
        call sock_wait
        jr nc,.wait
        ret
.got    call acc_flag
        ld (hl),0
        xor a
        ret
.err    call acc_flag
        ld (hl),0
        jp m4_eio
acc_nap: db 3

; sock_ioctl - A = socket -> A = status, HL = bytes waiting to be read
sock_ioctl:
        call sock_stat
        or a
        ret

; sock_read - A = socket, HL = user buffer, BC = length -> BC = bytes.
; Blocks until data arrives; 0 = the peer closed the connection.
sock_read:
        ld (ns_sock),a
        push hl
        push bc
.wait   ld a,(ns_sock)
        call sock_stat
        ld d,a
        ld a,h
        or l
        jr nz,.data
        ld a,d
        cp SK_CLOSED
        jr z,.eof
        cp SK_ERROR
        jp nc,m4_eio2
        ld de,2
        call sock_wait
        jr nc,.wait
        pop bc
        pop hl
        ret
.eof    pop bc
        pop hl
        ld bc,0
        xor a
        ret
; Bytes wait. All that the caller has room for are taken now, nothing slept
; meanwhile: a read took 128 at most, and a program that asked for 512 paid
; a system call, a look at the socket's state and 256 bytes of answer out of
; the ROM for each 128 (16K a second at best; plan item 126). The board is
; asked for 250 at a time (what m4_ans holds beside the answer's head), until
; it has no more; they go from there, in LOW, straight to the caller.
.data   pop hl
        ld (sr_len),hl
        pop hl
        ld (sr_buf),hl
        ld hl,0
        ld (mr_cnt),hl
.next   ld hl,(sr_len)                  ; n = min(room, 250)
        ld a,h
        or a
        jr nz,.big
        or l
        jr z,.fin
        cp 251
        jr c,.m2
.big    ld a,250
.m2     ld hl,m4buf+5
        ld (hl),0
        dec hl
        ld (hl),a
        dec hl
        ld a,(ns_sock)
        ld (hl),a
        ld a,3
        ld hl,C_NETRECV
        call m4_cmd                     ; (its answer whole: 256 bytes, m4_ans)
        call m4_done                    ; (the answer stays in m4_ans: nothing sleeps before uto)
        ld a,(hl)
        inc hl
        ld c,(hl)                       ; received
        inc hl
        ld b,(hl)
        inc hl
        or b
        jr nz,.rerr
        or c
        jr z,.none
        push bc
        ld de,(sr_buf)
        call uto
        pop bc
        ld hl,(sr_buf)
        add hl,bc
        ld (sr_buf),hl
        ld hl,(mr_cnt)
        add hl,bc
        ld (mr_cnt),hl
        ld hl,(sr_len)
        or a
        sbc hl,bc
        ld (sr_len),hl
        ld hl,net_rxp                   ; interface counters
        inc (hl)
        jr nz,.cnt
        inc hl
        inc (hl)
.cnt    ld hl,net_rxb
        call add32
        jr .next
.none   ld hl,(mr_cnt)                  ; no more: what came, or (nothing at all) wait again
        ld a,h
        or l
        jr nz,.fin
        ld hl,(sr_buf)
        push hl
        ld hl,(sr_len)
        push hl
        jp .wait
.rerr   ld hl,(mr_cnt)                  ; what came before the error, or the error
        ld a,h
        or l
        jp z,m4_eio
.fin    jp m4_rdone

; add32 - 32 bit counter at HL += BC
add32:  ld a,(hl)
        add a,c
        ld (hl),a
        inc hl
        ld a,(hl)
        adc a,b
        ld (hl),a
        ret nc
        inc hl
        inc (hl)
        ret nz
        inc hl
        inc (hl)
        ret

; sock_write - A = socket, HL = user buffer, BC = length -> BC = written
sock_write:
        ld (ns_sock),a
        ld (mr_cnt),bc
.loop   ld a,b
        or c
        jp z,.done
        push hl
        push bc
        ld a,b
        or a
        jr z,.c1
        ld c,128
.c1     ld a,c
        cp 129
        jr c,.c2
        ld c,128
.c2     ld b,0
        ld a,c
        ld (mr_n),a
        ld de,kbuf
        call ufrom
        ld hl,kbuf
        ld de,m4buf+6
        ld a,(mr_n)
        ld c,a
        ld b,0
        ldir
        ld a,(ns_sock)
        ld (m4buf+3),a
        ld a,(mr_n)
        ld (m4buf+4),a
        xor a
        ld (m4buf+5),a
        ld a,(mr_n)
        add a,3
        ld hl,C_NETSEND
        call m4_cmd1
        or a
        jr nz,.full
        ld hl,net_txp
        inc (hl)
        jr nz,.cnt
        inc hl
        inc (hl)
.cnt    ld a,(mr_n)
        ld c,a
        ld b,0
        ld hl,net_txb
        call add32
.busy   ld a,(ns_sock)                  ; let the board drain its queue
        call sock_stat
        cp SK_SENDING
        jr nz,.sent
        ld de,1
        call sock_wait
        jr nc,.busy
        pop bc
        pop hl
        ret
.sent   ld a,(mr_n)
        ld e,a
        ld d,0
        pop hl
        or a
        sbc hl,de
        ld b,h
        ld c,l
        pop hl
        add hl,de
        jp .loop
.done   ld bc,(mr_cnt)
        xor a
        ret
.full   ld a,(ns_sock)                  ; the board took none of it: with the socket still
        call sock_stat                  ; open its queue is full (the peer reads slowly;
        cp SK_CLOSED                    ; 1984 says so of a send that would block): the
        jr z,.err                       ; same piece again after a nap. A piece lost here
        cp SK_ERROR                     ; would break the stream (sshd: a wrong tag)
        jr nc,.err
        ld de,2
        call sock_wait
        pop bc
        pop hl
        jp nc,.loop
        ret
.err    pop bc
        pop hl
        ld a,EPIPE
        scf
        ret

sock_close:
        ld (ns_sock),a
        call acc_flag
        ld (hl),0
        ld a,(ns_sock)
        ld hl,C_NETCLOSE
        jp m4_cmdb

; net_resolve - HL = user host name, DE = user buffer for the IPv4 address.
; DNS through the board (C_NETHOSTIP); the answer arrives in socket 0.
net_resolve:
        push de
        ld de,kpath1
        call ustr
        pop de
        ret c
        push de
        call net_need
        jr c,.fail
        ld hl,kpath1
        ld de,m4buf+3
        ld c,0
.copy   ld a,(hl)
        ld (de),a
        inc hl
        inc de
        inc c
        or a
        jr nz,.copy
        ld a,c
        ld hl,C_NETHOSTIP
        call m4_cmd1
        dec a
        jr nz,.unreach
        ld b,250
.wait   push bc
        xor a
        call sock_stat
        pop bc
        cp SK_LOOKUP
        jr nz,.got
        push bc
        ld de,2
        call net_nap
        pop bc
        jr c,.fail
        djnz .wait
.unreach
        ld a,EHOSTUNREACH
        scf
.fail   pop de
        ret
.got    or a
        jr nz,.unreach
        call m4_acquire
        ld hl,(m4_sock)
        ld de,m4_ans
        ld bc,8
        call m4_rom_copy
        ld hl,m4_ans+7
        ld de,kbuf
        ld b,4
.ip     ld a,(hl)                       ; stored last octet first
        ld (de),a
        dec hl
        inc de
        djnz .ip
        call m4_done
        ld hl,(kbuf)
        ld a,h
        or l
        ld hl,(kbuf+2)
        or h
        or l
        jr z,.unreach
        pop de
        ld hl,kbuf
        ld bc,4
        call uto
        xor a
        ret

; net_info - HL = user buffer (52 bytes):
;   +0 flags (bit 0 M4 present, bit 1 interface up, bit 2 DHCP)
;   +1 ip  +5 netmask  +9 gateway  +13 dns  +17 mac (6)
;   +23 rx packets (2)  +25 tx packets (2)  +27 rx bytes (4)  +31 tx bytes (4)
;   +35 host name (16)
net_info:
        push hl
        ld hl,kbuf
        ld b,52
.zero   ld (hl),0
        inc hl
        djnz .zero
        ld a,(hw_m4)
        or a
        jr z,.out
        xor a
        ld hl,C_GETNETWORK
        call m4_cmd
        push hl
        ld de,kbuf+35
        ld bc,15
        ldir                            ; name
        pop hl
        push hl
        ld de,112
        add hl,de
        ld de,kbuf+1
        ld bc,16
        ldir                            ; ip, netmask, gateway, dns 1
        inc hl
        inc hl
        inc hl
        inc hl
        ld a,(hl)                       ; dhcp flag
        ld (ni_dhcp),a
        pop hl
        ld de,190
        add hl,de
        ld de,kbuf+17
        ld bc,6
        ldir
        call m4_done
        ld a,(net_static)               ; an address set with ifconfig
        or a
        jr z,.flags
        ld hl,net_cfg
        ld de,kbuf+1
        ld bc,12
        ldir
        xor a
        ld (ni_dhcp),a
.flags  ld b,1
        ld a,(net_up)
        or a
        jr z,.f2
        set 1,b
.f2     ld a,(ni_dhcp)
        or a
        jr z,.f3
        set 2,b
.f3     ld a,b
        ld (kbuf),a
        ld hl,net_rxp
        ld de,kbuf+23
        ld bc,12
        ldir
.out    pop de
        ld hl,kbuf
        ld bc,52
        call uto
        xor a
        ret

; net_config - A = 0 interface down, 1 up, 2 set address (HL = user 12
; bytes: ip, netmask, gateway). Root only.
net_config:
        ld b,a
        push hl
        call is_root
        pop hl
        ld a,EPERM
        scf
        ret nz
        call m4_need
        ret c
        ld a,b
        cp 2
        jr z,.addr
        jr nc,.inval
        ld (net_up),a
        ld hl,C_WIFIPOW
        call m4_cmdb
        xor a
        ret
.inval  ld a,EINVAL
        scf
        ret
.addr   ld de,kbuf
        ld bc,12
        call ufrom
        ld hl,kbuf
        ld de,net_cfg
        ld bc,12
        ldir
        ld a,1
        ld (net_static),a
        ld de,m4buf+3                   ; "ip=a.b.c.d,nm=...,gw=...,dhcp=0"
        ld hl,str_ip
        call .txt
        ld hl,net_cfg
        call .quad
        ld hl,str_nm
        call .txt
        ld hl,net_cfg+4
        call .quad
        ld hl,str_gw
        call .txt
        ld hl,net_cfg+8
        call .quad
        ld hl,str_dhcp
        call .txt
        xor a
        ld (de),a
        ld hl,-(m4buf+2)
        add hl,de
        ld a,l
        ld hl,C_SETNETWORK
        call m4_cmd1
        xor a
        ret
.txt    ld a,(hl)
        or a
        ret z
        ld (de),a
        inc hl
        inc de
        jr .txt
.quad   ld b,4
.q1     push bc
        push hl
        ld l,(hl)
        ld h,0
        push de
        ld de,knum
        call utoa
        pop de
        call strcpy
        pop hl
        pop bc
        inc hl
        dec b
        ret z
        ld a,'.'
        ld (de),a
        inc de
        jr .q1
str_ip:   db "ip=",0
str_nm:   db ",nm=",0
str_gw:   db ",gw=",0
str_dhcp: db ",dhcp=0",0
