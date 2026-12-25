;=============================================================================
; LinCPC - shared definitions (constants, structure offsets, macros)
;=============================================================================
; Memory map (see docs/ARCHITECTURE.md):
;   #0000-#3FFF  LOW   base RAM page 0  kernel core, always mapped
;   #4000-#7FFF  WIN   bank window      code banks / data banks
;   #8000-#BFFF  HIGH  base RAM page 2  per-process areas, always mapped
;   #C000-#FFFF  SCR   base RAM page 3  Mode 2 screen, always mapped
; With a RAM expansion the screen moves to base RAM page 1 (seen through
; the window, low/term.asm) and HIGH runs from #8000 to #FEFF: 127 pages.
;=============================================================================

LINCPC_VER_MAJ  equ 0
LINCPC_VER_MIN  equ 9

WIN_BASE        equ #4000
HIGH_BASE       equ #8000
SCR_BASE        equ #C000       ; at boot; scr_hi holds where it is
HIGH_MAXPG      equ 127         ; HIGH pages with the screen in base page 1
FONT_BASE       equ #3C00       ; 128 glyphs x 8 bytes, page aligned
BANK_HDR        equ #7F00       ; page 63 of every bank: page table
BANK_SIG        equ #7FFE       ; bank detection signature
CODE_LIMIT      equ #7F00       ; code banks may use #4000-#7EFF
LOW_SIZE        equ #2400       ; stored part of the kernel core (code+const)
INITRD_PAGE     equ 0           ; the loader leaves the seed root file system
INITRD_PAGES    equ 26          ; at the start of base RAM page 1 (bank 0);
                                ; kinit may move it to the pool (seed_pg)
SEED_PAGES      equ 19          ; what of it is the file system. Behind it: code for a
SX_BASE         equ #7900       ; RAM expansion, SX_PAGES of it for SX_BASE in kernel bank
SX_PAGES        equ 5           ; 1, the rest for SY_BASE in bank 2: they move there when
SY_BASE         equ #7A00       ; the boot's code has run (u1/shx.asm, k1/sxmove.asm)

; ---- Gate Array -------------------------------------------------------------
GA_M2_ROMOFF    equ #8E         ; mode 2, lower+upper ROM disabled
GA_M2_UROM      equ #86         ; mode 2, upper ROM enabled
GA_M2_LROM      equ #8A         ; mode 2, lower ROM enabled
BANK_BASE       equ #C0         ; window = base RAM page 1
BANK_K1         equ #C4
BANK_K2         equ #C5
BANK_U1         equ #C6
BANK_U2         equ #C7

; ---- limits -----------------------------------------------------------------
NPROC           equ 24
NFILE           equ 40
NFD             equ 8
NTERM           equ 14          ; 0-5 = tty1-6, 6-13 = pts0-7 (windows)
NVT             equ 6
NWIN            equ 8
NDESK           equ 4
NMOUNT          equ 8
NPIPE           equ 6
NSOCK           equ 4           ; M4 sockets 1..4
NINODE          equ 240         ; (below 256: compared as a byte; 15 pages of the table at most, taken as used)
GONE_MAX        equ 160             ; bytes of paths removed between two saves (k1/vfs.asm)
LD_NRUN         equ 48                  ; runs of pages that programs hold
MAXBANK         equ 255         ; base RAM page 1 + 254 banks (4MB)
PATHMAX         equ 64
HZ              equ 50

