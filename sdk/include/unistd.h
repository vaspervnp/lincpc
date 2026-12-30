/* LinCPC SDK - unistd.h: the kernel calls.
   A call that fails returns -1 and leaves the error number in errno. */
#ifndef UNISTD_H
#define UNISTD_H
#include <lincpc.h>

extern int errno;

/* files: open() flags are O_RDONLY, O_WRONLY, O_RDWR, with O_CREAT, O_TRUNC, O_APPEND */
int open(const char *path, int flags, int mode);
int close(int fd);
int read(int fd, char *buf, int n);
int write(int fd, const char *buf, int n);
int lseek(int fd, unsigned position);   /* from the start; files of the RAM file system and of the SD card */
int lseekl(int fd, long position);      /* the same beyond 64K (a file of the SD card may be that long) */
int dup2(int oldfd, int newfd);
int pipe(int *fd);                      /* fd[0] to read, fd[1] to write */
int unlink(const char *path);
int rename(const char *from, const char *to);
int mkdir(const char *path, int mode);
int rmdir(const char *path);
int chdir(const char *path);
char *getcwd(char *buf, int size);      /* the current directory (48 bytes are enough) */
int chmod(const char *path, int mode);
int chown(const char *path, int uid, int gid);   /* -1 leaves that one as it is; root only */
int sync(void);

/* struct stat: what stat() fills in */
struct stat {
    unsigned st_mode;                   /* S_IFDIR, S_IFREG ... and the permission bits */
    unsigned st_uid;
    unsigned st_gid;
    unsigned st_size;
    unsigned st_sizehi;                 /* the size above 64K: only a file of the SD card can be that long */
    unsigned st_time;                   /* FAT style: hour << 11 | minute << 5 | second / 2 */
    unsigned st_date;                   /* FAT style: (year - 1980) << 9 | month << 5 | day; 0: no date */
    unsigned char st_nlink;
    unsigned char st_fs;                /* the kind of file system it is on */
};
int stat(const char *path, struct stat *st);

/* directories: opendir gives a descriptor, readdir the next name (up to 14 characters) */
int opendir(const char *path);
int readdir(int fd, char *name);        /* 1, or 0 at the end */

/* processes */
int getpid(void);
int geteuid(void);                      /* whose rights the process has: 0 under su and sudo (getuid: who started it) */
int getuid(void);
int setuid(int uid);                    /* root's: this process is that user from now on, and what it starts */
int setgid(int gid);
int setgroups(const int *four);         /* its other groups: four numbers, -1 where there is none */
int ttylogin(int fd, int uid, int on);  /* root's: the terminal's session is that user's (on: 1), or over (0) */
int spawn(const char *path, const char *args);   /* start a program: its pid */
int spawnfd(const char *path, const char *args, const char *fds);
                                        /* the same with other descriptors: fds is 4 bytes, the descriptors of this
                                           process that become 0, 1 and 2 of the program (255: closed), then 1 for a
                                           process group of its own, else 0 */
void rerun(const char *args);           /* this program again from its start with these arguments (one text,
                                           as spawn's), its data as new, not loaded again: the same pid and
                                           descriptors. It does not return. lcc, programs of several parts */
int ptyopen(void);                      /* a remote terminal of the caller's: n of /dev/ptsn, or -1. It has no
                                           screen: what programs write to it waits for ptyread, and
                                           ioctl(fd, TIOCSTI, c) types c into it (fd: /dev/ptsn opened) */
int ptyread(int fd, char *buf, int n);  /* that output, n bytes at most (128): how many, 0 none */
int ptyclose(int n);                    /* hang it up: what still runs on it is hung up */
int lang_sys(int op, const void *p, int de, int bc);   /* the console's language module (root; lang uses it):
                                           0 bc pages for it (their address), 1 bc bytes (128 at most) from p to
                                           offset de, 2 on, 3 off */
int gfx_sys(int op, const void *p, int de, int c);     /* the screen, the keys and the mouse for a program of root's that
                                           does not hold the screen (mcpd; GFX_LOOK to GFX_PUSH of lincpc.h, docs/API.md,
                                           section 10): 0, or -1. With a RAM expansion; lcc only */
int vtctl(int operation, int argument); /* the consoles: 0 which one the screen shows, 1 switch to `argument` (0-9),
                                           4 this process lets go of its terminal (what it starts then has none: a
                                           service), 6 the first console that nobody uses */
void stackguard(void);                  /* from here on, a function that finds no room for its variables between the
                                           stack and the heap ends the program with "Stack overflow." (a recursion
                                           without end would otherwise run into the heap, and then into the system),
                                           and writes where it was, as stacktrace does */
void stacktrace(void);                  /* writes "   at 0:01a3 0:0057 ..." to the error output: where the function
                                           that calls it is, and the functions that called that one (part:offset).
                                           The map the compiler writes beside the program, PROG.map, says which
                                           function and line each one is: where PROG 0:01a3 (tools/where.py on
                                           the PC) */
void setbrk(char *p);                   /* a program with a heap of its own says where it ends: malloc and stackguard
                                           go by that */
int exec(const char *path, const char *args);    /* become that program */

/* what a debugger needs: ptrace(request, pid, address, data), the PT_ numbers of lincpc.h.
   A process traces one it may signal (root: any but init) after PT_ATTACH, which stops it,
   or starts a program traced: spawnfd with 2 in its fourth byte (3: and a process group of
   its own) starts it stopped before its first instruction. A traced program stops at a
   breakpoint, the byte 0xF7 (RST #30) written into its code with PT_POKE, with its PC on
   that byte; one that nobody traces ends there with SIGTRAP. Not in the programs of cc. */
