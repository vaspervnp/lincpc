;=============================================================================
; LinCPC SDK - the C library: kernel calls, stdio, strings, memory
;
; Included last (see crt0.asm). Every function sits in an "ifused" block, so
; a program carries only what it calls. Declarations for C and C++ are in
; sdk/include/*.h.
;
; A kernel call that fails returns -1 and leaves the error number in errno.
;=============================================================================

; ---- what compiled C++ uses for cin (before atoi, which they call) --------------
ifused __cin_s                          ; a line of input to the buffer HL (at most 79 characters)
__cin_s:
        push hl
        ld bc,79
        xor a
        SYS NR_READ
        pop hl
        jr nc,.got
        ld bc,0
.got    add hl,bc
        ld (hl),0
        ld a,b
        or c
        ret z
        dec hl
        ld a,(hl)
        cp 10
        ret nz
        ld (hl),0
        ret
endif
ifused __cin_i                          ; HL = a number typed on a line of its own
__cin_i:
        ld hl,__cinbuf
        ld bc,15
        xor a
        SYS NR_READ
        jr nc,.got
        ld bc,0
.got    ld hl,__cinbuf
        add hl,bc
        ld (hl),0
        ld hl,__cinbuf
        push hl
        call _atoi
        pop bc
        ret
__cinbuf:
        ds 16
endif

;---- kernel calls ---------------------------------------------------------------
ifused _exit                            ; void exit(int status)
_exit:  pop bc
        pop hl
        ld a,l
        SYS NR_EXIT
endif
ifused _read                            ; int read(int fd, char *buf, int n)
_read:  call __a3
        SYS NR_READ
        jp __rbc
endif
ifused _write                           ; int write(int fd, const char *buf, int n)
_write: call __a3
        SYS NR_WRITE
        jp __rbc
endif
ifused _open                            ; int open(const char *path, int flags, int mode)
_open:  ld hl,2
        add hl,sp
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld b,(hl)
        inc hl
        inc hl
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a
        ex de,hl                        ; HL = path, DE = mode, B = flags
        SYS NR_OPEN
        jp __ra
endif
ifused _close                           ; int close(int fd)
_close: call __a3
        SYS NR_CLOSE
        jp __r0
endif
ifused _lseek                           ; int lseek(int fd, unsigned pos)   (from the start; files of the RAM
_lseek: call __a3                       ; file system and of the SD card)
        ld de,0
        SYS NR_SEEK
        jp __r0
endif
ifused _lseekl                          ; int lseekl(int fd, long pos)   the same beyond 64K (the SD card)
_lseekl:
        ld hl,2
        add hl,sp
        ld a,(hl)
        inc hl
        inc hl
        ld c,(hl)
        inc hl
        ld b,(hl)
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        ld h,b
        ld l,c
        SYS NR_SEEK
        jp __r0
endif
ifused _dup2                            ; int dup2(int oldfd, int newfd)
_dup2:  call __a3
        ld b,l
        SYS NR_DUP2
        jp __r0
endif
ifused _pipe                            ; int pipe(int fd[2])
_pipe:  SYS NR_PIPE
        jp c,__err
        pop de
        pop hl
        push hl
        push de
        ld (hl),a
        inc hl
        ld (hl),0
        inc hl
        ld (hl),b
        inc hl
        ld (hl),0
        ld hl,0
        ret
endif
ifused _unlink                          ; int unlink(const char *path)
_unlink:
        call __p2
        SYS NR_UNLINK
        jp __r0
endif
ifused _mkdir                           ; int mkdir(const char *path, int mode)
_mkdir: call __p2
        SYS NR_MKDIR
        jp __r0
endif
ifused _rmdir                           ; int rmdir(const char *path)
_rmdir: call __p2
        SYS NR_RMDIR
        jp __r0
endif
ifused _chdir                           ; int chdir(const char *path)
_chdir: call __p2
        SYS NR_CHDIR
        jp __r0
endif
ifused _rename                          ; int rename(const char *from, const char *to)
_rename:
        call __p2
        SYS NR_RENAME
        jp __r0
endif
ifused _chmod                           ; int chmod(const char *path, int mode)
_chmod: call __p2
        SYS NR_CHMOD
        jp __r0
endif
ifused _chown                           ; int chown(const char *path, int uid, int gid)   (-1: leave it)
_chown: ld hl,2
        add hl,sp
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        push de                         ; the path
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld c,(hl)
        inc hl
        ld b,(hl)
        pop hl                          ; HL = path, DE = uid, BC = gid
        SYS NR_CHOWN
        jp __r0
endif
ifused _stat                            ; int stat(const char *path, struct stat *st)
_stat:  call __p2
        SYS NR_STAT
        jp __r0
endif
ifused _getpid                          ; int getpid(void)
_getpid:
        SYS NR_GETPID
        ld l,a
        ld h,0
        ret
endif
ifused _getuid                          ; int getuid(void)
_getuid:
        SYS NR_GETUID
        ret
endif
ifused _geteuid                         ; int geteuid(void)   whose rights the process has (su, sudo)
_geteuid:
        SYS NR_GETUID
        ex de,hl
        ret
endif
ifused _ptrace                          ; int ptrace(int request, int pid, unsigned addr, int data)
_ptrace:                                ; (the PT_ numbers of lincpc.h; k1/trace.asm)
        ld hl,2
        add hl,sp
        ld a,(hl)                       ; A = the request
        inc hl
        inc hl
        ld c,(hl)                       ; C = the pid
        inc hl
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        push de
        ld e,(hl)
        inc hl
        ld d,(hl)                       ; DE = the data
        pop hl                          ; HL = the address
        SYS NR_PTRACE
        jp __rbc
endif
;---- the screen for a program of its own: Mode 0, 1 or 2 (gfx.h, k2/gfx.asm) ------------------
ifused _gfx_open                        ; int gfx_open(int mode)   the screen is this program's, blank
_gfx_open:
        ld hl,2
        add hl,sp
        ld c,(hl)
        ld a,GFX_OPEN
        SYS NR_GFX
        jp __r0
endif
ifused _gfx_close                       ; int gfx_close(void)   back to the console
_gfx_close:
        ld a,GFX_CLOSE
        SYS NR_GFX
        jp __r0
endif
ifused _gfx_inks                        ; int gfx_inks(const char *pens)   17 colours 0-26: pens 0-15, border
_gfx_inks:
        ld a,GFX_INKS
        jr __gfxp
endif
ifused _gfx_keys                        ; int gfx_keys(char *matrix)   10 bytes, a bit for each key that is down
_gfx_keys:
        ld a,GFX_KEYS
        jr __gfxp
endif
ifused _gfx_scroll                      ; int gfx_scroll(int offset)   where the picture starts (hardware scroll)
_gfx_scroll:
        ld a,GFX_SCROLL
        jr __gfxp
endif
ifused __gfxp
__gfxp: ld hl,2
        add hl,sp
        ld e,(hl)
        inc hl
        ld h,(hl)
        ld l,e
        SYS NR_GFX
        jp __r0
endif
ifused _fe_adda                          ; void fe_adda(unsigned *r, unsigned *a, unsigned *b)   mod 2^255-19
_fe_adda:                                ;   (sdk/crypto/x25519.h): a carry out of 2^256 is 38
        call __fe3
        exx                             ; the count in B' (dec keeps the carry, exx the flags)
        ld b,32
        exx
        or a
.byte   ld a,(de)
        adc a,(hl)
        ld (bc),a
        inc hl
        inc de
        inc bc
        exx
        dec b
        exx
        jr nz,.byte
        ld a,0
        adc a,a                         ; the carry: 0 or 1
.fold   ret z
        ld hl,-32
        add hl,bc                       ; back to r
        ld b,32
        ld a,38
        add a,(hl)
        ld (hl),a
        inc hl
        dec b
.rip    ld a,(hl)
        adc a,0
        ld (hl),a
        inc hl
        djnz .rip
        ld a,0
        adc a,a
        ld b,h                          ; (BC = r + 32 again, for one more round)
        ld c,l
        jr .fold
endif
ifused _fe_suba                          ; void fe_suba(unsigned *r, unsigned *a, unsigned *b)   mod 2^255-19
_fe_suba:                                ;   a borrow from 2^256 takes 38 more off
        call __fe3
        exx                             ; the count in B' (dec keeps the carry, exx the flags)
        ld b,32
        exx
        or a
.byte   ld a,(de)
        sbc a,(hl)
        ld (bc),a
        inc hl
        inc de
        inc bc
        exx
        dec b
        exx
        jr nz,.byte
        ld a,0
        adc a,a
.fold   ret z
        ld hl,-32
        add hl,bc
        ld b,32
        ld a,(hl)
        sub 38
        ld (hl),a
        inc hl
        dec b
.rip    ld a,(hl)
        sbc a,0
        ld (hl),a
        inc hl
        djnz .rip
        ld a,0
        adc a,a
        ld b,h                          ; (BC = r + 32 again, for one more round)
        ld c,l
        jr .fold
endif
ifused __fe3                            ; BC = r, DE = a, HL = b: the arguments of the caller
__fe3:  ld hl,4
        add hl,sp
        ld c,(hl)
        inc hl
        ld b,(hl)
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a
        ret
endif
ifused _fe_mula                          ; void fe_mula(unsigned *r, unsigned *a, unsigned *b)   r = a * b mod 2^255-19
_fe_mula:                                ;   (sdk/crypto/x25519.h; fe_init builds the table first)
        push ix                         ; byte products from q[x + y] - q[|x - y|], q[n] = n * n / 4,
        push iy                         ; a table on the page _fe_qpage (low bytes of q[0..511],
        ld hl,6                         ; then the high bytes 2 pages on). a and b go to a work page
        add hl,sp                       ; W, 4 pages after the table (a at W:00, b at W:20, the
        ld e,(hl)                       ; product t at W:40); column k of t is the sum of
        inc hl                          ; a[i] * b[k - i], 24 bits in C':IY (__fep)
        ld d,(hl)
        inc hl
        ld (__fmr),de
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        push hl                         ; -> b
        ex de,hl                        ; HL = a
        ld a,(_fe_qpage)
        add a,4
        ld d,a
        ld e,0
        ld bc,32
        ldir                            ; a to W:00
        pop hl
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a
        ld c,32
        ldir                            ; b to W:20 (B is 0 after the first ldir)
        ld h,d                          ; how many bytes of a count: the top ones that are 0 make
        ld l,#1F                        ; no products (a24 = 121665 has 3 bytes: 96 products
        ld b,32                         ; instead of 1024)
.len    ld a,(hl)
        or a
        jr nz,.some
        dec l
        djnz .len
        ld hl,(__fmr)                   ; a = 0
        ld b,32
        xor a
.zero   ld (hl),a
        inc hl
        djnz .zero
        jp __fedone
.some   ld a,b
        ld (__fml),a
        call __fesetup
.low    ld e,0                          ; k = 0..31: i from 0, min(k + 1, the length of a) products
        ld a,ixl                        ; #40 + k
        sub #20
        ld l,a                          ; b + k
        sub #1F
        ld b,a                          ; k + 1
        ld a,(__fml)
        cp b
        jr nc,.cnt
        ld b,a
.cnt    call __fep
        call __fecol
        ld a,ixl
        cp #60
        jr c,.low
.high   ld a,ixl                        ; k = 32..62: i from k - 31 to the length of a - 1
        sub #5F
        ld e,a
        ld l,#3F                        ; b + 31
        ld a,(__fml)
        sub e
        jr c,.none
        jr z,.none
        ld b,a
        call __fep
.none   call __fecol
        ld a,ixl
        cp #7F
        jr c,.high
        ld a,iyl
        ld (ix+0),a                     ; t[63]
        exx                             ; (back to the main set)
        jp __fered
__fecol:                                ; the column's low byte to t[k], the sum on by 8 bits
        ld a,iyl
        ld (ix+0),a
        inc ix
        ld a,iyh
        ld iyl,a
        ld a,c
        ld iyh,a
        ld c,0
        ret
__fml:  db 0
endif
ifused _fe_sqra                          ; void fe_sqra(unsigned *r, unsigned *a)   r = a * a mod 2^255-19
_fe_sqra:                                ;   each a[i] * a[j], i < j, once and doubled: 528 products
        push ix                         ; of bytes instead of 1024
        push iy
        ld hl,6
        add hl,sp
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld (__fmr),de
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a
        ld a,(_fe_qpage)
        add a,4
        ld d,a
        ld e,0
        ld bc,32
        ldir                            ; a to W:00
        ld hl,0
        ld (__fsc),hl
        call __fesetup
.low    ld e,0                          ; k = 0..31: i from 0 to (k - 1) / 2
        ld a,ixl
        sub #40
        ld l,a                          ; a + k
        inc a
        srl a                           ; (k + 1) / 2 products
        jr z,.d1
        ld b,a
        call __fep
.d1     call __fesq
        ld a,ixl
        cp #60
        jr c,.low
.high   ld a,ixl                        ; k = 32..62: i from k - 31 to (k - 1) / 2
        sub #5F
        ld e,a
        ld l,#1F                        ; a + 31
        ld a,#7F
        sub ixl
        srl a                           ; (63 - k) / 2 products
        jr z,.d2
        ld b,a
        call __fep
.d2     call __fesq
        ld a,ixl
        cp #7F
        jr c,.high
        ld a,(__fsc)
        ld (ix+0),a                     ; t[63]
        exx
        jp __fered
__fesq:                                 ; column k of a square: twice the products, the carry of
        add iy,iy                       ; column k - 1, and a[k/2]^2 = q[2 a[k/2]] when k is even
        rl c
        exx
        ld de,(__fsc)
        add iy,de
        exx
        jr nc,.cy
        inc c
.cy     ld a,ixl
        sub #40
        srl a
        jr c,.odd
        exx
        ld l,a
        ld a,ixh
        ld h,a
        ld a,(hl)
        add a,a
        ld l,a
        ld a,b
        adc a,c
        ld h,a
        ld e,(hl)
        inc h
        inc h
        ld d,(hl)
        add iy,de
        exx
        jr nc,.odd
        inc c
.odd    ld a,iyl
        ld (ix+0),a
        inc ix
        ld a,iyh                        ; the carry, 14 bits at most
        ld (__fsc),a
        ld a,c
        ld (__fsc+1),a
        ld iy,0
        ld c,0
        ret
__fsc:  dw 0
endif
ifused __fep                            ; what _fe_mula and _fe_sqra share
__fep:  ld a,(de)                       ; the column sum += a[i] * b[k - i], B' times: DE' -> a[i]
        add a,(hl)                      ; (up), HL' -> b[k - i] (down), C' bits 16-23 of the sum;
        exx                             ; B = the table's page, C = 0, IY bits 0-15 of the sum
        ld l,a
        ld a,b
        adc a,c
        ld h,a
        ld e,(hl)
        inc h
        inc h
        ld d,(hl)                       ; q[x + y]
        exx
        ld a,(de)
        sub (hl)                        ; x - y
        inc e
        dec l
        exx
        jr nc,.pos
        neg
.pos    ld l,a
        ld h,b
        ld a,e
        sub (hl)
        ld e,a
        inc h
        inc h
        ld a,d
        sbc a,(hl)
        ld d,a                          ; - q[|x - y|]
        add iy,de
        exx
        jr nc,.nc
        inc c
.nc     djnz __fep
        ret
__fesetup:                              ; D = W: IX = W:40 (t), B = the table's page, C = 0,
        ld a,d                          ; IY = 0; returns in the other set, D' = H' = W, C' = 0
        ld ixh,a
        ld ixl,#40
        ld a,(_fe_qpage)
        ld b,a
        ld c,0
        ld iy,0
        ld a,d
        exx
        ld d,a
        ld h,a
        ld c,0
        ret
__fered:                                ; r = t[0..31] + 38 * t[32..63]: into t, then to r
        ld ixl,#40
        ld d,0
        ld c,d
        ld b,32
.red    ld a,(ix+32)
        ld e,a
        ld l,a
        ld h,d
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,de                       ; 9x
        add hl,hl
        add hl,hl
        add hl,de
        add hl,de                       ; 38x
        ld e,(ix+0)
        add hl,de
        ld e,c
        add hl,de
        ld (ix+0),l
        ld c,h                          ; (38 at most)
        inc ix
        djnz .red
.fold   ld a,c                          ; what came out of the top: 2^256 = 38
        or a
        jr z,.copy
        ld e,a
        ld l,a
        ld h,d
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,de
        add hl,hl
        add hl,hl
        add hl,de
        add hl,de
        ld ixl,#40
        ld b,32
.f2     ld e,(ix+0)
        add hl,de
        ld (ix+0),l
        ld l,h
        ld h,d
        inc ix
        ld a,l
        or a
        jr z,.copy
        djnz .f2
        ld c,l
        jr .fold
.copy   ld a,ixh
        ld h,a
        ld l,#40
        ld de,(__fmr)
        ld bc,32
        ldir
__fedone:
        pop iy
        pop ix
        ret
__fmr:  dw 0
endif
ifused _snd_play                        ; int snd_play(int channel, const char *notes, int count)   queued
_snd_play:                              ;   (6 bytes a note, snd.h): how many went in
        ld hl,2
        add hl,sp
        ld c,(hl)
        inc hl
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld b,(hl)
        ex de,hl
        ld a,SND_PLAY
        SYS NR_SND
        jp __rbc
endif
ifused _snd_stop                        ; int snd_stop(int channels)   bits 0-2: dropped, silent
_snd_stop:
        ld a,SND_STOP
        jr __sndc
endif
ifused _snd_busy                        ; int snd_busy(int channel)   the notes it still has
_snd_busy:
        ld a,SND_BUSY
        jr __sndc
endif
ifused _snd_close                       ; int snd_close(void)   silence: the sound is free again
_snd_close:
        ld a,SND_CLOSE
        jr __sndc
endif
ifused __sndc
__sndc: ld hl,2
        add hl,sp
        ld c,(hl)
        SYS NR_SND
        jp __rbc
endif
ifused _gfx_wait                        ; int gfx_wait(void)   the next frame: 1 if the picture was lost (redraw)
_gfx_wait:
        ld a,GFX_WAIT
        SYS NR_GFX
        jp __rbc
endif
ifused _gfx_state                       ; int gfx_state(void)   0 shown, 1 the user is elsewhere, 2 not ours
_gfx_state:
        ld a,GFX_STATE
        SYS NR_GFX
        jp __rbc
endif
ifused _gfx_blit                        ; void gfx_blit(int at, const char *src, int w, int h)
_gfx_blit:
        call __gfx4
        jp GFX_BLIT
endif
ifused _gfx_blitm                       ; void gfx_blitm(int at, const char *src, int w, int h)   mask and
_gfx_blitm:                             ; picture byte by byte
        call __gfx4
        jp GFX_BLITM
endif
ifused _gfx_save                        ; void gfx_save(int at, char *to, int w, int h)   the screen to memory
_gfx_save:
        call __gfx4
        jp GFX_SAVE
endif
ifused _gfx_fill                        ; void gfx_fill(int at, int byte, int w, int h)
_gfx_fill:
        call __gfx4
        ld a,l
        jp GFX_FILL
endif
ifused _gfx_copy                        ; void gfx_copy(int at, int from, int w, int h)   screen to screen
_gfx_copy:
        call __gfx4
        jp GFX_COPY
endif
ifused __gfx4                           ; DE = the 1st argument, HL = the 2nd, B = the 3rd, C = the 4th
__gfx4: ld hl,4
        add hl,sp
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        push de
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld b,(hl)
        inc hl
        inc hl
        ld c,(hl)
        ex de,hl
        pop de
        ret
endif
ifused _kill                            ; int kill(int pid, int sig)
_kill:  call __a3
        ld c,l
        ld b,0
        SYS NR_KILL
        jp __r0
endif
;---- what the system is, for a program that tells (neofetch) -----------------------
ifused _sysinfo                         ; int sysinfo(int what, int which, char *buf)   what: the SI_ numbers
_sysinfo:
        call __a3                       ; A = what, HL = which, BC = the buffer
        ld e,l
        ld h,b
        ld l,c
        ld c,e
        SYS NR_SYSINFO
        jp __r0
endif
ifused _ioctl                           ; int ioctl(int fd, int request, int arg)   the TIOC numbers:
_ioctl: call __a3                       ; what the call leaves in A, or -1
        ld b,l
        SYS NR_IOCTL
        jp __ra
endif
ifused _netinfo                         ; int netinfo(char *buf)   52 bytes about the network
_netinfo:
        call __p2
        SYS NR_NETINFO
        jp __r0
endif
ifused _jiffies                         ; long jiffies(void)   fiftieths of a second since the system started
_jiffies:
        SYS NR_UPTIME
        ret
endif
ifused _uptime                          ; unsigned uptime(int *seconds)   minutes since the system started
_uptime:                                ; (the low 16 bits: 45 days), and the seconds beyond them
        SYS NR_UPTIME                   ; DE:HL = fiftieths of a second
        ld c,HZ
        call .div
        ld c,60
        call .div                       ; DE:HL = minutes, A = seconds
        ex de,hl
        ld hl,2
        add hl,sp
        ld c,(hl)
        inc hl
        ld b,(hl)
        ld (bc),a
        inc bc
        xor a
        ld (bc),a
        ex de,hl
        ret
.div    xor a                           ; DE:HL / C -> DE:HL, the rest in A (C below 128)
        ld b,32
.bit    add hl,hl
        rl e
        rl d
        rla
        cp c
        jr c,.next
        sub c
        inc l
.next   djnz .bit
        ret
endif
;---- the network (M4 Board): a socket is a descriptor for read, write and close ----
ifused _socket                          ; int socket(int type)   (SOCK_STREAM: TCP is what the board does)
_socket:
        call __a3
        SYS NR_SOCKET
        jp __ra
endif
ifused _bind                            ; int bind(int fd, int port)
_bind:  call __a3
        ex de,hl
        SYS NR_BIND
        jp __r0
endif
ifused _listen                          ; int listen(int fd)
_listen:
        call __a3
        SYS NR_LISTEN
        jp __r0
endif
ifused _accept                          ; int accept(int fd)   waits for a client. The socket that listened
_accept:                                ; becomes the connection: the same descriptor comes back
        call __a3
        SYS NR_ACCEPT
        jp __ra
endif
ifused _connect                         ; int connect(int fd, const char *address, int port)   (4 bytes: a.b.c.d)
_connect:
        call __a3
        ld d,b
        ld e,c
        SYS NR_CONNECT
        jp __r0
endif
ifused _socktimeout                     ; int socktimeout(int fd, unsigned ticks)   the longest that connect,
_socktimeout:                           ; accept and read wait on this socket: fiftieths of a second
        call __a3                       ; (1: not at all, 0: no limit). After it they fail with ETIMEDOUT.
        ld b,SIOCSTIMEO
        SYS NR_IOCTL
        jp __r0
endif
ifused _sockavail                       ; int sockavail(int fd)   the bytes of a socket that wait to be read
_sockavail:
        call __a3
        ld b,0
        SYS NR_IOCTL
        ret nc
        jp __err
endif
ifused _resolve                         ; int resolve(const char *name, char *address)   the 4 bytes of the
_resolve:                               ; address of a host, by its name (asked of the name server)
        call __p2
        SYS NR_RESOLVE
        jp __r0
endif
ifused _signal                          ; int signal(int sig, int ignore)   (1: ignore it, 0: as usual)
_signal:
        call __a3
        ld c,a
        ld b,l
        SYS NR_SIGNAL
        jp __r0
endif
ifused _sleep                           ; int sleep(int seconds)
_sleep: call __p2
        ld d,h
        ld e,l
        add hl,hl
        add hl,de
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,de                       ; * 25
        add hl,hl                       ; * 50: jiffies
        SYS NR_SLEEP
        jp __r0
endif
ifused _msleep                          ; int msleep(int milliseconds)   (steps of 20 ms)
_msleep:
        call __p2
        ld de,20
        call __div
        SYS NR_SLEEP
        jp __r0
endif
ifused _spawn                           ; int spawn(const char *path, const char *args)  -> pid
_spawn: call __p2
        ld bc,0
        SYS NR_SPAWN
        jp __ra
endif
ifused _spawnfd                         ; int spawnfd(const char *path, const char *args, const char *fds)
_spawnfd:                               ; fds: 4 bytes, what becomes descriptor 0, 1 and 2 of the program
        ld hl,2                         ; (255: closed), then 1 for a process group of its own
        add hl,sp
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        push de                         ; the path
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld c,(hl)
        inc hl
        ld b,(hl)
        pop hl
        SYS NR_SPAWN
        jp __ra
endif
ifused _vtctl                           ; int vtctl(int operation, int argument)   the consoles; 4: this process
_vtctl: call __a3                       ; lets go of its terminal
        ld b,l
        SYS NR_VT
        jp __ra
endif
ifused _exec                            ; int exec(const char *path, const char *args)
_exec:  call __p2
        SYS NR_EXEC
        jp __err
endif
ifused _wait                            ; int wait(int *status)  -> pid of a child that ended
_wait:  xor a
        ld b,a
        SYS NR_WAIT
        jp c,__err
        pop de
        pop hl
        push hl
        push de
        ld e,a
        ld a,h
        or l
        jr z,.nost
        ld (hl),c
        inc hl
        ld (hl),0
.nost   ld l,e
        ld h,0
        ret
endif
ifused _sync                            ; int sync(void)
_sync:  xor a
        SYS NR_SYNC
        jp __r0
endif
ifused _gettime                         ; int gettime(struct lc_time *t)
_gettime:
        call __p2
        SYS NR_TIME
        jp __r0
endif
ifused _isatty                          ; int isatty(int fd)
_isatty:
        call __a3
        ld b,TIOCGFLAGS
        SYS NR_IOCTL
        ld hl,0
        ret c
        inc l
        ret
endif
ifused _ttymode                         ; int ttymode(int fd, int flags)   (TL_ bits; COOKED is the usual)
_ttymode:
        call __a3
        ld c,l
        ld b,TIOCSFLAGS
        SYS NR_IOCTL
        jp __r0
endif
ifused _getcwd                          ; char *getcwd(char *buf, int size)   (size: 48 is enough)
_getcwd:
        pop bc
        pop de
        push de
        push bc
        push iy                         ; the kernel keeps the path in front of
        pop hl                          ; the program's private memory
        ld bc,UY_CWD
        add hl,bc
        push de
.copy   ld a,(hl)
        ld (de),a
        inc hl
        inc de
        or a
        jr nz,.copy
        pop hl
        ret
endif
ifused _strerror_r                      ; char *strerror_r(int err, char *buf, int size)   (size: 40 is enough)
_strerror_r:
        call __a3
        ld c,a
        push hl
        ld a,SI_STRERR
        SYS NR_SYSINFO
        pop hl
        ret
endif
ifused _opendir                         ; int opendir(const char *path)  -> fd
_opendir:
        call __p2
        ld b,O_RDONLY
        SYS NR_OPEN
        jp __ra
endif
ifused _readdir                         ; int readdir(int fd, char *name)  -> 1, or 0 at the end
_readdir:
        call __a3
        SYS NR_READDIR
        jp __ra
endif

;---- stdio ----------------------------------------------------------------------
ifused _putchar                         ; int putchar(int c)
_putchar:
        pop de
        pop hl
        push hl
        push de
        ld a,l
        push hl
        call __putc
        call __flush
        pop hl
        ret
endif
ifused _puts                            ; int puts(const char *s)     (adds the newline)
_puts:  pop de
        pop hl
        push hl
        push de
        call __pstr
        ld a,10
        call __putc
        call __flush
        ld hl,0
        ret
endif
ifused _getchar                         ; int getchar(void)           (-1 at the end of input)
_getchar:
        ld hl,0
        push hl
        add hl,sp                       ; one byte on the stack as the buffer
        xor a
        ld bc,1
        SYS NR_READ
        pop hl
        jr c,.eof
        ld a,b
        or c
        jr z,.eof
        ld h,0
        ret
.eof    ld hl,-1
        ret
endif
ifused _getline                         ; int getline(char *buf, int size)  -> length, -1 at the end
_getline:
        call __p2                       ; HL = buf, DE = size
        push hl
        ld b,d
        ld c,e
        dec bc
        xor a
        SYS NR_READ
        pop hl
        jr c,.eof
        ld a,b
        or c
        jr z,.eof
        push bc
        add hl,bc
        dec hl
        ld a,(hl)
        cp 10
        jr nz,.keep
        ld (hl),0
        pop hl
        dec hl
        ret
.keep   inc hl
        ld (hl),0
        pop hl
        ret
.eof    ld (hl),0
        ld hl,-1
        ret
endif
ifused _printf                          ; int printf(const char *fmt, ...)   %d %u %x %c %s %%
_printf:
        ld hl,2
        add hl,sp
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl                          ; DE = format, HL = the arguments
.loop   ld a,(de)
        inc de
        or a
        jr z,.end
        cp '%'
        jr z,.spec
.out    call __putc
        jr .loop
.spec   ld a,(de)
        inc de
        or a
        jr z,.end
        cp '%'
        jr z,.out
        ld c,(hl)
        inc hl
        ld b,(hl)
        inc hl
        push hl
        push de
        ld h,b
        ld l,c                          ; HL = the argument
        cp 'd'
        jr nz,.n1
        call __pint
        jr .next
.n1     cp 'u'
        jr nz,.n2
        call __puns
        jr .next
.n2     cp 'x'
        jr nz,.n3
        call __phex
        jr .next
.n3     cp 's'
        jr nz,.n4
        call __pstr
        jr .next
.n4     cp 'c'
        jr nz,.next
        ld a,l
        call __putc
.next   pop de
        pop hl
        jr .loop
.end    call __flush
        ld hl,0
        ret
endif

;---- strings ----------------------------------------------------------------------
ifused _strlen                          ; int strlen(const char *s)
_strlen:
        pop de
        pop hl
        push hl
        push de
        ld bc,0
.loop   ld a,(hl)
        or a
        jr z,.end
        inc hl
        inc bc
        jr .loop
.end    ld h,b
        ld l,c
        ret
endif
ifused _strcpy                          ; char *strcpy(char *to, const char *from)
_strcpy:
        call __p2
        push hl
        ex de,hl
.loop   ld a,(hl)
        ld (de),a
        inc hl
        inc de
        or a
        jr nz,.loop
        pop hl
        ret
endif
ifused _strcat                          ; char *strcat(char *to, const char *from)
_strcat:
        call __p2
        push hl
.end    ld a,(hl)
        or a
        jr z,.copy
        inc hl
        jr .end
.copy   ld a,(de)
        ld (hl),a
        inc hl
        inc de
        or a
        jr nz,.copy
        pop hl
        ret
endif
ifused _strcmp                          ; int strcmp(const char *a, const char *b)
_strcmp:
        call __p2
.loop   ld a,(de)
        cp (hl)
        jr nz,.diff
        or a
        jr z,.same
        inc hl
        inc de
        jr .loop
.same   ld hl,0
        ret
.diff   ld hl,1                         ; a > b
        ret c
        dec hl
        dec hl
        ret
endif
ifused _strchr                          ; char *strchr(const char *s, int c)
_strchr:
        call __p2
.loop   ld a,(hl)
        cp e
        ret z
        inc hl
        or a
        jr nz,.loop
        ld h,a
        ld l,a
        ret
endif
ifused _memcpy                          ; char *memcpy(char *to, const char *from, int n)
_memcpy:
        call __a3                       ; HL = from, BC = n
        ex de,hl
        pop af
        pop hl                          ; to
        push hl
        push af
        ld a,b
        or c
        ret z
        push hl
        ex de,hl
        ldir
        pop hl
        ret
endif
ifused _memmove                         ; char *memmove(char *to, const char *from, int n)   (they may overlap)
_memmove:
        call __a3                       ; HL = from, BC = n
        ex de,hl
        pop af
        pop hl                          ; to
        push hl
        push af
        ld a,b
        or c
        ret z
        push hl                         ; (the result)
        push hl
        or a
        sbc hl,de
        pop hl
        jr c,.down
        add hl,bc                       ; to is above from: the last byte first
        dec hl
        ex de,hl
        add hl,bc
        dec hl
        lddr
        pop hl
        ret
.down   ex de,hl
        ldir
        pop hl
        ret
endif
ifused _memcmp                          ; int memcmp(const char *a, const char *b, int n)
_memcmp:
        call __a3                       ; HL = b, BC = n
        ex de,hl
        pop af
        pop hl                          ; a
        push hl
        push af
.loop   ld a,b
        or c
        jr z,.same
        ld a,(de)
        cp (hl)
        jr nz,.diff
        inc hl
        inc de
        dec bc
        jr .loop
.same   ld hl,0
        ret
.diff   ld hl,1                         ; a > b
        ret c
        dec hl
        dec hl
        ret
endif
ifused _memset                          ; char *memset(char *to, int c, int n)
_memset:
        call __a3                       ; L = c, BC = n
        ld e,l
        pop af
        pop hl
        push hl
        push af
        push hl
.loop   ld a,b
        or c
        jr z,.end
        ld (hl),e
        inc hl
        dec bc
        jr .loop
.end    pop hl
        ret
endif
ifused _atoi                            ; int atoi(const char *s)
_atoi:  pop de
        pop hl
        push hl
        push de
.skip   ld a,(hl)
        cp ' '
        jr nz,.sign
        inc hl
        jr .skip
.sign   ld c,0
        cp '-'
        jr nz,.num
        inc c
        inc hl
.num    ld de,0
.digit  ld a,(hl)
        sub '0'
        cp 10
        jr nc,.end
        inc hl
        push hl
        ld h,d
        ld l,e
        add hl,hl
        add hl,hl
        add hl,de
        add hl,hl                       ; * 10
        ld e,a
        ld d,0
        add hl,de
        ex de,hl
        pop hl
        jr .digit
.end    ex de,hl
        ld a,c
        or a
        ret z
        jp __neg
endif
ifused _itoa                            ; char *itoa(int n, char *buf)
_itoa:  call __p2                       ; HL = n, DE = buf
        push de
        bit 7,h
        jr z,.pos
        call __neg
        ld a,'-'
        ld (de),a
        inc de
.pos    call __udec
        xor a
        ld (de),a
        pop hl
        ret
endif

;---- memory and the rest ----------------------------------------------------------
ifused _stackroom                       ; unsigned stackroom(void)   bytes the stack may still grow
_stackroom:                             ; (down to the heap, or to the data of a program in parts)
        ld hl,0
        add hl,sp
        ld de,(__brk)
        or a
        sbc hl,de
        ret nc
        ld hl,0
        ret
endif
ifused _malloc                          ; char *malloc(int n)    (0 when there is no room)
_malloc:
        pop de
        pop bc
        push bc
        push de
        ld hl,(__brk)
        push hl
        add hl,bc
        jr c,.none
        ex de,hl
        ld hl,-128                      ; keep clear of the stack
        add hl,sp
        or a
        sbc hl,de
        jr c,.none
        ld (__brk),de
        pop hl
        ret
.none   pop hl
        ld hl,0
        ret
endif
ifused _free                            ; void free(char *p)     (memory comes back when the program ends)
_free:  ret
endif
ifused _abs                             ; int abs(int n)
_abs:   pop de
        pop hl
        push hl
        push de
        bit 7,h
        ret z
        jp __neg
endif
ifused _rand                            ; int rand(void)         (0 to 32767)
_rand:  ld hl,(__seed)
        ld a,h
        rra
        ld a,l
        rra
        xor h
        ld h,a
        ld a,l
        rra
        ld a,h
        rra
        xor l
        ld l,a
        xor h
        ld h,a
        ld (__seed),hl
        res 7,h
        ret
endif
ifused _srand                           ; void srand(int seed)
_srand: pop de
        pop hl
        push hl
        push de
        ld a,h
        or l
        jr nz,.set
        inc l
.set    ld (__seed),hl
        ret
endif
ifused __seed
ifndef LX_PARTS                         ; (in several parts: with the data)
__seed: dw 12345
endif
endif

;---- what the functions above (and compiled code) share -----------------------------
ifused __a3                             ; A = argument 1 (low byte), HL = 2, BC = 3
__a3:   ld hl,4
        add hl,sp
        ld a,(hl)
        inc hl
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld c,(hl)
        inc hl
        ld b,(hl)
        ex de,hl
        ret
endif
ifused __p2                             ; HL = argument 1, DE = argument 2
__p2:   ld hl,4
        add hl,sp
        ld a,(hl)
        inc hl
        ld b,(hl)
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        ld h,b
        ld l,a
        ret
endif
ifused __rbc                            ; results of kernel calls
__rbc:  jr c,__err
        ld h,b
        ld l,c
        ret
endif
ifused __ra
__ra:   jr c,__err
        ld l,a
        ld h,0
        ret
endif
ifused __r0
__r0:   jr c,__err
        ld hl,0
        ret
endif
ifused __err
__err:  ld l,a
        ld h,0
        ld (_errno),hl
        ld hl,-1
        ret
endif
; the frame of a compiled function:  call __enter / dw -(bytes of locals)
; ... jp __leave. Arguments are at IX+4, locals below IX.
ifused __enter0                         ; (call __enter0: the same for a function without variables of its own,
__enter_too equ __enter                 ; two bytes less each. It is a second way into __enter.)
endif
ifused __enter
ifused __enter0
__enter0: pop de
        push ix
        ld ix,0
        add ix,sp
        ld hl,0
        jr __entr
endif
__enter: pop hl
        push ix
        ld ix,0
        add ix,sp
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ex de,hl
__entr: add hl,sp
ifused _stackguard                      ; (a program that asked for it: the frame must stay clear of the heap)
        ld bc,(__brk)
        or a
        sbc hl,bc
        jr c,__stkover
        ld a,h
        or a
        jr nz,.room
        ld a,l
        cp 96
        jr c,__stkover
.room   add hl,bc
endif
        ld sp,hl
        ex de,hl
        jp (hl)
ifused _stackguard
__stkover:                              ; what .NET says of a recursion without end, where it was
        ld sp,ix                        ; (DE: in the function that found no room), and the end
        ld hl,.text
        call __trace
        ld a,1
        SYS NR_EXIT
.text   db "Stack overflow.",10,0
endif
endif
ifused _stacktrace                      ; void stacktrace(void)   writes where the function that calls it is,
_stacktrace:                            ; and the functions that called that one: "   at 0:01a3 0:0057"
        pop de
        push de
        push ix
        ld hl,__tr_at+5                 ; (no message before it)
        call __trace
        pop ix
        ret
endif
ifused __trace
; __trace - the text HL, then the line "   at P:OOOO P:OOOO ..." on the error output: DE is an address in the
; function that stopped and IX its frame; then the return address of every frame that IX
; leads to, until main. P is the part of the program, OOOO the offset in it; the map that
; the compiler writes beside the program says which function and line that is
; (tools/where.py, or where on the CPC). A function without a frame of its own (lcc
; --no-map leaves it out where there are no arguments and no variables) is not seen. IX is lost. It writes through the buffer of
; cout (what the program wrote there goes out first), with __ofd 2 meanwhile. A program
; in several parts: a return address outside the window is ufar_ret of the kernel, and
; the far stack holds the real one and the caller's bank, which the part records
; (__prec, see tools/mklx.py) name.
__trace:
        push hl
        call __flush
        ld a,2
        ld (__ofd),a
        pop hl
        call __pstr
        ld hl,__tr_at
        call __pstr
ifdef LX_PARTS
        ld l,(iy+0)
        ld h,(iy+1)
        push hl                         ; [SP+2] the far stack: the calls between parts
endif
        ld hl,__trace
        ld bc,__trace-LX_ORG
        or a
        sbc hl,bc
        ld b,h                          ; B = the page where this part starts
ifdef LX_PARTS
        ld c,LX_PART
        ld a,16                         ; frames still to show
.loop   push af
        ld a,d
        and #C0
        cp #40
        jr z,.near
        ld hl,2                         ; a call from another part: the far stack says from where
        add hl,sp
        push hl
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a
        dec hl
        ld a,(hl)                       ; the caller's bank
        dec hl
        ld d,(hl)
        dec hl
        ld e,(hl)                       ; where it goes on
        ld b,h
        ld c,l
        pop hl
        ld (hl),c
        inc hl
        ld (hl),b
        ld bc,#000F                     ; C: the part (15: none has that bank), B: its page
        ld hl,__prec+2
        exx
        ld b,LX_NPARTS
        ld c,0
        exx
.find   inc hl                          ; (several parts may share a bank: the one that starts
        cp (hl)                         ; last at or below the address, in that bank)
        dec hl
        jr nz,.next
        push af
        ld a,(hl)
        cp b
        jr c,.no
        ld a,d
        cp (hl)
        jr c,.no
        ld b,(hl)
        exx
        ld a,c
        exx
        ld c,a
.no     pop af
.next   inc hl
        inc hl
        inc hl
        inc hl
        exx
        inc c
        dec b
        exx
        jr nz,.find
else
        ld c,16                         ; (one part: C counts the frames still to show)
.loop
endif
.near
ifdef LX_PARTS
        ld a,' '
        call __putc
        ld a,c
        add a,'0'
        call __putc
        ld a,':'
        call __putc
else
        ld hl,__tr_at+6                 ; " 0:" (one part)
        call __pstr
endif
        push bc
        ld a,d
        sub b
        ld c,1                          ; (all four digits)
        call __phex.byte
        ld a,e
        call __phex.byte
        pop bc
ifdef LX_PARTS
        pop af
        dec a                           ; one frame fewer to go
else
        dec c
endif
        jr z,.end
        ld l,(ix+0)
        ld h,(ix+1)
        ld e,(ix+2)
        ld d,(ix+3)
        push hl
        pop ix
ifdef LX_PARTS
        inc h                           ; (0: the frame of main, which the start-up code called: a
        dec h                           ; program starts with IX = 0, see proc_frame in k1/proc.asm)
        jr nz,.loop
        inc l
        dec l
        jr nz,.loop
else
        ld a,h
        or l
        jr nz,.loop
endif
.end
ifdef LX_PARTS
        pop hl
endif
        ld a,10
        call __putc
        call __flush
        ld a,1
        ld (__ofd),a
        ret
__tr_at db "   at",0," 0:",0
__tr_hex equ __phex                     ; (for "ifused __phex": __trace calls __phex.byte)
endif
ifused __pint                           ; print HL as a signed number
__pint: bit 7,h
        jr z,__puns
        call __neg
        ld a,'-'
        call __putc
endif
ifused __puns                           ; print HL as an unsigned number
__puns: ld de,__numbuf
        call __udec
        xor a
        ld (de),a
        ld hl,__numbuf
        jp __pstr
__numbuf:
        ds 7
endif
ifused __phex                           ; print HL in hexadecimal
__phex: ld c,0                          ; C = 0 until a digit has been printed
        ld a,h
        call .byte
        ld a,l
        push af
        rrca
        rrca
        rrca
        rrca
        call .nib
        pop af
        ld c,1                          ; the last digit always shows
        jr .nib
.byte   push af
        rrca
        rrca
        rrca
        rrca
        call .nib
        pop af
.nib    and 15
        jr nz,.show
        inc c
        dec c
        ret z
.show   ld c,1
        add a,'0'
        cp '9'+1
        jp c,__putc
        add a,39
        jp __putc
endif
ifused __pstr                           ; print the string HL
__pstr: ld a,(hl)
        or a
        ret z
        call __putc
        inc hl
        jr __pstr
endif
ifused __putc                           ; A to the output buffer (keeps BC, DE, HL)
__putc: push hl
        push de
        push af
        ld a,(__olen)
        cp 64
        call nc,__flush
        ld hl,__olen
        ld e,(hl)
        inc (hl)
        ld d,0
        ld hl,__obuf
        add hl,de
        pop af
        ld (hl),a
        pop de
        pop hl
        ret
endif
ifused __flush                          ; write the output buffer out (keeps BC, DE, HL)
__flush:
        push bc
        push de
        push hl
        ld a,(__olen)
        or a
        jr z,.none
        ld c,a
        ld b,0
        xor a
        ld (__olen),a
        ld hl,__obuf
        ld a,(__ofd)                    ; (1; __trace makes it 2 for a while)
        SYS NR_WRITE
.none   pop hl
        pop de
        pop bc
        ret
ifndef LX_PARTS
__olen: db 0
__ofd:  db 1
__obuf: ds 64
endif
endif
ifused __jphl                           ; call the function whose address is in HL
__jphl: jp (hl)
endif
ifused __udec                           ; HL as decimal digits at DE (DE -> behind them)
__udec: ld bc,-10000
        ld a,1                          ; no digit written yet
        call .digit
        ld bc,-1000
        call .digit
        ld bc,-100
        call .digit
        ld bc,-10
        call .digit
        ld a,l
        add a,'0'
        ld (de),a
        inc de
        ret
.digit  push af
        ld a,'0'-1
.sub    inc a
        add hl,bc
        jr c,.sub
        sbc hl,bc
        ld c,a
        pop af
        or a
        jr z,.put                       ; a digit came before: zeros count
        ld a,c
        cp '0'
        ld a,1
        ret z
.put    ld a,c
        ld (de),a
        inc de
        xor a
        ret
endif
ifused _stackguard                      ; void stackguard(void)   from now on a function that has no room
_stackguard:                            ; for its variables ends the program (the check itself is in __enter)
        ret
endif
ifused _setbrk                          ; void setbrk(char *p)   where the program's own heap ends now:
_setbrk: pop de                         ; malloc goes on from there, and the stack may come down to it
        pop hl
        push hl
        push de
        ld (__brk),hl
        ret
endif
ifused _div64                           ; void div64(unsigned *a, unsigned *b, unsigned *r)   numbers of 64 bits,
_div64: push ix                         ; the lowest byte first: a becomes a / b and r gets a % b; b is not 0.
        ld ix,0                         ; (lcc has no such type: the C# runtime keeps its long in two longs)
        add ix,sp                       ; (ix+4) a, (ix+6) b, (ix+8) r
        ld bc,64
        push bc                         ; (ix-2): the bits of a that are still to go
        ld l,(ix+8)
        ld h,(ix+9)
        xor a
        ld b,8
.zero   ld (hl),a                       ; r = 0
        inc hl
        djnz .zero
.byte   ld l,(ix+4)                     ; while the top byte of a is 0, a goes up a whole byte at once
        ld h,(ix+5)
        ld bc,7
        add hl,bc
        ld a,(hl)
        or a
        jr nz,.bit
        ld d,h
        ld e,l
        dec hl
        lddr                            ; a[7..1] = a[6..0]
        ld (de),a                       ; a[0] = 0
        ld a,(ix-2)
        sub 8
        ld (ix-2),a
        jr nz,.byte
        jr .done                        ; (a was 0)
.bit    ld l,(ix+4)                     ; a goes up one bit, and its top bit into r
        ld h,(ix+5)
        or a
        ld b,8
.sa     rl (hl)
        inc hl
        djnz .sa
        ld l,(ix+8)
        ld h,(ix+9)
        ld b,8
.sr     rl (hl)
        inc hl
        djnz .sr
        jr c,.take                      ; (r has 65 bits now: more than b for sure)
        ld l,(ix+8)
        ld h,(ix+9)
        ld e,(ix+6)
        ld d,(ix+7)
        ld b,8
.cmp    ld a,(de)                       ; r - b, only for its borrow
        ld c,a
        ld a,(hl)
        sbc a,c
        inc hl
        inc de
        djnz .cmp
        jr c,.next                      ; r < b: a 0 in the quotient
.take   ld l,(ix+8)                     ; r -= b, and a 1 in the quotient, which grows at the low end of a
        ld h,(ix+9)
        ld e,(ix+6)
        ld d,(ix+7)
        or a
        ld b,8
.sub    ld a,(de)
        ld c,a
        ld a,(hl)
        sbc a,c
        ld (hl),a
        inc hl
        inc de
        djnz .sub
        ld l,(ix+4)
        ld h,(ix+5)
        set 0,(hl)
.next   dec (ix-2)
        jr nz,.bit
.done   pop bc
        pop ix
        ret
endif
ifused _setjmp                          ; int setjmp(unsigned *b)   remember where the program is, in four
_setjmp: pop bc                         ; words at b: 0 now, and once more, with another value, when
        pop hl                          ; longjmp(b, value) is called further down the stack
        push hl
        ex de,hl
        ld hl,0
        add hl,sp                       ; the stack as the caller has it after this call
        ex de,hl
        ld (hl),e
        inc hl
        ld (hl),d
        inc hl
        push ix
        pop de
        ld (hl),e
        inc hl
        ld (hl),d
        inc hl
        ld (hl),c
        inc hl
        ld (hl),b
ifdef LX_PARTS                          ; (a program in several parts: how deep its calls between parts are)
        inc hl
        ld a,(iy+0)
        ld (hl),a
        inc hl
        ld a,(iy+1)
        ld (hl),a
endif
        push bc
        ld hl,0
        ret
endif
ifused _longjmp                         ; void longjmp(unsigned *b, int value)   back to where setjmp(b) was
_longjmp: pop bc                        ; called, which now gives value (1 to 255; 1 if it is 0)
        pop hl
        pop de
        ld a,e
        or a
        jr nz,.go
        inc a
.go     ld e,(hl)
        inc hl
        ld d,(hl)                       ; DE: the stack
        inc hl
        ld c,(hl)
        inc hl
        ld b,(hl)
        inc hl
        push bc
        pop ix
        ld c,(hl)
        inc hl
        ld b,(hl)                       ; BC: where setjmp was called from
ifdef LX_PARTS
        inc hl
        push de
        ld e,(hl)
        inc hl
        ld d,(hl)                       ; DE: how deep the calls between parts were
        pop hl
        ld sp,hl
        ld l,a
        ld h,0
        rst #28                         ; the kernel puts the right part in the window and goes there
else
        ex de,hl
        ld sp,hl
        ld l,a
        ld h,0
        push bc
        ret
endif
endif
ifused __leave
__leave: ld sp,ix
        pop ix
        ret
endif
; The same for a function that takes its own arguments off the stack, which is what a compiled function
; does (its callers are many, and each saves the bytes): 1 to 4 words of them, or A words. HL and DE,
; the result, stay as they are; BC and AF do not.
ifused __leave1
__leave1: ld sp,ix
        pop ix
        pop bc
        pop af
        push bc
        ret
endif
ifused __leave2
__leave2: ld sp,ix
        pop ix
        pop bc
        pop af
        pop af
        push bc
        ret
endif
ifused __leave3
__leave3: ld sp,ix
        pop ix
        pop bc
        pop af
        pop af
        pop af
        push bc
        ret
endif
ifused __leave4
__leave4: ld sp,ix
        pop ix
        pop bc
        pop af
        pop af
        pop af
        pop af
        push bc
        ret
endif
ifused __leaven
__leaven: ld sp,ix
        pop ix
        pop bc
.word   inc sp
        inc sp
        dec a
        jr nz,.word
        push bc
        ret
endif
ifused __rev                            ; turn the B words on top of the stack round (B >= 2)
__rev:  ld hl,2
        add hl,sp
        ld d,h
        ld e,l                          ; DE -> the top word
        ld a,b
        dec a
        add a,a
        ld c,a
        ld a,b
        ld b,0
        add hl,bc                       ; HL -> the deepest one
        srl a
        ld b,a                          ; swaps to do
.swap   ld a,(de)
        ld c,(hl)
        ld (hl),a
        ld a,c
        ld (de),a
        inc de
        inc hl
        ld a,(de)
        ld c,(hl)
        ld (hl),a
        ld a,c
        ld (de),a
        inc de
        dec hl
        dec hl
        dec hl
        djnz .swap
        ret
endif
; comparisons of compiled code: HL = left, DE = right -> HL = 1 or 0, and the
; Z flag says the same (Z with 0), so a jump can follow at once
ifused __gt
__gt:   ex de,hl
        jp __lt
endif
ifused __le
__le:   ex de,hl
        jp __ge
endif
ifused __lt                             ; signed: turn the sign bits round
__lt:   ld a,h
        xor #80
        ld h,a
        ld a,d
        xor #80
        ld d,a
        jp __ult
endif
ifused __ge
__ge:   ld a,h
        xor #80
        ld h,a
        ld a,d
        xor #80
        ld d,a
        jp __uge
endif
ifused __ugt
__ugt:  ex de,hl
        jp __ult
endif
ifused __ule
__ule:  ex de,hl
        jp __uge
endif
ifused __ult
__ult:  or a
        sbc hl,de
        ld hl,0
        adc hl,hl                       ; the carry: 1 with NZ, 0 with Z
        ret
endif
ifused __uge
__uge:  or a
        sbc hl,de
        ccf
        ld hl,0
        adc hl,hl
        ret
endif
ifused __eq
__eq:   or a
        sbc hl,de
        ld hl,0
        jr nz,.no
        inc l
        ret
.no     xor a
        ret
endif
ifused __ne
__ne:   or a
        sbc hl,de
        ld hl,0
        ret z
        inc l
        ret
endif
ifused __not                            ; HL = !HL
__not:  ld a,h
        or l
        ld hl,0
        jr nz,.no
        inc l
        ret
.no     xor a
        ret
endif
ifused __shl                            ; HL = HL << DE
__shl:  ld b,e
        inc b
        jr .test
.loop   add hl,hl
.test   djnz .loop
        ret
endif
ifused __shr                            ; HL = HL >> DE, unsigned
__shr:  ld b,e
        inc b
        jr .test
.loop   srl h
        rr l
.test   djnz .loop
        ret
endif
ifused __sar                            ; HL = HL >> DE, signed
__sar:  ld b,e
        inc b
        jr .test
.loop   sra h
        rr l
.test   djnz .loop
        ret
endif
ifused __mul                            ; HL = HL * DE
__mul:  ld b,h
        ld c,l
        ld hl,0
        ld a,16
.loop   add hl,hl
        ex de,hl
        add hl,hl
        ex de,hl
        jr nc,.skip
        add hl,bc
.skip   dec a
        jr nz,.loop
        ret
endif
ifused __sdiv                           ; HL = HL / DE, DE = the remainder (signed)
__sdiv: ld a,h
        xor d
        push af                         ; sign of the quotient
        ld a,h
        push af                         ; sign of the remainder
        bit 7,h
        call nz,__neg
        ex de,hl
        bit 7,h
        call nz,__neg
        ex de,hl
        call __div
        pop af
        rla
        jr nc,.rem
        ex de,hl
        call __neg
        ex de,hl
.rem    pop af
        rla
        ret nc
        jp __neg
endif
ifused __neg                            ; HL = -HL
__neg:  xor a
        sub l
        ld l,a
        sbc a,a
        sub h
        ld h,a
        ret
endif
ifused __div                            ; HL = HL / DE, DE = the remainder (unsigned)
__div:  ld a,d
        or e
        jr nz,.go
        ld hl,-1
        ret
.go     ld b,h
        ld c,l
        ld hl,0
        ld a,16
.loop   sla c
        rl b
        adc hl,hl
        sbc hl,de
        jr nc,.one
        add hl,de
        jr .next
.one    inc c
.next   dec a
        jr nz,.loop
        ex de,hl                        ; DE = remainder
        ld h,b
        ld l,c
        ret
endif
