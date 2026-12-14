# LinCPC

A preemptive, multi-user, Linux-like operating system for the **Amstrad CPC 6128**, written in Z80 assembly. It runs in **Mode 2** (640x200, 80x25 text) and never leaves it.

- Preemptive kernel: 50 Hz scheduler on the CPC's 300 Hz interrupt, up to 24 processes, signals, pipes, job control.
- Six virtual consoles (tty1–tty6) and four desktops with overlapping terminal windows (pts0–pts7), keyboard and mouse driven.
- Users, groups, `/etc/passwd`, `/etc/group`, `/etc/shadow` (salted, stretched hash), `rwx` + setuid/setgid/sticky permissions, `su`, `sudo`, `/var/log/auth.log`. Private home directories filled from `/etc/skel`, and a password policy: minimum length, expiry, lock after failed logins.
- A shell with pipes, job control, wildcards, `&&` and `||`, scripts and login profiles, and a full-screen text editor (`edit`).
- A Unix file tree: RAM root file system, `/dev`, `/proc`, `/bin`, `/sbin`, `/tmp`, the M4 Board's SD card at `/mnt` and CPC discs at `/media/fd0`.
- The root file system survives a reset: it is saved to the SD card (or, without an M4, to the disc in drive A) and restored at boot.
- Programs of your own: an SDK with a **C++ compiler** that runs on the PC (the C core, `long` and `float`, classes with inheritance and virtual functions, references, overloading, templates, `cout`), a C library over the kernel calls and headers; the kernel loads the executables it produces from files, and one that is larger than a 16K bank is spread over several, with calls from bank to bank going through the kernel.
- **C#**: `tools/lcs.py` compiles C# to Z80 code, with the number types of .NET (`int` at 32 bits, `long`, `double` by IEEE 754, `decimal`) and a garbage collector: classes, interfaces, structs, records and tuples, generics, lambdas, exceptions, pattern matching, `async`, LINQ, `Dictionary` and the other collections, files (`File`, `FileStream`), and the system's own calls through `static extern`. More comes as libraries that a `using` line brings in, of which a program carries only what it uses: the network under .NET's names (`TcpClient`, `TcpListener`, time limits on a connection, and `HttpClient` for the web: `await client.GetStringAsync("http://...")`), what only LinCPC has (`using LinCPC;`: the machine, the terminal, users and permissions), and libraries of your own, in C# or with a part in C++. A program may be a .NET project: `lcs app.csproj` takes every `.cs` file under the project's directory, the projects it refers to as libraries, and `#if LINCPC` where the two machines differ, so the same project builds with `dotnet` on the PC. The executables are compact: code that is the same is kept once and repeated code is shared, which makes a program a fifth smaller, with collections and LINQ up to two fifths. The tests run every program through .NET 10 on the PC and through LinCPC and want the same output. [docs/CSHARP.md](docs/CSHARP.md) says what is there, what it costs and what is still missing.
- **`cc`, a compiler that runs on the CPC itself** (with a RAM expansion): C and C++ with classes, constructors and destructors, inheritance and virtual functions. Edit, compile and run without a PC. A second disc, and a directory for the M4's SD card, carry sample sources.
- **`fm`, a file manager with two panels** in the manner of Midnight Commander: copy, move, delete, make directories, view, edit and run with single keys. It is the SDK's large example, 850 lines of C++ with classes, and `cc` rebuilds it on the CPC from the source that ships with the system.
- **HellenDB, a relational database** that speaks a part of MariaDB's SQL and its client protocol: at the keyboard, or as a service on port 3306 that the `mysql` client on a PC connects to. One C++ source for the CPC and for Linux.
- Services: `service name start|stop|status` runs a program without a terminal and finds it again; `/etc/svctab` lists them, `/etc/rc` starts them at boot. `service` is a C++ program of the SDK, on the boot disc (it needs a RAM expansion).
- Swap: with an M4 Board, file data that does not fit in RAM goes to a file on the SD card and comes back when it is read, so files can be larger than memory.
- TCP/IP through the M4 Board: `ifconfig`, `ping`, `nc`, `wget`, and `telnetd`: log in from a PC with any telnet client. A socket can be given a time limit for connecting, accepting, reading and writing.
- SYMBiFACE II: real-time clock, 512K RAM, PS/2 mouse. Without a clock it asks for the date at boot and accepts nothing before **11/12/2026**.
- RAM expansions from 64K to 4MB are found at boot (dk'tronics scheme, ports `#7Fxx` down to `#78xx`).
- `linpk`: packages, like `apt-get`. `linpk install code` fetches the editor and the compiler it needs over the M4's network (from `lincpc.revive8bit.com`, or from your PC with `tools/linpkd.py`), or from the extra discs, which are repositories; `remove`, `upgrade`, `list`, `search`, `show`. Each package is checked (size and CRC-32) before any of it is in place ([docs/LINPK.md](docs/LINPK.md)).
- Games: a program can take the whole screen in Mode 0 (16 colours) or Mode 1, draw sprites, play sound on the AY chip's three channels and read the keyboard and the joystick as a game wants them, and LinCPC's console comes back as it was when it ends, fails or the user switches away. `gfx.h` and `snd.h` for C++, `LinCPC.Graphics` and `LinCPC.Audio` for C#, `tools/mksprite.py` for pictures, and `comet`, a game in both ([docs/GAMES.md](docs/GAMES.md)).
- `neofetch`: the machine drawn with the CPC's own block characters, and what the system is beside it. A C++ program of the SDK, on the boot disc with its source on the source disc.
- **A game**: snake, written twice, in C++ and in C#, on a disc of its own with both sources. Cursor keys, six speeds, a best score for every user; on the console, in a window and over telnet.
- **C# compiled on the CPC**: `csc` translates a smaller C# (classes, interfaces, lists, dictionaries, strings, `$"..."`; 16-bit `int`) into the C++ of `cc` there, so a C# program is written, compiled and run without the PC. See [docs/CSC.md](docs/CSC.md).
- **An editor for projects**: `code`, full screen, for C++ and C# projects. It edits files larger than its memory, makes new projects, and builds them with `cc` on the CPC or on the PC over the network (`rbuild` and `tools/rbuildd.py`). It runs the program, and a compiler's mistake takes the cursor to its line. So does a program that fails, at the line where it stopped. See [docs/CODE.md](docs/CODE.md).
- **A debugger**: `cdb`, by the lines of the source: breakpoints, `next`, `step`, `finish`, a backtrace, and the variables with their types (C++ of `lcc`, and C# of `lcs` by the `.cs` lines and names), for programs in one part or in several. The editor runs a program under it (ESC D). The kernel gives it `ptrace` and a breakpoint instruction. See [docs/CODE.md](docs/CODE.md).
- **Where a program failed**: every compiler writes a map beside the program (`PROG.map`, functions and lines). A program that ends with `Stack overflow.` or an uncaught C# exception, or calls `stacktrace()`, writes where it was as addresses, and `where` (on the CPC) or `tools/where.py` turns those into files and lines: the C# lines for C#. See [docs/SDK.md](docs/SDK.md), section 9.
- 65 commands in the system and four programs on the disc beside it, built as a bootable **Extended DSK** and as **five 16K ROMs** with RASM and iDSK.

| | |
|---|---|
| ![boot](docs/img/rvm-boot-m4-symbiface.png) | ![network](docs/img/rvm-network.png) |
| Boot with M4 + SYMBiFACE II: 576K, RTC, no date prompt | `wget`, `nc` and `ifconfig` over the M4 |
| ![windows](docs/img/rvm-mouse-drag.png) | ![storage](docs/img/rvm-m4-storage.png) |
| Desktop 1: two terminal windows, one dragged with the mouse | SD card mounted at `/mnt`, TCP ping |
| ![fm](docs/img/rvm-fm.png) | ![fm viewer](docs/img/fm-view.png) |
| `fm`, the file manager: the SD card's `/src` and `/` | ... showing its own source, `fm.cpp` |
| ![hellendb](docs/img/hellendb.png) | ![service](docs/img/rvm-hellendb.png) |
| HellenDB at the keyboard | ... and as a service, waiting for clients on port 3306 |
| ![neofetch](docs/img/rvm-neofetch.png) | ![neofetch](docs/img/neofetch.png) |
| `neofetch` with the M4 and SYMBiFACE II | ... and on a 6128 with a 512K expansion |
| ![snake](docs/img/snake.png) | ![snake in C#](docs/img/rvm-snake.png) |
| `snake`, the C++ game, 21 pieces of food later | `snakecs`, the same game in C#, in Retro Virtual Machine |

Documentation: [architecture](docs/ARCHITECTURE.md) · [usage and test walkthrough](docs/USAGE.md) · [SDK: writing programs in C++](docs/SDK.md) · [C#](docs/CSHARP.md) · [games](docs/GAMES.md) · [HellenDB, the database](docs/HELLENDB.md)

## Build

Tools: [RASM](https://github.com/EdouardBERGE/rasm) 2.x or 3.x, [iDSK](https://github.com/cpcsdk/idsk) 0.20, Python 3 and make.

```bash
make
```

That runs exactly these steps (you can type them yourself from the repository root):

```bash
# 1. assemble the kernel core, two kernel banks, two user banks and the seed
#    root file system (SAVE directives in the source write build/LC*.BIN)
python3 tools/fixjr.py                       # widens out-of-range JR to JP, in the sources
rasm src/lincpc.asm -o build/lincpc -s
rasm src/loader.asm -o build/loader          # disc loader, build/LCLOAD.BIN

# 2. Extended DSK: -n new image, -i import, -t 0 ASCII / -t 1 binary with an
#    AMSDOS header, -c load address, -e entry point
iDSK dist/lincpc.dsk -n
iDSK dist/lincpc.dsk -i src/boot/LINCPC.BAS -t 0
iDSK dist/lincpc.dsk -i build/LCLOAD.BIN -t 1 -c 8000 -e 8000
iDSK dist/lincpc.dsk -i build/LCLOW.BIN  -t 1 -c 4000
iDSK dist/lincpc.dsk -i build/LCROOT.BIN -t 1 -c 9000
iDSK dist/lincpc.dsk -i build/LCK1.BIN   -t 1 -c 4000
iDSK dist/lincpc.dsk -i build/LCK2.BIN   -t 1 -c 4000
iDSK dist/lincpc.dsk -i build/LCU1.BIN   -t 1 -c 4000
iDSK dist/lincpc.dsk -i build/LCU2.BIN   -t 1 -c 4000
python3 tools/lcc.py sdk/examples/hello.cpp -o build/HELLO   # the SDK's example (docs/SDK.md)
python3 tools/lcs.py sdk/examples/hello.cs -o build/HELLOCS  # the same in C# (docs/CSHARP.md)
python3 tools/lcs.py sdk/examples/stock/Stock.csproj -o build/STOCK   # a C# project of several files
iDSK dist/lincpc.dsk -i build/HELLO      -t 2                # -t 2: as it is, no header

# 3. ROMs: the same bank images wrapped in CPC ROM headers, and a second
#    disc with an installer for the SYMBiFACE II ROM slots
rasm src/rom/stub.asm    -o build/romstub
rasm src/rom/roms.asm    -o build/roms       # dist/rom/LINCPC.ROM LCK1 LCK2 LCU1 LCU2
rasm src/rom/install.asm -o build/rominst
iDSK dist/lincpc-rom.dsk -n                  # then -i ROMINST.BAS, LCROMS.BIN and the five ROMs
make src                                     # dist/lincpc-src.dsk (sample sources)
make games                                   # dist/lincpc-games.dsk (snake and comet, in C++ and in C#)
make apps                                    # dist/lincpc-apps.dsk (editmd, the Markdown editor, in C++ and in C#)
make code                                    # dist/lincpc-code.dsk (cc, and the editor code, codemk, rbuild, where, cdb)
make csc                                     # dist/lincpc-csc.dsk (csc, the C# compiler on the CPC, and its runtime)
make repo                                    # dist/repo/0.9.0: every package, for a web server (tools/linpkd.py)
```

| Output | What it is |
|---|---|
| `dist/lincpc.dsk` | Bootable disc: `RUN"LINCPC"` |
| `dist/rom/LINCPC.ROM` | Background ROM with the `\|LINCPC` command, the kernel core and the seed file system |
| `dist/rom/LCK1.ROM` `LCK2.ROM` `LCU1.ROM` `LCU2.ROM` | The four code banks; any free slots 0–31, found by signature |
| `dist/lincpc-rom.dsk` | `RUN"ROMINST"` writes the five ROMs into SYMBiFACE II slots 1–5 |
| `dist/repo/0.9.0` | Every package, laid out for a web server: what `linpk` fetches over the M4's network ([docs/LINPK.md](docs/LINPK.md)) |
| `dist/lincpc-code.dsk` | Packages `cc`, the C/C++ compiler on the CPC, and `code`, the editor for projects with `codemk`, `rbuild`, `where` and the debugger `cdb`: `linpk -s /media/fd0 install code` |
| `dist/lincpc-csc.dsk` | Package `csc`, the C# compiler that runs in LinCPC, and its runtime |
| `dist/lincpc-hdb.dsk` | Packages `hellendb`, the database, and `service` |
| `dist/lincpc-games.dsk` | Packages `snake` and `snakecs`, `comet` and `cometcs`: two games, each in C++ and in C#, and their sources |
| `dist/lincpc-apps.dsk` | Packages `editmd` and `editmdcs`: a Markdown editor with a preview page, in C++ and in C#, and their sources |
| `dist/lincpc-src.dsk` | Package `src`, the sample sources for `cc` on the CPC (into `/usr/src`), and the same files to copy |

The files that end up in the root file system are under `rootfs/`. Edit `rootfs/etc/passwd` and friends and rebuild to change the installed system; `tools/mkpasswd.py --shadow user:password ...` prints `/etc/shadow` lines.

`make test` runs `tests/smoke.lcs` (79 checks) in a headless CPC 6128 emulator, `make test-sdk` compiles the C++ test programs and runs them inside LinCPC there, `make test-parts` does it again with every program cut into several parts (code in several RAM banks), `make test-cc` and `make test-cc-native` test the compiler that runs on the CPC (they build a copy of the emulator with a RAM expansion first, `tools/cpcemu576.sh`), `make test-fm` puts the file manager through its keys, `make test-neofetch` and `make test-service` do the same for those two programs, `make test-cs` holds the C# compiler against .NET 10 (which it uses if the PC has it), `make test-snake` plays the snake game in both languages (it reads the screen and steers), `make test-csc` holds what `csc` and `cc` make of seven C# programs against .NET, checks fourteen refusals, and has `csc` compile two programs inside LinCPC; `make test-code` puts the editor through its keys on the PC and in the emulator (editing, saving, a 40K file, `cc` builds, jumps to mistakes and to where a program failed, the debugger, a build on the PC), `make test-where` has a program built five ways (`lcc` in one part and in two, `cc`, `lcs`, `csc`) fail and checks that its trace leads to the right lines, `make test-areas` checks that a service of 32 pages started at boot still leaves a C# program its 24 pages of private memory in one piece, `make test-trace` has a small debugger written in C++ start programs stopped, stop them at breakpoints and read and change their registers and memory through `ptrace`, `make test-cdb` types sessions into the debugger `cdb` (C++ in one part and in three, C#), `make test-linpk` puts the package manager through installs, upgrades, removals and refusals from discs, `make test-editmd` types a Markdown file into both editors and reads their pages back, and `make rvm` starts Retro Virtual Machine with the M4 and SYMBiFACE II add-ons (`tools/rvm.sh` explains the setup); `make win1984` makes a folder for Windows with the 1984 emulator set up the same way (`tools/mk1984.sh`).

## Run

| Where | How |
|---|---|
| Any CPC 6128 or emulator | Insert `dist/lincpc.dsk`, type `RUN"LINCPC"` |
| M4 Board | Copy `lincpc.dsk` to the SD card, `\|CD,"LINCPC.DSK"`, `RUN"LINCPC"` (or let `/AUTOEXEC.BAS` do it) |
| ROM board | Put the five ROMs in any slots, reset, type `\|LINCPC` |
| Windows, ready to run | `make win1984 EMU1984=/path/to/1984` (the folder with the Windows build of the 1984 emulator) makes `dist/lincpc-1984/` and a zip of it: double-click `LinCPC.bat`. It is a 6128 with 576K, the M4 Board (the folder `sd\` as its SD card), the SYMBiFACE II's clock and mouse, and LinCPC's ROMs in slots 1-5 (`tools/mk1984.sh`) |

Accounts on a fresh system:

| User | Password | Notes |
|---|---|---|
| `root` | `lincpc` | uid 0 |
| `cpc` | `amstrad` | uid 1000, groups `users` and `wheel` (may use `sudo`) |
| `guest` | `guest` | uid 1001 |

What you change stays: users, passwords, files in `/etc`, `/home`, `/root` and `/var` are written to `LINCPC.SAV` and read back at the next boot. With an M4 Board that happens by itself a few seconds after a change. Without one, type `sync` (or `shutdown`, `reboot`) and the file goes to the disc in drive A.

Keys: **CTRL+f1…f6** consoles, **CTRL+f7 f8 f9 f0** desktops 1–4, **COPY+RETURN** new terminal window, **COPY+TAB** next window, **COPY+arrows** move, **COPY+Q** close, **COPY+M** minimise, **COPY+R** restore, **COPY+1…4** desktop, **COPY+SHIFT+1…4** send window. CTRL+C interrupts, CTRL+Z suspends, CTRL+D ends input. Type `help` for the command list.

## What was tested, and where

- **Headless CPC 6128 emulator** (plain 128K, no expansions): `tests/smoke.lcs` — the date prompt and its 11/12/2026 limit, login, permissions, pipes and redirection, jobs and signals, wildcards, `&&`/`||`, scripts, the cursor keys, the editor, `su`/`sudo`, account tools, private homes and `/etc/skel`, the password length rule, the floppy file system, a second console and user, windows. a C++ program loaded from the disc and who may run it (its owner, after `chmod` and `chown`). All 79 checks pass. `tests/sdk.py` (in the emulator with the RAM expansion): eleven C++ programs (the C core, classes and `new`, kernel calls, `cin`, `long`, `float`, references and overloading, inheritance and virtual functions, templates) compiled with `tools/lcc.py`, run inside LinCPC and compared with the output of the same sources built by `g++` on the PC; the `float` test compares the bits of 400 additions, subtractions, multiplications and divisions. `tests/sdk.py --parts`: the same eleven, each built in up to 7 parts so that its functions sit in different RAM banks, and a generated program of 41K in three parts; run by hand, three copies of that one at the same time. Separate scripted runs on the same emulator: login profiles; an account locked after failed logins and unlocked again; a password expired with `passwd -e` and by age, changed at the next login.
- **The same emulator with the disc controller's timing switched on** (32 µs a byte, overruns reported): files written to and read from the disc, checked afterwards on the PC with iDSK; the root file system saved to the disc with `sync` and restored after `reboot`; the kernel clock stays within 1% while 64K is read.
- **The same emulator patched with a RAM expansion**: 256K, 512K, 1MB, 2MB and 4MB are reported as 320K, 576K, 1088K, 2112K and 4128K; 2.2MB of files written and read back correctly.
- **Retro Virtual Machine 2.1.20 with the M4 Board and SYMBiFACE II add-ons**: boot from the SD card, 576K detected, clock read from the RTC, `/mnt` mounted, files read and written on the SD card, `ifconfig`, `ping`, `wget`, `nc` against servers on the host, the mouse pointer and dragging a window, booting from ROM after `ROMINST`; the root file system saved to the SD card and restored after `reboot`, also from the spare copy when the save file was damaged. With the 1MB RAM add-on instead of the SYMBiFACE II: 1088K detected. With the M4 add-on alone (128K, 22K of it free for files): `swapon`, a 60000-byte file copied from the SD card to `/tmp` and back, identical on the PC; the same file in `/root`, `sync` (the saved image checked on the PC with `tools/lcsav.py`), `reboot`, the swap file started by the kernel for the restore, the file identical again; `swapoff`. `telnetd` on port 2323 with a telnet client on the host: three sessions one after the other, a wrong password, Ctrl+C, the cursor keys in the shell, a listing of 52 lines arriving complete, `logout`, and a client that just hangs up. `fm`, the file manager, on the SD card: the listing with dates and with files over 64K, a copy from the card and a move to it, a directory made and removed there (`rmdir` on the card was added for this), the viewer. HellenDB: installed from the SD card, started with `service`, and the `mysql` client of MySQL 8.0 on Windows connected to it: `SHOW`, `DESCRIBE`, `SELECT`s, an error; passwords and a second user; a client that hangs up in the middle of a packet; stop and start; started from `/etc/rc` after `sync` and a reset, with the data and the password still there. C# with the SDK's libraries: `net`, a web client written with `TcpClient` (by address and by a host's name; a refused connection and an unknown host said so), `serve`, a server with `TcpListener` that answered two clients from the PC one after the other, `about` (the `LinCPC` library: memory, boards, the network's address) and `sums` (a library with a part in C++); `net.cs` and `serve.cs` gave the same output under .NET on the PC. C#'s `HttpClient`, time limits and `FileStream`: a program of two dozen requests against a web server on the PC (pages, redirections, a 404, `POST`, `PUT` of a file, `DELETE`, `HEAD`, headers, 20000 bytes saved to the SD card and identical on the PC, a server too slow for the limit, a port where nothing listens) wrote the same 25 lines as under .NET; a second one for the limits (a read that gives up after 1, 3 and 0.5 seconds: 1.06, 3.06 and 0.54 were measured; a connection to a port that never answers given up after 2; a listener that stopped waiting and then served two callers) and for a file of 70004 bytes on the SD card written and read at places beyond 64K, which wrote what .NET wrote but for UDP, which the board does not have; `fetch`, `net` and `serve`, the three examples that use them. The snake games, installed from the SD card with their script: both started, turned with the cursor keys, paused, ran into the wall and left the terminal as it was, on the console and through `telnetd` from a telnet session on the PC (nothing was eaten there: that is played by the test in the other emulator). `telnetd` and HellenDB with a client each at the same time (that found a fault in the kernel's sockets, now fixed: two processes waiting for a connection at once woke up for the same one). `neofetch` on the console, with the boards and the address, and over telnet, where the picture comes in plain characters. `service` as the C++ program it is now: copied from the SD card into a system saved before, the database started, restarted and stopped with it and asked by the `mysql` client, and started by it from `/etc/rc` after a reset. Three C# programs: a dictionary with `decimal` prices and LINQ, one that writes a file to the SD card and reads it back (the file was then read on the PC), and one that fetches a page from a web server on the PC through the C library's sockets.
- **The same emulator with a 512K RAM expansion** (`tools/cpcemu576.sh`): `cc` installed from the code disc with `linpk` and compiling inside LinCPC. Nine programs (operators, loops and `switch`, pointers and data, `cout`/`cin`/`new`, the preprocessor, files, and three with classes: constructors and destructors, a linked list, a sorted table of objects, inheritance, virtual functions) give the output of the same sources built by `g++`, both when the compiler's stages run on the PC and when they run on the CPC; mistakes are reported with file and line; an ordinary user compiles and runs a program of his own; a generated 407-line program with 350 globals compiles and runs, and one with 700 ends with `out of memory: too many names`. `fm`: every key, as built on the PC and as built by `cc` from `fm.cpp` (`make test-fm`); `cc` on the CPC compiles its 850 lines in 78 seconds and the result runs; the discs in the drive (the boot disc, the source disc) in a panel; an ordinary user is refused what he may not do, with the reason. HellenDB (`make test-hdb-cpc`): installed from its own disc with `linpk`, a program of 69K in two files; three SQL scripts, 62 statements, give character for character what the same source built by `g++` gives; `service`, which comes with it as a package of its own, starts a program without a terminal, finds it and stops it. The `g++` build itself (`make test-hdb`): 75 `SELECT`s against SQLite's answers, 53 mistakes against MariaDB's error numbers, logins, under the address and undefined-behaviour checkers. `neofetch` (`make test-neofetch`): on the console, into a file, as an ordinary user and in a window, its numbers against those of `ls` and `free`; and what `cc` makes of its source writes the same. `service` (`make test-service`): the list, start, a second start, restart and stop of a program that stays, found again after logout and a new login; one that does not stay, with what it wrote; an ordinary user refused; `/etc/svctab` written anew when it is gone; all of it once more with the program `cc` makes of the source. `tests/cs.py`: 28 C# programs write, line for line, what .NET 10 writes for the same sources on the PC (five of them once more with the garbage collector run before every allocation), 21 more that only LinCPC can be asked end as expected (an exception nobody catches, no memory left, an exit status, the C library called through `static extern`, keys read as they are pressed and while the program sleeps, the libraries, `HttpClient` with files in the place of the network), and 53 wrong or unsupported sources are refused with their line and the reason; a project of five files and a library project (`sdk/examples/stock`) writes what `dotnet run --project` writes, a second project is built from what a project file can say beyond that, and 24 projects that cannot be are refused with the file and the reason. The snake game (`make test-snake`): the test reads the screen and steers; both programs, the C++ and the C# one, are played through eating and growing, the speed going up, a pause, a collision with the snake itself and with the wall, another game, the best score kept in the player's home and found there by the other program, a start speed, a window; and the C++ one once more as `cc` compiles it.
- **Not tested**: HellenDB with the `mariadb` client or a graphical one, or with tables near 64K; `fm` over telnet (`fm -a` was only looked at on the console) and in a directory of more than 96 entries; `cc` on real hardware or in Retro Virtual Machine, with less than 512K of expansion, or with programs near its limits; real hardware; the floppy driver in Retro Virtual Machine; `nc -l` (the calls it uses are the ones `telnetd` was tested with); `edit` over telnet; setting the RTC with `date`; X-Mem. Of C#: `Process.Kill`, `Console.Beep`, a `SendTimeout` that runs out, `HttpClient` against servers of the internet (the trials used one on the PC), and programs near the limits of their memory (12K at most, and blocks do not move).

## Limits you should know about

- A Z80 has no memory protection. Isolation between users is enforced by the kernel's system calls and file permissions, and holds for the programs of the system image. A program loaded from a file can do anything in the machine. Who may start one goes by its owner: root's programs are for everybody, a user's own are for that user (and root), and a file that group or others can write runs for nobody but root. That keeps one user from being handed another's code; it does not stop a user from running code of his own that reads what the permissions hide.
- C# is true to .NET and pays for it on a Z80: a loop step with an `int` takes 0.3 ms, a `new` 2.5 ms (finding the primes below 2000 takes 16 seconds, the same loop in C++ with its 16-bit `int` about 13), `double` arithmetic takes milliseconds an operation, and the first use of `double` adds 14 to 25K to a program. A struct, a tuple and a number held as an `object` are blocks of the heap; LINQ does its work when it is called; `async` methods run at once, for there is one thread. A program with `HttpClient` is 50K and wants most of the memory a program can have; it speaks `http` only (no TLS, so no `https`), and `UdpClient` can only say that the board has no UDP. Events, `yield`, ranges and reflection are missing, and so is a C# compiler on the CPC itself: `lcs` runs on the PC ([docs/CSHARP.md](docs/CSHARP.md), sections 8 and 9).
- The C++ compiler is a cross-compiler: it runs on the PC, not on the CPC, and covers a subset of the language (no exceptions, no standard containers, one base class; see [docs/SDK.md](docs/SDK.md)). `double` is a 32-bit `float`. A program larger than 15.8K is loaded as several parts, each in a RAM bank of its own (up to 8, about 120K, in two files when it passes the 64K a file holds); its data must then fit in its private memory, at most 12K. On an unexpanded 6128 only a few kilobytes are free in a row, so anything of size needs a RAM expansion.
- The programs that come as files need a RAM expansion: `fm`, `neofetch`, `service`, `cc`, HellenDB, the snake games. A 6128 by itself has 21K for files and loaded programs together, and a program is not run straight from the disc. The 65 commands inside the system (`telnetd` among them) work there as before.
- `cc`, the compiler on the CPC, takes a smaller language than the one on the PC (classes, but no references, overloading, operators, templates, `long` or `float`), needs a RAM expansion and is installed with `linpk` (kept when the system is saved, as everything in `/usr`).
- The root file system lives in RAM. It is saved as one file, `LINCPC.SAV`, which only root can read through `/mnt` or `/media/fd0`, because `/etc/shadow` is in it; anyone who can take the card or the disc out can read it on another machine. Without an M4 the save is not automatic: a reset before `sync` loses what changed.
- A disc access holds the whole system until it is done, motor spin-up included. Discs must be unmounted before they are changed: the drive cannot tell. Files on a disc are read and written from start to end, and their length is known only in 128-byte records.
- At most 255 RAM banks are used, so a full 4MB expansion shows as 4128K.
- Swap needs an M4 Board and moves only the data of files: directories, pipes, terminals and process memory stay in RAM. A page that comes back sends another one out, with two card accesses each, so a file much larger than memory is slow to read. Everybody's data passes through `LINCPC.SWP`; like the save file, only root can open it on the running system.
- The M4 firmware offers TCP and DNS only. There is no UDP and no ICMP, so `ping` times TCP connects, and `socket()` for datagram or raw sockets fails (raw sockets fail with `EPERM` for non-root first). A time limit on a socket counts the process's own waiting: while the system saves its file system to the SD card the board is busy, and the wait lasts those seconds longer.
- 24 processes, 16K of per-process memory in total (31.75K with a RAM expansion), 8 descriptors per process, 6 pipes, 4 sockets, 8 windows, 4 commands per pipeline, 4 jobs per shell. File names on the RAM file system have up to 14 characters.
- A shell script is a list of command lines: there is no `if`, no loop and no function, only `&&` and `||`. Wildcards work in the last part of a path, and the names come in directory order, not sorted. Variables are per shell: programs get one argument string, so there is no inherited environment.
- All processes share 16K of private memory, 64 pages; with a RAM expansion the screen moves to base RAM page 1 and they share 31.75K, 127 pages. HellenDB (which needs the expansion) takes 32 of them while it runs, which leaves some 87 for a login, the editor (32), `cc` (44) or a C# program (24 to 48). A program has at most 96. It answers one client at a time, has no indexes and no transactions, and its tables live on the RAM file system (64K each), not directly on the SD card.
- Neither HellenDB's protocol nor telnet is encrypted: a password typed over telnet crosses the network as it is (HellenDB's does not, but statements and answers do), and a fresh HellenDB lets `root` in without one.
- `telnetd` serves one session at a time.
- The password hash is a 64-bit Davies–Meyer construction over Speck64/128 with a 32-bit salt and 32 rounds of stretching: sensible for a 4 MHz machine, not a modern password hash.
