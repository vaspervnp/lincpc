# linpk — packages for LinCPC

`linpk` installs, upgrades and removes the software that is not part of the system image: the compilers, the editor, HellenDB, the games. It works like `apt-get`, over the M4 Board's network or from a disc. The formats and the reasons behind them are in [pkmanager.md](../pkmanager.md).

## Getting linpk

`linpk` is on the boot disc, and with an M4 Board it belongs on the SD card too (the 1984 package and `tools/rvm.sh` put it there; on a real card, copy the boot disc's `LINPK` file to the card's top folder as `linpk`). As root, once:

```
root@lincpc:/root# mount /mnt
root@lincpc:/root# cp /mnt/linpk /usr/bin/linpk
root@lincpc:/root# chmod 755 /usr/bin/linpk
```

With an M4 Board `/usr` is the SD card's (`/etc/rc` mounts it at boot), so `linpk` and every package installed afterwards stay on the card. Without one, take it from the boot disc (`mount /media/fd0`, `cp /media/fd0/linpk /usr/bin/linpk`): `/usr/bin` is in RAM then, and LinCPC saves it with the rest of the root file system ([USAGE.md](USAGE.md), section 12, with `sync` to the disc), so it survives a reset once saved.

## Over the network (M4 Board)

```
root@lincpc:/root# linpk update
http://lincpc.revive8bit.com/repo/0.9.0/
  12 packages
root@lincpc:/root# linpk install code
2 to install: cc 1.0 code 1.0
132K to read, 132K of memory.
Go on? [Y/n]
cc 1.0: fetching unpacking
cc 1.0 is installed
code 1.0: fetching fetching unpacking
code 1.0 is installed
```

`update` fetches the list of packages, `install` the packages and what they need, in the right order. Downloads go to the SD card (`/mnt/linpk/cache`, or the top of the card where no directory can be made, as with Retro Virtual Machine's M4; `/tmp` if there is no card, and then they are deleted after the install); `linpk clean` empties the cache.

The sources are in `/etc/linpk/sources`, a line each. The first source that has a package wins. LinCPC comes with one, `http://lincpc.revive8bit.com/repo/0.9.0/`; `linpk` writes the file the first time it is used. Only plain `http://` works, because the M4 has no TLS. `linpk source` lists them, `linpk source add URL` and `linpk source del N` change the file.

## From a disc

The extra discs are repositories, each with its own `INDEX`. `-s` names a source for one command, without touching `/etc/linpk/sources`:

```
root@lincpc:/root# umount /media/fd0                  (the boot disc out, the code disc in)
root@lincpc:/root# mount /media/fd0
root@lincpc:/root# linpk -s /media/fd0 install code
```

| disc | packages |
|---|---|
| `dist/lincpc-code.dsk` | `cc` (the C/C++ compiler) and `code` (the editor with `codemk`, `rbuild`, `where`, `cdb`) |
| `dist/lincpc-csc.dsk` | `csc`, the C# compiler (it needs `cc`, from the code disc) |
| `dist/lincpc-hdb.dsk` | `hellendb` and `service` |
| `dist/lincpc-games.dsk` | `snake` and `snakecs`, `comet` and `cometcs` (a game in Mode 0), and their sources to read; `vrouves2`, Let's Go for Vrouves in C++ (it needs `vrouves` from its disc first) |
| `dist/lincpc-apps.dsk` | `editmd` and `editmdcs`, the Markdown editor in C++ and in C#, and `curl` (Linux's, over plain HTTP); `editmd.cpp` and `curl.cpp` to read |
| `dist/lincpc-net.dsk` | `browse`, a web browser for FrogFind; `browse.cpp` to read; `mail`, email (MAIL.md) |
| `dist/lincpc-src.dsk` | `src`, the sample sources into `/usr/src`, and the same files to copy one by one |
| `dist/lincpc-vrouves.dsk` | `vrouves`, Let's Go for Vrouves, and its data |
| `dist/lincpc-lang.dsk` | `lang` (the language module and the program that loads it) and the packs `lang-el` (Greek), `lang-we` (Western European), `lang-ce` (Central European) |

A package that another one needs is taken from the same source; if it is installed already, that is enough. So `csc` from its disc needs `cc` to be installed first from the code disc.

## Every command

```
linpk update                    fetch the list of packages of every source
linpk install NAME ...          install them, and what they need
linpk remove NAME ...           take their files away again
linpk remove --purge NAME ...   and their configuration files
linpk upgrade                   newer versions of everything installed
linpk list                      every package of every source, and which are installed
linpk list WORD                 only those whose name or description has WORD (in any case): list fm
linpk list --installed [WORD]   only what is installed
linpk search WORD               the same as list WORD
linpk show NAME                 everything about one package
linpk clean                     empty the download cache
linpk source [add URL | del N]  the sources

On a terminal `list` waits when the screen is full, as `more` does: SPACE a screen more, RETURN a line more, q no more. Into a file or a pipe it writes everything.

-y           answer yes instead of asking
-s SOURCE    only this source, for this command: a directory (/media/fd0, file:/mnt/repo/0.9.0) or an http:// address
```

Anything that changes what is installed is for root (or `sudo linpk ...`); `list`, `search` and `show` are for anyone.

- **What it refuses.** A package that another installed one needs is not removed (`linpk: cc is needed by code`). A package that needs a RAM expansion, an M4 Board or a SYMBiFACE II is not installed on a machine without one. A package whose size or CRC-32 does not match its `INDEX` is not installed at all: its files are written under temporary names and put in place only when the whole package checked out.
- **Configuration files.** A package marks its configuration files. If one is there already when the package is upgraded, it stays, and the new one is written beside it as `NAME.new`. `remove` keeps it too; `remove --purge` does not.
- **What it keeps.** `/var/lib/linpk/status` lists what is installed, a line each (name, version, what it needs). `/var/lib/linpk/NAME.list` lists the files of a package. `/var/lib/linpk/INDEX.N` is what `update` brought of source N.
- **Time.** A package is checked byte by byte (CRC-32) as it is unpacked. `cc` and `code` together, 132K from a disc, take about two minutes.

## Trust

A CRC-32 catches a damaged transfer, not a forgery. Over plain HTTP anyone on the way could change both a package and its `INDEX`. `linpk` trusts its sources: your own network, and the public repository as it is. Packages are not signed (pkmanager.md, section 6). A package's files are installed as root, so only add sources you trust.

## Serving packages from your PC

`make repo` lays every package out for a web server in `dist/repo/0.9.0`. `tools/linpkd.py` serves it:

```
tools/linpkd.py                            # 127.0.0.1:8080: for an emulator on this PC
tools/linpkd.py --bind 0.0.0.0             # for a real CPC on your network
```

and in LinCPC:

```
root@lincpc:/root# linpk source add http://192.168.1.20:8080/0.9.0/
root@lincpc:/root# linpk update
```

`python3 -m http.server -d dist/repo 8080` serves the same files. To publish a release, copy `dist/repo/0.9.0` to the web site.

## Making packages

The packages and what goes into each are the table `PACKAGES` in `tools/mkrepo.py`. A new package is a line there: its name, version, description, what it needs (other packages; `ram`, `m4`, `sf2` of the machine), its files and where they go, and any control lines (`C` a configuration file, `X` a command for `sh` after installing, `Y` one before removing). Raise the version for `linpk upgrade` to see it. `make repo` and the disc rules of the Makefile build the rest.
