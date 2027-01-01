#!/usr/bin/env python3
"""Test cpk, the package manager (sdk/cpk/cpk.cpp, pkmanager.md), in the 576K emulator.

    python3 tests/cpk.py              (or: make test-cpk)
    python3 tests/cpk.py groups       the groups and the menu alone (plan item 210)

The emulator has no network, so the repositories are discs, as tools/mkrepo.py
makes them (cpk -s /media/fd0 ...). Packages of the test's own, built with
mkrepo's functions:

    disc A (a copy of the boot disc, with CPK):
        tone 1.0    /usr/bin/tone (the hello program), /etc/tone.conf (a configuration
                    file: C), /usr/share/tone/old.txt
        ttwo 1.0    needs tone
        tbig        needs an M4 Board, which the emulator has not
        tbad        INDEX gives it a wrong CRC-32
    disc B:
        tone 1.1    a new tone.conf and no old.txt
        tpieces     64K: two pieces, the first of which ends in #1A, which a floppy takes away

What is checked: list, search, show (with what kind its programs are); install with what a package needs, in order;
"already the newest version"; remove refused while another package needs it; a
machine that lacks what a package needs; a damaged package leaves nothing behind;
upgrade keeps a configuration file that root changed (and writes .new beside it) and
takes away what the new version no longer has; a package in pieces; update of a disc
source; remove and remove --purge.

The groups of packages and the menu that cpk alone shows (plan item 210) have a disc of their own:
groups(), below.
"""
import os, re, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
BUILD = os.path.join(ROOT, "build", "cpktest")
bad = 0
ONLY = sys.argv[1:]


def check(what, ok, show=None):
    global bad
    print("%s %s" % ("ok:  " if ok else "FAIL:", what))
    if not ok:
        bad += 1
        if show:
            print(show() if callable(show) else show)
    return ok


