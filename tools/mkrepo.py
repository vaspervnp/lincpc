#!/usr/bin/env python3
"""Build the packages of LinCPC for cpk, its package manager (pkmanager.md).

    tools/mkrepo.py --repo DIR                  every package, laid out for a web server:
                                                DIR/INDEX, DIR/INDEX.sum, DIR/pkgs/NAME_VERSION.lpk
    tools/mkrepo.py --disc DIR PKG ... [--raw FILE ...]
                                                some of them for a floppy (no directories, 8.3
                                                names in capitals): DIR/INDEX, DIR/INDEX.SUM,
                                                DIR/NAME.LPK; --raw files go along as they are
                                                (texts filled up to whole CP/M records)

What each package holds is the table PACKAGES below, from what make built.

A package file (.lpk) is
    "LPK", 1                    magic and version
    2 bytes                     the length of the control text
    the control text            lines: P name, V version, D description, N what it needs,
                                Q what it needs of the machine, C a configuration file,
                                X a line for sh after installing, Y one before removing
    for every file:  its path ended by a 0, the mode (2 bytes), the size (3 bytes), the bytes
    a 0                         (an empty path: the end)
A file of LinCPC holds 64K at most, so a package larger than PART bytes is cut into
several files, NAME.lpk, NAME.lp1, NAME.lp2 ..., which cpk reads one after the other.
(On a floppy a file is whole records of 128 bytes and the #1A at the end of the last one
is taken off when it is read: cpk knows how long each piece is and puts them back.)

INDEX has a block per package, an empty line between them:
    P name  V version  D description  N needs  Q machine  S size of the package (all its files)
    I bytes once installed  H its CRC-32 (8 hex digits)  F its files, from the repository
It has the first 72 packages (IN_PART); INDEX.2 has the next 72, INDEX.3 those after them (plan item
252: no program has to hold all of it, and a cpk before 1.10, which knew no parts, had room for 80).
INDEX.sum is the CRC-32 of INDEX, and on a line each those of the other parts. CRC-32 (zlib's) catches a damaged transfer; it is no
protection against somebody who changes the files on purpose: cpk trusts the network
(pkmanager.md section 6).
"""
import os, re, sys, zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
B = os.path.join(ROOT, "build")
PART = 60 * 1024
IN_PART = 72                            # the packages in a part of INDEX


def prog(path, dest):
    """A program as lcc or lcs wrote it, and its second file (PROG.1) if it has one."""
    out = [(path, dest, 0o755)]
    if os.path.exists(path + ".1"):
        out.append((path + ".1", dest + ".1", 0o755))
    return out


def vrouves():
    """The game and its data: /usr/bin/vrouves, /usr/share/vrouves/*.dat"""
    data = os.path.join(ROOT, "sdk", "vrouves", "data")
    return prog(os.path.join(B, "games", "VROUVES"), "/usr/bin/vrouves") + [
        (os.path.join(data, f), "/usr/share/vrouves/" + f.lower(), 0o644) for f in sorted(os.listdir(data))] + [
        (os.path.join(ROOT, "sdk", "vrouves", "vrouves.app"), "/usr/share/desk/apps/vrouves", 0o644)]


def srcs():
    files = sorted(f for f in os.listdir(os.path.join(ROOT, "sdk", "examples")) if f.endswith((".cpp", ".c"))
                   and f not in ("editmd.cpp", "curl.cpp", "browse.cpp", "mail.cpp", "irc.cpp", "play.cpp"))   # (on the apps and net discs,
                                                                                                  #  or in the repository alone)
    out = [(os.path.join(ROOT, "sdk", "examples", f), "/usr/src/" + f, 0o644) for f in files]
    cc = sorted(f for f in os.listdir(os.path.join(ROOT, "tests", "cc")) if f.endswith(".c"))
    out += [(os.path.join(ROOT, "tests", "cc", f), "/usr/src/" + f, 0o644) for f in cc]
    return out


def cc_files():
    out = []
    for p in ("CC", "CC1", "CC2"):
        out += prog(os.path.join(B, "cc", "disc", p), "/usr/bin/" + p.lower())
    out.append((os.path.join(B, "cc", "disc", "LIBC.LIB"), "/usr/lib/libc.lib", 0o644))
    out.append((os.path.join(B, "cc", "disc", "LIBCP.LIB"), "/usr/lib/libcp.lib", 0o644))
    inc = os.path.join(ROOT, "sdk", "cc", "include")
    out += [(os.path.join(inc, f), "/usr/include/" + f, 0o644) for f in sorted(os.listdir(inc))]
    return out


# name: (version, description, needs, machine, files, control lines)
# the system's release is package base's version: src/release.asm has it, for the kernel too
RELEASE = re.search(r'db "([^"]+)"', open(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                                                     "src", "release.asm")).read()).group(1)

