# cpk — a package manager for LinCPC (design)

Status: built 2026-12-13 (plan.md item 37); this file is the reference for the formats. What changed from the first design, and why, is marked **Built:**. The user's guide is [docs/CPK.md](docs/CPK.md). Asked 2026-12-13: a package manager named `cpk` that works like `apt-get`, with a repository on the host PC and one at `http://lincpc.revive8bit.com/repo/0.9.0/`.

## 1. What it is for

Today software beyond the system image comes as **kits**: a directory on the SD card (`/mnt/code`, `/mnt/hdb`, `/mnt/csc`, `/mnt/games`) or a disc, with a script (`codeinst.sh` …) that copies files into `/usr/bin` and `/usr/lib`. Nothing records what was installed. Nothing removes it again, and nothing says that a newer version exists.

`cpk` replaces the kits with packages fetched over the M4's network:

```
cpk update                  fetch the list of packages from every source
cpk install code csc        install them, and what they need
cpk remove csc              take its files away again
cpk upgrade                 install the newer version of everything installed
cpk list [--installed]      what there is, or what is here
cpk search editor           packages whose name or description has the word
cpk show code               everything about one package
cpk clean                   empty the download cache
```

Like `apt-get`, it asks before it changes anything (`-y` answers yes) and says what it will do: "2 to install (code 1.0, where 1.0), 58K to fetch, 61K of memory."

## 2. Sources

`/etc/cpk/sources` lists where packages come from, in the order they are tried:

```
# LinCPC packages: a line per repository, the first that has a package wins
http://192.168.1.20:8080/repo/0.9.0/
http://lincpc.revive8bit.com/repo/0.9.0/
```

- **The host PC.** The release's own packages, as `make repo` builds them. `tools/cpkd.py` serves them (section 7); so does any static web server.
- **The public repository** at `http://lincpc.revive8bit.com/repo/0.9.0/`: the same packages, for a CPC that has no PC beside it.
- The last part of the path is the release (`uname -r`, "0.9.0"). A new release of LinCPC gets a directory of its own, because a package built for one kernel's system calls is not promised to run on another. `cpk` puts `$RELEASE` in place of the release in a source line, so the file outlives an upgrade of the system.
- `file:/mnt/repo/0.9.0/` is a source too: a repository copied onto the SD card or a disc, for a CPC without a network and for the tests.
- `cpk source add URL` and `cpk source del N` change the file (root).

