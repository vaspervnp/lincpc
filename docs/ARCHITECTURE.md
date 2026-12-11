# LinCPC architecture

LinCPC replaces the CPC firmware completely: once the loader has copied the system into RAM it disables both ROMs, takes over the interrupt, the keyboard, the CRTC and the Gate Array, and never calls the firmware again. The only thing it keeps from the ROM is the character set, copied once at boot.

## 1. Memory

```
#0000-#3FFF  LOW   base RAM page 0   kernel core: always mapped
#4000-#7FFF  WIN   bank window       one 16K bank at a time (code or data)
#8000-#BFFF  HIGH  base RAM page 2   per-process areas: always mapped
#C000-#FFFF  SCR   base RAM page 3   the Mode 2 screen: always mapped
```

| Bank (Gate Array value) | Contents |
|---|---|
| `#C0` (base page 1) | data pages; at boot it carries the seed root file system |
| `#C4` K1 | kernel bank 1: processes, VFS, files, system call bodies, program table |
| `#C5` K2 | kernel bank 2: clock/RTC, display and window manager, M4 storage and sockets, `/proc` |
| `#C6` U1 | user bank 1: `init`, `getty`, `login`, `sh`, `su`, `sudo`, account tools |
| `#C7` U2 | user bank 2: all other commands |
| expansion banks | data pages (512K: `#C4–#FF` on port `#7Fxx`; a second 512K on `#7Exx`) |

**LOW** holds everything that must be reachable whatever bank is in the window: the RST vectors, the interrupt handler, the context switch and scheduler, the system call gate, the far-call gate, the page allocator, the terminal driver, the keyboard scanner and the shared library that user programs call directly. Code and constants take 6.5K, variables about 3.5K, and the 1K font sits at `#3C00`.

**Pages.** All dynamic kernel memory is 256-byte pages inside banks. The last page of every bank is its page table: 63 words, one per page — 0 free, `#FFFF` end of chain, otherwise the id of the next page. A page id is `bank index << 8 | page`, so a chain can run across banks, and id 0 means "no page". Files, directories, the inode table, pipe buffers, console and window buffers and the kernel log are all page chains. Code banks give the pages their code does not use to the pool. `far_rd` / `far_wr` copy between a page and kernel memory; because they switch the window, their other operand must be in LOW or HIGH — the one rule banked kernel code has to respect.

**Detection.** At boot the kernel writes a signature into every candidate bank on ports `#7Fxx` and `#7Exx`, and keeps those that hold it without aliasing an earlier one. A plain 6128 reports 128K and 5 banks; with a SYMBiFACE II it reports 576K and 33 banks.

**Process memory.** Each process gets 2–5 consecutive 256-byte pages of HIGH, fixed by its entry in the program table. The area starts with a 56-byte header (current directory, kernel scratch); the program's private data follows at `IY`; the argument string is at the top and the stack grows down from it. The kernel runs a process's system calls on that same stack. HIGH is never remapped, so a context switch does not copy memory.

## 2. Kernel

**Interrupts and scheduling.** The Gate Array interrupts 300 times a second; every sixth one is a jiffy (50 Hz). The handler scans the keyboard matrix and counts time. If the interrupted code was a user program, it pushes a full frame — PC, AF, BC, DE, HL, IX, IY and the alternate set — on the process's stack and enters the scheduler on a private stack; if it was kernel code, it returns at once. The kernel is therefore **not preemptible, and user code always is**. That removes most locking: kernel data, the bank window and the screen are only ever touched with preemption off, which is how video memory and the M4's shared response buffer are serialised (the M4 additionally has a sleeping lock, because its commands block).

The scheduler is round-robin over ready processes. A time slice is `(44 − nice) / 4` jiffies with `nice` stored as 0–39, so `nice -n 19` gets one jiffy and a default process six. Before choosing, the scheduler runs the bottom halves: timers, the software clock, keyboard translation, the mouse, console switches, window repaints and the status bar.

**Sleeping.** `ksleep(channel, timeout)` / `wakeup(channel)`: a blocked process saves its registers on its stack and calls the scheduler. A signal interrupts a sleep with `EINTR`.

**Process table.** 24 entries of 64 bytes: state, pid, ppid, process group, nice, saved SP, saved bank, area, wait channel, timer, pending signal, ignore mask, exit status, CPU time, controlling terminal, desktop, real and effective uid and gid, four supplementary groups, umask, eight descriptors, name, start time. `ps` reads it through `sysinfo`.