PACKAGES = {
    # (2026-12-25, plan item 213: the library's memcmp takes two bytes at a time. Every program that has it is a
    #  new file, so 23 packages went up by one with nothing else new in them)
    # (ram and noram with it, plan item 117: the programs in RAM when ram says so; X: /etc/rc runs ram -b.
    # 1.5: 1.4's X line was not in quotes, and installing it moved /usr to RAM at once;
    # 1.6: progress as apt-get shows it, plan item 124;
    # 1.8: the programs on the card unless ram says RAM; the download cache never in the RAM file
    # system, where it was saved with the system, plan item 167;
    # 1.9: the groups of packages, @games, and the menu of cpk alone, plan item 210)
    # (1.10: the list in parts, hundreds of packages, and a catalogue of it that is ready: plan item 252)
    "cpk": ("1.10", "The package manager: installs, upgrades and removes the packages of LinCPC (cpk ram noram)",
            "", "", lambda: prog(os.path.join(B, "cpk", "CPK"), "/usr/bin/cpk")
            + prog(os.path.join(B, "cpk", "RAM"), "/usr/bin/ram") + prog(os.path.join(B, "cpk", "NORAM"), "/usr/bin/noram"),
            ['X "/usr/bin/ram -i"']),
    # (plan item 149: the system itself, for a machine with an M4 Board: its six files to /mnt/boot on
    # the SD card, and kexec, which starts them at boot when the disc or the ROMs hold another system.
    # Raise the version with every change to the base system: src/, rootfs/, the kernel's programs.
    # A new system does not say in its seed that base is installed: a file there is a page that a
    # 6128 without an expansion has not got (tests/gfx.py 128K), so: cpk install base, once.)
    "base": (RELEASE, "The system itself: the kernel and its programs, started from the SD card at boot (kexec)",
             "", "m4", lambda: [(os.path.join(B, f), "/mnt/boot/" + f, 0o644)
                                for f in ("LCK1.BIN", "LCK2.BIN", "LCU1.BIN", "LCU2.BIN", "LCROOT.BIN", "LCLOW.BIN")]
             + prog(os.path.join(B, "kexec", "KEXEC"), "/usr/bin/kexec"),
             ['X "/usr/bin/kexec -i"']),
    # (linpk was cpk's name until 2026-12-15: linpk upgrade on an older system brings cpk with this)
    "linpk": ("2.0", "The package manager's old name: it is cpk now, and this brings it",
              "cpk", "", lambda: [(os.path.join(ROOT, "sdk", "cpk", "linpk.txt"), "/usr/share/doc/linpk.txt", 0o644)],
              []),
    # (cc 1.1: programs larger than a bank, in several parts: plan item 217)
    "cc": ("1.2", "The C and C++ compiler that runs on the CPC, with its library and headers",
           "", "ram", cc_files, []),
    # (code 1.1, joe 1.1, fm 1.2, editmd 1.1: the cursor keys where their bytes come one at a time,
    #  in a Terminal window of the desktop, over telnet and over ssh: plan item 194)
    # (code 1.3: builds .asm files with asm, and cdb goes through them: plan item 251)
    "code": ("1.3", "An editor for C++ and C# projects that builds, runs and debugs them (codemk rbuild where cdb)",
             "cc", "ram", lambda: sum((prog(os.path.join(B, "code", p), "/usr/bin/" + p.lower())
                                       for p in ("CODE", "CODEMK", "RBUILD", "WHERE", "CDB")), []), []),
    # (1.1: the first line of what it writes for cc says so again: a comment in a string went missing on
    #  the way through lcc.py)
    "csc": ("1.2", "The C# compiler that runs on the CPC, and its runtime",
            "cc", "ram", lambda: prog(os.path.join(B, "csc", "CSC"), "/usr/bin/csc")
            + [(os.path.join(B, "csc", "csc.rt"), "/usr/lib/csc.rt", 0o644)], []),
    # (hellendb 1.5: indexes, LEFT JOIN, DISTINCT, AVG, HAVING: plan item 216; 1.7: a client that takes
    #  nothing for 80 seconds is given up: plan item 240)
    "hellendb": ("1.7", "HellenDB, an SQL database that MySQL clients reach over the network, with an example",
                 "service", "ram", lambda: prog(os.path.join(B, "hdb", "HELLENDB"), "/usr/bin/hellendb")
                 + [(os.path.join(ROOT, "tests", "hdb", "shop.sql"), "/usr/share/hellendb/shop.sql", 0o644)], []),
    # (sshd --install puts it in /etc/svctab: service sshd start)
    # (1.2: built again; 1.1's file was from before the startup code of a program in parts kept
    # rerun()'s 46 bytes to the programs that call it: plan item 176)
    # (sshd 1.3: a login in a minute and a half, output faster: plan item 211; 1.4: a client whose
    #  connection was reset does not keep it waiting for ever: plan item 240)
    "sshd": ("1.4", "An SSH server: log in with ssh or Bitvise over the network (a login takes a minute and a half)",
             "service", "ram", lambda: prog(os.path.join(B, "sshd", "SSHD"), "/usr/bin/sshd"),
             ['X "/usr/bin/sshd --install"']),
    # (plan item 218; mcpd --install puts it in /etc/svctab and makes its secret, /etc/mcp.conf)
    "mcp": ("1.0", "An MCP server: an AI client such as Claude sees the screen, types and moves the mouse (needs base 0.9.9)",
            "service", "ram", lambda: prog(os.path.join(B, "mcp", "MCPD"), "/usr/bin/mcpd")
            + [(os.path.join(B, "mcp", "tools.json"), "/usr/share/mcp/tools.json", 0o644)], ['X "/usr/bin/mcpd --install"']),
    "service": ("1.0", "Starts, stops and lists services (/etc/svctab)",
                "", "ram", lambda: prog(os.path.join(B, "SERVICE"), "/usr/bin/service"), []),
    # (fm 1.3: entries marked, directories copied, moved and deleted with all that is in them: item 214)
    "fm": ("1.3", "A file manager with two panels",
           "", "", lambda: prog(os.path.join(B, "FM"), "/usr/bin/fm"), []),
    "neofetch": ("1.0", "Tells what the system and the machine are, beside a picture of the CPC",
                 "", "ram", lambda: prog(os.path.join(B, "NEOFETCH"), "/usr/bin/neofetch"), []),
    "hwtest": ("1.0", "Tests the machine: memory, SD card, network, clock, mouse, floppy, screen, sound, keys; and a report (hwtest)",
               "", "ram", lambda: prog(os.path.join(B, "hwtest", "HWTEST"), "/usr/bin/hwtest")
               + sum((prog(os.path.join(B, "hwtest", p), "/usr/lib/hwtest/" + p.lower()) for p in
                      ("HWINFO", "HWMEM", "HWCLOCK", "HWCARD", "HWFLOPPY", "HWNET", "HWSCREEN", "HWSOUND", "HWKEYS", "HWMOUSE")), []), []),
    "more": ("1.0", "A screen at a time: ps | more, more FILE",
             "", "", lambda: prog(os.path.join(B, "MORE"), "/usr/bin/more"), []),
    "editmd": ("1.2", "A Markdown editor, after V-OS's MARKDOWN: the text, and the page it makes, in C++",
               "", "ram", lambda: prog(os.path.join(B, "EDITMD"), "/usr/bin/editmd"), []),
    # (2026-12-25, plan item 215: the C# programs, editmdcs, snakecs, cometcs, vrouves and workbench, have the
    #  runtime whose collector moves what is in use together: one up each)
    "editmdcs": ("1.2", "A Markdown editor, after V-OS's MARKDOWN: the text, and the page it makes, in C#",
                 "", "ram", lambda: prog(os.path.join(B, "EDITMDCS"), "/usr/bin/editmdcs"), []),
    "curl": ("1.1", "curl, as Linux has it, over plain HTTP: -o -O -L -d -H -X -T -i -I -f -w ...",
             "", "ram", lambda: prog(os.path.join(B, "CURL"), "/usr/bin/curl"), []),
    "browse": ("1.3", "A web browser: searches with FrogFind, and reads any page through its reader",
               "", "ram", lambda: prog(os.path.join(B, "BROWSE"), "/usr/bin/browse"), []),
    # (the X line in quotes: cpk runs it as sh -c LINE, and sh -c takes one word)
    "mail": ("1.7", "Email: between the users of this system, and a real mailbox over IMAP and SMTP (with LinCPC Bridge)",
             "", "ram", lambda: prog(os.path.join(B, "MAIL"), "/usr/bin/mail"), ['X "/usr/bin/mail --setup"']),
    # (plan item 181; its entry in the start menu runs it in a Terminal window: the desktop is not needed)
    "irc": ("1.1", "IRC: chat on a server's channels, a line at a time; in a console, over telnet or in a Terminal window",
            "", "ram", lambda: prog(os.path.join(B, "IRC"), "/usr/bin/irc")
            + [(os.path.join(ROOT, "sdk", "examples", "irc.app"), "/usr/share/desk/apps/irc", 0o644)], []),
    # (plan item 184)
    "joe": ("1.1", "joe: Joe's Own Editor, its keys as on Linux (CTRL+K H shows them), files of up to 64K",
            "", "ram", lambda: prog(os.path.join(B, "joe", "JOE"), "/usr/bin/joe")
            + [(os.path.join(ROOT, "sdk", "joe", "joe.app"), "/usr/share/desk/apps/joe", 0o644)], []),
    # (plan item 229; webshare --install puts it in /etc/svctab and makes the service's code, /etc/webshare.conf)
    # (webshare 1.2: photographs arrive as pictures: plan item 244)
    "webshare": ("1.2", "Files from your PC and to it, photographs too, with the PC's browser (webshare, service webshare start)",
                 "service", "ram", lambda: prog(os.path.join(B, "WEBSHARE"), "/usr/bin/webshare")
                 + [(os.path.join(ROOT, "sdk", "webshare", "page.html"), "/usr/share/webshare/page.html", 0o644),
                    (os.path.join(ROOT, "sdk", "webshare", "photo.js"), "/usr/share/webshare/photo.js", 0o644),
                    (os.path.join(ROOT, "sdk", "webshare", "webshare.app"), "/usr/share/desk/apps/webshare", 0o644)],
                 ['X "/usr/bin/webshare --install"']),
    # (plan item 234)
    # (dsk 1.1: no sector is missed while another program runs: found by the tests of plan item 251)
    "dsk": ("1.1", "Floppies into .dsk files on the SD card and back, empty discs, the files in an image (dsk); and Discs on the desktop",
            "", "ram", lambda: prog(os.path.join(B, "dsk", "DSK"), "/usr/bin/dsk") + prog(os.path.join(B, "desk", "DESKDSK"), "/usr/bin/deskdisc")
            + [(os.path.join(ROOT, "sdk", "desk", "discs.app"), "/usr/share/desk/apps/discs", 0o644)], []),
    # (plan item 235; webscreen --install puts it in /etc/svctab and makes the service's code, /etc/webscreen.conf)
    "webscreen": ("1.0", "The Amstrad's screen in the PC's browser, with the PC's keyboard and mouse (needs base 0.9.9)",
                  "service", "ram", lambda: prog(os.path.join(B, "webscreen", "WEBSCREEN"), "/usr/bin/webscreen")
                  + [(os.path.join(ROOT, "sdk", "webscreen", "page.html"), "/usr/share/webscreen/page.html", 0o644),
                     (os.path.join(ROOT, "sdk", "webscreen", "webscreen.app"), "/usr/share/desk/apps/webscreen", 0o644)],
                  ['X "/usr/bin/webscreen --install"']),
    # (plan item 233; what the desktop's editors have File, Print for)
    "print": ("1.0", "Printing: on the CPC's printer port, a printer of the network, or into a PDF (lpr); and Print on the desktop",
              "", "ram", lambda: prog(os.path.join(B, "print", "LPR"), "/usr/bin/lpr") + prog(os.path.join(B, "print", "LPJOB"), "/usr/bin/lpjob")
              + prog(os.path.join(B, "desk", "DESKLP"), "/usr/bin/desklp")
              + [(os.path.join(B, "print", "glyphs"), "/usr/share/lp/glyphs", 0o644), (os.path.join(ROOT, "sdk", "print", "lp.conf"), "/usr/share/lp/lp.conf", 0o644),
                 (os.path.join(ROOT, "sdk", "desk", "print.app"), "/usr/share/desk/apps/print", 0o644)], []),
    # (plan item 230)
    "utils": ("1.0", "find, sort and diff, as Linux has them, for the console",
              "", "ram", lambda: sum((prog(os.path.join(B, "utils", p.upper()), "/usr/bin/" + p) for p in ("find", "sort", "diff")), []), []),
    # (plan item 246)
    "backup": ("1.0", "Backups: the users' files and the system's settings into a zip on the SD card, and any file of it back; and Backups on the desktop",
               "", "m4 ram", lambda: prog(os.path.join(B, "utils", "BACKUP"), "/usr/bin/backup") + prog(os.path.join(B, "desk", "DESKBACK"), "/usr/bin/deskback")
               + [(os.path.join(ROOT, "sdk", "desk", "backups.app"), "/usr/share/desk/apps/backups", 0o644)], []),
    "man": ("1.4", "The manual: man NAME shows the page of a command (115 pages)",
            "", "ram", lambda: prog(os.path.join(B, "utils", "MAN"), "/usr/bin/man")
            + [(os.path.join(B, "utils", "man.db"), "/usr/share/man/man.db", 0o644)], []),
    "hello": ("1.0", "The smallest program of the SDK",
              "", "", lambda: prog(os.path.join(B, "HELLO"), "/usr/bin/hello"), []),
    # (1.2, snake and snakecs: the cursor keys in a Terminal window, over telnet and over ssh, where
    #  their bytes come one at a time: plan item 194)
    "snake": ("1.2", "The snake game, in C++",
              "", "", lambda: prog(os.path.join(B, "games", "SNAKE"), "/usr/bin/snake"), []),
    "snakecs": ("1.4", "The snake game, in C#",
                "", "ram", lambda: prog(os.path.join(B, "games", "SNAKECS"), "/usr/bin/snakecs"), []),
    # (1.2, comet, cometcs, vrouves and vrouves2: an entry in the desktop's start menu, under Games,
    #  that starts the game on the whole screen ("=command", desk 2.31): plan item 192)
    "comet": ("1.2", "Catch the stars, dodge the rocks: a game in Mode 0, in C++",
              "", "", lambda: prog(os.path.join(B, "games", "COMET"), "/usr/bin/comet")
              + [(os.path.join(ROOT, "sdk", "games", "comet.app"), "/usr/share/desk/apps/comet", 0o644)], []),
    "cometcs": ("1.3", "Catch the stars, dodge the rocks: a game in Mode 0, in C#",
                "", "ram", lambda: prog(os.path.join(B, "games", "COMETCS"), "/usr/bin/cometcs")
                + [(os.path.join(ROOT, "sdk", "games", "cometcs.app"), "/usr/share/desk/apps/cometcs", 0o644)], []),
    # (plan item 224: three games more, and out of LinCPC into the CPC's own)
    "blocks": ("1.0", "Blocks: pieces of four squares fall into a well, and full rows go; a game in Mode 0",
               "", "", lambda: prog(os.path.join(B, "games", "BLOCKS"), "/usr/bin/blocks")
               + [(os.path.join(ROOT, "sdk", "games", "blocks.app"), "/usr/share/desk/apps/blocks", 0o644)], []),
    "bricks": ("1.0", "Bricks: a ball, a bat (keys, joystick or mouse) and eight walls; a game in Mode 0",
               "", "", lambda: prog(os.path.join(B, "games", "BRICKS"), "/usr/bin/bricks")
               + [(os.path.join(ROOT, "sdk", "games", "bricks.app"), "/usr/share/desk/apps/bricks", 0o644)], []),
    "boxes": ("1.1", "Boxes: push every box to its place, 24 rooms; and boxedit, which makes rooms of your own",
              "", "", lambda: prog(os.path.join(B, "games", "BOXES"), "/usr/bin/boxes") + prog(os.path.join(B, "games", "BOXEDIT"), "/usr/bin/boxedit")
              + [(os.path.join(ROOT, "sdk", "games", n + ".app"), "/usr/share/desk/apps/" + n, 0o644) for n in ("boxes", "boxedit")], []),
    "cpcrun": ("1.0", "Out of LinCPC into a CPC game, from a disc or the SD card; a reset comes back (cpcrun)",
               "", "", lambda: prog(os.path.join(B, "cpcrun", "CPCRUN"), "/usr/bin/cpcrun"), []),
    "vrouves": ("1.4", "Let's Go for Vrouves: a tower defence in the village of Zoniana, Crete, in C#",
                "", "ram", vrouves, []),
    "vrouves2": ("1.2", "Let's Go for Vrouves in C++: the same game, smaller and faster (vrouves2)",
                 "vrouves", "ram", lambda: prog(os.path.join(B, "games", "VROUVES2"), "/usr/bin/vrouves2")
                 + [(os.path.join(ROOT, "sdk", "vrouves2", "vrouves2.app"), "/usr/share/desk/apps/vrouves2", 0o644)], []),
    # (1.3: its module built for the LOW of base 0.9.5, whose stamp it carries: plan item 144;
    #  1.4: for that of base 0.9.6, plan items 187 and 188; 1.5: base 0.9.8, item 214)
    "lang": ("1.6", "Other languages in the console: UTF-8, and the module the language packs need (lang)",
             "", "ram", lambda: prog(os.path.join(B, "lang", "LANG"), "/usr/bin/lang")
             + [(os.path.join(B, "lang", "kmod.bin"), "/usr/lib/lang/kmod.bin", 0o644)], []),
    "lang-el": ("1.0", "Greek in the console: its letters, and the Greek keyboard on CTRL+SPACE",
                "lang", "ram", lambda: [(os.path.join(B, "lang", "greek.lp"), "/usr/share/lang/greek.lp", 0o644)],
                ["X lang"]),
    # (plan item 248: the words of its menus, buttons and labels; chosen in Settings)
    "desk-el": ("1.1", "The desktop in Greek: its menus, buttons and messages (choose the language in Settings)",
                "desk", "ram", lambda: [(os.path.join(B, "desk", "el"), "/usr/share/desk/lang/el", 0o644)], []),
    "lang-we": ("1.0", "Western European languages in the console (Latin-1), and their dead keys on CTRL+SPACE",
                "lang", "ram", lambda: [(os.path.join(B, "lang", "latin1.lp"), "/usr/share/lang/latin1.lp", 0o644)],
                ["X lang"]),
    "lang-ce": ("1.0", "Central European languages in the console (Latin Extended-A), and their dead keys on CTRL+SPACE",
                "lang", "ram", lambda: [(os.path.join(B, "lang", "latin2.lp"), "/usr/share/lang/latin2.lp", 0o644)],
                ["X lang"]),
    # (desk -k loads the kernel's desktop module now, and adds itself to /etc/rc for the next boots)
    # (2.20: the screen in Mode 0, 40 columns, chosen in Settings: plan item 170)
    # (2.21: pictures in the sixteen pens of Mode 0, ctl_image16; desk is two files, desk and desk.1:
    # plan item 175)
    # (2.22: Mode 2, 80 columns in two colours with letters of eight pixels; a mode for each of the
    # four desktops; ctl_image2: plan items 171 and 177)
    # (2.23: a window's size is the user's: the whole desktop, a half or a quarter of it at the screen's
    # sides and corners, any size by its edges; EV_SIZE and ctl_place; Notepad and Files lay themselves
    # out for it: plan item 172)
    # (2.24: Terminal shows the part of its 80x24 the cursor is in when its window is smaller; Apps and
    # the file dialog have the rows that fit; EventKind.Size and Window.Place for C#: plan item 178.
    # With it: deskweb 2.3, deskmail 1.12, spreadsheet 1.9, desksb 1.3, workbench 1.3, and markdown
    # 1.14 and document 1.8 for the editor they share)
    # (2.25: a window held by its title or an edge stays as it is, and four corners show where it will
    # be: plan item 173. 2.26: a size drawn once, the change of mode, Mode 0's bytes, text: item 179)
    # (2.27: plan item 183. Terminal's shell is of the window's terminal and ends with the window;
    # deskterm @file, 16 pages; desk_run("!command") with no console; ended programs leave the
    # system's table. And of plan item 174: win_adapt, a window fitted to its desktop's mode.
    # With it: desksb 1.4, whose Run and Check go through the desktop; and markdown 1.15, document
    # 1.9, spreadsheet 1.10, deskmail 1.13 and deskweb 2.4, which say that they lay their window out
    # for its size: win_adapt)
    # (2.28: About, the file dialog and Apps fitted to their desktop's mode (item 174); a tune as the
    # desktop starts, chosen in Settings (180); a picture shown from a line on and re-made in its
    # control, for Web's pictures in the page (182: image_view, image_again); the desktop at boot:
    # desklogin and Settings' button for it (185))
    # (2.29: its module built for the LOW of base 0.9.5, whose stamp it carries: plan item 144;
    #  2.30: for that of base 0.9.6, plan items 187 and 188)
    # (2.31: text selected in the editors: win_select, EV_DRAG for the mouse held over a grid, SHIFT
    # with a cursor key as ESC [ a to d; Notepad's Edit menu and the clipboard, /tmp/.clipN: plan
    # item 190. "=command" in a start menu entry or desk_run: a program that takes the whole screen,
    # a game; the desktop waits for it and draws itself again: plan item 192.
    # With it: markdown 1.16, document 1.10, deskmail 1.14 and desksb 1.6, whose editor is the same)
    # (2.32: the desktop sleeps until its clock's minute, a key that waits or the end of a program
    #  of its own wakes it, and a large program over its memory is no longer stopped every five
    #  seconds: plan item 197. The module changed with it: a reboot loads the new one, and until
    #  then the new desk keeps its old sleeps: it asks the module what it does.)
    # (2.33: pictures that a program draws in itself, sdk/include/deskdraw.h, and a program asked
    #  before its desktop's mode changes; Files opens .scr in Paint: plan item 199)
    # (2.34: the right button told to a program, seven icons, what starts with the desktop
    #  (/usr/share/desk/auto), Zip in Files, more files opened by the program for them: plan items
    #  202 to 205; pictures, titles and scroll bars drawn faster: plan item 208)
    # (2.35: Apps has room for 72 packages; it had 40, and the last eight of 48 were not in its list)
    # (2.36: its module built for the LOW of base 0.9.8, plan item 214)
    # (2.40: Apps the same, with the list in parts: plan item 252)
    # (2.41: Files has a menu for the PC's folder: plan item 254)
    "desk": ("2.41", "A graphical desktop for 1MB of RAM and more: startx, windows, a start menu, Terminal, Files, Notepad, Apps (desk)",
             "", "ram 1024", lambda: prog(os.path.join(B, "desk", "DESK"), "/usr/bin/desk")
             + prog(os.path.join(B, "desk", "STARTX"), "/usr/bin/startx")
             + prog(os.path.join(B, "desk", "DESKLOGIN"), "/usr/bin/desklogin")
             + prog(os.path.join(B, "desk", "DESKHI"), "/usr/bin/deskhello")
             + prog(os.path.join(B, "desk", "DESKABT"), "/usr/bin/deskabout")
             + prog(os.path.join(B, "desk", "DESKSET"), "/usr/bin/desksettings")
             + prog(os.path.join(B, "desk", "DESKTSK"), "/usr/bin/desktasks")
             + prog(os.path.join(B, "desk", "DESKTERM"), "/usr/bin/deskterm")
             + prog(os.path.join(B, "desk", "DESKNOTE"), "/usr/bin/desknote")
             + prog(os.path.join(B, "desk", "DESKFILE"), "/usr/bin/deskfiles")
             + prog(os.path.join(B, "desk", "DESKOPEN"), "/usr/bin/deskopen")
             + prog(os.path.join(B, "desk", "DESKHICS"), "/usr/bin/deskhellocs")
             + prog(os.path.join(B, "desk", "DESKAPPS"), "/usr/bin/deskapps")
             + [(os.path.join(B, "desk", "kmod.bin"), "/usr/lib/desk/kmod.bin", 0o644)]
             + [(os.path.join(ROOT, "sdk", "desk", "apps", f), "/usr/share/desk/apps/" + f, 0o644)
                for f in sorted(os.listdir(os.path.join(ROOT, "sdk", "desk", "apps")))],
             ['X "/usr/bin/desk -k"']),
    "markdown": ("1.19", "Markdown: .md files written on the desktop, and their page shown as it reads (deskmd)",
                 "desk", "ram",
                 lambda: prog(os.path.join(B, "desk", "DESKMD"), "/usr/bin/deskmd")
                 + [(os.path.join(ROOT, "sdk", "desk", "markdown.app"), "/usr/share/desk/apps/markdown", 0o644)],
                 []),
    # (1.11: charts of its cells, pictures that lie over them; saved in the workbook. It wants desk 2.34:
    #  plan item 207. 1.12: a sheet that scrolls builds only the rows that came in, plan item 212)
    "spreadsheet": ("1.14", "Spreadsheet: a sheet of cells, formulas and charts on the desktop, opened and saved as "
                    ".xlsx (deskcalc); xlsx, the cells of a workbook as lines of text and back",
                    "desk", "ram",
                    lambda: prog(os.path.join(B, "desk", "DESKCALC"), "/usr/bin/deskcalc")
                    + prog(os.path.join(B, "desk", "XLSX"), "/usr/bin/xlsx")
                    + [(os.path.join(ROOT, "sdk", "desk", "calc.app"), "/usr/share/desk/apps/spreadsheet", 0o644)],
                    []),
    "calculator": ("1.0", "Calculator: standard, scientific and programmer's, with a memory and a history, on the "
                   "desktop; decimal arithmetic of 12 digits, in assembler (calculator)",
                   "desk", "ram",
                   lambda: prog(os.path.join(B, "desk", "CALCULAT"), "/usr/bin/calculator")
                   + [(os.path.join(ROOT, "sdk", "desk", "calculator.app"), "/usr/share/desk/apps/calculator", 0o644)],
                   []),
    # Paint (plan item 199); it wants desk 2.33, whose pictures it draws in
    # (1.1: the picture's own colours on the whole screen, scrview: plan item 200)
    # (1.2: it draws with the faster rectangle of plan item 208)
    "deskpaint": ("1.5", "Paint: pictures drawn on the desktop in Mode 0, 1 or 2, with colours and dither patterns, "
                  "kept as .scr screens (deskpaint, scrview)",
                  "desk", "ram",
                  lambda: prog(os.path.join(B, "desk", "DESKPNT"), "/usr/bin/deskpaint")
                  + prog(os.path.join(B, "desk", "SCRVIEW"), "/usr/bin/scrview")
                  + [(os.path.join(ROOT, "sdk", "desk", "paint.app"), "/usr/share/desk/apps/paint", 0o644)],
                  []),
    # (markdown 1.13, document 1.7: the text and the page as wide and as long as the window, plan item 172)
    # (1.11: docx reads its zip with the faster inflate that Zip has: plan item 203)
    "document": ("1.14", "Document: documents (.docx) on the desktop, written as Markdown, shown as they read "
                 "(deskdoc); docx, a document as Markdown and back",
                 "desk", "ram",
                 lambda: prog(os.path.join(B, "desk", "DESKDOC"), "/usr/bin/deskdoc")
                 + prog(os.path.join(B, "desk", "DOCX"), "/usr/bin/docx")
                 + [(os.path.join(ROOT, "sdk", "desk", "docedit.app"), "/usr/share/desk/apps/document", 0o644)],
                 []),
    # Music, the games, zip, presentations, the calendar (plan items 201 to 206); they want desk 2.34
    "deskmusic": ("1.4", "Music: tunes for the AY chip written on the desktop, exported for C++ and SuperBASIC; Player, "
                  "and play at the console, play them, .ym files and .pt3 modules",
                  "desk", "ram",
                  lambda: prog(os.path.join(B, "desk", "DESKMUS"), "/usr/bin/deskmusic")
                  + prog(os.path.join(B, "PLAY"), "/usr/bin/play") + prog(os.path.join(B, "play", "PLAYAY"), "/usr/bin/playay")
                  + prog(os.path.join(B, "play", "YMOPEN"), "/usr/bin/ymopen") + prog(os.path.join(B, "desk", "DESKPLR"), "/usr/bin/deskplayer")
                  + [(os.path.join(ROOT, "sdk", "desk", "player.app"), "/usr/share/desk/apps/player", 0o644)]
                  + [(os.path.join(B, f[:-4] + ".mus"), "/usr/share/music/" + f[:-4] + ".mus", 0o644)
                     for f in sorted(os.listdir(os.path.join(ROOT, "sdk", "music")))]
                  + [(os.path.join(ROOT, "sdk", "desk", "music.app"), "/usr/share/desk/apps/music", 0o644)],
                  []),
    "deskgames": ("1.2", "Games of the desktop: Solitaire, Mines and Chess against the program or for two "
                  "(desksol, deskmines, deskchess)",
                  "desk", "ram",
                  lambda: prog(os.path.join(B, "desk", "DESKSOL"), "/usr/bin/desksol")
                  + prog(os.path.join(B, "desk", "DESKMINE"), "/usr/bin/deskmines")
                  + prog(os.path.join(B, "desk", "DESKCHES"), "/usr/bin/deskchess")
                  + [(os.path.join(ROOT, "sdk", "desk", f + ".app"), "/usr/share/desk/apps/" + f, 0o644)
                     for f in ("solitaire", "mines", "chess")],
                  []),
    # (plan item 231; community or deskcommunity: the login. 1.1: made of community's net.h of 1.1, the rooms)
    "netchess": ("1.2", "Chess with somebody else, each at an Amstrad, over the site of LinCPC (netchess)",
                 "desk community", "ram",
                 lambda: prog(os.path.join(B, "desk", "NETCHESS"), "/usr/bin/netchess")
                 + prog(os.path.join(B, "desk", "CHESWIRE"), "/usr/bin/chesswire")
                 + [(os.path.join(ROOT, "sdk", "desk", "netchess.app"), "/usr/share/desk/apps/netchess", 0o644)],
                 []),
    "zip": ("1.4", "zip and unzip: files and directories in one file, as every PC has them; on the desktop "
            "Zip, and a button of Files (deskzip)",
            "", "ram",
            lambda: prog(os.path.join(B, "ZIP"), "/usr/bin/zip")
            + prog(os.path.join(B, "UNZIP"), "/usr/bin/unzip")
            + prog(os.path.join(B, "desk", "DESKZIP"), "/usr/bin/deskzip")
            + [(os.path.join(ROOT, "sdk", "desk", "zip.app"), "/usr/share/desk/apps/zip", 0o644)],
            []),
    "deskslides": ("1.3", "Slides: a presentation on the whole screen from a Markdown file, with pictures of Paint's "
                   "(deskslides, slides)",
                   "desk", "ram",
                   lambda: prog(os.path.join(B, "desk", "DESKSLID"), "/usr/bin/deskslides")
                   + prog(os.path.join(B, "desk", "SLIDES"), "/usr/bin/slides")
                   + [(os.path.join(ROOT, "sdk", "desk", "slides.app"), "/usr/share/desk/apps/slides", 0o644)],
                   []),
    "deskcal": ("1.3", "Calendar: days, hours and what comes every week, month or year; a window and a sound "
                "remind of them (deskcal, calwatch)",
                "desk", "ram",
                lambda: prog(os.path.join(B, "desk", "DESKCAL"), "/usr/bin/deskcal")
                + prog(os.path.join(B, "desk", "CALWATCH"), "/usr/bin/calwatch")
                + [(os.path.join(ROOT, "sdk", "desk", "calendar.app"), "/usr/share/desk/apps/calendar", 0o644),
                   (os.path.join(ROOT, "sdk", "desk", "calendar.auto"), "/usr/share/desk/auto/calendar", 0o644)],
                []),
    # (plan item 245; the menu Find of desk 2.39's Files)
    "deskfind": ("1.0", "Find: files by a part of their name or by a word in them, in a window of the desktop (deskfind)",
                 "desk", "ram", lambda: prog(os.path.join(B, "desk", "DESKFIND"), "/usr/bin/deskfind")
                 + [(os.path.join(ROOT, "sdk", "desk", "find.app"), "/usr/share/desk/apps/find", 0o644)], []),
    # (plan item 251)
    "asm": ("1.0", "An assembler for the Z80 that runs on the CPC, for programs of LinCPC and for AMSDOS",
            "", "ram", lambda: prog(os.path.join(B, "asm", "ASM"), "/usr/bin/asm")
            + [(os.path.join(ROOT, "sdk", "include", "lincpc.inc"), "/usr/include/lincpc.inc", 0o644),
               (os.path.join(ROOT, "sdk", "examples", "hello.asm"), "/usr/src/hello.asm", 0o644),
               (os.path.join(ROOT, "sdk", "examples", "bars.asm"), "/usr/src/bars.asm", 0o644)], []),
    # (plan item 250)
    "story": ("1.0", "Text adventures: plays the story files of Infocom's Z-machine, .z3 to .z8; with The last disc, a small one",
              "", "ram", lambda: prog(os.path.join(B, "story", "STORY"), "/usr/bin/story")
              + [(os.path.join(B, "story", "lastdisc.z3"), "/usr/share/story/lastdisc.z3", 0o644),
                 (os.path.join(ROOT, "sdk", "story", "story.app"), "/usr/share/desk/apps/story", 0o644)], []),
    # (plan item 247)
    "deskbook": ("1.1", "Books: a reader of .epub books that opens each where it was closed (deskbook, epub)",
                 "desk", "ram", lambda: prog(os.path.join(B, "desk", "DESKBOOK"), "/usr/bin/deskbook") + prog(os.path.join(B, "desk", "EPUB"), "/usr/bin/epub")
                 + [(os.path.join(ROOT, "sdk", "desk", "books.app"), "/usr/share/desk/apps/books", 0o644)], []),
    # (plan item 236)
    "deskcont": ("1.1", "Contacts: people, their addresses, telephones and birthdays, for Mail and Calendar too; "
                 ".vcf files in and out (deskcont)",
                 "desk", "ram",
                 lambda: prog(os.path.join(B, "desk", "DESKCONT"), "/usr/bin/deskcont")
                 + [(os.path.join(ROOT, "sdk", "desk", "contacts.app"), "/usr/share/desk/apps/contacts", 0o644)],
                 []),
    "deskmail": ("1.16", "Mail: email on the desktop, local and IMAP, over mail (deskmail)",
                 "mail desk", "ram",
                 lambda: prog(os.path.join(B, "desk", "DESKMAIL"), "/usr/bin/deskmail")
                 + [(os.path.join(ROOT, "sdk", "desk", "mail.app"), "/usr/share/desk/apps/mail", 0o644)],
                 []),
    # (2.0: the pictures of a page, GIF, in a window of their own; gifpic makes them the desktop's;
    # it wants desk 2.19, whose ctl_image shows them: plan item 169)
    # (2.1: with the desktop in Mode 0 the pictures are in colour, sixteen pens; it wants desk 2.21,
    # whose ctl_image16 shows them: plan item 175)
    # (2.2: pictures in two colours on a desktop in Mode 2, and for the mode of the desktop on the
    # screen; it wants desk 2.22: plan items 171 and 177)
    # (2.5: a picture is shown in the page, under its link, and scrolls with it; it wants desk 2.28:
    # plan item 182)
    "deskweb": ("2.11", "Web: a browser on the desktop; https, JavaScript and pictures by LinCPC Bridge on a PC, or FrogFind (deskweb, gifpic)",
                "bridge desk", "ram",
                lambda: prog(os.path.join(B, "desk", "DESKWEB"), "/usr/bin/deskweb")
                + prog(os.path.join(B, "desk", "WEBPASS"), "/usr/bin/webpass")
                + prog(os.path.join(B, "desk", "GIFPIC"), "/usr/bin/gifpic")
                + [(os.path.join(ROOT, "sdk", "desk", "web.app"), "/usr/share/desk/apps/web", 0o644)],
                []),
    # The site of LinCPC (plan item 209, docs/COMMUNITY.md): works, scores, a login with a code
    "community": ("1.1", "Community: programs, pictures, music and scores to the site of LinCPC and from it (community)",
                  "", "m4 ram", lambda: prog(os.path.join(B, "community", "COMMUNIT"), "/usr/bin/community"), []),
    "deskcommunity": ("1.2", "Community in a window of the desktop (deskcommunity)",
                      "desk", "m4 ram", lambda: prog(os.path.join(B, "community", "DESKCOMM"), "/usr/bin/deskcommunity")
                      + [(os.path.join(ROOT, "sdk", "community", "community.app"), "/usr/share/desk/apps/community", 0o644)], []),
    # LinCPC Bridge, the program on a PC (plan item 253, bridge/): where it is. What asks it for something needs this
    # (1.1: the code of the PC, and pc, for the folder that it shows: plan item 254)
    "bridge": ("1.1", "bridge: which PC of the network fetches the web, maps and mail for this Amstrad (LinCPC Bridge); pc: a folder of that PC",
               "", "m4", lambda: prog(os.path.join(B, "BRIDGE"), "/usr/bin/bridge") + prog(os.path.join(B, "PC"), "/usr/bin/pc"), []),
    "deskpc": ("1.0", "PC: a folder of the PC in a window of the desktop, by way of LinCPC Bridge (deskpc)",
               "bridge desk", "m4 ram", lambda: prog(os.path.join(B, "desk", "DESKPC"), "/usr/bin/deskpc")
               + [(os.path.join(ROOT, "sdk", "desk", "pc.app"), "/usr/share/desk/apps/pc", 0o644)], []),
    # (plan items 255 to 258)
    "ssh": ("1.0", "ssh: a shell on another machine of the network, by way of LinCPC Bridge on a PC",
            "bridge", "m4 ram", lambda: prog(os.path.join(B, "SSH"), "/usr/bin/ssh")
            + [(os.path.join(ROOT, "sdk", "bridge", "ssh.app"), "/usr/share/desk/apps/ssh", 0o644)], []),
    "ask": ("1.0", "ask: a question to a model that runs on the PC (Ollama, LM Studio) or to Claude, by way of LinCPC Bridge",
            "bridge", "m4 ram", lambda: prog(os.path.join(B, "ASK"), "/usr/bin/ask"), []),
    "deskask": ("1.0", "Assistant: a conversation with a model on the PC or with Claude in a window of the desktop (deskask)",
                "bridge desk", "m4 ram", lambda: prog(os.path.join(B, "desk", "DESKASK"), "/usr/bin/deskask")
                + [(os.path.join(ROOT, "sdk", "desk", "ask.app"), "/usr/share/desk/apps/ask", 0o644)], []),
    "davsync": ("1.0", "davsync: the calendar and the contacts kept the same as those of iCloud, Nextcloud or another server, by way of LinCPC Bridge",
                "bridge", "m4 ram", lambda: prog(os.path.join(B, "DAVSYNC"), "/usr/bin/davsync"), []),
    "pcscreen": ("1.0", "pcscreen: the screen of the PC with its mouse and its keys on the whole screen here, by way of LinCPC Bridge",
                 "bridge", "m4 ram", lambda: prog(os.path.join(B, "PCSCREEN"), "/usr/bin/pcscreen")
                 + [(os.path.join(ROOT, "sdk", "bridge", "pcscreen.app"), "/usr/share/desk/apps/pcscreen", 0o644)], []),
    # (plan item 261)
    "desklook": ("1.0", "Screen: a picture behind the windows, a screen saver, and what was open opens again (desklook)",
                 "desk", "ram", lambda: prog(os.path.join(B, "desk", "DESKLOOK"), "/usr/bin/desklook") + prog(os.path.join(B, "desk", "DESKSAVER"), "/usr/bin/desksaver")
                 + prog(os.path.join(B, "desk", "DESKAGAIN"), "/usr/bin/deskagain")
                 + [(os.path.join(ROOT, "sdk", "desk", "look.app"), "/usr/share/desk/apps/look", 0o644),
                    (os.path.join(ROOT, "sdk", "desk", "again.auto"), "/usr/share/desk/auto/again", 0o644)], []),
    # (plan item 260)
    "deskforms": ("1.0", "Forms: the tables of HellenDB as forms to fill in, and reports of them to print (deskforms)",
                  "hellendb desk", "ram", lambda: prog(os.path.join(B, "desk", "DESKFORMS"), "/usr/bin/deskforms")
                  + [(os.path.join(ROOT, "sdk", "desk", "forms.app"), "/usr/share/desk/apps/forms", 0o644)], []),
    # (plan item 259; bbsd --install puts it in /etc/svctab and makes the user bbs and the BBS's settings, /etc/bbs.conf)
    "bbs": ("1.0", "A BBS on the Amstrad: others call by telnet, for messages, private mail, files and games (bbs, service bbs start)",
            "service", "m4 ram", lambda: prog(os.path.join(B, "BBS"), "/usr/bin/bbs") + prog(os.path.join(B, "BBSD"), "/usr/bin/bbsd")
            + prog(os.path.join(B, "BBSDOOR"), "/usr/bin/bbsdoor"),
            ['X "/usr/bin/bbsd --install"']),
    "telnet": ("1.0", "telnet: calls a BBS or another machine, with files by XMODEM",
               "", "m4 ram", lambda: prog(os.path.join(B, "TELNET"), "/usr/bin/telnet")
               + [(os.path.join(ROOT, "sdk", "bbs", "telnet.app"), "/usr/share/desk/apps/telnet", 0o644)], []),
    # OpenStreetMap, drawn by the bridge (plan item 225, docs/MAPS.md)
    "deskmaps": ("1.1", "Maps: OpenStreetMap on the desktop, by way of LinCPC Bridge on a PC (deskmaps)",
                 "bridge desk", "m4 ram", lambda: prog(os.path.join(B, "desk", "DESKMAPS"), "/usr/bin/deskmaps")
                 + [(os.path.join(ROOT, "sdk", "desk", "maps.app"), "/usr/share/desk/apps/maps", 0o644)], []),
    # (plan item 237)
    "desknews": ("1.2", "News and Weather: what the feeds tell, and a week's forecast, by way of LinCPC's site (desknews, deskwthr)",
                 "desk", "m4 ram", lambda: prog(os.path.join(B, "desk", "DESKNEWS"), "/usr/bin/desknews") + prog(os.path.join(B, "desk", "DESKWTHR"), "/usr/bin/deskwthr")
                 + [(os.path.join(ROOT, "sdk", "desk", "news.app"), "/usr/share/desk/apps/news", 0o644),
                    (os.path.join(ROOT, "sdk", "desk", "weather.app"), "/usr/share/desk/apps/weather", 0o644)], []),
    # SuperBASIC (plan items 155-157, docs/SUPERBASIC.md)
    # (1.1: the map editor in sbsprite; sb's statements of a loop in assembly, three times as fast;
    #  1.2: help.txt made of sdk/sb/help.src, as desksb's book is;
    #  1.3: windows on the desktop from a program, plan item 186: window, wlabel, wbutton ... event)
    # (1.4: sb -w waits for one key, not two, behind a picture: plan item 195; 1.5: a program is
    #  read three to four times faster: plan item 196; 1.6: sb says that its code may be kept in
    #  memory between its starts, lcc --keep, which base 0.9.7 does: plan item 198. It runs on
    #  an older base as before)
    # (1.7: gmusic begins its three voices together: plan item 201; 1.9: sbc, the compiler, and
    #  sbrt, what it makes programs of; else on one line; CTRL+C ends any program: plan item 240)
    "superbasic": ("1.10", "SuperBASIC, a BASIC for games: sb runs a program (text, a screen of its own with pictures, "
                   "sprites, tiles and sound, or windows on the desktop), sbc makes machine code of it, sbsprite draws its "
                   "sprites in Mode 0, 1 or 2",
                   "", "ram",
                   lambda: prog(os.path.join(B, "sb", "SB"), "/usr/bin/sb")
                   + prog(os.path.join(B, "sb", "SBSPRITE"), "/usr/bin/sbsprite")
                   + prog(os.path.join(B, "sb", "SBC"), "/usr/bin/sbc")
                   + [(os.path.join(B, "sb", "sbrt"), "/usr/share/sb/sbrt", 0o644)]
                   + [(os.path.join(B, "sb", "help.txt"), "/usr/share/sb/help.txt", 0o644)]
                   + [(os.path.join(ROOT, "sdk", "sb", "examples", f), "/usr/share/sb/examples/" + f, 0o644)
                      for f in sorted(os.listdir(os.path.join(ROOT, "sdk", "sb", "examples")))],
                   []),
    # (1.2: sbhelp, the help as a book of pages with links, an index and a search; it wants desk 2.18)
    # (1.5: the help folds to its window, the short hints; the desktop's words in the help, and a
    #  program of them in the start menu: Guess the number, under Games)
    # (1.6: the Edit menu, text selected and the clipboard; in the help a Copy button above a
    #  program's lines: plan items 190, 191. The sprite editor in the start menu: item 192)
    # (1.7: Run gives a program that draws the whole screen: plan item 195; 1.8: Check looks for
    #  its answer seldom: plan item 196; 1.9: it does not look at all, the check's script wakes it:
    #  plan item 197; 1.11: Compile: plan item 240; 1.12: Window, the designer of windows: item 249)
    "desksb": ("1.12", "SuperBASIC on the desktop: an editor with words completed with TAB, Run, Check and Compile "
               "(desksb), a designer of windows (deskform), and the help, a book of pages with links and a search (sbhelp)",
               "superbasic desk", "ram",
               lambda: prog(os.path.join(B, "desk", "DESKSB"), "/usr/bin/desksb")
               + prog(os.path.join(B, "desk", "SBHELP"), "/usr/bin/sbhelp")
               + prog(os.path.join(B, "desk", "DESKFORM"), "/usr/bin/deskform")
               + [(os.path.join(ROOT, "sdk", "desk", "sbform.app"), "/usr/share/desk/apps/sbform", 0o644)]
               + [(os.path.join(B, "sb", "HELP.HLP"), "/usr/share/sb/help.hlp", 0o644)]
               + [(os.path.join(ROOT, "sdk", "desk", "sbedit.app"), "/usr/share/desk/apps/superbasic", 0o644)]
               + [(os.path.join(ROOT, "sdk", "desk", "sbhelp.app"), "/usr/share/desk/apps/sbhelp", 0o644)]
               + [(os.path.join(ROOT, "sdk", "desk", "sbguess.app"), "/usr/share/desk/apps/sbguess", 0o644)]
               + [(os.path.join(ROOT, "sdk", "desk", "sbsprite.app"), "/usr/share/desk/apps/sbsprite", 0o644)],
               []),
    "desksnake": ("1.1", "Snake on the desktop: the game in a window of its own (desksnake)",
                  "desk", "ram",
                  lambda: prog(os.path.join(B, "desk", "DESKSNAKE"), "/usr/bin/desksnake")
                  + [(os.path.join(ROOT, "sdk", "desk", "snake.app"), "/usr/share/desk/apps/snake", 0o644)],
                  []),
    "workbench": ("1.5", "HellenDB Workbench: the databases of HellenDB on the desktop, their tables, SQL (workbench)",
                  "hellendb desk", "ram",
                  lambda: prog(os.path.join(B, "WORKBNCH"), "/usr/bin/workbench")
                  + [(os.path.join(ROOT, "sdk", "hellendb", "workbench.app"), "/usr/share/desk/apps/workbench", 0o644)],
                  []),
    # (1.1: fm.cpp and snake.cpp as they are since plan item 194; 1.2: fm.cpp of item 214;
    #  1.3: refs.c, over.c and over2.c, item 222)
    "src": ("1.3", "The sample sources of the SDK, for cc, in /usr/src",
            "", "", srcs, []),
}


