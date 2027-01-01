# cpk — packages for LinCPC

`cpk` installs, upgrades and removes the software that is not part of the system image: the compilers, the editor, HellenDB, the games. With an M4 Board it upgrades the system itself as well (package `base`, below). It works like `apt-get`, over the M4 Board's network or from a disc. The formats and the reasons behind them are in [pkmanager.md](../pkmanager.md).

## It was called linpk

Until 15 December 2026 `cpk` was `linpk`. A system that has `linpk` gets `cpk` with an ordinary upgrade, as root:

```
root@lincpc:/root# linpk update
root@lincpc:/root# linpk upgrade              (or: linpk -s /mnt/repo/0.9.0 upgrade)
root@lincpc:/root# cpk list --installed
cpk: linpk's packages and sources are cpk's now (linpk is gone: cpk is its new name)
```

The repository's package `linpk` 2.0 is only a note that needs `cpk`, so the upgrade brings `cpk`. The first time `cpk` runs as root it renames `/var/lib/linpk` and `/etc/linpk` to `/var/lib/cpk` and `/etc/cpk`, so everything installed and every source stays known, and it removes `linpk` itself. Nothing else needs to change.

## Getting cpk

`cpk` is on the boot disc, and with an M4 Board it belongs on the SD card too (the 1984 package and `tools/rvm.sh` put it there; on a real card, copy the boot disc's `CPK` file to the card's top folder as `cpk`). As root, once:

```
root@lincpc:/root# mount /mnt
root@lincpc:/root# cp /mnt/cpk /usr/bin/cpk
root@lincpc:/root# chmod 755 /usr/bin/cpk
```

With an M4 Board `/usr` is the SD card's (`/etc/rc` mounts it at boot), so `cpk` and every package installed afterwards stay on the card. Without one, take it from the boot disc (`mount /media/fd0`, `cp /media/fd0/cpk /usr/bin/cpk`): `/usr/bin` is in RAM then, and LinCPC saves it with the rest of the root file system ([USAGE.md](USAGE.md), section 12, with `sync` to the disc), so it survives a reset once saved.

## The menu, and packages in groups

`cpk` alone, on a console, in a Terminal window of the desktop or over telnet and ssh, is a menu (cpk 1.9, plan item 210). It shows the packages in groups, and all of them together as the last line; the first time it fetches the list of packages itself.

```
root@lincpc:/root# cpk
```