struct regs {                           /* PT_GETREGS / PT_SETREGS (SP and the bank: only read) */
    unsigned af, bc, de, hl, ix, iy, af2, bc2, de2, hl2, pc, sp;
    unsigned char bank;                 /* the bank in the window: its code's, for a byte of code */
    unsigned char unused;
};
int ptrace(int request, int pid, unsigned addr, int data);
                                        /* PT_ATTACH, PT_DETACH, PT_CONT: 0
                                           PT_STATUS: 0 running, 1 stopped (2: inside a system call,
                                             no registers to read) + 256 * the signal (SIGTRAP, SIGSTOP)
                                           PT_WAIT: the same once it has stopped; -1 (ESRCH) when it ended
                                           PT_PEEK: the byte at addr (code: data = its bank), or -1
                                           PT_POKE: data = byte + 256 * bank (code)
                                           PT_GETREGS, PT_SETREGS: addr = a struct regs
                                           Only its memory: its private memory, and its code */
int wait(int *status);                  /* wait for a child to end: its pid */
int waitpid(int pid, int flags);        /* that child: pid when it has ended, with WNOHANG 0 while it runs */
int kill(int pid, int sig);
int setnice(int pid, int value);         /* a process's priority, -20 (first) to 19 (last); pid 0: this one; only root raises it */
int savepace(int work, int idle);       /* how the whole image is saved: `work` jiffies of writing (1-255), then `idle` asleep (0: no pauses);
                                           work 0 asks; -> work * 256 + idle, -1. With a RAM expansion only (else it is a sync); lcc only */
int signal(int sig, int ignore);       /* 1: this process ignores the signal (SIGINT is CTRL+C), 0: as usual.
                                          A program it starts does not inherit that. */
int sleep(int seconds);
int msleep(int milliseconds);           /* in steps of 20 */

/* the network (with an M4 Board): a socket is a descriptor for read(), write() and close().
   read() waits for bytes and gives 0 when the other side has closed. */
#define SOCK_STREAM 1
int socket(int type);                   /* a descriptor, or -1 (errno: ENETDOWN ...) */
int bind(int fd, int port);
int listen(int fd);
int accept(int fd);                     /* waits for a client; the listening socket becomes the connection
                                           (the board's way): the same descriptor comes back */
int connect(int fd, const char *address, int port);     /* address: 4 bytes, a.b.c.d */
int resolve(const char *name, char *address);           /* the 4 bytes of a host's address, by its name: the
                                                           name server is asked ("a.b.c.d" is not a name) */
int socktimeout(int fd, unsigned ticks);                /* the longest that connect, accept and read wait on
                                                           this socket, in fiftieths of a second (1: not at
                                                           all, 0: no limit, as a new socket has it; connect
                                                           gives up after 10 seconds by itself). They then fail
                                                           with ETIMEDOUT. After accept ran out of time, the
                                                           next accept goes on waiting for the same client.
                                                           For write: ioctl(fd, SIOCSWTIMEO, n), n units of
                                                           0.32 seconds (255 at most), 0 for no limit */
int sockavail(int fd);                                  /* the bytes that wait to be read (ioctl(fd, 0, 0) is the
                                                           socket's state: 0 open, 3 closed by the other side) */

/* what the system is: the kernel's own answers, as bytes (numbers of two bytes: the low one first) */
int sysinfo(int what, int which, char *buf);    /* what: SI_ of lincpc.h. 64 bytes hold any answer.
                                                   SI_UNAME: four texts, each ended by a 0: system, release, version, machine
                                                   SI_MEM:   +0 K of RAM (2)  +2 pages of 256 bytes for files (2)  +4 free ones (2)
                                                             +6 RAM banks  +7 free pages of process memory (of 127 when
                                                             there are more than 5 banks, of 64 without)  +8 processes
                                                   SI_HW:    +0 M4 Board  +1 SYMBiFACE II  +2 mouse  +3 clock  +4 boot device
                                                   SI_TERM:  terminal `which`: +1 columns  +2 rows  +28 desktop 1-4 of a window,
                                                             0 on a console, 128 or more for a login over the network
                                                   SI_PROC:  process slot `which` (0-23), as ps shows it */
int ioctl(int fd, int request, int arg);        /* TIOC of lincpc.h: what the call answers, or -1.
                                                   TIOCGTTY: the terminal fd is: 0-5 tty1-6, 6-13 pts/0-7 */
int netinfo(char *buf);                         /* 52 bytes: +0 bit 0: an M4 Board, bit 1: the network is up
                                                   +1 address (4)  +5 netmask  +9 gateway  +13 dns  +17 mac (6)  +35 host name */
unsigned uptime(int *seconds);                  /* minutes since the system started; *seconds: the seconds beyond them */
long jiffies(void);                             /* the same in fiftieths of a second */

int portread(int select, int reg, int port);    /* a chip's register: reg written to the port `select`, then `port`
                                                   read, with no interrupt between them (docs: sdk/hwtest); lcc only */

/* the clock */
struct lc_time {
    int year;
    char month, day, hour, minute, second, source;
};
int gettime(struct lc_time *t);

/* terminals */
int isatty(int fd);
unsigned stackroom(void);               /* bytes the stack may still grow: nothing checks it for you */
int ttymode(int fd, int flags);         /* COOKED, or TL_ bits for raw input */

#endif
