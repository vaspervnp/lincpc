# LinCPC system API

This is the reference of what the kernel offers a program: how a system call is made, every one of the 63 calls with its registers and its errors, the numbers that go with them (`sysinfo`, `ioctl`, errno, signals, open flags), the structures a program can read, the devices, the file system and the kernel modules. It is written from the source: the call table is `sys_table` in `src/low/core.asm`, the numbers are `src/defs.asm` (copied into `sdk/include/lincpc.h` and `sdk/include/lincpc.inc` by `tools/mksdk.py`), and each call's handler is the label `sys_<name>` in `src/`.

Other documents go further where this one stops:

| | |
|---|---|
| [ARCHITECTURE.md](ARCHITECTURE.md) | how the kernel works: memory, scheduling, file systems, hardware |
| [SDK.md](SDK.md) | writing programs: the compilers, memory, the executable format (section 6), ptrace (section 10) |
| [LIBC.md](LIBC.md) | the C and C++ library in full |
| [CSHARP.md](CSHARP.md), [CSLIB.md](CSLIB.md) | C#, and its libraries; section 6 of CSHARP.md: kernel calls from C# (`static extern`) |
| [LANGUAGES.md](LANGUAGES.md) | which languages there are |
| [GAMES.md](GAMES.md) | the screen in Mode 0, 1 or 2, the keyboard matrix, sound |
| [DESKTOP.md](DESKTOP.md) | windows on the desktop, `desk.h` |

## Contents

1. Calling the kernel
2. Index of the system calls
3. Processes
4. Files and directories
5. Terminals, consoles and windows
6. Time
7. Users and groups
8. The system: sysinfo, mount, sync, reboot, swap, the kernel log
9. The network (M4 Board)
10. Screen and sound for games
11. Debugging: ptrace
12. Kernel modules: languages (60) and the desktop (61)
13. Reading a ROM (62)
14. Numbers: errno, signals, open flags, ioctl, sysinfo
15. Structures: stat, the process entry, the terminal entry, the mount entry
16. Devices: /dev
17. The file system: layout, mounts, files the system reads
18. Programs: loading, memory, the fixed addresses in LOW

## 1. Calling the kernel

### From assembler

A system call is `RST #08` followed by one byte, the call number:

```
        include "lincpc.inc"        ; NR_ numbers, the SYS macro
        ld hl,path
        ld b,O_RDONLY
        ld de,0
        SYS NR_OPEN                 ; rst #08 / db 6
        jr c,failed                 ; CF=1: A = errno
        ld (fd),a                   ; CF=0: the results
```

| | |
|---|---|
| arguments | in A, HL, DE and BC, as each call defines them (A is usually a descriptor, an operation or a pid; HL a pointer; BC a length) |
| success | CF = 0; the results in A, HL, DE or BC, as each call defines them |
| failure | CF = 1 and A = the error number (section 14) |
| kept | IX and IY. Every other register, the alternate set included, may change |
| blocking | a call may sleep (`read` of a terminal, `wait`, `accept`, ...); other processes run meanwhile. A signal ends such a sleep with `EINTR` |
| bad number | a number of 63 or more gives `ENOSYS` |