# The groups of cpk 1.9 (plan item 210: cpk install @games, and the menu of cpk alone): name, title, its
# packages. INDEX has them as a T line each in its first block ("T games Games") and a G line in the
# block of every package ("G desktop tools"); an older cpk passes over both. A package may be in two.
GROUPS = [
    ("desktop", "The desktop and its accessories", "desk calculator deskfind deskpaint deskmusic desklook zip dsk backup"),
    ("office", "Office: texts, sheets, slides, calendar", "markdown spreadsheet document deskslides deskcal deskcont deskbook deskforms print"),
    ("internet", "Internet: web, mail, IRC, ssh", "bridge browse community curl mail irc telnet bbs ssh sshd mcp webshare webscreen deskweb deskmail deskcommunity deskmaps desknews deskpc ask deskask davsync pcscreen"),
    ("games", "Games", "story blocks bricks boxes snake snakecs comet cometcs vrouves vrouves2 cpcrun deskgames desksnake netchess"),
    ("devel", "Programming: C, C++, C#, BASIC, SQL",
     "cc code csc asm superbasic desksb hellendb workbench hello src"),
    ("tools", "Tools for the console", "fm joe more utils man print dsk backup hwtest neofetch service editmd editmdcs zip"),
    ("languages", "Languages of the console and of the desktop", "lang lang-el desk-el lang-we lang-ce"),
]
NO_GROUP = {"cpk", "base", "linpk"}     # (the system's own)