![cpk's menu: the groups, all the games chosen](img/cpk-menu.png)

![Inside a group: what is installed, what will be](img/cpk-group.png)

| key | what it does |
|---|---|
| the cursor's up and down, `f` and `b` | a line, a screen on and back |
| SPACE | to be installed: a package, or on a group all of it; once more: not |
| `r` | to be removed, the same way (`cpk` and `base` stay when all the packages are meant) |
| RETURN, the cursor's right | opens a group; on a package: all about it (`cpk show`) |
| the cursor's left, ESC | back to the groups |
| `g` | does it: what `cpk remove` and `cpk install` would say and ask, then the menu again |
| `u` | chooses everything that has a newer version (`g` brings it: `cpk upgrade`) |
| `l` | fetches the lists of packages again (`cpk update`) |
| `q` | leaves; with something chosen it asks first |

Before each name: `[*]` installed, `[o]` an older version is, `[+]` to be installed, `[-]` to be removed. A package that this machine cannot use says what it needs instead, and is not counted: another board, or more memory (the desktop and all that is for it want 1MB). The line under the list says how many packages were chosen, how many more they need, and how much there is to read. Everybody may look; only root changes anything (`sudo cpk`). From a disc: `cpk -s /media/fd0`.

**On the command line** `@` and a group's name stand for all its packages:

```
root@lincpc:/root# cpk group
@desktop    The desktop and its accessories (5 packages, 1 installed)
@office     Office: texts, sheets, slides, calendar (5 packages, 0 installed)
@internet   Internet: web, mail, IRC, ssh (8 packages, 0 installed)
@games      Games (8 packages, 0 installed)
@devel      Programming: C, C++, C#, BASIC, SQL (9 packages, 0 installed)
@tools      Tools for the console (8 packages, 0 installed)
@languages  Languages of the console (4 packages, 0 installed)
root@lincpc:/root# cpk install @games
```

`cpk install @games` installs what is not there yet, brings what is there to its newest version, and takes along what they need. What the machine cannot use is left out, and named; asked for by its own name it is installed all the same if only the memory is short. `cpk remove @games` removes what is installed of the group (not what came along for it), and refuses as ever when a package outside it needs one. `cpk list @games` and `cpk group games` say what is in it. Without the `@` a group's name will do as well, unless a package has it.

## Over the network (M4 Board)

```
root@lincpc:/root# cpk update
Get:1 lincpc.revive8bit.com INDEX [4K]
  12 packages
Fetched 4K in 2s (2K/s)
root@lincpc:/root# cpk install code
2 to install: cc 1.1 code 1.0
132K to read, 132K of disk space.
Go on? [Y/n]
Get:1 lincpc.revive8bit.com cc 1.1 [58K]
Unpacking cc 1.1 ...
cc 1.1 is installed
Get:2 lincpc.revive8bit.com code 1.0 (1/2) [60K]
Get:3 lincpc.revive8bit.com code 1.0 (2/2) [14K]
Unpacking code 1.0 ...
code 1.0 is installed
Fetched 132K in 41s (3K/s)
```

On a terminal (and in Apps' window) a line under the last one shows how far it is, drawn again
in place twice a second as apt-get does: `45% [code 27K/60K] 3K/s` while a file comes (the share
of all there is to fetch, this file, the speed so far), `80% [unpacking code]` while it is put in
place, from a disc too. Sent to a file or a pipe, cpk writes only the lines above.

The disk space is on the SD card when `/usr` is mounted there (as `/etc/fstab` has it with an M4 Board), else on the RAM file system.

**Programs in RAM** (plan item 117). With an M4 Board the installed programs are on the SD card, in its `/usr`, which `/etc/rc` mounts. `ram` puts them in the RAM file system's `/usr` instead: `ram -b`, the next line of `/etc/rc`, then unmounts the card's `/usr` again; the first time the card's `/usr` is copied into RAM (when that leaves 256K free; else they stay on the card). In RAM they start at once, without reading the card, and `LINCPC.SAV` holds them (the boot reads them from there, and `cpk install` adds them to `LINCPC.LOG`): the more is installed, the longer the machine takes to come up after a reboot: an image of 827K took between two minutes and two and a half to come back in 1984, and all the packages are twice that. That is why the card is the choice unless you say `ram` (plan item 167; until cpk 1.7 a machine with more than 1088K had them in RAM without being asked, and one of 4MB with forty packages took minutes to boot). As root:

| command | what it does |
|---|---|
| `noram` | the programs on the SD card from now on: what is in RAM is copied to the card's `/usr`, the memory freed, the card's `/usr` mounted |
| `ram` | the programs in RAM from now on, on a machine of any size: it is the choice then, until `noram` |
| `ram -s` | where they are, and why; the share of the time the save takes |
| `ram -p N` | the save of `LINCPC.SAV` takes N per cent of the Z80's time, 1 to 100 (`ram -p`: what it is now) |

**The save and the Z80's time** (plan item 153). The programs in RAM make `LINCPC.SAV` large, and the machine stood still while it was written (`sync`, and init's save now and then: the first after a boot, every 60 batches). With a RAM expansion the save sleeps between its writes: it takes a third of the time unless `ram -p N` says otherwise (`/etc/savecpu` keeps N, `ram -b` puts it in force at boot; 100: no pauses), and lasts as many times longer. Meanwhile everything else runs, but what would change the RAM file system (a write to a file there, `/tmp` included, a file made or removed, `mount`) waits for the save's end: the image is one moment of the tree. `shutdown` and `reboot` save at once, as does a machine without a RAM expansion, and a save to a disc. A swap file in use does not stop the pauses any more, and the save gives way inside a large file too, at the end of each of its pages (plan item 219): a program that waits for a socket gets the board's answer within some 6/50 of a second, and a socket's time limit is counted in the time that really goes by (a limit of one second took up to fifteen while a swap file was in use).

The choice is a file: `/etc/ram` for RAM; without it, the card (`noram` leaves `/etc/noram`, which says the same). `ram` and `noram` come with `cpk`: `cpk upgrade` brings them and adds the line of `ram -b` to an older `/etc/rc`. A machine whose programs went into RAM under cpk 1.7 or older without `ram` having been said gets them back on the card at the first boot with cpk 1.8: `ram -b` copies what is in RAM to the card's `/usr` and frees the memory (that boot takes as long as the copy). The copy reads each directory whole before it goes into the next (the M4 Board lists one directory at a time).

`update` fetches the list of packages, `install` the packages and what they need, in the right order. Downloads go to the SD card (`/mnt/cpk/cache`, or the top of the card where no directory can be made, as with Retro Virtual Machine's M4; `/tmp` if there is no card, and then they are deleted after the install); `cpk clean` empties the cache.

The sources are in `/etc/cpk/sources`, a line each. The first source that has a package wins. LinCPC comes with one, `http://lincpc.revive8bit.com/repo/0.9.0/`; `cpk` writes the file the first time it is used. Only plain `http://` works, because the M4 has no TLS. `cpk source` lists them, `cpk source add URL` and `cpk source del N` change the file.

## From a disc

The extra discs are repositories, each with its own `INDEX`. `-s` names a source for one command, without touching `/etc/cpk/sources`:

```
root@lincpc:/root# umount /media/fd0                  (the boot disc out, the code disc in)
root@lincpc:/root# mount /media/fd0
root@lincpc:/root# cpk -s /media/fd0 install code
```

| disc | packages |
|---|---|
| `dist/lincpc-code.dsk` | `cc` (the C/C++ compiler) and `code` (the editor with `codemk`, `rbuild`, `where`, `cdb`) |
| `dist/lincpc-csc.dsk` | `csc`, the C# compiler (it needs `cc`, from the code disc) |
| `dist/lincpc-hdb.dsk` | `hellendb` and `service` |
| `dist/lincpc-games.dsk` | `snake` and `snakecs`, `comet` and `cometcs` (a game in Mode 0), and their sources to read; `vrouves2`, Let's Go for Vrouves in C++ (it needs `vrouves` from its disc first) |
| `dist/lincpc-games2.dsk` | `blocks`, `bricks`, `boxes`: three games in Mode 0, and their sources to read; `cpcrun`, out of LinCPC into the CPC's own games |
| `dist/lincpc-apps.dsk` | `editmd` and `editmdcs`, the Markdown editor in C++ and in C#, and `curl` (Linux's, over plain HTTP); `editmd.cpp` and `curl.cpp` to read |
| `dist/lincpc-net.dsk` | `browse`, a web browser for FrogFind; `browse.cpp` to read; `mail`, email (MAIL.md) |
| `dist/lincpc-src.dsk` | `src`, the sample sources into `/usr/src`, and the same files to copy one by one |
| `dist/lincpc-vrouves.dsk` | `vrouves`, Let's Go for Vrouves, and its data |
| `dist/lincpc-lang.dsk` | `lang` (the language module and the program that loads it) and the packs `lang-el` (Greek), `lang-we` (Western European), `lang-ce` (Central European) |

A package that another one needs is taken from the same source; if it is installed already, that is enough. So `csc` from its disc needs `cc` to be installed first from the code disc.

## Every command

```
cpk                           the menu (above)
cpk update                    fetch the list of packages of every source
cpk install NAME ...          install them, and what they need; @GROUP is all of a group
cpk remove NAME ...           take their files away again; @GROUP here too
cpk remove --purge NAME ...   and their configuration files
cpk upgrade                   newer versions of everything installed
cpk list                      every package of every source, and which are installed
cpk list WORD                 only those whose name or description has WORD (in any case): list fm
cpk list --installed [WORD]   only what is installed
cpk list @GROUP               only the packages of a group
cpk group [NAME]              the groups, or what is in one
cpk search WORD               the same as list WORD
cpk show NAME                 everything about one package
cpk clean                     empty the download cache
cpk source [add URL | del N]  the sources

On a terminal `list` waits when the screen is full, as `more` does: SPACE a screen more, RETURN a line more, q no more. Into a file or a pipe it writes everything.

-y           answer yes instead of asking
-s SOURCE    only this source, for this command: a directory (/media/fd0, file:/mnt/repo/0.9.0) or an http:// address
```

Anything that changes what is installed is for root (or `sudo cpk ...`); `list`, `search` and `show` are for anyone.

- **What it refuses.** A package that another installed one needs is not removed (`cpk: cc is needed by code`). A package that needs a RAM expansion, an M4 Board or a SYMBiFACE II is not installed on a machine without one. A package whose size or CRC-32 does not match its `INDEX` is not installed at all: its files are written under temporary names and put in place only when the whole package checked out.
- **Configuration files.** A package marks its configuration files. If one is there already when the package is upgraded, it stays, and the new one is written beside it as `NAME.new`. `remove` keeps it too; `remove --purge` does not.
- **What it keeps.** `/var/lib/cpk/status` lists what is installed, a line each (name, version, what it needs). `/var/lib/cpk/NAME.list` lists the files of a package. `/var/lib/cpk/INDEX.N` is what `update` brought of source N, and `/var/lib/cpk/CATALOG` what came of all the lists, so that a command does not go through them again.
- **How many packages.** A list may have 400 (cpk 1.10, plan item 252; 80 before, and Apps 72). It comes in parts of 72, and the parts after the first are kept in `/usr/lib/cpk`, so on the SD card where `/usr` is the card's. No program has the list in memory: names and descriptions are read from it as they are shown. An older cpk sees the first part only: `cpk upgrade`, then `cpk update` once more.
- **Time.** A package is checked byte by byte (CRC-32) as it is unpacked. `cc` and `code` together, 132K from a disc, take about two minutes.

## The system itself: package base

With an M4 Board the system is a package too, `base`: the kernel and the programs inside it (`/bin`, `/sbin`), which until now only a new boot disc or new ROMs could change.

Its version is the system's release: what `uname -r` says, and neofetch after `OS:` and `Kernel:` (0.9.13 as this is written; one line of the sources, `src/release.asm`). After `cpk upgrade` and a reboot, `uname -r` says the new one; `kexec` says which system runs and which is on the card.

```
root@lincpc:/root# cpk update
root@lincpc:/root# cpk upgrade                (the first time: cpk install base)
2 to install: base 0.9.2 desk 2.17
...
base 0.9.2 is installed
kexec: system 5C0FE1A2 is on the SD card (A43205B4 runs): it starts at the next boot
root@lincpc:/root# reboot
```

The package puts the six files of the system (what the boot disc's loader reads: `LCLOW.BIN`, `LCROOT.BIN`, `LCK1.BIN`, `LCK2.BIN`, `LCU1.BIN`, `LCU2.BIN`) into `/mnt/boot` on the SD card, and `kexec` into `/usr/bin`, with its line in `/etc/rc`. The disc or the ROMs stay as they are and still start the machine. At boot `kexec -b` compares the system that runs with the card's (each system carries its build, eight hex digits); when they differ it reads the card's over the running one and starts it: `Loading LinCPC ......`, a few seconds, and the card's system boots as if the loader had read it. From then on every boot goes that way, until the disc or the ROMs are brought up to date themselves.

| command | what it does |
|---|---|
| `kexec` | which system runs, and which is on the card |
| `kexec -r` | try the card's system again, after one that did not start |

- **A system that does not start.** Before the switch `kexec` leaves a mark on the card (`/mnt/boot/TRYING`), which the new system removes once it is up. If the mark is still there at a boot, the card's system did not come up: the disc's or the ROMs' runs, `kexec` says so, and nothing is tried again until `kexec -r` (or the next `base`).
- **Without an RTC** the date is asked twice at such a boot, once by each system.
- **Without an M4 Board** there is no `base`: the system comes on its boot disc or its ROMs.
- `base` is installed once by hand, `cpk install base`; from then on `cpk upgrade` brings each new one. (A new system does not come with it marked as installed: that would be a file in the seed, a page of memory that a 6128 without an expansion needs.)
- The configuration in `/etc` is not part of it: a newer system's own `/etc` files are in its seed, which only a machine without a saved file system unpacks.

## Trust

A CRC-32 catches a damaged transfer, not a forgery. Over plain HTTP anyone on the way could change both a package and its `INDEX`. `cpk` trusts its sources: your own network, and the public repository as it is. Packages are not signed (pkmanager.md, section 6). A package's files are installed as root, so only add sources you trust.

## Serving packages from your PC

`make repo` lays every package out for a web server in `dist/repo/0.9.0`. `tools/cpkd.py` serves it:

```
tools/cpkd.py                            # 127.0.0.1:8080: for an emulator on this PC
tools/cpkd.py --bind 0.0.0.0             # for a real CPC on your network
```

and in LinCPC:

```
root@lincpc:/root# cpk source add http://192.168.1.20:8080/0.9.0/
root@lincpc:/root# cpk update
```

`python3 -m http.server -d dist/repo 8080` serves the same files. To publish a release, copy `dist/repo/0.9.0` to the web site.

## Making packages

The packages and what goes into each are the table `PACKAGES` in `tools/mkrepo.py`. A new package is a line there: its name, version, description, what it needs (other packages; `ram`, `m4`, `sf2` of the machine), its files and where they go, and any control lines (`C` a configuration file, `X` a command for `sh` after installing, `Y` one before removing). A number among the words of the machine is the K of RAM without which the package is of no use (`"ram 1024"`: the desktop's). The groups are the table `GROUPS` beside it, a line each: name, title, packages; `make repo` stops at a package that is in none. Raise the version for `cpk upgrade` to see it. `make repo` and the disc rules of the Makefile build the rest.