The gate (`sys_entry`, `src/low/core.asm`) saves the bank that is in the window (the program's code bank), maps kernel bank K1, and calls the handler on the program's own stack: a call needs some stack room, and a program's memory must not be touched by it except where the call says. Pointers a program passes may point into its private memory (`#8000` up) or into its own code bank in the window (`#4000-#7EFF`): the kernel maps that bank to reach them. On the way back the program's bank is mapped again. If a fatal signal arrived meanwhile, the process does not return but ends there (status `#80` + the signal); if the scheduler or the bottom halves are due, the return goes through the scheduler, which keeps every register.

Path names are at most 63 bytes (`PATHMAX` 64 with the NUL; longer: `ENAMETOOLONG`). A relative path is taken from the process's current directory, which the kernel keeps as an absolute path of at most 47 characters at the start of the process area (`U_CWD`, section 18). A name in a directory of the RAM file system has at most 14 characters.

### From C and C++

`sdk/include/unistd.h` declares the wrappers, `sdk/lib/libc.asm` defines them. A wrapper takes its arguments from the stack (the compiler's convention: [SDK.md](SDK.md), section 5), loads the registers, makes the call, and returns:

- on failure **−1**, with the error number in the global `errno` (`errno.h`; the numbers are in `lincpc.h`);
- on success what the call answers (a descriptor, a count, a pid) or 0.

Only the wrappers a program calls are put into it. Calls without a wrapper (marked "none" below) are reached from C++ with a few lines of inline assembler in a `.asm` file of your own, or from C# with `static extern` ([CSHARP.md](CSHARP.md), section 6).

`lincpc.h` has every number of `src/defs.asm` that a program needs: `O_`, `S_IF`, `TL_`, `SIG`, `E`, `NR_`, `GFX_`, `SND_`, `PT_`, `TIOC`, `SIOC`, `SI_`, `W`. `lincpc.inc` is the same for assembler, with the `SYS` macro and the offsets of the process area header (`U_CWD`, `U_ERRNO`, `UY_ERRNO` ...).

### Other entries

| | |
|---|---|
| `RST #08` | a system call |
| `RST #10` | the kernel's far call: kernel mode only |
| `RST #18` | prints the NUL-terminated text that follows the `RST` on descriptor 1, and goes on after it; keeps all registers (the `SAY` macro of `defs.asm`) |
| `RST #20` | a call into another part of a program in parts: `RST #20`, address, bank ([SDK.md](SDK.md), section 6) |
| `RST #28` | `longjmp` across parts: HL = the far stack pointer that `setjmp` saw |
| `RST #30` | a breakpoint: stops a traced process, ends any other with `SIGTRAP` (section 11) |
| `#0068`... | the drawing routines for a program that holds the screen (section 18) |

No other address inside the kernel is part of the interface.

## 2. Index of the system calls

| # | name | C wrapper | section | | # | name | C wrapper | section |
|---|---|---|---|---|---|---|---|---|
| 0 | exit | `exit` | 3 | | 32 | ioctl | `ioctl` and others | 5 |
| 1 | spawn | `spawn`, `spawnfd` | 3 | | 33 | mount | none | 8 |
| 2 | wait | `wait`, `waitpid` | 3 | | 34 | umount | none | 8 |
| 3 | getpid | `getpid` | 3 | | 35 | sysinfo | `sysinfo`, `strerror_r` | 8 |
| 4 | kill | `kill` | 3 | | 36 | nice | none | 3 |
| 5 | sleep | `sleep`, `msleep` | 6 | | 37 | vt | `vtctl` | 5 |
| 6 | open | `open`, `opendir` | 4 | | 38 | wm | `ptyopen`, `ptyclose` | 5 |
| 7 | close | `close` | 4 | | 39 | socket | `socket` | 9 |
| 8 | read | `read` | 4 | | 40 | connect | `connect` | 9 |
| 9 | write | `write` | 4 | | 41 | bind | `bind` | 9 |
| 10 | dup2 | `dup2` | 4 | | 42 | listen | `listen` | 9 |
| 11 | pipe | `pipe` | 4 | | 43 | accept | `accept` | 9 |
| 12 | stat | `stat` | 4 | | 44 | resolve | `resolve` | 9 |
| 13 | fstat | none | 4 | | 45 | netinfo | `netinfo` | 9 |
| 14 | chdir | `chdir` | 4 | | 46 | netcfg | none | 9 |
| 15 | mkdir | `mkdir` | 4 | | 47 | exec | `exec` | 3 |
| 16 | unlink | `unlink` | 4 | | 48 | signal | `signal` | 3 |
| 17 | rmdir | `rmdir` | 4 | | 49 | setpgid | none | 3 |
| 18 | rename | `rename` | 4 | | 50 | sigexit | none | 3 |
| 19 | chmod | `chmod` | 4 | | 51 | klog | none | 8 |
| 20 | chown | `chown` | 4 | | 52 | yield | none | 3 |
| 21 | readdir | `readdir` | 4 | | 53 | seek | `lseek`, `lseekl` | 4 |
| 22 | getuid | `getuid`, `geteuid` | 7 | | 54 | sync | `sync` | 8 |
| 23 | getgid | none | 7 | | 55 | reboot | none | 8 |
| 24 | setuid | none | 7 | | 56 | swap | none | 8 |
| 25 | setgid | none | 7 | | 57 | ptrace | `ptrace` | 11 |
| 26 | setgroups | none | 7 | | 58 | gfx | `gfx_*` (`gfx.h`) | 10 |
| 27 | getgroups | none | 7 | | 59 | snd | `snd_*` (`snd.h`) | 10 |
| 28 | umask | none | 7 | | 60 | lang | `lang_sys` | 12 |
| 29 | time | `gettime` | 6 | | 61 | desk | `desk_sys` (`desk.h`) | 12 |
| 30 | stime | none | 6 | | 62 | romread | `romread` | 13 |
| 31 | uptime | `uptime`, `jiffies` | 6 | | | | | |

`NSYS` is 63. Calls 5, 31, 52 and 60 run in LOW; calls 58, 59 and 62 are kernel code in user bank 1; 61's operations from 4 up run in the desktop's module; the rest in kernel banks K1 and K2.

In the sections that follow, "in" lists the registers the call reads, "out" what it gives back when CF = 0, and "errors" the values of A when CF = 1.

## 3. Processes

A process has a pid from 2 to 250 (init is 1), a parent, a process group, a controlling terminal (or none), a desktop, real and effective uid and gid, four supplementary groups, a umask, eight descriptors and a nice value. There are 24 process slots. How a program is loaded and what memory it gets: section 18.

### 0 exit

| | |
|---|---|
| in | A = status (0–127; the top bit is dropped) |
| out | does not return |
| C | `void exit(int status)` |

Closes every descriptor, gives the screen and the sound back if the process held them, frees its memory and its code (a program from a file), leaves its terminal, hands its children to init, ends what it traced untraced, becomes a zombie until its parent collects the status with `wait`, and wakes the parent and init. A program's final `RET` lands in the kernel with the status in A and does the same; if it returns 0 after the library's `perror` set `U_ERRNO`, the status is 1. init must not exit: the kernel panics.

### 1 spawn

| | |
|---|---|
| in | HL = path of the program; DE = argument string or 0; BC = attribute block or 0 |
| out | A = pid of the child |
| errors | `ENOENT`, `EACCES`, `ENOEXEC` (not a program), `ENOMEM` (no room for its memory or its code), `EAGAIN` (no free process slot), `ENAMETOOLONG` |
| C | `int spawn(const char *path, const char *args)` (BC = 0); `int spawnfd(const char *path, const char *args, const char *fds)` (BC = fds) |

Creates a child that runs the program while the caller goes on. The argument string is one text, at most 120 characters (the rest is cut off), which the child finds at HL; C programs get it split by the start-up code (`argc`, `argv`, up to 11 arguments). The path names a program of `/bin` or `/sbin` (the program table) or an executable file (section 18).

The attribute block is 4 bytes:

| byte | |
|---|---|
| 0, 1, 2 | the caller's descriptors that become the child's 0, 1 and 2 (`#FF`: closed). Without a block: 0, 1, 2 |
| 3 | bit 0: the child gets a process group of its own (pgid = its pid). Bit 1: the child is traced by the caller and stopped before its first instruction (stop signal `SIGTRAP`; section 11). Bit 2, with bit 0: the new group becomes the foreground group of the child's terminal before it runs (what `TIOCSPGRP` does; a game that takes the screen at once needs it) |

The child gets no other descriptor. It inherits the terminal, the desktop, the uids and gids, the groups, the umask, the nice value, the process group (unless bit 0) and the current directory. A program of `/bin` or `/sbin` whose mode has the setuid bit runs with effective uid 0, the setgid bit with effective gid 0; a program from a file never does.

### 47 exec

| | |
|---|---|
| in | HL = path; DE = argument string or 0 (at most 120 characters) |
| out | does not return on success |
| errors | as spawn, as long as the old program is still there |
| C | `int exec(const char *path, const char *args)` |

Replaces the caller's program; the pid, the descriptors, the current directory, the terminal, the process group and the credentials stay. Setuid and setgid of a `/bin` program apply as for spawn. Ignored signals are reset (the ignore mask is cleared). If the new program finds no room once the old one is gone, the process ends with status 127.

### 2 wait

| | |
|---|---|
| in | A = pid of the child, or 0 for any child; B = flags: `WNOHANG` (1) do not sleep, `WUNTRACED` (2) report a child that stopped |
| out | A = pid; B = 0 it ended, 1 it stopped; C = the status: the exit status (0–127), or `#80` + the signal that ended it, or for a stop the stop signal. With `WNOHANG` and nothing to report: A = 0 |
| errors | `ECHILD` (no such child), `EINTR` |
| C | `int wait(int *status)` (A = 0, B = 0; `status` may be 0); `int waitpid(int pid, int flags)` (gives the pid, or 0 with `WNOHANG`; not the status) |

A child that ended is freed when its parent collects it. A stopped child is reported once per stop. Children whose parent ended belong to init.

### 3 getpid

| | |
|---|---|
| out | A = pid, B = parent's pid, C = process group |
| C | `int getpid(void)` |

### 4 kill

| | |
|---|---|
| in | A = pid (or a process group, with B = 1); C = signal; B = 0 one process, 1 every process of group A |
| errors | `ESRCH` (no such process; for a group, none that could be signalled), `EPERM` |
| C | `int kill(int pid, int sig)` (B = 0) |

Root may signal any process; another user only processes whose real or effective uid is his effective uid. Signal 0 only checks. What a signal does: section 14.

### 48 signal

| | |
|---|---|
| in | C = signal; B = 1 ignore it, 0 the default action |
| errors | `EINVAL`: the signal cannot be ignored |
| C | `int signal(int sig, int ignore)` |

`SIGINT`, `SIGTSTP`, `SIGTERM`, `SIGHUP` and `SIGQUIT` can be ignored; no signal can be caught. The mask is not inherited by spawn and is cleared by exec.

### 49 setpgid

| | |
|---|---|
| in | A = pid, or 0 for the caller; B = process group, or 0 for the process's own pid |
| errors | `ESRCH`, `EPERM` (another user's process) |
| C | none |

### 36 nice

| | |
|---|---|
| in | A = pid, or 0 for the caller; B = nice value + 20 (0–39; 20 is the default) |
| errors | `ESRCH`, `EPERM` (another user's process, or a higher priority without being root), `EINVAL` |
| C | none |

The time slice is (44 − B) / 4 jiffies. Lowering one's priority is free.

### 50 sigexit

| | |
|---|---|
| out | does not return |

Ends the caller with the fatal signal that is pending for it (status `#80` + the signal). The kernel makes a preempted process that received a fatal signal resume here; a program has no reason to call it.

### 52 yield

Gives the rest of the time slice to other processes. No arguments, no errors. `sleep` with 0 does the same.

## 4. Files and directories

A process has 8 descriptors (0–7), the system 40 open files. What a descriptor can be: a file or directory of the RAM file system, of the SD card or of the disc; a device of `/dev`; a file of `/proc`; an entry of `/bin`; a pipe; a socket.

### 6 open

| | |
|---|---|
| in | HL = path; B = flags (section 14); DE = mode for a file that `O_CREAT` makes |
| out | A = the lowest free descriptor |
| errors | `ENOENT`, `EACCES`, `EEXIST` (`O_EXCL`, the file exists, RAM file system), `EISDIR` (a directory for writing), `EROFS` (`/bin` for writing), `ENXIO` (`/dev/tty` without a controlling terminal, a terminal that does not exist), `EMFILE` (8 descriptors in use), `ENFILE` (40 files open), `ENOSPC`, `ENAMETOOLONG` |
| C | `int open(const char *path, int flags, int mode)`; `int opendir(const char *path)` is `open` with `O_RDONLY` |

The access asked for is checked against the owner, group and mode (root passes; effective uid, effective gid and supplementary groups count). A new file gets the mode with the umask taken off, the caller's effective uid, and the group of its directory if that directory is setgid, else the caller's effective gid; making it needs write and search permission on the directory. `O_TRUNC` empties a file opened for writing; `O_APPEND` writes always go to the end. A directory may be opened for reading, to be listed with `readdir`. A `/proc` file is formatted when it is opened and read from that copy.

### 7 close

| | |
|---|---|
| in | A = descriptor |
| errors | `EBADF` |
| C | `int close(int fd)` |

The file goes when its last descriptor does (descriptors are shared by `dup2` and by spawn). Closing the last write end of a pipe gives its readers the end of file.

### 8 read

| | |
|---|---|
| in | A = descriptor; HL = buffer; BC = bytes wanted |
| out | BC = bytes read; 0 at the end of the file |
| errors | `EBADF` (not open for reading), `EISDIR`, `EINTR`, `ETIMEDOUT` (a socket) |
| C | `int read(int fd, char *buf, int n)` |

Pipes, terminals, `/dev/zero`, `/dev/mem`, `/dev/kmsg` and `/proc` give at most 128 bytes a call; a socket at most 128. A terminal in canonical mode gives one edited line at most; in raw mode what is queued, and sleeps while nothing is, unless `TL_NDELAY` is set (then 0). A pipe sleeps while it is empty and has writers. Reading a socket sleeps until bytes come and gives 0 when the peer has closed. An entry of `/bin` reads as empty.

### 9 write

| | |
|---|---|
| in | A = descriptor; HL = buffer; BC = bytes |
| out | BC = bytes written |
| errors | `EBADF`, `ENOSPC` (also: a file in memory ends at 65,535 bytes; what fits is written and counted first), `EPIPE`, `EINVAL` (a device that cannot be written), `EINTR`, `ETIMEDOUT` (a socket) |
| C | `int write(int fd, const char *buf, int n)` |

A pipe write sleeps until everything is in (the pipe holds 256 bytes). A write to a pipe that has no reader left gives `EPIPE` and the writer dies of `SIGPIPE` (13) on the way out of the call. A write to `/dev/kmsg` puts a line of at most 120 bytes into the kernel log.

### 53 seek

| | |
|---|---|
| in | A = descriptor; HL = position from the start; for a file of the SD card DE:HL, 32 bits |
| errors | `EBADF`, `ESPIPE` (not a file of the RAM file system, of `/proc` or of the SD card) |
| C | `int lseek(int fd, unsigned position)` (DE = 0); `int lseekl(int fd, long position)` |

There is no "from the current position" or "from the end"; `stat` gives the size.

### 10 dup2

| | |
|---|---|
| in | A = old descriptor; B = new descriptor (0–7) |
| errors | `EBADF` |
| C | `int dup2(int oldfd, int newfd)` |

Closes B first if it is open; both then share one open file and its position.

### 11 pipe

| | |
|---|---|
| out | A = the descriptor to read; B = the descriptor to write |
| errors | `ENFILE` (6 pipes in use, or no file slot), `EMFILE`, `ENOMEM` |
| C | `int pipe(int fd[2])` (fd[0] to read, fd[1] to write) |

A pipe is a 256-byte ring in one pool page.

### 12 stat, 13 fstat

| | |
|---|---|
| in | stat: HL = path, DE = 16-byte buffer. fstat: A = descriptor, DE = 16-byte buffer |
| errors | stat: `ENOENT`, `ENOTDIR`, `EACCES` (no search permission on a directory on the way), `ENAMETOOLONG`. fstat: `EBADF` |
| C | `int stat(const char *path, struct stat *st)`; fstat: none |

The buffer is laid out in section 15. `fstat` of a pipe, a socket, an SD card or disc file or a `/proc` file gives mode `S_IFIFO` 0600 and zeros.

### 21 readdir

| | |
|---|---|
| in | A = descriptor of an open directory; HL = 15-byte buffer |
| out | A = 1 and the next name, NUL-terminated, in the buffer; A = 0 at the end |
| errors | `EBADF`, `ENOTDIR` |
| C | `int readdir(int fd, char *name)` |

Names only; `stat` gives the rest. A program name of `/bin` can have 9 characters, a name of the RAM file system 14.

### 14 chdir

| | |
|---|---|
| in | HL = path |
| errors | `ENOENT`, `ENOTDIR`, `EACCES` (no search permission), `ENAMETOOLONG` (the absolute path would pass 47 characters) |
| C | `int chdir(const char *path)`; `char *getcwd(char *buf, int size)` copies the path from the process area without a call |

### 15 mkdir

| | |
|---|---|
| in | HL = path; DE = mode |
| errors | `EEXIST`, `ENOENT` (the parent does not exist), `EACCES`, `ENOSPC` |
| C | `int mkdir(const char *path, int mode)` |

On the RAM file system and on the SD card.

### 16 unlink, 17 rmdir

| | |
|---|---|
| in | HL = path |
| errors | `ENOENT`, `EACCES`, `EPERM` (sticky directory: only the file's owner, the directory's owner or root), `EISDIR` (unlink of a directory), `ENOTDIR`, `ENOTEMPTY`, `EBUSY` (rmdir of `/` or of a mount point), `EROFS` |
| C | `int unlink(const char *path)`; `int rmdir(const char *path)` |

Both need write and search permission on the directory. On the SD card `rmdir` is the board's command that erases a file, which removes a directory only when it is empty.

### 18 rename

| | |
|---|---|
| in | HL = old path; DE = new path |
| errors | as unlink; `EXDEV` (old and new on different file systems), `EISDIR` (the new name is a directory) |
| C | `int rename(const char *from, const char *to)` |

Within the RAM file system, or within the SD card. An existing file of the new name is replaced.

### 19 chmod

| | |
|---|---|
| in | HL = path; DE = mode (the low 12 bits) |
| errors | `EPERM` (not the owner, not root), `EROFS` |
| C | `int chmod(const char *path, int mode)` |

On the SD card the mode is kept in a `PERM.SAV` of each directory. On `/bin` and `/sbin` only root may, and changes the program table's mode bits (this is how a setuid program is disarmed: `chmod u-s /bin/su`).

### 20 chown

| | |
|---|---|
| in | HL = path; DE = uid; BC = gid (`#FFFF`: leave that one as it is) |
| errors | `EPERM`, `EROFS` |
| C | `int chown(const char *path, int uid, int gid)` (−1 leaves it) |

Only root gives a file away. The owner may change the group to one he belongs to. Giving a file away clears its setuid and setgid bits. On the SD card only root may; on `/dev` only root, and only a terminal's owner changes (login does that).

## 5. Terminals, consoles and windows

There are 14 terminals: 0–5 are the consoles tty1–tty6 (80 × 24), 6–13 are pts0–pts7, windows of the desktops (38 × 10) or remote terminals with no screen (80 × 24). A process has one controlling terminal or none.

### 32 ioctl

| | |
|---|---|
| in | A = descriptor; B = request; C and HL = the argument (the request says which) |
| out | as the request says |
| errors | `EBADF`, `ENOTTY` (neither a terminal nor a socket), `EINVAL` (unknown request), `EPERM` |
| C | `int ioctl(int fd, int request, int arg)`: C = the low byte of `arg`, HL = `arg`; gives A, or −1. Also `isatty` (`TIOCGFLAGS`), `ttymode` (`TIOCSFLAGS`), `ptyread` (`TIOCRDOUT`), `socktimeout` (`SIOCSTIMEO`), `sockavail` (request 0 on a socket) |

On a terminal:

| request | in | out |
|---|---|---|
| `TIOCGFLAGS` 1 | | A = the line flags (`TL_` bits) |
| `TIOCSFLAGS` 2 | C = line flags | (leaving canonical mode hands the edited line on as raw input) |
| `TIOCSPGRP` 3 | C = process group | it becomes the foreground group |
| `TIOCGPGRP` 4 | | A = the foreground group |
| `TIOCGWINSZ` 5 | | B = columns, C = rows |
| `TIOCSLOGIN` 6 | HL = uid, C = 1 a session starts / 0 it ends | root only (`EPERM`). Start: the terminal belongs to uid, mode 0620. End: owner 0, no foreground group, line flags `COOKED` |
| `TIOCGTTY` 7 | | A = the terminal's number, 0–13 |
| `TIOCFLUSH` 8 | | the input queue and the line being edited are dropped |
| `TIOCRDOUT` 9 | HL = buffer, C = its size | A = bytes taken off a remote terminal's output ring (at most 128; 0 none). Its owner or root; `EINVAL` if not a remote terminal |
| `TIOCSTI` 10 | C = a character | the character goes through the remote terminal's line discipline as if typed. Its owner or root |

On a socket:

| request | in | out |
|---|---|---|
| any other number (0) | | A = the socket's state (0 open, 1 connecting, 2 sending, 3 closed by the peer, 4 accepting, 5 looking up, `#F0` and up an error); HL = bytes waiting to be read |
| `SIOCSTIMEO` 16 | HL = jiffies `connect`, `accept` and `read` may wait (1: not at all; 0: no limit) | after it they fail with `ETIMEDOUT` (time as the clock counts it, also while the system saves) |
| `SIOCSWTIMEO` 17 | C = how long `write` may wait, in units of 16 jiffies (0: no limit) | |

**Line flags** (bit numbers in `TL_`): `TL_ICANON` 0 the kernel edits a line (DEL, Ctrl+U, Ctrl+D); `TL_ECHO` 1 typed characters are echoed; `TL_ISIG` 2 Ctrl+C sends `SIGINT`, Ctrl+Z `SIGTSTP` to the foreground group; `TL_MASK` 3 echo `*` for each character (passwords); `TL_NDELAY` 4 a read that finds nothing returns 0 at once. `COOKED` (7) is canonical, echo and signals: what a terminal starts with. As values for `TIOCSFLAGS` / `ttymode` these are bits: `1 << TL_ECHO` and so on (`ttymode(0, 16)` is raw, no echo, no wait).

Output understands UTF-8 and a subset of ANSI: cursor positioning and movement, erase display and line, inverse video (`ESC [ 7 m`), save and restore, reset.

### 37 vt

| | |
|---|---|
| in | A = operation; B = argument |
| errors | `EINVAL`, `EPERM`, `EBUSY`, `ENXIO`, `ENOMEM` |
| C | `int vtctl(int operation, int argument)`: gives A |

| op | |
|---|---|
| 0 | A = what the screen shows: 0–5 tty1–6, 6–9 desktops 1–4; B = the last console shown; C = the last desktop |
| 1 | show B (0–9: a console, or 6 + a desktop) |
| 2 | A = a bit mask of the consoles switched to that have no session; cleared (init asks it) |
| 3 | root: create console B (0–5) and make it the caller's terminal (`EBUSY` if a process uses it) |
| 4 | the caller lets go of its terminal: what it starts afterwards has none (`service`) |
| 5 | terminal B (0–13) becomes the caller's controlling terminal, with its desktop: its owner or root (`ENXIO` if it is not in use) |
| 6 | A = the first console that no process uses (`EBUSY`: none) (`openvt`) |

### 38 wm

| | |
|---|---|
| in | A = operation; B = window (its pts number, 0–7); C and HL = arguments |
| errors | `EINVAL`, `EPERM`, `EAGAIN` (8 windows in use), `ENOMEM` |
| C | `int ptyopen(void)` (operation 8; gives the pts number); `int ptyclose(int n)` (operation 1) |

| op | |
|---|---|
| 0 | open a window on desktop C (1–4; 0 the current one), owned by the caller's real uid: A = its pts number |
| 1 | close window B: what runs on it is hung up |
| 2 | move window B to column C, row L |
| 3 | raise window B and give it the keyboard |
| 4 | minimise (C = 1) or restore (C = 0) window B |
| 5 | send window B to desktop C (1–4) |
| 6 | show desktop C (1–4) |
| 7 | root: take the pending request for a new terminal (COPY+RETURN): A = its desktop (0: none), HL = the uid it is for (`#FFFF`: nobody, start `login`) |
| 8 | open a remote terminal, the caller's: A = its pts number. It has no window; what is written to it waits for `TIOCRDOUT`, and `TIOCSTI` types into it (`telnetd`, the desktop's Terminal). Only operation 1 applies to it afterwards |

Operations 1–5 are for the window's owner or root. A remote terminal stays open after its last process ends, until it is closed.

## 6. Time

### 5 sleep

| | |
|---|---|
| in | HL = jiffies (fiftieths of a second); 0 only yields |
| errors | `EINTR` |
| C | `int sleep(int seconds)` (× 50); `int msleep(int milliseconds)` (÷ 20, rounded down) |

### 29 time

| | |
|---|---|
| in | HL = 8-byte buffer |
| out | the buffer: year (2 bytes), month, day, hour, minute, second, source (0 not set, 1 the SYMBiFACE II clock, 2 typed in at boot); HL = seconds since boot (16 bits) |
| C | `int gettime(struct lc_time *t)` |

### 30 stime

| | |
|---|---|
| in | HL = 7 bytes: year (2), month, day, hour, minute, second |
| errors | `EPERM` (root only), `EINVAL` (a date that does not exist, or before 11/12/2026) |
| C | none (`date` uses it) |

Sets the software clock, and the SYMBiFACE II's clock if there is one.

### 31 uptime

| | |
|---|---|
| out | DE:HL = jiffies since boot |
| C | `long jiffies(void)`; `unsigned uptime(int *seconds)`: minutes since boot, and the seconds beyond them |

## 7. Users and groups

Permission checks use the effective uid and gid and the supplementary groups; uid 0 passes them all.

| # | call | in | out | errors | C |
|---|---|---|---|---|---|
| 22 | getuid | | HL = real uid, DE = effective uid | | `getuid()`, `geteuid()` |
| 23 | getgid | | HL = real gid, DE = effective gid | | none |
| 24 | setuid | HL = uid | | `EPERM` | none |
| 25 | setgid | HL = gid | | `EPERM` | none |
| 26 | setgroups | HL = 4 words (`#FFFF`: unused) | | `EPERM` (root only) | none |
| 27 | getgroups | HL = buffer of 4 words | | | none |
| 28 | umask | HL = new mask (9 bits) | HL = the old one | | none |

`setuid` and `setgid`: with effective uid 0 both the real and the effective id are set; anyone else may only set the effective id back to the real one. A setuid program run by a user (effective 0, real the user) therefore drops its rights with `setuid(getuid())`.

## 8. The system

### 35 sysinfo

| | |
|---|---|
| in | A = selector (`SI_`); C = index; HL = buffer (64 bytes hold any answer) |
| errors | `EINVAL` (index out of range) |
| C | `int sysinfo(int what, int which, char *buf)`; `char *strerror_r(int err, char *buf, int size)` uses `SI_STRERR` |

The answers are in section 14.

### 33 mount

| | |
|---|---|
| in | HL = source; DE = directory; B = file system type; C = flags (bit 0: read-only, recorded in the mount table; the kernel does not refuse writes for it) |
| errors | `EPERM` (root only), `ENOENT` (the directory), `EBUSY` (the directory is not on the RAM file system, or is a mount point), `ENODEV` (the type), `ENOMEM`, what the M4 or the disc answers |
| C | none (`mount`, which is setuid root and lets users mount the `/etc/fstab` entries marked `user`) |

| type | |
|---|---|
| 1 ramfs | a new empty RAM file system: `tmpfs` (`/tmp`) |
| 2 devfs, 3 procfs | `/dev`, `/proc` |
| 5 m4fs | the M4 Board's SD card. Source `/dev/m4`: the top of the card; a longer source (`/dev/m4/usr`): the card's folder named after the mount point's path, made if it is not there |
| 6 cpmfs | the disc in drive A (AMSDOS / CP/M 2.2), read in at mount |

binfs (4) cannot be mounted by a program. There are 8 mount slots.

### 34 umount

| | |
|---|---|
| in | HL = the mount point |
| errors | `EPERM` (root only), `EINVAL` (nothing mounted there), `EBUSY` (a tmpfs that is not empty, a disc with open files) |
| C | none |

### 54 sync

| | |
|---|---|
| in | A = 0: write the root file system to the store (the SD card, or without an M4 the disc) if it changed; A = 1: the same, but only to an SD card and not while `STOP.SAV` is on it (init's call every ten seconds) |
| errors | what the store answers |
| C | `int sync(void)` (A = 0) |

What is mounted on the root file system is not part of the save.

### 55 reboot

| | |
|---|---|
| in | A = 0 halt; 1 restart the CPC |
| errors | `EPERM` (root only) |
| C | none |

Saves the root file system first (as `sync` with A = 0).

### 56 swap

| | |
|---|---|
| in | A = 1 on, HL = size in K (0: 128K; 32K to 1024K); A = 0 off |
| errors | `EPERM` (root only), `EBUSY` (already on), `EINVAL` (off when it is not on), `ENOMEM`, what the M4 answers |
| C | none (`swapon`, `swapoff`) |

The swap file is `LINCPC.SWP` on the SD card. Switching it off brings every page back first, so it needs that much memory.

### 51 klog

| | |
|---|---|
| in | HL = buffer; BC = bytes wanted; DE = offset in the kernel log |
| out | BC = bytes copied (at most 128; 0 at the end) |
| C | none (`dmesg`; `/dev/kmsg` reads the same log) |

## 9. The network (M4 Board)

Sockets are the M4 Board's: four TCP sockets for the whole system. A socket is a descriptor for `read`, `write` and `close`. Every call here fails with `ENETDOWN` when there is no board or its interface is down. Waits for the board sleep between polls, and other processes run meanwhile.

| # | call | in | out | errors | C |
|---|---|---|---|---|---|
| 39 | socket | A = type: 1 TCP stream, 2 datagram, 3 raw | A = descriptor | `EPROTO` (types 2 and 3: the board's firmware has only TCP), `EPERM` (raw, not root), `EMFILE` (the board's sockets are in use, or the process's descriptors) | `int socket(int type)` |
| 40 | connect | A = descriptor; HL = 4-byte address (a.b.c.d, in that order); DE = port | | `ECONNREFUSED`, `ETIMEDOUT` (the socket's limit; 10 seconds without one), `EINTR`, `EBADF` | `int connect(int fd, const char *address, int port)` |
| 41 | bind | A = descriptor; DE = port | | `EACCES` (below 1024, not root), `EADDRINUSE` | `int bind(int fd, int port)` |
| 42 | listen | A = descriptor | | | `int listen(int fd)` |
| 43 | accept | A = descriptor | A = the same descriptor | `ETIMEDOUT`, `EINTR`, `EIO` | `int accept(int fd)` |
| 44 | resolve | HL = host name; DE = 4-byte buffer | the address in the buffer | `EHOSTUNREACH`, `ENAMETOOLONG` | `int resolve(const char *name, char *address)` |
| 45 | netinfo | HL = 52-byte buffer | the buffer | | `int netinfo(char *buf)` |
| 46 | netcfg | A = 0 interface down, 1 up, 2 set the address: HL = 12 bytes (address, netmask, gateway) | | `EPERM` (root only), `EINVAL` | none (`ifconfig`) |

**accept** follows the board: the listening socket itself becomes the connection, and the same descriptor comes back. A server makes a new socket for each client. An `accept` that ran out of time leaves the board listening; the next `accept` on that socket goes on with the same wait.

**read** waits for bytes and gives 0 when the peer has closed; **write** may wait while the board sends. The time limits are `ioctl`s (section 5) and belong to the socket, so a child that inherited the descriptor sees them too.

**netinfo**'s buffer: `+0` flags (bit 0 an M4 Board, bit 1 the interface is up, bit 2 DHCP), `+1` address (4), `+5` netmask, `+9` gateway, `+13` name server, `+17` MAC (6), `+23` packets received (2), `+25` packets sent (2), `+27` bytes received (4), `+31` bytes sent (4), `+35` host name (16).

## 10. Screen and sound for games

[GAMES.md](GAMES.md) explains these with examples; here are the registers.

### 58 gfx

| | |
|---|---|
| in | A = request; C = mode; HL = buffer or value |
| out | BC = the answer |
| errors | `EBUSY` (another program holds the screen), `ENOTTY` (open: the caller is not in the foreground group of the console on the screen), `EINVAL` (a bad mode, or any request but `GFX_STATE` from a program that does not hold the screen) |
| C | `gfx.h`: `gfx_open`, `gfx_close`, `gfx_inks`, `gfx_wait`, `gfx_keys`, `gfx_press`, `gfx_scroll`, `gfx_state`, `gfx_mouse` |

| request | |
|---|---|
| `GFX_OPEN` 0 | C = mode 0, 1 or 2: the screen is the caller's, blank, in that mode, with the firmware's colours; the console stops echoing. Again by the holder: another mode |
| `GFX_CLOSE` 1 | back to the console, in Mode 2 |
| `GFX_INKS` 2 | HL = 17 bytes: pens 0–15 and the border, colours 0–26 |
| `GFX_WAIT` 3 | sleeps until the next frame; BC = 1 if the picture was lost meanwhile (the user went to another console and came back: redraw) |
| `GFX_KEYS` 4 | HL = 10 bytes: the keyboard matrix, a bit set for each key that is down |
| `GFX_SCROLL` 5 | HL = where the picture starts (CRTC, 0–2047) |
| `GFX_STATE` 6 | BC = 0 shown, 1 the user is elsewhere, 2 not the caller's |
| `GFX_PRESS` 7 | HL = 10 bytes: every key that went down since the last call |
| `GFX_MOUSE` 8 | HL = the SYMBiFACE II mouse's counts across (+ right), DE = up, since the last call; C = the buttons, B = those that went down since |

The screen comes back by itself when the holder ends or calls exec. Drawing is not a system call: section 18.

**For a program of root's that does not hold the screen** (since base 0.9.9, with a RAM expansion; `EPERM` for anyone but root, `EINVAL` on a plain 6128 or an older system). `mcpd` looks at the screen and plays the keyboard and the mouse with these ([MCP.md](MCP.md)); C: `int gfx_sys(int op, const void *p, int de, int c)` (`unistd.h`). Buffers must lie in the program's private memory (`#8000` up).

| request | |
|---|---|
| `GFX_LOOK` 32 | HL = 16 bytes: eight addresses of the kernel's, below |
| `GFX_READ` 33 | HL = 80 bytes to fill, DE = a page (D = the number of its bank in the kernel's list, E = the page in it, 0–63), C = where in the page they begin. Bank 0 is the screen's 16K, 1 and 2 the kernel's; a terminal's cells are in the bank its entry names |
| `GFX_TYPE` 34 | C = a character for the terminal that has the keyboard, as if typed: through its line discipline, past the layout. It is lost if the queue is full (64) |
| `GFX_POINT` 35 | HL = the mouse's counts across (+ right), DE = up (−128 to 127), C = the buttons: what the mouse's bottom half finds at the next tick. Wait until the byte at `mouse_evt` is 0 before the next one |
| `GFX_PUSH` 36 | HL = 10 bytes, the matrix of keys that are to seem held down (`GFX_KEYS` gives them with the real ones, until the next call); C = the key pressed now, 0–79 (line × 8 + bit; 255: none), E = its modifiers (1 SHIFT, 2 CTRL, 4 COPY). It goes the way of a real key: layout, CAPS LOCK, the hot keys, `GFX_PRESS` |

The addresses `GFX_LOOK` gives, a word each. The first six are in LOW, which every program sees; the last two in kernel bank 1 (`GFX_READ`: D = 1).

| | what begins there |
|---|---|
| 0 | what the screen shows (0–5 the consoles, 6–9 the desktops), the last console, the last desktop, the terminal that has the keyboard (255: none) |
| 1 | the text screen's scroll offset (2), the high byte of its address, its bank (0: at `#C000`), 2 bytes of the kernel's, the program that holds the screen (0: none), **1 while its picture is shown**, 1 byte, its console, its mode, its scroll offset (2), its 17 inks as the gate array has them (`#40`–`#5F`) |
| 2 | the 14 terminals, 32 bytes each (section 15, but for the bank and the address of their cells) |
| 3 | the language module: its bank (0: none), its address in the window (2), 1 if terminals have second bytes, its first page (2) |
| 4 | the queue of pressed keys: where the next goes in, where the next comes out (equal: none waits) |
| 5 | the mouse: 1 while counts wait (`mouse_evt`), 2 bytes, across, up, the buttons; 1 if the text desktops' pointer is shown, 1 byte, its column, its row |
| 6 | (bank 1) counts that the holder of the screen has not taken yet: across (2), up (2), the buttons, those pressed since its last `GFX_MOUSE` |
| 7 | (bank 1) a counter of the `GFX_KEYS` calls, from the first `GFX_PUSH` on |

### 59 snd

| | |
|---|---|
| in | A = request; C = channel or channels; HL = notes; B = count |
| out | BC = the answer |
| errors | `EBUSY` (another program has the sound), `EINVAL` |
| C | `snd.h`: `snd_play`, `snd_stop`, `snd_busy`, `snd_close` |

| request | |
|---|---|
| `SND_PLAY` 0 | C = channel 0–2, HL = notes of 6 bytes, B = how many: BC = how many went into the queue (8 a channel). The first play makes the sound the caller's |
| `SND_STOP` 1 | C = channels (bits 0–2): their queues dropped, silent |
| `SND_BUSY` 2 | C = channel: BC = notes left, the one playing counted |
| `SND_CLOSE` 3 | silence; the sound is free for another program |

A note is period (2 bytes), noise, volume and fade, frames, slide ([GAMES.md](GAMES.md), section 5). The sound is freed when its owner ends or calls exec.

## 11. Debugging: ptrace

### 57 ptrace

| | |
|---|---|
| in | A = request; C = pid; HL = address; DE = data |
| out | BC = the answer |
| errors | `ESRCH` (no such process, or it ended), `EPERM` (not its tracer; attach to init, to itself, to another user's process, or to a setuid program without being root), `EBUSY` (traced already; not stopped; stopped inside a system call; its memory lies over the debugger's), `EINVAL` (an address it may not touch) |
| C | `int ptrace(int request, int pid, unsigned addr, int data)` |

| request | |
|---|---|
| `PT_ATTACH` 1 | trace pid; it stops (`SIGSTOP`) |
| `PT_DETACH` 2 | it goes on, untraced |
| `PT_CONT` 3 | a stopped one goes on |
| `PT_STATUS` 4 | BC = 0 running, 1 stopped in its own code, 2 stopped inside a system call; + 256 × the signal |
| `PT_WAIT` 5 | the same once it has stopped (sleeps until then); `ESRCH` when it ended |
| `PT_PEEK` 6 | BC = the byte at HL; for code E = its bank |
| `PT_POKE` 7 | E = the byte; D = the bank, for code |
| `PT_GETREGS` 8 | HL = 26 bytes: AF BC DE HL IX IY AF' BC' DE' HL' PC SP, the bank, 0 |
| `PT_SETREGS` 9 | HL = the same; SP and the bank are not changed |

`PT_PEEK` and `PT_POKE` reach the process's private memory (`#8000` up) and the pages of its own code (an address in `#4000-#7EFF` and its bank), nothing else; the code of `/bin` programs is shared and cannot be changed. A breakpoint is the byte `#F7` (`RST #30`). The whole story, with spawning a program traced: [SDK.md](SDK.md), section 10.

## 12. Kernel modules: languages (60) and the desktop (61)

A kernel module is kernel code that is not in the system image: it is loaded at run time into a run of pool pages and called with its bank mapped in the window. There are two, built by `tools/mklgmod.py`:

| | source | file | loaded by | call |
|---|---|---|---|---|
| the language module | `src/lang/kmod.asm` | `/usr/lib/lang/kmod.bin` | `lang` | 60 |
| the desktop's module | `src/desk/kmod.asm` | `/usr/lib/desk/kmod.bin` | `desk -k`, from `/etc/rc`, with 1MB of RAM or more | 61 |

**The file**: `"LM"`, 1, the size of the code (2 bytes), n (2 bytes), n offsets (2 bytes each) of the high bytes to relocate, then the code. The module is assembled at `#4000` and at `#4100`, and the offsets are where the two differ: the loader adds the page it was given (its address in the window minus `#4000`, divided by 256) to each of those bytes.

**Loading** is the same for both calls, root only (`EPERM`):

| op | |
|---|---|
| 0 | B = pages: a run of pool pages for the module (the old module goes first): HL = its address in the window. `ENOMEM` |
| 1 | BC = bytes (at most 128) from HL to offset DE of those pages |
| 2 | on: the module's initialisation runs and from then on it is used. `ENOEXEC`: it was built for another kernel (below); `ENOMEM` (60: no room to give the terminals their second bytes), `EINVAL` (61: no pages) |
| 3 | off: the module goes. 61: `EBUSY` while a live process holds its pictures |

**The kernel's stamp**: a module calls LOW's routines and uses its variables at the addresses of one build of the kernel, so LOW carries a stamp at `#0040` (a word: a CRC-16 of the addresses of its labels, written by `tools/kstamp.py` after the build) and each module the stamp of the LOW it was built for, after its entries: `"KS"` and the word, at +9 in the desktop's module, at +15 in the language module. Operation 2 refuses a module whose stamp is not this kernel's (`ENOEXEC`; plan item 104), and `lang` and `desk -k` look before they load one.

C: `int lang_sys(int op, const void *p, int de, int bc)` (`unistd.h`) and `int desk_sys(int op, const void *p, int de, int bc)` (`desk.h`): A = op, HL = p, DE = de, BC = bc; they give HL, or −1. So the pages of op 0 go as `n << 8`.

The language module holds the glyphs beyond ASCII, the keyboard layouts and the code that gives terminals a second byte per cell ([ARCHITECTURE.md](ARCHITECTURE.md), section 3; [USAGE.md](USAGE.md), section 21). Call 60 has only the four operations above.

### 61 desk: the desktop's operations

Operations 4 and up are the module's (`ENOSYS` while it is off), for any process. It keeps a mailbox per process and the banks of the desktop's picture ([DESKTOP.md](DESKTOP.md); `desk.h` wraps them).

| op | in | out | errors |
|---|---|---|---|
| 4 `DESK_JOIN` | B = pages (1–4): a mailbox of 4 messages a page for the caller (an old one goes) | HL = 0 | `ENOMEM`, `EINVAL` |
| 5 `DESK_LEAVE` | the caller's mailbox goes; if it was the desktop, there is none now | HL = 0 | |
| 6 `DESK_SEND` | C = pid (0: the desktop), HL = message, B = its length (1–62) | | `ESRCH` (no such process in the desktop), `EAGAIN` (its mailbox is full), `EINVAL` |
| 7 `DESK_RECV` | HL = 64-byte buffer; DE = jiffies to wait (0: do not wait; −1: for ever) | HL = length + 1, 0 if none came; the buffer gets the sender's pid, then the message | `EINVAL` (the caller has no mailbox), `EINTR` |
| 8 `DESK_SERVER` | C = 1: the caller (which has joined) is the desktop; C = 0: ask | C = 0: HL = the desktop's pid, 0 if there is none | |
| 9 `DESK_PICTURE` | B = whole banks (1–8); HL = B + 5 bytes to fill | the buffer: the banks' bank bytes, the screen's bank byte, the addresses of `bank_set` and `cur_bank` in LOW | `EBUSY` (another live process has the pictures), `ENOMEM`, `EINVAL` |
| 10 `DESK_UNPICTURE` | the picture banks go back: their owner, root, or anyone once the owner has ended | HL = 0 | `EPERM` |

With the operations at the C level (`desk_sys(6, msg, 0, n << 8 | pid)` and so on) the wrapper's BC becomes B and C.

**How the kernel calls a module.** The module starts with three jumps: `+0` init, `+3` an operation (A, HL, DE, BC from the caller), `+6` off (CF if it refuses). The kernel reaches them with a far call whose address and bank it patched in when the module was switched on; the module runs in kernel mode with IX = the calling process and must keep IY. A module may sleep (`DESK_RECV` does); its variables are its own pages, and what belongs to one call stays on the caller's stack.

## 13. Reading a ROM (62)

### 62 romread

| | |
|---|---|
| in | A = upper ROM slot (0–31); HL = address in it (`#C000-#FFFF`); DE = buffer; C = count (1–128) |
| out | HL = count |
| errors | `EINVAL` (a slot, an address or a count out of range, or a read past `#FFFF`) |
| C | `int romread(int slot, unsigned addr, void *buf, int n)` (in `libc.asm`; a program declares it) |

Pages the ROM in with interrupts off, copies, and puts the M4 Board's slot back. `/etc/cpkrom` reads the package manager out of the ROMs `LCP1` to `LCP3` this way ([CPK.md](CPK.md)).

## 14. Numbers

### Errors

| errno | name | text (`strerror_r`) |
|---|---|---|
| 1 | `EPERM` | Operation not permitted |
| 2 | `ENOENT` | No such file or directory |
| 3 | `ESRCH` | No such process |
| 4 | `EINTR` | Interrupted system call |
| 5 | `EIO` | Input/output error |
| 6 | `ENXIO` | No such device or address |
| 7 | `E2BIG` | Argument list too long |
| 8 | `ENOEXEC` | Exec format error |
| 9 | `EBADF` | Bad file descriptor |
| 10 | `ECHILD` | No child processes |
| 11 | `EAGAIN` | Resource temporarily unavailable |
| 12 | `ENOMEM` | Cannot allocate memory |
| 13 | `EACCES` | Permission denied |
| 16 | `EBUSY` | Device or resource busy |
| 17 | `EEXIST` | File exists |
| 18 | `EXDEV` | Invalid cross-device link |
| 19 | `ENODEV` | No such device |
| 20 | `ENOTDIR` | Not a directory |
| 21 | `EISDIR` | Is a directory |
| 22 | `EINVAL` | Invalid argument |
| 23 | `ENFILE` | Too many open files in system |
| 24 | `EMFILE` | Too many open files |
| 25 | `ENOTTY` | Inappropriate ioctl for device |
| 28 | `ENOSPC` | No space left on device |
| 29 | `ESPIPE` | Illegal seek |
| 30 | `EROFS` | Read-only file system |
| 32 | `EPIPE` | Broken pipe |
| 36 | `ENAMETOOLONG` | File name too long |
| 38 | `ENOSYS` | Function not implemented |
| 39 | `ENOTEMPTY` | Directory not empty |
| 40 | `ENETDOWN` | Network is down |
| 41 | `ECONNREFUSED` | Connection refused |
| 42 | `ETIMEDOUT` | Connection timed out |
| 43 | `EHOSTUNREACH` | No route to host |
| 44 | `EPROTO` | Protocol not supported |
| 45 | `EADDRINUSE` | Address already in use |
| 46 | `ENOTCONN` | Transport endpoint is not connected |

`EMAX` is 46. The numbers are Linux's where Linux has the same error, except the network's 40–46. Any other number reads as "Unknown error".

### Signals

| | | default action | can be ignored |
|---|---|---|---|
| 1 | `SIGHUP` | exit | yes |
| 2 | `SIGINT` | exit (Ctrl+C with `TL_ISIG`) | yes |
| 3 | `SIGQUIT` | exit | yes |
| 5 | `SIGTRAP` | exit; a traced process stops (a breakpoint) | no |
| 9 | `SIGKILL` | exit | no |
| 13 | `SIGPIPE` | exit (raised by a write to a pipe without readers; not in `lincpc.h`) | no |
| 15 | `SIGTERM` | exit | yes |
| 18 | `SIGCONT` | a stopped process goes on | |
| 19 | `SIGSTOP` | stop | no |
| 20 | `SIGTSTP` | stop (Ctrl+Z with `TL_ISIG`) | yes |

Signals cannot be caught. A fatal signal ends the process on its way out of a system call, or at once if it was preempted in its own code; a sleeping process is woken (the sleep fails with `EINTR`) and then ends. The exit status is `#80` + the signal: 130 for `SIGINT`, 133 for `SIGTRAP`.

### Open flags

| | | |
|---|---|---|
| `O_RDONLY` | 1 | read |
| `O_WRONLY` | 2 | write |
| `O_RDWR` | 3 | both |
| `O_CREAT` | 4 | make the file if it is not there |
| `O_TRUNC` | 8 | empty it (with `O_WRONLY`) |
| `O_APPEND` | 16 | write at the end |
| `O_DIR` | 32 | (kernel use) |
| `O_EXCL` | 64 | fail with `EEXIST` if it exists (RAM file system) |

Note that `O_RDONLY` is 1, not 0.

### Mode bits

`S_IFMT` `#F000`: `S_IFDIR` `#4000`, `S_IFREG` `#8000`, `S_IFCHR` `#2000`, `S_IFIFO` `#1000`. `S_ISUID` `#0800`, `S_ISGID` `#0400`, `S_ISVTX` `#0200` (sticky: in `/tmp` only a file's owner, the directory's owner or root removes it), and the nine permission bits.

### wait flags

`WNOHANG` 1, `WUNTRACED` 2.

### File system types (`st_fs`, mount)

1 ramfs, 2 devfs, 3 procfs, 4 binfs, 5 m4fs, 6 cpmfs.

### sysinfo selectors

| selector | index | answer |
|---|---|---|
| `SI_MEM` 0 | | 12 bytes: `+0` RAM in K (2), `+2` pool pages (2), `+4` free pool pages (2), `+6` RAM banks, `+7` free pages of process memory (of 127 with more than 5 banks, of 64 without), `+8` processes, `+9` pages of the swap map (0: no swap), `+10` swap slots in use (2) |
| `SI_PROC` 1 | slot 0–23 | the 64-byte process entry (section 15); state 0 is a free slot |
| `SI_TERM` 2 | terminal 0–13 | the 32-byte terminal entry (section 15) |
| `SI_UNAME` 3 | | four NUL-terminated texts: `LinCPC`, the release (`0.9.9`: package base's version, src/release.asm), `#1 PREEMPT Z80 Mode-2`, `z80` |
| `SI_BANK` 4 | bank 0 up to the number of banks − 1 | 3 bytes: the bank byte (Gate Array value), its owner, its free pages |
| `SI_MOUNT` 5 | slot 0–7 | the 32-byte mount entry (section 15); words 0 at `+0`: a free slot |
| `SI_HW` 6 | | 5 bytes: `+0` the M4 Board's ROM slot + 1 (0: no board), `+1` 1 if the SYMBiFACE II clock answered, `+2` 1 if the mouse is on, `+3` the clock's source (as in `time`), `+4` the boot device (0 disc, 1 ROM) |
| `SI_LOAD` 7 | | 6 bytes: jiffies since boot (4), idle jiffies (2) (`top`) |
| `SI_STRERR` 8 | errno | 40 bytes: the error's text |

Numbers of two bytes are the low byte first.

## 15. Structures

### stat (16 bytes)

| offset | C field | |
|---|---|---|
| +0 | `st_mode` | type and permission bits |
| +2 | `st_uid` | owner |
| +4 | `st_gid` | group |
| +6 | `st_size` | size, the low 16 bits |
| +8 | `st_sizehi` | the high 16 bits (only a file of the SD card can pass 64K) |
| +10 | `st_time` | FAT time: hour << 11 \| minute << 5 \| second / 2 |
| +12 | `st_date` | FAT date: (year − 1980) << 9 \| month << 5 \| day; 0 where the file system keeps no dates (the disc) |
| +14 | `st_nlink` | links (a byte) |
| +15 | `st_fs` | the file system's type (a byte) |

Files of the SD card appear as owned by root, group `users`, 0664 and directories 0775, unless their directory's `PERM.SAV` says otherwise; files of the disc as root, `users`, `rwxrwxr-x`. Devices show their own mode, and a terminal its current owner. `/bin` entries show the program table's mode.

### The process entry (`SI_PROC`, 64 bytes)

| offset | | |
|---|---|---|
| +0 | state | 0 free, 1 running, 2 ready, 3 sleeping, 4 blocked, 5 zombie |
| +1 | pid | |
| +2 | parent's pid | |
| +3 | process group | |
| +4 | flags | bit 0 stopped, 1 a timeout ended its sleep, 2 a signal ended its sleep, 3 its stop was reported, 4 a kernel thread |
| +5 | nice + 20 | 0–39 |
| +6 | time slice left | |
| +7 | in the kernel | |
| +8 | saved SP (2) | |
| +10 | saved window bank | |
| +11 | the program's bank at the last system call | |
| +12 | first page of its area in HIGH | |
| +13 | pages of its area | |
| +14 | wait channel (2) | |
| +16 | timer, jiffies (2) | |
| +18 | pending fatal signal | |
| +19 | ignore mask | bit 0 `SIGINT`, 1 `SIGTSTP`, 2 `SIGTERM`, 3 `SIGHUP`, 4 `SIGQUIT` |
| +20 | exit status | |
| +21 | CPU time, jiffies (3) | |
| +24 | controlling terminal | 0–13, `#FF` none |
| +25 | desktop | 1–4, 0 none |
| +26 | real uid (2) | |
| +28 | effective uid (2) | |
| +30 | real gid (2) | |
| +32 | effective gid (2) | |
| +34 | supplementary groups (4 × 2) | `#FFFF` unused |
| +42 | umask (2) | |
| +44 | descriptors (8) | indexes into the system's file table, `#FF` closed |
| +52 | name (8) | NUL-padded |
| +60 | stop signal | |
| +61 | start time (2) | seconds after boot |
| +63 | program table index | `#FF`: a program from a file |

`ps`, `top` and `service` read it. It is a copy taken at the moment of the call.

### The terminal entry (`SI_TERM`, 32 bytes)

| offset | | |
|---|---|---|
| +0 | flags | bit 0 in use, 1 on the screen, 2 cursor on, 3 cursor drawn, 4 window not covered, 5 to be redrawn, 6 minimised, 7 end of file typed |
| +1 | columns | |
| +2 | rows | |
| +3, +4 | screen column and row of its top left cell | |
| +5, +6 | cursor column and row | |
| +7 | bank of its buffer | |
| +8 | address of its buffer (2) | |
| +10..+12 | escape sequence state | |
| +13 | attribute | `#80` inverse |
| +14, +15 | input queue head and tail | |
| +16 | length of the line being edited | |
| +17 | a line is ready | |
| +18 | foreground process group | |
| +19 | owner's uid (2) | |
| +21 | mode (2) | 0620 when someone is logged in |
| +23 | line flags | `TL_` bits |
| +24, +25 | saved cursor; for a remote terminal its output ring's head and tail | |
| +26 | current cell pointer (2) | |
| +28 | desktop | 1–4 for a window, 0 for a console, `#80` and up: a remote terminal |
| +29 | z order | |
| +30 | someone is logged in | |
| +31 | bank table index of its buffer | |

### The mount entry (`SI_MOUNT`, 32 bytes)

`+0` the inode it is mounted on (2; 0: free), `+2` type, `+3` flags (bit 0 read-only), `+4` its root (ramfs: root inode; binfs: 0 `/bin`, 1 `/sbin`; m4fs: 0 the top of the card, 1 a folder), `+6` uid and `+8` gid shown for its files, `+10` the mount point (22 bytes).

## 16. Devices: /dev

| device | mode | |
|---|---|---|
| `null` | 0666 | reads end of file, writes vanish |
| `zero` | 0666 | reads zeros (128 a call), writes vanish |
| `tty` | 0666 | the caller's controlling terminal (`ENXIO`: none) |
| `console`, `tty0` | 0600 | the console on the screen |
| `tty1` … `tty6` | 0620, its user's | the consoles |
| `pts0` … `pts7` | 0620, its user's | windows and remote terminals |
| `rtc` | 0444 | text: the date and time, `yyyy-mm-dd hh:mm:ss` |
| `mem` | 0640 | reads the kernel's address space from the file position (`lseek`) |
| `m4` | 0660 | text about the M4 Board; the source of SD card mounts |
| `fd0` | 0660 | text about the disc drive; the source of disc mounts |
| `net0` | 0644 | text about the network interface |
| `kmsg` | 0644 | reads the kernel log; a write adds a line |
| `mouse` | 0444 | text about the mouse |

All are owned by root. A terminal device belongs to whoever is logged in on it (`TIOCSLOGIN`), so one user cannot read another's. A terminal accepts `ioctl` (section 5); writing a device that is only text gives `EINVAL`. `/dev` itself is a directory, `dr-xr-xr-x`.

## 17. The file system

### Layout

```
/bin  /sbin       the programs of the system image (binfs: the program table, read-only but for chmod by root)
/dev              devices (devfs)
/proc             meminfo uptime version consoles desktops mounts net/tcp net/dev <pid>/status <pid>/cmdline
/etc              configuration (below)
/tmp              tmpfs, 1777
/usr/bin          programs in files: the third place the shell looks, after /bin and /sbin
/usr/lib          libraries and kernel modules (lang/kmod.bin, desk/kmod.bin, libc.lib of cc)
/usr/include      headers of cc
/home/<user>      homes, 0700 (cpc and guest are made at the start)
/root             root's home, 0700
/var/log          auth.log (0640 root)
/var/lib          programs' state: cpk/ (installed packages), hellendb/
/var/mail         mail
/mnt              the SD card (m4fs), on request
/media/fd0        the disc in drive A (cpmfs), on request
```

Everything that is not mounted is the RAM file system: up to 240 inodes, files and directories as chains of 256-byte pages. It is saved to `LINCPC.SAV` on the SD card (or the disc without an M4) and restored at boot ([ARCHITECTURE.md](ARCHITECTURE.md), section 4). Mounted file systems are not part of the save.

### Mounts at boot

The kernel mounts `/dev`, `/proc`, `/bin`, `/sbin` and `/tmp`. `/etc/rc` mounts `/usr` and `/home` on the SD card's folders `usr` and `home` (with an M4 Board; without one they stay on the RAM file system), as `/etc/fstab` says:

```
none        /tmp        tmpfs  rw
/dev/m4     /mnt        m4fs   rw,user,noauto
/dev/m4/usr /usr        m4fs   rw,noauto
/dev/m4/home /home      m4fs   rw,noauto
/dev/fd0    /media/fd0  cpmfs  rw,user,noauto
```

`mount` lets a user other than root mount the entries marked `user`.

### Files the system reads

| file | read by | |
|---|---|---|
| `/etc/rc` | init, at boot as root | a shell script: mounts, `/etc/cpkrom -b`, `lang`, `desk -k`, services |
| `/etc/passwd` | the library, login, the account tools | `name:x:uid:gid:comment:home:shell` |
| `/etc/group` | the library, login | `name:x:gid:members` |
| `/etc/shadow` | login, su, sudo, passwd (0600 root) | `name:$S$salt$hash:fails,changed` ([ARCHITECTURE.md](ARCHITECTURE.md), section 6) |
| `/etc/login.defs` | passwd, login, the account tools | `PASS_MIN_LEN`, `PASS_MAX_DAYS`, `LOGIN_RETRIES` |
| `/etc/sudoers` | sudo (0440) | users and `%groups` |
| `/etc/fstab` | mount | as above |
| `/etc/profile` | every login shell, before `~/.profile` | |
| `/etc/skel` | useradd | what a new home is made after (its mode too) |
| `/etc/issue`, `/etc/motd` | getty, login | |
| `/etc/hostname` | the shell's prompt, login, `hostname` | |
| `/etc/svctab` | service | `name:program and its arguments` |
| `/etc/cpk/sources` | cpk | a repository URL a line ([CPK.md](CPK.md)) |
| `/etc/cpkrom` | `/etc/rc` | puts `cpk` in place from the ROMs (section 13) |
| `/etc/inittab`, `/etc/network` | | in the seed image; no program of the image reads them now |

On the SD card the system also uses `LINCPC.SAV` and `LINCPC.NEW` (the saved root file system; only root can reach them through `/mnt`), `LINCPC.SWP` (swap), `STOP.SAV` (its presence stops init's automatic saves) and a `PERM.SAV` per directory (owners and modes).

## 18. Programs

### Where a program comes from

`spawn` and `exec` start either a program of the system image (an entry of `/bin` or `/sbin`: name, bank, entry, pages of memory, mode) or an executable file. A file is loaded when it is a regular file on the RAM file system or on the SD card; on the disc it is `ENOEXEC`. Beyond the `x` bit, the file's owner decides: root starts any; another user a file owned by root or by himself, and neither if group or others can write it (`EACCES`). Setuid and setgid bits of a file are ignored.

The file is in the `LX` format, described in [SDK.md](SDK.md), section 6: a header (`"LX"`, version 2, pages of private memory, parts, entry, far call records), then up to 8 parts, each with its relocation tables. The kernel accepts 2 to 96 pages of private memory. Each part is loaded into a run of free pages of one RAM bank and relocated there; a program of more than 64K has its last parts in a second file, `<name>.1`, in the same directory, which passes the same checks. Version 1 (the output of `cc`) is still loaded.

### What a program gets

| | |
|---|---|
| code | in the window, `#4000-#7EFF`, in its bank (a part of up to 15.8K). The kernel maps it whenever the program runs |
| private memory | its area in HIGH (`#8000` up): 2–96 pages of 256 bytes, in one piece, at an address fixed while it lives. All processes share 64 pages, 127 with a RAM expansion; the pages of processes that are not running may be kept elsewhere meanwhile ([ARCHITECTURE.md](ARCHITECTURE.md), section 1) |
| at start | HL = the argument string (at the top of the area), IY = the private data; SP below the argument string; the other registers 0 |
| exit | `RET` with the status in A (the frame's return address leads to `exit`), or system call 0 |

The area starts with a header the kernel keeps; IY points behind it, and must not be changed (the library and the kernel's far call code use it):

| offset in the area | IY + | |
|---|---|---|
| 0 | −56 (`UY_CWD`) | current directory, 48 bytes, an absolute path |
| 48 | −8 (`UY_ERRNO`) | set by `perror`: a final status of 0 becomes 1 |
| 49 | −7 | argument pointer |
| 51 | −5 | the library's scratch pointer |
| 53 | −3 | 3 bytes of kernel scratch (`wait` keeps its arguments there) |
| 56 | 0 | the program's private data; the stack grows down from the arguments at the top |

A program in several parts has its data here too, and its first four bytes (IY+0 to IY+3) are the far stack's pointer and limit ([SDK.md](SDK.md), sections 3 and 6).

### The fixed addresses in LOW

Besides the `RST` vectors (section 1), a program that holds the screen (`GFX_OPEN`) draws by calling five routines at fixed addresses, in user mode. They draw only for the holder and only while its picture is on the screen:

| address | name | |
|---|---|---|
| `#0068` | `GFX_BLIT` | HL = source, DE = screen offset, B = width in bytes, C = height in lines: copy a picture to the screen |
| `#006B` | `GFX_BLITM` | the same through a mask (mask and picture byte by byte) |
| `#006E` | `GFX_SAVE` | the screen to memory at HL |
| `#0071` | `GFX_FILL` | A = the byte to fill with |
| `#0074` | `GFX_COPY` | HL = screen offset of the source: screen to screen |

The C functions are `gfx_blit`, `gfx_blitm`, `gfx_save`, `gfx_fill` and `gfx_copy` (`gfx.h`; [GAMES.md](GAMES.md), section 2).

### Limits

| | |
|---|---|
| processes | 24 (pids 2–250) |
| descriptors | 8 a process, 40 open files in the system |
| pipes | 6, 256 bytes each |
| sockets | 4 (the M4 Board's) |
| mounts | 8 |
| RAM file system | 240 inodes (with `/tmp`); names of 14 characters |
| paths | 63 characters; the current directory 47 |
| arguments | 120 characters for spawn and exec; 11 arguments after `argv[0]` in a C program |
| terminals | 6 consoles, 8 windows or remote terminals; 4 desktops |
| a read | at most 128 bytes from a pipe, a terminal, a socket, `/proc`, `/dev/zero`, `/dev/mem`, `/dev/kmsg` |
