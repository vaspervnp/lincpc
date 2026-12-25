/* LinCPC SDK - the kernel's numbers (written by tools/mksdk.py from
   src/defs.asm: do not edit) */
#ifndef LINCPC_H
#define LINCPC_H

#define HZ              50    
#define O_RDONLY        1     
#define O_WRONLY        2     
#define O_RDWR          3     
#define O_CREAT         4     
#define O_TRUNC         8     
#define O_APPEND        16    
#define O_DIR           32    
#define O_EXCL          64    
#define S_IFMT          0xF000
#define S_IFDIR         16384 
#define S_IFREG         0x8000
#define S_IFCHR         8192  
#define S_IFIFO         4096  
#define TL_ICANON       0       /* bit numbers in T_LFLAGS */
#define TL_ECHO         1     
#define TL_ISIG         2     
#define TL_MASK         3       /* echo '*' instead of the character */
#define TL_NDELAY       4       /* raw reads return at once when empty */
#define COOKED          7     
#define SIGHUP          1     
#define SIGINT          2     
#define SIGQUIT         3     
#define SIGTRAP         5       /* a breakpoint (RST #30): stops a traced process, ends another */
#define SIGKILL         9     
#define SIGTERM         15    
#define SIGCONT         18    
#define SIGSTOP         19    
#define SIGTSTP         20    
#define EPERM           1     
#define ENOENT          2     
#define ESRCH           3     
#define EINTR           4     
#define EIO             5     
#define ENXIO           6     
#define E2BIG           7     
#define ENOEXEC         8     
#define EBADF           9     
#define ECHILD          10    
#define EAGAIN          11    
#define ENOMEM          12    
#define EACCES          13    
#define EBUSY           16    
#define EEXIST          17    
#define EXDEV           18    
#define ENODEV          19    
#define ENOTDIR         20    
#define EISDIR          21    
#define EINVAL          22    
#define ENFILE          23    
#define EMFILE          24    
#define ENOTTY          25    
#define ENOSPC          28    
#define ESPIPE          29    
#define EROFS           30    
#define EPIPE           32    
#define ENAMETOOLONG    36    
#define ENOSYS          38    
#define ENOTEMPTY       39    
#define ENETDOWN        40    
#define ECONNREFUSED    41    
#define ETIMEDOUT       42    
#define EHOSTUNREACH    43    
#define EPROTO          44    
#define EADDRINUSE      45    
#define ENOTCONN        46    
#define EMAX            46    
#define NR_EXIT         0     
#define NR_SPAWN        1     
#define NR_WAIT         2     
#define NR_GETPID       3     
#define NR_KILL         4     
#define NR_SLEEP        5     
#define NR_OPEN         6     
#define NR_CLOSE        7     
#define NR_READ         8     
#define NR_WRITE        9     
#define NR_DUP2         10    
#define NR_PIPE         11    
#define NR_STAT         12    
#define NR_FSTAT        13    
#define NR_CHDIR        14    
#define NR_MKDIR        15    
#define NR_UNLINK       16    
#define NR_RMDIR        17    
#define NR_RENAME       18    
#define NR_CHMOD        19    
#define NR_CHOWN        20    
#define NR_READDIR      21    
#define NR_GETUID       22    
#define NR_GETGID       23    
#define NR_SETUID       24    
#define NR_SETGID       25    
#define NR_SETGROUPS    26    
#define NR_GETGROUPS    27    
#define NR_UMASK        28    
#define NR_TIME         29    
#define NR_STIME        30    
#define NR_UPTIME       31    
#define NR_IOCTL        32    
#define NR_MOUNT        33    
#define NR_UMOUNT       34    
#define NR_SYSINFO      35    
#define NR_NICE         36    
#define NR_VT           37    
#define NR_WM           38    
#define NR_SOCKET       39    
#define NR_CONNECT      40    
#define NR_BIND         41    
#define NR_LISTEN       42    
#define NR_ACCEPT       43    
#define NR_RESOLVE      44    
#define NR_NETINFO      45    
#define NR_NETCFG       46    
#define NR_EXEC         47    
#define NR_SIGNAL       48    
#define NR_SETPGID      49    
#define NR_SIGEXIT      50    
#define NR_KLOG         51    
#define NR_YIELD        52    
#define NR_SEEK         53    
#define NR_SYNC         54    
#define NR_REBOOT       55    
#define NR_SWAP         56    
#define NR_PTRACE       57    
#define NR_GFX          58    
#define NR_SND          59    
#define NR_LANG         60    
#define NR_DESK         61    
#define NR_ROMREAD      62    
#define GFX_OPEN        0       /* C = mode: the screen is the caller's, blank */
#define GFX_CLOSE       1       /* back to the console, in Mode 2 */
#define GFX_INKS        2       /* HL = 17 bytes: pens 0-15 and border, colours 0-26 */
#define GFX_WAIT        3       /* the next frame: BC = 1 if the picture was lost */
#define GFX_KEYS        4       /* HL = 10 bytes: the keyboard matrix, 1 = down */
#define GFX_SCROLL      5       /* HL = start of the picture (CRTC, 0-2047) */
#define GFX_STATE       6       /* BC = 0 shown, 1 away, 2 not the caller's */
#define GFX_PRESS       7       /* HL = 10 bytes: the keys pressed since the last time (k1/proc.asm) */
#define GFX_MOUSE       8       /* -> HL = mouse counts across (+ right), DE = up, since the last time; C = buttons, B = down since */
#define GFX_LOOK        32      /* root, with a RAM expansion (k2/gfxmore.asm): HL = 16 bytes, the kernel's addresses */
#define GFX_READ        33      /* HL = 80 bytes from DE = a page, C = the offset in it */
#define GFX_TYPE        34      /* C = a character, as if typed */
#define GFX_POINT       35      /* HL = mouse counts across, DE = up (-128 to 127), C = buttons, as if the mouse had */
#define GFX_PUSH        36      /* HL = 10 bytes, the keys held down; C = the one pressed now (255: none), E = its modifiers */
#define GFX_BLIT        104     /* LOW routines a program calls (user mode): */
#define GFX_BLITM       107     /* HL = source, DE = screen offset, */
#define GFX_SAVE        110     /* B = width in bytes, C = height in lines */
#define GFX_FILL        113     /* (fill: A = the byte; copy: HL = screen offset) */
#define GFX_COPY        116   
#define SND_PLAY        0       /* C = channel 0-2, HL = notes (6 bytes each), B = count: */
#define SND_STOP        1       /* C = channels (bits 0-2): their queues dropped, silent */
#define SND_BUSY        2       /* C = channel: BC = notes left (the one playing counted) */
#define SND_CLOSE       3       /* silence, the sound is free for another program */
#define PT_ATTACH       1       /* trace pid (and stop it) */
#define PT_DETACH       2       /* let it go on, untraced */
#define PT_CONT         3       /* let a stopped one go on */
#define PT_STATUS       4       /* -> 0 running; 1 stopped in user mode, 2 in the kernel (+ 256 * signal) */
#define PT_WAIT         5       /* the same once it has stopped (ESRCH: it ended) */
#define PT_PEEK         6       /* -> the byte at HL (code: E = its bank) */
#define PT_POKE         7       /* E = the byte, D = the bank of code */
#define PT_GETREGS      8       /* HL = 26 bytes: AF BC DE HL IX IY AF' BC' DE' HL' PC SP, bank, 0 */
#define PT_SETREGS      9       /* HL = the same (SP and the bank are not changed) */
#define TIOCGFLAGS      1       /* -> A = line flags */
#define TIOCSFLAGS      2       /* C = line flags */
#define TIOCSPGRP       3       /* C = pgid */
#define TIOCGPGRP       4     
#define TIOCGWINSZ      5       /* -> B = cols, C = rows */
#define TIOCSLOGIN      6       /* mark session owner (root): HL = uid, C = 1 login / 0 logout */
#define TIOCGTTY        7       /* -> A = terminal number */
#define TIOCFLUSH       8     
#define TIOCRDOUT       9       /* remote terminal (its owner, root): HL = buffer, C = its size -> A = bytes of output */
#define TIOCSTI         10      /* remote terminal (its owner, root): C = a character, as if typed */
#define SIOCSTIMEO      16      /* a socket: HL = jiffies connect, accept and read may wait (1: not at all, 0: no limit) */
#define SIOCSWTIMEO     17      /* a socket: C = how long write may wait, in units of 16 jiffies (0: no limit) */
#define SI_MEM          0     
#define SI_PROC         1       /* C = slot -> copy of the PCB */
#define SI_TERM         2       /* C = terminal -> copy of the terminal struct */
#define SI_UNAME        3     
#define SI_BANK         4     
#define SI_MOUNT        5     
#define SI_HW           6     
#define SI_LOAD         7     
#define SI_STRERR       8       /* C = errno -> message text */
#define WNOHANG         1     
#define WUNTRACED       2     

#endif
