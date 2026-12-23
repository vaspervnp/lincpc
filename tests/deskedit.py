#!/usr/bin/env python3
"""Test selecting, cutting, copying and pasting text in the desktop's editors, and the Copy buttons
of SuperBASIC's help (plan items 190, 191).

    python3 tests/deskedit.py [SHOTS]     (or: make test-deskedit)

On the 1MB emulator: the desktop on the first console, Notepad (sdk/desk/notepad.cpp over edit.h)
with a file that has a Greek line, then the SuperBASIC editor and the help's book. What the windows
show is read back glyph by glyph, and what is selected by its cells' ground (pale on blue: pen 3):
  - SHIFT and a cursor key (the real keys of the matrix: the desktop looks there for SHIFT) select;
    CTRL+C copies: the clipboard, /tmp/.clip0, holds it; a cursor key alone ends the selection;
  - CTRL+V pastes at the cursor; what is typed takes a selection's place; DEL rubs one out;
  - the mouse, its button held from one cell to another, selects between them;
  - the Edit menu: Select line, Cut, Paste, Select word, Select all, Copy;
  - a cursor key alone (the keyboard's own key) moves the cursor and writes nothing;
  - Greek letters go to the clipboard as UTF-8 and come back a byte each (the file saved has
    them once more, as UTF-8);
  - the help: a click on the Copy button above a program's lines, the button says Copied, the
    clipboard holds those lines; CTRL+V in the SuperBASIC editor puts them in the program;
  - the SuperBASIC editor: the mouse selects, its hint lines name the keys, Edit's Select all.

It wants the 1MB emulator: CPCEMU_DIR=build/cpcemu1m. SHOTS: a prefix for pictures of the screen.
"""
import os, re, shutil, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, "build", "deskedit")
bad = 0
TEXT = "alpha beta gamma\nsecond line\n\u03c4\u03c1\u03af\u03c4\u03b7 \u03b3\u03c1\u03b1\u03bc\u03bc\u03ae\nlast\n"
PROG = "rem a test\n"


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        bad += 1
        if show is not None:
            print(show() if callable(show) else show)
    return ok


def book_sample():
    """A word of the help whose page has a program's lines near its top: the word, the line of the
    page above them (where their Copy button is) and the lines."""
    d = open(os.path.join(ROOT, "build", "sb", "HELP.HLP"), "rb").read()
    np, nn = d[4], d[5]
    at = 10
    off = [d[at + 2 * i] | d[at + 2 * i + 1] << 8 for i in range(np + 1)]
    at += 2 * (np + 1) + 3 * np
    name = [d[at + 2 * i] | d[at + 2 * i + 1] << 8 for i in range(nn)]
    page = d[at + 2 * nn:at + 3 * nn]
    pool = at + 3 * nn
    for i in range(nn):
        w = d[pool + name[i]:d.index(b"\0", pool + name[i])].decode("latin1")
        lines = d[off[page[i]]:off[page[i] + 1]].decode("latin1").split("\n")
        first = next((k for k, l in enumerate(lines) if l.startswith("\x05")), None)
        if first is None or not 2 <= first <= 12 or not w.isalpha() or len(w) < 3:
            continue
        run = []
        for l in lines[first:]:
            if not l.startswith("\x05"):
                break
            run.append(l[1:])
        if 2 <= len(run) <= 4 and all(len(l) < 40 for l in run):
            return w, first - 1, run
    sys.exit("FAIL: no page of the help has a short program near its top")


