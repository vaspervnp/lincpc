#!/usr/bin/env python3
"""Test a game started from inside the desktop (plan item 192): a program that takes the whole
screen, "=command" in its entry of the start menu.

    python3 tests/deskplay.py [SHOTS]     (or: make test-deskplay)

On the 1MB emulator: the desktop on the first console with Notepad open, and two entries in the
start menu for a program of the test (tests/deskplay/playt.cpp: Mode 0, a pattern on the screen,
SPACE ends it), one of them asking for 80 pages of memory more, which then lie over the desktop's:
  - a click on the entry: the screen is the game's (Mode 0, its pattern), the desktop sleeps;
  - what is typed meanwhile is not Notepad's afterwards;
  - SPACE: the game ends, the desktop has the screen again in its mode, Notepad's text is drawn,
    the start menu opens, the game says that it played and that its memory was its own;
  - the same for the large one;
  - Vrouves 2 itself (sdk/vrouves2, 80 pages) from its own entry, sdk/vrouves2/vrouves2.app: its
    title in Mode 0, ESC ends it, the desktop is back.

It wants the 1MB emulator: CPCEMU_DIR=build/cpcemu1m. SHOTS: a prefix for pictures of the screen.
"""
import os, re, shutil, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, "build", "deskplay")
bad = 0
TEXT = "the desktop is back\n"


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        bad += 1
        if show is not None:
            print(show() if callable(show) else show)
    return ok