def groups(name):
    return [g for g, _, members in GROUPS if name in members.split()]


def wants(name):
    """Q's words of the machine, and the K of RAM without which the package is of no use (M in INDEX)."""
    words = PACKAGES[name][3].split()
    return " ".join(w for w in words if not w.isdigit()), next((w for w in words if w.isdigit()), "")


def control(name):
    ver, desc, needs, _, _, extra = PACKAGES[name]
    machine = wants(name)[0]
    lines = ["P " + name, "V " + ver, "D " + desc]
    if needs:
        lines.append("N " + needs)
    if machine:
        lines.append("Q " + machine)
    return "\n".join(lines + extra) + "\n"


def build(name):
    """The bytes of the package, and what its files take once installed."""
    files = PACKAGES[name][4]()
    if len(files) > 40:
        sys.exit("mkrepo: %s: %d files, cpk takes 40 at most" % (name, len(files)))
    if max([0] + [len(f[1]) for f in files]) > 39 or sum(len(f[1]) + 1 for f in files) > 1000:
        sys.exit("mkrepo: %s: a path over 39 letters, or over 1000 of them in all its files" % name)
    for line in PACKAGES[name][5]:      # (cpk runs an X line as sh -c LINE, and sh -c takes one word:
        cmd = line[2:]                  # unquoted, `ram -i` ran as `ram`, cpk 1.4)
        if line[:2] in ("X ", "Y ") and " " in cmd and not (cmd[0] == '"' and cmd[-1] == '"'):
            sys.exit("mkrepo: %s: %r has more than one word: put it in quotes" % (name, line))
    ctl = control(name).encode()
    out = bytearray(b"LPK\x01") + len(ctl).to_bytes(2, "little") + ctl
    total = 0
    seen = set()
    for src, dest, mode in files:
        data = open(src, "rb").read()
        name14 = dest.rsplit("/", 1)[1]
        if len(name14) > 13 or not dest.startswith("/") or dest in seen:
            sys.exit("mkrepo: %s: not a path a package can hold (names up to 13 characters, one of each)" % dest)
        if len(data) > 65535:
            sys.exit("mkrepo: %s is larger than a file of LinCPC" % src)
        seen.add(dest)
        out += dest.encode() + b"\0" + mode.to_bytes(2, "little") + len(data).to_bytes(3, "little") + data
        total += len(data)
    out += b"\0"
    return bytes(out), total


