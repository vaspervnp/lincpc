# LinCPC

A preemptive, multi-user, Linux-like operating system for the **Amstrad CPC 6128**, written in Z80 assembly. It runs in **Mode 2** (640x200, 80x25 text) and never leaves it.

- Preemptive kernel: 50 Hz scheduler on the CPC's 300 Hz interrupt, up to 24 processes, signals, pipes, job control.
- Six virtual consoles (tty1–tty6) and four desktops with overlapping terminal windows (pts0–pts7), keyboard and mouse driven.
- Users, groups, `/etc/passwd`, `/etc/group`, `/etc/shadow` (salted, stretched hash), `rwx` + setuid/setgid/sticky permissions, `su`, `sudo`, `/var/log/auth.log`.
- A Unix file tree: RAM root file system, `/dev`, `/proc`, `/bin`, `/sbin`, `/tmp`, and the M4 Board's SD card at `/mnt`.
- TCP/IP through the M4 Board: `ifconfig`, `ping`, `nc`, `wget`.
- SYMBiFACE II: real-time clock, 512K RAM, PS/2 mouse. Without a clock it asks for the date at boot and accepts nothing before **11/12/2026**.
- 58 commands, built as a bootable **Extended DSK** and as **five 16K ROMs** with RASM and iDSK.

| | |
|---|---|
| ![boot](docs/img/rvm-boot-m4-symbiface.png) | ![network](docs/img/rvm-network.png) |
| Boot with M4 + SYMBiFACE II: 576K, RTC, no date prompt | `wget`, `nc` and `ifconfig` over the M4 |
| ![windows](docs/img/rvm-mouse-drag.png) | ![storage](docs/img/rvm-m4-storage.png) |
| Desktop 1: two terminal windows, one dragged with the mouse | SD card mounted at `/mnt`, TCP ping |

Documentation: [architecture](docs/ARCHITECTURE.md) · [usage and test walkthrough](docs/USAGE.md)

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

# 3. ROMs: the same bank images wrapped in CPC ROM headers, and a second
#    disc with an installer for the SYMBiFACE II ROM slots
rasm src/rom/stub.asm    -o build/romstub
rasm src/rom/roms.asm    -o build/roms       # dist/rom/LINCPC.ROM LCK1 LCK2 LCU1 LCU2
rasm src/rom/install.asm -o build/rominst
iDSK dist/lincpc-rom.dsk -n                  # then -i ROMINST.BAS, LCROMS.BIN and the five ROMs
```

| Output | What it is |
|---|---|
| `dist/lincpc.dsk` | Bootable disc: `RUN"LINCPC"` |
| `dist/rom/LINCPC.ROM` | Background ROM with the `\|LINCPC` command, the kernel core and the seed file system |
| `dist/rom/LCK1.ROM` `LCK2.ROM` `LCU1.ROM` `LCU2.ROM` | The four code banks; any free slots 0–31, found by signature |
| `dist/lincpc-rom.dsk` | `RUN"ROMINST"` writes the five ROMs into SYMBiFACE II slots 1–5 |

The files that end up in the root file system are under `rootfs/`. Edit `rootfs/etc/passwd` and friends and rebuild to change the installed system; `tools/mkpasswd.py --shadow user:password ...` prints `/etc/shadow` lines.

`make test` runs `tests/smoke.lcs` (45 checks) in a headless CPC 6128 emulator, and `make rvm` starts Retro Virtual Machine with the M4 and SYMBiFACE II add-ons (`tools/rvm.sh` explains the setup).

## Run

| Where | How |
|---|---|
| Any CPC 6128 or emulator | Insert `dist/lincpc.dsk`, type `RUN"LINCPC"` |
| M4 Board | Copy `lincpc.dsk` to the SD card, `\|CD,"LINCPC.DSK"`, `RUN"LINCPC"` (or let `/AUTOEXEC.BAS` do it) |
| ROM board | Put the five ROMs in any slots, reset, type `\|LINCPC` |

Accounts on a fresh system:

| User | Password | Notes |
|---|---|---|
| `root` | `lincpc` | uid 0 |
| `cpc` | `amstrad` | uid 1000, groups `users` and `wheel` (may use `sudo`) |
| `guest` | `guest` | uid 1001 |

Keys: **CTRL+f1…f6** consoles, **CTRL+f7 f8 f9 f0** desktops 1–4, **COPY+RETURN** new terminal window, **COPY+TAB** next window, **COPY+arrows** move, **COPY+Q** close, **COPY+M** minimise, **COPY+R** restore, **COPY+1…4** desktop, **COPY+SHIFT+1…4** send window. CTRL+C interrupts, CTRL+Z suspends, CTRL+D ends input. Type `help` for the command list.

## What was tested, and where

- **Headless CPC 6128 emulator** (plain 128K, no expansions): `tests/smoke.lcs` — the date prompt and its 11/12/2026 limit, login, permissions, pipes and redirection, jobs and signals, `su`/`sudo`, account tools, a second console and user, windows. All 45 checks pass.
- **Retro Virtual Machine 2.1.20 with the M4 Board and SYMBiFACE II add-ons**: boot from the SD card, 576K detected, clock read from the RTC, `/mnt` mounted, files read and written on the SD card, `ifconfig`, `ping`, `wget`, `nc` against servers on the host, the mouse pointer and dragging a window, and booting from ROM after `ROMINST`.
- **Not tested**: real hardware; `nc -l`; setting the RTC with `date`; the second 512K (port `#7Exx`) and X-Mem detection paths.

## Limits you should know about

- A Z80 has no memory protection. Isolation between users is enforced by the kernel's system calls and file permissions; all programs are part of the system image, and there is no way to load foreign machine code from a file.
- The root file system lives in RAM and is rebuilt at every boot. Persistent files belong on the SD card (`/mnt`). There is no floppy file system driver: `mount -t cpmfs` answers `ENODEV`.
- The M4 firmware offers TCP and DNS only. There is no UDP and no ICMP, so `ping` times TCP connects, and `socket()` for datagram or raw sockets fails (raw sockets fail with `EPERM` for non-root first).
- 24 processes, 16K of per-process memory in total, 8 descriptors per process, 6 pipes, 4 sockets, 8 windows, 4 commands per pipeline, 4 jobs per shell. File names on the RAM file system have up to 14 characters.
- The shell has no wildcards and no scripting. Its variables are per shell: programs get one argument string, so there is no inherited environment.
- The password hash is a 64-bit Davies–Meyer construction over Speck64/128 with a 32-bit salt and 32 rounds of stretching: sensible for a 4 MHz machine, not a modern password hash.