**Signals.** `SIGHUP INT QUIT KILL TERM CONT STOP TSTP`. They can be ignored (except KILL and STOP) but not caught: the default action is exit, stop or continue. A fatal signal is taken on the way out of a system call, or by redirecting the saved PC of a preempted process. A user may signal only processes with the same uid.

**Programs.** There is no loader. `/bin` and `/sbin` are a file system view (`binfs`) of the program table in K1: name, bank, entry point, pages of private memory, mode. `spawn(path, args, fd map)` creates a child running a program; `exec` replaces the caller. The setuid bit of the entry gives the new process effective uid 0. A program starts with `HL` = argument string and `IY` = private data, and a plain `RET` exits with `A` as status.

**System calls.** `RST #08` followed by the call number; arguments in A, HL, DE, BC; carry set and `A` = errno on failure; IX and IY preserved. The gate saves the caller's bank, maps K1 and dispatches through a table; bodies in K2 are reached with the far-call gate (`RST #10`).

| | | | | |
|---|---|---|---|---|
| 0 exit | 11 pipe | 22 getuid | 33 mount | 44 resolve |
| 1 spawn | 12 stat | 23 getgid | 34 umount | 45 netinfo |
| 2 wait | 13 fstat | 24 setuid | 35 sysinfo | 46 netcfg |
| 3 getpid | 14 chdir | 25 setgid | 36 nice | 47 exec |
| 4 kill | 15 mkdir | 26 setgroups | 37 vt | 48 signal |
| 5 sleep | 16 unlink | 27 getgroups | 38 wm | 49 setpgid |
| 6 open | 17 rmdir | 28 umask | 39 socket | 50 sigexit |
| 7 close | 18 rename | 29 time | 40 connect | 51 klog |
| 8 read | 19 chmod | 30 stime | 41 bind | 52 yield |
| 9 write | 20 chown | 31 uptime | 42 listen | 53 seek |
| 10 dup2 | 21 readdir | 32 ioctl | 43 accept | 54 sync |

## 3. Display, consoles and desktops

The CRTC is programmed once for Mode 2 and the mode bits are never changed. Row 0 is the status bar: what is on screen, the desktop, the session's user, process count, free memory, date and time.

**Terminals.** There are 14: tty1–tty6 are full-screen consoles (80x24 under the status bar), pts0–pts7 are windows (38x10). Each has a far block holding its input queue, its line-edit buffer and a cell buffer, so a terminal that is not on screen keeps accepting output; showing it repaints from the cells. A console's buffer is allocated the first time it is used. The visible console scrolls in hardware (CRTC R12/R13); windows scroll in software. Output understands the ANSI subset the tools use: cursor positioning and movement, erase display/line, inverse video, save/restore, reset.

**Line discipline.** Canonical mode edits a line in the kernel (DEL, Ctrl+U, Ctrl+D, optional masked echo for passwords); raw mode hands over keys as they come. With `ISIG`, Ctrl+C and Ctrl+Z send `SIGINT` / `SIGTSTP` to the terminal's foreground process group. Type-ahead survives a switch between the modes.

**Switching.** CTRL (or COPY) + f1–f6 shows a console, + f7 f8 f9 f0 a desktop; `chvt` does the same from a program. When a console comes on screen with nothing running on it — or loses its last process while on screen — the kernel tells `init`, which starts a `getty`. Consoles that are never visited cost nothing.

**Windows.** A desktop shows the windows assigned to it, drawn back to front with frames, a title (`pts1:top`) and a close box. The top window has the keyboard. COPY+key manages them; so does the mouse (click to raise, drag the title bar, click `[x]`), and `wmctrl`. COPY+RETURN asks `init` for a new terminal: owned by the user of the top window, or with a login prompt on an empty desktop. A window closes itself when its last process exits. Processes follow their window when it is sent to another desktop; that is the `WSID` column of `ps`.

**Mouse.** The SYMBiFACE II PS/2 mouse (port `#FD10`) is polled in the bottom half; the pointer is an inverted character cell, shown on desktops only.

## 4. File systems

Paths are resolved from `/` through a mount table (8 entries).

| Type | Mounted on | Backing |
|---|---|---|
| ramfs | `/` and any `tmpfs` mount (`/tmp`) | page chains; 96 inodes of 16 bytes (mode, uid, gid, size, mtime, first page, links); 16-byte directory entries |
| devfs | `/dev` | `null zero tty console tty0 tty1–6 pts0–7 rtc mem m4 fd0 net0 kmsg mouse` |
| procfs | `/proc` | text generated at `open`: `meminfo uptime version consoles desktops mounts net/tcp net/dev <pid>/status <pid>/cmdline` |
| binfs | `/bin` `/sbin` | the program table; `chmod` by root changes a program's mode bits |
| m4fs | `/mnt` (on request) | the M4 Board's SD card (FAT); files appear as `root:users`, mode 0664/0775 |