**Only plain HTTP.** The M4 has no TLS, so `https://` cannot be fetched (docs/CSHARP.md section 5 says the same of `HttpClient`). The public site serves `/repo/` over plain HTTP, without a redirect to https (confirmed by the site's owner, 2026-12-13). Step 5 of section 9 still fetches from it in RVM before a release counts as published.

## 3. The repository

```
repo/0.9.0/
    INDEX           the packages: one block each, in text; the first 72 of them
    INDEX.2         the next 72, INDEX.3 those after them ... (only where there are so many)
    INDEX.sum       CRC-32 of INDEX (see section 6), and on a line each those of the other parts
    pkgs/code_1.0.lpk               (pkgs/code_1.0.lp1 ...: the further pieces of a large one)
    pkgs/csc_1.0.lpk
    ...
```

**INDEX** is text that a small C++ program reads a line at a time. A block per package, an empty line between them:

```
P code                          the name: small letters, digits, -
V 1.0                           its version (numbers and dots; compared part by part)
D An editor for C++ and C# projects, with builds and the line where a program failed
N where                         what it needs (other packages), on one line
Q ram m4                        what it needs of the machine: ram (a RAM expansion), m4 (an
                                M4 Board), sf2 (a SYMBiFACE II)
M 1024                          the K of RAM without which it is of no use (plan item 210: a group,
                                and the menu, leave it out on a smaller machine; its own name does not)
G devel tools                   the groups it is in
T devel Programming: C, C++     in the first block only: a group's name and its title, a line for each
                                group that INDEX has packages of, in the order the menu shows them
K term                          its kind as a whole: desk if any of its programs is the
                                desktop's, else term (for the Apps of desk 1.4, which knew no
                                B lines)
B code term                     a program of the package and its kind, a line each (plan item
B codemk term                   93): term, one of the terminal; desk, one of the desktop (an entry
                                of the start menu, /usr/share/desk/apps, runs it). cpk list puts
                                (terminal), (desktop) or both after the name, cpk show has a
                                Programs line; Apps shows an icon each
S 58210                         the size of the package (all its pieces)
I 61440                         the memory its files take once installed
H 3f1a09c2                      CRC-32 of the package
F pkgs/code_1.0.lpk pkgs/code_1.0.lp1   its pieces, from the repository's directory
```

**In parts** (cpk 1.10, plan item 252). A repository can have hundreds of packages: nobody has to hold the whole list, neither in memory nor in one file. `mkrepo.py` begins a new part after every 72 packages (`IN_PART`). `cpk update` takes as many as `INDEX.sum` has lines; for a directory the parts are those that are there. A cpk before 1.10 and an Apps before desk 2.40 see the first part only, which is why `cpk` and `desk` have to be in it (`mkrepo.py` looks), and a repository of up to 72 packages is what it always was. The `T` lines are in the first block of the first part.

`tools/mkrepo.py` writes the `B` lines: a program is a file it installs into a `bin` or `sbin` directory with the execute bits (not a program's second part, `NAME.1`), and it is the desktop's when the second line of a start-menu entry of the same package (`/usr/share/desk/apps/NAME`) runs it, or when `mkrepo.py`'s `DESKTOP` names it (`deskhellocs`, which has no entry). A package without programs, such as a language pack, has no `B` line. Old versions of `cpk` pass over the lines they do not know.

`cpk` checks `Q` against `sysinfo(SI_HW)` and `SI_MEM`. It refuses, and says why, to install HellenDB on a CPC without a RAM expansion.

**Built:** a file of LinCPC holds 64K at most, and `csc` with its runtime is 130K, so a package larger than 60K (61440 bytes) is cut into pieces, `.lpk`, `.lp1`, `.lp2`, which `cpk` reads one after the other as one stream. On a disc the names are 8.3 in capitals (`CODE.LPK`, `CODE.LP1`) and there are no directories; the F line names them as they are. CP/M keeps a file in records of 128 bytes and LinCPC takes the #1A of the last record away when it reads one, so `cpk` knows the length of every piece (60K, the last one what is left of S) and puts back any #1A it lost.

## 4. The package file (.lpk)

A package is a small archive of its own, not tar or deb. A tar header is 512 bytes, as big as many of the files, and every byte crosses a slow link and sits in a small memory. The archive has a header and then the files one after the other, so it can be unpacked as it is read, through a buffer of 256 bytes:

```
+0   "LPK", 1          magic and version
+4   the length of the control text, 2 bytes
     the control text (as in INDEX: P V D N Q, and the lines below)
     then for every file:
       the path, ended by a 0       /usr/bin/code
       mode (2 bytes), size (3 bytes)
       the bytes
     a 0 (an empty path): the end
```

Control lines beyond the INDEX ones:

```
C /etc/cpk.conf      a configuration file: an upgrade does not overwrite it if root
                       changed it, it writes /etc/cpk.conf.new beside it
X service hellendb     what to run once the files are in place (a line for sh)
Y service hellendb stop    what to run before it is removed
```

`X` and `Y` cover what the kit scripts did beyond copying: `mkdir /usr/lib`, adding a line to `/etc/svctab`. They run as root, so a package is as trusted as its repository. For that reason section 6 matters.

## 5. What it keeps on the CPC

```
/etc/cpk/sources            section 2
/var/lib/cpk/status         installed packages, a line each: name version and what it needs
/var/lib/cpk/NAME.list      the files of package NAME: F path, C path for a configuration file,
                              and the Y lines to run before it is removed
/var/lib/cpk/INDEX.N        the last INDEX of source N (cpk update); a directory source is
                              read where it is
/usr/lib/cpk/INDEXN.2 ...   its further parts: on the SD card, where /usr is the card's
/var/lib/cpk/CATALOG        what came of all the lists (section 8): cpk update writes it
/mnt/cpk/cache/             downloaded pieces, dl0.lpk dl1.lpk ... (on the SD card: not in
                              memory; /tmp when there is no card)
```

- All of `/var` and `/etc` is on the root file system. LinCPC already saves that in `LINCPC.SAV` (USAGE.md section 12), so what is installed survives a reset with nothing more to do.
- The cache goes on the SD card because RAM is what the system has least of. A package is fetched there, and unpacked from it.
- **Built:** a package holds 40 files at most (`cpk` keeps their names while it unpacks; `mkrepo.py` refuses more, and `vrouves`, the largest, has 25). A package's files are written as `NAME~` while it is read, and the CRC-32 is worked out on the way; only when size and CRC match `INDEX` are they renamed into place, otherwise they are deleted. A failed fetch or a damaged package therefore never leaves half a package in `/usr/bin`, and a package from a disc is read once, not twice. A configuration file (C) that is there already stays, and the new one goes beside it as `NAME.new` (the first design kept only one that root had changed: that needs a checksum of the file as installed, left for later). Files of the version before that the new one no longer has are removed.
- `cpk remove` deletes what `NAME.list` names, keeps a changed configuration file (as `apt-get remove` does; `--purge` removes it too), runs `Y` first and refuses while another installed package needs it.

## 6. Checks

- **Each package** is checked against the `S` size and `H` checksum of INDEX before its files are put in place. **Built:** the checksum is CRC-32 (zlib's), not SHA-256. Since the network is trusted (phase 1, the answer of 2026-12-13), the sum only has to catch a damaged transfer, which CRC-32 does. It is quick in C++ on a Z80, with two tables of 16-bit halves: 132K from a disc, read, checked and unpacked, in under two minutes. SHA-256 needs 32-bit additions and rotations, which `lcc` does in library routines, and would take many minutes; written in assembly it would break the rule that programs are C++.
- **INDEX itself** comes over plain HTTP, so on a network anyone could change it and its sums together. Three levels, in the order of what they cost:
  1. **Phase 1 (built):** the sources are trusted as they are: the host PC on your own network, the public site as it is. `INDEX.sum` only catches a damaged transfer. The docs say this plainly.
  2. **Phase 2:** INDEX is signed (Ed25519), and `cpk` holds the public key of each source in `/etc/cpk/keys/`. A Z80 needs minutes for one Ed25519 check, not seconds. A check once per `update` might still be acceptable, if it fits in the memory. Before choosing, measure it in the emulator.
  3. Lighter alternative to phase 2: root writes the SHA-256 of a release's INDEX down once by hand (`cpk trust`), for a repository that never changes, such as a published release.
- `cpk` runs as root (or with `sudo`) for anything that changes the system. `list`, `search` and `show` work for anyone.

## 7. The host side

- **`tools/mkrepo.py`** (Python, on the PC) builds `dist/repo/0.9.0/` from what `make` built:
  - a package for each of today's kits: `cc`, `code` (with `codemk`, `rbuild`, `where`, `cdb`), `csc`, `hellendb`, `service`, `fm`, `neofetch`, `hello`, `snake`, `snakecs`, `src` (the sample sources), and `cpk` itself;
  - `INDEX` and `INDEX.sum`.
  
  Each package's version and description come from a small table in the script. `make repo` runs it.
- **`tools/cpkd.py`** serves `dist/repo` over HTTP/1.0, like `tools/rbuildd.py`: `127.0.0.1` for an emulator by default, `--bind 0.0.0.0` for a real CPC on a network you trust. It only serves files below `dist/repo`. `python3 -m http.server -d dist/repo 8080` works as well. `cpkd` adds a line per request to its log ("code_1.0.lpk 58210 bytes to 192.168.1.40").
- **Publishing** to `lincpc.revive8bit.com` means copying `dist/repo/0.9.0/` to the site (`rsync` or FTP, by you; the build never sends anything anywhere). The site serves it as static files.

## 8. cpk on the CPC

- **C++ with the SDK** (the rule of plan.md, 2026-12-12), built by `tools/lcc.py`. **Built:** 48.8K in three parts, 60 pages of private memory (29K and 32 until the groups and the menu of 1.9; its three ROMs hold 49,104 bytes, 170 more than it has; its tables and the largest step, unpacking, need 14K of stack and data; with fewer pages the stack ran into the data, which on a Z80 overwrites the system: it runs with `stackguard()` since).
- **The list stays in its file** (1.10, plan item 252; `sdk/cpk/catalog.h`, which Apps has too). Until 1.9 the packages were a table in memory with their names and versions, 80 at most. Now a package is where its block begins, one byte of its name to find it by, and what it is: 11 bytes, and four for each thing it needs; names and descriptions are read from the list for the rows that are on the screen. There is room for 400 packages and 300 needs (`NITEM`, `NNEED`); `cpk` says so when a list has more, and `mkrepo.py` stops before that.
- **CATALOG.** Going through the 72 packages takes five seconds, and every command did it. `cpk update` now leaves what came of it, 1.2K, and a command reads that in a moment: `cpk group` takes 2.5 seconds, not 7. It is good as long as every list has the size and the date it was made from; otherwise, and for a disc or `-s`, the lists are gone through as before.
- **HTTP/1.0 GET** over the socket calls of `unistd.h` (`resolve`, `connect`, `read`), with `Host:` and `Connection: close`. It follows a redirect to another `http://` address and refuses `https://`. It is written once as `sdk/include/http.h`, so other C++ programs get it too (C# has `HttpClient`).
- **Streaming:** the socket goes straight into a file in the cache, 128 bytes at a time. Unpacking reads the file back the same way, with the CRC-32 worked out as the bytes pass. Nothing larger than one buffer is ever in memory.
- **Replacing itself:** `cpk install cpk` writes `/usr/bin/cpk.new`, and the running copy renames it into place as its last step. That is safe, because a loaded program runs from its own pages and not from the file.
- **First install:** `cpk` is on the boot disc (`cp /media/fd0/cpk /usr/bin/cpk`); it took the place of `cc`'s files there, and `cc` became a package on the code disc. After that it updates itself.
- **Built: `-s SOURCE`** names a source for one command (a directory, such as the disc in the drive, or an http:// address), without `/etc/cpk/sources`. That is how the extra discs are used: `cpk -s /media/fd0 install code`. A package that another needs is taken from the same source; one that is installed already is enough, even when the source does not have it (the csc disc has no `cc`).

## 9. Order of work

1. ~~`tools/mkrepo.py`, the `.lpk` format and INDEX, `make repo`; the kits as packages.~~ Done.
2. ~~`cpk` with `file:` sources: `list`, `show`, `search`, `install`, `remove` and the status files.~~ Done; `make test-cpk`.
3. ~~HTTP: `sdk/include/http.h`, `cpk update` and downloads into the cache; `tools/cpkd.py`.~~ Done; tried in Retro Virtual Machine with the M4 against `cpkd`.
4. ~~`upgrade`, configuration files, `X` / `Y` lines, `Q` requirements, `-y`, `--purge`, `clean`.~~ Done (the `X` / `Y` lines are read and run, no package has one yet).
5. The public repository: the site answers plain HTTP (a 404 from RVM, 2026-12-13); copy `dist/repo/0.9.0` there, then `cpk update` without `-s` works from any CPC with an M4.
6. Phase 2 of section 6 (signatures): not planned while the network is trusted.

Docs: `docs/CPK.md` for users, a section in USAGE.md, the formats in this file (which then becomes the reference), and tests `make test-cpk` (headless, `file:` source) and a scripted RVM run for the network.

## 10. Open questions

- ~~Does `lincpc.revive8bit.com` serve `/repo/` over plain HTTP with no redirect to https?~~ Yes (answered 2026-12-13).
- ~~The default `sources` line: the host PC's address, or asked the first time?~~ A fixed address: `http://lincpc.revive8bit.com/repo/0.9.0/` (answered 2026-12-13). A host PC or a disc is added with `cpk source add`, or named for one command with `-s`.
- ~~Are the kits kept alongside the packages, or do the packages replace them?~~ The packages replace them (answered 2026-12-13): the extra discs carry a repository each (INDEX and the .lpk files) instead of files and an install script.
- ~~Signatures: phase 1 only, or measure Ed25519 first?~~ Phase 1 only: the network is trusted (answered 2026-12-13). Section 6 phase 2 is not built.
