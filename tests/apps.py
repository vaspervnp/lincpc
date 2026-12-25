#!/usr/bin/env python3
"""Test Apps, the desktop's app manager (sdk/desk/appman.cpp, plan item 89), over cpk.

    python3 tests/apps.py [shot]   (or: make test-apps; shot: pictures shot.NAME.png)

In the 1MB emulator (build/cpcemu1m), as root. The boot disc holds the desktop, cpk and a
repository of two packages of the test's own (tools/mkrepo.py's functions): `tone`, a program of
the terminal, and `tdesk`, one of the desktop (an entry for the start menu: K desk and B tdesk desk
in INDEX).
/etc/cpk/sources names the disc. What is checked: the window before any list; Refresh runs
`cpk update` and the list shows both, each with the icon of its kind; Install puts `tone` in and
the list says so; Show: Terminal, Desktop, Installed, All; Remove takes it away; `tdesk`
installed brings its entry of the start menu; under the list its programs, each with its icon.
"""
import os, re, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
BUILD = os.path.join(ROOT, "build", "apps")
bad = 0


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        bad += 1
        if show:
            print(show() if callable(show) else show)


def build():
    """The programs, built here in build/apps (make test-desk may be building build/desk at the same
    time); the kernel's module is make's (build/desk/kmod.bin)."""
    py = sys.executable
    if not os.path.exists(os.path.join(ROOT, "build", "desk", "kmod.bin")):
        subprocess.run([py, "tools/mklgmod.py", "desk"], cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
    for args in (["tools/mkblob.py", "sdk/desk/pic.asm", "build/apps/pic.h", "pic", "gaps"],
                 ["tools/mkfont4.py", "build/apps/font4.h"], ["tools/mkfont8.py", "build/apps/font8.h"],
                 ["tools/mkicons.py", "build/apps/icons.h"]):
        subprocess.run([py] + args, cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
    for src, out, pages in (("sdk/desk/desk.cpp", "DESK", "86"), ("sdk/desk/startx.cpp", "STARTX", "4"),
                            ("sdk/desk/appman.cpp", "DESKAPPS", "37")):
        subprocess.run([py, "tools/lcc.py", src, "-o", os.path.join(BUILD, out), "-I", "build/apps",
                        "--pages", pages, "--file-max", "65408"], cwd=ROOT, check=True, stdout=subprocess.DEVNULL)


shots = sys.argv[1] if len(sys.argv) > 1 else None


def main():
    import cpctest
    import cc as cctest
    import mkrepo
    os.makedirs(BUILD, exist_ok=True)
    build()
    D = BUILD
    work = tempfile.mkdtemp(prefix="appstest")
    hello = os.path.join(ROOT, "build", "HELLO")

    def text(name, data):
        p = os.path.join(work, name)
        open(p, "w").write(data)
        return p

    dsk = os.path.join(BUILD, "apps.dsk")
    shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
    cpctest.disc_remove(dsk, "FM", "NEOFETCH", "SERVICE", "MORE", "HELLO")     # (room for desk)
    repo = os.path.join(work, "repo")
    mkrepo.PACKAGES.clear()
    mkrepo.PACKAGES.update({
        "tone": ("1.0", "A program of the terminal, for the test", "", "",
                 lambda: [(hello, "/usr/bin/tone", 0o755)], []),
        "tdesk": ("1.0", "A program of the desktop, for the test: it has an entry in the start menu", "", "",
                  lambda: [(hello, "/usr/bin/tdesk", 0o755),
                           (text("tdesk", "TDesk\n/usr/bin/tdesk\nplay\n"), "/usr/share/desk/apps/tdesk", 0o644)], []),
    })
    sys.argv = ["mkrepo", "--disc", repo, "tone", "tdesk"]
    mkrepo.main()
    index = open(os.path.join(repo, "INDEX"), "rb").read().decode(errors="replace")
    check("mkrepo: the kinds in INDEX (K desk, K term)", "K desk" in index and "K term" in index, index)
    check("mkrepo: each program with its kind (B tone term, B tdesk desk)",
          "B tone term" in index and "B tdesk desk" in index, index)
    files = [os.path.join(repo, f) for f in sorted(os.listdir(repo))]
    shutil.copy(os.path.join(ROOT, "build", "desk", "kmod.bin"), os.path.join(D, "DESKMOD"))
    dsk2 = os.path.join(BUILD, "apps2.dsk")     # (the desktop on a second disc: it has no room beside
    if os.path.exists(dsk2):                    # the system and the repository)
        os.remove(dsk2)
    subprocess.run(["iDSK", "apps2.dsk", "-n"], cwd=BUILD, check=True, stdout=subprocess.DEVNULL,
                   stderr=subprocess.DEVNULL)
    desk1 = ["DESK.1"] if os.path.exists(os.path.join(D, "DESK.1")) else []     # (desk in two files: plan item 175)
    for disc, fs in ((dsk, files), (dsk2, [os.path.join(D, f) for f in ["DESKMOD", "DESK", "STARTX", "DESKAPPS"] + desk1])):
        for f in fs:
            subprocess.run(["iDSK", disc, "-i", f, "-t", "2"], check=True, stdout=subprocess.DEVNULL,
                           stderr=subprocess.DEVNULL)
        if cpctest.disc_free(disc)[0] < 0:
            sys.exit("FAIL: the test disc %s is full" % disc)
    shutil.rmtree(work, ignore_errors=True)

    s = cctest.login(dsk)
    until = cctest.until
    sym = s.sym
    ok = True
    for i, c in enumerate(["mkdir /usr/lib; mkdir /usr/share", "mkdir /usr/share/desk",
                           "mkdir /usr/lib/desk; mkdir /usr/share/desk/apps", "mkdir /etc/cpk",
                           "cp /media/fd0/cpk /usr/bin/cpk", "disc2",
                           "cp /media/fd0/deskmod /usr/lib/desk/kmod.bin",
                           "cp /media/fd0/desk /usr/bin/desk", "cp /media/fd0/startx /usr/bin/startx"]
                          + ["cp /media/fd0/desk.1 /usr/bin/desk.1; chmod 755 /usr/bin/desk.1" for _ in desk1] + [
                           "cp /media/fd0/deskapps /usr/bin/deskapps", "disc1",
                           "chmod 755 /usr/bin/desk /usr/bin/startx", "chmod 755 /usr/bin/deskapps /usr/bin/cpk",
                           "echo /media/fd0/ > /etc/cpk/sources",
                           "echo Apps > /usr/share/desk/apps/apps",
                           "echo /usr/bin/deskapps >> /usr/share/desk/apps/apps",
                           "echo disk >> /usr/share/desk/apps/apps",
                           "echo size screen > /root/.deskrc"]):     # (nothing to scroll)
        if c in ("disc1", "disc2"):
            cctest.swap(s, dsk if c == "disc1" else dsk2)
            continue
        r = until(s, c, "i%d" % i)
        ok = ok and (r or i < 4)
    check("installed", ok, s.text)
    check("desk -k loads the module (1MB)", until(s, "desk -k", "k"), s.text)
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

    def hourglass():                    # desk's pointer is the hourglass (g_wait)
        where()
        return data[0] is not None and s.word(data[0] + syms["g_wait"]) != 0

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

    # the window at (2, 4): its buttons on line 14, the list's grid at (3, 28), 12 rows of 7; the
    # chosen package's description and programs at line 114, 4 rows; the status line at line 144,
    # cpk's output at line 154, 4 rows
    X, TOP = 2, 4 + 10
    LX, LY = X + 1, TOP + 14

    def button(col, w):
        press((X + col + w // 2) * 4, TOP + 6)

    def rows():                         # (the pointer out of the way first)
        point(4, 182)
        s.frames(20)
        return [grid_text(LX, LY + 7 * r, 70) for r in range(6)]

    def status():
        return line_text(LX, TOP + 130, 40)

    def cpk_button(col, w, what):       # a button that runs cpk: again if the click was lost
        for attempt in range(2):
            button(col, w)
            for _ in range(24):
                s.frames(25)
                if status().startswith("cpk at"):
                    return wait_done(what, True)
            print("      (%s: no cpk after the click, the status line says %r)" % (what, status()))
            shot("lost-" + what.replace(" ", "-"))
        return False

    glass = [False]

    def wait_done(what, busy=False):    # cpk at work, then done
        for _ in range(160):
            s.frames(50)
            st = status()
            glass[0] = glass[0] or (st.startswith("cpk at") and hourglass())
            busy = busy or st.startswith("cpk at")
            if busy and st.startswith("Done"):
                return True
        print("      (%s: the status line says %r)" % (what, status()))
        return False

    press(8, 195)
    press(12, 189 - 24 + 2 + 4)         # the start menu: Apps, Leave
    for _ in range(40):
        s.frames(25)
        if "2 packages" in status():
            break
    shot("first")
    check("Apps: its window, the disc's list at once (cpk reads a directory's INDEX where it is)",
          "2 packages" in status(), status)
    ok = cpk_button(1, 10, "refresh")
    shot("listed")

    # (the decoding of the 4x7 font takes some letters for others, n for h: the rows are found by
    # words of their descriptions)
    def row_of(name):
        word = {"tone": "terminal", "tdesk": "desktop"}[name]
        r = rows()
        for k, t in enumerate(r):
            if word in t:
                return k
        return -1

    r = rows()
    check("Refresh: cpk update, then both packages in the list", ok and row_of("tone") >= 0
          and row_of("tdesk") >= 0, lambda: (r, grid_text(LX, TOP + 140 + 21, 70)))

    def icon_at(k):
        ram = s.screen_ram()
        return [ram[at(LX + x, LY + 7 * k + r)] for r in range(7) for x in (4, 5)]    # (after the box)

    td, to = row_of("tdesk"), row_of("tone")
    check("each with the icon of its kind: a window for tdesk, a terminal for tone",
          td >= 0 and to >= 0 and icon_at(td) == idata[18 * 14:19 * 14] and icon_at(to) == idata[7 * 14:8 * 14],
          lambda: (td, to))
    press((LX + 8) * 4, LY + 7 * to + 3)        # tone chosen
    s.frames(60)
    ok = cpk_button(12, 10, "install")
    shot("installed")
    to = row_of("tone")
    check("Install: cpk installs it, the list says it is here", ok and to >= 0 and "ere" in rows()[to],
          lambda: (rows(), grid_text(LX, TOP + 140 + 21, 70)))

    def show_next():
        button(50, 20)
        s.frames(150)

    show_next()                         # Terminal
    r = rows()
    check("Show: Terminal: tone, not tdesk", row_of("tone") >= 0 and row_of("tdesk") < 0, r)
    show_next()                         # Desktop
    r = rows()
    check("Show: Desktop: tdesk, not tone", row_of("tdesk") >= 0 and row_of("tone") < 0, r)
    show_next()                         # Installed
    r = rows()
    check("Show: Installed: tone alone", row_of("tone") >= 0 and row_of("tdesk") < 0, r)
    show_next()                         # All
    to = row_of("tone")
    press((LX + 8) * 4, LY + 7 * to + 3)
    s.frames(60)
    ok = cpk_button(23, 10, "remove")
    to = row_of("tone")
    check("Remove: it is gone again", ok and to >= 0 and "ere" not in rows()[to], rows)
    check("while cpk works the pointer is an hourglass, and after it the arrow", glass[0] and not hourglass(),
          lambda: (glass[0], hourglass()))
    # several at once: both marked (a click on a line's box), Install; then tone marked, Remove
    for name in ("tdesk", "tone"):
        press((LX + 1) * 4, LY + 7 * row_of(name) + 3)
        s.frames(60)
    r = rows()
    check("a click on a line's box marks it: [x], and the status says how many",
          "[x]" in r[row_of("tdesk")] and "[x]" in r[row_of("tone")] and "2 marked" in status(),
          lambda: (r, status()))
    ok = cpk_button(12, 10, "install tdesk tone")
    shot("tdesk")
    r = rows()
    check("Install: the marked ones, both installed, the marks gone", ok and "ere" in r[row_of("tdesk")]
          and "ere" in r[row_of("tone")] and "[x]" not in "".join(r), rows)
    press((LX + 1) * 4, LY + 7 * row_of("tone") + 3)
    s.frames(60)
    ok = cpk_button(23, 10, "remove tone")
    check("Remove: the marked one, tone gone again, tdesk here", ok and "ere" not in rows()[row_of("tone")]
          and "ere" in rows()[row_of("tdesk")], rows)
    press((LX + 8) * 4, LY + 7 * row_of("tdesk") + 3)    # tdesk chosen (not its box)
    for waited in range(40):            # (its block of the INDEX read from where it starts)
        if "has an entry" in grid_text(LX, TOP + 100, 70) + grid_text(LX, TOP + 107, 70) \
                and "tdesk" in grid_text(LX, TOP + 114, 70):
            break
        s.frames(5)
    print("      (its description and programs %.1f s after the click)" % (waited * 0.1 + 1))
    desc = grid_text(LX, TOP + 100, 70) + grid_text(LX, TOP + 107, 70)
    check("its whole description under the list, on two lines", "has an entry in the start menu" in desc
          or "has an entry in the start" in desc, lambda: desc)
    s.frames(10)                        # (the row is drawn a line after another: all of it)
    progs = grid_text(LX, TOP + 114, 70)
    ram = s.screen_ram()
    picon = [ram[at(LX + x, TOP + 114 + r)] for r in range(7) for x in (0, 1)]
    check("its programs under it: tdesk, with the icon of the desktop", "tdesk" in progs
          and picon == idata[18 * 14:19 * 14], lambda: progs)
    # Apps' window the whole desktop (plan items 172, 178): 13 rows of the list, and the package's
    # lines, the status and cpk's output under them (the window at (0, 0): the list from line 24)
    first = rows()[0]
    press((2 + 75 - 12) * 4 + 2, 9)
    point(300, 196)
    for _ in range(80):
        s.frames(25)
        if "tdesk" in grid_text(1, 10 + 16 + 91 + 14, 70):
            break
    desc = grid_text(1, 10 + 16 + 91, 70) + grid_text(1, 10 + 16 + 91 + 7, 70)
    check("Apps on the whole desktop: the list from its top, the package's lines under 13 rows of it",
          grid_text(1, 24, 70) == first and ("has an entry in the start" in desc)
          and "tdesk" in grid_text(1, 10 + 16 + 91 + 14, 70), lambda: (grid_text(1, 24, 70), desc))
    shot("big")
    press((80 - 12) * 4 + 2, 5)
    point(300, 196)
    for _ in range(80):
        s.frames(25)
        if "tdesk" in grid_text(LX, TOP + 114, 70) and rows()[0] == first:
            break
    check("the box again: its own size, the list and the package's lines in it",
          "tdesk" in grid_text(LX, TOP + 114, 70) and rows()[0] == first, lambda: (rows(), grid_text(LX, TOP + 114, 70)))
    press(8, 195)                       # the start menu has its entry now: Apps, TDesk, Leave
    s.frames(100)
    shot("menu")
    check("its entry in the start menu", line_text(4, 189 - 34 + 3 + 10, 5) == "TDesk",
          lambda: line_text(4, 189 - 34 + 3 + 10, 5))
    press(12, 189 - 34 + 2 + 20 + 4)    # Leave
    for _ in range(40):
        s.frames(25)
        if s.cpc.mode == 2:
            break
    s.frames(100)
    check("Leave the desktop", s.cpc.mode == 2, s.text)
    check("cpk's status: tdesk, not tone", until(s, "grep -c tdesk /var/lib/cpk/status", "st1")
          and not until(s, "grep tone /var/lib/cpk/status", "st2"), s.text)
    print("apps: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
