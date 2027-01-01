# =============================================================================
#  LinCPC - build pipeline (RASM + iDSK)
#
#    make            assemble everything, build dist/lincpc.dsk and the ROMs
#    make dsk        Extended DSK image only
#    make rom        ROM images only
#    make src        the source disc dist/lincpc-src.dsk
#    make repo       every package for cpk, laid out for a web server: dist/repo/0.9.0
#    make check      list the DSK catalogue and the ROM headers
#    make test       run tests/smoke.lcs against the DSK in the headless emulator
#    make test-sdk   compile tests/sdk/*.cpp with tools/lcc.py and run them in LinCPC
#    make test-parts the same programs, each built in several parts (code in several banks)
#    make test-cc    test cc, the compiler that runs on the CPC, with its stages built on the PC
#    make test-cc-native   the same with cc itself running inside LinCPC (576K emulator)
#    make test-fm    fm, the file manager, put through its keys
#    make test-neofetch   neofetch on the console, into a file, in a window; and as cc builds it
#    make test-service    service: list, start, stop, restart, refusals; and as cc builds it
#    make test-cs    lcs, the C# compiler: programs through .NET 10 and through LinCPC must write the same
#    make test-hdb   HellenDB built with g++: its answers against SQLite's, its refusals, logins
#    make test-hdb-cpc   the same SQL scripts through HellenDB inside LinCPC (1MB emulator)
#    make test-snake the snake games, played through their keys (and snake.cpp as cc builds it)
#    make test-code  code, the editor for projects: its text, its keys, cc builds, rbuild and tools/rbuildd.py
#    make test-csc   csc, the C# compiler on the CPC: programs through .NET and through csc and cc must write the same
#    make test-where the maps beside programs: a program that fails (lcc, cc, lcs, csc) leads to its lines
#    make test-areas where private memory goes: a service of 32 pages still leaves 24 in one piece
#    make test-trace what a debugger gets from the kernel: ptrace, breakpoints (RST #30), registers, memory
#    make test-keep  a program's code kept in memory between its starts (lcc --keep, src/k2/keep.asm)
#    make test-cdb   the debugger: sessions of cdb on C++ (one part and three) and on C#
#    make test-gfx   a program takes the screen in Mode 1 and 0, draws, loses it and gets it back, gives it back
#    make test-crypto  X25519, SHA-256, ChaCha20, Poly1305, AES, GHASH: right, and how long they take
#    make test-sshd  the SSH server against OpenSSH (and Bitvise): on the PC; EMU1984=... also on LinCPC in 1984
#    make test-mcp   mcpd, the MCP server: the protocol, the pictures, keys and mouse; EMU1984=... also over the network
#    make test-autosave  init's automatic save, in 1984 (EMU1984=...)
#    make test-ramusr  the programs on the SD card or in RAM: ram, noram, in 1984 (EMU1984=...)
#    make test-cpkcache  cpk's downloads on the SD card, not in the saved system, in 1984 (EMU1984=...)
#    make test-ldcard  programs started from the SD card: as fast as from RAM, and the same, in 1984 (EMU1984=...)
#    make test-svboot  a large saved system read back at the boot: whole, and in time, in 1984 (EMU1984=...)
#    make test-kexec  the system upgraded by cpk: package base and kexec, in 1984 (EMU1984=...)
#    make test-romboot  LinCPC from its ROMs on a ROM board, and cpk out of the ROMs LCP1 to LCP3
#    make test-snd   the sound (notes on the AY's three channels, the bell) and the joystick as cursor keys
#    make test-manypkg  cpk and Apps with a list of 380 packages
#    make test-cpk the package manager: install, remove, upgrade, refusals, from a disc and a damaged one
#    make test-vrouves  Let's Go for Vrouves: installed from its disc, played through its keys, its high scores
#    make test-desk     the desktop: startx, a program's window, scrolling, leaving (576K)
#    make test-lang     other languages: the packs from their disc, UTF-8 on the screen, the layouts, the editors
#    make lang          the language packages on a disc of their own (dist/lincpc-lang.dsk)
#    make test-pccs     C# on the PC: the same program draws the same 16K under .NET 10 as on the CPC
#    make pc-vrouves    Let's Go for Vrouves on the PC (.NET 10, a window at twice the CPC's size)
#    make hellendb   HellenDB for this machine (build/hellendb)
#    make sdk        write sdk/include/lincpc.inc and lincpc.h from src/defs.asm
#    make rvm        boot in Retro Virtual Machine with M4 + SYMBiFACE II
#    make clean
#
#  Tools: rasm (assembler), iDSK (disc images). Override with RASM= / IDSK=.
# =============================================================================
RASM   ?= rasm
IDSK   ?= iDSK
PYTHON ?= python3

BUILD  := build
DIST   := dist
DSK    := $(DIST)/lincpc.dsk
SRC    := $(shell find src rootfs -type f)

# system images: name on disc, load address
IMAGES := LCLOW.BIN LCROOT.BIN LCK1.BIN LCK2.BIN LCU1.BIN LCU2.BIN

all: dsk rom src hdb games apps net code csc hwtest repo

# ---- 1. assemble --------------------------------------------------------------
# One RASM run assembles the kernel core, both kernel banks, both user banks
# and the seed root file system; SAVE directives in src/lincpc.asm write the
# images. tools/fixjr.py reruns RASM, widening JR to JP where RASM reports an
# out-of-range relative jump, until the build is clean.
$(BUILD)/LCLOW.BIN: $(SRC) tools/fixjr.py tools/kstamp.py $(BUILD)/CPKROM
	@mkdir -p $(BUILD)
	$(PYTHON) tools/fixjr.py
	$(RASM) src/lincpc.asm -o $(BUILD)/lincpc -s
	$(PYTHON) tools/kstamp.py $(BUILD)/lincpc.sym $(BUILD)/LCLOW.BIN

$(BUILD)/LCLOAD.BIN: src/loader.asm
	@mkdir -p $(BUILD)
	$(RASM) src/loader.asm -o $(BUILD)/loader

# ---- 1b. the SDK ----------------------------------------------------------------
# Programs that are loaded from files are built outside the system image:
# tools/lcc.py compiles C++ to assembler, tools/mklx.py assembles it with the
# library in sdk/lib into an LX executable. The kernel's numbers come from
# src/defs.asm. Four of them go on the disc: HELLO, FM, the file manager
# (sdk/examples/fm.cpp), NEOFETCH and SERVICE (neofetch.cpp, service.cpp).
SDKSRC := $(shell find sdk -type f) tools/lcc.py tools/mklx.py
sdk: sdk/include/lincpc.inc
sdk/include/lincpc.inc: src/defs.asm tools/mksdk.py
	$(PYTHON) tools/mksdk.py

$(BUILD)/HELLO: sdk/include/lincpc.inc $(SDKSRC)
	@mkdir -p $(BUILD)
	$(PYTHON) tools/lcc.py sdk/examples/hello.cpp -o $(BUILD)/HELLO

$(BUILD)/FM: sdk/include/lincpc.inc $(SDKSRC)
	@mkdir -p $(BUILD)
	$(PYTHON) tools/lcc.py sdk/examples/fm.cpp -o $(BUILD)/FM --pages 30

# cpk, the package manager (sdk/cpk/cpk.cpp, pkmanager.md): on the boot
# disc, from where root copies it to /usr/bin once; every other package comes
# through it.
$(BUILD)/cpk/crc.h: sdk/cpk/crc.asm tools/mkblob.py
	@mkdir -p $(BUILD)/cpk
	$(PYTHON) tools/mkblob.py sdk/cpk/crc.asm $@ crc
$(BUILD)/cpk/CPK: sdk/include/lincpc.inc $(SDKSRC) $(BUILD)/cpk/crc.h sdk/cpk/catalog.h
	@mkdir -p $(BUILD)/cpk
	$(PYTHON) tools/lcc.py sdk/cpk/cpk.cpp -o $(BUILD)/cpk/CPK -I $(BUILD)/cpk --pages 60 --small --lib-define LX_NOTRACE --lib-define LX_CMP1
# ram and noram (plan item 117): the installed programs in RAM or on the SD card; in cpk's package
$(BUILD)/cpk/RAM: sdk/include/lincpc.inc $(SDKSRC) sdk/cpk/ram.cpp
	@mkdir -p $(BUILD)/cpk
	$(PYTHON) tools/lcc.py sdk/cpk/ram.cpp -o $(BUILD)/cpk/RAM --pages 28
$(BUILD)/cpk/NORAM: sdk/include/lincpc.inc $(SDKSRC) sdk/cpk/ram.cpp sdk/cpk/noram.cpp
	@mkdir -p $(BUILD)/cpk
	$(PYTHON) tools/lcc.py sdk/cpk/noram.cpp -o $(BUILD)/cpk/NORAM --pages 28

$(BUILD)/NEOFETCH: sdk/include/lincpc.inc $(SDKSRC)
	@mkdir -p $(BUILD)
	$(PYTHON) tools/lcc.py sdk/examples/neofetch.cpp -o $(BUILD)/NEOFETCH

$(BUILD)/SERVICE: sdk/include/lincpc.inc $(SDKSRC)
	@mkdir -p $(BUILD)
	$(PYTHON) tools/lcc.py sdk/examples/service.cpp -o $(BUILD)/SERVICE

# more, a screen at a time (ps | more): on the boot disc, and the package more
# cpkrom, in the seed root file system as /etc/cpkrom: cpk out of the ROMs LCP1 to LCP3
# (LX_CMP1: the library's short memcmp, in the two programs of the base system that have it, this and KEXEC:
# they compare a few bytes, and the base stays as it is: plan item 213)
$(BUILD)/CPKROM: sdk/include/lincpc.inc $(SDKSRC) sdk/examples/cpkrom.cpp
	@mkdir -p $(BUILD)
	$(PYTHON) tools/lcc.py sdk/examples/cpkrom.cpp -o $(BUILD)/CPKROM --lib-define LX_CMP1
$(BUILD)/MORE: sdk/include/lincpc.inc $(SDKSRC) sdk/examples/more.cpp
	@mkdir -p $(BUILD)
	$(PYTHON) tools/lcc.py sdk/examples/more.cpp -o $(BUILD)/MORE

# editmd and editmdcs, a Markdown editor after V-OS's MARKDOWN, in C++ and in C# (plan item 68),
# and curl, Linux's curl over plain HTTP (plan item 70): their packages, on a disc of their own
# with their sources, and on the network
APPDSK  := $(DIST)/lincpc-apps.dsk
APPS    := $(BUILD)/EDITMD $(BUILD)/EDITMDCS $(BUILD)/CURL
$(BUILD)/CURL: sdk/include/lincpc.inc $(SDKSRC) sdk/examples/curl.cpp
	@mkdir -p $(BUILD)
	$(PYTHON) tools/lcc.py sdk/examples/curl.cpp -o $(BUILD)/CURL --pages 40
# find, sort, diff and man (plan item 230): the packages utils and man
UTILS := $(BUILD)/utils/FIND $(BUILD)/utils/SORT $(BUILD)/utils/DIFF $(BUILD)/utils/MAN $(BUILD)/utils/man.db
$(BUILD)/utils/FIND: sdk/utils/find.cpp sdk/utils/out.h sdk/include/lincpc.inc $(SDKSRC)
	@mkdir -p $(BUILD)/utils
	$(PYTHON) tools/lcc.py $< -o $@ --pages 20
$(BUILD)/utils/SORT: sdk/utils/sort.cpp sdk/utils/out.h sdk/include/lincpc.inc $(SDKSRC)
	@mkdir -p $(BUILD)/utils
	$(PYTHON) tools/lcc.py $< -o $@ --pages 68
$(BUILD)/utils/DIFF: sdk/utils/diff.cpp sdk/utils/out.h sdk/include/lincpc.inc $(SDKSRC)
	@mkdir -p $(BUILD)/utils
	$(PYTHON) tools/lcc.py $< -o $@ --pages 72
$(BUILD)/utils/MAN: sdk/man/man.cpp sdk/utils/out.h sdk/include/lincpc.inc $(SDKSRC)
	@mkdir -p $(BUILD)/utils
	$(PYTHON) tools/lcc.py $< -o $@ --pages 16
$(BUILD)/utils/BACKUP: sdk/utils/backup.cpp sdk/utils/out.h sdk/desk/crc.h $(BUILD)/desk/crcb.h sdk/include/lincpc.inc $(SDKSRC)
	@mkdir -p $(BUILD)/utils
	$(PYTHON) tools/lcc.py sdk/utils/backup.cpp -o $@ -I $(BUILD)/desk --pages 41
$(BUILD)/utils/man.db: sdk/man/pages.txt tools/mkman.py
	$(PYTHON) tools/mkman.py $@
# print (plan item 233): lpr, its queue, and Print on the desktop
PRINT := $(BUILD)/print/LPR $(BUILD)/print/LPJOB $(BUILD)/print/glyphs $(BUILD)/desk/DESKLP
$(BUILD)/print/glyphs: tools/mklpfont.py $(BUILD)/lang/greek.lp $(BUILD)/lang/latin1.lp $(BUILD)/lang/latin2.lp
	@mkdir -p $(BUILD)/print
	$(PYTHON) tools/mklpfont.py $@ $(BUILD)/lang/greek.lp $(BUILD)/lang/latin1.lp $(BUILD)/lang/latin2.lp
$(BUILD)/print/portb.h: sdk/print/port.asm tools/mkblob.py
	@mkdir -p $(BUILD)/print
	$(PYTHON) tools/mkblob.py sdk/print/port.asm $@ port gaps