The root file system is unpacked at boot from a seed image built from `rootfs/` (records of type, mode, uid, gid, length, path, data), and its files are dated when the clock has been set. Permission checks use the effective uid, the effective gid and the supplementary groups; root bypasses them; the sticky bit restricts deletion in `/tmp`. Terminal devices belong to whoever is logged in on them (mode 0620), so one user cannot read or write another's console.

## 5. Hardware

**M4 Board.** Detected by its ROM signature. A command is sent byte by byte to port `#FE00` and kicked with `#FC00`; the answer is read from the board's ROM at the address stored at `#FF02`, with the upper ROM paged in for that moment. Storage commands implement `m4fs`. Sockets are the board's four TCP sockets: `socket connect bind listen accept read write close`, DNS through `resolve`, interface data through `netinfo`. Blocking operations poll the socket's state in the board's table and sleep between polls. Binding below port 1024, raw sockets and changing the interface are refused unless the caller is root.

**SYMBiFACE II.** The DS12885 clock is probed at `#FD15`/`#FD14`. If it answers with a valid date not before 11/12/2026, the kernel takes date and time from it and boots straight through. The mouse is described above; the board's RAM is found by the bank detection.

**Clock without an RTC.** Before `init` starts, the kernel asks on tty1 for the date as `dd/MM/yyyy` and the time as `HH:MM` or `HH:MM:SS`. A date that does not exist is "Invalid date"; a date before 11/12/2026 is rejected with its own message; both ask again. From then on a software clock counts jiffies. `date` (root) sets it under the same rules and writes the RTC if there is one.

## 6. Security

- **Identity.** Real and effective uid and gid and up to four supplementary groups per process, inherited by children. Only root may change them, except to return to the real uid.
- **Login.** `init` (pid 1) → `getty` on a terminal → `login`, which checks `/etc/shadow`, marks the terminal as the user's, sets groups, gid and uid, changes to the home directory and execs the shell. Three failures, each delayed two seconds, end the `getty`.
- **Passwords.** `/etc/shadow` is mode 0600 root. A field is `$S$<salt>$<hash>`: the password, padded, is used block by block as the key of Speck64/128 in a Davies–Meyer chain started from the salt, and the chain is run 32 times. `tools/mkpasswd.py` is the reference implementation and checks the cipher against its published test vector. `!` in front locks an account (`usermod -L`).
- **Privilege.** `su`, `sudo`, `passwd`, `mount`, `umount` and `openvt` are setuid root. `sudo` admits the users and `%groups` listed in `/etc/sudoers` after asking for the caller's own password; `mount` lets non-root users mount only `/etc/fstab` entries marked `user`. `login`, `su`, `sudo`, `passwd` and the account tools append to `/var/log/auth.log` (0640 root).
- **What it does not do.** There is no hardware protection on this CPU: the guarantees hold for the programs in the system image, which only use system calls.

## 7. Boot

`LINCPC.BAS` loads and calls `LCLOAD.BIN`. The loader reads the four code banks into `#C4–#C7` and stages the seed image and the kernel core, then disables interrupts, copies the core to `#0000` and the seed to bank `#C0`, and jumps to 0. The ROM path does the same from a small routine copied to RAM, which pages the five ROMs in one after another.

The kernel then clears its variables, takes the font, programs the hardware, finds the RAM, builds the page pool, creates tty1, probes the RTC and the M4, unpacks the root file system, mounts `/dev /proc /bin /sbin /tmp`, settles the date and executes `/sbin/init`.

## 8. Source map

```
src/defs.asm        constants, structure offsets, macros
src/low/            kernel core: core page term kbd lib ulib data
src/k1/             init proc vfs file progs data
src/k2/             clock disp m4 procfs data
src/u1/             init crypt login sh account
src/u2/             file proc sys net
src/rootfs.asm      seed image manifest (files under rootfs/)
src/loader.asm      disc loader          src/boot/   BASIC stubs
src/rom/            ROM boot stub, ROM images, SYMBiFACE II installer
tools/              fixjr.py mkpasswd.py cpctest.py rvm.sh
tests/smoke.lcs     scripted test for the headless emulator
```
