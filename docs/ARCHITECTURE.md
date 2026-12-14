# LinCPC architecture

LinCPC replaces the CPC firmware completely: once the loader has copied the system into RAM it disables both ROMs, takes over the interrupt, the keyboard, the CRTC and the Gate Array, and never calls the firmware again. The only thing it keeps from the ROM is the character set, copied once at boot.

## 1. Memory

```
#0000-#3FFF  LOW   base RAM page 0   kernel core: always mapped
#4000-#7FFF  WIN   bank window       one 16K bank at a time (code or data)
#8000-#BFFF  HIGH  base RAM page 2   per-process areas: always mapped
#C000-#FFFF  SCR   base RAM page 3   the Mode 2 screen: always mapped
```

With a RAM expansion the screen moves out of the CPU's way:

```
#0000-#3FFF  LOW   base RAM page 0   kernel core: always mapped
#4000-#7FFF  WIN   bank window       code and data banks, and base RAM page 1:
                                     the Mode 2 screen, mapped to be written
#8000-#FEFF  HIGH  base RAM pages 2-3  per-process areas: 127 pages
```

The CRTC shows any 16K page of base RAM, whatever the CPU sees, so the kernel points it at base page 1 (register 12) and the terminal code in LOW (`low/term.asm`) puts that page into the window around each write and the previous bank back afterwards: two `OUT`s per character drawn. Nothing else writes the screen; the window manager in K2 calls those routines. `kinit` makes the move after `mem_detect` when it found more than the 6128's five banks: base page 1 then stays out of the page pool, and the seed root file system that the loader left there is copied to pool pages first. A plain 6128 keeps the first layout, because there base page 1 is the only memory the pool has (the four code banks are full). The page at `#FF00` stays out of HIGH, so the top of an area, where its stack starts, is never `#0000`. One more thing covers `#C000-#FFFF` at times: the M4 Board's ROM, which holds the board's answers. While it is paged in, process memory there cannot be read, and that is where a system call's stack is. So the M4 driver pages it in only inside `m4_rom_copy` (`k2/m4.asm`), which copies the answer to `m4_ans` in LOW with interrupts off and without touching the stack.

| Bank (Gate Array value) | Contents |
|---|---|
| `#C0` (base page 1) | data pages; at boot it carries the seed root file system. With a RAM expansion: the screen |
| `#C4` K1 | kernel bank 1: processes, VFS, files, system call bodies, program table |
| `#C5` K2 | kernel bank 2: clock/RTC, display and window manager, M4 storage and sockets, `/proc` |
| `#C6` U1 | user bank 1: `init`, `getty`, `login`, `sh`, `su`, `sudo`, account tools |
| `#C7` U2 | user bank 2: all other commands |
| expansion banks | data pages: 64K blocks 0–7 on port `#7Fxx`, and seven more 512K segments on `#7Exx` … `#78xx` |

**LOW** holds everything that must be reachable whatever bank is in the window: the RST vectors, the interrupt handler, the context switch and scheduler, the system call gate, the far-call gate, the page allocator, the terminal driver (and the hooks of the language module, `lang.asm`), the keyboard scanner (which also remembers, in `kbd_hit`, every key that went down since a game last asked: `GFX_PRESS`) and the shared library that user programs call directly. Code and constants take 9K of the 9K they may, variables about 3.5K, and the 1K font sits at `#3C00`.

