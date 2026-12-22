#!/usr/bin/env python3
"""Test HellenDB Workbench (sdk/hellendb/workbench.cs, plan item 90), in the 1MB emulator.

    python3 tests/workbench.py [shot]   (or: make test-workbench; shot: pictures shot.NAME.png)

The desktop and the Workbench come from the boot disc, hellendb from its own disc through cpk, as
a user would put them in; a database `shop` with a table of two rows is made at the shell. On the
desktop: the Workbench lists the databases, a click on `shop` uses it and lists its table, a click
on the table shows its rows in the grid (the names of the columns inverse), a statement typed and
RETURN shows its answer, and a wrong one its error on the status line.
"""
import os, re, shutil, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
BUILD = os.path.join(ROOT, "build", "workbench")
bad = 0
shots = sys.argv[1] if len(sys.argv) > 1 else None


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        bad += 1
        if show:
            print(show() if callable(show) else show)


def build():
    py = sys.executable
    if not os.path.exists(os.path.join(ROOT, "build", "desk", "kmod.bin")):
        subprocess.run([py, "tools/mklgmod.py", "desk"], cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
    for args in (["tools/mkblob.py", "sdk/desk/pic.asm", "build/workbench/pic.h", "pic", "gaps"],
                 ["tools/mkfont4.py", "build/workbench/font4.h"], ["tools/mkfont8.py", "build/workbench/font8.h"],
                 ["tools/mkicons.py", "build/workbench/icons.h"]):
        subprocess.run([py] + args, cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
    for src, out, pages in (("sdk/desk/desk.cpp", "DESK", "86"), ("sdk/desk/startx.cpp", "STARTX", "4")):
        subprocess.run([py, "tools/lcc.py", src, "-o", os.path.join(BUILD, out), "-I", "build/workbench",
                        "--pages", pages, "--file-max", "65408"], cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
    subprocess.run([py, "tools/lcs.py", "sdk/hellendb/workbench.cs", "-o", os.path.join(BUILD, "WORKBNCH"),
                    "--pages", "32"], cwd=ROOT, check=True, stdout=subprocess.DEVNULL)


def main():
    import cpctest
    import cc as cctest
    os.makedirs(BUILD, exist_ok=True)
    build()
    D = BUILD
    hdb = os.path.join(ROOT, "dist", "lincpc-hdb.dsk")
    if not os.path.exists(hdb):
        sys.exit("there is no dist/lincpc-hdb.dsk: make hdb")
    dsk = os.path.join(BUILD, "wb.dsk")
    shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
    cpctest.disc_remove(dsk, "FM", "NEOFETCH", "SERVICE", "HELLO", "MORE")
    shutil.copy(os.path.join(ROOT, "build", "desk", "kmod.bin"), os.path.join(D, "DESKMOD"))
    wbd = os.path.join(BUILD, "wb2.dsk")         # the Workbench on a disc of its own
    if os.path.exists(wbd):
        os.remove(wbd)
    subprocess.run(["iDSK", wbd, "-n"], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for disc, names in ((wbd, ("DESK", "DESK.1", "WORKBNCH", "WORKBNCH.1", "DESKMOD", "STARTX")),):   # (the boot disc has
                                                                                    # no room for desk)
        for f in names:
            if os.path.exists(os.path.join(D, f)):
                subprocess.run(["iDSK", disc, "-i", f, "-t", "2"], cwd=D, check=True,     # (iDSK spoils
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)   # long paths)
        if cpctest.disc_free(disc)[0] < 0:
            sys.exit("FAIL: the test disc is full")
    s = cctest.login(dsk)
    until = cctest.until
    sym = s.sym
    ok = True
    two = os.path.exists(os.path.join(D, "WORKBNCH.1"))
    for i, c in enumerate(["mkdir /usr/lib; mkdir /usr/share", "mkdir /usr/share/desk",
                           "mkdir /usr/lib/desk; mkdir /usr/share/desk/apps",
                           "cp /media/fd0/cpk /usr/bin/cpk",
                           "chmod 755 /usr/bin/cpk",
                           "echo Workbench > /usr/share/desk/apps/workbench",
                           "echo /usr/bin/workbench >> /usr/share/desk/apps/workbench",
                           "echo size screen > /root/.deskrc"]):
        r = until(s, c, "i%d" % i)
        ok = ok and (r or i < 3)
    s.has_cpk = True
    cctest.swap(s, wbd)
    for i, c in enumerate(["cp /media/fd0/workbnch /usr/bin/workbench", "chmod 755 /usr/bin/workbench",
                           "cp /media/fd0/desk /usr/bin/desk", "chmod 755 /usr/bin/desk",
                           "cp /media/fd0/deskmod /usr/lib/desk/kmod.bin",
                           "cp /media/fd0/startx /usr/bin/startx", "chmod 755 /usr/bin/startx"]
                          + (["cp /media/fd0/workbnch.1 /usr/bin/workbench.1"] if two else [])
                          + (["cp /media/fd0/desk.1 /usr/bin/desk.1; chmod 755 /usr/bin/desk.1"] if os.path.exists(os.path.join(D, "DESK.1")) else [])):
        ok = until(s, c, "w%d" % i) and ok
    check("the desktop and the Workbench installed", ok, s.text)
    check("hellendb from its disc with cpk", cctest.cpk(s, "hellendb", disc=hdb, back=dsk), s.text)
    ok = until(s, "hellendb -e 'create database shop'", "h1", 9000)
    ok = ok and until(s, "hellendb shop -e 'create table t (id int, name varchar(20))'", "h2", 9000)
    ok = ok and until(s, "hellendb shop -e \"insert into t values (1,'amstrad')\"", "h3", 9000)
    ok = ok and until(s, "hellendb shop -e \"insert into t values (2,'atari')\"", "h4", 9000)
    check("a database with a table of two rows, at the shell", ok, s.text)
    check("desk -k", until(s, "desk -k", "k"), s.text)
    s.line("startx", settle=0)
    for _ in range(60):
        s.frames(25)
        if s.cpc.mode == 1:
            break
    s.frames(150)
    check("startx: Mode 1", s.cpc.mode == 1, s.text)

    def at(x, y):
        return (y >> 3) * 80 + (y & 7) * 0x800 + x

    def mouse(dx, dy, btn=None):
        while dx or dy or btn is not None:
            old = s.cpc.read_ram(sym["MOUSE_DX"], 3)
            ox = old[0] - 256 if old[0] > 127 else old[0]
            oy = old[1] - 256 if old[1] > 127 else old[1]
            sx = max(-100 - ox, min(100 - ox, dx))
            sy = max(-100 - oy, min(100 - oy, dy))
            s.cpc.write_ram(sym["MOUSE_DX"], bytes([(ox + sx) & 255, (oy + sy) & 255,
                                                   old[2] if btn is None else btn]))
            s.cpc.write_ram(sym["MOUSE_EVT"], b"\x01")
            s.frames(3)
            dx -= sx
            dy -= sy
            btn = None

    syms = {}
    for l in open(os.path.join(D, "DESK.map")):
        if l.startswith("g D:"):
            syms[l.split()[2]] = int(l[4:8], 16)
    data = [None]

    def where():
        if data[0] is None:
            pt = sym["PROCTAB"]
            for k in range(24):
                e = s.cpc.read_ram(pt + 64 * k, 64)
                if e[0] and e[52:56] == b"desk":
                    area = 0x8000 + e[12] * 256
                    mem = s.cpc.read_ram(area, 0xFF00 - area)
                    at_ = mem.find(b"13:")
                    if at_ >= 0:
                        data[0] = area + at_ - syms["g_clock"]
        if data[0] is None:
            return None
        return s.word(data[0] + syms["px"]), s.word(data[0] + syms["py"])

    def point(x, y):
        for _ in range(20):
            p = where()
            if p == (x, y):
                return
            mouse(x - p[0], p[1] - y)
            moved = False               # until desk has taken all of it: it moved, then the same place
            last = p                    # twice (a second move added to what it has not taken yet
            for _ in range(150):        # would go too far, against an edge, and scroll)
                s.frames(8)
                q = where()
                moved = moved or q != p
                if moved and q == last:
                    break
                last = q

    def press(x, y):
        point(x, y)
        mouse(0, 0, 1)
        s.frames(10)
        mouse(0, 0, 0)
        s.frames(40)

    def shot(name):
        if shots:
            s.cpc.screenshot("%s.%s.png" % (shots, name), scale=2, aspect=True)

    font, font8 = {}, {}
    src = open(os.path.join(D, "font4.h")).read().split("{", 1)[1]
    nums = [int(v) for v in re.findall(r"\d+", src)]
    for c in range(95):
        font.setdefault(tuple(nums[c * 8 + r] & 7 for r in range(1, 8)), chr(32 + c))
        font8.setdefault(tuple(nums[c * 8 + r] & 7 for r in range(8)), chr(32 + c))
    isrc = open(os.path.join(D, "icons.h")).read()
    idata = [int(v) for v in re.findall(r"\d+", isrc.split("icons[", 1)[1].split("{", 1)[1].split("}", 1)[0])]

    def grid_text(xb, y, cols):
        ram = s.screen_ram()
        out = ""
        for c in range(cols):
            rows = []
            for r in range(7):
                b, v = ram[at(xb + c, y + r)], 0
                for p in (1, 2, 3):
                    if (b >> (7 - p)) & 1 and not (b >> (3 - p)) & 1:
                        v |= 1 << (3 - p)
                rows.append(v)
            out += font.get(tuple(rows), "?")
        return out

    def line_text(xb, y, n):
        ram = s.screen_ram()
        out = ""
        for c in range(n):
            rows = []
            for r in range(8):
                b, v = ram[at(xb + c, y + r)], 0
                for p in (0, 1, 2):
                    if (b >> (7 - p)) & 1 and not (b >> (3 - p)) & 1:
                        v |= 4 >> p
                rows.append(v)
            out += font8.get(tuple(rows), "?")
        return out


    # the window at (0, 0): under its title and menu bar (line 19) the lists on the left (the
    # databases' lines from 30, the tables' from 89), the statement at (20, 20), the answer at
    # (20, 37), 16 rows of 7, the status line at line 151
    Y = 19

    def status():
        return line_text(20, Y + 132, 40)

    def wait_status(word, n=200):
        for _ in range(n):
            s.frames(50)
            if word in status():
                return True
        print("      (waiting for %r: the status line says %r)" % (word, status()))
        return False

    def wait_new(word, old, n=200):     # the status line changed, and says word
        for _ in range(n):
            s.frames(50)
            st = status()
            if st != old and word in st:
                return True
        print("      (waiting for %r: the status line says %r)" % (word, status()))
        return False

    def clear():                        # Query, Clear: the statement's line empty
        press(13 * 4, Y - 5)
        s.frames(60)
        press(14 * 4, Y - 1 + 2 + 10 + 4)
        s.frames(150)

    def answer(r):
        return grid_text(20, Y + 18 + 7 * r, 58)

    press(8, 195)
    press(12, 189 - 24 + 2 + 4)         # the start menu: Workbench, Leave
    ok = wait_status("row", 300)
    shot("started")
    check("the Workbench starts hellendb and lists the databases", ok and line_text(5, Y + 12, 4) == "shop",
          lambda: (status(), line_text(5, Y + 12, 8)))
    press(6 * 4, Y + 12 + 3)            # shop
    ok = wait_status("Database")
    s.frames(200)
    shot("used")
    check("a click on a database uses it and lists its tables", ok and line_text(5, Y + 71, 1) == "t",
          lambda: (status(), line_text(5, Y + 71, 4)))
    press(6 * 4, Y + 71 + 3)            # t
    ok = wait_status("rows")
    shot("rows")
    check("a click on a table shows its rows", ok and "amstrad" in answer(1) and "atari" in answer(2)
          and "2 rows" in status(), lambda: (status(), answer(0), answer(1), answer(2)))
    ram = s.screen_ram()
    check("the names of the columns in inverse", ram[at(21, Y + 18 + 3)] != 0, lambda: hex(ram[at(21, Y + 21)]))
    clear()
    old = status()
    s.type("select count(*) from t")
    s.frames(100)
    s.press(0x0D)
    ok = wait_new("row", old)
    shot("typed")
    check("a statement typed, RETURN: its answer", ok and answer(1).strip().startswith("2"),
          lambda: (status(), answer(0), answer(1)))
    clear()
    s.type("select nope from t")
    s.press(0x0D)
    ok = wait_status("1054")
    shot("error")
    check("a wrong one: hellendb's error on the status line", ok and "1054" in status(), status)
    # its window the whole desktop (plan item 178: EventKind.Size, Window.Place in C#): 20 rows of
    # the answer, the status line under them
    press((80 - 12) * 4 + 2, 5)
    point(300, 196)
    for _ in range(80):
        s.frames(25)
        if "1054" in line_text(20, Y + 20 + 140, 40):
            break
    check("the whole desktop: the status line under 20 rows of the answer",
          "1054" in line_text(20, Y + 20 + 140, 40) and "1054" not in status(),
          lambda: (line_text(20, Y + 160, 40), status()))
    shot("big")
    press(4 * 4, Y - 5)                 # Database, Quit
    s.frames(60)
    press(5 * 4, Y - 1 + 2 + 10 + 4)
    s.frames(200)
    press(8, 195)
    press(12, 189 - 24 + 2 + 10 + 4)    # Leave
    for _ in range(40):
        s.frames(25)
        if s.cpc.mode == 2:
            break
    s.frames(100)
    check("Quit, and Leave the desktop", s.cpc.mode == 2, s.text)
    check("the data is still there", until(s, "hellendb shop -e 'select count(*) from t'", "h5", 9000)
          and "2" in s.text(), s.text)
    print("workbench: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