def main():
    import cpctest
    from cpctest import K_RIGHT, K_DOWN, K_LEFT, K_UP
    import cc as cctest
    import deskprof
    os.makedirs(BUILD, exist_ok=True)
    shots = sys.argv[1] if len(sys.argv) > 1 else None
    word, bline, sample = book_sample()
    files = {"DESKMOD": "desk/kmod.bin", "DESK": "desk/DESK", "STARTX": "desk/STARTX", "DESK.1": "desk/DESK.1",
             "DESKNOTE": "desk/DESKNOTE", "DESKSB": "desk/DESKSB", "SBHELP": "desk/SBHELP", "HELP.HLP": "sb/HELP.HLP"}
    for name, path in files.items():
        shutil.copy(os.path.join(ROOT, "build", path), os.path.join(BUILD, name))
    shutil.copy(os.path.join(ROOT, "build", "sb", "help.txt"), os.path.join(BUILD, "HELP.TXT"))
    for name, text in (("T.TXT", TEXT), ("P.SB", PROG)):
        b = text.encode("utf-8")
        open(os.path.join(BUILD, name), "wb").write(b + b"\x1a" * (-len(b) % 128))
    plain = ("HELP.TXT", "T.TXT", "P.SB", "HELP.HLP")
    discs = [("de1.dsk", ("DESKMOD", "DESK", "STARTX", "T.TXT", "P.SB")),
             ("de2.dsk", ("DESK.1", "DESKNOTE", "DESKSB", "HELP.TXT")),
             ("de3.dsk", ("SBHELP", "HELP.HLP"))]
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
            subprocess.run(["iDSK", name, "-i", f, "-t", "0" if f in plain else "2"], cwd=BUILD, check=True,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        if cpctest.disc_free(d)[0] < 0:
            sys.exit("FAIL: the test disc %s is full" % d)
    s = cctest.login(os.path.join(BUILD, "de1.dsk"))
    until = cctest.until
    sym = s.sym
    failed = []
    for c in ["mkdir /usr/lib; mkdir /usr/lib/desk; mkdir /usr/share; mkdir /usr/share/sb",
              "cp /media/fd0/deskmod /usr/lib/desk/kmod.bin", "cp /media/fd0/desk /usr/bin/desk",
              "cp /media/fd0/startx /usr/bin/startx", "cp /media/fd0/t.txt /root/t.txt", "cp /media/fd0/p.sb /root/p.sb",
              "disc2", "cp /media/fd0/desk.1 /usr/bin/desk.1", "cp /media/fd0/desknote /usr/bin/desknote",
              "cp /media/fd0/desksb /usr/bin/desksb", "cp /media/fd0/help.txt /usr/share/sb/help.txt",
              "disc3", "cp /media/fd0/sbhelp /usr/bin/sbhelp", "cp /media/fd0/help.hlp /usr/share/sb/help.hlp",
              "chmod 755 /usr/bin/desk* /usr/bin/startx /usr/bin/sbhelp"]:
        if c.startswith("disc"):
            cctest.swap(s, os.path.join(BUILD, discs[int(c[4]) - 1][0]))
        elif not until(s, c, "i", 6000) and not c.startswith("mkdir"):
            failed.append(c)
    check("installed: the desktop, Notepad, the SuperBASIC editor, the help and its book", not failed, lambda: (failed, s.text()))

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

    def shift(code, n=1):               # SHIFT held, a cursor key pressed n times: the matrix's keys
        s.cpc.key_down(0x0E)
        s.frames(6)
        for _ in range(n):
            s.cpc.key_down(code)
            s.frames(5)
            s.cpc.key_up(code)
            s.frames(12)
        s.cpc.key_up(0x0E)
        s.frames(40)

    def menu(wx, wy, m, k):             # item k of the menu whose title starts at column m of a window at wx, wy
        click(wx + 1 + m + 1, wy + 10 + 4)
        click(wx + 1 + m + 2, wy + 10 + 9 - 1 + 2 + 10 * k + 4)
        away()

    LEFT, RIGHT, DOWN, UP = 0x08, 0x09, 0x0A, 0x0B

    until(s, "desk -k", "k", 6000)
    s.line("startx", settle=0)
    check("startx: the desktop", wait(lambda: s.cpc.mode == 1) and wait(lambda: "desk" in procs()), lambda: (s.cpc.mode, procs()))
    s.frames(400)

    # ---- Notepad: its window at (6, 8), the grid a column in at line 8 + 19 + 14, the status under it
    tty2("desknote /root/t.txt &", first=True)
    NX, NY = 7, 8 + 19 + 14
    NST = NY + 17 * 7 + 2
    row = lambda r, n=30: "".join(c for c, _ in cells(NX, NY + 7 * r, n)).rstrip()
    sel = lambda r, n=30: [c for c, (_, g) in enumerate(cells(NX, NY + 7 * r, n)) if g == 3]
    status = lambda: line_text(NX, NST, 32).rstrip()
    away()
    check("Notepad shows the file (the cursor on its first letter)",
          wait(lambda: row(0)[1:] == "lpha beta gamma" and row(1) == "second line" and row(3) == "last"),
          lambda: [row(r) for r in range(5)])
    check("and has an Edit menu beside File", line_text(6 + 2, 8 + 10, 12).startswith("File  Edit"),
          lambda: line_text(6 + 2, 8 + 10, 20))
    cur = lambda r, n=30: [c for c, (_, g) in enumerate(cells(NX, NY + 7 * r, n)) if g == 1]   # (the cursor's cell:
    for code, want in ((RIGHT, [1]), (LEFT, [0])):          # its ground is the ink)
        s.cpc.key_down(code)            # (the real keys, as a keyboard's: the desktop moves its pointer
        s.frames(5)                     # by them too)
        s.cpc.key_up(code)
        s.frames(40)
        away()
        check("a cursor key alone moves the cursor and writes nothing (%s)" % ("right" if code == RIGHT else "left"),
              wait(lambda: cur(0) == want and row(0) == "alpha beta gamma", 20), lambda: (cur(0), row(0)))
    shift(RIGHT, 5)
    away()
    check("SHIFT and right, five times: the five letters are selected (pale on blue)",
          wait(lambda: sel(0) == [0, 1, 2, 3, 4]) and not sel(1), lambda: (sel(0), sel(1), cells(NX, NY, 8)))
    check("the status names the keys", status() == "CTRL+C copies, CTRL+X cuts", status)
    shot("selected")
    s.ctrl("c")
    check("CTRL+C: the status says Copied, the selection stays", wait(lambda: status() == "Copied") and sel(0) == [0, 1, 2, 3, 4],
          lambda: (status(), sel(0)))
    seen = tty2("cat /tmp/.clip0; echo '<'; wc /tmp/.clip0")
    check("the clipboard holds it: /tmp/.clip0 is alpha, five bytes", "alpha<" in seen.replace("\n", "") and " 5 " in seen, seen)
    s.press(K_DOWN)
    s.frames(40)
    check("a cursor key alone: nothing is selected", wait(lambda: not sel(0) and not sel(1)), lambda: (sel(0), sel(1)))
    s.ctrl("v")
    check("CTRL+V pastes it at the cursor (second line, after five letters)",
          wait(lambda: row(1).replace("?", "d", 1) == "seconalphad line") and status() == "Pasted", lambda: (row(1), status()))
    shift(LEFT, 5)
    away()
    check("SHIFT and left: selected back to the cursor (which shows on the first of the five)",
          wait(lambda: sel(1) == [6, 7, 8, 9]), lambda: (sel(1), row(1)))
    s.type("X")
    check("what is typed takes the selection's place", wait(lambda: row(1).replace("?", "d", 1) == "seconXd line") and not sel(1),
          lambda: (row(1), sel(1)))
    shift(LEFT, 1)
    s.press(127)                        # DEL
    check("DEL rubs the selection out", wait(lambda: row(1)[:5] + row(1)[6:] == "seconline" or row(1) == "second line"),
          lambda: row(1))
    # the mouse: from the b of beta to the space after it, the button held
    drag(NX + 6, NY + 3, NX + 10, NY + 3)
    away()
    check("the mouse, held from one letter to another: selected between them",
          wait(lambda: sel(0) == [6, 7, 8, 9]), lambda: (sel(0), row(0)))
    drag(NX + 2, NY + 3, NX + 4, NY + 7 + 3)
    away()
    check("and over two lines: the rest of the first with its end, the start of the second",
          wait(lambda: sel(0) == list(range(2, 17)) and sel(1) == [0, 1, 2, 3]), lambda: (sel(0), sel(1)))
    shot("mouse")
    click(NX + 1, NY + 3)               # a click: the cursor there, nothing selected
    check("a click ends the selection", wait(lambda: not sel(0) and not sel(1)), lambda: (sel(0), sel(1)))
    # the Edit menu (its title 6 columns after File's): Cut, Copy, Paste, Select all, word, line
    menu(6, 8, 6, 5)
    check("Edit, Select line: the line and its end", wait(lambda: sel(0) == list(range(17))), lambda: (sel(0), row(0)))
    menu(6, 8, 6, 0)
    check("Edit, Cut: the line is gone, the status says Cut",
          wait(lambda: row(0)[1:] == "econd line" and status() == "Cut"), lambda: ([row(r) for r in range(3)], status()))
    menu(6, 8, 6, 2)
    check("Edit, Paste: it is back", wait(lambda: row(0) == "alpha beta gamma" and row(1)[1:] == "econd line"),
          lambda: [row(r) for r in range(3)])
    s.press(K_UP)
    for _ in range(8):
        s.press(K_RIGHT)
    s.frames(40)
    menu(6, 8, 6, 4)
    check("Edit, Select word: the word the cursor is in", wait(lambda: sel(0) == [6, 7, 8, 9]), lambda: (sel(0), row(0)))
    menu(6, 8, 6, 3)
    check("Edit, Select all: every line", wait(lambda: sel(0) == list(range(17)) and sel(1) == list(range(12)) and sel(3) == [0, 1, 2, 3, 4]),
          lambda: [sel(r) for r in range(5)])
    menu(6, 8, 6, 1)
    check("Edit, Copy", wait(lambda: status() == "Copied"), status)
    want = len(TEXT.encode("utf-8"))
    seen = tty2("wc /tmp/.clip0")
    check("the clipboard holds the text with its Greek letters as UTF-8 (%d bytes)" % want, " %d " % want in seen, seen)
    s.press(K_DOWN)                     # (the end of the text: the cursor after the last line)
    s.ctrl("v")
    check("pasted at the end: the text twice (Greek letters a byte each in the editor)",
          wait(lambda: row(4) == "alpha beta gamma" and row(7) == "last" and len(row(6)) == 12),
          lambda: [row(r) for r in range(9)])
    s.ctrl("s")
    check("saved", wait(lambda: status() == "Saved"), status)
    seen = tty2("wc /root/t.txt")
    check("the file has the text twice, as UTF-8 (%d bytes)" % (2 * want), " %d " % (2 * want) in seen, seen)
    shot("notepad")
    # How long things take, in frames of the screen (50 a second), with a window full of text: for
    # plan item 193. Not checks: the numbers are printed.
    def took(act, test, limit=1500):
        act()
        for n in range(0, limit, 2):
            if test():
                return n
            s.frames(2)
        return -1
    for _ in range(3):                  # (the text four times more: 24 lines, 17 of them in the window)
        s.ctrl("v")
        wait(lambda: status() == "Pasted", 20)
        s.type(" ")
        s.frames(30)
    s.frames(100)
    away()
    full = lambda: all(sel(r) for r in range(17))
    none = lambda: not any(sel(r) for r in range(17))
    times = []
    times.append(("Select all, 17 rows shown selected", took(lambda: s.ctrl("a"), full)))
    times.append(("Copy of all the text", took(lambda: s.ctrl("c"), lambda: status() == "Copied")))
    times.append(("a cursor key: the 17 rows plain again", took(lambda: s.press(K_UP), none)))
    times.append(("Paste of all of it", took(lambda: s.ctrl("v"), lambda: status() == "Pasted")))
    s.ctrl("a")
    wait(full, 40)
    times.append(("a letter typed over everything", took(lambda: s.type("q"), lambda: row(0)[:1] in ("q", "?") and row(1) == "")))
    for what, n in times:
        print("      (%s: %s frames)" % (what, n))
    menu(6, 8, 0, 4)                    # File, Quit: twice, the text is not saved
    menu(6, 8, 0, 4)                    # File, Quit (the desktop has six grids' room: the editor's and the
    check("Notepad leaves", wait(lambda: "desknote" not in procs(), 40), procs)     # help's take five)

    # ---- the SuperBASIC editor at (4, 4), and the help at (16, 40) at a word's page
    tty2("desksb /root/p.sb &")
    GX, GY = 5, 4 + 19 + 14
    ST = GY + 17 * 7 + 2
    brow = lambda r, n=44: "".join(c for c, _ in cells(GX, GY + 7 * r, n)).rstrip()
    bsel = lambda r, n=44: [c for c, (_, g) in enumerate(cells(GX, GY + 7 * r, n)) if g == 3]
    hint = lambda k: "".join(c for c, _ in cells(GX, ST + 10 + 7 * (k - 1), 56)).rstrip()
    away()
    check("the SuperBASIC editor shows its program", wait(lambda: brow(0)[1:] == "em a test"), lambda: brow(0))
    check("and has Edit between File and Run", line_text(4 + 2, 4 + 10, 26).startswith("File  Edit  Run  Help"),
          lambda: line_text(4 + 2, 4 + 10, 30))
    tty2("sbhelp %s &" % word)
    HX, HY = 17, 40 + 10 + 14
    hrow = lambda r: "".join(c for c, _ in cells(HX, HY + 7 * r, 56))
    away()
    check("the help at the page of %s: a Copy button above its program's lines" % word,
          wait(lambda: hrow(bline)[49:55] == " Copy " and hrow(bline + 1)[1:].rstrip() == sample[0]),
          lambda: [hrow(r) for r in range(bline + 3)])
    hsel = lambda r: [c for c, (_, g) in enumerate(cells(HX, HY + 7 * r, 56)) if g == 3]
    check("the button is pale on blue, as a heading is", wait(lambda: hsel(bline) == list(range(49, 55))), lambda: hsel(bline))
    shot("help")
    click(HX + 51, HY + 7 * bline + 3)
    away()
    check("a click on it: the button says Copied", wait(lambda: hrow(bline)[49:55] == "Copied"), lambda: hrow(bline))
    seen = tty2("cat /tmp/.clip0; echo '<'")
    got = seen.split("<")[0].strip().split("\n")
    check("the clipboard holds the program's %d lines" % len(sample), [l.rstrip() for l in got[-len(sample):]] == sample, seen)
    s.press(27)                         # ESC closes the help: the editor is in front again
    s.frames(150)
    s.ctrl("v")
    away()
    check("CTRL+V in the editor: the lines are in the program, before what it had",
          wait(lambda: [brow(r) for r in range(len(sample))] == sample and brow(len(sample))[1:] == "em a test"),
          lambda: [brow(r) for r in range(len(sample) + 2)])
    check("and the status says Pasted", wait(lambda: line_text(GX, ST, 32).rstrip() == "Pasted"), lambda: line_text(GX, ST, 32))
    shot("pasted")
    drag(GX + 0, GY + 3, GX + 3, GY + 3)
    away()
    check("the mouse selects in the editor, and its hint lines name the keys",
          wait(lambda: bsel(0) == [0, 1, 2] and hint(1).startswith("SHIFT+arrows or the mouse") and hint(2).startswith("^C copies")),
          lambda: (bsel(0), hint(1), hint(2)))
    s.ctrl("x")
    check("CTRL+X cuts", wait(lambda: brow(0)[1:] == sample[0][4:] and not bsel(0)), lambda: brow(0))
    menu(4, 4, 6, 3)
    check("Edit, Select all (CTRL+A is the help here)", wait(lambda: bsel(0) == list(range(len(sample[0]) - 3 + 1))
          and len(bsel(len(sample))) == len(PROG)), lambda: [bsel(r) for r in range(len(sample) + 1)])
    print("deskedit: %d failed" % bad if bad else "deskedit: all passed")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