; ---- process table entry ----------------------------------------------------
P_STATE         equ 0
P_PID           equ 1
P_PPID          equ 2
P_PGID          equ 3
P_FLAGS         equ 4
P_NICE          equ 5           ; nice+20 (0..39)
P_SLICE         equ 6
P_INK           equ 7           ; saved in_kernel
P_SP            equ 8           ; saved stack pointer (2)
P_BANK          equ 10          ; saved window bank
P_UBANK         equ 11          ; user's window bank at syscall entry
P_AREA          equ 12          ; first HIGH page of the process area
P_APAGES        equ 13          ; pages in the area
P_WCHAN         equ 14          ; wait channel (2)
P_TIMER         equ 16          ; jiffies countdown (2)
P_SIG           equ 18          ; pending fatal signal
P_SIGIGN        equ 19          ; ignore mask
P_XCODE         equ 20          ; exit status
P_TIME          equ 21          ; cpu jiffies (3)
P_TTY           equ 24          ; controlling terminal (#FF none)
P_WSID          equ 25          ; desktop 1-4, 0 = none (plain VT)
P_RUID          equ 26
P_EUID          equ 28
P_RGID          equ 30
P_EGID          equ 32
P_GROUPS        equ 34          ; 4 supplementary gids (#FFFF = unused)
P_UMASK         equ 42
P_FDS           equ 44          ; NFD file table indexes (#FF closed)
P_NAME          equ 52          ; 8 chars
P_STOPSIG       equ 60
P_START         equ 61          ; start time, seconds of uptime (2)
P_PROG          equ 63          ; builtin program index
P_SIZE          equ 64

ST_FREE         equ 0
ST_RUNNING      equ 1
ST_READY        equ 2
ST_SLEEPING     equ 3
ST_BLOCKED      equ 4
ST_ZOMBIE       equ 5

PF_STOPPED      equ 0           ; bit numbers in P_FLAGS
PF_TIMEOUT      equ 1
PF_INTR         equ 2           ; sleep interrupted by a signal
PF_WAITED       equ 3           ; stop already reported to parent
PF_KTHREAD      equ 4

; ---- process area (HIGH) header; IY points at U_USER -------------------------
U_CWD           equ 0           ; 48 bytes absolute path
U_ERRNO         equ 48          ; set by perror: the program's status is 1
U_ARGP          equ 49
U_LIBBUF        equ 51          ; scratch pointer for libc
U_KTMP          equ 53          ; 3 bytes of per-process kernel scratch
U_USER          equ 56
UY_ERRNO        equ U_ERRNO-U_USER      ; as IY displacement
UY_CWD          equ U_CWD-U_USER

; ---- open file table entry ---------------------------------------------------
F_TYPE          equ 0
F_FLAGS         equ 1
F_REF           equ 2
F_ID            equ 3           ; inode / device / pipe / socket / m4 fd (2)
F_POS           equ 5           ; position (2)
F_AUX           equ 7
F_SIZE          equ 8

FT_FREE         equ 0
FT_RAMFS        equ 1
FT_DEV          equ 2
FT_PIPE         equ 3
FT_PROC         equ 4
FT_BIN          equ 5
FT_M4           equ 6
FT_SOCK         equ 7
FT_M4DIR        equ 8
FT_CPM          equ 9
FT_CPMDIR       equ 10

O_RDONLY        equ 1
O_WRONLY        equ 2
O_RDWR          equ 3
O_CREAT         equ 4
O_TRUNC         equ 8
O_APPEND        equ 16
O_DIR           equ 32
O_EXCL          equ 64

; ---- inode (ramfs, 16 bytes) ------------------------------------------------
I_MODE          equ 0
I_UID           equ 2
I_GID           equ 4
I_SIZE          equ 6
I_MTIME         equ 8
I_FIRST         equ 12
I_NLINK         equ 14
I_AUX           equ 15
I_SIZEOF        equ 16

S_IFMT          equ #F000
S_IFDIR         equ #4000
S_IFREG         equ #8000
S_IFCHR         equ #2000
S_IFIFO         equ #1000
S_ISUID         equ #0800
S_ISGID         equ #0400
S_ISVTX         equ #0200

; ---- stat buffer (16 bytes) --------------------------------------------------
ST_MODE         equ 0
ST_UID          equ 2
ST_GID          equ 4
ST_SIZE         equ 6           ; 4 bytes
ST_MTIME        equ 10          ; 4 bytes (FAT style date:time)
ST_NLINK        equ 14
ST_FS           equ 15

; ---- filesystem types ---------------------------------------------------------
FS_RAMFS        equ 1
FS_DEVFS        equ 2
FS_PROCFS       equ 3
FS_BINFS        equ 4
FS_M4FS         equ 5
FS_CPMFS        equ 6

; ---- terminal structure (LOW) --------------------------------------------------
T_FLAGS         equ 0
T_W             equ 1
T_H             equ 2
T_SX            equ 3           ; screen column of cell 0,0
T_SY            equ 4           ; screen row of cell 0,0
T_X             equ 5
T_Y             equ 6
T_BANK          equ 7           ; bank descriptor of the far block
T_BUF           equ 8           ; far block address (2): +0 inq, +64 line, +128 cells
T_ESC           equ 10
T_P1            equ 11
T_P2            equ 12
T_ATTR          equ 13          ; #00 or #80 (inverse)
T_IQH           equ 14
T_IQT           equ 15
T_LLEN          equ 16
T_LRDY          equ 17
T_PGID          equ 18          ; foreground process group
T_UID           equ 19          ; owner (2)
T_MODE          equ 21          ; device permission bits (2)
T_LFLAGS        equ 23          ; line discipline flags
T_SAVX          equ 24
T_SAVY          equ 25
T_CP            equ 26          ; current cell pointer (2)
T_DESK          equ 28          ; desktop 1-4 (windows), 0 for VTs
DESK_REMOTE     equ #80         ; ... or a remote terminal: no screen, its
T_OH            equ T_SAVX      ; output waits on a ring in its far block
T_OT            equ T_SAVY      ; (head and tail) for the server of the line
T_ZORD          equ 29          ; z order (higher = nearer)
T_LOGIN         equ 30          ; uid+1 low byte marker: 0 = nobody logged in
T_BIDX          equ 31          ; bank table index of the far block
T_SIZE          equ 32

TF_USED         equ 0           ; bit numbers in T_FLAGS
TF_VISIBLE      equ 1
TF_CURSOR       equ 2           ; cursor enabled
TF_CURDRAWN     equ 3
TF_FULLVIS      equ 4           ; window not obscured
TF_DIRTY        equ 5
TF_MINIMIZED    equ 6
TF_EOF          equ 7

TL_ICANON       equ 0           ; bit numbers in T_LFLAGS
TL_ECHO         equ 1
TL_ISIG         equ 2
TL_MASK         equ 3           ; echo '*' instead of the character
TL_NDELAY       equ 4           ; raw reads return at once when empty

CH_EQ           equ 61          ; '=' and '~' as numbers: RASM takes these
CH_TILDE        equ 126         ; two for operators even inside quotes
COOKED          equ (1<<TL_ICANON)|(1<<TL_ECHO)|(1<<TL_ISIG)

TB_INQ          equ 0           ; offsets in a terminal far block
TB_LINE         equ 64
TB_CELLS        equ 128
INQ_SIZE        equ 64
LINE_MAX        equ 62

; ---- signals --------------------------------------------------------------------
SIGHUP          equ 1
SIGINT          equ 2
SIGQUIT         equ 3
SIGTRAP         equ 5           ; a breakpoint (RST #30): stops a traced process, ends another
SIGKILL         equ 9
SIGTERM         equ 15
SIGCONT         equ 18
SIGSTOP         equ 19
SIGTSTP         equ 20

; ---- errno ----------------------------------------------------------------------
EPERM           equ 1
ENOENT          equ 2
ESRCH           equ 3
EINTR           equ 4
EIO             equ 5
ENXIO           equ 6
E2BIG           equ 7
ENOEXEC         equ 8
EBADF           equ 9
ECHILD          equ 10
EAGAIN          equ 11
ENOMEM          equ 12
EACCES          equ 13
EBUSY           equ 16
EEXIST          equ 17
EXDEV           equ 18
ENODEV          equ 19
ENOTDIR         equ 20
EISDIR          equ 21
EINVAL          equ 22
ENFILE          equ 23
EMFILE          equ 24
ENOTTY          equ 25
ENOSPC          equ 28
ESPIPE          equ 29
EROFS           equ 30
EPIPE           equ 32
ENAMETOOLONG    equ 36
ENOSYS          equ 38
ENOTEMPTY       equ 39
ENETDOWN        equ 40
ECONNREFUSED    equ 41
ETIMEDOUT       equ 42
EHOSTUNREACH    equ 43
EPROTO          equ 44
EADDRINUSE      equ 45
ENOTCONN        equ 46
EMAX            equ 46

; ---- system calls -----------------------------------------------------------------
NR_EXIT        equ 0
NR_SPAWN       equ 1
NR_WAIT        equ 2
NR_GETPID      equ 3
NR_KILL        equ 4
NR_SLEEP       equ 5
NR_OPEN        equ 6
NR_CLOSE       equ 7
NR_READ        equ 8
NR_WRITE       equ 9
NR_DUP2        equ 10
NR_PIPE        equ 11
NR_STAT        equ 12
NR_FSTAT       equ 13
NR_CHDIR       equ 14
NR_MKDIR       equ 15
NR_UNLINK      equ 16
NR_RMDIR       equ 17
NR_RENAME      equ 18
NR_CHMOD       equ 19
NR_CHOWN       equ 20
NR_READDIR     equ 21
NR_GETUID      equ 22
NR_GETGID      equ 23
NR_SETUID      equ 24
NR_SETGID      equ 25
NR_SETGROUPS   equ 26
NR_GETGROUPS   equ 27
NR_UMASK       equ 28
NR_TIME        equ 29
NR_STIME       equ 30
NR_UPTIME      equ 31
NR_IOCTL       equ 32
NR_MOUNT       equ 33
NR_UMOUNT      equ 34
NR_SYSINFO     equ 35
NR_NICE        equ 36
NR_VT          equ 37
NR_WM          equ 38
NR_SOCKET      equ 39
NR_CONNECT     equ 40
NR_BIND        equ 41
NR_LISTEN      equ 42
NR_ACCEPT      equ 43
NR_RESOLVE     equ 44
NR_NETINFO     equ 45
NR_NETCFG      equ 46
NR_EXEC        equ 47
NR_SIGNAL      equ 48
NR_SETPGID     equ 49
NR_SIGEXIT     equ 50
NR_KLOG        equ 51
NR_YIELD       equ 52
NR_SEEK        equ 53
NR_SYNC        equ 54
NR_REBOOT      equ 55
NR_SWAP        equ 56
NR_PTRACE      equ 57
NR_GFX         equ 58
NR_SND         equ 59
NR_LANG        equ 60
NR_DESK        equ 61
NR_ROMREAD     equ 62
NSYS            equ 63

; system call 61, the desktop's module (k2/disp.asm sys_desk, src/desk/kmod.asm)
DESK_PAGES      equ 0           ; root: B pages for the module -> HL = their window address
DESK_PUT        equ 1           ; root: BC bytes from HL to offset DE of them
DESK_ON         equ 2           ; root
DESK_OFF        equ 3           ; root
DESK_JOIN       equ 4           ; B = pages (1-4): a mailbox of 4 messages a page
DESK_LEAVE      equ 5
DESK_SEND       equ 6           ; C = pid (0: the desktop), HL = message, B = length (1-62)
DESK_RECV       equ 7           ; HL = 64 bytes, DE = jiffies (0 none, -1 for ever) -> HL = length (sender first)
DESK_SERVER     equ 8           ; C = 1: the caller is the desktop; 0: HL = its pid
DESK_PICTURE    equ 9           ; B = banks (1-8), HL = B+5 bytes: their bank bytes, the screen's, &bank_set, &cur_bank
DESK_UNPICTURE  equ 10

; ---- gfx: a program takes the screen in Mode 0, 1 or 2 (k2/gfx.asm) ----------
GFX_OPEN        equ 0           ; C = mode: the screen is the caller's, blank
GFX_CLOSE       equ 1           ; back to the console, in Mode 2
GFX_INKS        equ 2           ; HL = 17 bytes: pens 0-15 and border, colours 0-26
GFX_WAIT        equ 3           ; the next frame: BC = 1 if the picture was lost
GFX_KEYS        equ 4           ; HL = 10 bytes: the keyboard matrix, 1 = down
GFX_SCROLL      equ 5           ; HL = start of the picture (CRTC, 0-2047)
GFX_STATE       equ 6           ; BC = 0 shown, 1 away, 2 not the caller's
GFX_PRESS       equ 7           ; HL = 10 bytes: the keys pressed since the last time (k1/proc.asm)
GFX_MOUSE       equ 8           ; -> HL = mouse counts across (+ right), DE = up, since the last time; C = buttons, B = down since
GFX_LOOK        equ 32          ; root, with a RAM expansion (k2/gfxmore.asm): HL = 16 bytes, the kernel's addresses
GFX_READ        equ 33          ; HL = 80 bytes from DE = a page, C = the offset in it
GFX_TYPE        equ 34          ; C = a character, as if typed
GFX_POINT       equ 35          ; HL = mouse counts across, DE = up (-128 to 127), C = buttons, as if the mouse had
GFX_PUSH        equ 36          ; HL = 10 bytes, the keys held down; C = the one pressed now (255: none), E = its modifiers
GFX_BLIT        equ #0068       ; LOW routines a program calls (user mode):
GFX_BLITM       equ #006B       ;   HL = source, DE = screen offset,
GFX_SAVE        equ #006E       ;   B = width in bytes, C = height in lines
GFX_FILL        equ #0071       ;   (fill: A = the byte; copy: HL = screen offset)
GFX_COPY        equ #0074

; ---- snd: the AY chip's three channels, from note queues (k2/snd.asm, low/snd.asm)
SND_PLAY        equ 0           ; C = channel 0-2, HL = notes (6 bytes each), B = count:
                                ;   BC = how many went into the queue
SND_STOP        equ 1           ; C = channels (bits 0-2): their queues dropped, silent
SND_BUSY        equ 2           ; C = channel: BC = notes left (the one playing counted)
SND_CLOSE       equ 3           ; silence, the sound is free for another program
SQ_N            equ 8           ; notes a channel's queue holds (a power of 2)

; ptrace requests (k1/trace.asm): A = request, C = pid, HL = address, DE = data -> BC
PT_ATTACH       equ 1           ; trace pid (and stop it)
PT_DETACH       equ 2           ; let it go on, untraced
PT_CONT         equ 3           ; let a stopped one go on
PT_STATUS       equ 4           ; -> 0 running; 1 stopped in user mode, 2 in the kernel (+ 256 * signal)
PT_WAIT         equ 5           ; the same once it has stopped (ESRCH: it ended)
PT_PEEK         equ 6           ; -> the byte at HL (code: E = its bank)
PT_POKE         equ 7           ; E = the byte, D = the bank of code
PT_GETREGS      equ 8           ; HL = 26 bytes: AF BC DE HL IX IY AF' BC' DE' HL' PC SP, bank, 0
PT_SETREGS      equ 9           ; HL = the same (SP and the bank are not changed)

; ioctl requests (terminals)
TIOCGFLAGS      equ 1           ; -> A = line flags
TIOCSFLAGS      equ 2           ; C = line flags
TIOCSPGRP       equ 3           ; C = pgid
TIOCGPGRP       equ 4
TIOCGWINSZ      equ 5           ; -> B = cols, C = rows
TIOCSLOGIN      equ 6           ; mark session owner (root): HL = uid, C = 1 login / 0 logout
TIOCGTTY        equ 7           ; -> A = terminal number
TIOCFLUSH       equ 8
TIOCRDOUT       equ 9           ; remote terminal (its owner, root): HL = buffer, C = its size -> A = bytes of output
TIOCSTI         equ 10          ; remote terminal (its owner, root): C = a character, as if typed
SIOCSTIMEO      equ 16          ; a socket: HL = jiffies connect, accept and read may wait (1: not at all, 0: no limit)
SIOCSWTIMEO     equ 17          ; a socket: C = how long write may wait, in units of 16 jiffies (0: no limit)

; sysinfo selectors
SI_MEM          equ 0
SI_PROC         equ 1           ; C = slot -> copy of the PCB
SI_TERM         equ 2           ; C = terminal -> copy of the terminal struct
SI_UNAME        equ 3
SI_BANK         equ 4
SI_MOUNT        equ 5
SI_HW           equ 6
SI_LOAD         equ 7
SI_STRERR       equ 8           ; C = errno -> message text

; wait flags
WNOHANG         equ 1
WUNTRACED       equ 2

;-----------------------------------------------------------------------------
; macros
;-----------------------------------------------------------------------------
macro SYS n
    rst #08
    db {n}
mend

; far call into another code bank (kernel mode only)
macro FARCALL lbl
    rst #10
    dw {lbl}
    db {page}{lbl} & #FF
mend

; print an inline, NUL terminated string on stdout (user mode)
macro SAY txt
    rst #18
    db {txt},0
mend

; kernel message (kernel mode, banked code may use it)
macro KMSG txt
    call kputs_inline
    db {txt},0
mend