$(BUILD)/print/LPR: sdk/include/lincpc.inc $(SDKSRC) sdk/print/lpr.cpp $(wildcard sdk/print/*.h) sdk/desk/util.h
	@mkdir -p $(BUILD)/print
	$(PYTHON) tools/lcc.py sdk/print/lpr.cpp -o $@ --pages 44
$(BUILD)/print/LPJOB: sdk/include/lincpc.inc $(SDKSRC) sdk/print/lpjob.cpp sdk/print/job.h $(BUILD)/print/portb.h
	$(PYTHON) tools/lcc.py sdk/print/lpjob.cpp -o $@ -I $(BUILD)/print --pages 10
$(BUILD)/desk/DESKLP: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/printwin.cpp sdk/print/conf.h sdk/desk/util.h sdk/desk/filedlg.h sdk/include/desk.h
	@mkdir -p $(BUILD)/print
	$(PYTHON) tools/lcc.py sdk/desk/printwin.cpp -o $@ --pages 18
# dsk (plan item 234): floppies into disc images and back
$(BUILD)/dsk/fdcb.h: sdk/dsk/fdc.asm tools/mkblob.py
	@mkdir -p $(BUILD)/dsk
	$(PYTHON) tools/mkblob.py sdk/dsk/fdc.asm $@ fdc gaps
$(BUILD)/dsk/DSK: sdk/include/lincpc.inc $(SDKSRC) sdk/dsk/dsk.cpp $(BUILD)/dsk/fdcb.h
	$(PYTHON) tools/lcc.py sdk/dsk/dsk.cpp -o $@ -I $(BUILD)/dsk --pages 52
$(BUILD)/desk/DESKDSK: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/discs.cpp sdk/desk/util.h sdk/desk/filedlg.h sdk/include/desk.h
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/discs.cpp -o $@ --pages 16
# webshare (plan item 229): files from the PC and to it, with the PC's browser
$(BUILD)/WEBSHARE: sdk/include/lincpc.inc $(SDKSRC) sdk/webshare/webshare.cpp sdk/webshare/serve.h
	@mkdir -p $(BUILD)
	$(PYTHON) tools/lcc.py sdk/webshare/webshare.cpp -o $(BUILD)/WEBSHARE --pages 24
# webscreen (plan item 235): the screen in the PC's browser
$(BUILD)/webscreen/scanb.h: sdk/webscreen/scan.asm tools/mkblob.py
	@mkdir -p $(BUILD)/webscreen
	$(PYTHON) tools/mkblob.py sdk/webscreen/scan.asm $@ scan
$(BUILD)/webscreen/WEBSCREEN: sdk/include/lincpc.inc $(SDKSRC) sdk/webscreen/webscreen.cpp sdk/webshare/serve.h sdk/mcp/screen.h sdk/mcp/look.h sdk/mcp/look.cpp $(BUILD)/webscreen/scanb.h
	$(PYTHON) tools/lcc.py sdk/webscreen/webscreen.cpp -o $@ -I $(BUILD)/webscreen --pages 24
$(BUILD)/EDITMD: sdk/include/lincpc.inc $(SDKSRC) sdk/examples/editmd.cpp
	@mkdir -p $(BUILD)
	$(PYTHON) tools/lcc.py sdk/examples/editmd.cpp -o $(BUILD)/EDITMD --pages 52
$(BUILD)/EDITMDCS: sdk/include/lincpc.inc $(SDKSRC) sdk/examples/editmd.cs tools/lcs.py $(wildcard tools/cs/*.py)
	@mkdir -p $(BUILD)
	$(PYTHON) tools/lcs.py sdk/examples/editmd.cs -o $(BUILD)/EDITMDCS --pages 72
# browse, a web browser for FrogFind (plan item 75), and mail (plan item 81): their packages, and
# browse's source, on a disc of their own (mail.cpp, 82K, does not fit beside them)
NETDSK  := $(DIST)/lincpc-net.dsk
NETAPPS := $(BUILD)/BROWSE $(BUILD)/MAIL $(BUILD)/IRC $(BUILD)/joe/JOE
# joe (plan item 184): Joe's Own Editor, on the text of `code` (sdk/code/text.cpp, screen.cpp)
$(BUILD)/joe/JOE: sdk/include/lincpc.inc $(SDKSRC) sdk/joe/joe.cpp $(wildcard sdk/code/*.cpp sdk/code/*.h)
	@mkdir -p $(BUILD)/joe
	$(PYTHON) tools/lcc.py sdk/joe/joe.cpp -o $(BUILD)/joe/JOE -I sdk/code --pages 40
# irc (plan item 181): a line at a time, so it is small: 8 pages hold its stack
$(BUILD)/IRC: sdk/include/lincpc.inc $(SDKSRC) sdk/examples/irc.cpp
	@mkdir -p $(BUILD)
	$(PYTHON) tools/lcc.py sdk/examples/irc.cpp -o $(BUILD)/IRC --pages 8
$(BUILD)/MAIL: sdk/include/lincpc.inc $(SDKSRC) sdk/examples/mail.cpp sdk/desk/people.h
	@mkdir -p $(BUILD)
	$(PYTHON) tools/lcc.py sdk/examples/mail.cpp -o $(BUILD)/MAIL --pages 80
$(BUILD)/BROWSE: sdk/include/lincpc.inc $(SDKSRC) sdk/examples/browse.cpp
	@mkdir -p $(BUILD)
	$(PYTHON) tools/lcc.py sdk/examples/browse.cpp -o $(BUILD)/BROWSE --pages 96
net: $(NETDSK)
$(NETDSK): $(NETAPPS) tools/mkrepo.py
	@mkdir -p $(DIST)
	$(PYTHON) tools/mkrepo.py --disc $(BUILD)/netdisc browse mail --raw sdk/examples/browse.cpp
	rm -f $(NETDSK)
	$(IDSK) $(NETDSK) -n
	for f in $(BUILD)/netdisc/*; do $(IDSK) $(NETDSK) -i $$f -t 2 >/dev/null || exit 1; done
	$(IDSK) $(NETDSK) -l
	$(PYTHON) -c "import sys; sys.path.insert(0, 'tools'); import cpctest; \
		sys.exit('$(NETDSK) is full' if cpctest.disc_free('$(NETDSK)')[0] < 0 else 0)"
apps: $(APPDSK)
$(APPDSK): $(APPS) tools/mkrepo.py
	@mkdir -p $(DIST)
	$(PYTHON) tools/mkrepo.py --disc $(BUILD)/appsdisc editmd editmdcs curl --raw sdk/examples/editmd.cpp \
		sdk/examples/curl.cpp           # (editmd.cs, 44K, does not fit beside them: it is in sdk/examples)
	rm -f $(APPDSK)
	$(IDSK) $(APPDSK) -n
	for f in $(BUILD)/appsdisc/*; do $(IDSK) $(APPDSK) -i $$f -t 2 >/dev/null || exit 1; done
	$(IDSK) $(APPDSK) -l
	$(PYTHON) -c "import sys; sys.path.insert(0, 'tools'); import cpctest; \
		sys.exit('$(APPDSK) is full' if cpctest.disc_free('$(APPDSK)')[0] < 0 else 0)"

# ---- 1c. cc: the C compiler that runs on the CPC ---------------------------------
# Its three stages (sdk/cc/cc0.c, cc1.c, cc2.c) are C that tools/lcc.py turns
# into the LX programs CC, CC1 and CC2. CC1, the parser, is larger than a bank:
# it is a program in two parts, and its data needs 52 pages of private memory. tools/mklib.py links the C library
# once into LIBC.LIB, which the last stage puts in front of every program (LIBCP.LIB: of every part of one
# that is larger than a bank).
# These and the compiler's own small headers are the package cc (tools/mkrepo.py),
# on the code disc beside the editor.
CCDISC := $(BUILD)/cc/disc
$(CCDISC)/CC: sdk/include/lincpc.inc $(SDKSRC) tools/mklib.py tools/cpmtext.py
	@mkdir -p $(CCDISC)
	@rm -f $(CCDISC)/CC
	$(PYTHON) tools/lcc.py sdk/cc/cc1.c -o $(CCDISC)/CC1 --pages 52
	$(PYTHON) tools/lcc.py sdk/cc/cc2.c -o $(CCDISC)/CC2 --pages 44
	$(PYTHON) tools/mklib.py -o $(CCDISC)/LIBC.LIB
	$(PYTHON) tools/mklib.py --parts -o $(CCDISC)/LIBCP.LIB
	$(PYTHON) tools/lcc.py sdk/cc/cc0.c -o $(CCDISC)/CC --pages 32

# ---- 2. Extended DSK ------------------------------------------------------------
# iDSK -n creates and formats a blank DATA format image; -i imports a file,
# -t 1 = binary with an AMSDOS header, -c = load address, -e = entry point.
dsk: $(DSK)
# LINCPC.BAS is a three line ASCII BASIC program (-t 0) that loads and calls
# the machine code loader, so RUN"LINCPC" keeps the disc ROM initialised.
$(DSK): $(BUILD)/LCLOW.BIN $(BUILD)/LCLOAD.BIN $(BUILD)/HELLO $(BUILD)/FM $(BUILD)/NEOFETCH $(BUILD)/SERVICE $(BUILD)/MORE $(BUILD)/cpk/CPK src/boot/LINCPC.BAS
	@mkdir -p $(DIST)
	rm -f $(DSK)
	$(IDSK) $(DSK) -n
	$(IDSK) $(DSK) -i src/boot/LINCPC.BAS -t 0
	$(IDSK) $(DSK) -i $(BUILD)/LCLOAD.BIN -t 1 -c 8000 -e 8000
	$(IDSK) $(DSK) -i $(BUILD)/LCLOW.BIN  -t 1 -c 4000
	$(IDSK) $(DSK) -i $(BUILD)/LCROOT.BIN -t 1 -c 8900
	$(IDSK) $(DSK) -i $(BUILD)/LCK1.BIN   -t 1 -c 4000
	$(IDSK) $(DSK) -i $(BUILD)/LCK2.BIN   -t 1 -c 4000
	$(IDSK) $(DSK) -i $(BUILD)/LCU1.BIN   -t 1 -c 4000
	$(IDSK) $(DSK) -i $(BUILD)/LCU2.BIN   -t 1 -c 4000
	$(IDSK) $(DSK) -i $(BUILD)/HELLO      -t 2
	$(IDSK) $(DSK) -i $(BUILD)/FM         -t 2
	$(IDSK) $(DSK) -i $(BUILD)/NEOFETCH   -t 2
	$(IDSK) $(DSK) -i $(BUILD)/SERVICE    -t 2
	$(IDSK) $(DSK) -i $(BUILD)/MORE       -t 2
	$(IDSK) $(DSK) -i $(BUILD)/cpk/CPK -t 2
	$(IDSK) $(DSK) -l

# ---- 2b. the extra discs: repositories for cpk ----------------------------------
# What does not fit on the boot disc comes as packages (tools/mkrepo.py,
# pkmanager.md): each extra disc holds INDEX, INDEX.SUM and its packages, and
# root installs from it with  cpk -s /media/fd0 install NAME.  "make repo"
# lays all of them out for a web server (dist/repo/0.9.0, tools/cpkd.py),
# which is what cpk fetches over the M4's network.
#
# The source disc: the package src (the sample programs, what cc on the CPC
# compiles, into /usr/src) and the same files as they are, to copy one.
# (editmd.cpp and curl.cpp are on the apps disc, browse.cpp on the net disc: this disc has no room for them)
SRCFILES := $(filter-out sdk/examples/editmd.cpp sdk/examples/curl.cpp sdk/examples/browse.cpp sdk/examples/mail.cpp sdk/examples/irc.cpp sdk/examples/play.cpp,$(wildcard sdk/examples/*.cpp)) $(wildcard sdk/examples/*.c) $(wildcard tests/cc/*.c)
SRCDSK   := $(DIST)/lincpc-src.dsk
src: $(SRCDSK)
$(SRCDSK): $(SRCFILES) tools/mkrepo.py
	@mkdir -p $(DIST)
	$(PYTHON) tools/mkrepo.py --disc $(BUILD)/srcdisc src --raw $(SRCFILES)
	rm -f $(SRCDSK)
	$(IDSK) $(SRCDSK) -n
	for f in $(BUILD)/srcdisc/*; do case $$f in *.map) continue;; esac; $(IDSK) $(SRCDSK) -i $$f -t 2 >/dev/null || exit 1; done
	$(IDSK) $(SRCDSK) -l

# ---- 2c. HellenDB ------------------------------------------------------------------
# The database (sdk/hellendb) is one source for two machines. tools/lcc.py
# makes the LinCPC program of it, five parts that just fit in one file of
# LinCPC (should it grow past 65535 bytes, a second file HELLENDB.1 comes
# along by itself). Its disc holds the packages hellendb (with an example
# to put to it, /usr/share/hellendb/shop.sql) and service, which it needs.
# "make hellendb" builds the same source with g++, for this machine.
HDBSRC  := $(wildcard sdk/hellendb/*)
HDBPROG := $(BUILD)/hdb/HELLENDB
HDBDSK  := $(DIST)/lincpc-hdb.dsk
HDBSQL  := tests/hdb/shop.sql
$(HDBPROG): sdk/include/lincpc.inc $(SDKSRC) $(HDBSRC)
	@mkdir -p $(BUILD)/hdb
	$(PYTHON) tools/lcc.py sdk/hellendb/hellendb.cpp -o $(HDBPROG) --pages 35
hdb: $(HDBDSK)
$(HDBDSK): $(HDBPROG) $(BUILD)/SERVICE $(HDBSQL) tools/mkrepo.py
	@mkdir -p $(DIST)
	$(PYTHON) tools/mkrepo.py --disc $(BUILD)/hdbdisc hellendb service
	rm -f $(HDBDSK)
	$(IDSK) $(HDBDSK) -n
	for f in $(BUILD)/hdbdisc/*; do case $$f in *.map) continue;; esac; $(IDSK) $(HDBDSK) -i $$f -t 2 >/dev/null || exit 1; done
	$(IDSK) $(HDBDSK) -l
hellendb: $(BUILD)/hellendb
$(BUILD)/hellendb: $(HDBSRC)
	@mkdir -p $(BUILD)
	g++ -std=c++11 -funsigned-char -O2 -Wall -o $(BUILD)/hellendb sdk/hellendb/hellendb.cpp

# ---- 2d. games ---------------------------------------------------------------------
# The snake game twice: sdk/examples/snake.cpp through tools/lcc.py and
# sdk/examples/snake.cs through tools/lcs.py. The boot disc has no room to
# spare (the system saves itself there where there is no SD card), so they
# have a disc of their own: the packages snake and snakecs, and the two
# sources, to read. The same for comet, a game in Mode 0 (gfx.h and
# LinCPC.Graphics): comet and cometcs. Its pictures are PNGs, made into C++
# and C# by tools/mksprite.py (make sprites; the results are in git too, so
# that the sources build without Pillow).
GAMEDSK := $(DIST)/lincpc-games.dsk
GAMES   := $(BUILD)/games/SNAKE $(BUILD)/games/SNAKECS $(BUILD)/games/COMET $(BUILD)/games/COMETCS $(BUILD)/games/VROUVES2
COMETPENS := 0,24,20,6,26,15,14,5
COMETSPR := sdk/examples/comet/items.h sdk/examples/comet/ship.h sdk/examples/comet/Items.cs sdk/examples/comet/Ship.cs
sprites: $(COMETSPR)
sdk/examples/comet/items.h: sdk/examples/comet/items.png tools/mksprite.py
	$(PYTHON) tools/mksprite.py $< --mode 0 --pens $(COMETPENS) --no-mask --frame 8x8 -o $@
sdk/examples/comet/Items.cs: sdk/examples/comet/items.png tools/mksprite.py
	$(PYTHON) tools/mksprite.py $< --mode 0 --pens $(COMETPENS) --no-mask --frame 8x8 --cs --name Items -o $@
sdk/examples/comet/ship.h: sdk/examples/comet/ship.png tools/mksprite.py
	$(PYTHON) tools/mksprite.py $< --mode 0 --pens $(COMETPENS) --no-mask -o $@
sdk/examples/comet/Ship.cs: sdk/examples/comet/ship.png tools/mksprite.py
	$(PYTHON) tools/mksprite.py $< --mode 0 --pens $(COMETPENS) --no-mask --cs --name Ship -o $@
$(BUILD)/games/COMET: sdk/include/lincpc.inc $(SDKSRC) $(COMETSPR)
	@mkdir -p $(BUILD)/games
	$(PYTHON) tools/lcc.py sdk/examples/comet.cpp -o $(BUILD)/games/COMET --pages 8
$(BUILD)/games/COMETCS: sdk/include/lincpc.inc $(SDKSRC) $(COMETSPR) tools/lcs.py $(wildcard tools/cs/*.py)
	@mkdir -p $(BUILD)/games
	$(PYTHON) tools/lcs.py sdk/examples/comet.cs sdk/examples/comet/Items.cs sdk/examples/comet/Ship.cs -o $(BUILD)/games/COMETCS
$(BUILD)/games/SNAKE: sdk/include/lincpc.inc $(SDKSRC)
	@mkdir -p $(BUILD)/games
	$(PYTHON) tools/lcc.py sdk/examples/snake.cpp -o $(BUILD)/games/SNAKE --pages 8
$(BUILD)/games/SNAKECS: sdk/include/lincpc.inc $(SDKSRC) tools/lcs.py $(wildcard tools/cs/*.py)
	@mkdir -p $(BUILD)/games
	$(PYTHON) tools/lcs.py sdk/examples/snake.cs -o $(BUILD)/games/SNAKECS
games: $(GAMEDSK)
$(GAMEDSK): $(GAMES) tools/mkrepo.py
	@mkdir -p $(DIST)
	$(PYTHON) tools/mkrepo.py --disc $(BUILD)/gamesdisc snake snakecs comet cometcs vrouves2 --raw sdk/examples/snake.cpp \
		sdk/examples/snake.cs sdk/examples/comet.cpp sdk/examples/comet.cs $(COMETSPR)
	rm -f $(GAMEDSK)
	$(IDSK) $(GAMEDSK) -n
	for f in $(BUILD)/gamesdisc/*; do case $$f in *.map) continue;; esac; $(IDSK) $(GAMEDSK) -i $$f -t 2 >/dev/null || exit 1; done
	$(IDSK) $(GAMEDSK) -l

# Three games more, and cpcrun, which leaves LinCPC for the CPC's own software (plan item 224): sdk/games,
# sdk/cpcrun. A second games disc has them. (The rooms of boxes: sdk/games/boxes/make.py, five minutes; in git.)
GAME2DSK := $(DIST)/lincpc-games2.dsk
GAMES2   := $(BUILD)/games/BLOCKS $(BUILD)/games/BRICKS $(BUILD)/games/BOXES $(BUILD)/games/BOXEDIT $(BUILD)/cpcrun/CPCRUN
sprites: sdk/games/boxes/tiles.h
sdk/games/boxes/tiles.h: sdk/games/boxes/tiles.png tools/mksprite.py
	$(PYTHON) tools/mksprite.py $< --mode 0 --pens 0,2,14,15,24,6,26,16,18,3 --no-mask --frame 8x16 -o $@
$(BUILD)/games/BLOCKS: sdk/include/lincpc.inc $(SDKSRC) sdk/games/blocks.cpp sdk/games/play.h
	@mkdir -p $(BUILD)/games
	$(PYTHON) tools/lcc.py sdk/games/blocks.cpp -o $@ --pages 9
$(BUILD)/games/BRICKS: sdk/include/lincpc.inc $(SDKSRC) sdk/games/bricks.cpp sdk/games/play.h
	@mkdir -p $(BUILD)/games
	$(PYTHON) tools/lcc.py sdk/games/bricks.cpp -o $@ --pages 9
$(BUILD)/games/BOXES: sdk/include/lincpc.inc $(SDKSRC) sdk/games/boxes.cpp sdk/games/play.h sdk/games/boxes/board.h sdk/games/boxes/tiles.h sdk/games/boxes/rooms.h
	@mkdir -p $(BUILD)/games
	$(PYTHON) tools/lcc.py sdk/games/boxes.cpp -o $@ --pages 11 --small
# its rooms made on the Amstrad (plan item 239)
$(BUILD)/games/BOXEDIT: sdk/include/lincpc.inc $(SDKSRC) sdk/games/boxedit.cpp sdk/games/play.h sdk/games/boxes/board.h sdk/games/boxes/tiles.h
	@mkdir -p $(BUILD)/games
	$(PYTHON) tools/lcc.py sdk/games/boxedit.cpp -o $@ --pages 17
$(BUILD)/cpcrun/go.h: sdk/cpcrun/go.asm tools/mkblob.py
	@mkdir -p $(BUILD)/cpcrun
	$(PYTHON) tools/mkblob.py sdk/cpcrun/go.asm $@ go
$(BUILD)/cpcrun/CPCRUN: sdk/include/lincpc.inc $(SDKSRC) sdk/cpcrun/cpcrun.cpp $(BUILD)/cpcrun/go.h
	$(PYTHON) tools/lcc.py sdk/cpcrun/cpcrun.cpp -o $@ -I $(BUILD)/cpcrun --pages 16
# hwtest, does LinCPC do on a real CPC what it does in the emulators (plan item 227, docs/HWTEST.md): a package,
# and a disc that starts it by itself, with the system's own images but for two (tools/mkhwdisc.py)
HWDSK   := $(DIST)/lincpc-test.dsk
HWNAMES := HWTEST HWINFO HWMEM HWCLOCK HWCARD HWFLOPPY HWNET HWSCREEN HWSOUND HWKEYS HWMOUSE HWSAVE HWBACK
HWPROGS := $(addprefix $(BUILD)/hwtest/,$(HWNAMES))
hwtest: $(HWDSK)
$(HWPROGS): sdk/include/lincpc.inc $(SDKSRC) $(wildcard sdk/hwtest/*)
	@mkdir -p $(BUILD)/hwtest
	$(PYTHON) tools/lcc.py sdk/hwtest/$(shell echo $(@F) | tr A-Z a-z).cpp -o $@ --pages $(if $(filter HWMEM,$(@F)),46,$(if $(filter HWCARD HWSAVE HWBACK,$(@F)),20,10)) --small
$(HWDSK): $(HWPROGS) $(BUILD)/LCLOW.BIN $(BUILD)/LCLOAD.BIN tools/mkhwdisc.py src/boot/LINCPC.BAS
	@mkdir -p $(DIST) $(DIST)/hwtest
	$(PYTHON) tools/mkhwdisc.py $(BUILD) $(BUILD)/hwtest/disc
	rm -f $@
	$(IDSK) $@ -n
	$(IDSK) $@ -i src/boot/LINCPC.BAS -t 0
	$(IDSK) $@ -i $(BUILD)/LCLOAD.BIN -t 1 -c 8000 -e 8000
	$(IDSK) $@ -i $(BUILD)/LCLOW.BIN  -t 1 -c 4000
	$(IDSK) $@ -i $(BUILD)/hwtest/disc/LCROOT.BIN -t 1 -c 8900
	$(IDSK) $@ -i $(BUILD)/LCK1.BIN   -t 1 -c 4000
	$(IDSK) $@ -i $(BUILD)/hwtest/disc/LCK2.BIN -t 1 -c 4000
	$(IDSK) $@ -i $(BUILD)/LCU1.BIN   -t 1 -c 4000
	$(IDSK) $@ -i $(BUILD)/LCU2.BIN   -t 1 -c 4000
	for f in $(HWPROGS); do $(IDSK) $@ -i $$f -t 2 >/dev/null || exit 1; done
	$(IDSK) $@ -l
	cp $(HWPROGS) $(DIST)/hwtest/
# Community, the site of LinCPC from the console and from the desktop, and what the site gives away
# (plan item 209, docs/COMMUNITY.md; the site itself: web/README.md)
COMMUNITY := $(BUILD)/community/COMMUNIT $(BUILD)/community/DESKCOMM
community: $(COMMUNITY)
$(COMMUNITY): sdk/include/lincpc.inc $(SDKSRC) $(wildcard sdk/community/*) $(BUILD)/desk/crcb.h sdk/crypto/sha256.h \
              sdk/desk/crc.h sdk/desk/util.h sdk/desk/filedlg.h sdk/desk/opener.h
$(BUILD)/community/COMMUNIT:
	@mkdir -p $(BUILD)/community
	$(PYTHON) tools/lcc.py sdk/community/community.cpp -o $@ -I $(BUILD)/desk --pages 36
$(BUILD)/community/DESKCOMM:
	@mkdir -p $(BUILD)/community
	$(PYTHON) tools/lcc.py sdk/community/deskcomm.cpp -o $@ -I $(BUILD)/desk --pages 41
site: all
	$(PYTHON) tools/mksite.py $(DIST)/site
games: $(GAME2DSK)
$(GAME2DSK): $(GAMES2) $(wildcard sdk/games/*.app) tools/mkrepo.py
	@mkdir -p $(DIST)
	$(PYTHON) tools/mkrepo.py --disc $(BUILD)/games2disc blocks bricks boxes cpcrun --raw sdk/games/blocks.cpp \
		sdk/games/bricks.cpp sdk/games/boxes.cpp sdk/games/play.h
	rm -f $@
	$(IDSK) $@ -n
	for f in $(BUILD)/games2disc/*; do case $$f in *.map) continue;; esac; $(IDSK) $@ -i $$f -t 2 >/dev/null || exit 1; done
	$(IDSK) $@ -l

# Let's Go for Vrouves, the user's tower defence for the CPC (VrouvesCPC) in C# (plan item 47):
# sdk/vrouves, its data made from VrouvesCPC by tools/vrouves.py (in git: it builds without
# VrouvesCPC). The program and its 87K of data fill a disc of their own: the package vrouves.
VRSRC   := sdk/vrouves/Vrouves.cs sdk/vrouves/Game.cs sdk/vrouves/Draw.cs sdk/vrouves/Title.cs sdk/vrouves/Gen.cs
VRDSK   := $(DIST)/lincpc-vrouves.dsk
$(BUILD)/games/VROUVES: sdk/include/lincpc.inc $(SDKSRC) $(VRSRC) tools/lcs.py $(wildcard tools/cs/*.py)
	@mkdir -p $(BUILD)/games
	$(PYTHON) tools/lcs.py $(VRSRC) -o $(BUILD)/games/VROUVES --pages 96 --fast
$(VRDSK): $(BUILD)/games/VROUVES $(wildcard sdk/vrouves/data/*.DAT) tools/mkrepo.py
	@mkdir -p $(DIST)
	$(PYTHON) tools/mkrepo.py --disc $(BUILD)/vrouvesdisc vrouves
	rm -f $(VRDSK)
	$(IDSK) $(VRDSK) -n
	for f in $(BUILD)/vrouvesdisc/*; do $(IDSK) $(VRDSK) -i $$f -t 2 >/dev/null || exit 1; done
	$(IDSK) $(VRDSK) -l
games: $(VRDSK)

# The same game in C++ (plan item 66): sdk/vrouves2, on the games disc (the package vrouves2, which
# takes its data from the package vrouves). gen.h: the numbers of Gen.cs as #defines.
$(BUILD)/vrouves2/gen.h: sdk/vrouves/Gen.cs tools/gen2h.py
	@mkdir -p $(BUILD)/vrouves2
	$(PYTHON) tools/gen2h.py sdk/vrouves/Gen.cs -o $@
$(BUILD)/games/VROUVES2: sdk/include/lincpc.inc $(SDKSRC) sdk/vrouves2/vrouves2.cpp $(BUILD)/vrouves2/gen.h
	@mkdir -p $(BUILD)/games
	$(PYTHON) tools/lcc.py sdk/vrouves2/vrouves2.cpp -I $(BUILD)/vrouves2 -o $@ --pages 80

# The editor for projects: code (sdk/code/code.cpp and the files it takes in),
# codemk, which runs a build for it, rbuild, which has a project built on
# the PC (tools/rbuildd.py), where, which turns the "at" line of a program
# that failed into its functions and lines (PROG.map), and cdb, the debugger
# (the editor's Debug runs a program under it): the package code. Its disc
# holds it and the package cc, the compiler it builds with.
CODEDSK := $(DIST)/lincpc-code.dsk
CODESRC := $(wildcard sdk/code/*)
CODEPRG := $(BUILD)/code/CODE $(BUILD)/code/CODEMK $(BUILD)/code/RBUILD $(BUILD)/code/WHERE $(BUILD)/code/CDB
$(BUILD)/code/CODE: sdk/include/lincpc.inc $(SDKSRC) $(CODESRC)
	@mkdir -p $(BUILD)/code
	$(PYTHON) tools/lcc.py sdk/code/code.cpp -o $(BUILD)/code/CODE --pages 32
$(BUILD)/code/CODEMK: sdk/include/lincpc.inc $(SDKSRC) sdk/code/codemk.cpp
	@mkdir -p $(BUILD)/code
	$(PYTHON) tools/lcc.py sdk/code/codemk.cpp -o $(BUILD)/code/CODEMK
$(BUILD)/code/WHERE: sdk/include/lincpc.inc $(SDKSRC) sdk/code/where.cpp
	@mkdir -p $(BUILD)/code
	$(PYTHON) tools/lcc.py sdk/code/where.cpp -o $(BUILD)/code/WHERE
$(BUILD)/code/CDB: sdk/include/lincpc.inc $(SDKSRC) sdk/code/cdb.cpp
	@mkdir -p $(BUILD)/code
	$(PYTHON) tools/lcc.py sdk/code/cdb.cpp -o $(BUILD)/code/CDB --pages 24
$(BUILD)/code/RBUILD: sdk/include/lincpc.inc $(SDKSRC) sdk/code/rbuild.cpp
	@mkdir -p $(BUILD)/code
	$(PYTHON) tools/lcc.py sdk/code/rbuild.cpp -o $(BUILD)/code/RBUILD --pages 8
code: $(CODEDSK)
$(CODEDSK): $(CODEPRG) $(CCDISC)/CC tools/mkrepo.py
	@mkdir -p $(DIST)
	$(PYTHON) tools/mkrepo.py --disc $(BUILD)/codedisc cc code
	rm -f $(CODEDSK)
	$(IDSK) $(CODEDSK) -n
	for f in $(BUILD)/codedisc/*; do case $$f in *.map) continue;; esac; $(IDSK) $(CODEDSK) -i $$f -t 2 >/dev/null || exit 1; done
	$(IDSK) $(CODEDSK) -l

# csc, the C# compiler that runs in LinCPC (sdk/csc/csc.cpp and the files it
# takes in): it translates C# into the C++ of cc and hands it to cc. With its
# runtime, which goes to /usr/lib/csc.rt: the package csc, on a disc of its
# own. It needs cc, from the code disc.
CSCDSK := $(DIST)/lincpc-csc.dsk
CSCSRC := $(wildcard sdk/csc/*)
$(BUILD)/csc/CSC: sdk/include/lincpc.inc $(SDKSRC) $(CSCSRC)
	@mkdir -p $(BUILD)/csc
	$(PYTHON) tools/lcc.py sdk/csc/csc.cpp -o $(BUILD)/csc/CSC --pages 48 --small
$(BUILD)/csc/csc.rt: sdk/csc/csrt.c tools/mkcscrt.py
	@mkdir -p $(BUILD)/csc
	$(PYTHON) tools/mkcscrt.py sdk/csc/csrt.c -o $(BUILD)/csc/csc.rt
csc: $(CSCDSK)
$(CSCDSK): $(BUILD)/csc/CSC $(BUILD)/csc/csc.rt tools/mkrepo.py
	@mkdir -p $(DIST)
	$(PYTHON) tools/mkrepo.py --disc $(BUILD)/cscdisc csc
	rm -f $(CSCDSK)
	$(IDSK) $(CSCDSK) -n
	for f in $(BUILD)/cscdisc/*; do case $$f in *.map) continue;; esac; $(IDSK) $(CSCDSK) -i $$f -t 2 >/dev/null || exit 1; done
	$(IDSK) $(CSCDSK) -l

# Every package, for a web server: what cpk fetches. Copy dist/repo to the
# site (lincpc.revive8bit.com/repo/0.9.0), or serve it from this PC with
# tools/cpkd.py.
# ---- other languages in the console (plan item 48) -------------------------------
# tools/mkfont.py makes a pack per language from WOFF2 fonts (fonts/, Press Start 2P), the
# kernel's language module is src/lang/kmod.asm (tools/mklgmod.py: built twice, relocatable),
# and lang (sdk/lang) loads them: the packages lang, lang-el, lang-we, lang-ce, on a disc too.
LANGDSK := $(DIST)/lincpc-lang.dsk
LANGPK  := $(BUILD)/lang/greek.lp $(BUILD)/lang/latin1.lp $(BUILD)/lang/latin2.lp
$(BUILD)/lang/%.lp: tools/mkfont.py $(wildcard fonts/press-start-2p/*.woff2)
	@mkdir -p $(BUILD)/lang
	$(PYTHON) tools/mkfont.py $* -o $@
$(BUILD)/lang/kmod.bin: $(BUILD)/LCLOW.BIN src/lang/kmod.asm tools/mklgmod.py
	$(PYTHON) tools/mklgmod.py
$(BUILD)/lang/LANG: sdk/include/lincpc.inc $(SDKSRC)
	@mkdir -p $(BUILD)/lang
	$(PYTHON) tools/lcc.py sdk/lang/lang.cpp -o $(BUILD)/lang/LANG --pages 40
$(LANGDSK): $(BUILD)/lang/LANG $(BUILD)/lang/kmod.bin $(LANGPK) tools/mkrepo.py
	$(PYTHON) tools/mkrepo.py --disc $(BUILD)/langdisc lang lang-el lang-we lang-ce
	rm -f $(LANGDSK)
	$(IDSK) $(LANGDSK) -n
	for f in $(BUILD)/langdisc/*; do $(IDSK) $(LANGDSK) -i $$f -t 2 >/dev/null || exit 1; done
	$(IDSK) $(LANGDSK) -l
lang: $(LANGDSK)

# ---- the desktop (plan item 87, desktop.md) --------------------------------------
# startx and desk, the display server: Mode 1, windows that programs describe through desk.h
# (sdk/include), the picture of the whole desktop kept in banks; the kernel's desktop module
# (src/desk/kmod.asm, built like the language module); pic.asm, desk's copying routines, and the
# 4x8 font come in as headers. The package desk; desk -k (at boot, /etc/rc) loads the module.
DESKPRG := $(BUILD)/desk/DESK $(BUILD)/desk/STARTX $(BUILD)/desk/DESKLOGIN $(BUILD)/desk/DESKHI $(BUILD)/desk/DESKABT \
           $(BUILD)/desk/DESKSET $(BUILD)/desk/DESKTSK $(BUILD)/desk/DESKTERM $(BUILD)/desk/DESKNOTE \
           $(BUILD)/desk/DESKFILE $(BUILD)/desk/DESKOPEN $(BUILD)/desk/DESKHICS $(BUILD)/desk/DESKAPPS $(BUILD)/desk/kmod.bin
$(BUILD)/desk/kmod.bin: $(BUILD)/LCLOW.BIN src/desk/kmod.asm tools/mklgmod.py
	$(PYTHON) tools/mklgmod.py desk
$(BUILD)/desk/pic.h: sdk/desk/pic.asm tools/mkblob.py
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/mkblob.py sdk/desk/pic.asm $@ pic gaps
$(BUILD)/desk/icons.h: tools/mkicons.py
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/mkicons.py $@
$(BUILD)/desk/font8.h: tools/mkfont8.py tools/mkfont4.py
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/mkfont8.py $@
$(BUILD)/desk/font4.h: tools/mkfont4.py
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/mkfont4.py $@
$(BUILD)/desk/DESK: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/desk.cpp $(BUILD)/desk/pic.h $(BUILD)/desk/font4.h \
                   $(BUILD)/desk/font8.h \
                   $(BUILD)/desk/icons.h
	$(PYTHON) tools/lcc.py sdk/desk/desk.cpp -o $@ -I $(BUILD)/desk --pages 86 --file-max 65408
$(BUILD)/desk/DESKLOGIN: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/desklogin.cpp sdk/desk/pwcheck.h
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/desklogin.cpp -o $@ --pages 20
$(BUILD)/desk/STARTX: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/startx.cpp
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/startx.cpp -o $@
$(BUILD)/desk/DESKHI: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/hello.cpp sdk/include/desk.h
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/hello.cpp -o $@ --pages 8
$(BUILD)/desk/DESKABT: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/about.cpp sdk/desk/util.h sdk/include/desk.h
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/about.cpp -o $@ --pages 10
$(BUILD)/desk/DESKSET: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/settings.cpp sdk/desk/util.h sdk/include/desk.h sdk/desk/jingle.h
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/settings.cpp -o $@ --pages 10
$(BUILD)/desk/DESKTSK: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/tasks.cpp sdk/desk/util.h sdk/include/desk.h
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/tasks.cpp -o $@ --pages 10
$(BUILD)/desk/DESKTERM: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/term.cpp sdk/include/desk.h
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/term.cpp -o $@ --pages 16
$(BUILD)/desk/DESKNOTE: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/notepad.cpp sdk/desk/edit.h sdk/desk/filedlg.h sdk/desk/util.h sdk/include/desk.h
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/notepad.cpp -o $@ --pages 29
# Markdown (plan item 95): the package markdown
$(BUILD)/desk/DESKMD: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/markdown.cpp sdk/desk/edit.h sdk/desk/filedlg.h sdk/desk/util.h sdk/include/desk.h
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/markdown.cpp -o $@ --pages 29
# Spreadsheet (plan item 96): the package spreadsheet, deskcalc and xlsx
$(BUILD)/desk/DESKCALC: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/calc.cpp sdk/desk/chart.h sdk/desk/pix.h sdk/desk/filedlg.h \
                        $(BUILD)/desk/pixr.h $(BUILD)/desk/chartfont.h sdk/include/desk.h sdk/include/deskdraw.h
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/calc.cpp -o $@ -I $(BUILD)/desk --pages 41 --small
$(BUILD)/desk/chartfont.h: tools/mkfont4.py
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/mkfont4.py $@ chart
$(BUILD)/desk/XLSX: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/xlsx.cpp sdk/desk/ooxml.h sdk/desk/unzip.h
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/xlsx.cpp -o $@ --pages 44
# Document (plan item 97): the package document, deskdoc (Markdown's editor on a .docx) and docx
$(BUILD)/desk/DESKDOC: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/docedit.cpp sdk/desk/markdown.cpp sdk/desk/edit.h sdk/desk/filedlg.h sdk/desk/util.h sdk/include/desk.h
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/docedit.cpp -o $@ --pages 29
$(BUILD)/desk/DOCX: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/docx.cpp sdk/desk/ooxml.h sdk/desk/unzip.h
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/docx.cpp -o $@ --pages 40
# Mail (plan item 98): the package deskmail, a window over mail
$(BUILD)/desk/DESKMAIL: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/mailwin.cpp sdk/desk/people.h sdk/desk/edit.h sdk/desk/filedlg.h sdk/desk/util.h sdk/include/desk.h
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/mailwin.cpp -o $@ --pages 35
# Web (plan item 99): the package deskweb, a browser for FrogFind
$(BUILD)/desk/DESKWEB: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/web.cpp sdk/include/desk.h
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/web.cpp -o $@ --pages 32
# webpass (plan items 228, 253): Web's pass of the bridge, the program on a PC, and the pictures that come from there
$(BUILD)/desk/WEBPASS: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/webpass.cpp sdk/bridge/bridge.h sdk/desk/util.h sdk/include/http.h
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/webpass.cpp -o $@ --pages 20
# bridge (plan item 253): which PC that is, kept in /etc/bridge
$(BUILD)/BRIDGE: sdk/include/lincpc.inc $(SDKSRC) sdk/bridge/bridge.cpp sdk/bridge/brask.h sdk/bridge/bridge.h sdk/desk/util.h sdk/include/http.h
	@mkdir -p $(BUILD)
	$(PYTHON) tools/lcc.py sdk/bridge/bridge.cpp -o $@ --pages 20
# pc (plan item 254): the folder of the PC, by the bridge
$(BUILD)/PC: sdk/include/lincpc.inc $(SDKSRC) sdk/bridge/pc.cpp sdk/bridge/pcfile.h sdk/bridge/brask.h sdk/bridge/bridge.h sdk/include/http.h
	@mkdir -p $(BUILD)
	$(PYTHON) tools/lcc.py sdk/bridge/pc.cpp -o $@ --pages 60
# ssh, ask, davsync, pcscreen (plan items 255 to 258): other machines, a model, a calendar server and the PC's screen, by the bridge
$(BUILD)/SSH: sdk/include/lincpc.inc $(SDKSRC) sdk/bridge/ssh.cpp sdk/bridge/brask.h sdk/bridge/bridge.h sdk/desk/util.h sdk/include/http.h
	@mkdir -p $(BUILD)
	$(PYTHON) tools/lcc.py sdk/bridge/ssh.cpp -o $@ --pages 24
$(BUILD)/ASK: sdk/include/lincpc.inc $(SDKSRC) sdk/bridge/ask.cpp sdk/bridge/asker.h sdk/bridge/brask.h sdk/bridge/bridge.h sdk/desk/util.h sdk/include/http.h
	@mkdir -p $(BUILD)
	$(PYTHON) tools/lcc.py sdk/bridge/ask.cpp -o $@ --pages 24
$(BUILD)/DAVSYNC: sdk/include/lincpc.inc $(SDKSRC) sdk/bridge/davsync.cpp sdk/bridge/brask.h sdk/bridge/bridge.h sdk/desk/util.h sdk/include/http.h
	@mkdir -p $(BUILD)
	$(PYTHON) tools/lcc.py sdk/bridge/davsync.cpp -o $@ --pages 24
$(BUILD)/PCSCREEN: sdk/include/lincpc.inc $(SDKSRC) sdk/bridge/pcscreen.cpp sdk/include/gfx.h sdk/bridge/brask.h sdk/bridge/bridge.h sdk/desk/util.h sdk/include/http.h
	@mkdir -p $(BUILD)
	$(PYTHON) tools/lcc.py sdk/bridge/pcscreen.cpp -o $@ --pages 24
# the BBS, the service that answers for it, and telnet, which calls others (plan item 259)
BBSHDR := sdk/bbs/line.h sdk/bbs/xmodem.h sdk/bbs/conf.h sdk/bbs/store.h sdk/desk/pwcheck.h
$(BUILD)/BBS: sdk/include/lincpc.inc $(SDKSRC) sdk/bbs/bbs.cpp $(BBSHDR)
	@mkdir -p $(BUILD)
	$(PYTHON) tools/lcc.py sdk/bbs/bbs.cpp -o $@ --pages 38
$(BUILD)/BBSDOOR: sdk/include/lincpc.inc $(SDKSRC) sdk/bbs/bbsdoor.cpp sdk/bbs/line.h
	@mkdir -p $(BUILD)
	$(PYTHON) tools/lcc.py sdk/bbs/bbsdoor.cpp -o $@ --pages 16
$(BUILD)/BBSD: sdk/include/lincpc.inc $(SDKSRC) sdk/bbs/bbsd.cpp sdk/bbs/conf.h sdk/desk/pwcheck.h
	@mkdir -p $(BUILD)
	$(PYTHON) tools/lcc.py sdk/bbs/bbsd.cpp -o $@ --pages 18
$(BUILD)/TELNET: sdk/include/lincpc.inc $(SDKSRC) sdk/bbs/telnet.cpp sdk/bbs/xmodem.h sdk/desk/util.h
	@mkdir -p $(BUILD)
	$(PYTHON) tools/lcc.py sdk/bbs/telnet.cpp -o $@ --pages 24
# gifpic (plan item 169): a GIF's picture in the desktop's four pens; Web runs it for a page's images
# (76 pages: the 16K of LZW's tables. A program's area may lie over any but that of the one that starts it,
# and Web's 32 pages lie where the free pages were: started from a shell with the desktop running, 80 pages
# were left beside it; so the tables a picture in colour wants more are in gifpic's image, not on its heap)
$(BUILD)/desk/GIFPIC: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/gifpic.cpp sdk/include/gif.h
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/gifpic.cpp -o $@ --pages 76
# Paint (plan item 199): the package deskpaint; paint.asm, its routines that draw in the picture's bank
$(BUILD)/desk/paintb.h: sdk/desk/paint.asm tools/mkblob.py
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/mkblob.py sdk/desk/paint.asm $@ paint gaps
$(BUILD)/desk/pixb.h: sdk/desk/paint.asm tools/mkblob.py
	mkdir -p $(BUILD)/desk
	$(PYTHON) tools/mkblob.py sdk/desk/paint.asm $@ paint gaps -DPIXONLY=1 -DBITS=1
$(BUILD)/desk/pixm.h: sdk/desk/paint.asm tools/mkblob.py
	mkdir -p $(BUILD)/desk
	$(PYTHON) tools/mkblob.py sdk/desk/paint.asm $@ paint gaps -DPIXONLY=1 -DMAN=1
$(BUILD)/desk/pixr.h: sdk/desk/paint.asm tools/mkblob.py
	mkdir -p $(BUILD)/desk
	$(PYTHON) tools/mkblob.py sdk/desk/paint.asm $@ paint gaps -DPIXONLY=1
$(BUILD)/desk/chessb.h: sdk/desk/chess.asm tools/mkblob.py
	mkdir -p $(BUILD)/desk
	$(PYTHON) tools/mkblob.py sdk/desk/chess.asm $@ chess gaps align
$(BUILD)/desk/men.h: tools/mkmen.py
	mkdir -p $(BUILD)/desk
	$(PYTHON) tools/mkmen.py $@
$(BUILD)/desk/DESKPNT: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/paint.cpp $(BUILD)/desk/paintb.h sdk/desk/util.h \
                       sdk/desk/scr.h sdk/desk/filedlg.h sdk/include/desk.h sdk/include/deskdraw.h
	$(PYTHON) tools/lcc.py sdk/desk/paint.cpp -o $@ -I $(BUILD)/desk --pages 38
# Music (plan item 201): the package music, a tracker for the AY and its player; the songs in sdk/music
$(BUILD)/desk/DESKMUS: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/music.cpp sdk/include/music.h sdk/include/snd.h sdk/desk/util.h \
                       sdk/desk/filedlg.h sdk/include/desk.h
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/music.cpp -o $@ --pages 41
# .ym files and .pt3 modules (plan item 238): play gives them to playay; the desktop's Player has play play them
$(BUILD)/desk/DESKPLR: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/player.cpp sdk/desk/util.h sdk/desk/filedlg.h sdk/include/desk.h
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/player.cpp -o $@ --pages 16
$(BUILD)/play/chipb.h: sdk/play/chip.asm sdk/play/lzhcore.asm sdk/play/pt3tick.asm sdk/play/spread.asm tools/mkblob.py
	@mkdir -p $(BUILD)/play
	$(PYTHON) tools/mkblob.py sdk/play/lzhcore.asm $(BUILD)/play/lzhcb.h lzhc
	$(PYTHON) tools/mkblob.py sdk/play/pt3tick.asm $(BUILD)/play/p3tb.h p3t
	$(PYTHON) tools/mkblob.py sdk/play/spread.asm $(BUILD)/play/sprb.h spr
	$(PYTHON) tools/mkblob.py sdk/play/chip.asm $@ chip
$(BUILD)/play/PLAYAY: sdk/include/lincpc.inc $(SDKSRC) $(wildcard sdk/play/*) $(BUILD)/play/chipb.h
	$(PYTHON) tools/lcc.py sdk/play/playay.cpp -o $@ -I $(BUILD)/play --pages 13
$(BUILD)/play/YMOPEN: sdk/include/lincpc.inc $(SDKSRC) $(wildcard sdk/play/*) $(BUILD)/play/chipb.h
	$(PYTHON) tools/lcc.py sdk/play/ymopen.cpp -o $@ -I $(BUILD)/play --pages 54
$(BUILD)/PLAY: sdk/include/lincpc.inc $(SDKSRC) sdk/examples/play.cpp sdk/include/music.h sdk/include/snd.h
	$(PYTHON) tools/lcc.py sdk/examples/play.cpp -o $@ --pages 32
$(BUILD)/%.mus: sdk/music/%.txt tools/mkmus.py
	$(PYTHON) tools/mkmus.py $< $@
SONGS := $(patsubst sdk/music/%.txt,$(BUILD)/%.mus,$(wildcard sdk/music/*.txt))
# Solitaire and Mines (plan item 202): the package deskgames; pix.h draws with paint.asm's routines
$(BUILD)/desk/DESKSOL: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/solitaire.cpp sdk/desk/pix.h $(BUILD)/desk/pixb.h \
                       sdk/include/desk.h sdk/include/deskdraw.h
	$(PYTHON) tools/lcc.py sdk/desk/solitaire.cpp -o $@ -I $(BUILD)/desk --pages 26
$(BUILD)/desk/DESKMINE: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/mines.cpp sdk/desk/pix.h $(BUILD)/desk/pixb.h \
                       sdk/desk/util.h sdk/include/desk.h sdk/include/deskdraw.h
	$(PYTHON) tools/lcc.py sdk/desk/mines.cpp -o $@ -I $(BUILD)/desk --pages 26
# Maps (plan item 225): the package deskmaps; paint.asm's routines with two more. The other half of it is the bridge's (bridge/)
$(BUILD)/desk/pixg.h: sdk/desk/paint.asm tools/mkblob.py
	mkdir -p $(BUILD)/desk
	$(PYTHON) tools/mkblob.py sdk/desk/paint.asm $@ paint gaps -DPIXONLY=1 -DBITS=1 -DMAP=1
$(BUILD)/desk/DESKMAPS: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/maps.cpp sdk/desk/pix.h $(BUILD)/desk/pixg.h \
                        sdk/desk/util.h sdk/include/desk.h sdk/include/deskdraw.h sdk/include/http.h
	$(PYTHON) tools/lcc.py sdk/desk/maps.cpp -o $@ -I $(BUILD)/desk --pages 41
# Slides (plan item 204): the package deskslides; slides has the fonts of the desktop
$(BUILD)/desk/SLIDES: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/slides.cpp sdk/desk/slide.h sdk/desk/scr.h sdk/desk/util.h \
                      sdk/include/gfx.h $(BUILD)/desk/font4.h $(BUILD)/desk/font8.h
	$(PYTHON) tools/lcc.py sdk/desk/slides.cpp -o $@ -I $(BUILD)/desk --pages 40
$(BUILD)/desk/DESKSLID: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/present.cpp sdk/desk/slide.h sdk/desk/util.h \
                        sdk/desk/filedlg.h sdk/include/desk.h
	$(PYTHON) tools/lcc.py sdk/desk/present.cpp -o $@ --pages 28
# zip, unzip and Zip (plan item 203): the package zip has the first two, deskzip the window
$(BUILD)/desk/inflateb.h: sdk/desk/inflate.asm tools/mkblob.py
	mkdir -p $(BUILD)/desk
	$(PYTHON) tools/mkblob.py sdk/desk/inflate.asm $@ inflate gaps
$(BUILD)/desk/crcb.h: sdk/desk/crc.asm tools/mkblob.py
	mkdir -p $(BUILD)/desk
	$(PYTHON) tools/mkblob.py sdk/desk/crc.asm $@ crc gaps
$(BUILD)/ZIP: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/zip.cpp sdk/desk/crc.h $(BUILD)/desk/crcb.h
	$(PYTHON) tools/lcc.py sdk/desk/zip.cpp -o $@ -I $(BUILD)/desk --pages 24
$(BUILD)/UNZIP: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/unzip.cpp sdk/desk/unzip.h sdk/desk/crc.h $(BUILD)/desk/crcb.h \
                $(BUILD)/desk/inflateb.h
	$(PYTHON) tools/lcc.py sdk/desk/unzip.cpp -o $@ -I $(BUILD)/desk --pages 82
$(BUILD)/desk/DESKZIP: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/zipwin.cpp sdk/desk/util.h sdk/desk/opener.h \
                       sdk/desk/filedlg.h sdk/include/desk.h
	$(PYTHON) tools/lcc.py sdk/desk/zipwin.cpp -o $@ --pages 28
# Calendar and its reminders (plan item 205): the package deskcal
$(BUILD)/desk/DESKCAL: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/calendar.cpp sdk/desk/syncer.h sdk/desk/keys.h sdk/desk/cal.h sdk/desk/people.h sdk/desk/util.h sdk/include/desk.h
	$(PYTHON) tools/lcc.py sdk/desk/calendar.cpp -o $@ --pages 41
$(BUILD)/desk/CALWATCH: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/calwatch.cpp sdk/desk/cal.h sdk/desk/people.h sdk/desk/jingle.h sdk/desk/util.h \
                        sdk/include/desk.h sdk/include/snd.h
	$(PYTHON) tools/lcc.py sdk/desk/calwatch.cpp -o $@ --pages 16
# Screen, the screen saver, and what opens again with the desktop (plan item 261): the package desklook
$(BUILD)/desk/DESKLOOK: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/look.cpp sdk/desk/rc.h sdk/desk/scr.h sdk/desk/filedlg.h sdk/desk/util.h sdk/include/desk.h sdk/include/gfx.h
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/look.cpp -o $@ --pages 41
$(BUILD)/desk/DESKSAVER: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/saver.cpp sdk/desk/rc.h sdk/desk/util.h sdk/include/gfx.h
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/saver.cpp -o $@ --pages 20
$(BUILD)/desk/DESKAGAIN: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/again.cpp sdk/desk/rc.h sdk/desk/util.h sdk/include/desk.h
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/again.cpp -o $@ --pages 18
LOOKPRG := $(BUILD)/desk/DESKLOOK $(BUILD)/desk/DESKSAVER $(BUILD)/desk/DESKAGAIN
# Forms (plan item 260): the package deskforms
$(BUILD)/desk/DESKFORMS: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/forms.cpp sdk/hellendb/asksql.h sdk/desk/keys.h sdk/desk/filedlg.h sdk/desk/opener.h sdk/desk/toprint.h sdk/desk/util.h sdk/include/desk.h
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/forms.cpp -o $@ --pages 41
# Assistant (plan item 256): the package deskask
$(BUILD)/desk/DESKASK: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/askwin.cpp sdk/bridge/asker.h sdk/bridge/brask.h sdk/bridge/bridge.h sdk/desk/keys.h sdk/desk/filedlg.h sdk/desk/util.h sdk/include/desk.h sdk/include/http.h
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/askwin.cpp -o $@ --pages 41
# Contacts (plan item 236): the package deskcont
$(BUILD)/desk/DESKCONT: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/contacts.cpp sdk/desk/syncer.h sdk/desk/keys.h sdk/desk/people.h sdk/desk/vcf.h sdk/desk/util.h \
                        sdk/desk/filedlg.h sdk/include/desk.h
	$(PYTHON) tools/lcc.py sdk/desk/contacts.cpp -o $@ --pages 41
# News and Weather (plan item 237): the package desknews
$(BUILD)/desk/DESKNEWS: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/news.cpp sdk/desk/sitefile.h sdk/desk/keys.h sdk/desk/util.h sdk/include/desk.h
	$(PYTHON) tools/lcc.py sdk/desk/news.cpp -o $@ --pages 34
$(BUILD)/desk/DESKWTHR: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/weather.cpp sdk/desk/sitefile.h sdk/desk/keys.h sdk/desk/util.h sdk/include/desk.h
	$(PYTHON) tools/lcc.py sdk/desk/weather.cpp -o $@ --pages 26
# Chess (plan item 206): in the package deskgames; its engine is chess.h with chess.asm
$(BUILD)/desk/DESKCHES: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/chess.cpp sdk/desk/chess.h sdk/desk/pix.h sdk/desk/util.h \
                        $(BUILD)/desk/pixm.h $(BUILD)/desk/chessb.h $(BUILD)/desk/men.h sdk/include/desk.h sdk/include/deskdraw.h
	$(PYTHON) tools/lcc.py sdk/desk/chess.cpp -o $@ -I $(BUILD)/desk --pages 41
# netchess (plan item 231): Chess's board for two, each at an Amstrad, and what speaks with the site for it
$(BUILD)/desk/NETCHESS: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/netchess.cpp sdk/desk/chess.cpp sdk/desk/chess.h sdk/desk/pix.h sdk/desk/util.h \
                        $(BUILD)/desk/pixm.h $(BUILD)/desk/chessb.h $(BUILD)/desk/men.h sdk/include/desk.h sdk/include/deskdraw.h
	$(PYTHON) tools/lcc.py sdk/desk/netchess.cpp -o $@ -I $(BUILD)/desk --pages 41
$(BUILD)/desk/CHESWIRE: sdk/include/lincpc.inc $(SDKSRC) sdk/community/chesswire.cpp sdk/community/net.h sdk/crypto/sha256.h sdk/desk/crc.h $(BUILD)/desk/crcb.h \
                        sdk/desk/util.h sdk/include/http.h
	$(PYTHON) tools/lcc.py sdk/community/chesswire.cpp -o $@ -I $(BUILD)/desk --pages 24
# scrview (plan item 200): a picture on the whole screen, and its colours; Paint has the desktop run it
$(BUILD)/desk/SCRVIEW: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/scrview.cpp sdk/desk/scr.h sdk/desk/util.h \
                       sdk/include/gfx.h $(BUILD)/desk/font4.h
	$(PYTHON) tools/lcc.py sdk/desk/scrview.cpp -o $@ -I $(BUILD)/desk --pages 30
# Snake on the desktop (plan item 102): the package desksnake
$(BUILD)/desk/DESKSNAKE: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/snake.cpp sdk/include/desk.h
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/snake.cpp -o $@ --pages 8
# Text adventures (plan item 250): story, an interpreter for Infocom's story files, and a small one of our own
$(BUILD)/story/zcore.h: sdk/story/zcore.asm tools/mkblob.py
	@mkdir -p $(BUILD)/story
	$(PYTHON) tools/mkblob.py sdk/story/zcore.asm $@ zcore gaps
$(BUILD)/story/STORY: sdk/include/lincpc.inc $(SDKSRC) $(wildcard sdk/story/*.cpp sdk/story/*.h) sdk/utils/out.h $(BUILD)/story/zcore.h
	$(PYTHON) tools/lcc.py sdk/story/story.cpp -o $@ -I $(BUILD)/story --pages 96
$(BUILD)/story/lastdisc.z3: sdk/story/lastdisc.story tools/mkstory.py
	@mkdir -p $(BUILD)/story
	$(PYTHON) tools/mkstory.py sdk/story/lastdisc.story $@
# An assembler that runs on the CPC (plan item 251)
$(BUILD)/asm/wordb.h: sdk/asm/word.asm tools/mkblob.py
	@mkdir -p $(BUILD)/asm
	$(PYTHON) tools/mkblob.py sdk/asm/word.asm $@ word
$(BUILD)/asm/ASM: sdk/include/lincpc.inc $(SDKSRC) sdk/asm/asm.cpp sdk/utils/out.h $(BUILD)/asm/wordb.h
	$(PYTHON) tools/lcc.py sdk/asm/asm.cpp -o $@ -I $(BUILD)/asm --pages 96
$(BUILD)/asm/CMP: sdk/include/lincpc.inc $(SDKSRC) tests/asm/cmp.cpp
	@mkdir -p $(BUILD)/asm
	$(PYTHON) tools/lcc.py tests/asm/cmp.cpp -o $@
# the menus' words in Greek (plan item 248)
$(BUILD)/desk/el: sdk/desk/lang/el.txt tools/mklang.py
	$(PYTHON) tools/mklang.py sdk/desk/lang/el.txt $@
# Books (plan item 247)
$(BUILD)/desk/EPUB: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/epub.cpp sdk/desk/unzip.h sdk/desk/letters.h $(BUILD)/desk/inflateb.h $(BUILD)/desk/hop.h
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/epub.cpp -o $@ -I $(BUILD)/desk --pages 86
$(BUILD)/desk/DESKBOOK: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/bookwin.cpp sdk/desk/util.h sdk/desk/keys.h sdk/desk/filedlg.h sdk/include/desk.h
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/bookwin.cpp -o $@ --pages 23
# Backups (plan item 246)
$(BUILD)/desk/DESKBACK: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/backwin.cpp sdk/desk/util.h sdk/desk/keys.h sdk/include/desk.h
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/backwin.cpp -o $@ --pages 21
# Find (plan item 245)
$(BUILD)/desk/hop.h: sdk/desk/hop.asm tools/mkblob.py
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/mkblob.py sdk/desk/hop.asm $@ hop
# PC (plan item 254): the folder of the PC that the bridge shows
$(BUILD)/desk/DESKPC: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/pcwin.cpp sdk/bridge/pcfile.h sdk/bridge/brask.h sdk/bridge/bridge.h sdk/desk/util.h sdk/desk/opener.h sdk/desk/keys.h sdk/desk/filedlg.h sdk/include/desk.h sdk/include/http.h
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/pcwin.cpp -o $@ --pages 41
$(BUILD)/desk/DESKFIND: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/finder.cpp $(BUILD)/desk/hop.h sdk/desk/util.h sdk/desk/opener.h sdk/desk/keys.h sdk/include/desk.h
	$(PYTHON) tools/lcc.py sdk/desk/finder.cpp -o $@ -I $(BUILD)/desk --pages 41
$(BUILD)/desk/DESKFILE: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/files.cpp sdk/desk/bin.h sdk/desk/util.h sdk/desk/opener.h sdk/include/desk.h
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/files.cpp -o $@ --pages 17
# the Open and Save dialog of the desktop's programs (plan item 162: sdk/desk/filedlg.h starts it)
$(BUILD)/desk/DESKOPEN: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/filedlg.cpp sdk/desk/util.h sdk/include/desk.h
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/filedlg.cpp -o $@ --pages 16
$(BUILD)/desk/DESKHICS: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/hellocs.cs sdk/cs/lib/LinCPC.Desktop.cs \
                       sdk/cs/lib/deskcs.h sdk/include/desk.h tools/lcs.py $(wildcard tools/cs/*.py)
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcs.py sdk/desk/hellocs.cs -o $@ --pages 20
$(BUILD)/desk/DESKAPPS: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/appman.cpp sdk/include/desk.h sdk/cpk/catalog.h
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/appman.cpp -o $@ --pages 37
# HellenDB Workbench (plan item 90): the package workbench
$(BUILD)/WORKBNCH: sdk/include/lincpc.inc $(SDKSRC) sdk/hellendb/workbench.cs sdk/cs/lib/LinCPC.Desktop.cs \
                   sdk/cs/lib/deskcs.h sdk/include/desk.h tools/lcs.py $(wildcard tools/cs/*.py)
	$(PYTHON) tools/lcs.py sdk/hellendb/workbench.cs -o $@ --pages 32
test-look: $(DSK) $(LOOKPRG) $(BUILD)/desk/GIFPIC $(BUILD)/desk/DESKOPEN $(DESKPRG) $(BUILD)/desk/kmod.bin $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/look.py
test-forms: $(DSK) $(HDBPROG) $(BUILD)/desk/DESKFORMS $(BUILD)/desk/DESKOPEN $(DESKPRG) $(BUILD)/desk/kmod.bin $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/forms.py
test-workbench: $(DSK) $(HDBDSK) $(BUILD)/cpcemu1m/libcpcheadless.so $(BUILD)/desk/kmod.bin
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/workbench.py

desk: $(DESKPRG)

# ---- LinCPC's C# on the PC (plan item 49) ----------------------------------------
# tools/pccs.py builds a C# program for LinCPC with .NET 10 instead, sdk/cs/pc in place of sdk/cs/lib:
# the screen in a window at twice the CPC's size (Avalonia), the AY through PulseAudio, LinCPC's
# paths under build/pc/NAME/cpcroot. make pc-vrouves (or pc-comet) builds and runs it.
PCLIB := $(wildcard sdk/cs/pc/*.cs) tools/pccs.py
pc-vrouves: $(VRSRC) $(PCLIB)
	$(PYTHON) tools/pccs.py $(VRSRC) -o $(BUILD)/pc/vrouves --data sdk/vrouves/data=/usr/share/vrouves --run
pc-comet: sdk/examples/comet.cs $(PCLIB)
	$(PYTHON) tools/pccs.py sdk/examples/comet.cs sdk/examples/comet/Items.cs sdk/examples/comet/Ship.cs -o $(BUILD)/pc/cometcs --run

# kexec (plan item 149): the system started from its files on the SD card; in package base, with them
$(BUILD)/kexec/kx.h: sdk/kexec/kx.asm tools/mkblob.py
	@mkdir -p $(BUILD)/kexec
	$(PYTHON) tools/mkblob.py sdk/kexec/kx.asm $@ kx
$(BUILD)/kexec/KEXEC: sdk/include/lincpc.inc $(SDKSRC) sdk/kexec/kexec.cpp $(BUILD)/kexec/kx.h
	@mkdir -p $(BUILD)/kexec
	$(PYTHON) tools/lcc.py sdk/kexec/kexec.cpp -o $@ -I $(BUILD)/kexec --lib-define LX_CMP1

REPO := $(DIST)/repo/0.9.0
repo: $(REPO)/INDEX
$(REPO)/INDEX: $(BUILD)/LCLOW.BIN $(BUILD)/kexec/KEXEC $(BUILD)/cpk/CPK $(BUILD)/cpk/RAM $(BUILD)/cpk/NORAM $(CCDISC)/CC $(CODEPRG) $(BUILD)/csc/CSC $(BUILD)/csc/csc.rt $(HDBPROG) $(HWPROGS) \
               $(BUILD)/SERVICE $(BUILD)/MORE $(BUILD)/FM $(BUILD)/NEOFETCH $(BUILD)/HELLO $(GAMES) $(GAMES2) $(wildcard sdk/games/*.app) $(APPS) $(NETAPPS) $(BUILD)/WEBSHARE $(wildcard sdk/webshare/*) $(PRINT) sdk/print/lp.conf $(BUILD)/dsk/DSK $(BUILD)/desk/DESKDSK $(BUILD)/webscreen/WEBSCREEN $(wildcard sdk/webscreen/*) $(UTILS) $(SRCFILES) $(HDBSQL) tools/mkrepo.py \
               $(BUILD)/games/VROUVES $(wildcard sdk/vrouves/data/*.DAT) \
               $(BUILD)/lang/LANG $(BUILD)/lang/kmod.bin $(LANGPK) $(DESKPRG) $(wildcard sdk/desk/apps/*) \
               $(COMMUNITY) $(BUILD)/WORKBNCH sdk/hellendb/workbench.app $(BUILD)/sshd/SSHD $(BUILD)/desk/DESKMD sdk/desk/markdown.app \
               $(BUILD)/desk/DESKCALC $(BUILD)/desk/XLSX sdk/desk/calc.app \
               $(BUILD)/desk/DESKDOC $(BUILD)/desk/DOCX sdk/desk/docedit.app $(BUILD)/desk/DESKMAIL sdk/desk/mail.app \
               $(BUILD)/desk/DESKWEB $(BUILD)/desk/WEBPASS $(BUILD)/BRIDGE $(BUILD)/PC $(BUILD)/desk/DESKPC sdk/desk/pc.app \
               $(BUILD)/SSH sdk/bridge/ssh.app $(BUILD)/ASK $(BUILD)/DAVSYNC $(BUILD)/PCSCREEN sdk/bridge/pcscreen.app $(BUILD)/desk/DESKASK sdk/desk/ask.app $(BUILD)/desk/DESKFORMS sdk/desk/forms.app $(LOOKPRG) sdk/desk/look.app sdk/desk/again.auto \
               $(BUILD)/BBS $(BUILD)/BBSD $(BUILD)/BBSDOOR $(BUILD)/TELNET sdk/bbs/telnet.app $(BUILD)/desk/GIFPIC sdk/desk/web.app $(BUILD)/desk/DESKSNAKE sdk/desk/snake.app \
               $(BUILD)/desk/DESKPNT $(BUILD)/desk/SCRVIEW sdk/desk/paint.app $(BUILD)/utils/BACKUP $(BUILD)/desk/DESKBACK sdk/desk/backups.app $(BUILD)/desk/DESKFIND sdk/desk/find.app $(BUILD)/desk/DESKBOOK $(BUILD)/desk/EPUB sdk/desk/books.app $(BUILD)/desk/el $(BUILD)/story/STORY $(BUILD)/story/lastdisc.z3 sdk/story/story.app $(BUILD)/asm/ASM sdk/include/lincpc.inc sdk/examples/hello.asm sdk/examples/bars.asm \
               $(BUILD)/desk/DESKMUS $(BUILD)/desk/DESKPLR $(BUILD)/play/PLAYAY $(BUILD)/play/YMOPEN sdk/desk/player.app $(BUILD)/PLAY $(SONGS) $(BUILD)/desk/DESKSOL $(BUILD)/desk/DESKMINE $(BUILD)/desk/DESKCHES $(BUILD)/desk/NETCHESS $(BUILD)/desk/CHESWIRE sdk/desk/netchess.app \
               $(BUILD)/ZIP $(BUILD)/UNZIP $(BUILD)/desk/DESKZIP $(BUILD)/desk/DESKSLID $(BUILD)/desk/SLIDES \
               $(BUILD)/desk/DESKCAL $(BUILD)/desk/CALWATCH sdk/desk/calendar.auto $(BUILD)/desk/DESKCONT sdk/desk/contacts.app $(BUILD)/desk/DESKNEWS $(BUILD)/desk/DESKWTHR sdk/desk/news.app sdk/desk/weather.app $(BUILD)/desk/DESKMAPS \
               $(foreach a,music solitaire mines chess zip slides calendar maps,sdk/desk/$(a).app) \
               $(BUILD)/MAIL $(BUILD)/mcp/MCPD $(BUILD)/mcp/tools.json \
               $(BUILD)/sb/SB $(BUILD)/sb/SBC $(BUILD)/sb/sbrt $(BUILD)/sb/SBSPRITE $(BUILD)/desk/DESKSB $(BUILD)/desk/DESKFORM sdk/desk/sbform.app $(BUILD)/desk/CALCULAT sdk/desk/calculator.app sdk/desk/sbedit.app $(BUILD)/sb/help.txt $(BUILD)/sb/HELP.HLP $(BUILD)/desk/SBHELP sdk/desk/sbhelp.app $(wildcard sdk/sb/examples/*)
	$(PYTHON) tools/mkrepo.py --repo $(REPO)

# ---- 3. ROM images ---------------------------------------------------------------
# src/rom/stub.asm is the RAM part of the ROM boot; src/rom/roms.asm wraps the
# same bank images that go on the disc into five 16K ROMs with CPC headers.
ROMS := $(DIST)/rom/LINCPC.ROM
ROMDSK := $(DIST)/lincpc-rom.dsk
rom: $(ROMS)
$(ROMS): $(BUILD)/LCLOW.BIN $(BUILD)/cpk/CPK src/rom/stub.asm src/rom/roms.asm src/rom/install.asm src/boot/ROMINST.BAS
	@mkdir -p $(DIST)/rom
	$(RASM) src/rom/stub.asm -o $(BUILD)/romstub
	$(RASM) src/rom/roms.asm -o $(BUILD)/roms
	$(RASM) src/rom/install.asm -o $(BUILD)/rominst
	@$(PYTHON) -c "import sys; r = [open(f, 'rb').read() for f in sys.argv[1:]]; sys.exit(0 if b''.join(a[16:16 + (a[8] | a[9] << 8)] for a in r[:3]) == r[3] else 'LCP1 + LCP2 + LCP3 are not cpk')" $(DIST)/rom/LCP1.ROM $(DIST)/rom/LCP2.ROM $(DIST)/rom/LCP3.ROM $(BUILD)/cpk/CPK
	@ls -l $(DIST)/rom
# A second disc carries the ROM files and ROMINST.BAS, which writes them into
# SYMBiFACE II ROM slots 1-5:  RUN"ROMINST", reset, |LINCPC
	rm -f $(ROMDSK)
	$(IDSK) $(ROMDSK) -n
	$(IDSK) $(ROMDSK) -i src/boot/ROMINST.BAS -t 0
	$(IDSK) $(ROMDSK) -i $(BUILD)/LCROMS.BIN -t 1 -c 8800 -e 8800
	$(IDSK) $(ROMDSK) -i $(DIST)/rom/LINCPC.ROM -t 1 -c 4000
	$(IDSK) $(ROMDSK) -i $(DIST)/rom/LCK1.ROM -t 1 -c 4000
	$(IDSK) $(ROMDSK) -i $(DIST)/rom/LCK2.ROM -t 1 -c 4000
	$(IDSK) $(ROMDSK) -i $(DIST)/rom/LCU1.ROM -t 1 -c 4000
	$(IDSK) $(ROMDSK) -i $(DIST)/rom/LCU2.ROM -t 1 -c 4000
	$(IDSK) $(ROMDSK) -i $(DIST)/rom/LCP1.ROM -t 1 -c 4000
	$(IDSK) $(ROMDSK) -i $(DIST)/rom/LCP2.ROM -t 1 -c 4000
	$(IDSK) $(ROMDSK) -i $(DIST)/rom/LCP3.ROM -t 1 -c 4000
	$(IDSK) $(ROMDSK) -l

check: $(DSK) $(ROMS)
	$(IDSK) $(DSK) -l
	@for r in $(DIST)/rom/*.ROM; do printf '%-24s ' $$r; od -A n -t x1 -N 8 $$r; done

# tests/smoke.lcs drives the disc image in a headless CPC 6128 emulator
# (tools/cpctest.py; it expects the "cpcemu" Python binding in ~/cpcemu).
test: $(DSK)
	$(PYTHON) tools/cpctest.py run tests/smoke.lcs

test-sdk: $(DSK) $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/sdk.py

# the same programs, each cut into as many parts as a program may have
test-parts: $(DSK) $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/sdk.py --parts

# cc: first its logic (stages built by gcc, their output run in LinCPC), then
# the real thing, cc compiling inside LinCPC. A plain 128K machine has no room
# for either, so both use a copy of the emulator with a 512K RAM expansion
# (tools/cpcemu576.sh builds it from the one in ~/cpcemu).
$(BUILD)/cpcemu576/libcpcheadless.so: tools/cpcemu576.sh
	tools/cpcemu576.sh
$(BUILD)/cpcemu1m/libcpcheadless.so: tools/cpcemu576.sh
	tools/cpcemu576.sh 1m

test-cc: $(DSK) $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/cc.py

test-cc-native: $(DSK) $(CODEDSK) $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/cc.py --native

# fm, the file manager: the FM of the boot disc put through its keys, then
# the program that cc makes of the same source (stages built on the PC).
test-fm: $(DSK) $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/fm.py
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/fm.py --cc

# neofetch: the NEOFETCH of the boot disc where its output differs (console,
# file, window, another user), then what cc makes of the same source.
test-neofetch: $(DSK) $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/neofetch.py --cc

# service: the SERVICE of the boot disc lists, starts, finds again, restarts
# and stops a service, shows why one did not start and refuses an ordinary
# user; then what cc makes of the same source does the same.
test-service: $(DSK) $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/service.py --cc

# C#: tools/lcs.py compiles the programs of tests/cs; each must write inside
# LinCPC what "dotnet run" writes for it on the PC (.NET 10; without dotnet
# that half is left out and the test says so). Five run once more with the
# garbage collector at every allocation. Then programs that end with an
# exception, programs that use libraries (found by their using lines), and
# sources that lcs must refuse.
test-cs: $(DSK) $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/cs.py

# HellenDB: built with g++ and put to the question over the network, against
# SQLite and MariaDB's error numbers; then the program for LinCPC, installed
# from its disc inside the emulator and given the same scripts.
test-hdb:
	$(PYTHON) tests/hdb.py
test-hdb-cpc: $(DSK) $(HDBDSK) $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/hdb.py --cpc

# The snake game, both of them: the test looks at the screen and steers the
# snake to its food, into itself and into the wall; then the C++ one once
# more as cc makes it of the same source.
test-snake: $(DSK) $(GAMEDSK) $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/snake.py
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/snake.py --cc

test-code: $(DSK) $(CODEDSK) $(GAMEDSK) $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/code.py

test-csc: $(DSK) $(CSCDSK) $(CODEDSK) $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/csc.py --native

# The maps of programs (PROG.map) and where: a program built by lcc (in one
# part and in two), cc, lcs and csc fails; the "at" line it writes must lead
# to the lines of its source, the C# ones for C#.
test-where: $(DSK) $(CODEDSK) $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/where.py

# where private memory goes: a service of 32 pages started by way of a shell
# and service (as /etc/rc does) must leave a C# program its 24 pages in one piece.
test-areas: $(DSK) $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/areas.py

# the kernel's part of a debugger: a C++ debugger starts programs stopped (in one
# part and in two), sets breakpoints, reads and writes registers and memory, attaches.
test-trace: $(DSK) $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/trace.py

# the debugger, cdb (sdk/code/cdb.cpp): sessions typed into it, on a C++ program in
# one part and in three and on a C# one, and what it must answer.
test-cdb: $(DSK) $(CODEDSK) $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/cdb.py

test-cpk: $(DSK) $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/cpk.py

test-vrouves: $(DSK) $(VRDSK) $(BUILD)/games/VROUVES2 $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/vrouves.py
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/vrouves.py cpp

test-editmd: $(DSK) $(APPDSK) $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/editmd.py

# mail: on the PC (local mail, MIME, the screen; IMAP and SMTP through tools/mailbridge.py to fake
# servers with TLS), and in the headless emulator (installed, local mail between users)
test-mail: $(DSK) $(NETDSK) $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/mail.py
# the desktop: the module, startx, a program's window through desk.h, scrolling, leaving (576K)
test-apps: $(DSK) $(BUILD)/cpcemu1m/libcpcheadless.so $(BUILD)/cpk/CPK $(BUILD)/desk/kmod.bin
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/apps.py

# cpk and Apps with a list of hundreds of packages, in parts (plan item 252)
test-manypkg: $(DSK) $(DESKPRG) $(BUILD)/cpk/CPK $(BUILD)/desk/kmod.bin $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/manypkg.py

test-desk: $(DSK) $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/desk.py

# where the time goes on the desktop (tools/deskprof.py): make profile-desk SCEN="notepad greek"
# [SAVE=name] [COMPARE=name] [TOP=n] [LINES=1] [TIMELINE=1]; the scenarios: notepad greek term md files mail win sheet sbhelp dialog calc rows size mode0 mode2, or all
# SCREENS=dir [FROM=a copy of build/desk] [AGAINST=dir2]: no profile, the screen after each phase kept in dir
# and compared with dir2's: a change to desk's drawing shown to leave the pixels as they were (plan item 168)
SCEN ?= notepad
profile-desk: all $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tools/deskprof.py $(if $(TOP),--top $(TOP)) $(if $(LINES),--lines) $(if $(TIMELINE),--timeline) \
	    $(if $(SAVE),--save $(SAVE)) $(if $(COMPARE),--compare $(COMPARE)) $(if $(SCREENS),--screens $(SCREENS)) \
	    $(if $(FROM),--build $(FROM)) $(if $(AGAINST),--against $(AGAINST)) $(SCEN)

# xlsx (plan item 96): workbooks read and written, on the PC and in the headless emulator
test-xlsx: $(DSK) $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/xlsx.py

# gifpic (plan item 169): GIFs made by the test, the picture worked out from their pixels: the same
# bytes on the PC (gif.h's loops in C) and in the headless emulator (in assembly)
test-gif: $(DSK) $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/gif.py

# the desktop in Mode 0 (plan item 170): Settings chooses it; the same picture in 40 columns
test-deskmode: $(DSK) $(DESKPRG) $(BUILD)/desk/DESKSNAKE $(BUILD)/desk/kmod.bin $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/deskmode.py

# the sizes of windows (plan item 172): the box in the title, the sides of the screen, the edges
test-winsize: $(DSK) $(DESKPRG) $(BUILD)/desk/kmod.bin $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/winsize.py

# Music (plan item 201): its engine on the PC, the AY's registers on the CPC, the tracker, what it writes for programs
test-music: $(DSK) $(DESKPRG) $(BUILD)/desk/DESKMUS $(BUILD)/PLAY $(SONGS) $(BUILD)/sb/SB $(BUILD)/desk/kmod.bin $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/music.py

# Solitaire and Mines (plan item 202), played by the rules in the three modes
test-deskgames: $(DSK) $(DESKPRG) $(BUILD)/desk/DESKSOL $(BUILD)/desk/DESKMINE $(BUILD)/desk/kmod.bin $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/deskgames.py

# Chess (plan item 206): the engine against known numbers, on the PC and on the CPC, and the window
test-chess: $(DSK) $(DESKPRG) $(BUILD)/desk/DESKCHES $(BUILD)/desk/kmod.bin $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/chess.py

# The charts of Spreadsheet (plan item 207), measured on the screen, saved and opened
test-charts: $(DSK) $(DESKPRG) $(BUILD)/desk/DESKCALC $(BUILD)/desk/XLSX $(BUILD)/desk/kmod.bin $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/charts.py

# zip and unzip against Python's, the window Zip and Files' button (plan item 203)
test-zip: $(DSK) $(DESKPRG) $(BUILD)/ZIP $(BUILD)/UNZIP $(BUILD)/desk/DESKZIP $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/zip.py

# Calendar, and what it tells (plan item 205)
# .ym files and .pt3 modules (plan item 238)
test-playay: $(DSK) $(BUILD)/PLAY $(BUILD)/play/PLAYAY $(BUILD)/play/YMOPEN $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/playay.py
# backups (plan item 246): on the PC, in 1984 with EMU1984=; the window in the emulator
test-backup: $(DSK) $(BUILD)/utils/BACKUP
	$(PYTHON) tests/backup.py
test-asm: $(DSK) $(BUILD)/asm/ASM $(BUILD)/asm/CMP $(CCDISC)/LIBC.LIB $(BUILD)/code/CODE $(BUILD)/code/CODEMK $(BUILD)/code/CDB $(BUILD)/desk/DESK $(BUILD)/desk/STARTX $(BUILD)/desk/kmod.bin $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/asm.py
test-story: $(DSK) $(BUILD)/story/STORY $(BUILD)/story/lastdisc.z3 $(BUILD)/utils/DIFF $(BUILD)/desk/DESKFILE $(BUILD)/desk/DESK $(BUILD)/desk/STARTX $(BUILD)/desk/kmod.bin $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/story.py
test-sbform: $(DSK) $(BUILD)/desk/DESKFORM $(BUILD)/desk/DESKSB $(BUILD)/desk/DESKTERM $(BUILD)/sb/SB $(BUILD)/sb/help.txt $(BUILD)/desk/DESK $(BUILD)/desk/STARTX $(BUILD)/desk/kmod.bin $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/sbform.py
test-desklang: $(DSK) $(BUILD)/desk/el $(BUILD)/desk/DESKFILE $(BUILD)/desk/DESKSET $(BUILD)/desk/DESKNOTE $(BUILD)/desk/DESKFIND $(BUILD)/desk/DESK $(BUILD)/desk/STARTX $(BUILD)/desk/kmod.bin $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/desklang.py
test-book: $(DSK) $(BUILD)/desk/EPUB $(BUILD)/desk/DESKBOOK $(BUILD)/desk/DESKOPEN $(BUILD)/desk/DESKFILE $(BUILD)/desk/DESK $(BUILD)/desk/STARTX $(BUILD)/desk/kmod.bin $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/book.py
test-deskback: $(DSK) $(BUILD)/desk/DESKBACK $(BUILD)/utils/BACKUP $(BUILD)/desk/DESK $(BUILD)/desk/STARTX $(BUILD)/desk/kmod.bin $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/deskback.py
test-deskfind: $(DSK) $(BUILD)/desk/DESKFIND $(BUILD)/desk/DESKFILE $(BUILD)/desk/DESKNOTE $(BUILD)/desk/DESK $(BUILD)/desk/STARTX $(BUILD)/desk/kmod.bin $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/deskfind.py
test-deskplayer: $(DSK) $(BUILD)/desk/DESKPLR $(BUILD)/desk/DESKOPEN $(BUILD)/desk/DESK $(BUILD)/desk/STARTX $(BUILD)/PLAY $(BUILD)/dawn.mus \
                 $(BUILD)/play/PLAYAY $(BUILD)/play/YMOPEN $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/deskplayer.py
# News and Weather (plan item 237): the site's part and the bridge's on this PC; the windows, and with EMU1984= in 1984 too
test-news:
	$(PYTHON) tests/news.py
test-desknews: $(DSK) $(DESKPRG) $(REPO)/INDEX $(BUILD)/cpk/CPK $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/desknews.py
# Contacts, the birthdays in Calendar, the addresses in Mail (plan item 236)
test-deskcont: $(DSK) $(DESKPRG) $(BUILD)/desk/DESKCONT $(BUILD)/desk/DESKCAL $(BUILD)/desk/CALWATCH $(BUILD)/desk/DESKMAIL $(BUILD)/desk/DESKOPEN $(BUILD)/MAIL $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/deskcont.py
test-deskcal: $(DSK) $(DESKPRG) $(BUILD)/desk/DESKCAL $(BUILD)/desk/CALWATCH $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/deskcal.py

# slides on the console and the desktop's Slides (plan item 204)
test-slides: $(DSK) $(DESKPRG) $(BUILD)/desk/SLIDES $(BUILD)/desk/DESKSLID $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/slides.py

# Paint (plan item 199): its routines alone, then the program on desktops of the three modes
# how deep the stacks of the desktop and of Web go: what is left between them and the data (plan item 243)
test-stacks: $(DSK) $(DESKPRG) $(BUILD)/desk/DESKWEB $(BUILD)/desk/kmod.bin $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/stacks.py

test-paint: $(DSK) $(DESKPRG) $(BUILD)/desk/DESKPNT $(BUILD)/desk/SCRVIEW $(BUILD)/desk/kmod.bin $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/paint.py

# Web's pictures over the network (plan item 169): web.cpp on the PC against a server of the test
test-webpic:
	$(PYTHON) tests/webpic.py

# docx (plan item 97): documents read and written, on the PC and in the headless emulator
test-docx: $(DSK) $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/docx.py

# browse: on the PC, in the headless emulator; with EMU1984=/path/to/1984 on the network too, in 1984
test-browse: $(DSK) $(NETDSK) $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/browse.py $(EMU1984)

# curl: the command line in the headless emulator; with EMU1984=/path/to/1984 the transfers too,
# in 1984 with its M4 Board against a server of the test on this PC
test-curl: $(DSK) $(APPDSK) $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/curl.py $(EMU1984)

test-lang: $(DSK) $(LANGDSK) $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/lang.py

test-pccs: $(DSK) $(BUILD)/cpcemu576/libcpcheadless.so $(PCLIB)
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/pccs.py

test-gfx: $(DSK) $(GAMES) $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/gfx.py 576K
	$(PYTHON) tests/gfx.py 128K

# The cryptography an sshd would need (sdk/crypto, ssh.md): checked against
# Python's cryptography and timed on the CPC, fe_mul and SHA in assembly.
# (Without --asm, all in C++: an X25519 then takes about 17 minutes of CPC time.)
test-crypto: $(DSK) $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/crypto.py --asm

# sshd, the SSH server (sdk/sshd, ssh.md): one source for LinCPC (lcc, in parts)
# and for Linux, where gcc -m32 builds it as C (a long of 32 bits, as on the CPC)
# to be tested against OpenSSH in seconds. test-sshd: on the PC; with
# EMU1984=<the 1985 fork's Windows build> also on LinCPC in 1984 (some 20 minutes).
SSHDSRC := $(wildcard sdk/sshd/*) $(wildcard sdk/crypto/*.h)
# (on $(SDKSRC) as every program is: the rule named only sshd's own files and libc.asm, so the
# binary stayed as it was when the compiler or the startup code changed: plan item 176)
$(BUILD)/sshd/SSHD: sdk/include/lincpc.inc $(SDKSRC)
	@mkdir -p $(BUILD)/sshd
	$(PYTHON) tools/lcc.py sdk/sshd/sshd.cpp -o $@ -I sdk/crypto --pages 90
sshd: $(BUILD)/sshd/SSHD
sshd-pc: $(BUILD)/sshd-pc
$(BUILD)/sshd-pc: $(SSHDSRC)
	@mkdir -p $(BUILD)
	gcc -x c -std=gnu99 -m32 -funsigned-char -O2 -Wall -Wno-unused-function -Wno-pointer-sign \
		-I sdk/crypto sdk/sshd/sshd.cpp -o $@ -lutil
test-sshd: $(BUILD)/sshd-pc
	$(PYTHON) tests/sshd.py $(EMU1984)

# mcpd, the MCP server (sdk/mcp, docs/MCP.md, plan item 218): a client such as Claude sees the screen, types
# and moves the mouse. The same source for this PC (build/mcp/mcpd-pc), where the protocol and the pictures are
# tested; then LinCPC in the headless emulator, by MCP's stdio; with EMU1984=<the 1985 fork's Windows build>
# also over the network, in 1984 with its M4 Board.
$(BUILD)/mcp/tools.json: sdk/mcp/tools.json
	@mkdir -p $(BUILD)/mcp
	$(PYTHON) -c "import json, sys; json.dump(json.load(open('$<')), open('$@', 'w'), separators=(',', ':'))"
$(BUILD)/mcp/MCPD: sdk/include/lincpc.inc $(SDKSRC) $(wildcard sdk/mcp/*)
	@mkdir -p $(BUILD)/mcp
	$(PYTHON) tools/lcc.py sdk/mcp/mcpd.cpp -o $@ --pages 20
$(BUILD)/mcp/mcpd-pc: $(wildcard sdk/mcp/*)
	@mkdir -p $(BUILD)/mcp
	g++ -std=c++11 -funsigned-char -g -fsanitize=address,undefined -Wall -Wno-parentheses -Wno-unused-function \
		-Wno-char-subscripts -Wno-sign-compare -o $@ sdk/mcp/mcpd.cpp
mcp: $(BUILD)/mcp/MCPD $(BUILD)/mcp/tools.json
test-mcp: mcp $(BUILD)/mcp/mcpd-pc $(DSK) $(DESKPRG) $(BUILD)/desk/kmod.bin $(BUILD)/lang/LANG $(BUILD)/cpcemu1m/libcpcheadless.so
	$(PYTHON) tests/mcp.py pc
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/mcp.py headless
	$(if $(EMU1984),$(PYTHON) tests/mcp.py $(EMU1984))
# init's automatic save (plan item 113): not while the root file system keeps changing (an
# install), once it stopped, and after a minute of changes all the same. In 1984 with its M4
# (EMU1984=<the 1985 fork's Windows build>, some 5 minutes): the SD card is a folder to watch.
test-autosave: $(DSK)
	$(PYTHON) tests/autosave.py $(EMU1984)

# Where the installed programs are (plan items 117, 167: ram, noram; on the SD card unless ram says
# RAM) and where cpk keeps its downloads (never in the saved system), in 1984 with its M4
# (EMU1984=<the 1985 fork's Windows build>, some 3 minutes each).
test-ramusr: $(DSK) $(BUILD)/cpk/RAM $(BUILD)/cpk/NORAM $(BUILD)/HELLO
	$(PYTHON) tests/ramusr.py $(EMU1984)
test-cpkcache: $(DSK) $(BUILD)/cpk/CPK repo
	$(PYTHON) tests/cpkcache.py $(EMU1984)

# Programs started from the SD card (plan item 144): their code straight from the board into
# their pages, #800 bytes a command of the board's (k2/m4put.asm; items 144, 187), in 1984 with its M4 (EMU1984=<the 1985 fork's Windows build>, some
# 6 minutes): no slower than from RAM, the same program; and a plain 6128, which reads as before.
test-ldcard: $(DSK) $(BUILD)/HELLO $(BUILD)/sb/SB $(BUILD)/csc/CSC $(BUILD)/joe/JOE
	$(PYTHON) tests/ldcard.py $(EMU1984)

# A saved system of 725K read back at the boot (plan item 188: its data in pieces of 252 bytes,
# src/k1/boot.asm), in 1984 with its M4 (EMU1984=<the 1985 fork's Windows build>, some 5 minutes).
test-svboot: $(DSK) $(BUILD)/cpk/RAM
	$(PYTHON) tests/svboot.py $(EMU1984)

# The whole image saved with a part of the Z80's time (plan item 153: k2/pace.asm, ram -p), in
# 1984 with its M4 (EMU1984=<the 1985 fork's Windows build>, some 5 minutes).
test-savepace: $(DSK)
	$(PYTHON) tests/savepace.py $(EMU1984)

# The network meanwhile (plan item 219): how long an answer and a time limit take while sync
# writes, with a swap file too; and the image when pages come and go under the save
test-savenet: $(DSK)
	$(PYTHON) tests/savenet.py $(EMU1984)

# C#'s HttpClient against a server on this PC, .NET beside LinCPC in 1984 (plan item 221)
test-webcs: $(DSK)
	$(PYTHON) tests/webcs.py $(EMU1984)

# the web site (it needs the .NET 10 SDK); Community against it, in 1984
test-web: $(BUILD)/dawn.mus
	$(PYTHON) tests/web.py
test-community: $(DSK) $(COMMUNITY) $(BUILD)/dawn.mus
	$(PYTHON) tests/community.py $(EMU1984)
test-deskcomm: $(DSK) $(REPO)/INDEX $(BUILD)/cpk/CPK $(BUILD)/island.mus
	$(PYTHON) tests/deskcomm.py $(EMU1984)

# the maps that the site draws, of tiles made for the test (it needs the .NET 10 SDK); Maps with them, in 1984 (plan item 225)
test-bin: $(DSK) $(DESKPRG) $(BUILD)/desk/kmod.bin $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/bin.py
test-chessnet: $(DSK) $(DESKPRG) $(BUILD)/desk/NETCHESS $(BUILD)/desk/CHESWIRE $(BUILD)/desk/kmod.bin $(REPO)/INDEX $(BUILD)/cpk/CPK $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/chessnet.py
test-reader:
	$(PYTHON) tests/reader.py
# pages that JavaScript makes, by the bridge in a browser of the PC (plan items 241, 253): BROWSER=/path/to/chrome-headless-shell, or one that is installed
test-live:
	$(PYTHON) tests/live.py
# lincpc-bridge install and uninstall (plan item 253): the files they write; nothing is installed
test-bridgesetup:
	DOTNET="$(DOTNET)" tools/mkbridge.sh linux-x64
	$(PYTHON) tests/bridgesetup.py $(BUILD)/bridge/linux-x64/lincpc-bridge
test-deskweb: $(DSK) $(REPO)/INDEX $(BUILD)/cpk/CPK
	$(PYTHON) tests/deskweb.py $(EMU1984)
test-utils: $(DSK) $(UTILS) $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/utils.py
# lpr, its printers and its queue (plan item 233), and Print on the desktop
test-print: $(DSK) $(PRINT) $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/print.py
test-deskprint: $(DSK) $(PRINT) $(BUILD)/desk/DESKCALC $(BUILD)/desk/DESKNOTE $(BUILD)/desk/DESKMD $(BUILD)/desk/DESKPNT $(BUILD)/desk/DESK $(BUILD)/desk/DESKOPEN $(BUILD)/desk/kmod.bin $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/deskprint.py
# floppies into images and back (plan item 234); with EMU1984= in 1984 too, both drives and the SD card
test-dsk: $(DSK) $(BUILD)/dsk/DSK $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/dsk.py
test-deskdisc: $(DSK) $(BUILD)/desk/DESKDSK $(BUILD)/desk/DESK $(BUILD)/desk/DESKOPEN $(BUILD)/desk/kmod.bin $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/deskdisc.py
# the screen in a browser (plan item 235); with EMU1984= in 1984 too, over its M4 Board
test-webscreen: $(DSK) $(BUILD)/webscreen/WEBSCREEN $(REPO)/INDEX $(BUILD)/cpk/CPK $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/webscreen.py
test-webshare: $(DSK) $(BUILD)/WEBSHARE $(REPO)/INDEX $(BUILD)/cpk/CPK
	$(PYTHON) tests/webshare.py
test-pcfolder:
	$(PYTHON) tests/pcfolder.py
# what the bridge has for its user beside the folder (plan items 255 to 258): on this PC, with servers of the tests'
test-ssh: $(BUILD)/sshd-pc
	$(PYTHON) tests/ssh.py
test-assistant:
	$(PYTHON) tests/assistant.py
test-dav:
	$(PYTHON) tests/dav.py
test-pcscreen:
	$(PYTHON) tests/pcscreen.py
# the BBS (plan item 259): on this PC, and with telnet in two LinCPCs, in 1984 as test-deskpc
test-bbs:
	$(PYTHON) tests/bbs.py
test-bbs1984: $(DSK) $(REPO)/INDEX $(BUILD)/cpk/CPK
	$(PYTHON) tests/bbs1984.py $(EMU1984)
# ssh, ask, Assistant, davsync and pcscreen in LinCPC, in 1984 as test-deskpc
test-bridgeprogs: $(DSK) $(REPO)/INDEX $(BUILD)/cpk/CPK
	$(PYTHON) tests/bridgeprogs.py $(EMU1984)
# the command pc and the window PC in LinCPC, in 1984 with its M4 Board: needs EMU1984=<the 1985 fork's Windows build>
test-deskpc: $(DSK) $(REPO)/INDEX $(BUILD)/cpk/CPK $(BUILD)/desk/DESKPC $(BUILD)/PC
	$(PYTHON) tests/deskpc.py $(EMU1984)
test-maps:
	$(PYTHON) tests/maps.py
test-deskmaps: $(DSK) $(REPO)/INDEX $(BUILD)/cpk/CPK
	$(PYTHON) tests/deskmaps.py $(EMU1984)

# the editor of boxes' rooms, and boxes with a file (plan item 239)
test-boxedit: $(DSK) $(BUILD)/games/BOXES $(BUILD)/games/BOXEDIT $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/boxedit.py
# blocks, bricks and boxes, played by a program that looks at the screen (plan item 224)
test-games: $(DSK) $(GAMES2) $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/games.py

# cpcrun: out to a BASIC program and back; the second with an M4 Board, in 1984
test-hwtest: $(HWDSK) $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/hwtest.py
test-cpcrun: $(DSK) $(BUILD)/cpcrun/CPCRUN $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/cpcrun.py
test-cpcrun1984: $(DSK) $(BUILD)/cpcrun/CPCRUN
	$(PYTHON) tests/cpcrun1984.py $(EMU1984)

# The system upgraded by cpk (plan item 149): package base and kexec, in 1984 with its M4 Board
test-kexec: all
	$(PYTHON) tests/kexec.py $(EMU1984)

# The sound and the joystick: the AY's registers read frame by frame while a
# program plays, with a RAM expansion and without one.
test-romboot: $(DSK) $(ROMS) $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/romboot.py

test-snd: $(DSK) $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/snd.py 576K
	$(PYTHON) tests/snd.py 128K

# SuperBASIC (plan item 155: sdk/sb): the interpreter `sb`, and its tests: the text programs of
# SuperBasic CPC's own tests, on the PC and in the headless emulator
$(BUILD)/sb/SB: sdk/include/lincpc.inc $(SDKSRC) sdk/sb/sb.cpp sdk/sb/sbgfx.h sdk/sb/sbdesk.h
	@mkdir -p $(BUILD)/sb
	$(PYTHON) tools/lcc.py sdk/sb/sb.cpp -o $@ --pages 96 --keep
# its compiler (plan item 240): sbc, and sbrt, what it makes programs of (the interpreter without what reads a program)
$(BUILD)/sb/nrtb.h: sdk/sb/nrt.asm tools/mkblob.py
	@mkdir -p $(BUILD)/sb
	$(PYTHON) tools/mkblob.py sdk/sb/nrt.asm $@ nrt
$(BUILD)/sb/sbrt: sdk/include/lincpc.inc $(SDKSRC) sdk/sb/sbrun.cpp sdk/sb/sbimage.h sdk/sb/sb.cpp sdk/sb/sbgfx.h sdk/sb/sbdesk.h tools/mksbrt.py
	@mkdir -p $(BUILD)/sb
	$(PYTHON) tools/lcc.py sdk/sb/sbrun.cpp -o $(BUILD)/sb/SBRUN --pages 96
	$(PYTHON) tools/mksbrt.py $(BUILD)/sb/SBRUN $@
$(BUILD)/sb/SBC: sdk/include/lincpc.inc $(SDKSRC) sdk/sb/sbc.cpp sdk/sb/sbwrite.h sdk/sb/sbimage.h sdk/sb/sb.cpp $(BUILD)/sb/nrtb.h
	$(PYTHON) tools/lcc.py sdk/sb/sbc.cpp -o $@ -I $(BUILD)/sb --pages 96
test-sbc: $(DSK) $(BUILD)/sb/SB $(BUILD)/sb/SBC $(BUILD)/sb/sbrt $(BUILD)/desk/DESK $(BUILD)/desk/STARTX $(BUILD)/desk/kmod.bin \
          $(BUILD)/cpcemu576/libcpcheadless.so $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/sbc.py
	COMPILED=1 CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/sbwin.py
# its sprite editor (plan item 157: sdk/sb/sbsprite.cpp), on a screen of its own in Mode 0, 1 or 2
$(BUILD)/sb/SBSPRITE: sdk/include/lincpc.inc $(SDKSRC) sdk/sb/sbsprite.cpp
	@mkdir -p $(BUILD)/sb
	$(PYTHON) tools/lcc.py sdk/sb/sbsprite.cpp -o $@ --pages 68
test-sb: $(DSK) $(BUILD)/sb/SB $(BUILD)/sb/SBSPRITE $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/sb.py
# its editor on the desktop (plan item 156: sdk/desk/sbedit.cpp), with help and words completed
$(BUILD)/desk/DESKSB: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/sbedit.cpp sdk/desk/edit.h sdk/desk/filedlg.h sdk/desk/util.h sdk/include/desk.h
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/sbedit.cpp -o $@ --pages 41
# the designer of windows (plan item 249), which the editor's Run, Window starts
$(BUILD)/desk/DESKFORM: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/sbform.cpp sdk/desk/pix.h $(BUILD)/desk/pixb.h $(BUILD)/desk/font4.h \
                        sdk/desk/util.h sdk/desk/clip.h sdk/include/desk.h sdk/include/deskdraw.h
	$(PYTHON) tools/lcc.py sdk/desk/sbform.cpp -o $@ -I $(BUILD)/desk --pages 32
# the help of SuperBASIC (plan item 165): one source, sdk/sb/help.src, makes the words' list for
# desksb (help.txt) and the book of pages, links and an index (HELP.HLP) that sbhelp shows
$(BUILD)/sb/HELP.HLP $(BUILD)/sb/help.txt: sdk/sb/help.src tools/mksbhelp.py
	@mkdir -p $(BUILD)/sb
	$(PYTHON) tools/mksbhelp.py sdk/sb/help.src --txt $(BUILD)/sb/help.txt --book $(BUILD)/sb/HELP.HLP --examples $(BUILD)/sb/helpex
$(BUILD)/desk/SBHELP: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/sbhelp.cpp sdk/desk/util.h sdk/include/desk.h
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/lcc.py sdk/desk/sbhelp.cpp -o $@ --pages 37
# the calculator of the desktop, in assembler (plan item 164: sdk/desk/calculator.asm): standard,
# scientific and programmer's; `calculator -e KEYS` does its sums on the console, for the test
$(BUILD)/desk/CALCULAT: sdk/include/lincpc.inc $(SDKSRC) sdk/desk/calculator.asm tools/mklx.py
	@mkdir -p $(BUILD)/desk
	$(PYTHON) tools/mklx.py sdk/desk/calculator.asm -o $@
# SuperBASIC's words for the desktop (plan item 186)
test-sbwin: $(DSK) $(BUILD)/desk/DESK $(BUILD)/desk/STARTX $(BUILD)/sb/SB $(BUILD)/desk/kmod.bin \
            $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/sbwin.py
# the desktop's login at boot (plan item 185)
test-desklogin: $(DSK) $(BUILD)/desk/DESK $(BUILD)/desk/STARTX $(BUILD)/desk/DESKLOGIN $(BUILD)/desk/kmod.bin \
                $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/desklogin.py
# joe (plan item 184): on the PC's pseudo-terminal, and in LinCPC
test-joe: $(DSK) $(BUILD)/joe/JOE $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/joe.py
# irc (plan item 181): against an IRC server of the test on the PC, and its start in LinCPC
test-irc: $(DSK) $(BUILD)/IRC $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/irc.py $(EMU1984)
test-calculator: $(DSK) $(BUILD)/desk/CALCULAT $(BUILD)/desk/DESK $(BUILD)/desk/STARTX $(BUILD)/desk/kmod.bin \
                 $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/calculator.py
# Selecting, cutting, copying and pasting in the desktop's editors, and the Copy buttons of the
# help's programs (plan items 190, 191): Notepad, the SuperBASIC editor and the help on the 1MB emulator.
test-deskedit: $(DSK) $(BUILD)/desk/DESKNOTE $(BUILD)/desk/DESKSB $(BUILD)/desk/DESK $(BUILD)/desk/STARTX \
               $(BUILD)/desk/SBHELP $(BUILD)/sb/HELP.HLP \
               $(BUILD)/desk/kmod.bin $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/deskedit.py
# The cursor keys in a terminal's editors where their bytes come one at a time (plan item 194):
# joe and fm in a Terminal window of the desktop, joe on the console.
test-termkeys: $(DSK) $(BUILD)/joe/JOE $(BUILD)/FM $(BUILD)/cpk/CPK $(BUILD)/desk/DESKTERM $(BUILD)/desk/DESK $(BUILD)/desk/STARTX \
               $(BUILD)/desk/kmod.bin $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/termkeys.py
# A program's code kept in memory between its starts (plan item 198: src/k2/keep.asm, lcc --keep):
# sb twice, its code against what the loader makes of its file, the file written again, memory
# short, two at once; and on a plain 6128, where nothing is kept.
test-keep: $(DSK) $(BUILD)/sb/SB $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/keep.py
	$(PYTHON) tests/keep.py 128K
# A game started from inside the desktop (plan item 192): the screen lent to a program of the test,
# small and of 80 pages, and the desktop back when it ends.
test-deskplay: $(DSK) $(BUILD)/desk/DESKNOTE $(BUILD)/desk/DESK $(BUILD)/desk/STARTX $(BUILD)/games/VROUVES2 \
               $(BUILD)/desk/kmod.bin $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/deskplay.py
# The windows of C# programs (plan item 215): sdk/desk/plotcs.cs, its picture dot by dot, its dialogs.
test-deskcs: $(DSK) $(BUILD)/desk/DESK $(BUILD)/desk/STARTX $(BUILD)/desk/kmod.bin $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/deskcs.py
test-sbdesk: $(DSK) $(BUILD)/sb/SB $(BUILD)/sb/SBC $(BUILD)/sb/sbrt $(BUILD)/desk/DESKSB $(BUILD)/desk/DESK $(BUILD)/desk/STARTX $(BUILD)/desk/DESKTERM \
             $(BUILD)/desk/SBHELP $(BUILD)/sb/HELP.HLP \
             $(BUILD)/desk/kmod.bin $(BUILD)/cpcemu1m/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu1m $(PYTHON) tests/sbdesk.py

# Scripts with if, while, until, for, break, continue and test (src/u1/sh.asm),
# on a plain 6128: run from /tmp, and a loop on the floppy disc, which stops.
test-sh: $(DSK) $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/shscript.py
	env -u CPCEMU_DIR $(PYTHON) tests/shscript.py --plain

# How fast C# arrays and collections are (docs/CSHARP.md): timed on the CPC,
# what they compute checked against .NET.
test-csspeed: $(DSK) $(BUILD)/cpcemu576/libcpcheadless.so
	CPCEMU_DIR=$(BUILD)/cpcemu576 $(PYTHON) tests/csspeed.py

rvm: $(DSK)
	tools/rvm.sh run

# A folder for Windows with the 1984 emulator and LinCPC's ROMs, discs and SD
# card (tools/mk1984.sh): make win1984 EMU1984=/path/to/1984
win1984: $(DSK) $(ROMS)
	tools/mk1984.sh $(EMU1984)

# LinCPC Bridge (plan item 253; bridge/README.md), the program on a PC that fetches pages, maps and mail: packed for Windows,
# Linux and macOS in dist, .NET 10 inside. RIDS="linux-arm64" for another kind of PC (the SDK fetches that runtime first).
# bridge-setup: its installer for Windows, made by Inno Setup's compiler on Windows (from WSL).
DOTNET ?= $(shell command -v dotnet || echo $(HOME)/.dotnet/dotnet)
ISCC   ?= /mnt/c/Program Files/Inno Setup 7/ISCC.exe
bridge:
	DOTNET="$(DOTNET)" tools/mkbridge.sh $(RIDS)
bridge-setup:
	DOTNET="$(DOTNET)" tools/mkbridge.sh win-x64
	"$(ISCC)" /Q /DSrc="$$(wslpath -w $(BUILD)/bridge/win-x64)" /DOut="$$(wslpath -w $(DIST))" \
	  "$$(wslpath -w bridge/bridge.iss)"
	@ls -l $(DIST)/lincpc-bridge-setup.exe

clean:
	rm -f $(BUILD)/*.BIN $(BUILD)/*.sym $(BUILD)/*.cpr $(BUILD)/*.rom $(BUILD)/*.bin
	rm -rf $(DIST)

.PHONY: test-look test-forms test-bbs test-bbs1984 test-ssh test-assistant test-dav test-pcscreen test-bridgeprogs test-pcfolder test-deskpc test-bridgesetup test-manypkg test-asm test-story test-sbform test-desklang test-book test-backup test-deskback test-deskfind test-stacks test-live test-sbc test-boxedit test-deskplayer test-playay test-news test-desknews test-deskcont test-webscreen test-deskdisc test-dsk test-print test-deskprint hwtest test-hwtest test-bin test-chessnet test-utils test-webshare test-reader test-deskweb test-maps test-deskmaps community site test-web test-community test-deskcomm mcp test-mcp test-deskcs test-charts test-chess all dsk rom src hdb games apps sprites hellendb check test test-gif test-keep test-paint test-music test-deskgames test-slides test-zip test-deskcal test-webpic test-deskmode test-winsize test-sb test-sbdesk test-sh test-savepace test-savenet test-webcs test-games test-cpcrun test-cpcrun1984 test-ramusr test-cpkcache test-ldcard test-svboot test-csspeed test-sdk test-parts test-cc test-cc-native test-fm test-irc test-joe test-desklogin test-sbwin test-deskedit test-deskplay test-termkeys \
	test-hdb test-hdb-cpc test-neofetch test-service test-cs test-snake test-code test-csc test-where test-areas test-trace test-cdb test-gfx test-snd test-romboot test-crypto test-sshd test-autosave test-kexec sshd sshd-pc test-vrouves test-editmd test-curl test-browse test-mail test-desk test-xlsx test-docx test-lang test-pccs pc-vrouves pc-comet lang desk code csc net sdk clean rvm win1984 bridge bridge-setup