**Pages.** All dynamic kernel memory is 256-byte pages inside banks. The last page of every bank is its page table: 63 words, one per page — 0 free, `#FFFF` end of chain, otherwise the id of the next page. A page id is `bank index << 8 | page`, so a chain can run across banks, and id 0 means "no page". Files, directories, the inode table, pipe buffers, console and window buffers and the kernel log are all page chains. Single pages (files, directories, pipes) are taken from the top, the last bank and its last free page first. Runs of pages (the code of a program, a terminal's buffer) are taken from the bottom, and from the bank that has the fewest free pages among those with room enough (`pg_take_run`: best fit). So a program that ends leaves its pages in one piece, not as holes between the pages of files, and a large part after it (`csc`'s, a game's) still finds a bank with room for it: taking the first bank with room had small runs eat into the banks the large ones needed. Code banks give the pages their code does not use to the pool. `far_rd` / `far_wr` copy between a page and kernel memory; because they switch the window, their other operand must be in LOW or HIGH — the one rule banked kernel code has to respect.

**Detection.** RAM expansions follow the dk'tronics scheme: the value `11bbb1pp` written to a port with A15 = 0 maps 16K page `pp` of 64K block `bbb` at `#4000`, and the 4MB boards use A10–A8 of the port to choose one of eight 512K segments, `#7Fxx` the first and `#78xx` the last. At boot the kernel writes a number and a marker into all 256 combinations, highest first, and reads them back lowest first: a bank that is real and new still holds its own number, a mirror holds a lower one, and where there is no memory nothing matches. So nothing is assumed about the board: the 6128's own 64K, 256K, 512K, 1MB, 2MB and 4MB all come out of the same probe. A plain 6128 reports 128K and 5 banks, with a SYMBiFACE II 576K and 33 banks, with 4MB 4128K and 255 banks (the table's size; the board's last two banks stay unused).

A bank is named by one byte, `xx bbb s pp`: with `s` = 1 the port is `#7C + xx`, with `s` = 0 it is `#7B − xx`, so that `11bbb1pp` is the plain value for port `#7Fxx` and `#C4`–`#C7` are the four code banks. `#C0` means base RAM. Ports below `#7Cxx` have A10 = 0, which also selects the disc controller when A7 = 0, so the low byte of the port is always `#FF`.

**Process memory.** Each process gets 2–5 consecutive 256-byte pages of HIGH, fixed by its entry in the program table. The area starts with a 56-byte header (current directory, kernel scratch); the program's private data follows at `IY`; the argument string is at the top and the stack grows down from it. The kernel runs a process's system calls on that same stack. HIGH is never remapped, so a context switch does not copy memory. An area must be in one piece (the addresses in a program from a file are relocated to it, so it cannot move), and all 64 pages are shared (127 with a RAM expansion): an area of fewer than 16 pages is placed as low as it fits, a larger one (a program from a file with a large `--pages`: a service such as HellenDB, a C# program, the editor, `cc`) as high as it fits. The shells and commands that come and go leave their holes at the bottom, and the pages left for a large program stay together; with first fit alone, the shell of `/etc/rc` and `service` left 12 pages below HellenDB and 12 above it, and a C# program of 24 did not start.

## 2. Kernel

**Interrupts and scheduling.** The Gate Array interrupts 300 times a second; every sixth one is a jiffy (50 Hz). The handler scans the keyboard matrix and counts time. If the interrupted code was a user program, it pushes a full frame — PC, AF, BC, DE, HL, IX, IY and the alternate set — on the process's stack and enters the scheduler on a private stack; if it was kernel code, it returns at once. The kernel is therefore **not preemptible, and user code always is**. That removes most locking: kernel data, the bank window and the screen are only ever touched with preemption off, which is how video memory and the M4's shared response buffer are serialised (the M4 additionally has a sleeping lock, because its commands block).

The scheduler is round-robin over ready processes. A time slice is `(44 − nice) / 4` jiffies with `nice` stored as 0–39, so `nice -n 19` gets one jiffy and a default process six. Before choosing, the scheduler runs the bottom halves: timers, the software clock, keyboard translation, the mouse, console switches, window repaints and the status bar.

**Sleeping.** `ksleep(channel, timeout)` / `wakeup(channel)`: a blocked process saves its registers on its stack and calls the scheduler. A signal interrupts a sleep with `EINTR`.

**Process table.** 24 entries of 64 bytes: state, pid, ppid, process group, nice, saved SP, saved bank, area, wait channel, timer, pending signal, ignore mask, exit status, CPU time, controlling terminal, desktop, real and effective uid and gid, four supplementary groups, umask, eight descriptors, name, start time. `ps` reads it through `sysinfo`.

**Signals.** `SIGHUP INT QUIT TRAP KILL TERM CONT STOP TSTP`. They can be ignored (except KILL and STOP) but not caught: the default action is exit, stop or continue. A fatal signal is taken on the way out of a system call, or by redirecting the saved PC of a preempted process. A user may signal only processes with the same uid.

**Programs.** `/bin` and `/sbin` are a file system view (`binfs`) of the program table in K1: name, bank, entry point, pages of private memory, mode. `spawn(path, args, fd map)` creates a child running a program; `exec` replaces the caller. The setuid bit of the entry gives the new process effective uid 0. A program starts with `HL` = argument string and `IY` = private data, and a plain `RET` exits with `A` as status. One that printed an error with the library's `perror` and returns 0 anyway exits with 1, so `$?`, `&&` and `||` can be trusted.

**Programs in files.** When the path given to `spawn` or `exec` names a regular file of the RAM file system, `ld_load` (`k1/exec.asm`) reads its `LX` header, allocates a run of pool pages in one bank for code plus zeroed memory, copies the code there, adds the load address to every word the relocation table names, and builds a program table entry for it on the fly: that bank becomes the process's window bank. The runs are recorded with their owner in one table (`ld_tab`) and freed at exit or at the next `exec`. Such a program reaches the kernel through `RST #08` only.

A program larger than a bank comes as several *parts*, and `ld_load` gives each a run in a bank of its own. What all parts share, the program's data, cannot be in a bank: it is in the process area, and the words of the code that point there are relocated with the address of that area. The loader therefore has to know where the area will be before the process has one: `area_probe` answers that without allocating (for `exec`, counting the caller's own area as free), and since nothing runs between the loader and `area_alloc`, the answer holds. A call from one part into another is a call to a 4 byte record in the data, `RST #20` / address / bank, which the loader fills in. `ufar` (`low/core.asm`) runs in user mode, where it can be preempted at any instruction, so it uses no kernel variable: it pushes the caller's return address and bank on a *far stack* in the process area (IY+0 is its pointer), puts `ufar_ret` in place of the return address, maps the routine's bank and jumps. The routine sees the stack exactly as after a plain call; its `RET` lands in `ufar_ret`, which maps the caller's bank again. `ufar_cut`, `RST #28`, is for the `longjmp` of such a program (the `throw` of a C# one): given the far stack pointer of the moment `setjmp` was called, it drops the entries made since, maps the bank the first of them names and jumps to where the program goes on. A program of more than 64K, which is what a file holds, has its last parts in a second file: byte 5 of the header says at which part it takes over, and `ld_second` finds it by name, `<name>.1`, in the directory `namei` found the program in, and puts it through the same checks. The scheduler and the system call gate needed no change: both already save the bank that is in the window per process. Besides the `x` bit, the owner decides who may start a file: root starts any; another user a file owned by root or by himself, and neither if group or others can write it. Nothing else stands between a loaded program and the rest of the machine, so this rule is about whose code a user ends up running, not a sandbox. The format, the C library and the compilers are described in [SDK.md](SDK.md): one on the PC, and `cc`, three such loaded programs that hand over to each other with `exec` and compile C on the CPC.

**System calls.** `RST #08` followed by the call number; arguments in A, HL, DE, BC; carry set and `A` = errno on failure; IX and IY preserved. The gate saves the caller's bank, maps K1 and dispatches through a table; bodies in K2 are reached with the far-call gate (`RST #10`).

**Tracing.** What a debugger needs is in `k1/trace.asm`, one system call, `ptrace` (SDK.md section 10). `pt_tracer` in LOW holds, for each process slot, the slot of its tracer. A process becomes traced by `PT_ATTACH`, which stops it as `SIGSTOP` does, or from its start: `spawn` with bit 1 of the fourth attribute byte marks the child traced by the parent and stopped (`PF_STOPPED`, stop signal `SIGTRAP`) before its first instruction, which the scheduler then skips like any stopped process. A breakpoint is `RST #30` written into the program's code; before, that vector led to `kpanic`, and it still does in kernel mode. In user mode `trap_entry` (`low/core.asm`) saves the whole context on the process stack, exactly as the interrupt handler does, moves the saved PC back onto the RST byte, and stops a traced process (`SIGTRAP`, waking its tracer, asleep in `PT_WAIT` or in `wait`) or gives any other a fatal `SIGTRAP`. A stopped process's registers are that frame at `P_SP` in its area, so `PT_GETREGS` and `PT_SETREGS` read and write them directly; a process stopped inside a system call has a kernel frame there, and is refused. `PT_PEEK` and `PT_POKE` reach the process's own area in HIGH, or its code: an address in the window and a bank descriptor, accepted only for pages that `ld_tab` lists as this process's, then copied with `far_rd` / `far_wr`. `do_exit` lets what the dying process traced go on untraced and wakes its own tracer. Single steps are left to the debugger (breakpoints behind the instruction and at its target).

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

and 55 reboot, 56 swap, 57 ptrace, 58 gfx, 59 snd, 60 lang.

## 3. Display, consoles and desktops

The consoles and desktops are in Mode 2. Row 0 is the status bar: what is on screen, the desktop, the session's user, process count, free memory, the date and the time to the minute.

**Terminals.** There are 14: tty1–tty6 are full-screen consoles (80x24 under the status bar), pts0–pts7 are windows (38x10). Each has a far block holding its input queue, its line-edit buffer and a cell buffer, so a terminal that is not on screen keeps accepting output; showing it repaints from the cells. A console's buffer is allocated the first time it is used. The visible console scrolls in hardware (CRTC R12/R13); windows scroll in software. Output understands the ANSI subset the tools use: cursor positioning and movement, erase display/line, inverse video, save/restore, reset. Printable characters that go on one row before its last column are taken as a run (`t_run`, `low/term.asm`): their cells are written in one loop, and the glyphs drawn with the screen address worked out once and the screen mapped once, about 0.2 ms a character all included; the state machine (`tputc`) sees the escape sequences, control characters and the last column. A full screen of text with a cursor move per row draws in about 0.4 s.

**UTF-8 and other languages.** Output is UTF-8: `tputc` decodes it (`low/lang.asm`; a sequence in progress is a state of `T_ESC`, its code point in `T_P1`/`T_P2`). A character beyond ASCII is drawn from the *language module*: kernel code and data in a run of pool pages that `lang` loads (system call 60) from the packs installed (`tools/mkfont.py` cuts their 8x8 glyphs from WOFF2 fonts). Nothing of it is in memory before, so a system without languages pays only for the decoder and the hooks in LOW. `src/lang/kmod.asm` is assembled twice, at #4000 and #4100, and `lang` adds its page to the high bytes that differ; LOW calls it through `lg_call`, which maps its bank into the window and the caller's back. It holds the glyphs sorted by code point (a binary search), the keyboard layouts with their dead keys (CTRL+SPACE goes through them; the bottom half passes each typed character through it), and the code that gives the terminals their second bytes: a cell holds the glyph's number modulo 128 (and the inverse bit, as before), and a second byte, in the far block right after the cells, holds the rest plus one, 0 for the console's own font. Once a language is on (`lg_ext`) every terminal has them, so its init moves the terminals that exist into bigger blocks (16 pages for a console, 4 for a window) and patches `vt_create` and the window manager to allocate and free that much from then on. A byte #80-#9F alone is still a glyph of the CPC's graphics (ROM characters 128-159). The canonical line editor rubs out a whole character, and its masked echo shows one `*` for it.

**Line discipline.** Canonical mode edits a line in the kernel (DEL, Ctrl+U, Ctrl+D, optional masked echo for passwords); raw mode hands over keys as they come. With `ISIG`, Ctrl+C and Ctrl+Z send `SIGINT` / `SIGTSTP` to the terminal's foreground process group. Type-ahead survives a switch between the modes.

**Switching.** CTRL (or COPY) + f1–f6 shows a console, + f7 f8 f9 f0 a desktop; `chvt` does the same from a program. When a console comes on screen with nothing running on it — or loses its last process while on screen — the kernel tells `init`, which starts a `getty`. Consoles that are never visited cost nothing.

**Windows.** A desktop shows the windows assigned to it, drawn back to front with frames, a title (`pts1:top`) and a close box. The top window has the keyboard. COPY+key manages them; so does the mouse (click to raise, drag the title bar, click `[x]`), and `wmctrl`. COPY+RETURN asks `init` for a new terminal: owned by the user of the top window, or with a login prompt on an empty desktop. A window closes itself when its last process exits. Processes follow their window when it is sent to another desktop; that is the `WSID` column of `ps`.

**Services.** `service` (`sdk/examples/service.cpp`, C++, loaded from a file like any program of the SDK) is an ordinary program and the kernel knows nothing of services. To start one it gives up its own controlling terminal (`vt` operation 4, `vtctl` in the C library) and spawns the program named in `/etc/svctab` in a process group of its own, with `/dev/null` and a log file for descriptors 0 to 2: the child inherits "no terminal", which is what makes it outlive the session. It keeps no pid file. A service is found again by reading the process table (`sysinfo`) for a process without a terminal that has the program's name, which also finds `telnetd`'s second stage; that process gets `SIGTERM` to stop.

**Remote terminals.** WM operation 8 (root) gives a pts that has no window: it counts as 80x24, and what programs write to it is not drawn but waits, as the bytes they are, on a 256-byte ring in its far block. Writers sleep while the ring is full. Two `ioctl`s are its other end: `TIOCRDOUT` takes bytes off the ring, `TIOCSTI` puts a character through the line discipline as if it was typed, so echo, line editing and Ctrl+C work unchanged. `telnetd` joins the two to a socket: it starts `getty` on the terminal as `init` does for a window, strips the telnet commands from what the client sends, turns LF into CR LF on the way out, and closes the terminal — which hangs up what is left on it — when the session's first process or the client is gone. A remote terminal does not close itself when its last process exits, so the last output still reaches the client.

**Game modes.** A program may take the whole screen in Mode 0, 1 or 2 (system call 58, `gfx`, `k2/gfx.asm`; [GAMES.md](GAMES.md)). The gate array's mode register is written from a variable, `ga_mode` (`#8C` + mode, ROM bits cleared where a ROM is paged in: `m4_rom_copy`), so nothing sets Mode 2 behind a game's back. `GFX_OPEN` is for the foreground process group of the console on the screen. To make that true from the first instruction, the shell spawns a foreground job with bit 2 of `spawn`'s flags, which gives the new group the terminal before the child runs (as `TIOCSPGRP` does; the shell's own `TIOCSPGRP` came after the child had started). The console then stops being `TF_VISIBLE`: output goes to its cells only, `softirq` leaves the status bar alone while `gfx_shown` is set, and the console does not echo. `disp_switch` calls `gx_hide` first (Mode 2, the consoles' two pens), and coming back to the holder's console calls `gx_back`: its mode and pens, a blank screen, `gfx_lost` set and the holder woken from `GFX_WAIT`. `do_exit` and `exec_go` call `gfx_gone`, and the screen comes back with the console's text. The drawing routines run in user mode, in LOW (`low/ulib.asm`), behind a table of jumps at `#0068`, after the NMI's `RETN`. `ugx_ok` lets them draw only for the holder (its slot is `gfx_owner`) while `gfx_shown` is set. With a RAM expansion they map base page 1 into the window around each line. A program of one part keeps its data in the window too (section 2), so for an address there each line goes through a buffer of 160 bytes on the program's stack, in HIGH. Preemption in the middle is harmless: the context switch keeps the window's bank.

**Mouse.** The SYMBiFACE II PS/2 mouse (port `#FD10`) is polled in the bottom half; the pointer is an inverted character cell, shown on desktops only.

## 4. File systems

Paths are resolved from `/` through a mount table (8 entries).

| Type | Mounted on | Backing |
|---|---|---|
| ramfs | `/` and any `tmpfs` mount (`/tmp`) | page chains; up to 96 inodes of 16 bytes (mode, uid, gid, size, mtime, first page, links), a page of the inode table taken for each 16 when the first of them is used (as a run of one, from the bottom: a page from the top of the last bank would keep that bank from ever being wholly free, and `csc`'s parts need whole banks), and given back when the last of them is freed; 16-byte directory entries |
| devfs | `/dev` | `null zero tty console tty0 tty1–6 pts0–7 rtc mem m4 fd0 net0 kmsg mouse` |
| procfs | `/proc` | text generated at `open`: `meminfo uptime version consoles desktops mounts net/tcp net/dev <pid>/status <pid>/cmdline` |
| binfs | `/bin` `/sbin` | the program table; `chmod` by root changes a program's mode bits |
| m4fs | `/mnt` (on request) | the M4 Board's SD card (FAT); files appear as `root:users`, mode 0664/0775. `rmdir` is the board's command that erases a file: it also removes a directory that is empty |
| cpmfs | `/media/fd0` (on request) | the disc in drive A: AMSDOS / CP/M 2.2, DATA or SYSTEM format; one flat directory, files as on the SD card |

A file of the ramfs is a chain of pages; the page found last is remembered for the four files used most recently, so reading or writing from start to end does not walk the chain again for every piece.

**The root file system across boots.** A tree is described by a stream of records: type, mode, uid, gid, length, time, path, data. The seed image built from `rootfs/` is such a stream, and so is `LINCPC.SAV`: `fs_save` walks the root file system (not what is mounted on it) and writes one record per directory and file, behind a header with the seed image's checksum and before a checksum of its own. The file is written twice, as `LINCPC.NEW` and then as `LINCPC.SAV`. At boot `fs_init` reads a stored file through once to check it and then unpacks it instead of the seed; if the seed's checksum in the header is not the current one — the system image was rebuilt — the seed is unpacked on top, which adds only what is missing. The store is the M4's SD card, or without an M4 the disc in drive A through cpmfs. Both hide those two files from everyone but root. `iput` marks the tree changed; `init` asks for a save every ten seconds, which the kernel honours for an SD card only, and `sync`, `shutdown` and `reboot` ask for one on either store.

The files of the seed are dated when the clock has been set; restored files keep their times. Permission checks use the effective uid, the effective gid and the supplementary groups; root bypasses them; the sticky bit restricts deletion in `/tmp`. Terminal devices belong to whoever is logged in on them (mode 0620), so one user cannot read or write another's console.

**Swap.** `swapon` opens `LINCPC.SWP` on the M4's SD card and allocates a map for it in the pool (two bytes a slot, 128 slots a page). When `pg_alloc` finds no free page it calls `sw_out`: the first page in memory of some regular file is written to a free slot and its place in the file's chain is taken by a swap id - a page id with bit 7 of the page number set, whose chain entry lives in the map. `pg_next`, `pg_link` and `pg_free` treat both kinds alike, so truncating or deleting a file needs nothing new. `rf_page` passes swap ids while it walks a chain and calls `sw_in` only for the page it was asked for: a pool page is allocated (which may send another page out), filled from the slot and linked where the swap id was. The page `rf_page` stands on is pinned, so the file being written can itself give up pages and grow past the size of memory. Only file data moves; the code touches neither `kbuf` nor the loaded inode, and the M4 never sleeps, so all of this can happen in the middle of any file operation. `fs_save` reads swapped pages straight from the swap file; `fs_load` counts the pages an image needs on its first pass and starts the swap file before the second if they are not there.

## 5. Hardware

**M4 Board.** Detected by its ROM signature. A command is sent byte by byte to port `#FE00` and kicked with `#FC00`; the answer is read from the board's ROM at the address stored at `#FF02`, with the upper ROM paged in for that moment. Storage commands implement `m4fs`. Sockets are the board's four TCP sockets: `socket connect bind listen accept read write close`, DNS through `resolve`, interface data through `netinfo`. Blocking operations poll the socket's state in the board's table and sleep between polls. Binding below port 1024, raw sockets and changing the interface are refused unless the caller is root. A process that waits for a socket (in `accept`, `read`, `connect`, or while the board sends) sleeps between looks at the board's socket table, and others run meanwhile, perhaps to wait for a socket of their own: `telnetd` and a database, each in `accept`. The socket and the counts of the call are kernel variables, one set for everybody, so `sock_nap` saves them over every such sleep and puts them back. (Before it did, both sleepers woke up looking at the socket of whoever had come last, and a telnet client started the database's handshake.) A socket can have time limits, kept in its entry of the file table in the fields a file uses for its position: one for `connect`, `accept` and `read` (ioctl `SIOCSTIMEO`, in ticks), one for `write` (`SIOCSWTIMEO`, in units of 16 ticks). The call copies the limit to a counter that `sock_nap` saves with the rest, the sleeps between two looks at the board are taken off it, and when it is used up the call fails with `ETIMEDOUT`; `connect` has ten seconds where nothing was set. The board cannot be told to stop waiting for a client, so an `accept` that ran out of time leaves a mark with the socket, and the next `accept` there goes on with the same wait instead of asking the board again. Files of the SD card can be sought in: `seek` hands the board a position of 32 bits, and the kernel's count of what is left in the file follows it and the writes.

**Disc drive.** The uPD765 has no DMA on the CPC: each byte of a sector has to be taken within 27 µs, so a sector is transferred with interrupts off. The loop that waits for the sector to come round counts its passes, and the kernel's tick counters are advanced by that time afterwards, which keeps the clock within 1% during disc work. Motor spin-up and seeks are waited out with interrupts on, but without sleeping: the kernel's file system code keeps its state in static variables, so nothing else may run in the middle of an operation. One sector is cached; the directory of the disc in use is held in eight pool pages and written back when a file is closed or removed.

**SYMBiFACE II.** The DS12885 clock is probed at `#FD15`/`#FD14`. If it answers with a valid date not before 11/12/2026, the kernel takes date and time from it and boots straight through. The mouse is described above; the board's RAM is found by the bank detection.

**Sound and the joystick.** The AY-3-8912 is reached through the PPI, port A for the data and port C for the chip's control lines, and the keyboard is the AY's own port A (register 14). So the chip is touched in one place only, the 50 Hz part of the interrupt: `kbd_scan` reads the matrix, then `snd_tick` (`low/snd.asm`) plays. The `snd` system call (59, `k2/snd.asm`) and the terminal's bell (`tp_ctrl`, character 7) only put notes into queues in LOW, 8 a channel, 6 bytes a note (period, noise, volume and fade, frames, slide). A queue's count is raised with a single `inc (hl)` after the note is written, and a channel only plays when its frames byte is set, so neither needs interrupts off. The tick writes the mixer with bit 6 clear: port A stays an input, or the keyboard would stop. The sound is one process's (`snd_owner`); `gfx_gone`, on exit and exec, silences it. The joystick is line 9 of the matrix, which `keymap_n` and `keymap_s` now turn into the cursor keys and RETURN.

**Clock without an RTC.** Before `init` starts, the kernel asks on tty1 for the date as `dd/MM/yyyy` and the time as `HH:MM` or `HH:MM:SS`. A date that does not exist is "Invalid date"; a date before 11/12/2026 is rejected with its own message; both ask again. From then on a software clock counts jiffies. `date` (root) sets it under the same rules and writes the RTC if there is one.

## 6. Security

- **Identity.** Real and effective uid and gid and up to four supplementary groups per process, inherited by children. Only root may change them, except to return to the real uid.
- **Login.** `init` (pid 1) → `getty` on a terminal → `login`, which checks `/etc/shadow`, marks the terminal as the user's, sets groups, gid and uid, changes to the home directory and execs the shell. Three failures, each delayed two seconds, end the `getty`. A login shell (`sh -l`) runs `/etc/profile` and `~/.profile`.
- **Passwords.** `/etc/shadow` is mode 0600 root. A field is `$S$<salt>$<hash>`: the password, padded, is used block by block as the key of Speck64/128 in a Davies–Meyer chain started from the salt, and the chain is run 32 times. `tools/mkpasswd.py` is the reference implementation and checks the cipher against its published test vector. `!` in front locks an account (`usermod -L`).
- **Password policy.** A line of `/etc/shadow` is `name:hash:fails,changed`: failed logins since the last good one, and the day the password was set (days since 1/1/2000; 0 = change it at the next login; absent = not known, never expires). `/etc/login.defs` sets `PASS_MIN_LEN` (checked by `passwd`), `PASS_MAX_DAYS` and `LOGIN_RETRIES` (applied by `login`, which locks an account other than root's after that many failures in a row and starts `passwd` before the session when the password is too old). `login` reaches the account tools' code by placing their work area above its own.
- **Homes.** `useradd` creates the home with the mode of `/etc/skel` (0700 as built) and copies the files of that directory into it.
- **The saved system.** `LINCPC.SAV` and `LINCPC.NEW` contain `/etc/shadow`. Through `/mnt` and `/media/fd0` only root can open, replace or remove them, whatever case or trailing dots the name is given with. That protects them from the other users of the running system, not from someone who takes the card or the disc.
- **Privilege.** `su`, `sudo`, `passwd`, `mount`, `umount` and `openvt` are setuid root. `shutdown` and `reboot` are for root. `sudo` admits the users and `%groups` listed in `/etc/sudoers` after asking for the caller's own password; `mount` lets non-root users mount only `/etc/fstab` entries marked `user`. `login`, `su`, `sudo`, `passwd` and the account tools append to `/var/log/auth.log` (0640 root).
- **What it does not do.** There is no hardware protection on this CPU: the guarantees hold for the programs in the system image, which only use system calls.

## 7. Boot

`LINCPC.BAS` loads and calls `LCLOAD.BIN`. The loader reads the four code banks into `#C4–#C7` and stages the seed image and the kernel core, then disables interrupts, copies the core to `#0000` and the seed to bank `#C0`, and jumps to 0. The ROM path does the same from a small routine copied to RAM, which pages the five ROMs in one after another.

The kernel then clears its variables, takes the font, programs the hardware, finds the RAM, builds the page pool, creates tty1, probes the RTC and the M4, restores the root file system from the store or unpacks the seed, mounts `/dev /proc /bin /sbin /tmp`, settles the date and executes `/sbin/init`.

## 8. Source map

```
src/defs.asm        constants, structure offsets, macros
src/low/            kernel core: core page term kbd lib ulib data
src/k1/             init proc vfs swap exec file progs data
src/k2/             clock disp m4 fdc cpmfs store procfs data
src/u1/             init crypt login sh account edit
src/u2/             file proc sys net telnetd
src/rootfs.asm      seed image manifest (files under rootfs/)
src/loader.asm      disc loader          src/boot/   BASIC stubs
src/rom/            ROM boot stub, ROM images, SYMBiFACE II installer
tools/              fixjr.py mkpasswd.py lcsav.py cpctest.py rvm.sh
                    lcc.py (C++ compiler) mklx.py mksdk.py mklib.py (the library file of cc)
                    lcs.py and cs/ (C# compiler: C# to C++ for lcc.py)
                    mksrc.py mkhdb.py (what goes on the source disc and on HellenDB's)
sdk/                include/ lib/ examples/: what programs in files are built with
sdk/cs/             csrt.cpp: what a C# program stands on (heap, garbage collector, strings, List<T>, exceptions),
                    csnum.cpp (long, double), csdec.cpp (decimal), prelude.cs (the library that is written in C#)
sdk/hellendb/       HellenDB, the database: one source for LinCPC and for Linux
tests/smoke.lcs     scripted test for the headless emulator
tests/sdk.py        compiles tests/sdk/*.cpp and runs them inside LinCPC
tests/hdb.py        HellenDB against SQLite and MariaDB's error numbers; --cpc: inside LinCPC
```