def crc(data):
    return "%08x" % (zlib.crc32(data) & 0xFFFFFFFF)


def pieces(data):
    return [data[i:i + PART] for i in range(0, len(data), PART)] or [b""]


def suffix(i):
    return ".lpk" if i == 0 else ".lp%d" % i


def write_index(d, blocks, sumname, pad=lambda t: t):
    sums = ""
    for k in range(0, len(blocks), IN_PART):
        text = "\n".join(blocks[k:k + IN_PART]).encode()
        open(os.path.join(d, "INDEX" + (".%d" % (k // IN_PART + 1) if k else "")), "wb").write(pad(text))
        sums += crc(text) + "\n"
    open(os.path.join(d, sumname), "wb").write(pad(sums.encode()))


def limits():
    """What cpk and Apps have room for (sdk/cpk/catalog.h), and what an older cpk must find in the first part."""
    text = open(os.path.join(ROOT, "sdk", "cpk", "catalog.h")).read()
    items, pairs = (int(re.search(n + r" = (\d+)", text).group(1)) for n in ("NITEM", "NNEED"))
    needs = [w for p in PACKAGES.values() for w in p[2].split()]
    if len(PACKAGES) > items or len(needs) > pairs or sum(len(w) + 1 for w in set(needs)) > 1000:
        sys.exit("mkrepo: %d packages that need %d others: more than sdk/cpk/catalog.h has room for" % (len(PACKAGES), len(needs)))
    for name in ("cpk", "desk"):
        if name not in list(PACKAGES)[:IN_PART]:
            sys.exit("mkrepo: %s has to be among the first %d: a cpk before 1.10 sees no others" % (name, IN_PART))


def record(data):                       # a CP/M text: whole records, #1A to the end
    data = data.replace(b"\r", b"")
    return data + b"\x1a" * (-len(data) % 128 or (128 if not data else 0))


def clean(d):
    os.makedirs(d, exist_ok=True)
    for old in os.listdir(d):
        p = os.path.join(d, old)
        if os.path.isfile(p):
            os.remove(p)


# programs of the desktop that have no entry in the start menu (the others are found by theirs)
DESKTOP = {"/usr/bin/deskhellocs"}
BINS = ("/bin/", "/sbin/", "/usr/bin/", "/usr/sbin/")


def programs(name):
    """The package's programs, each with its kind: (name, "desk") for a program of the desktop (one
    that an entry of the start menu runs, /usr/share/desk/apps, or of DESKTOP), (name, "term") for
    one of the terminal. INDEX gives them as B lines, which Apps (deskapps) and cpk list and show."""
    files = PACKAGES[name][4]()
    menu = set()
    for src, d, _ in files:
        if d.startswith("/usr/share/desk/apps/"):
            run = open(src, "rb").read().decode(errors="replace").split("\n")
            if len(run) > 1 and run[1].split():
                menu.add(run[1].split()[0])
    out = []
    for _, d, mode in files:
        if mode & 0o111 and d.startswith(BINS) and "/" not in d[d.index("bin/") + 4:] and not d.endswith(".1"):
            out.append((os.path.basename(d), "desk" if d in menu or d in DESKTOP else "term"))
    return out


def kind(name):
    """K desk: the package brings programs of the desktop; K term: not (the package as a whole, for
    the Apps of desk 1.4, which knew no B lines). cpk passes over lines it does not know."""
    return "desk" if any(k == "desk" for _, k in programs(name)) else "term"


def block(name, data, inst, files, first=()):
    """its lines in INDEX; first: the packages of all of it, when this is the first one"""
    ver, desc, needs = PACKAGES[name][:3]
    machine, ram = wants(name)
    lines = ["P " + name, "V " + ver, "D " + desc]
    if needs:
        lines.append("N " + needs)
    if machine:
        lines.append("Q " + machine)
    if ram:
        lines.append("M " + ram)
    if groups(name):
        lines.append("G " + " ".join(groups(name)))
    lines += ["T %s %s" % (g, title) for g, title, _ in GROUPS if any(g in groups(p) for p in first)]
    lines += ["K " + kind(name)] + ["B %s %s" % p for p in programs(name)]
    lines += ["S %d" % len(data), "I %d" % inst, "H " + crc(data), "F " + " ".join(files)]
    return "\n".join(lines) + "\n"


def main():
    args = sys.argv[1:]
    if "--repo" in args:
        d = args[args.index("--repo") + 1]
        clean(d)
        clean(os.path.join(d, "pkgs"))
        blocks = []
        for name in PACKAGES:
            if not groups(name) and name not in NO_GROUP:
                sys.exit("mkrepo: %s is in none of the GROUPS (nor in NO_GROUP)" % name)
        limits()
        for g, _, members in GROUPS:
            for name in members.split():
                if name not in PACKAGES:
                    sys.exit("mkrepo: group %s: no package %s" % (g, name))
        for name in PACKAGES:
            data, inst = build(name)
            files = []
            for i, piece in enumerate(pieces(data)):
                f = "pkgs/%s_%s%s" % (name, PACKAGES[name][0], suffix(i))
                open(os.path.join(d, f), "wb").write(piece)
                files.append(f)
            blocks.append(block(name, data, inst, files, () if blocks else PACKAGES))
        write_index(d, blocks, "INDEX.sum")
        print("mkrepo: %d packages in %s" % (len(blocks), d))
        return
    d = args[args.index("--disc") + 1]
    raw = args[args.index("--raw") + 1:] if "--raw" in args else []
    names = [a for a in args[:args.index("--raw")] if a not in ("--disc", d)] if raw else \
        [a for a in args if a not in ("--disc", d)]
    clean(d)
    blocks = []
    for name in names:
        if name not in PACKAGES:
            sys.exit("mkrepo: no package %s" % name)
        data, inst = build(name)
        files = []
        for i, piece in enumerate(pieces(data)):
            f = name.upper() + suffix(i).upper()
            open(os.path.join(d, f), "wb").write(piece)
            files.append(f.lower())
        blocks.append(block(name, data, inst, files, () if blocks else names))
    write_index(d, blocks, "INDEX.SUM", record)
    for f in raw:
        n = os.path.basename(f)
        if not re.fullmatch(r"[A-Za-z0-9_-]{1,8}(\.[A-Za-z0-9]{1,3})?", n):
            sys.exit("mkrepo: %s is not a name a floppy can hold (8.3)" % n)
        data = open(f, "rb").read()
        text = not data[:2] == b"LX" and b"\0" not in data
        open(os.path.join(d, n.upper()), "wb").write(record(data) if text else data)
    print("mkrepo: %s in %s" % (", ".join(names), d))


if __name__ == "__main__":
    main()
