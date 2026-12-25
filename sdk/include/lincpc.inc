; LinCPC SDK - the kernel's numbers (written by tools/mksdk.py from
; src/defs.asm: do not edit)

HZ              equ 50    
U_CWD           equ 0       ; 48 bytes absolute path
U_ERRNO         equ 48      ; set by perror: the program's status is 1
U_ARGP          equ 49    
U_LIBBUF        equ 51      ; scratch pointer for libc
U_KTMP          equ 53      ; 3 bytes of per-process kernel scratch
U_USER          equ 56    
UY_ERRNO        equ -8      ; as IY displacement
UY_CWD          equ -56   
O_RDONLY        equ 1     
O_WRONLY        equ 2     
O_RDWR          equ 3     
O_CREAT         equ 4     
O_TRUNC         equ 8     
O_APPEND        equ 16    
O_DIR           equ 32    
O_EXCL          equ 64    
S_IFMT          equ 61440 
S_IFDIR         equ 16384 
S_IFREG         equ 32768 
S_IFCHR         equ 8192  
S_IFIFO         equ 4096  
TL_ICANON       equ 0       ; bit numbers in T_LFLAGS
TL_ECHO         equ 1     
TL_ISIG         equ 2     
TL_MASK         equ 3       ; echo '*' instead of the character
TL_NDELAY       equ 4       ; raw reads return at once when empty
COOKED          equ 7     
SIGHUP          equ 1     
SIGINT          equ 2     
SIGQUIT         equ 3     
SIGTRAP         equ 5       ; a breakpoint (RST #30): stops a traced process, ends another
SIGKILL         equ 9     
SIGTERM         equ 15    
SIGCONT         equ 18    
SIGSTOP         equ 19    
SIGTSTP         equ 20    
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
NR_EXIT         equ 0     
NR_SPAWN        equ 1     
NR_WAIT         equ 2     
NR_GETPID       equ 3     
NR_KILL         equ 4     
NR_SLEEP        equ 5     
NR_OPEN         equ 6     
NR_CLOSE        equ 7     
NR_READ         equ 8     
NR_WRITE        equ 9     
NR_DUP2         equ 10    
NR_PIPE         equ 11    
NR_STAT         equ 12    
NR_FSTAT        equ 13    
NR_CHDIR        equ 14    
NR_MKDIR        equ 15    
NR_UNLINK       equ 16    
NR_RMDIR        equ 17    
NR_RENAME       equ 18    
NR_CHMOD        equ 19    
NR_CHOWN        equ 20    
NR_READDIR      equ 21    
NR_GETUID       equ 22    
NR_GETGID       equ 23    
NR_SETUID       equ 24    
NR_SETGID       equ 25    
NR_SETGROUPS    equ 26    
NR_GETGROUPS    equ 27    
NR_UMASK        equ 28    
NR_TIME         equ 29    
NR_STIME        equ 30    
NR_UPTIME       equ 31    
NR_IOCTL        equ 32    
NR_MOUNT        equ 33    
NR_UMOUNT       equ 34    
NR_SYSINFO      equ 35    
NR_NICE         equ 36    
NR_VT           equ 37    
NR_WM           equ 38    
NR_SOCKET       equ 39    
NR_CONNECT      equ 40    
NR_BIND         equ 41    
NR_LISTEN       equ 42    
NR_ACCEPT       equ 43    
NR_RESOLVE      equ 44    
NR_NETINFO      equ 45    
NR_NETCFG       equ 46    
NR_EXEC         equ 47    
NR_SIGNAL       equ 48    
NR_SETPGID      equ 49    
NR_SIGEXIT      equ 50    
NR_KLOG         equ 51    
NR_YIELD        equ 52    
NR_SEEK         equ 53    
NR_SYNC         equ 54    
NR_REBOOT       equ 55    
NR_SWAP         equ 56    
NR_PTRACE       equ 57    
NR_GFX          equ 58    
NR_SND          equ 59    
NR_LANG         equ 60    
NR_DESK         equ 61    
NR_ROMREAD      equ 62    
GFX_OPEN        equ 0       ; C = mode: the screen is the caller's, blank
GFX_CLOSE       equ 1       ; back to the console, in Mode 2
GFX_INKS        equ 2       ; HL = 17 bytes: pens 0-15 and border, colours 0-26
GFX_WAIT        equ 3       ; the next frame: BC = 1 if the picture was lost
GFX_KEYS        equ 4       ; HL = 10 bytes: the keyboard matrix, 1 = down
GFX_SCROLL      equ 5       ; HL = start of the picture (CRTC, 0-2047)
GFX_STATE       equ 6       ; BC = 0 shown, 1 away, 2 not the caller's
GFX_PRESS       equ 7       ; HL = 10 bytes: the keys pressed since the last time (k1/proc.asm)
GFX_MOUSE       equ 8       ; -> HL = mouse counts across (+ right), DE = up, since the last time; C = buttons, B = down since
GFX_LOOK        equ 32      ; root, with a RAM expansion (k2/gfxmore.asm): HL = 16 bytes, the kernel's addresses
GFX_READ        equ 33      ; HL = 80 bytes from DE = a page, C = the offset in it
GFX_TYPE        equ 34      ; C = a character, as if typed
GFX_POINT       equ 35      ; HL = mouse counts across, DE = up (-128 to 127), C = buttons, as if the mouse had
GFX_PUSH        equ 36      ; HL = 10 bytes, the keys held down; C = the one pressed now (255: none), E = its modifiers
GFX_BLIT        equ 104     ; LOW routines a program calls (user mode):
GFX_BLITM       equ 107     ; HL = source, DE = screen offset,
GFX_SAVE        equ 110     ; B = width in bytes, C = height in lines
GFX_FILL        equ 113     ; (fill: A = the byte; copy: HL = screen offset)
GFX_COPY        equ 116   
SND_PLAY        equ 0       ; C = channel 0-2, HL = notes (6 bytes each), B = count:
SND_STOP        equ 1       ; C = channels (bits 0-2): their queues dropped, silent
SND_BUSY        equ 2       ; C = channel: BC = notes left (the one playing counted)
SND_CLOSE       equ 3       ; silence, the sound is free for another program
PT_ATTACH       equ 1       ; trace pid (and stop it)
PT_DETACH       equ 2       ; let it go on, untraced
PT_CONT         equ 3       ; let a stopped one go on
PT_STATUS       equ 4       ; -> 0 running; 1 stopped in user mode, 2 in the kernel (+ 256 * signal)
PT_WAIT         equ 5       ; the same once it has stopped (ESRCH: it ended)
PT_PEEK         equ 6       ; -> the byte at HL (code: E = its bank)
PT_POKE         equ 7       ; E = the byte, D = the bank of code
PT_GETREGS      equ 8       ; HL = 26 bytes: AF BC DE HL IX IY AF' BC' DE' HL' PC SP, bank, 0
PT_SETREGS      equ 9       ; HL = the same (SP and the bank are not changed)
TIOCGFLAGS      equ 1       ; -> A = line flags
TIOCSFLAGS      equ 2       ; C = line flags
TIOCSPGRP       equ 3       ; C = pgid
TIOCGPGRP       equ 4     
TIOCGWINSZ      equ 5       ; -> B = cols, C = rows
TIOCSLOGIN      equ 6       ; mark session owner (root): HL = uid, C = 1 login / 0 logout
TIOCGTTY        equ 7       ; -> A = terminal number
TIOCFLUSH       equ 8     
TIOCRDOUT       equ 9       ; remote terminal (its owner, root): HL = buffer, C = its size -> A = bytes of output
TIOCSTI         equ 10      ; remote terminal (its owner, root): C = a character, as if typed
SIOCSTIMEO      equ 16      ; a socket: HL = jiffies connect, accept and read may wait (1: not at all, 0: no limit)
SIOCSWTIMEO     equ 17      ; a socket: C = how long write may wait, in units of 16 jiffies (0: no limit)
SI_MEM          equ 0     
SI_PROC         equ 1       ; C = slot -> copy of the PCB
SI_TERM         equ 2       ; C = terminal -> copy of the terminal struct
SI_UNAME        equ 3     
SI_BANK         equ 4     
SI_MOUNT        equ 5     
SI_HW           equ 6     
SI_LOAD         equ 7     
SI_STRERR       equ 8       ; C = errno -> message text
WNOHANG         equ 1     
WUNTRACED       equ 2     

macro SYS nr
        rst #08
        db {nr}
mend