def make_disc(path, packages, base=None, damage=(), groups=()):
    """A disc with a repository of these packages: {name: (version, desc, needs, machine, files, control)}."""
    import mkrepo
    mkrepo.GROUPS[:] = groups
    work = tempfile.mkdtemp(prefix="cpkdisc")
    try:
        mkrepo.PACKAGES.clear()
        mkrepo.PACKAGES.update(packages)
        sys.argv = ["mkrepo", "--disc", work] + list(packages)
        mkrepo.main()
        if damage:                      # a wrong CRC in INDEX for these
            text = open(os.path.join(work, "INDEX"), "rb").read().decode()
            blocks = text.split("\n\n")
            for i, b in enumerate(blocks):
                if any(b.startswith("P %s\n" % d) for d in damage):
                    blocks[i] = "\n".join(("H 0badc0de" if l.startswith("H ") else l) for l in b.split("\n"))
            text = "\n\n".join(blocks).rstrip("\x1a")
            raw = text.encode()
            open(os.path.join(work, "INDEX"), "wb").write(mkrepo.record(raw))
            open(os.path.join(work, "INDEX.SUM"), "wb").write(mkrepo.record((mkrepo.crc(raw) + "\n").encode()))
        if base:
            shutil.copy(base, path)
        else:
            if os.path.exists(path):
                os.remove(path)
            subprocess.run(["iDSK", path, "-n"], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        for f in sorted(os.listdir(work)):
            subprocess.run(["iDSK", path, "-i", os.path.join(work, f), "-t", "2"], check=True,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    finally:
        shutil.rmtree(work, ignore_errors=True)


def groups(work):
    """cpk group, @GROUP in install, remove and list, and the menu, with packages of two groups on a disc"""
    import cc as cctest
    from cpctest import K_UP as UP, K_DOWN as DOWN, K_LEFT as LEFT
    until = cctest.until

    def text(n):
        p = os.path.join(work, n)
        open(p, "w").write(n + "\n")
        return p

    def pk(name, ver="1.0", needs="", machine="", desc=None):
        return (ver, desc or "The package %s of the test" % name, needs, machine,
                lambda: [(text(name + ver), "/usr/share/%s.txt" % name, 0o644)], [])

    old = {"gone": pk("gone"), "gtwo": pk("gtwo", "0.9")}
    new = {"glib": pk("glib"), "gone": pk("gone"), "gtwo": pk("gtwo", needs="glib gone"),
           "gbig": pk("gbig", machine="ram 4096"), "gdep": pk("gdep", needs="gbig"),
           "gboth": pk("gboth", desc="One of two groups, with a description that is a good deal longer than a row of the menu has room for"),
           "gcard": pk("gcard", machine="m4"), "gtool": pk("gtool")}
    title = [("games", "Games of the test", "gone gtwo gbig gdep gboth"), ("tools", "Its tools", "gboth gcard gtool")]
    a, b = os.path.join(BUILD, "ga.dsk"), os.path.join(BUILD, "gb.dsk")
    boot = os.path.join(BUILD, "gboot.dsk")
    shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), boot)
    make_disc(a, old)
    make_disc(b, new, groups=title)
    s = cctest.login(boot)

    def screen():
        return "\n".join(s.screen())

    def rows():
        return [r.rstrip() for r in s.screen()]

    def waits(text, frames=6000):
        for _ in range(frames // 10):
            s.frames(10)
            if text in screen():
                return True
        return False

    def key(k, frames=60):
        s.press(ord(k) if isinstance(k, str) else k)
        s.frames(frames)

    def row(name):                      # the line of the menu with that text
        return next((r for r in rows() if name in r), "")

    ok = until(s, "cp /media/fd0/cpk /usr/bin/cpk; chmod 755 /usr/bin/cpk", "g0")
    cctest.swap(s, a)
    ok = ok and until(s, "cpk -y -s /media/fd0 install gone gtwo", "g1", 9000)
    check("a list without groups: two packages installed", ok and "gtwo 0.9 is installed" in screen(), screen)
    until(s, "cpk -s /media/fd0 group", "g1b")
    check("cpk group says that it has none", "has no groups" in screen(), screen)
    cctest.swap(s, b)
    ok = until(s, "cpk -s /media/fd0 group", "g2")
    check("cpk group: the groups, their titles, how many packages, how many are installed",
          ok and "@games      Games of the test (5 packages, 2 installed)" in screen()
          and "@tools      Its tools (3 packages, 0 installed)" in screen(), screen)
    ok = until(s, "cpk -s /media/fd0 list @games", "g3")
    check("cpk list @games: its packages and no others", ok and all(n + " 1.0" in screen() for n in ("gone", "gtwo", "gbig", "gdep", "gboth"))
          and "gtool 1.0" not in screen() and "glib 1.0" not in screen(), screen)
    ok = until(s, "cpk -s /media/fd0 group tools", "g4")
    check("cpk group tools: the same for that one", ok and "gtool 1.0" in screen() and "gboth 1.0" in screen()
          and "gone 1.0" not in screen(), screen)
    ok = until(s, "cpk -s /media/fd0 show gboth", "g5")
    check("cpk show: the groups it is in", ok and "Groups: games tools" in screen(), screen)
    ok = until(s, "cpk -y -s /media/fd0 install @nothing", "g6")
    check("a group that is none", not ok and "no group nothing" in screen(), screen)
    ok = until(s, "cpk -y -s /media/fd0 install @games", "g7", 12000)
    check("install @games: what is not there or older, with what it needs; not what this machine cannot use",
          ok and "Left out, not for this machine: gbig gdep" in screen()
          and "3 to install: glib 1.0 gtwo 1.0 gboth 1.0" in screen() and "gboth 1.0 is installed" in screen(), screen)
    ok = until(s, "cat /usr/share/gtwo.txt /usr/share/glib.txt /usr/share/gboth.txt", "g8")
    check("their files are there", ok and "gtwo1.0" in screen() and "glib1.0" in screen() and "gboth1.0" in screen(), screen)
    ok = until(s, "cpk -y -s /media/fd0 install games", "g9")
    check("install games: a group's name will do, and nothing is left of it", ok and "Of games nothing is left to install" in screen(), screen)
    ok = until(s, "cpk -y -s /media/fd0 remove @games", "g10", 9000)
    check("remove @games: what is installed of it, and not glib, which is of no group",
          ok and "3 to remove: gone gtwo gboth" in screen(), screen)
    ok = until(s, "cpk list --installed", "g11")
    check("glib stays", ok and "glib 1.0" in screen() and "gone 1.0" not in screen(), screen)
    until(s, "cpk -y -s /media/fd0 install gcard", "g12")
    check("a package for an M4 Board is refused", "it needs an M4 Board" in screen(), screen)
    ok = until(s, "cpk -y -s /media/fd0 install gdep", "g13", 9000)
    check("one for more RAM can be installed by its name: cpk says what it wants", ok and "gbig is for 4096K of RAM: this machine has" in screen()
          and "gdep 1.0 is installed" in screen(), screen)
    until(s, "cpk -y remove gbig gdep glib", "g14", 9000)
    until(s, "cpk -s /media/fd0 > /tmp/u; cat /tmp/u; rm /tmp/u", "g15")
    check("cpk alone, not on a terminal: how it is called", "usage: cpk" in screen() and "install @games" in screen(), screen)

    # ---- the menu
    s.line("clear; cpk -s /media/fd0; echo m1=$?", settle=0)
    ok = waits("SPACE choose")
    s.frames(40)
    want = ["%-48s%d packages" % (" [ ] " + n, k) for n, k in (("Games of the test", 3), ("Its tools", 2), ("All the packages", 5))]
    got = rows()
    check("cpk alone: the groups, and all the packages; those that this machine cannot use are not counted",
          ok and got[1].startswith(" cpk   The packages of LinCPC, in groups") and [r for r in got if r.startswith(" [ ] ")] == want
          and " Nothing is chosen yet." in got, screen)
    mem = None                          # (its stack: filled now, looked at after an installation)
    data = next(int(m.group(1)) for m in [re.search(r"data (\d+)", l) for l in [subprocess.run(
        [sys.executable, "tools/lcc.py", "sdk/cpk/cpk.cpp", "-o", os.path.join(BUILD, "CPK"), "-I", "build/cpk", "--pages", "60", "--small"],
        cwd=ROOT, capture_output=True, text=True).stdout]])
    for k in range(24):
        e = s.cpc.read_ram(s.sym["PROCTAB"] + 64 * k, 64)
        if e[0] not in (0, 5) and e[52:60].split(b"\0")[0] == b"cpk":
            mem = 0x8000 + e[12] * 256 + 56 + data
            s.cpc.write_ram(mem, b"\xa5" * ((e[8] | e[9] << 8) - 40 - mem))
    key(" ")
    check("SPACE on a group: all of it, and what it needs is counted", row("Games of the test").startswith(" [+] ")
          and row("Its tools").startswith(" [+] ") and " To install: 3 and 1 they need, " in screen(), screen)
    shown = rows()
    key("\r", 100)
    got = rows()
    check("RETURN: its packages, chosen; what this machine lacks", got[1] == " cpk   Games of the test"
          and row(" gone ") == " [+] gone          1.0    The package gone of the test"
          and row(" gbig ") == "     gbig          1.0    needs more RAM" and row(" gdep ") == "     gdep          1.0    needs gbig"
          and row(" gboth ").endswith("...") and 60 < len(row(" gboth ")) < 80, screen)
    key(LEFT, 100)
    check("the cursor's left: the groups again, as they were", rows() == shown, lambda: (screen(), shown))
    key(" ")
    check("SPACE once more: none of it", row("Games of the test").startswith(" [ ] ") and " Nothing is chosen yet." in rows(), screen)
    key("g")
    check("G with nothing chosen: it says so", "Nothing is chosen: SPACE chooses" in screen(), screen)
    key("\r", 100)
    key(DOWN)
    key(" ")
    check("one package, and the two that it needs", row(" gtwo ").startswith(" [+] ") and row(" gone ").startswith(" [ ] ")
          and " To install: 1 and 2 they need, " in screen(), screen)
    key(DOWN)
    key(" ")
    check("one that is not for this machine: it says so", "gbig is not for this machine" in screen() and " To install: 1 and 2 " in screen(), screen)
    key("\r")
    ok = waits("-- a key")
    check("RETURN: all about a package", ok and "Package: gbig" in screen() and "Installed: no" in screen(), screen)
    key(" ", 100)
    check("and the menu again", row(" gtwo ").startswith(" [+] ") and " To install: 1 and 2 " in screen(), screen)
    key("g")
    ok = waits("Go on?")
    check("G: what cpk install says, and its question", ok and "3 to install: glib 1.0 gone 1.0 gtwo 1.0" in screen(), screen)
    s.line("n")
    ok = waits("-- a key")
    key(" ", 100)
    check("no: the menu, with what was chosen", ok and row(" gtwo ").startswith(" [+] "), screen)
    key("g")
    waits("Go on?")
    s.line("")
    ok = waits("-- a key", 12000)
    check("yes: they are installed", ok and "gtwo 1.0 is installed" in screen(), screen)
    key(" ", 60)
    ok = waits("SPACE choose")
    s.frames(40)
    check("the menu again: they are there, nothing is chosen", ok and row(" gtwo ").startswith(" [*] ")
          and row(" gone ").startswith(" [*] ") and " Nothing is chosen yet." in rows(), screen)
    left = 0
    if mem:
        got = bytes(s.cpc.read_ram(mem, 4000))
        while left < len(got) and got[left] == 0xA5:
            left += 1
    check("its stack never came near its data: %d bytes untouched between them" % left, left >= 250)
    key("r")
    check("R on one that is installed: to be removed", any(r.startswith(" [-] ") for r in rows()) or "is not installed" in screen(), screen)
    key(UP)
    key(UP)
    key("r")
    n = sum(r.startswith(" [-] ") for r in rows())
    check("and the sum", n and " To remove: %d." % n in rows(), screen)
    key("q")
    check("Q with something chosen: it asks", "Leave, and nothing of what is chosen is done? (y/n)" in screen(), screen)
    key("n")
    key(LEFT, 100)
    check("a group with something to remove", row("Games of the test").startswith(" [-] ") and row("Games of the test").endswith("3 packages, 2 here"), screen)
    key("r")
    check("R on a group: all that is installed of it", " To remove: 2." in rows(), screen)
    key("g")
    ok = waits("Go on?")
    s.line("y")
    ok = ok and waits("-- a key")
    check("G: they are removed", ok and "gone is removed" in screen() and "gtwo is removed" in screen(), screen)
    key(" ", 60)
    waits("SPACE choose")
    s.frames(40)
    key("q")
    ok = waits("m1=0", 600)
    check("Q: the console again, in order", ok and until(s, "echo back; ls /tmp", "m2") and "cpi" not in screen(), screen)
    until(s, "cat /var/lib/cpk/status", "m3")
    check("what is installed is written down", "glib 1.0" in screen() and "gtwo" not in screen(), screen)
    # a newer version, more packages than a screen has, and somebody who is not root
    cctest.swap(s, a)
    until(s, "cpk -y -s /media/fd0 install gone gtwo", "m4", 9000)
    many = dict(new, **{"tp%02d" % k: pk("tp%02d" % k) for k in range(30)})
    c = os.path.join(BUILD, "gc.dsk")
    make_disc(c, many, groups=title)
    cctest.swap(s, c)
    s.line("clear; cpk -s /media/fd0; echo m5=$?", settle=0)
    waits("SPACE choose", 9000)
    s.frames(40)
    key("u")
    check("U: what has a newer version", "What has a newer version is chosen" in screen() and " To install: 1, " in screen(), screen)
    key(DOWN)
    key(DOWN)
    key("\r", 120)
    for _ in range(37):
        key(DOWN, 30)
    s.frames(60)
    last = rows()
    check("all the packages, 38 of them: the cursor goes to the last", "tp29" in screen() and "gone" not in screen(), screen)
    key("b")
    key("b")
    key("b", 100)
    check("B, three times: the first screen", " gtwo " in screen() and row(" gtwo ").startswith(" [+] ") and "tp29" not in screen(), screen)
    key("f")
    key("f")
    key("f", 100)
    check("F: the last again, the same rows", rows() == last, lambda: (screen(), last))
    key(LEFT, 60)
    key("q")
    key("y")
    waits("m5=0", 600)
    s.fkey(2)
    s.frames(100)
    s.line("guest")
    s.frames(60)
    s.line("guest")
    s.frames(100)
    s.line("clear; cpk -s /media/fd0; echo m6=$?", settle=0)
    ok = waits("SPACE choose", 9000)
    s.frames(40)
    key(" ")
    key("g")
    check("somebody who is not root may look, and is told", ok and "Only root changes what is installed: sudo cpk" in screen(), screen)
    key("q")
    key("y")
    check("and leave", waits("m6=0", 600), screen)


def main():
    import cpctest
    import cc as cctest
    os.makedirs(BUILD, exist_ok=True)
    work = tempfile.mkdtemp(prefix="cpktest")
    try:
        def text(name, data):
            p = os.path.join(work, name)
            open(p, "wb").write(data.encode() if isinstance(data, str) else data)
            return p
        hello = os.path.join(ROOT, "build", "HELLO")
        import mkrepo
        real = dict(mkrepo.PACKAGES)        # (make_disc puts the test's own in their place)
        groups(work)
        if "groups" in ONLY:            # (make_disc has its own sys.argv)
            return 1 if bad else 0
        v1 = {
            "tone": ("1.0", "The first test package", "", "",
                     lambda: [(hello, "/usr/bin/tone", 0o755), (text("c1", "colour=red\n"), "/etc/tone.conf", 0o644),
                              (text("old", "old file\n"), "/usr/share/tone/old.txt", 0o644)], ["C /etc/tone.conf"]),
            "ttwo": ("1.0", "A second one, which needs the first", "tone", "",
                     lambda: [(text("two", "two\n"), "/usr/share/ttwo/readme.txt", 0o644)], []),
            "tbig": ("1.0", "One for a machine with an M4 Board", "", "m4",
                     lambda: [(text("big", "big\n"), "/usr/share/tbig.txt", 0o644)], []),
            "tbad": ("1.0", "A damaged one", "", "",
                     lambda: [(hello, "/usr/bin/tbad", 0o755)], []),
        }
        v2 = {
            "tone": ("1.1", "The first test package, again", "", "",
                     lambda: [(hello, "/usr/bin/tone", 0o755), (text("c2", "colour=blue\n"), "/etc/tone.conf", 0o644)],
                     ["C /etc/tone.conf"]),
            "tpieces": ("1.0", "A package in two pieces", "", "",
                        lambda: [(text("p1", b"\x1a" * 32000), "/usr/share/p1", 0o644),
                                 (text("p2", b"\x1a" * 32000), "/usr/share/p2", 0o644)], []),
            "tlater": ("1.0", "One that needs what only the other disc has", "ttwo", "",
                       lambda: [(text("later", "later\n"), "/usr/share/tlater.txt", 0o644)], []),
            "tnever": ("1.0", "One that needs what there is nowhere", "tone tnowhere", "",
                       lambda: [(text("never", "never\n"), "/usr/share/tnever.txt", 0o644)], []),
            # (commands: X after it is installed, Y before it is removed)
            "truns": ("1.0", "One that has commands run", "", "",
                      lambda: [(text("r1", "one\n"), "/usr/share/truns.txt", 0o644)],
                      ['X "echo first >> /tmp/ran"', 'Y "echo bye >> /tmp/ran"', 'X "echo second >> /tmp/ran"', "X /usr/bin/tnone"]),
        }
        a = os.path.join(BUILD, "a.dsk")
        b = os.path.join(BUILD, "b.dsk")
        boot = os.path.join(BUILD, "boot.dsk")
        shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), boot)
        cpctest.disc_remove(boot, "FM", "NEOFETCH", "SERVICE")
        make_disc(a, v1, base=boot, damage=("tbad",))
        make_disc(b, v2)
        for d in (a, b):
            if cpctest.disc_free(d)[0] < 0:
                sys.exit("FAIL: the test disc is full")
        s = cctest.login(a)
        until = cctest.until

        def screen():
            return "\n".join(s.screen())

        ok = until(s, "cp /media/fd0/cpk /usr/bin/cpk", "cp") and until(s, "chmod 755 /usr/bin/cpk", "ch")
        check("cpk comes from the boot disc", ok, screen)
        ok = until(s, "cpk -s /media/fd0 list", "l1")
        check("list: the four packages of the disc", ok and all(n + " 1.0" in screen() for n in v1), screen)
        check("list: what their programs are (B lines of INDEX): tone's of the terminal, ttwo has none",
              ok and "tone 1.0 (terminal)" in screen() and "ttwo 1.0 (" not in screen(), screen)
        ok = until(s, "cpk -s /media/fd0 search second", "l2")
        check("search: by a word of the description", ok and "ttwo 1.0" in screen() and "tone 1.0" not in screen(),
              screen)
        ok = until(s, "cpk -s /media/fd0 list TB", "l4")
        check("list WORD: the packages whose name has it, in any case", ok and "tbig 1.0" in screen()
              and "tbad 1.0" in screen() and "tone 1.0" not in screen() and "ttwo 1.0" not in screen(), screen)
        ok = until(s, "cpk -s /media/fd0 list damaged", "l5")
        check("list WORD: or whose description has it", ok and "tbad 1.0" in screen()
              and "tbig 1.0" not in screen(), screen)
        ok = until(s, "cpk -s /media/fd0 show ttwo", "l3")
        check("show: what it needs, its size, that it is not installed, no programs",
              ok and "Needs: tone" in screen() and "Installed: no" in screen() and "Programs: -" in screen(),
              screen)
        ok = until(s, "cpk -s /media/fd0 show tone", "l3b")
        check("show: its programs, each with its kind", ok and "Programs: tone (terminal)" in screen(), screen)

        ok = until(s, "cpk -y -s /media/fd0 install ttwo", "i1", 30000)
        t = screen()
        check("install ttwo brings tone first", ok and "2 to install: tone 1.0 ttwo 1.0" in t
              and "ttwo 1.0 is installed" in t, screen)
        ok = until(s, "tone; cat /usr/share/ttwo/readme.txt", "i2")
        check("its files are in place, its program runs", ok and "Hello from C++" in screen() and "two" in screen(),
              screen)
        ok = until(s, "cat /var/lib/cpk/status", "i3")
        check("status: what is installed, and what ttwo needs", ok and "tone 1.0" in screen()
              and "ttwo 1.0 tone" in screen(), screen)
        until(s, "cpk -y -s /media/fd0 install tone", "i4")
        check("installing it again: already the newest version", "already the newest version (1.0)" in screen(), screen)
        ok = until(s, "cpk -y remove tone", "r1")
        check("remove tone is refused while ttwo needs it", not ok and "tone is needed by ttwo" in screen(), screen)
        ok = until(s, "cpk -y -s /media/fd0 install tbig", "i5")
        check("a package for an M4 Board is refused here", not ok and "it needs an M4 Board" in screen(), screen)
        ok = until(s, "cpk -y -s /media/fd0 install tbad", "i6")
        t = screen()
        check("a damaged package is refused", not ok and "the package is damaged" in t, screen)
        ok = until(s, "ls /usr/bin", "i7")
        check("and leaves nothing behind", ok and "tbad" not in screen(), screen)
        ok = until(s, "cpk -s /media/fd0 update", "u1")
        check("update of a disc source checks its INDEX", ok and "4 packages" in screen(), screen)

        until(s, "echo colour=green > /etc/tone.conf", "e1")
        cctest.swap(s, b)
        ok = until(s, "cpk -y -s /media/fd0 upgrade", "g1", 30000)
        check("upgrade: tone 1.1", ok and "1 to install: tone 1.1" in screen()
              and "/etc/tone.conf is kept" in screen(), screen)
        ok = until(s, "cat /etc/tone.conf /etc/tone.conf.new", "g2")
        check("root's tone.conf stays, the new one is beside it", ok and "colour=green" in screen()
              and "colour=blue" in screen(), screen)
        ok = until(s, "ls /usr/share/tone", "g3")
        check("what tone 1.1 no longer has is gone", "old.txt" not in screen(), screen)

        ok = until(s, "cpk -y -s /media/fd0 install tlater", "n1", 9000)
        check("what it needs is in no source, but installed: that is enough", ok and "1 to install: tlater 1.0" in screen()
              and "tlater 1.0 is installed" in screen(), screen)
        until(s, "cpk -y remove tlater", "n2", 9000)
        ok = until(s, "cpk -y -s /media/fd0 install tnever", "n3", 9000)
        check("neither: it says which", not ok and "cpk: no package tnowhere" in screen() and "is installed" not in screen(), screen)

        ok = until(s, "cpk -y -s /media/fd0 install tpieces", "p1", 60000)
        check("a package in two pieces, the first ending in #1A", ok and "tpieces 1.0 is installed" in screen(), screen)
        ok = until(s, "ls -l /usr/share", "p2")
        check("its two files are whole", ok and screen().count("32000") == 2, screen)

        ok = until(s, "cpk -y -s /media/fd0 install truns", "x1", 9000)
        check("X lines: run after it is installed, in their order; one that fails is said",
              ok and '"/usr/bin/tnone" failed' in screen() and "truns 1.0 is installed" in screen(), screen)
        ok = until(s, "cat /tmp/ran /var/lib/cpk/truns.list", "x2")
        t = [l.strip() for l in s.screen()]
        check("and what they did; the Y line is kept for later", ok and "first" in t and "second" in t and t.index("first") < t.index("second")
              and 'Y "echo bye >> /tmp/ran"' in t, screen)
        ok = until(s, "cpk -y remove truns; cat /tmp/ran; rm /tmp/ran", "x4")
        check("Y: run before it is removed", ok and "bye" in [l.strip() for l in s.screen()], screen)

        ok = until(s, "cpk -y remove ttwo tpieces", "d1")
        check("remove ttwo and tpieces", ok and "ttwo is removed" in screen(), screen)
        ok = until(s, "cpk -y remove tone; cat /etc/tone.conf", "d2")
        check("remove tone keeps the configuration file", "tone is removed" in screen()
              and "colour=green" in screen(), screen)
        until(s, "cpk -y -s /media/fd0 install tone", "d3", 30000)
        ok = until(s, "cpk -y remove --purge tone; ls /etc", "d4")
        check("remove --purge takes it too", ok and "tone.conf\n" not in screen() + "\n"
              and " tone.conf " not in " " + screen().replace("\n", " ") + " ", screen)
        ok = until(s, "cpk list --installed; ls /usr/bin", "d5")
        check("nothing of them is left", ok and "tone" not in screen().replace("cpk", ""), screen)

        # a page at a time: cpk list on a terminal, and more (plan items 56, 57)
        many = {"tp%02d" % k: ("1.0", "A package of the pages test, number %d" % k, "", "",
                               lambda: [(text("pg", "page\n"), "/usr/share/pg.txt", 0o644)], []) for k in range(16)}
        c = os.path.join(BUILD, "c.dsk")
        make_disc(c, many)
        cctest.swap(s, c)

        def waits(text, frames=3000):
            for _ in range(frames // 25):
                s.frames(25)
                if text in screen():
                    return True
            return False

        def key(k):
            s.cpc.key_down(k)
            s.frames(4)
            s.cpc.key_up(k)
            s.frames(20)

        s.line("clear; cpk -s /media/fd0 list; echo m1=$?", settle=0)
        ok = waits("-- more:")
        check("cpk list: a screen, then it waits", ok and "tp00 1.0" in screen() and "tp15 1.0" not in screen()
              and "m1=" not in screen(), screen)
        key(" ")
        ok = waits("m1=0")
        check("SPACE: the rest of the list", ok and "tp15 1.0" in screen(), screen)
        s.line("clear; cpk -s /media/fd0 list; echo m2=$?", settle=0)
        waits("-- more:")
        key("q")
        ok = waits("m2=0")
        check("q: the list stops there", ok and "tp15 1.0" not in screen(), screen)
        cctest.swap(s, a)
        ok = until(s, "cp /media/fd0/more /usr/bin/more; chmod 755 /usr/bin/more", "m5")
        check("more comes from the boot disc", ok, screen)
        cctest.swap(s, c)
        until(s, "cpk -s /media/fd0 list > /tmp/all; cat /tmp/all | more > /tmp/b", "m3a")
        ok = until(s, "wc -l /tmp/all /tmp/b", "m3")     # (a shell line holds 80 characters or so)
        check("not on a terminal (a file, a pipe): no pages, everything", ok and "-- more" not in screen()
              and screen().count(" 32 ") == 2, screen)
        cctest.swap(s, a)
        s.line("clear; ls -l /bin | more; echo m6=$?", settle=0)
        ok = waits("-- more:")
        check("ls -l /bin | more: a screen, then it waits", ok and "m6=" not in screen(), screen)
        key(chr(13))
        s.frames(50)
        key("q")
        ok = waits("m6=")
        check("RETURN: a line more; q: no more, and back", ok, screen)

        # linpk was cpk's name until 2026-12-15 (plan item 84): a system with the old linpk and a
        # package installed by it upgrades; linpk 2.0 (a note) needs cpk, which comes along; the first
        # run of cpk takes over linpk's list and sources and removes linpk
        old = os.path.join(work, "linpk.cpp")
        open(old, "wb").write(subprocess.run(["git", "show", "c476fdd:sdk/linpk/linpk.cpp"], cwd=ROOT,
                                              capture_output=True, check=True).stdout)
        oldbin = os.path.join(work, "LINPK")
        subprocess.run([sys.executable, os.path.join(ROOT, "tools", "lcc.py"), old, "-o", oldbin, "--pages", "32"],
                       check=True, capture_output=True)
        newcpk, newlinpk = real["cpk"], real["linpk"]
        d1, d2 = os.path.join(BUILD, "d1.dsk"), os.path.join(BUILD, "d2.dsk")
        make_disc(d1, {"linpk": ("1.0", "The package manager (its old name)", "", "",
                                 lambda: [(oldbin, "/usr/bin/linpk", 0o755)], []),
                       "told": ("1.0", "Installed by the old linpk", "", "",
                                lambda: [(hello, "/usr/bin/told", 0o755)], [])})
        subprocess.run(["iDSK", d1, "-i", oldbin, "-t", "2"], check=True, capture_output=True)
        make_disc(d2, {"linpk": newlinpk, "cpk": newcpk})
        s = cctest.login(boot)
        cctest.swap(s, d1)
        ok = until(s, "cp /media/fd0/linpk /usr/bin/linpk", "o1") and until(s, "chmod 755 /usr/bin/linpk", "o2") \
            and until(s, "linpk -y -s /media/fd0 install linpk told", "o3", 6000)
        check("the old linpk installs itself and a package", ok, screen)
        cctest.swap(s, d2)
        ok = until(s, "linpk -y -s /media/fd0 upgrade", "o4", 8000)
        check("linpk upgrade: linpk 2.0, and cpk with it", ok and "cpk" in screen(), screen)
        ok = until(s, "cpk -s /media/fd0 list --installed", "o5", 4000)
        scr = screen()
        check("the first cpk: linpk's list taken over (told is there), linpk gone",
              ok and "linpk's packages and sources are cpk's now" in scr and "told 1.0" in scr
              and "cpk %s" % newcpk[0] in scr and "linpk 2.0" not in scr, scr)
        ok = until(s, "ls /usr/bin/linpk /var/lib/linpk", "o6", 2000)
        check("no /usr/bin/linpk, no /var/lib/linpk", not ok and "o6=" in screen(), screen)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print("cpk: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