def main():
    import cpctest
    import cc as cctest
    import deskprof
    os.makedirs(BUILD, exist_ok=True)
    shots = sys.argv[1] if len(sys.argv) > 1 else None
    subprocess.run([sys.executable, os.path.join(ROOT, "tools", "lcc.py"), os.path.join(ROOT, "tests", "deskplay", "playt.cpp"),
                    "-o", os.path.join(BUILD, "PLAYT"), "--pages", "96"], check=True, stdout=subprocess.DEVNULL)
    files = {"DESKMOD": "desk/kmod.bin", "DESK": "desk/DESK", "STARTX": "desk/STARTX", "DESK.1": "desk/DESK.1",
             "DESKNOTE": "desk/DESKNOTE", "VR2": "games/VROUVES2"}
    for name, path in files.items():
        shutil.copy(os.path.join(ROOT, "build", path), os.path.join(BUILD, name))
    texts = {"T.TXT": TEXT, "PLAY1.APP": "Play small\n=/usr/bin/playt\nplay\nGames\n",
             "PLAY2.APP": "Play large\n=/usr/bin/playt 80\nplay\nGames\n",
             "PLAY3.APP": open(os.path.join(ROOT, "sdk", "vrouves2", "vrouves2.app")).read()}
    for name, text in texts.items():
        b = text.encode()
        open(os.path.join(BUILD, name), "wb").write(b + b"\x1a" * (-len(b) % 128))
    vdata = sorted(os.listdir(os.path.join(ROOT, "sdk", "vrouves", "data")))   # (the game's pictures and stages)
    for f in vdata:
        shutil.copy(os.path.join(ROOT, "sdk", "vrouves", "data", f), os.path.join(BUILD, f))
    discs = [("dp1.dsk", ("DESKMOD", "DESK", "STARTX", "PLAYT", "T.TXT", "PLAY1.APP", "PLAY2.APP", "PLAY3.APP")),
             ("dp2.dsk", ("DESK.1", "DESKNOTE", "VR2")), ("dp3.dsk", tuple(vdata))]
    for k, (name, names) in enumerate(discs):
        d = os.path.join(BUILD, name)
        if k == 0:
            shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), d)
            cpctest.disc_remove(d, "FM", "NEOFETCH", "SERVICE", "CPK", "MORE")
        else:
            if os.path.exists(d):
                os.remove(d)
            subprocess.run(["iDSK", name, "-n"], cwd=BUILD, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        for f in names:
            subprocess.run(["iDSK", name, "-i", f, "-t", "0" if f in texts or f in vdata else "2"], cwd=BUILD, check=True,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        if cpctest.disc_free(d)[0] < 0:
            sys.exit("FAIL: the test disc %s is full" % d)
    s = cctest.login(os.path.join(BUILD, "dp1.dsk"))
    until = cctest.until
    sym = s.sym
    failed = []
    for c in ["mkdir /usr/lib; mkdir /usr/lib/desk; mkdir /usr/share", "mkdir /usr/share/desk; mkdir /usr/share/desk/apps",
              "cp /media/fd0/deskmod /usr/lib/desk/kmod.bin", "cp /media/fd0/desk /usr/bin/desk",
              "cp /media/fd0/startx /usr/bin/startx", "cp /media/fd0/playt /usr/bin/playt", "cp /media/fd0/t.txt /root/t.txt",
              "cp /media/fd0/play1.app /usr/share/desk/apps/play1", "cp /media/fd0/play2.app /usr/share/desk/apps/play2",
              "cp /media/fd0/play3.app /usr/share/desk/apps/vrouves2",
              "disc2", "cp /media/fd0/desk.1 /usr/bin/desk.1", "cp /media/fd0/desknote /usr/bin/desknote",
              "cp /media/fd0/vr2 /usr/bin/vrouves2", "chmod 755 /usr/bin/desk* /usr/bin/startx /usr/bin/playt /usr/bin/vrouves2",
              "disc3", "mkdir /usr/share/vrouves"] + ["cp /media/fd0/%s /usr/share/vrouves/%s" % (f.lower(), f.lower()) for f in vdata]:
        if c.startswith("disc"):
            cctest.swap(s, os.path.join(BUILD, discs[int(c[4]) - 1][0]))
        elif not until(s, c, "i", 6000) and not c.startswith("mkdir"):
            failed.append(c)
    check("installed: the desktop, Notepad, the game and its two entries of the start menu", not failed, lambda: (failed, s.text()))

    def shot(name):
        if shots:
            s.cpc.screenshot("%s.%s.png" % (shots, name), scale=2, aspect=True)

    def at(x, y):
        return (y >> 3) * 80 + (y & 7) * 0x800 + x

    nums = [int(v) for v in re.findall(r"\d+", open(os.path.join(ROOT, "build", "desk", "font4.h")).read().split("{", 1)[1])]
    font, font8 = {}, {}
    for c in range(95):
        font.setdefault(tuple(nums[c * 8 + r] & 7 for r in range(1, 8)), chr(32 + c))
        font8.setdefault(tuple(nums[c * 8 + r] & 7 for r in range(8)), chr(32 + c))

    def cells(xb, y, cols):             # a grid's row: each cell's character and its ground's pen
        ram = s.screen_ram()
        out = []
        for c in range(cols):
            pens = [[((ram[at(xb + c, y + r)] >> (7 - p)) & 1) | (((ram[at(xb + c, y + r)] >> (3 - p)) & 1) << 1)
                     for p in range(4)] for r in range(7)]
            flat = [v for line in pens for v in line]
            ground = max(set(flat), key=flat.count)
            rows = tuple(sum((line[p] != ground) << (3 - p) for p in (1, 2, 3)) for line in pens)
            out.append((font.get(rows, "?"), ground))
        return out

    def line_text(xb, y, n):            # a label: the 4x8 font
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

    def mouse(dx, dy, btn=None):
        while dx or dy or btn is not None:
            old = s.cpc.read_ram(sym["MOUSE_DX"], 3)
            ox = old[0] - 256 if old[0] > 127 else old[0]
            oy = old[1] - 256 if old[1] > 127 else old[1]
            sx = max(-100 - ox, min(100 - ox, dx))
            sy = max(-100 - oy, min(100 - oy, dy))
            s.cpc.write_ram(sym["MOUSE_DX"], bytes([(ox + sx) & 255, (oy + sy) & 255, old[2] if btn is None else btn]))
            s.cpc.write_ram(sym["MOUSE_EVT"], b"\x01")
            s.frames(3)
            dx -= sx
            dy -= sy
            btn = None

    dmap = deskprof.load_map(os.path.join(ROOT, "build", "desk", "DESK.map"))[3]

    def procs():                        # the running programs: name -> (where its memory starts, pages)
        out = {}
        for k in range(24):
            e = s.cpc.read_ram(sym["PROCTAB"] + 64 * k, 64)
            if e[0] and e[0] != 5:
                out[e[52:60].split(b"\0")[0].decode("latin1")] = (0x8000 + e[12] * 256, e[13])
        return out

    def desk(name):                     # a word of desk's memory
        return s.word(procs()["desk"][0] + 56 + dmap[name])

    def point(x, y):                    # the pointer to that pixel (of Mode 1) and line
        for _ in range(20):
            p = (desk("px"), desk("py"))
            if p == (x, y):
                break
            mouse(x - p[0], p[1] - y)
            moved, last = False, p
            for _ in range(150):
                s.frames(8)
                q = (desk("px"), desk("py"))
                moved = moved or q != p
                if moved and q == last:
                    break
                last = q

    def button(down):                   # (an event at the end of one of desk's turns wakes nothing:
        mouse(0, 0, down)               # said again until desk has seen it)
        for _ in range(25):
            s.frames(2)
            if (desk("g_mb") & 1) == down:
                break
            s.cpc.write_ram(sym["MOUSE_EVT"], b"\x01")
        s.frames(10)

    def click(col, y):
        point(col * 4 + 2, y)
        button(1)
        button(0)
        s.frames(60)

    def drag(col, y, col2, y2):         # the button held from one cell to another
        point(col * 4 + 2, y)
        button(1)
        point(col2 * 4 + 2, y2)
        s.frames(20)
        button(0)
        s.frames(80)

    def away():                         # (the pointer hides what is under it)
        point(310, 180)

    def wait(test, n=80):
        for _ in range(n):
            if test():
                return True
            s.frames(25)
        return test()

    def tty2(cmd, first=False):         # a line on the second console, as root -> its screen
        s.fkey(2)
        s.frames(150)
        if first:
            s.wait_for("login:")
            s.line("root")
            s.frames(40)
            s.line("lincpc")
            s.wait_for("root@lincpc")
        s.line("clear; " + cmd)
        s.frames(250)
        seen = s.text()
        s.fkey(1)
        s.frames(200)
        return seen


    def state(name):                    # a program's state in the system's table (0: not there)
        for k in range(24):
            e = s.cpc.read_ram(sym["PROCTAB"] + 64 * k, 64)
            if e[0] and e[52:60].split(b"\0")[0].decode("latin1") == name:
                return e[0]
        return 0

    def menu_rows():                    # the start menu open: its window's place, and its lines' texts
        i = desk("g_menu")
        if i > 11:
            return None
        base = procs()["desk"][0] + 56 + dmap["g_win"] + 512 * i
        x, y, w, h = (s.word(base + k) for k in (10, 12, 14, 16))
        return x, y, [line_text(x + 3, y + 2 + 10 * k + 1, 12) for k in range((h - 4) // 10)]

    def start(title):                   # the start menu, and a click on the entry of that title
        click(2, 194)
        got = menu_rows() if wait(lambda: menu_rows() is not None, 20) else None
        if not got:
            return False, got
        x, y, rows = got
        hit = [k for k, t in enumerate(rows) if title in t]
        if not hit:
            return False, got
        click(x + 6, y + 2 + 10 * hit[0] + 5)
        return True, got

    def played(n):                      # the game has the screen: Mode 0 and its pattern
        ram = s.screen_ram()
        return s.cpc.mode == 0 and ram[at(10, 10)] == 0xC3 and ram[at(70, 150)] == 0x3C

    until(s, "desk -k", "k", 6000)
    s.line("startx", settle=0)
    check("startx: the desktop", wait(lambda: s.cpc.mode == 1) and wait(lambda: "desk" in procs()), lambda: (s.cpc.mode, procs()))
    s.frames(400)
    tty2("desknote /root/t.txt &", first=True)
    NX, NY = 7, 8 + 19 + 14
    row = lambda r, n=30: "".join(c for c, _ in cells(NX, NY + 7 * r, n)).rstrip()
    away()
    check("Notepad shows its file", wait(lambda: row(0)[1:] == "he desktop is back"), lambda: row(0))
    for title, pages in (("Play small", 0), ("Play large", 80)):
        ok, got = start(title)
        check("the start menu has %s, a click on it" % title, ok, lambda: got)
        check("%s: the screen is the game's, in Mode 0 with its pattern" % title, wait(lambda: played(pages), 120),
              lambda: (s.cpc.mode, procs(), s.text()))
        shot("game%d" % pages)
        check("the game and the shell that started it run; the desktop sleeps",
              "playt" in procs() and "sh" in procs() and state("desk") not in (0, 1, 5), lambda: (procs(), state("desk")))
        s.type("zzz")                   # (typed while the game has the console: nobody's afterwards)
        s.frames(50)
        s.cpc.key_down(" ")
        s.frames(10)
        s.cpc.key_up(" ")
        check("SPACE: the game ends and the desktop has the screen again, in its mode",
              wait(lambda: "playt" not in procs() and s.cpc.mode == 1, 120), lambda: (s.cpc.mode, procs()))
        away()
        check("its windows are drawn again: Notepad's text, with nothing of what was typed meanwhile",
              wait(lambda: row(0)[1:] == "he desktop is back"), lambda: row(0))
        shot("back%d" % pages)
        seen = tty2("cat /tmp/playt.out; rm /tmp/playt.out")
        check("the game says that it played%s" % (", its %d pages of memory its own all the while" % pages if pages else ""),
              "played" in seen, seen)
    # the game itself, from its package's own entry
    ok, got = start("Vrouves 2")
    check("the start menu has Vrouves 2 (the entry of its package), a click on it", ok, lambda: got)
    title = lambda: s.cpc.mode == 0 and sum(1 for y in range(40, 104) for x in range(80) if s.screen_ram()[at(x, y)]) > 4000
    check("Vrouves 2: its title, in Mode 0 with the picture of the village", wait(title, 240), lambda: (s.cpc.mode, procs()))
    shot("vrouves2")
    check("it runs under a shell of the desktop's, 80 pages over the desktop's 86",
          procs().get("vrouves2", (0, 0))[1] == 80 and "sh" in procs(), procs)
    s.cpc.key_down(0x03)                # ESC on the title ends the game
    s.frames(4)
    s.cpc.key_up(0x03)
    check("ESC: the game ends and the desktop is back, in its mode", wait(lambda: "vrouves2" not in procs() and s.cpc.mode == 1, 240),
          lambda: (s.cpc.mode, procs()))
    away()
    check("with its windows: Notepad's text", wait(lambda: row(0)[1:] == "he desktop is back"), lambda: row(0))
    click(2, 194)
    check("and the start menu opens as before", wait(lambda: menu_rows() is not None, 20), lambda: desk("g_menu"))
    print("deskplay: %d failed" % bad if bad else "deskplay: all passed")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
