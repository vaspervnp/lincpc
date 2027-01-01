;=============================================================================
; LinCPC SDK - the C library: kernel calls, stdio, strings, memory
;
; Included last (see crt0.asm). Every function sits in an "ifused" block, so
; a program carries only what it calls. Declarations for C and C++ are in
; sdk/include/*.h.
;
; A kernel call that fails returns -1 and leaves the error number in errno.
;=============================================================================

; LX_V: what the variables that lie in the code start as. 0; tools/mklx.py assembles a program
; that may be started again from its code in memory (--keep) once more with 255 to find them.
ifndef LX_V
LX_V equ 0
endif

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
        ds 16,LX_V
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
        jp c,__r0
        ld hl,-10                       ; the presses of the console's typing: not
        add hl,sp                       ; the program's (gfx_press)
        ld sp,hl
        ld a,GFX_PRESS
        SYS NR_GFX
        ld hl,10
        add hl,sp
        ld sp,hl
        xor a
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
ifused _gfx_press                       ; int gfx_press(char *keys)   10 bytes: the keys that went down since
_gfx_press:                             ;   the last call
        ld a,GFX_PRESS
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
_fe_mula:                                ;   (sdk/crypto/x25519.h; fe_init finds the pages first)
        push ix
        push iy
        ld hl,6
        add hl,sp
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld (__fmr),de
        ld e,(hl)
        inc hl
        ld d,(hl)                       ; DE = a
        inc hl
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a                          ; HL = b
        ld iyl,0
        jp __femul
endif
ifused _fe_sqra                          ; void fe_sqra(unsigned *r, unsigned *a)   r = a * a mod 2^255-19
_fe_sqra:                                ;   (the same work as a product: b is a)
        push ix
        push iy
        ld hl,6
        add hl,sp
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld (__fmr),de
        ld e,(hl)
        inc hl
        ld d,(hl)                       ; DE = a
        ld h,d
        ld l,e                          ; HL = b = a
        ld iyl,0
        jp __femul
endif
ifused _fe_mulxa                         ; void fe_mulxa(unsigned *r, unsigned *a)   r = a * b, b the one of
_fe_mulxa:                               ;   the last _fe_mula or _fe_sqra: its multiples are still there
        push ix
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
        ld l,a                          ; HL = a
        ld iyl,0
        jp __femx
endif
ifused _fe_mulwa                         ; void fe_mulwa(unsigned char *r, unsigned char *a, unsigned char *b)
_fe_mulwa:                               ;   r = a * b, all 64 bytes of it (for Ed25519's numbers mod L)
        push ix
        push iy
        ld hl,6
        add hl,sp
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld (__fmr),de
        ld e,(hl)
        inc hl
        ld d,(hl)                       ; DE = a
        inc hl
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a                          ; HL = b
        ld iyl,1                        ; (IYL: the whole product, not mod p)
        jp __femul
endif
ifused __femul                          ; r = a * b (DE = a, HL = b, __fmr = r) by the multiples of b
__femul:                                ;   (plan item 211): M_v = v * b for v = 1..15 (33 bytes each,
        push de                         ;   at page Q + v/4, offset 64 (v mod 4), Q = _fe_qpage), then
        ld a,(_fe_qpage)                ;   the product is the sum of M_v at byte i, for the digits v of
        ld d,a                          ;   a (a nibble each): its high nibbles first, the sum times
        ld e,#40                        ;   16, then its low ones. A byte of a is two additions of 33
        ld bc,32                        ;   bytes; t (65 bytes) at W:40, W = Q + 4, a copy of a at W:E0
        ldir                            ; M_1 = b
        xor a
        ld (de),a                       ; (its byte 32)
        ld a,(_fe_qpage)                ; M_v = M_(v-1) + M_1 for v = 2..15
        ld h,a
        ld d,a
        ld b,a
        ld e,#40                        ; DE = M_1, the one before
        ld c,#80                        ; BC = M_2
.mv     ld l,#40                        ; HL = M_1
        or a
        repeat 33
        ld a,(de)
        adc a,(hl)
        ld (bc),a
        inc e
        inc l
        inc c
        rend
        ld a,c
        sub 33
        ld e,a
        ld d,b                          ; DE = the one just made
        add a,64
        ld c,a
        jr nc,.mv1
        inc b                           ; BC = the next
.mv1    ld a,(_fe_qpage)
        add a,4
        cp b
        jp nz,.mv
        pop hl                          ; a
__femx: ld a,(_fe_qpage)                ; HL = a: the product of a and the multiples there
        add a,4
        ld d,a
        ld e,#E0
        ld bc,32
        ldir                            ; a to W:E0 (r may be a: it is written at the end)
        dec d
        ld h,d                          ; how many bytes of a count: those above its last byte that
        ld l,#FF                        ; is not 0 make no additions (a24 = 121665 has 3)
        ld b,32
.len    ld a,(hl)
        or a
        jr nz,.some
        dec l
        djnz .len
        ld hl,(__fmr)                   ; a = 0
        ld b,32
        ld a,iyl
        or a
        jr z,.z32
        ld b,64
.z32    xor a
.zero   ld (hl),a
        inc hl
        djnz .zero
        jp __fedone
.some   inc l
        ld a,l
        ld ixl,a                        ; where a ends (W:E0 + its length)
        ld a,h
        ld ixh,a                        ; H = IXH = W
        sub 4
        ld b,a                          ; B = Q
        ld l,#40                        ; t = 0
        xor a
        ld c,13
.clr    repeat 5
        ld (hl),a
        inc l
        rend
        dec c
        jr nz,.clr
        ld c,#E0                        ; C: the byte of a (W:E0 + i), t + i is W:40 + i
.hi     ld l,c                          ; the high nibbles: t += M_v at byte i
        ld a,(hl)
        and #F0
        jp z,.hi0
        rlca
        rlca                            ; (v mod 4) * 64 + v / 4
        ld d,a
        and #C0
        ld e,a
        xor d
        add a,b
        ld d,a                          ; DE = M_v
        ld a,c
        xor #A0
        ld l,a                          ; HL = t + i
        ld a,(de)
        add a,(hl)
        ld (hl),a
        inc e
        inc l
        repeat 32
        ld a,(de)
        adc a,(hl)
        ld (hl),a
        inc e
        inc l
        rend
        ld a,0
        adc a,a
        ld (hl),a                       ; t[i + 33] = the carry (nothing wrote it before)
.hi0    inc c
        ld a,c
        cp ixl
        jp nz,.hi
        ld l,#40                        ; t * 16 (it is below 2^508: 64 bytes)
        xor a
        repeat 64
        rld
        inc l
        rend
        ld c,#E0
.lo     ld l,c                          ; the low nibbles: t += M_v at byte i
        ld a,(hl)
        and #0F
        jp z,.lo0
        rrca
        rrca
        ld d,a
        and #C0
        ld e,a
        xor d
        add a,b
        ld d,a
        ld a,c
        xor #A0
        ld l,a
        ld a,(de)
        add a,(hl)
        ld (hl),a
        inc e
        inc l
        repeat 32
        ld a,(de)
        adc a,(hl)
        ld (hl),a
        inc e
        inc l
        rend
        jr nc,.lo0
.cy     inc (hl)                        ; the carry on (the product is below 2^512: it stops in t)
        jr nz,.lo0
        inc l
        jr .cy
.lo0    inc c
        ld a,c
        cp ixl
        jp nz,.lo
        ld a,iyl
        or a
        jr z,__fered
        ld a,ixh                        ; the whole product (fe_mulwa)
        ld h,a
        ld l,#40
        ld de,(__fmr)
        ld bc,64
        ldir
        jp __fedone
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
__fmr:  ds 2,LX_V
endif
ifused _lang_sys                        ; int lang_sys(int op, const void *p, int de, int bc)
_lang_sys:                              ;   system call 60, the language module (unistd.h): HL, or -1
        ld hl,2
        add hl,sp
        ld a,(hl)
        inc hl
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        push de
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld c,(hl)
        inc hl
        ld b,(hl)
        pop hl
        SYS NR_LANG
        jp c,__err
        ret
endif
ifused _romread                         ; int romread(int slot, unsigned addr, void *buf, int n)
_romread:                               ;   n (1-128) bytes of upper ROM slot at addr (#C000-#FFFF): n, or -1
        ld hl,2
        add hl,sp
        ld a,(hl)
        inc hl
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        push de
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld c,(hl)
        pop hl
        SYS NR_ROMREAD
        jp c,__err
        ret
endif
ifused _desk_sys                        ; int desk_sys(int op, const void *p, int de, int bc)
_desk_sys:                              ;   system call 61, the desktop's module (desk.h): HL, or -1
        ld hl,2
        add hl,sp
        ld a,(hl)
        inc hl
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        push de
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld c,(hl)
        inc hl
        ld b,(hl)
        pop hl
        SYS NR_DESK
        jp c,__err
        ret
endif
ifused _waitpid                         ; int waitpid(int pid, int flags)   the child pid ended: pid; WNOHANG
_waitpid:                               ;   and it still runs: 0; -1
        ld hl,2
        add hl,sp
        ld a,(hl)
        inc hl
        inc hl
        ld b,(hl)
        SYS NR_WAIT
        jp __ra
endif
ifused _ptyopen                         ; int ptyopen(void)   a remote terminal, the caller's (WM 8): its
_ptyopen:                               ;   number n, for /dev/ptsn, or -1
        ld a,8
        SYS NR_WM
        jp __ra
endif
ifused _ptyclose                        ; int ptyclose(int n)   hang it up: it is free again (WM 1)
_ptyclose:
        ld hl,2
        add hl,sp
        ld b,(hl)
        ld a,1
        SYS NR_WM
        jp __r0
endif
ifused _ptyread                         ; int ptyread(int fd, char *buf, int n)   what programs wrote to
_ptyread:                               ;   the terminal fd (n up to 255): the bytes, 0 none, -1
        call __a3
        ld b,TIOCRDOUT
        SYS NR_IOCTL
        jp __ra
endif
ifused _desk_call                       ; int desk_call(int address, ...)   a routine in memory (the desktop's
_desk_call:                             ;   copying routines): it finds the arguments after the address
        ld hl,2
        add hl,sp
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a
        jp (hl)
endif
ifused _gfx_mouse                       ; int gfx_mouse(int *m)   m[0] counts across (+ right), m[1] up,
_gfx_mouse:                             ;   m[2] the buttons, since the last call
        ld a,GFX_MOUSE
        SYS NR_GFX
        jp c,__err
        push hl
        ld hl,4
        add hl,sp
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a
        pop af                          ; (the counts across, AF as a register pair)
        push bc
        push af
        pop bc
        ld (hl),c
        inc hl
        ld (hl),b
        inc hl
        ld (hl),e
        inc hl
        ld (hl),d
        inc hl
        pop bc
        ld (hl),c
        inc hl
        ld (hl),b
        ld hl,0
        ret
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
ifused _setnice                         ; int setnice(int pid, int value)   value -20 (first) to 19 (last):
_setnice:                               ; a process's priority (0: this one); only root raises one
        call __a3
        ld c,a
        ld a,l
        add a,20
        ld b,a
        ld a,c
        SYS NR_NICE
        jp __r0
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
ifdef LX_CMP1                           ; (cc's library, in every program it builds, and the two programs
.loop   ld a,b                          ; of the base system that have it: 11 bytes less, 19 microseconds
        or c                            ; a byte)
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
else
; 11.5 microseconds a byte (plan item 213): CPI compares, moves HL on and counts BC down in one,
; and the count is asked for once in two bytes. An odd n begins at the second of the two. CPI
; leaves the carry as it was, so a byte that differs is compared again for it
        ld a,b
        or c
        jr z,.same                      ; (no bytes)
        bit 0,c
        jr nz,.odd
.loop   ld a,(de)
        cpi                             ; b's byte with a's, HL on, BC down
        jr nz,.diff
        inc de
.odd    ld a,(de)
        cpi
        jr nz,.diff
        inc de
        jp pe,.loop                     ; (P/V: BC is not 0)
.same   ld h,b                          ; (BC = 0)
        ld l,c
        ret
.diff   dec hl
        cp (hl)
        ld hl,1                         ; a > b
endif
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
ifdef CC_LIB                            ; (cc's library, in every program it builds: 6 bytes less)
.loop   ld a,b
        or c
        jr z,.end
        ld (hl),e
        inc hl
        dec bc
        jr .loop
else
        ld a,b                          ; the first byte, then ldir copies it on (21 T-states a
        or c                            ; byte, not 46: the desktop fills its band with this)
        jr z,.end
        ld (hl),e
        dec bc
        ld a,b
        or c
        jr z,.end
        ld d,h
        ld e,l
        inc de
        ldir
endif
.end    pop hl
        ret
endif
ifused _memchr                          ; char *memchr(const char *s, int c, int n)
_memchr:
        call __a3                       ; L = c, BC = n
        ld a,b
        or c
        jr z,.no
        ld a,l
        pop de                          ; (the way back)
        pop hl                          ; s
        push hl
        push de
        cpir                            ; (21 cycles a byte)
        jr nz,.no
        dec hl
        ret
.no     ld hl,0
        ret
endif
ifused _bytes_down                      ; void bytes_down(char *p, int n): every byte of the n that is not 0
_bytes_down:                            ; one less (a game's waits counted down at once)
        call __p2                       ; HL = p, DE = n
.l      ld a,d
        or e
        ret z
        ld a,(hl)
        or a
        jr z,.n
        dec (hl)
.n      inc hl
        dec de
        jr .l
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
ifdef LX_NOTRACE                        ; (without where: cpk, whose ROMs have no room for it)
        call __pstr
        call __flush
else
        call __trace
endif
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
        ds 7,LX_V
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
__olen: ds 1,LX_V
__ofd:  db 1
__obuf: ds 64,LX_V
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
ifdef LX_PARTS
ifused _rerun                           ; void rerun(const char *args)   the program again from its start, with
_rerun: pop bc                          ; these arguments (120 characters) and its data as a new program has
        pop de                          ; them, without being loaded again: it keeps its descriptors and its
        ld hl,(__sp0)                   ; pid, and does not come back. (A program that another one starts
        ld c,(hl)                       ; over and over: Mail's window and mail, plan item 145.) lcc only, and
        inc hl                          ; programs of several parts only. The arguments are copied to where
        ld b,(hl)                       ; the stack began before anything of the old program goes; below
        dec hl                          ; them the return to the kernel again; then part 0 from its start
        ld sp,hl                        ; (crt0.asm) through its part record.
        ld hl,-128
        add hl,sp
        ld sp,hl
        push bc
        push hl
        ld b,127
.copy   ld a,(de)
        ld (hl),a
        or a
        jr z,.end
        inc de
        inc hl
        djnz .copy
        ld (hl),0
.end    pop hl
        ld bc,#A55A                     ; (crt0.asm knows the second start by this and by IX)
        push bc
        ld ix,130
        jp __prec
endif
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
__mul:
ifndef CC_LIB                           ; (cc's library is whole in every program: the short one)
        ld a,d                          ; One of the two under 256 (an index times a size, a line
        or a                            ; times a width: nearly every product): only its bits, and
        jr z,.small                     ; no more turns once they are done. 16 turns took 1000
        ld a,h                          ; T-states; 80 * 7 takes 250 (plan item 132).
        or a
        jr nz,.big
        ex de,hl
.small  ld a,e
        ld b,h
        ld c,l
        ld hl,0
.bit    srl a
        jr nc,.none
        add hl,bc
.none   ret z
        sla c
        rl b
        jr .bit
.big
endif
        ld b,h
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
.go
ifndef CC_LIB
        ld a,h                          ; both under 256 (a line by a row's height, a column by a
        or d                            ; width): 8 turns of bytes, 400 T-states instead of 1200
        jr nz,.wide
        ld b,8
.b8     sla l
        rla
        jr c,.sub                       ; (nine bits: more than any divisor here)
        cp e
        jr c,.b9
.sub    sub e
        inc l
.b9     djnz .b8
        ld e,a                          ; DE = remainder (D is 0)
        ret
.wide
endif
        ld b,h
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

; ---- the elements of C# arrays (sdk/cs/csrt.cpp, lcc.py: #pragma element) ----
; BC = the array (the word in front of it is its Length), DEHL = the index, a long.
; HL = the address of the element; AF, BC and DE are lost. An index that is not in
; the array, or no array at all: cs_range(array), which does not come back.
; __csch gives the character itself in HL (s[i] of a string).
__csneed = 0
ifused __cse1
__csneed = 1
__cse1: call __csei
        add hl,bc
        ret
endif
ifused __cse2
__csneed = 1
__cse2: call __csei
        add hl,hl
        add hl,bc
        ret
endif
ifused __cse4
__csneed = 1
__cse4: call __csei
        add hl,hl
        add hl,hl
        add hl,bc
        ret
endif
ifused __cse8
__csneed = 1
__cse8: call __csei
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,bc
        ret
endif
ifused __csch
__csneed = 1
__csch: call __csei
        add hl,bc
        ld l,(hl)
        ld h,0
        ret
endif
if __csneed
__csei: ld a,d                          ; 0 <= index < 65536
        or e
        jr nz,__csex
        ld a,b                          ; an array
        or c
        jr z,__csex
        dec bc
        ld a,(bc)                       ; index < Length: the high bytes
        dec bc
        cp h
        jr c,__csex2
        jr nz,__cseok
        ld a,(bc)                       ; the low bytes
        cp l
        jr c,__csex2
        jr z,__csex2
__cseok:
        inc bc
        inc bc
        ret
__csex2:
        inc bc
        inc bc
__csex: push bc
        call _cs_range
endif
ifused __csladd                         ; list.Add of a C# List (csrt.cpp: cs_ladd): HL = the list ->
__csladd:                               ; HL = the address of its new last element. Where there is room,
        ld e,l                          ; here; else cs_ladd makes some.
        ld d,h                          ; DE = the list
        inc hl                          ; (behind the table of virtual functions)
        inc hl
        ld c,(hl)
        inc hl
        ld b,(hl)                       ; BC = items
        inc hl
        ld a,b
        or c
        jr z,.slow
        push hl                         ; -> count
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a                          ; HL = count
        dec bc
        ld a,(bc)                       ; the room there is: the word in front of items
        cp h
        jr nz,.room
        dec bc
        ld a,(bc)
        cp l
        jr z,.full
        inc bc
.room   inc bc                          ; BC = items
        ex (sp),hl                      ; HL -> count, the count on the stack
        inc (hl)
        jr nz,.c
        inc hl
        inc (hl)
        dec hl
.c      inc hl
        inc hl
        ld a,(hl)                       ; shift: elements of 1 << shift bytes
        pop hl
        or a
        jr z,.s0
.s1     add hl,hl
        dec a
        jr nz,.s1
.s0     add hl,bc
        ret
.full   pop hl
.slow   push de
        call _cs_ladd                   ; (it takes its argument off the stack itself)
        ret
endif
ifused __cslat                          ; list[i] of a C# List (csrt.cpp: cs_List): BC = the list,
__cslat: ld a,d                         ; DEHL = i; HL = the address of the element
        or e
        jr nz,__cslx
        push hl
        ld h,b
        ld l,c
        inc hl                          ; (behind the table of virtual functions)
        inc hl
        ld e,(hl)
        inc hl
        ld d,(hl)                       ; DE = items
        inc hl
        ld c,(hl)
        inc hl
        ld b,(hl)                       ; BC = count
        inc hl
        ld a,(hl)                       ; A = shift: elements of 1 << shift bytes
        pop hl
        push af
        ld a,l
        sub c
        ld a,h
        sbc a,b
        jr nc,__cslx1                   ; i < count
        pop af
        or a
        jr z,__csl0
__csl1: add hl,hl
        dec a
        jr nz,__csl1
__csl0: add hl,de
        ret
__cslx1:
        pop af
__cslx: jp _cs_argrange
endif

; ---- SHA-256 (sdk/crypto/sha256.h, with SHA_ASM) ---------------------------
; BCDE is a 32-bit word, E its low byte: ROR1Q and ROL1Q turn it by one bit. A turn
; by 8, 16 or 24 costs nothing: the bytes are taken in another order.
macro ROR1Q
        ld a,e
        rrca
        rr b
        rr c
        rr d
        rr e
mend
macro ROL1Q
        ld a,b
        rlca
        rl e
        rl d
        rl c
        rl b
mend

ifused _sha256_blka                     ; void sha256_blka(unsigned long *h, unsigned char *p, unsigned char *work)
_sha256_blka:                           ;   one block (64 bytes at p) into the state h; work: 544 bytes, the
        push ix                         ;   schedule W[0..63], then V[72]: the working variables, a at V[k],
        push iy                         ;   b at V[k+1] ... h at V[k+7], k from 64 down to 0, one less each
        ld hl,6                         ;   round: a round writes the new a and adds to d, and the others
        add hl,sp                       ;   move by themselves
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld (__s2h),de
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        push de                         ; p
        ld e,(hl)
        inc hl
        ld d,(hl)
        ld (__s2w),de
        pop hl
        ld b,16                         ; W[0..15]: the block's words, big endian
.load   inc hl
        inc hl
        inc hl
        ld a,(hl)
        ld (de),a
        inc de
        dec hl
        ld a,(hl)
        ld (de),a
        inc de
        dec hl
        ld a,(hl)
        ld (de),a
        inc de
        dec hl
        ld a,(hl)
        ld (de),a
        inc de
        inc hl
        inc hl
        inc hl
        inc hl
        djnz .load
        push de
        pop ix                          ; IX = W[i], i = 16..63
        ld a,48
.sched  ld (__s2n),a
        ld e,(ix-8)
        ld d,(ix-7)
        ld c,(ix-6)
        ld b,(ix-5)
        ROR1Q                       ; s1(W[i-2]): ror 17, ror 19, shr 10
        ld a,c
        ld (__s2t+0),a
        ld a,b
        ld (__s2t+1),a
        ld a,e
        ld (__s2t+2),a
        ld a,d
        ld (__s2t+3),a
        ROR1Q
        ROR1Q
        ld hl,__s2t
        ld a,(hl)
        xor c
        ld (hl),a
        inc hl
        ld a,(hl)
        xor b
        ld (hl),a
        inc hl
        ld a,(hl)
        xor e
        ld (hl),a
        inc hl
        ld a,(hl)
        xor d
        ld (hl),a
        ROL1Q
        ld hl,__s2t
        ld a,(hl)
        xor d
        ld (hl),a
        inc hl
        ld a,(hl)
        xor c
        ld (hl),a
        inc hl
        ld a,b
        and #3F
        xor (hl)
        ld (hl),a
        inc hl
        ld e,(ix-60)
        ld d,(ix-59)
        ld c,(ix-58)
        ld b,(ix-57)
        ROL1Q                       ; s0(W[i-15]): ror 7, ror 18, shr 3
        ld a,d
        ld (__s2u+0),a
        ld a,c
        ld (__s2u+1),a
        ld a,b
        ld (__s2u+2),a
        ld a,e
        ld (__s2u+3),a
        ROR1Q
        ROR1Q
        ROR1Q
        ld hl,__s2u
        ld a,(hl)
        xor c
        ld (hl),a
        inc hl
        ld a,(hl)
        xor b
        ld (hl),a
        inc hl
        ld a,(hl)
        xor e
        ld (hl),a
        inc hl
        ld a,(hl)
        xor d
        ld (hl),a
        ROR1Q
        ld hl,__s2u
        ld a,(hl)
        xor e
        ld (hl),a
        inc hl
        ld a,(hl)
        xor d
        ld (hl),a
        inc hl
        ld a,(hl)
        xor c
        ld (hl),a
        inc hl
        ld a,b
        and #1F
        xor (hl)
        ld (hl),a
        ld hl,__s2t                     ; W[i] = s1 + W[i-7] + s0 + W[i-16]
        ld a,(hl)
        add a,(ix-28)
        ld e,a
        inc hl
        ld a,(hl)
        adc a,(ix-27)
        ld d,a
        inc hl
        ld a,(hl)
        adc a,(ix-26)
        ld c,a
        inc hl
        ld a,(hl)
        adc a,(ix-25)
        ld b,a
        ld hl,__s2u
        ld a,e
        add a,(hl)
        ld e,a
        inc hl
        ld a,d
        adc a,(hl)
        ld d,a
        inc hl
        ld a,c
        adc a,(hl)
        ld c,a
        inc hl
        ld a,b
        adc a,(hl)
        ld b,a
        inc hl
        ld a,e
        add a,(ix-64)
        ld (ix+0),a
        ld a,d
        adc a,(ix-63)
        ld (ix+1),a
        ld a,c
        adc a,(ix-62)
        ld (ix+2),a
        ld a,b
        adc a,(ix-61)
        ld (ix+3),a
        ld de,4
        add ix,de
        ld a,(__s2n)
        dec a
        jp nz,.sched
        ld hl,(__s2w)                   ; V[64..71] = h
        inc h
        inc h
        ex de,hl
        ld hl,(__s2h)
        ld bc,32
        push de
        ldir
        pop iy                          ; IY = a, b = IY+4, ... h = IY+28
        ld hl,(__s2w)
        ld (__s2wp),hl
        ld hl,__s2k
        ld (__s2kp),hl
        ld a,64
.round  ld (__s2n),a
        ld e,(iy+16)
        ld d,(iy+17)
        ld c,(iy+18)
        ld b,(iy+19)
        ROR1Q                       ; S1(e): ror 6, ror 11, ror 25
        ld a,b
        ld (__s2t+0),a
        ld a,e
        ld (__s2t+1),a
        ld a,d
        ld (__s2t+2),a
        ld a,c
        ld (__s2t+3),a
        ROR1Q
        ROR1Q
        ld hl,__s2t
        ld a,(hl)
        xor d
        ld (hl),a
        inc hl
        ld a,(hl)
        xor c
        ld (hl),a
        inc hl
        ld a,(hl)
        xor b
        ld (hl),a
        inc hl
        ld a,(hl)
        xor e
        ld (hl),a
        ROR1Q
        ROR1Q
        ROR1Q
        ld hl,__s2t
        ld a,(hl)
        xor e
        ld e,a
        inc hl
        ld a,(hl)
        xor d
        ld d,a
        inc hl
        ld a,(hl)
        xor c
        ld c,a
        inc hl
        ld a,(hl)
        xor b
        ld b,a
        ld a,e
        add a,(iy+28)
        ld e,a
        ld a,d
        adc a,(iy+29)
        ld d,a
        ld a,c
        adc a,(iy+30)
        ld c,a
        ld a,b
        adc a,(iy+31)
        ld b,a                     ; T1 = S1 + h + Ch + K[i] + W[i]
        or a                            ; Ch(e, f, g) = g ^ (e & (f ^ g)), the carry in F'
        ex af,af'
        ld a,(iy+20)
        xor (iy+24)
        and (iy+16)
        xor (iy+24)
        ld l,a
        ex af,af'
        ld a,e
        adc a,l
        ld e,a
        ex af,af'
        ld a,(iy+21)
        xor (iy+25)
        and (iy+17)
        xor (iy+25)
        ld l,a
        ex af,af'
        ld a,d
        adc a,l
        ld d,a
        ex af,af'
        ld a,(iy+22)
        xor (iy+26)
        and (iy+18)
        xor (iy+26)
        ld l,a
        ex af,af'
        ld a,c
        adc a,l
        ld c,a
        ex af,af'
        ld a,(iy+23)
        xor (iy+27)
        and (iy+19)
        xor (iy+27)
        ld l,a
        ex af,af'
        ld a,b
        adc a,l
        ld b,a
        ex af,af'
        ld hl,(__s2kp)
        ld a,e
        add a,(hl)
        ld e,a
        inc hl
        ld a,d
        adc a,(hl)
        ld d,a
        inc hl
        ld a,c
        adc a,(hl)
        ld c,a
        inc hl
        ld a,b
        adc a,(hl)
        ld b,a
        inc hl
        ld (__s2kp),hl
        ld hl,(__s2wp)
        ld a,e
        add a,(hl)
        ld e,a
        inc hl
        ld a,d
        adc a,(hl)
        ld d,a
        inc hl
        ld a,c
        adc a,(hl)
        ld c,a
        inc hl
        ld a,b
        adc a,(hl)
        ld b,a
        inc hl
        ld (__s2wp),hl
        ld a,(iy+12)                    ; d += T1
        add a,e
        ld (iy+12),a
        ld a,(iy+13)
        adc a,d
        ld (iy+13),a
        ld a,(iy+14)
        adc a,c
        ld (iy+14),a
        ld a,(iy+15)
        adc a,b
        ld (iy+15),a
        push bc
        push de
        ld e,(iy+0)
        ld d,(iy+1)
        ld c,(iy+2)
        ld b,(iy+3)
        ROR1Q
        ROR1Q                       ; S0(a): ror 2, ror 13, ror 22
        ld a,e
        ld (__s2t+0),a
        ld a,d
        ld (__s2t+1),a
        ld a,c
        ld (__s2t+2),a
        ld a,b
        ld (__s2t+3),a
        ROR1Q
        ROR1Q
        ROR1Q
        ld hl,__s2t
        ld a,(hl)
        xor d
        ld (hl),a
        inc hl
        ld a,(hl)
        xor c
        ld (hl),a
        inc hl
        ld a,(hl)
        xor b
        ld (hl),a
        inc hl
        ld a,(hl)
        xor e
        ld (hl),a
        ROR1Q
        ld hl,__s2t
        ld a,(hl)
        xor c
        ld (hl),a
        inc hl
        ld a,(hl)
        xor b
        ld (hl),a
        inc hl
        ld a,(hl)
        xor e
        ld (hl),a
        inc hl
        ld a,(hl)
        xor d
        ld (hl),a
        pop de                          ; the new a = T1 + S0 + Maj
        pop bc
        ld hl,__s2t
        ld a,e
        add a,(hl)
        ld e,a
        inc hl
        ld a,d
        adc a,(hl)
        ld d,a
        inc hl
        ld a,c
        adc a,(hl)
        ld c,a
        inc hl
        ld a,b
        adc a,(hl)
        ld b,a
        inc hl
        or a                            ; Maj(a, b, c) = (a & b) | (c & (a | b))
        ex af,af'
        ld a,(iy+0)
        or (iy+4)
        and (iy+8)
        ld l,a
        ld a,(iy+0)
        and (iy+4)
        or l
        ld l,a
        ex af,af'
        ld a,e
        adc a,l
        ld e,a
        ex af,af'
        ld a,(iy+1)
        or (iy+5)
        and (iy+9)
        ld l,a
        ld a,(iy+1)
        and (iy+5)
        or l
        ld l,a
        ex af,af'
        ld a,d
        adc a,l
        ld d,a
        ex af,af'
        ld a,(iy+2)
        or (iy+6)
        and (iy+10)
        ld l,a
        ld a,(iy+2)
        and (iy+6)
        or l
        ld l,a
        ex af,af'
        ld a,c
        adc a,l
        ld c,a
        ex af,af'
        ld a,(iy+3)
        or (iy+7)
        and (iy+11)
        ld l,a
        ld a,(iy+3)
        and (iy+7)
        or l
        ld l,a
        ex af,af'
        ld a,b
        adc a,l
        ld b,a
        ex af,af'
        ld (iy-4),e
        ld (iy-3),d
        ld (iy-2),c
        ld (iy-1),b
        ld de,-4
        add iy,de
        ld a,(__s2n)
        dec a
        jp nz,.round
        push iy                         ; h += a ... h
        pop de
        ld hl,(__s2h)
        ld b,8
.sum    ld a,(de)
        add a,(hl)
        ld (hl),a
        inc hl
        inc de
        ld a,(de)
        adc a,(hl)
        ld (hl),a
        inc hl
        inc de
        ld a,(de)
        adc a,(hl)
        ld (hl),a
        inc hl
        inc de
        ld a,(de)
        adc a,(hl)
        ld (hl),a
        inc hl
        inc de
        djnz .sum
        pop iy
        pop ix
        ret
__s2h:  ds 2,LX_V
__s2w:  ds 2,LX_V
__s2wp: ds 2,LX_V
__s2kp: ds 2,LX_V
__s2n:  ds 1,LX_V
__s2t:  ds 4,LX_V
__s2u:  ds 4,LX_V
__s2k:
        dw #2F98,#428A,#4491,#7137,#FBCF,#B5C0,#DBA5,#E9B5
        dw #C25B,#3956,#11F1,#59F1,#82A4,#923F,#5ED5,#AB1C
        dw #AA98,#D807,#5B01,#1283,#85BE,#2431,#7DC3,#550C
        dw #5D74,#72BE,#B1FE,#80DE,#06A7,#9BDC,#F174,#C19B
        dw #69C1,#E49B,#4786,#EFBE,#9DC6,#0FC1,#A1CC,#240C
        dw #2C6F,#2DE9,#84AA,#4A74,#A9DC,#5CB0,#88DA,#76F9
        dw #5152,#983E,#C66D,#A831,#27C8,#B003,#7FC7,#BF59
        dw #0BF3,#C6E0,#9147,#D5A7,#6351,#06CA,#2967,#1429
        dw #0A85,#27B7,#2138,#2E1B,#6DFC,#4D2C,#0D13,#5338
        dw #7354,#650A,#0ABB,#766A,#C92E,#81C2,#2C85,#9272
        dw #E8A1,#A2BF,#664B,#A81A,#8B70,#C24B,#51A3,#C76C
        dw #E819,#D192,#0624,#D699,#3585,#F40E,#A070,#106A
        dw #C116,#19A4,#6C08,#1E37,#774C,#2748,#BCB5,#34B0
        dw #0CB3,#391C,#AA4A,#4ED8,#CA4F,#5B9C,#6FF3,#682E
        dw #82EE,#748F,#636F,#78A5,#7814,#84C8,#0208,#8CC7
        dw #FFFA,#90BE,#6CEB,#A450,#A3F7,#BEF9,#78F2,#C671
endif

; ---- SHA-512 (sdk/crypto/sha512.h, with SHA_ASM) ---------------------------
; A 64-bit word in BCDE (the low half, E its low byte) and the alternate BCDE (the high
; half): ROR1W and ROL1W turn it by one bit; turns by whole bytes cost nothing.
macro ROR1W
        ld a,e
        rrca
        exx
        rr b
        rr c
        rr d
        rr e
        exx
        rr b
        rr c
        rr d
        rr e
mend
macro ROL1W
        exx
        ld a,b
        rlca
        exx
        rl e
        rl d
        rl c
        rl b
        exx
        rl e
        rl d
        rl c
        rl b
        exx
mend

ifused _sha512_blka                     ; void sha512_blka(unsigned long *h, unsigned char *p, unsigned char *work)
_sha512_blka:                           ;   one block (128 bytes at p) into the state h (8 words of 64 bits,
        push ix                         ;   little endian); work: 1344 bytes, the schedule W[0..79] (K[i] is
        push iy                         ;   added to W[i] once it is made), then V[88]: the working variables
        ld hl,6                         ;   as in _sha256_blka
        add hl,sp
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld (__s5h),de
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        push de
        ld e,(hl)
        inc hl
        ld d,(hl)
        ld (__s5w),de
        pop hl
        ld b,16                         ; W[0..15]: the block's words, big endian
.load   push bc
        ld bc,7
        add hl,bc
        ld b,8
.byte   ld a,(hl)
        ld (de),a
        inc de
        dec hl
        djnz .byte
        ld bc,9
        add hl,bc
        pop bc
        djnz .load
        push de
        pop iy                          ; IY = W[i], i = 16..79
        ld a,64
.sched  ld (__s5n),a
        ld e,(iy-16)
        ld d,(iy-15)
        ld c,(iy-14)
        ld b,(iy-13)
        exx
        ld e,(iy-12)
        ld d,(iy-11)
        ld c,(iy-10)
        ld b,(iy-9)
        exx
        ROL1W
        ROL1W
        ld a,d
        ld (__s5t+0),a
        ld a,c
        ld (__s5t+1),a
        ld a,b
        ld (__s5t+2),a
        ld a,e
        ld (__s5t+7),a
        exx
        ld a,e
        ld (__s5t+3),a
        ld a,d
        ld (__s5t+4),a
        ld a,c
        ld (__s5t+5),a
        ld a,b
        ld (__s5t+6),a
        exx
        ld a,e
        and 3
        ld (__s5t+7),a
        ROL1W
        ld a,(__s5t+0)
        xor e
        ld (__s5t+0),a
        ld a,(__s5t+1)
        xor d
        ld (__s5t+1),a
        ld a,(__s5t+2)
        xor c
        ld (__s5t+2),a
        ld a,(__s5t+3)
        xor b
        ld (__s5t+3),a
        exx
        ld a,(__s5t+4)
        xor e
        ld (__s5t+4),a
        ld a,(__s5t+5)
        xor d
        ld (__s5t+5),a
        ld a,(__s5t+6)
        xor c
        ld (__s5t+6),a
        ld a,(__s5t+7)
        xor b
        ld (__s5t+7),a
        exx
        ld e,(iy-16)
        ld d,(iy-15)
        ld c,(iy-14)
        ld b,(iy-13)
        exx
        ld e,(iy-12)
        ld d,(iy-11)
        ld c,(iy-10)
        ld b,(iy-9)
        exx
        ROR1W
        ROR1W
        ROR1W
        ld a,(__s5t+0)
        xor c
        ld (__s5t+0),a
        ld a,(__s5t+1)
        xor b
        ld (__s5t+1),a
        ld a,(__s5t+6)
        xor e
        ld (__s5t+6),a
        ld a,(__s5t+7)
        xor d
        ld (__s5t+7),a
        exx
        ld a,(__s5t+2)
        xor e
        ld (__s5t+2),a
        ld a,(__s5t+3)
        xor d
        ld (__s5t+3),a
        ld a,(__s5t+4)
        xor c
        ld (__s5t+4),a
        ld a,(__s5t+5)
        xor b
        ld (__s5t+5),a
        exx
        ld e,(iy-120)
        ld d,(iy-119)
        ld c,(iy-118)
        ld b,(iy-117)
        exx
        ld e,(iy-116)
        ld d,(iy-115)
        ld c,(iy-114)
        ld b,(iy-113)
        exx
        ld a,d
        ld (__s5u+0),a
        ld a,c
        ld (__s5u+1),a
        ld a,b
        ld (__s5u+2),a
        ld a,e
        ld (__s5u+7),a
        exx
        ld a,e
        ld (__s5u+3),a
        ld a,d
        ld (__s5u+4),a
        ld a,c
        ld (__s5u+5),a
        ld a,b
        ld (__s5u+6),a
        exx
        ROR1W
        ld a,(__s5u+0)
        xor e
        ld (__s5u+0),a
        ld a,(__s5u+1)
        xor d
        ld (__s5u+1),a
        ld a,(__s5u+2)
        xor c
        ld (__s5u+2),a
        ld a,(__s5u+3)
        xor b
        ld (__s5u+3),a
        exx
        ld a,(__s5u+4)
        xor e
        ld (__s5u+4),a
        ld a,(__s5u+5)
        xor d
        ld (__s5u+5),a
        ld a,(__s5u+6)
        xor c
        ld (__s5u+6),a
        ld a,(__s5u+7)
        xor b
        ld (__s5u+7),a
        exx
        ld e,(iy-120)
        ld d,(iy-119)
        ld c,(iy-118)
        ld b,(iy-117)
        exx
        ld e,(iy-116)
        ld d,(iy-115)
        ld c,(iy-114)
        ld b,(iy-113)
        exx
        ROL1W
        ld a,(__s5u+0)
        xor d
        ld (__s5u+0),a
        ld a,(__s5u+1)
        xor c
        ld (__s5u+1),a
        ld a,(__s5u+2)
        xor b
        ld (__s5u+2),a
        ld a,e
        and 1
        ld l,a
        ld a,(__s5u+7)
        xor l
        ld (__s5u+7),a
        exx
        ld a,(__s5u+3)
        xor e
        ld (__s5u+3),a
        ld a,(__s5u+4)
        xor d
        ld (__s5u+4),a
        ld a,(__s5u+5)
        xor c
        ld (__s5u+5),a
        ld a,(__s5u+6)
        xor b
        ld (__s5u+6),a
        exx
        ld de,(__s5t)
        ld bc,(__s5t+2)
        exx
        ld de,(__s5t+4)
        ld bc,(__s5t+6)
        exx
        ld a,e
        add a,(iy-56)
        ld e,a
        ld a,d
        adc a,(iy-55)
        ld d,a
        ld a,c
        adc a,(iy-54)
        ld c,a
        ld a,b
        adc a,(iy-53)
        ld b,a
        exx
        ld a,e
        adc a,(iy-52)
        ld e,a
        ld a,d
        adc a,(iy-51)
        ld d,a
        ld a,c
        adc a,(iy-50)
        ld c,a
        ld a,b
        adc a,(iy-49)
        ld b,a
        exx
        ld hl,__s5u
        ld a,e
        add a,(hl)
        ld e,a
        inc hl
        ld a,d
        adc a,(hl)
        ld d,a
        inc hl
        ld a,c
        adc a,(hl)
        ld c,a
        inc hl
        ld a,b
        adc a,(hl)
        ld b,a
        exx
        ld hl,__s5u+4
        ld a,e
        adc a,(hl)
        ld e,a
        inc hl
        ld a,d
        adc a,(hl)
        ld d,a
        inc hl
        ld a,c
        adc a,(hl)
        ld c,a
        inc hl
        ld a,b
        adc a,(hl)
        ld b,a
        exx
        ld a,e
        add a,(iy-128)
        ld (iy+0),a
        ld a,d
        adc a,(iy-127)
        ld (iy+1),a
        ld a,c
        adc a,(iy-126)
        ld (iy+2),a
        ld a,b
        adc a,(iy-125)
        ld (iy+3),a
        exx
        ld a,e
        adc a,(iy-124)
        ld (iy+4),a
        ld a,d
        adc a,(iy-123)
        ld (iy+5),a
        ld a,c
        adc a,(iy-122)
        ld (iy+6),a
        ld a,b
        adc a,(iy-121)
        ld (iy+7),a
        exx
        ld de,8
        add iy,de
        ld a,(__s5n)
        dec a
        jp nz,.sched
        ld hl,(__s5w)                   ; W[i] += K[i]: the schedule is made
        ex de,hl
        ld hl,__s5k
        ld c,80
.wk     ld b,8
        or a
.wk8    ld a,(de)
        adc a,(hl)
        ld (de),a
        inc de
        inc hl
        djnz .wk8
        dec c
        jr nz,.wk
        ld hl,640                       ; V[80..87] = h: DE is V + 0 now
        add hl,de
        ex de,hl
        ld hl,(__s5h)
        ld bc,64
        push de
        ldir
        pop iy                          ; IY = a, b = IY+8, ... h = IY+56
        ld ix,(__s5w)                   ; IX = W[i] + K[i]
        ld a,80
.round  ld (__s5n),a
        ld e,(iy+32)
        ld d,(iy+33)
        ld c,(iy+34)
        ld b,(iy+35)
        exx
        ld e,(iy+36)
        ld d,(iy+37)
        ld c,(iy+38)
        ld b,(iy+39)
        exx
        ROR1W
        ld a,e
        ld (__s5t+3),a
        ld a,d
        ld (__s5t+4),a
        ld a,c
        ld (__s5t+5),a
        ld a,b
        ld (__s5t+6),a
        exx
        ld a,d
        ld (__s5t+0),a
        ld a,c
        ld (__s5t+1),a
        ld a,b
        ld (__s5t+2),a
        ld a,e
        ld (__s5t+7),a
        exx
        ROR1W
        ld a,(__s5t+0)
        xor c
        ld (__s5t+0),a
        ld a,(__s5t+1)
        xor b
        ld (__s5t+1),a
        ld a,(__s5t+6)
        xor e
        ld (__s5t+6),a
        ld a,(__s5t+7)
        xor d
        ld (__s5t+7),a
        exx
        ld a,(__s5t+2)
        xor e
        ld (__s5t+2),a
        ld a,(__s5t+3)
        xor d
        ld (__s5t+3),a
        ld a,(__s5t+4)
        xor c
        ld (__s5t+4),a
        ld a,(__s5t+5)
        xor b
        ld (__s5t+5),a
        exx
        ld e,(iy+32)
        ld d,(iy+33)
        ld c,(iy+34)
        ld b,(iy+35)
        exx
        ld e,(iy+36)
        ld d,(iy+37)
        ld c,(iy+38)
        ld b,(iy+39)
        exx
        ROL1W
        ROL1W
        ld a,(__s5t+0)
        xor c
        ld (__s5t+0),a
        ld a,(__s5t+1)
        xor b
        ld (__s5t+1),a
        ld a,(__s5t+6)
        xor e
        ld (__s5t+6),a
        ld a,(__s5t+7)
        xor d
        ld (__s5t+7),a
        exx
        ld a,(__s5t+2)
        xor e
        ld (__s5t+2),a
        ld a,(__s5t+3)
        xor d
        ld (__s5t+3),a
        ld a,(__s5t+4)
        xor c
        ld (__s5t+4),a
        ld a,(__s5t+5)
        xor b
        ld (__s5t+5),a
        exx
        ld de,(__s5t)
        ld bc,(__s5t+2)
        exx
        ld de,(__s5t+4)
        ld bc,(__s5t+6)
        exx
        ld a,e
        add a,(iy+56)
        ld e,a
        ld a,d
        adc a,(iy+57)
        ld d,a
        ld a,c
        adc a,(iy+58)
        ld c,a
        ld a,b
        adc a,(iy+59)
        ld b,a
        exx
        ld a,e
        adc a,(iy+60)
        ld e,a
        ld a,d
        adc a,(iy+61)
        ld d,a
        ld a,c
        adc a,(iy+62)
        ld c,a
        ld a,b
        adc a,(iy+63)
        ld b,a
        exx
        or a
        ex af,af'
        ld a,(iy+40)
        xor (iy+48)
        and (iy+32)
        xor (iy+48)
        ld l,a
        ex af,af'
        ld a,e
        adc a,l
        ld e,a
        ex af,af'
        ld a,(iy+41)
        xor (iy+49)
        and (iy+33)
        xor (iy+49)
        ld l,a
        ex af,af'
        ld a,d
        adc a,l
        ld d,a
        ex af,af'
        ld a,(iy+42)
        xor (iy+50)
        and (iy+34)
        xor (iy+50)
        ld l,a
        ex af,af'
        ld a,c
        adc a,l
        ld c,a
        ex af,af'
        ld a,(iy+43)
        xor (iy+51)
        and (iy+35)
        xor (iy+51)
        ld l,a
        ex af,af'
        ld a,b
        adc a,l
        ld b,a
        ex af,af'
        exx
        ld a,(iy+44)
        xor (iy+52)
        and (iy+36)
        xor (iy+52)
        ld l,a
        ex af,af'
        ld a,e
        adc a,l
        ld e,a
        ex af,af'
        ld a,(iy+45)
        xor (iy+53)
        and (iy+37)
        xor (iy+53)
        ld l,a
        ex af,af'
        ld a,d
        adc a,l
        ld d,a
        ex af,af'
        ld a,(iy+46)
        xor (iy+54)
        and (iy+38)
        xor (iy+54)
        ld l,a
        ex af,af'
        ld a,c
        adc a,l
        ld c,a
        ex af,af'
        ld a,(iy+47)
        xor (iy+55)
        and (iy+39)
        xor (iy+55)
        ld l,a
        ex af,af'
        ld a,b
        adc a,l
        ld b,a
        ex af,af'
        exx
        ld a,e
        add a,(ix+0)
        ld e,a
        ld a,d
        adc a,(ix+1)
        ld d,a
        ld a,c
        adc a,(ix+2)
        ld c,a
        ld a,b
        adc a,(ix+3)
        ld b,a
        exx
        ld a,e
        adc a,(ix+4)
        ld e,a
        ld a,d
        adc a,(ix+5)
        ld d,a
        ld a,c
        adc a,(ix+6)
        ld c,a
        ld a,b
        adc a,(ix+7)
        ld b,a
        exx
        ld a,(iy+24)
        add a,e
        ld (iy+24),a
        ld a,(iy+25)
        adc a,d
        ld (iy+25),a
        ld a,(iy+26)
        adc a,c
        ld (iy+26),a
        ld a,(iy+27)
        adc a,b
        ld (iy+27),a
        exx
        ld a,(iy+28)
        adc a,e
        ld (iy+28),a
        ld a,(iy+29)
        adc a,d
        ld (iy+29),a
        ld a,(iy+30)
        adc a,c
        ld (iy+30),a
        ld a,(iy+31)
        adc a,b
        ld (iy+31),a
        exx
        ld (__s5v),de
        ld (__s5v+2),bc
        exx
        ld (__s5v+4),de
        ld (__s5v+6),bc
        exx
        ld de,8                         ; the next W[i] + K[i]
        add ix,de
        ld e,(iy+0)
        ld d,(iy+1)
        ld c,(iy+2)
        ld b,(iy+3)
        exx
        ld e,(iy+4)
        ld d,(iy+5)
        ld c,(iy+6)
        ld b,(iy+7)
        exx
        ROL1W
        ld a,e
        ld (__s5t+3),a
        ld a,d
        ld (__s5t+4),a
        ld a,c
        ld (__s5t+5),a
        ld a,b
        ld (__s5t+6),a
        exx
        ld a,d
        ld (__s5t+0),a
        ld a,c
        ld (__s5t+1),a
        ld a,b
        ld (__s5t+2),a
        ld a,e
        ld (__s5t+7),a
        exx
        ROL1W
        ROL1W
        ROL1W
        ld a,(__s5t+4)
        xor e
        ld (__s5t+4),a
        ld a,(__s5t+5)
        xor d
        ld (__s5t+5),a
        ld a,(__s5t+6)
        xor c
        ld (__s5t+6),a
        ld a,(__s5t+7)
        xor b
        ld (__s5t+7),a
        exx
        ld a,(__s5t+0)
        xor e
        ld (__s5t+0),a
        ld a,(__s5t+1)
        xor d
        ld (__s5t+1),a
        ld a,(__s5t+2)
        xor c
        ld (__s5t+2),a
        ld a,(__s5t+3)
        xor b
        ld (__s5t+3),a
        exx
        ld e,(iy+0)
        ld d,(iy+1)
        ld c,(iy+2)
        ld b,(iy+3)
        exx
        ld e,(iy+4)
        ld d,(iy+5)
        ld c,(iy+6)
        ld b,(iy+7)
        exx
        ROR1W
        ROR1W
        ld a,(__s5t+4)
        xor e
        ld (__s5t+4),a
        ld a,(__s5t+5)
        xor d
        ld (__s5t+5),a
        ld a,(__s5t+6)
        xor c
        ld (__s5t+6),a
        ld a,(__s5t+7)
        xor b
        ld (__s5t+7),a
        exx
        ld a,(__s5t+0)
        xor e
        ld (__s5t+0),a
        ld a,(__s5t+1)
        xor d
        ld (__s5t+1),a
        ld a,(__s5t+2)
        xor c
        ld (__s5t+2),a
        ld a,(__s5t+3)
        xor b
        ld (__s5t+3),a
        exx
        ld de,(__s5t)
        ld bc,(__s5t+2)
        exx
        ld de,(__s5t+4)
        ld bc,(__s5t+6)
        exx
        or a
        ex af,af'
        ld a,(iy+0)
        or (iy+8)
        and (iy+16)
        ld l,a
        ld a,(iy+0)
        and (iy+8)
        or l
        ld l,a
        ex af,af'
        ld a,e
        adc a,l
        ld e,a
        ex af,af'
        ld a,(iy+1)
        or (iy+9)
        and (iy+17)
        ld l,a
        ld a,(iy+1)
        and (iy+9)
        or l
        ld l,a
        ex af,af'
        ld a,d
        adc a,l
        ld d,a
        ex af,af'
        ld a,(iy+2)
        or (iy+10)
        and (iy+18)
        ld l,a
        ld a,(iy+2)
        and (iy+10)
        or l
        ld l,a
        ex af,af'
        ld a,c
        adc a,l
        ld c,a
        ex af,af'
        ld a,(iy+3)
        or (iy+11)
        and (iy+19)
        ld l,a
        ld a,(iy+3)
        and (iy+11)
        or l
        ld l,a
        ex af,af'
        ld a,b
        adc a,l
        ld b,a
        ex af,af'
        exx
        ld a,(iy+4)
        or (iy+12)
        and (iy+20)
        ld l,a
        ld a,(iy+4)
        and (iy+12)
        or l
        ld l,a
        ex af,af'
        ld a,e
        adc a,l
        ld e,a
        ex af,af'
        ld a,(iy+5)
        or (iy+13)
        and (iy+21)
        ld l,a
        ld a,(iy+5)
        and (iy+13)
        or l
        ld l,a
        ex af,af'
        ld a,d
        adc a,l
        ld d,a
        ex af,af'
        ld a,(iy+6)
        or (iy+14)
        and (iy+22)
        ld l,a
        ld a,(iy+6)
        and (iy+14)
        or l
        ld l,a
        ex af,af'
        ld a,c
        adc a,l
        ld c,a
        ex af,af'
        ld a,(iy+7)
        or (iy+15)
        and (iy+23)
        ld l,a
        ld a,(iy+7)
        and (iy+15)
        or l
        ld l,a
        ex af,af'
        ld a,b
        adc a,l
        ld b,a
        ex af,af'
        exx
        ld hl,__s5v
        ld a,e
        add a,(hl)
        ld e,a
        inc hl
        ld a,d
        adc a,(hl)
        ld d,a
        inc hl
        ld a,c
        adc a,(hl)
        ld c,a
        inc hl
        ld a,b
        adc a,(hl)
        ld b,a
        exx
        ld hl,__s5v+4
        ld a,e
        adc a,(hl)
        ld e,a
        inc hl
        ld a,d
        adc a,(hl)
        ld d,a
        inc hl
        ld a,c
        adc a,(hl)
        ld c,a
        inc hl
        ld a,b
        adc a,(hl)
        ld b,a
        exx
        ld (iy-8),e
        ld (iy-7),d
        ld (iy-6),c
        ld (iy-5),b
        exx
        ld (iy-4),e
        ld (iy-3),d
        ld (iy-2),c
        ld (iy-1),b
        exx
        ld de,-8
        add iy,de
        ld a,(__s5n)
        dec a
        jp nz,.round
        push iy                         ; h += a ... h
        pop de
        ld hl,(__s5h)
        ld c,8
.sum    ld b,8
        or a
.sum8   ld a,(de)
        adc a,(hl)
        ld (hl),a
        inc hl
        inc de
        djnz .sum8
        dec c
        jr nz,.sum
        pop iy
        pop ix
        ret
__s5h:  ds 2,LX_V
__s5w:  ds 2,LX_V
__s5n:  ds 1,LX_V
__s5t:  ds 8,LX_V
__s5u:  ds 8,LX_V
__s5v:  ds 8,LX_V
__s5k:
        dw #AE22,#D728,#2F98,#428A,#65CD,#23EF,#4491,#7137
        dw #3B2F,#EC4D,#FBCF,#B5C0,#DBBC,#8189,#DBA5,#E9B5
        dw #B538,#F348,#C25B,#3956,#D019,#B605,#11F1,#59F1
        dw #4F9B,#AF19,#82A4,#923F,#8118,#DA6D,#5ED5,#AB1C
        dw #0242,#A303,#AA98,#D807,#6FBE,#4570,#5B01,#1283
        dw #B28C,#4EE4,#85BE,#2431,#B4E2,#D5FF,#7DC3,#550C
        dw #896F,#F27B,#5D74,#72BE,#96B1,#3B16,#B1FE,#80DE
        dw #1235,#25C7,#06A7,#9BDC,#2694,#CF69,#F174,#C19B
        dw #4AD2,#9EF1,#69C1,#E49B,#25E3,#384F,#4786,#EFBE
        dw #D5B5,#8B8C,#9DC6,#0FC1,#9C65,#77AC,#A1CC,#240C
        dw #0275,#592B,#2C6F,#2DE9,#E483,#6EA6,#84AA,#4A74
        dw #FBD4,#BD41,#A9DC,#5CB0,#53B5,#8311,#88DA,#76F9
        dw #DFAB,#EE66,#5152,#983E,#3210,#2DB4,#C66D,#A831
        dw #213F,#98FB,#27C8,#B003,#0EE4,#BEEF,#7FC7,#BF59
        dw #8FC2,#3DA8,#0BF3,#C6E0,#A725,#930A,#9147,#D5A7
        dw #826F,#E003,#6351,#06CA,#6E70,#0A0E,#2967,#1429
        dw #2FFC,#46D2,#0A85,#27B7,#C926,#5C26,#2138,#2E1B
        dw #2AED,#5AC4,#6DFC,#4D2C,#B3DF,#9D95,#0D13,#5338
        dw #63DE,#8BAF,#7354,#650A,#B2A8,#3C77,#0ABB,#766A
        dw #AEE6,#47ED,#C92E,#81C2,#353B,#1482,#2C85,#9272
        dw #0364,#4CF1,#E8A1,#A2BF,#3001,#BC42,#664B,#A81A
        dw #9791,#D0F8,#8B70,#C24B,#BE30,#0654,#51A3,#C76C
        dw #5218,#D6EF,#E819,#D192,#A910,#5565,#0624,#D699
        dw #202A,#5771,#3585,#F40E,#D1B8,#32BB,#A070,#106A
        dw #D0C8,#B8D2,#C116,#19A4,#AB53,#5141,#6C08,#1E37
        dw #EB99,#DF8E,#774C,#2748,#48A8,#E19B,#BCB5,#34B0
        dw #5A63,#C5C9,#0CB3,#391C,#8ACB,#E341,#AA4A,#4ED8
        dw #E373,#7763,#CA4F,#5B9C,#B8A3,#D6B2,#6FF3,#682E
        dw #B2FC,#5DEF,#82EE,#748F,#2F60,#4317,#636F,#78A5
        dw #AB72,#A1F0,#7814,#84C8,#39EC,#1A64,#0208,#8CC7
        dw #1E28,#2363,#FFFA,#90BE,#BDE9,#DE82,#6CEB,#A450
        dw #7915,#B2C6,#A3F7,#BEF9,#532B,#E372,#78F2,#C671
        dw #619C,#EA26,#3ECE,#CA27,#C207,#21C0,#B8C7,#D186
        dw #EB1E,#CDE0,#7DD6,#EADA,#D178,#EE6E,#4F7F,#F57D
        dw #6FBA,#7217,#67AA,#06F0,#98A6,#A2C8,#7DC5,#0A63
        dw #0DAE,#BEF9,#9804,#113F,#471B,#131C,#0B35,#1B71
        dw #7D84,#2304,#77F5,#28DB,#2493,#40C7,#AB7B,#32CA
        dw #BEBC,#15C9,#BE0A,#3C9E,#0D4C,#9C10,#67C4,#431D
        dw #42B6,#CB3E,#D4BE,#4CC5,#7E2A,#FC65,#299C,#597F
        dw #FAEC,#3AD6,#6FAB,#5FCB,#5817,#4A47,#198C,#6C44
endif
ifused _gfx_scene                     ; void gfx_scene(char *hdr, char *tiles, char *map, char *images,
_gfx_scene:                           ;   char *list, char *dirty, char *buf)   LinCPC.Graphics.Scene.Flush
        push ix                         ; hdr: x0, y0 (the map's place: screen bytes, lines), cols, rows,
        push iy                         ;   tile w (bytes), tile h (lines), sprites, the first row the program
                                        ;   covers and how many (they are not drawn, and stay dirty), 7 bytes
                                        ;   unused, then from hdr + 16 256 bytes: the mask
        ld hl,6                         ;   of each byte of a picture (1: the screen's bit stays; pen 0 shows
        add hl,sp                       ;   nothing). images: per image its offset (2 bytes, from `images`
        ld de,__scn                     ;   itself), w, h; the pictures after that table.
        ld bc,14                        ; list: 8 bytes a sprite: x, y, image (255: none), -, and as it was
        ldir                            ;   drawn: x, y, image, -. dirty: a byte a cell, 1: draw it again (only 1).
        ld ix,(__scn)                   ; buf: a row of cells, cols * w * h bytes
        ld hl,(__scn)
        ld de,16
        add hl,de
        ld (__smk),hl                   ; the masks
        ld a,(ix+4)                     ; tile w a power of two: its shifts + 1, for __scdivw
        ld c,a
        ld b,1
.pw     srl c
        jr c,.pw1
        inc b
        jr .pw
.pw1    ld a,c
        or a
        jr z,.pw2
        ld b,0                          ; (not a power of two: subtracted)
.pw2    ld a,b
        ld (__sdsh),a
        ld l,(ix+4)                     ; w * h, when it is a byte: a tile's bytes in one multiplication
        ld c,(ix+5)
        call __scmul
        ld a,h
        or a
        ld a,l
        jr z,.wh
        xor a
.wh     ld (__swh),a
        ; ---- one pass over the slots: what moved (the cells under where it was and where it is), and
        ; the list of the sprites in use, each with its first line and the one below it, which a run
        ; looks at instead of every slot (255: more than the list holds) ----
        ld c,0
        ld hl,__sal
        ld (__salp),hl
        ld a,(ix+6)
        or a
        jp z,.acnt
        ld b,a
        ld hl,(__scn+8)                 ; list: HL at a slot's image, then at the image it was
        inc hl                          ; drawn with (the most are empty in both: 72 cycles)
        inc hl
        ld de,4
.mv     ld a,(hl)
        add hl,de
        cp (hl)
        jr nz,.chk
        inc a
        jp z,.same                      ; empty, and was
        dec hl                          ; the same image: in the same place? (the most in use are:
        ld a,(hl)                       ; a game's defenders; no IY, ~90 cycles)
        dec hl
        dec hl
        dec hl
        dec hl                          ; +1: y now, against the y it was drawn at (+5)
        cp (hl)
        jr nz,.chk1
        dec hl                          ; +0: x now
        ld a,(hl)
        add hl,de                       ; +4: the x it was drawn at
        cp (hl)
        inc hl
        inc hl                          ; +6
        jr z,.use
        jr .chk
.chk1   inc hl
        inc hl
        inc hl
        inc hl
        inc hl                          ; +6
.chk    push hl
        pop iy                          ; IY: the slot + 6
        ld a,(iy-6)
        cp (iy-2)
        jr nz,.moved
        ld a,(iy-5)
        cp (iy-1)
        jr nz,.moved
        ld a,(iy-4)
        cp (iy+0)
        jr z,.use
.moved  push bc
        push hl
        ld a,(iy+0)                     ; where it was
        ld e,(iy-2)
        ld d,(iy-1)
        call __scmark
        ld a,(iy-4)                     ; where it is
        ld e,(iy-6)
        ld d,(iy-5)
        call __scmark
        ld a,(iy-6)
        ld (iy-2),a
        ld a,(iy-5)
        ld (iy-1),a
        ld a,(iy-4)
        ld (iy+0),a
        pop hl
        pop bc
.use    dec hl                          ; HL at the slot + 6: in use now? into the list
        dec hl
        dec hl
        dec hl                          ; +2: its image
        ld a,(hl)
        inc a
        jr z,.use6
        ld a,c
        cp SC_ACT
        jr nc,.full
        inc c
        push hl
        push bc
        ld c,(hl)                       ; C: the image
        dec hl                          ; +1
        ld b,(hl)                       ; B: y0
        dec hl                          ; the slot
        ex de,hl
        ld hl,(__salp)
        ld (hl),e
        inc hl
        ld (hl),d
        inc hl
        ld (hl),b
        inc hl
        push hl
        ld l,c                          ; its image's h
        ld h,0
        add hl,hl
        add hl,hl
        ld de,(__scn+6)
        add hl,de
        inc hl
        inc hl
        inc hl
        ld a,b
        add a,(hl)                      ; y1 = y0 + h (past the screen: 255)
        jr nc,.y1
        ld a,255
.y1     pop hl
        ld (hl),a
        inc hl
        ld (__salp),hl
        pop bc
        pop hl
.use6   inc hl                          ; back at +6
        inc hl
        inc hl
        inc hl
.same0  ld de,4
.same   add hl,de
        dec b
        jp nz,.mv
        jr .acnt
.full   ld c,255
        jr .use6
.acnt   ld a,c
        ld (__sna),a
        ; ---- every run of dirty cells in a row: composed in buf, then on the screen ----
        ld hl,(__scn+10)                ; dirty
        ld (__scd),hl
        xor a
        ld (__scr),a                    ; row
.row    ld a,(__scr)                    ; a row the program covers: not now
        sub (ix+7)
        jr c,.open
        cp (ix+8)
        jr c,.rowend
.open   ld hl,(__scd)                   ; HL: the cell, (__scc) its column
        xor a
        ld (__scc),a
.col    ld a,(__scc)
        ld b,a
        ld a,(ix+2)
        sub b
        jr z,.rowend
        ld c,a                          ; the cells left in the row: the clean ones passed
        ld b,0                          ; with cpir (a dirty cell is 1), 21 cycles a cell
        ld a,1
        cpir
        jr nz,.rowend
        dec hl
        ld b,c                          ; B: the cells left, the dirty one first
        inc b
.found  ld a,(ix+2)                     ; a run: from here while dirty
        sub b
        ld (__sc0),a
        ld c,0
.run    ld a,(hl)
        or a
        jr z,.rend
        ld (hl),0
        inc hl
        inc c
        djnz .run
.rend   ld a,c
        ld (__scn+16),a                 ; cells in the run
        ld a,(__sc0)
        add a,c
        ld (__scc),a
        push hl
        call __screg
        pop hl
        jr .col
.rowend ld hl,(__scd)
        ld e,(ix+2)
        ld d,0
        add hl,de
        ld (__scd),hl
        ld a,(__scr)
        inc a
        ld (__scr),a
        cp (ix+3)
        jr c,.row
        pop iy
        pop ix
        ret

; __scmark: the cells under image A at E = x, D = y are dirty (A = 255: nothing)
__scmark:
        cp 255
        ret z
        ld l,a                          ; the image's w and h
        ld h,0
        add hl,hl
        add hl,hl
        ld bc,(__scn+6)                 ; images
        add hl,bc
        inc hl
        inc hl
        ld a,(hl)                       ; w
        or a
        ret z
        add a,e
        dec a
        ld c,a                          ; x1
        inc hl
        ld a,(hl)                       ; h
        or a
        ret z
        add a,d
        dec a
        ld b,a                          ; y1
        ld a,e
        call __scdivw                   ; col0
        ld e,a
        ld a,c
        call __scdivw                   ; col1
        cp (ix+2)
        jr c,.c1
        ld a,(ix+2)
        dec a
.c1     ld c,a
        ld a,e
        cp (ix+2)
        ret nc
        ld a,d
        call __scdivh                   ; row0
        ld d,a
        ld a,b
        call __scdivh                   ; row1
        cp (ix+3)
        jr c,.r1
        ld a,(ix+3)
        dec a
.r1     ld b,a
        ld a,d
        cp (ix+3)
        ret nc
.rows   push de                         ; row D, cols E..C
        ld h,0                          ; dirty + D * cols + E
        ld l,d
        push bc
        ld c,(ix+2)
        call __scmul
        pop bc
        push de
        ld d,0
        add hl,de
        pop de
        ld de,(__scn+10)
        add hl,de
        pop de
        push de
        ld a,c
        sub e
        inc a
.cols   ld (hl),1
        inc hl
        dec a
        jr nz,.cols
        pop de
        ld a,d
        inc d
        cp b
        jr c,.rows
        ret

__scdivw:                               ; A = A / tile w
        push bc
        ld c,a
        ld a,(__sdsh)                   ; a power of two: shifted
        or a
        jr z,.sub
        ld b,a
        ld a,c
        dec b
        jr z,.sd
.sh     srl a
        djnz .sh
.sd     pop bc
        ret
.sub    ld a,c
        ld c,(ix+4)
        jr __scdiv
__scdivh:                               ; A = A / tile h
        push bc
        ld c,(ix+5)
__scdiv ld b,255
.d      inc b
        sub c
        jr nc,.d
        ld a,b
        pop bc
        ret
__scmul:                                ; HL = L * C (8 x 8), a step for each bit of C up to its
        push de                         ; highest one (tile sizes: 3 or 4 steps); A and B kept
        ld e,l
        ld d,0
        ld hl,0
.m      srl c
        jr nc,.n
        add hl,de
.n      ex de,hl
        add hl,hl
        ex de,hl
        jr nz,.m                        ; (Z from the srl: add and ex leave it)
        pop de
        ret

; __screg: compose the run of (__scn+16) cells from col (__sc0) of row (__scr) in buf and put it on the screen
__screg:
        ld a,(__scn+16)                 ; W = cells * tile w
        ld c,(ix+4)
        ld l,a
        call __scmul
        ld (__scw),hl
        ; the tiles
        ld a,(__scr)
        ld l,a
        ld c,(ix+2)
        call __scmul
        ld a,(__sc0)
        ld e,a
        ld d,0
        add hl,de
        ld de,(__scn+4)                 ; map
        add hl,de
        ld (__scm),hl
        ld hl,(__scn+12)                ; buf: the first tile's place
        ld (__scb),hl
        ld a,(__scn+16)
.tile   push af
        ld hl,(__scm)
        ld l,(hl)                       ; tile number * w * h: its bytes
        ld h,0
        ld a,(__swh)
        or a
        jr z,.twh
        ld c,a
        call __scmul
        jr .tadr
.twh    ld c,(ix+4)
        call __scmul
        ld c,(ix+5)
        ld e,l                          ; (n * w) * h
        ld d,h
        ld hl,0
        ld b,c
.tm     add hl,de
        djnz .tm
.tadr   ld de,(__scn+2)                 ; tiles
        add hl,de
        ld de,(__scb)
        ld a,(ix+4)
        cp 4
        jr nz,.tw
        ld a,(__scw)                    ; tiles 4 bytes wide (Mode 0's 8 pixels): ldi, and the
        sub 4                           ; next line's place a step on
        ld c,a
        ld a,(__scw+1)
        sbc a,0
        ld b,a
        ld (.t4s+1),bc                  ; (in the instruction: 10 cycles a line, not 20)
        ld a,(ix+5)
.t4     ldi
        ldi
        ldi
        ldi
        ex de,hl
.t4s    ld bc,0
        add hl,bc
        ex de,hl
        dec a
        jr nz,.t4
        jr .tdone
.tw     ld b,(ix+5)
.tl     push bc
        push de
        ld c,(ix+4)
        ld b,0
        ldir
        pop de
        ex de,hl
        ld bc,(__scw)
        add hl,bc
        ex de,hl
        pop bc
        djnz .tl
.tdone
        ld hl,(__scm)
        inc hl
        ld (__scm),hl
        ld hl,(__scb)
        ld e,(ix+4)
        ld d,0
        add hl,de
        ld (__scb),hl
        pop af
        dec a
        jp nz,.tile
        ; the sprites over it, in the list's order
        ld a,(__sc0)                    ; the region: x0 .. x0 + W - 1, y0 .. y0 + h - 1
        ld l,a
        ld c,(ix+4)
        call __scmul
        ld a,l
        ld (__srx),a
        ld a,(__scr)
        ld l,a
        ld c,(ix+5)
        call __scmul
        ld a,l
        ld (__sry),a
        ld a,(ix+6)
        or a
        jr z,.blit
        ld a,(__sna)
        cp 255
        jr z,.all                       ; more than the list holds: all of them
        or a
        jr z,.blit
        ld b,a
        ld a,(__sry)                    ; the region's lines: C = its first, and the one below it in
        ld c,a                          ; the instruction
        add a,(ix+5)
        jr nc,.rl
        ld a,255
.rl     ld (.rlim+1),a
        ld hl,__sal
.rs     ld e,(hl)                       ; a sprite whose lines miss the region's is passed at once
        inc hl
        ld d,(hl)
        inc hl
        ld a,(hl)                       ; y0 < region's end
        inc hl
.rlim   cp 0
        jr nc,.rno
        ld a,(hl)                       ; y1 > region's start
        cp c
        jr c,.rno
        jr z,.rno
        inc hl
        push hl
        push bc
        push de
        pop iy
        call __scspr
        pop bc
        pop hl
        djnz .rs
        jr .blit
.rno    inc hl
        djnz .rs
        jr .blit
.all    ld b,(ix+6)
        ld hl,(__scn+8)
        inc hl
        inc hl                          ; HL: the image of the sprite (255: none, the most)
        ld de,8
.spr    ld a,(hl)
        inc a
        jr z,.nx
        push hl
        push bc
        push de
        dec hl
        dec hl
        push hl
        pop iy
        call __scspr
        pop de
        pop bc
        pop hl
.nx     add hl,de
        djnz .spr
.blit   ld a,(__sc0)                    ; on the screen: x = x0 + col * w, y = y0 + row * h
        ld l,a
        ld c,(ix+4)
        call __scmul
        ld a,(ix+0)
        add a,l
        ld e,a                          ; screen x
        ld a,(__sry)
        add a,(ix+1)
        ld d,a                          ; screen y: ((y & 7) << 11) + (y >> 3) * 80 + x
        and 7
        rlca
        rlca
        rlca
        ld h,a
        ld l,0                          ; (y & 7) << 11
        push hl
        ld a,d
        rrca
        rrca
        rrca
        and 31
        ld l,a
        ld h,0
        add hl,hl
        add hl,hl
        add hl,hl
        add hl,hl                       ; * 16
        ld b,h
        ld c,l
        add hl,hl
        add hl,hl                       ; * 64
        add hl,bc                       ; * 80
        ld d,0
        add hl,de
        pop de
        add hl,de
        ex de,hl                        ; DE = at
        ld hl,(__scn+12)                ; HL = buf
        ld a,(__scw)
        ld b,a                          ; B = w
        ld c,(ix+5)                     ; C = h
        push ix
        call GFX_BLIT
        pop ix
        ret

; __scspr: sprite IY over the region, clipped, pen 0 not drawn
__scspr:
        ld l,(iy+2)
        ld h,0
        add hl,hl
        add hl,hl
        ld de,(__scn+6)
        add hl,de
        inc hl                          ; first the lines: most sprites are in other rows
        inc hl
        inc hl
        ld a,(__sry)
        ld c,a                          ; C = ry
        add a,(ix+5)
        ld b,a                          ; B = ry + h
        ld a,(iy+1)
        cp b
        ret nc                          ; below the region
        add a,(hl)
        cp c
        ret c                           ; above it
        ret z
        dec hl
        dec hl
        dec hl
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        push de                         ; the picture's offset
        ld a,(hl)
        ld (__ssw),a                    ; w
        inc hl
        ld a,(hl)
        ld (__ssh),a                    ; h
        ; x: from max(x, rx) to min(x + w, rx + W)
        ld a,(__scw)
        ld b,a
        ld a,(__srx)
        ld c,a                          ; C = rx
        add a,b
        ld b,a                          ; B = rx + W
        ld a,(iy+0)
        ld e,a                          ; E = x
        ld a,(__ssw)
        add a,e
        ld d,a                          ; D = x + w
        cp c
        jp c,.out
        jp z,.out                       ; right of it before the region
        ld a,e
        cp b
        jp nc,.out                      ; starts after it
        ld a,e                          ; x0 = max(x, rx)
        cp c
        jr nc,.x0
        ld a,c
.x0     ld (__sx0),a
        ld a,d                          ; x1 = min(x + w, rx + W)
        cp b
        jr c,.x1
        ld a,b
.x1     ld hl,__sx0
        sub (hl)
        ld (__sxn),a                    ; bytes a line
        ; y the same, with the region's h
        ld a,(__sry)
        ld c,a
        add a,(ix+5)
        ld b,a
        ld a,(iy+1)
        ld e,a
        ld a,(__ssh)
        add a,e
        ld d,a
        cp c
        jp c,.out
        jp z,.out
        ld a,e
        cp b
        jp nc,.out
        ld a,e
        cp c
        jr nc,.y0
        ld a,c
.y0     ld (__sy0),a
        ld a,d
        cp b
        jr c,.y1
        ld a,b
.y1     ld hl,__sy0
        sub (hl)
        ld (__syn),a                    ; lines
        ; source: images + offset + (y0 - y) * w + (x0 - x)
        ld a,(__sy0)
        sub (iy+1)
        ld l,a
        ld a,(__ssw)
        ld c,a
        call __scmul
        ld a,(__sx0)
        sub (iy+0)
        ld e,a
        ld d,0
        add hl,de
        pop de
        add hl,de
        ld de,(__scn+6)
        add hl,de
        push hl                         ; src
        ; destination: buf + (y0 - ry) * W + (x0 - rx)
        ld a,(__sy0)
        ld hl,__sry
        sub (hl)
        ld l,a
        ld a,(__scw)
        ld c,a
        call __scmul
        ld a,(__sx0)
        ld de,__srx
        ex de,hl
        sub (hl)
        ex de,hl
        ld e,a
        ld d,0
        add hl,de
        ld de,(__scn+12)
        add hl,de
        ex de,hl                        ; DE = dst
        pop hl                          ; HL = src
        exx
        ld de,(__smk)                   ; DE' = the masks
        exx
        ld a,(__syn)
        ld b,a
.line   push bc
        push hl
        push de
        ld a,(__sxn)
        ld b,a
.byte   ld a,(hl)                       ; the screen's bits stay where the picture has pen 0
        inc hl
        or a
        jr z,.skip
        ld c,a
        exx                             ; (A goes along) hdr + 16 + byte: its mask
        ld l,a
        ld h,0
        add hl,de
        ld a,(hl)
        exx
        ex de,hl
        and (hl)
        or c
        ld (hl),a
        ex de,hl
.skip   inc de
        djnz .byte
        pop de
        ex de,hl
        ld a,(__scw)
        ld c,a
        ld b,0
        add hl,bc
        ex de,hl
        pop hl
        ld a,(__ssw)
        ld c,a
        ld b,0
        add hl,bc
        pop bc
        djnz .line
        ret
.out    pop de
        ret
__scn:  ds 18,LX_V                           ; the arguments, then the run's length
__scd:  ds 2,LX_V
__scr:  ds 1,LX_V
__scc:  ds 1,LX_V
__sc0:  ds 1,LX_V
__scw:  ds 2,LX_V
__scwd: ds 2,LX_V
__scm:  ds 2,LX_V
__scb:  ds 2,LX_V
__srx:  ds 1,LX_V
__sry:  ds 1,LX_V
__ssw:  ds 1,LX_V
__ssh:  ds 1,LX_V
__sx0:  ds 1,LX_V
__sxn:  ds 1,LX_V
__sy0:  ds 1,LX_V
__syn:  ds 1,LX_V
__smk:  ds 2,LX_V
__sdsh: ds 1,LX_V                            ; tile w: its shifts + 1 (0: not a power of two)
__swh:  ds 1,LX_V                            ; w * h (0: more than a byte)
__sna:  ds 1,LX_V                            ; sprites in __sal (255: too many)
SC_ACT  equ 80
__sal:  ds 4 * SC_ACT,LX_V                   ; the sprites in use, in the list's order: slot, y0, y1
__salp: ds 2,LX_V
endif

ifused _gfx_glyphs                      ; void gfx_glyphs(int at, char *hdr, char *font, char *text, int n, char *buf,
_gfx_glyphs:                            ;   int stride)   LinCPC.Graphics.Font: n glyphs of text (their numbers)
        push ix                         ; on the screen at `at`, by way of buf (n * w * h bytes); at = -1: only
        ld hl,4                         ; into buf, a line every `stride` bytes. hdr: h (lines a glyph), w
        add hl,sp                       ; (bytes a glyph), pixels a byte (2, 4, 8), -, then the byte for each
        ld de,__gfa                     ; pattern of that many pixels (ink, paper). font: h bytes a glyph, a
        ld bc,14                        ; row each, the leftmost pixel in bit 7.
        ldir
        ld ix,(__gfa+2)                 ; hdr
        ld hl,(__gfa+2)
        ld de,4
        add hl,de
        ld (__gfp),hl                   ; the bytes for the patterns
        ld hl,(__gfa+0)
        inc hl
        ld a,h
        or l
        ld hl,(__gfa+12)
        jr z,.str                       ; (into memory: its stride)
        ld a,(__gfa+8)                  ; the line: n * w bytes
        ld l,a
        ld c,(ix+1)
        call __gfmul
.str    ld (__gfs),hl
        ld hl,(__gfa+10)
        ld (__gfb),hl                   ; where the glyph goes in buf
        ld hl,(__gfa+6)
        ld (__gft),hl
        xor a                           ; two pixels a byte and a glyph of whole pairs of bytes (Mode 0's
        ld (__gff),a                    ; fonts): a table of the two bytes for each 4 bits of a row, made
        ld a,(ix+2)                     ; now from the 4 patterns, and a row is two lookups a pair
        cp 2
        jr nz,.slow
        ld a,(ix+1)
        rra
        jr c,.slow
        ld (__gff),a                    ; (the pairs a row)
        ld hl,__gft2
        ld c,0
.tab    ld a,c
        rrca
        rrca
        call .pat
        ld a,c
        call .pat
        inc c
        bit 4,c
        jr z,.tab
.slow   ld a,(__gfa+8)
        or a
        jp z,.done
        ld b,a
.glyph  push bc
        ld hl,(__gft)                   ; its rows: font + glyph * h
        ld l,(hl)
        ld h,0
        ld a,(ix+0)
        cp 8
        jr nz,.mul
        add hl,hl
        add hl,hl
        add hl,hl
        jr .rows
.mul    ld c,a
        call __gfmul
.rows   ld de,(__gfa+4)
        add hl,de
        ex de,hl                        ; DE = its rows
        ld hl,(__gfb)
        ld b,(ix+0)
        ld a,(__gff)
        or a
        jr z,.row
.frow   push bc                         ; the table's way: B the rows left
        push hl
        ld a,(de)
        inc de
        push de
        ld c,a
        ld a,(__gff)
        ld b,a
.pair   ld a,c                          ; the top 4 bits, times 2, into the table (32 bytes)
        rrca
        rrca
        rrca
        and #1E
        ld de,__gft2
        add a,e
        ld e,a
        adc a,d
        sub e
        ld d,a
        ld a,(de)
        ld (hl),a
        inc hl
        inc de
        ld a,(de)
        ld (hl),a
        inc hl
        ld a,c
        add a,a
        add a,a
        add a,a
        add a,a
        ld c,a
        djnz .pair
        pop de
        pop hl
        ld bc,(__gfs)
        add hl,bc
        pop bc
        djnz .frow
        jr .next
.pat    push hl                         ; (HL) = the byte of pattern A & 3; HL on
        and 3
        ld hl,(__gfp)
        add a,l
        ld l,a
        adc a,h
        sub l
        ld h,a
        ld a,(hl)
        pop hl
        ld (hl),a
        inc hl
        ret
.row    push bc                         ; B: the rows left
        push hl                         ; where the row goes
        ld a,(de)                       ; the row's bits
        inc de
        push de
        ld c,a
        ld a,(ix+1)
        ld (__gfk),a                    ; bytes a glyph
.byte   ld b,(ix+2)                     ; the next pixels a byte holds: the pattern
        xor a
.bit    sla c
        rla
        djnz .bit
        ld de,(__gfp)                   ; its byte: hdr + 4 + pattern
        add a,e
        ld e,a
        adc a,d
        sub e
        ld d,a
        ld a,(de)
        ld (hl),a
        inc hl
        ld a,(__gfk)
        dec a
        ld (__gfk),a
        jr nz,.byte
        pop de
        pop hl
        ld bc,(__gfs)
        add hl,bc
        pop bc
        djnz .row
.next   ld hl,(__gfb)
        ld e,(ix+1)
        ld d,0
        add hl,de
        ld (__gfb),hl
        ld hl,(__gft)
        inc hl
        ld (__gft),hl
        pop bc
        dec b
        jp nz,.glyph
        ld hl,(__gfa+0)                 ; on the screen, unless -1
        inc hl
        ld a,h
        or l
        jr z,.done
        ld de,(__gfa+0)
        ld hl,(__gfa+10)
        ld a,(__gfs)
        ld b,a
        ld c,(ix+0)
        call GFX_BLIT
.done   pop ix
        ret
__gfmul:                                ; HL = L * C
        push de
        push bc
        ld e,l
        ld d,0
        ld hl,0
        ld b,8
.m      add hl,hl
        sla c
        jr nc,.n
        add hl,de
.n      djnz .m
        pop bc
        pop de
        ret
__gfa:  ds 14,LX_V
__gfs:  ds 2,LX_V
__gfb:  ds 2,LX_V
__gft:  ds 2,LX_V
__gfk:  ds 1,LX_V
__gfp:  ds 2,LX_V
__gff:  ds 1,LX_V
__gft2: ds 32,LX_V
endif

ifused _gfx_unrle                       ; char *gfx_unrle(char *src, char *end, char *dst, int room)
_gfx_unrle:                             ; LinCPC.Graphics.Rle: one line of a run-length coded picture from src
        ld hl,2                         ; (up to end) into dst (room bytes): 1-127 that many bytes as they are,
        add hl,sp                       ; 129-255 the next byte (n - 128) times, 128 the end of the line, 0 the
        ld de,__ura                     ; end of the picture. -> where the next line starts; 0 at the end of
        ld bc,8                         ; the picture; 1 if the line goes beyond end or room.
        ldir
        ld hl,(__ura)                   ; HL the source, DE the destination
        ld de,(__ura+4)
.tok    ld bc,(__ura+2)
        or a
        sbc hl,bc
        add hl,bc
        jr nc,.bad                      ; at the end of the source inside the line
        ld a,(hl)
        inc hl
        or a
        jr z,.end
        cp 128
        ret z                           ; the end of the line: HL is where the next one starts
        jr c,.lit
        and 127                         ; a run: the next byte, n times
        ld c,a
        ld b,0
        call .room
        jr c,.bad
        push bc
        ld bc,(__ura+2)
        or a
        sbc hl,bc
        add hl,bc
        pop bc
        jr nc,.bad
        ld a,(hl)
        inc hl
        ld (de),a
        inc de
        dec bc
        ld a,b
        or c
        jr z,.tok
        push hl
        ld h,d
        ld l,e
        dec hl
        ldir                            ; (from the byte before: the same byte on and on)
        pop hl
        jr .tok
.lit    ld c,a                          ; n bytes as they are
        ld b,0
        call .room
        jr c,.bad
        push hl
        add hl,bc
        push de
        ld de,(__ura+2)
        ex de,hl
        or a
        sbc hl,de                       ; the end - (the source + n): below 0, beyond the end
        pop de
        pop hl
        jr c,.bad
        ldir
        jr .tok
.end    ld hl,0
        ret
.bad    ld hl,1
        ret
.room   push hl                         ; room -= BC; CF if it is not there
        ld hl,(__ura+6)
        or a
        sbc hl,bc
        jr c,.full
        ld (__ura+6),hl
.full   pop hl
        ret
__ura:  ds 8,LX_V
endif
; ---- AES-128 (sdk/crypto/aes.h, with AES_ASM; plan item 211) -------------
; A round in one pass, a column at a time: the four bytes of the state that ShiftRows brings
; there, each with the round key before it and through the S-box into B, C, D, E, then
; MixColumns from those into the next state (a' = 2(a^b)^b^c^d ...). The round key after it
; is added by the round that follows. Two states, __aes_a and __aes_b, one after the other.
macro AESB,src,j,reg                    ; reg = S[src[j] ^ key[j]] (H: the S-box's page)
        ld a,({src}+{j})
        xor (ix+{j})
        ld l,a
        ld a,(hl)
        ld {reg},a
mend
macro AESMC,dst,k,r0,r1,r2,r3           ; dst[k] = 2(r0^r1)^r1^r2^r3 (H: x * 2's page)
        ld a,{r0}
        xor {r1}
        ld l,a
        ld a,(hl)
        xor {r1}
        xor {r2}
        xor {r3}
        ld ({dst}+{k}),a
mend
macro AESCOL,src,dst,col,j0,j1,j2,j3    ; a column of the next state
        AESB {src},{j0},b
        AESB {src},{j1},c
        AESB {src},{j2},d
        AESB {src},{j3},e
        inc h
        AESMC {dst},{col}*4,b,c,d,e
        AESMC {dst},{col}*4+1,c,d,b,e
        AESMC {dst},{col}*4+2,d,e,b,c
        AESMC {dst},{col}*4+3,e,b,c,d
        dec h
mend
macro AESROUND,src,dst                  ; a whole round but the key after it; IX on to that key
        AESCOL {src},{dst},0,0,5,10,15
        AESCOL {src},{dst},1,4,9,14,3
        AESCOL {src},{dst},2,8,13,2,7
        AESCOL {src},{dst},3,12,1,6,11
        ld de,16
        add ix,de
mend
macro AESLAST,j,k                       ; the last round: no MixColumns, the last key added
        ld a,(__aes_b+{j})
        xor (ix+{j})
        ld l,a
        ld a,(hl)
        xor (ix+16+{k})
        ld (__aes_a+{k}),a
mend

ifused _aes128_blka                     ; void aes128_blka(unsigned char *rk, unsigned char *in, unsigned char *out,
_aes128_blka:                           ;   unsigned char *tab)   one AES-128 block (aes.h): rk the 176 bytes of
        push ix                         ;   round keys, tab a page with the S-box and the next one with x * 2 in
        push iy                         ;   GF(2^8)
        ld hl,6
        add hl,sp
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        push de
        pop ix                          ; IX = the round keys
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        push de                         ; in
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        push de                         ; out
        inc hl
        ld a,(hl)
        ld (__aes_p),a                  ; the S-box's page
        pop bc
        pop hl
        push bc
        call __aesblk
        pop de
        ld hl,__aes_a
        ld bc,16
        ldir
        pop iy
        pop ix
        ret
endif
ifused _aes128_ctra                     ; void aes128_ctra(unsigned char *rk, unsigned char *cb, unsigned char *p, int n,
_aes128_ctra:                           ;   unsigned char *tab)   p ^= E(cb), E(cb + 1) ...: n bytes, whole blocks,
        push ix                         ;   n > 0; cb's last 4 bytes count up (big endian), as GCM's counter
        push iy
        ld hl,6
        add hl,sp
        ld de,__actr
        ld bc,8
        ldir                            ; rk, cb, p, n
        inc hl
        ld a,(hl)
        ld (__aes_p),a
.blk    ld ix,(__actr)
        ld hl,(__actr+2)
        call __aesblk
        ld hl,(__actr+4)                ; p ^= the block
        ld de,__aes_a
        ld b,16
.x      ld a,(de)
        xor (hl)
        ld (hl),a
        inc hl
        inc de
        djnz .x
        ld (__actr+4),hl
        ld hl,(__actr+2)                ; the counter on
        ld de,15
        add hl,de
        ld b,4
.c      inc (hl)
        jr nz,.c1
        dec hl
        djnz .c
.c1     ld hl,(__actr+6)
        ld de,-16
        add hl,de
        ld (__actr+6),hl
        ld a,h
        or l
        jr nz,.blk
        pop iy
        pop ix
        ret
__actr: ds 8,LX_V
endif
ifused __aesblk                         ; IX = the round keys, HL = the block: E(K, it) to __aes_a; a block
__aesblk:                               ;   about 4.4 ms
        ld de,__aes_a
        ld bc,16
        ldir
        ld a,(__aes_p)
        ld h,a
        ld iyl,5                        ; rounds 1 to 9: one, then four pairs
        jp .second
.pair   AESROUND __aes_b,__aes_a
.second AESROUND __aes_a,__aes_b
        dec iyl
        jp nz,.pair
        AESLAST 0,0
        AESLAST 5,1
        AESLAST 10,2
        AESLAST 15,3
        AESLAST 4,4
        AESLAST 9,5
        AESLAST 14,6
        AESLAST 3,7
        AESLAST 8,8
        AESLAST 13,9
        AESLAST 2,10
        AESLAST 7,11
        AESLAST 12,12
        AESLAST 1,13
        AESLAST 6,14
        AESLAST 11,15
        ret
__aes_a: ds 16,LX_V
__aes_b: ds 16,LX_V
__aes_p: ds 1,LX_V
endif
ifused _ghash_mula                      ; void ghash_mula(unsigned char *x, unsigned char *tab)   x = x * H in
_ghash_mula:                            ;   GCM's GF(2^128), by Shoup's 4 bits at a time (aes.h's ghash_table:
        push ix                         ;   tab is the 16 multiples of H, 16 bytes each, then 16 words of the
        ld hl,4                         ;   reduction, high byte first, then 16 bytes for Z). From x's last
        add hl,sp                       ;   byte to its first, low nibble then high: Z >> 4 (RRD along the 16
        ld e,(hl)                       ;   bytes), what fell out reduced into Z's first two, Z ^= M[nibble]
        inc hl
        ld d,(hl)
        inc hl
        ld (__gh_x),de
        ld e,(hl)
        inc hl
        ld d,(hl)
        push de
        pop ix                          ; IX = tab
        ld hl,288
        add hl,de
        ld (__gh_z),hl
        ld b,16
        xor a
.clr    ld (hl),a
        inc hl
        djnz .clr
        ld hl,(__gh_x)
        ld de,15
        add hl,de
        ld (__gh_p),hl                  ; the byte of x, from the last
        ld a,16
        ld (__gh_n),a
.byte   ld hl,(__gh_p)
        ld a,(hl)
        and 15
        call .nib
        ld hl,(__gh_p)
        ld a,(hl)
        rrca
        rrca
        rrca
        rrca
        and 15
        call .nib
        ld hl,(__gh_p)
        dec hl
        ld (__gh_p),hl
        ld hl,__gh_n
        dec (hl)
        jr nz,.byte
        ld hl,(__gh_z)
        ld de,(__gh_x)
        ld bc,16
        ldir
        pop ix
        ret
.nib    add a,a                         ; A = the nibble: M[A] is at tab + 16 A
        add a,a
        add a,a
        add a,a
        ld (__gh_m),a
        ld hl,(__gh_z)                  ; Z >> 4
        xor a
        rrd
        inc hl
        rrd
        inc hl
        rrd
        inc hl
        rrd
        inc hl
        rrd
        inc hl
        rrd
        inc hl
        rrd
        inc hl
        rrd
        inc hl
        rrd
        inc hl
        rrd
        inc hl
        rrd
        inc hl
        rrd
        inc hl
        rrd
        inc hl
        rrd
        inc hl
        rrd
        inc hl
        rrd
        add a,a                         ; what fell out: its word of the reduction, into Z[0], Z[1]
        ld e,a
        ld d,0
        push ix
        pop hl
        inc h                           ; tab + 256
        add hl,de
        ld de,(__gh_z)
        ld a,(de)
        xor (hl)
        ld (de),a
        inc hl
        inc de
        ld a,(de)
        xor (hl)
        ld (de),a
        dec de
        ld a,(__gh_m)                   ; Z ^= M[nibble]
        push ix
        pop hl
        add a,l
        ld l,a
        jr nc,.m
        inc h
.m
        ld a,(de)
        xor (hl)
        ld (de),a
        inc hl
        inc de
        ld a,(de)
        xor (hl)
        ld (de),a
        inc hl
        inc de
        ld a,(de)
        xor (hl)
        ld (de),a
        inc hl
        inc de
        ld a,(de)
        xor (hl)
        ld (de),a
        inc hl
        inc de
        ld a,(de)
        xor (hl)
        ld (de),a
        inc hl
        inc de
        ld a,(de)
        xor (hl)
        ld (de),a
        inc hl
        inc de
        ld a,(de)
        xor (hl)
        ld (de),a
        inc hl
        inc de
        ld a,(de)
        xor (hl)
        ld (de),a
        inc hl
        inc de
        ld a,(de)
        xor (hl)
        ld (de),a
        inc hl
        inc de
        ld a,(de)
        xor (hl)
        ld (de),a
        inc hl
        inc de
        ld a,(de)
        xor (hl)
        ld (de),a
        inc hl
        inc de
        ld a,(de)
        xor (hl)
        ld (de),a
        inc hl
        inc de
        ld a,(de)
        xor (hl)
        ld (de),a
        inc hl
        inc de
        ld a,(de)
        xor (hl)
        ld (de),a
        inc hl
        inc de
        ld a,(de)
        xor (hl)
        ld (de),a
        inc hl
        inc de
        ld a,(de)
        xor (hl)
        ld (de),a
        ret
__gh_x: ds 2,LX_V
__gh_z: ds 2,LX_V
__gh_p: ds 2,LX_V
__gh_n: ds 1,LX_V
__gh_m: ds 1,LX_V
endif
ifused _ghash_mul8a                     ; void ghash_mul8a(unsigned char *x, unsigned char *tab)   x = x * H by
_ghash_mul8a:                           ;   Shoup's 8 bits at a time (aes.h's ghash_table8): tab at the start of
        push ix                         ;   a page, the 256 multiples of H (16 pages), the reduction's high and
        ld hl,4                         ;   low bytes (a page each), then Z in 32 bytes. From x's last byte to
        add hl,sp                       ;   its first: Z >> 8, the byte that fell out reduced into Z[0], Z[1],
        ld e,(hl)                       ;   Z ^= M[the byte]. Z >> 8 is Z one byte lower in its 32 (plan
        inc hl                          ;   item 211: no LDDR): it starts at 16 and ends at 0
        ld d,(hl)
        inc hl
        ld (__g8_x),de
        ld a,(hl)
        inc hl
        ld a,(hl)
        call __g8mul
        pop ix
        ret
endif
ifused _ghash8_blocksa                  ; void ghash8_blocksa(unsigned char *x, unsigned char *c, int n,
_ghash8_blocksa:                        ;   unsigned char *tab)   for each 16 bytes of c (n > 0, whole blocks):
        push ix                         ;   x ^= them, x = x * H, as _ghash_mul8a
        ld hl,4
        add hl,sp
        ld de,__g8_x
        ld bc,6
        ldir                            ; x, c, n
        inc hl
        ld a,(hl)
        ld (__g8_t),a
.blk    ld hl,(__g8_c)
        ld de,(__g8_x)
        ld b,16
.x      ld a,(de)
        xor (hl)
        ld (de),a
        inc hl
        inc de
        djnz .x
        ld (__g8_c),hl
        ld a,(__g8_t)
        call __g8mul
        ld hl,(__g8_n)
        ld de,-16
        add hl,de
        ld (__g8_n),hl
        ld a,h
        or l
        jr nz,.blk
        pop ix
        ret
endif
ifused __g8mul                          ; A = tab's page, __g8_x = x: x = x * H
__g8mul:
        ld ixl,a                        ; IXL = tab's page
        add a,16
        ld ixh,a                        ; IXH = the reduction's (high bytes)
        add a,2
        ld h,a
        ld l,16
        ld b,16
        xor a
.clr    ld (hl),a                       ; Z = 0, at 16
        inc l
        djnz .clr
        dec l                           ; HL -> Z[15]
        ld de,(__g8_x)
        ex de,hl
        ld bc,15
        add hl,bc
        ld b,h
        ld c,l                          ; BC -> x's last byte
        ex de,hl
.byte   ld e,(hl)                       ; what falls out: Z[15]
        ld a,l
        sub 16
        ld l,a                          ; Z one byte lower: L at its new Z[0]
        ld d,ixh
        ld a,(de)
        ld (hl),a                       ; Z[0] = the reduction's high byte
        inc d
        inc l
        ld a,(de)
        xor (hl)
        ld (hl),a                       ; Z[1] ^= its low byte
        dec l
        ld a,(bc)                       ; M[x's byte]: page tab + byte / 16, byte * 16 in it
        dec bc
        rrca
        rrca
        rrca
        rrca
        ld e,a
        and 15
        add a,ixl
        ld d,a
        ld a,e
        and #F0
        ld e,a
        repeat 15
        ld a,(de)
        xor (hl)
        ld (hl),a
        inc e
        inc l
        rend
        ld a,(de)
        xor (hl)
        ld (hl),a                       ; (L at Z[15] again)
        ld a,l
        cp 15
        jp nz,.byte
        ld l,0
        ld de,(__g8_x)
        ld bc,16
        ldir
        ret
__g8_x: ds 2,LX_V                       ; (x, c and n one after the other: _ghash8_blocksa copies them)
__g8_c: ds 2,LX_V
__g8_n: ds 2,LX_V
__g8_t: ds 1,LX_V
endif
