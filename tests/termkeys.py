#!/usr/bin/env python3
"""Test the cursor keys in the editors of a terminal, where their bytes come one at a time (plan
item 194: "the cursor keys write in the editors instead of moving the cursor").

    python3 tests/termkeys.py [SHOTS]     (or: make test-termkeys)

On a console the three bytes of a cursor key (ESC [ C) are in the terminal at once. In a Terminal
window of the desktop, over telnet and over ssh another program types them in one after the other
(TIOCSTI), and a program that looked for the rest right behind the ESC found nothing: the ESC
counted alone and "[C" went into the text. On the 1MB emulator, with the desktop running:
  - joe in a Terminal window: right twice and a letter: the letter is after the second letter of
    the line, and no bracket is in it; down and a letter: on the second line;
  - fm in a Terminal window: down moves its bar and does not leave it (ESC alone leaves fm);
  - cpk's menu in a Terminal window (plan item 210): down goes down, right opens a group, left leaves it;
  - joe on the console, as before.

It wants the 1MB emulator: CPCEMU_DIR=build/cpcemu1m. SHOTS: a prefix for pictures of the screen.
"""
import os, re, shutil, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, "build", "termkeys")
bad = 0
TEXT = "abcdef\nsecond\n"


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
    from cpctest import K_RIGHT, K_DOWN, K_LEFT
    import cc as cctest
    import deskprof
    os.makedirs(BUILD, exist_ok=True)
    shots = sys.argv[1] if len(sys.argv) > 1 else None
    files = {"DESKMOD": "desk/kmod.bin", "DESK": "desk/DESK", "STARTX": "desk/STARTX", "DESK.1": "desk/DESK.1",
             "DESKTERM": "desk/DESKTERM", "JOE": "joe/JOE", "FM": "FM", "CPK": "cpk/CPK"}
    for name, path in files.items():
        shutil.copy(os.path.join(ROOT, "build", path), os.path.join(BUILD, name))
    b = TEXT.encode()
    open(os.path.join(BUILD, "T.TXT"), "wb").write(b + b"\x1a" * (-len(b) % 128))
    b = (b"P one\nV 1.0\nD The first package\nG first\nT first First group\nT second Second group\nS 10\nI 10\nH 0\nF one.lpk\n\n"
         b"P two\nV 2.0\nD The other package\nG second\nS 10\nI 10\nH 0\nF two.lpk\n")
    open(os.path.join(BUILD, "I.TXT"), "wb").write(b + b"\x1a" * (-len(b) % 128))
    discs = [("tk1.dsk", ("DESKMOD", "DESK", "STARTX", "DESKTERM", "T.TXT", "I.TXT")), ("tk2.dsk", ("DESK.1", "JOE", "FM", "CPK"))]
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
            subprocess.run(["iDSK", name, "-i", f, "-t", "0" if f.endswith(".TXT") else "2"], cwd=BUILD, check=True,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        if cpctest.disc_free(d)[0] < 0:
            sys.exit("FAIL: the test disc %s is full" % d)
    s = cctest.login(os.path.join(BUILD, "tk1.dsk"))
    until = cctest.until
    sym = s.sym
    failed = []
    for c in ["mkdir /usr/lib; mkdir /usr/lib/desk", "cp /media/fd0/deskmod /usr/lib/desk/kmod.bin",
              "cp /media/fd0/desk /usr/bin/desk", "cp /media/fd0/startx /usr/bin/startx",
              "cp /media/fd0/deskterm /usr/bin/deskterm", "cp /media/fd0/t.txt /root/t.txt; cp /root/t.txt /root/u.txt",
              "mkdir /root/r; cp /media/fd0/i.txt /root/r/INDEX",
              "disc2", "cp /media/fd0/cpk /usr/bin/cpk", "cp /media/fd0/desk.1 /usr/bin/desk.1", "cp /media/fd0/joe /usr/bin/joe", "cp /media/fd0/fm /usr/bin/fm",
              "chmod 755 /usr/bin/desk* /usr/bin/startx /usr/bin/joe /usr/bin/fm /usr/bin/cpk"]:
        if c.startswith("disc"):
            cctest.swap(s, os.path.join(BUILD, discs[int(c[4]) - 1][0]))
        elif not until(s, c, "i", 6000) and not c.startswith("mkdir"):
            failed.append(c)
    check("installed: the desktop, Terminal, joe and fm", not failed, lambda: (failed, s.text()))

    # ---- on the console, before the desktop: as it always was
    s.line("joe /root/u.txt", settle=0)
    s.wait_for("abcdef")
    s.press(K_RIGHT)
    s.press(K_RIGHT)
    s.type("X")
    s.frames(60)
    check("joe on the console: right twice and a letter", "abXcdef" in s.text(), s.text)
    s.ctrl("c")                         # leave without saving: joe asks
    s.frames(60)
    s.type("y")
    s.wait_for("root@lincpc")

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


    until(s, "desk -k", "k", 6000)
    s.line("startx", settle=0)
    check("startx: the desktop", wait(lambda: s.cpc.mode == 1) and wait(lambda: "desk" in procs()), lambda: (s.cpc.mode, procs()))
    s.frames(400)
    # a Terminal window is at (0, 0), its grid of 80 columns under its title: a row is 7 lines
    trow = lambda r: "".join(c for c, _ in cells(0, 10 + 7 * r, 80)).rstrip()
    screen = lambda: [trow(r) for r in range(24)]
    tty2("deskterm /usr/bin/joe /root/t.txt &", first=True)
    away()
    check("joe in a Terminal window shows the file", wait(lambda: any(l.replace("?", "a", 1) == "abcdef" for l in screen())),
          lambda: screen()[:4])
    s.press(K_RIGHT)
    s.frames(60)
    s.press(K_RIGHT)
    s.frames(60)
    s.type("X")
    check("right twice and a letter: the letter is behind the second one, and no bracket is in the text",
          wait(lambda: any(l.replace("?", "c", 1) == "abXcdef" for l in screen()), 20) and not any("[" in l for l in screen()[1:4]),
          lambda: screen()[:4])
    s.press(K_DOWN)
    s.frames(60)
    s.type("Y")
    check("down and a letter: in the second line, under where the cursor was",
          wait(lambda: any(l.replace("?", "c", 1).startswith("secYond") or l.replace("?", "o", 1) == "secYond" for l in screen()), 20),
          lambda: screen()[:4])
    shot("joe")
    s.ctrl("c")
    s.frames(100)
    s.type("y")                         # (leave without saving; the window goes with its program)
    check("joe ends and its window with it", wait(lambda: "joe" not in procs() and "deskterm" not in procs(), 40), procs)
    tty2("deskterm /usr/bin/fm /root &")
    away()
    check("fm in a Terminal window", wait(lambda: "fm" in procs() and any("t.txt" in l for l in screen())), lambda: (procs(), screen()[:6]))
    s.press(K_DOWN)
    s.frames(150)
    check("down: fm is still there (an ESC alone would have left it)", "fm" in procs() and any("t.txt" in l for l in screen()),
          lambda: (procs(), screen()[:6]))
    shot("fm")
    tty2("deskterm /usr/bin/cpk -s /root/r &")
    away()
    line = lambda t: next((l for l in screen() if t in l), "")
    check("cpk's menu in a Terminal window", wait(lambda: "Second group" in line("Second")), lambda: (procs(), screen()))
    s.press(K_DOWN)
    s.frames(100)
    s.press(K_RIGHT)
    check("down, right: the second group's package", wait(lambda: "The other package" in line("two"), 40), screen)
    shot("cpk")
    s.press(K_LEFT)
    check("left: the groups again", wait(lambda: "First group" in line("First"), 40), screen)
    s.type("q")
    check("Q: it ends", wait(lambda: "cpk" not in procs(), 40), procs)
    print("termkeys: %d failed" % bad if bad else "termkeys: all passed")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
