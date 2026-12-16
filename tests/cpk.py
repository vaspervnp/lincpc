#!/usr/bin/env python3
"""Test cpk, the package manager (sdk/cpk/cpk.cpp, pkmanager.md), in the 576K emulator.

    python3 tests/cpk.py              (or: make test-cpk)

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
"""
import os, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
BUILD = os.path.join(ROOT, "build", "cpktest")
bad = 0


def check(what, ok, show=None):
    global bad
    print("%s %s" % ("ok:  " if ok else "FAIL:", what))
    if not ok:
        bad += 1
        if show:
            print(show() if callable(show) else show)
    return ok


def make_disc(path, packages, base=None, damage=()):
    """A disc with a repository of these packages: {name: (version, desc, needs, machine, files, control)}."""
    import mkrepo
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

        ok = until(s, "cpk -y -s /media/fd0 install tpieces", "p1", 60000)
        check("a package in two pieces, the first ending in #1A", ok and "tpieces 1.0 is installed" in screen(), screen)
        ok = until(s, "ls -l /usr/share", "p2")
        check("its two files are whole", ok and screen().count("32000") == 2, screen)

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
