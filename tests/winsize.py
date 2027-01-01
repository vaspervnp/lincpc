#!/usr/bin/env python3
"""Test the sizes of the desktop's windows (plan item 172).

    python3 tests/winsize.py [SHOTS]     (or: make test-winsize; the 1MB emulator)

A window's size is the user's: the box in its title makes it the whole desktop and back; its
title let go at a side of the screen makes it that half of the desktop (the left, the right,
the top, the bottom; a quarter at a corner), and let go elsewhere its own size again; its right
edge, its bottom and its corner are dragged to any size. What is checked: where the desktop
has each window after every one of those (its table, read from desk's memory) and what the
screen shows. Notepad lays itself out for its window (EV_SIZE, ctl_place): more columns and
lines of its text, its scroll bar and its status line where they belong, the keys and a click
in the new place. Hello does not: in a window too small for them its button and its field are
not drawn and take no click, and they are back when it is larger. On a desktop in Mode 0 the
whole desktop is 40 columns. SHOTS: a prefix for pictures of the screen.
"""
import os, re, shutil, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, "build", "winsize")
bad = 0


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
    import deskrig
    shots = sys.argv[1] if len(sys.argv) > 1 else None
    os.makedirs(BUILD, exist_ok=True)
    src = {"DESKMOD": "desk/kmod.bin", "DESK": "desk/DESK", "STARTX": "desk/STARTX", "DESKHI": "desk/DESKHI",
           "DESKNOTE": "desk/DESKNOTE", "DESKMD": "desk/DESKMD", "DESKFILE": "desk/DESKFILE", "DESKTERM": "desk/DESKTERM",
           "DESKOPEN": "desk/DESKOPEN", "DESKHICS": "desk/DESKHICS", "DESKSB": "desk/DESKSB", "DESKWEB": "desk/DESKWEB",
           "DESKCALC": "desk/DESKCALC"}
    desk1 = ("DESK.1",) if os.path.exists(os.path.join(ROOT, "build", "desk", "DESK.1")) else ()
    for f in desk1:
        src[f] = "desk/DESK.1"
    for name, path in src.items():
        shutil.copy(os.path.join(ROOT, "build", path), os.path.join(BUILD, name))
    # 24 lines of 74 characters, each its own: what a larger window shows more of
    lines = ["%02d " % k + "".join(chr(97 + (k * 7 + j) % 26) for j in range(71)) for k in range(24)]
    text = ("\n".join(lines) + "\n").encode()
    open(os.path.join(BUILD, "LONG.TXT"), "wb").write(text + b"\x1a" * (-len(text) % 128))
    words = ["w%02d" % k for k in range(30)]        # a paragraph for Markdown's page: it wraps at the window's width
    para = (" ".join(words) + "\n").encode()
    open(os.path.join(BUILD, "PARA.MD"), "wb").write(para + b"\x1a" * (-len(para) % 128))
    notes = (b"Windows of any size\n\nDrag a window's right edge, its\nbottom or its corner.\n\nLet its title go at a side of\n"
             b"the screen for that half of the\ndesktop, at a corner for a\nquarter.\n\nThe arrow up in the title is\n"
             b"the whole desktop.\n")   # (for the picture of docs/DESKTOP.md, with SHOTS)
    open(os.path.join(BUILD, "NOTES.TXT"), "wb").write(notes + b"\x1a" * (-len(notes) % 128))
    wwords = ["v%02d" % k for k in range(60)]       # a page for Web: a paragraph that wraps at the window's width
    html = ("<html><body><p>" + " ".join(wwords) + "</p></body></html>\n").encode()
    open(os.path.join(BUILD, "W.HTM"), "wb").write(html + b"\x1a" * (-len(html) % 128))
    dsk, dsk2, dsk3 = os.path.join(BUILD, "ws.dsk"), os.path.join(BUILD, "ws2.dsk"), os.path.join(BUILD, "ws3.dsk")
    shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
    cpctest.disc_remove(dsk, "FM", "NEOFETCH", "SERVICE", "CPK", "MORE")
    for d in (dsk2, dsk3):
        if os.path.exists(d):
            os.remove(d)
        subprocess.run(["iDSK", os.path.basename(d), "-n"], cwd=BUILD, check=True, stdout=subprocess.DEVNULL,
                       stderr=subprocess.DEVNULL)
    for disc, files in (("ws.dsk", ("DESKMOD", "DESK", "STARTX")),
                        ("ws2.dsk", ("DESKHI", "DESKNOTE", "LONG.TXT", "DESKMD", "DESKFILE", "PARA.MD", "NOTES.TXT", "DESKTERM",
                                     "DESKOPEN", "DESKHICS", "DESKSB") + desk1),
                        ("ws3.dsk", ("DESKWEB", "DESKCALC", "W.HTM"))):
        for f in files:
            subprocess.run(["iDSK", disc, "-i", f, "-t", "0" if f.endswith((".TXT", ".MD", ".HTM")) else "2"], cwd=BUILD,
                           check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    if min(cpctest.disc_free(d)[0] for d in (dsk, dsk2, dsk3)) < 0:
        sys.exit("FAIL: a test disc is full")
    s = cctest.login(dsk)
    until = cctest.until
    failed = []
    for i, c in enumerate(["mkdir /usr/lib; mkdir /usr/share", "mkdir /usr/share/desk",
                           "mkdir /usr/lib/desk; mkdir /usr/share/desk/apps",
                           "cp /media/fd0/deskmod /usr/lib/desk/kmod.bin",
                           "cp /media/fd0/desk /usr/bin/desk", "cp /media/fd0/startx /usr/bin/startx",
                           "disc2"] + ["cp /media/fd0/desk.1 /usr/bin/desk.1; chmod 755 /usr/bin/desk.1" for _ in desk1] + [
                           "cp /media/fd0/deskhi /usr/bin/deskhello", "cp /media/fd0/desknote /usr/bin/desknotepad",
                           "cp /media/fd0/long.txt /root/long.txt", "chmod 755 /usr/bin/desk /usr/bin/startx",
                           "chmod 755 /usr/bin/desknotepad /usr/bin/deskhello",
                           "cp /media/fd0/deskmd /usr/bin/deskmd", "cp /media/fd0/deskfile /usr/bin/deskfiles",
                           "chmod 755 /usr/bin/deskmd /usr/bin/deskfiles", "cp /media/fd0/para.md /root/para.md",
                           "cp /media/fd0/deskterm /usr/bin/deskterm", "cp /media/fd0/deskopen /usr/bin/deskopen",
                           "cp /media/fd0/deskhics /usr/bin/deskhellocs", "cp /media/fd0/desksb /usr/bin/desksb",
                           "chmod 755 /usr/bin/deskterm /usr/bin/deskopen", "chmod 755 /usr/bin/deskhellocs /usr/bin/desksb",
                           "disc3", "cp /media/fd0/deskweb /usr/bin/deskweb", "cp /media/fd0/deskcalc /usr/bin/deskcalc",
                           "chmod 755 /usr/bin/deskweb /usr/bin/deskcalc", "cp /media/fd0/w.htm /root/w.html"]):
        if c in ("disc2", "disc3"):
            cctest.swap(s, dsk2 if c == "disc2" else dsk3)
            continue
        if not until(s, c, "i%d" % i) and i >= 3:
            failed.append(c)
    check("installed: the desktop and its programs", not failed, failed)
    until(s, "echo mode 1 0 2 1 > /root/.deskrc", "rc")     # (the second desktop in Mode 0, the third in Mode 2)
    if shots:
        until(s, "mkdir /root/doc; cp /media/fd0/notes.txt /root/doc/notes.txt", "nt")
        until(s, "cp /media/fd0/para.md /root/doc/page.md; cp /root/doc/notes.txt /root/doc/todo.txt", "nt2")
    check("desk -k loads the module", until(s, "desk -k", "k2"), s.text)
    s.line("startx", settle=0)
    for _ in range(80):
        s.frames(25)
        if s.cpc.mode == 1:
            break
    s.frames(250)

    nums = [int(v) for v in re.findall(r"\d+", open(os.path.join(ROOT, "build", "desk", "font4.h")).read().split("{", 1)[1])]
    font, font8 = {}, {}
    for c in range(95):
        font.setdefault(tuple(nums[c * 8 + r] & 7 for r in range(1, 8)), chr(32 + c))
        font8.setdefault(tuple(nums[c * 8 + r] & 7 for r in range(8)), chr(32 + c))

    def at(x, y):
        return (y >> 3) * 80 + (y & 7) * 0x800 + x

    def cell(ram, col, y):              # the pens of a column's four pixels, in the screen's mode
        if s.cpc.mode == 1:
            b = ram[at(col, y)]
            return [((b >> (7 - p)) & 1) | ((b >> (3 - p)) & 1) << 1 for p in range(4)]
        out = []
        for b in ram[at(2 * col, y)], ram[at(2 * col + 1, y)]:
            out += [((b >> 7) & 1) | ((b >> 3) & 1) << 1, ((b >> 6) & 1) | ((b >> 2) & 1) << 1]
        return out

    def read(col, y, n, first, rows, table, pen):
        ram = s.screen_ram()
        out = ""
        for c in range(n):
            key = []
            for r in range(rows):
                p = cell(ram, col + c, y + r)
                key.append(sum(4 >> k for k in range(3) if p[first + k] == pen))
            out += table.get(tuple(key), "?")
        return out

    def line_text(col, y, n, pen=1):    # a label, a title, a button: the font's 8 rows from y
        return read(col, y, n, 0, 8, font8, pen).replace("0", "O")     # (one glyph for both)

    def grid_text(col, y, n, pen=1):    # a grid's row: the font's rows 1-7, a pixel to the right
        return read(col, y, n, 1, 7, font, pen)

    def paper(col, y):                  # the desktop itself there (its pen, 1: nothing over it)
        return set(cell(s.screen_ram(), col, y)) == {1}

    def shot(name):
        if shots:
            s.cpc.screenshot("%s.%s.png" % (shots, name), scale=2, aspect=True)

    sym, syms = s.sym, {}
    for l in open(os.path.join(ROOT, "build", "desk", "DESK.map")):
        if l.startswith("g D:"):
            syms[l.split()[2]] = int(l[4:8], 16)
    data = []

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

    def where():                        # desk's pointer: its data is found by the text of its clock
        if not data:
            for k in range(24):
                e = s.cpc.read_ram(sym["PROCTAB"] + 64 * k, 64)
                if e[0] and e[52:56] == b"desk":
                    area = 0x8000 + e[12] * 256
                    found = s.cpc.read_ram(area, 0xFF00 - area).find(b"13:")
                    if found >= 0:
                        data.append(area + found - syms["g_clock"])
        return (s.word(data[0] + syms["px"]), s.word(data[0] + syms["py"])) if data else None

    def win(title):                     # the desktop's window of that title: x, y, w, h, big, cut
        for i in range(12):
            e = s.cpc.read_ram(data[0] + syms["g_win"] + 512 * i, 512)
            if e[0] and bytes(e[18:44]).split(b"\0")[0].decode("latin-1").startswith(title):
                v = [e[k] | e[k + 1] << 8 for k in (10, 12, 14, 16)]
                return tuple(x - 65536 if x > 32767 else x for x in v) + (e[500], e[501])
        return None

    def state():                        # what desk holds, for a check that failed
        g = {n: s.word(data[0] + syms[n]) for n in ("g_drag", "g_size", "g_focus", "g_menu", "g_press", "g_nz", "px", "py")}
        ws = []
        for i in range(12):
            e = s.cpc.read_ram(data[0] + syms["g_win"] + 512 * i, 512)
            if e[0]:
                ws.append((i, e[0], bytes(e[18:44]).split(b"\0")[0].decode("latin-1"),
                           [e[k] | e[k + 1] << 8 for k in (10, 12, 14, 16)], e[498]))
        return g, ws

    def point(x, y):                    # (x counts Mode 1's pixels, 0-319, in both modes)
        for _ in range(20):
            p = where()
            if p is None or p == (x, y):
                break
            mouse(x - p[0], p[1] - y)
            moved, last = False, p
            for _ in range(150):
                s.frames(8)
                q = where()
                moved = moved or q != p
                if moved and q == last:
                    break
                last = q

    def col_x(col):                     # the middle of a column, in those pixels
        return col * 8 + 4 if s.cpc.mode == 0 else col * 4 + 2

    def click(col, y):
        point(col_x(col), y)
        mouse(0, 0, 1)
        s.frames(10)
        mouse(0, 0, 0)
        s.frames(60)

    def press():                        # the button down, and desk knows: an event that comes at the
        mouse(0, 0, 1)                  # end of one of its turns wakes nothing (it has read the mouse,
        for _ in range(25):             # and sleeps until the next event): then once more
            s.frames(2)
            if s.word(data[0] + syms["g_mb"]) & 1:
                return
            s.cpc.write_ram(sym["MOUSE_EVT"], b"\x01")

    def drag(col, y, col2, y2, px2=None):   # (px2: the pixel across to let go at, for the screen's sides)
        point(col_x(col), y)
        press()
        s.frames(10)
        point(col_x(col2) if px2 is None else px2, y2)
        mouse(0, 0, 0)
        s.frames(150)

    def wait(test, n=80):
        for _ in range(n):
            if test():
                return True
            s.frames(25)
        return test()

    def from_tty2(cmd, first=False):    # a program started from the second console
        s.fkey(2)
        s.frames(150)
        if first:
            s.line("root")
            s.frames(40)
            s.line("lincpc")
            s.wait_for("root@lincpc")
        s.line(cmd)
        s.frames(200)
        s.fkey(1)
        s.frames(200)

    def away():                         # the pointer off the windows, on the taskbar's free part
        point(200, 196)

    # ---- the corners of a window that is held (plan item 173) ----
    def marks(x, y, w, h):              # the bytes of the screen the four corners change, and how:
        m0, m2 = s.cpc.mode == 0, s.cpc.mode == 2       # an arm across of three columns and two lines,
        bpc = 2 if m0 else 1            # one down of eight lines, as wide as two of Mode 1's pixels
        hm = 0xCC if m0 else 0xFF
        lm, rm = (0x88, 0x44) if m0 else (0xF0, 0x0F) if m2 else (0xCC, 0x33)
        x1, y1, out = x + w - 1, y + h - 1, {}
        dots = lambda yy: (0x55 if yy & 1 else 0xAA) if m2 else 0xFF   # (Mode 2: every other pixel, the
        for cx in (x, x1 - 2):                                          # others on the next line: a grey
            for yy in (y, y + 1, y1 - 1, y1):                           # would stay grey)
                for b in range(3 * bpc):
                    out[at(cx * bpc + b, yy)] = hm & dots(yy)
        for yy in list(range(y + 2, y + 10)) + list(range(y1 - 9, y1 - 1)):
            out[at(x * bpc, yy)] = lm & dots(yy)
            out[at(x1 * bpc + bpc - 1, yy)] = rm & dots(yy)
        return out

    def changed(before, points):        # the bytes of the desktop that differ from `before`, and by
        ram, skip = s.screen_ram(), set()               # what, but under the pointer (then and now)
        for (qx, qy) in points:
            for yy in range(qy, min(qy + 10, 200)):
                for b in range(4):
                    skip.add(at((qx >> 2) + b, yy))
        return {a: before[a] ^ ram[a] for yy in range(189) for a in range(at(0, yy), at(0, yy) + 80)
                if before[a] != ram[a] and a not in skip}

    def cornered(before, points, rect): # nothing on the desktop changed but that rectangle's corners
        want = marks(*rect)
        got = changed(before, points)
        under = set()
        for (qx, qy) in points:
            for yy in range(qy, min(qy + 10, 200)):
                for b in range(4):
                    under.add(at((qx >> 2) + b, yy))
        want = {a: m for a, m in want.items() if a not in under}
        return got == want

    def held(what, before, p0, rect, title, place):
        check(what, wait(lambda: cornered(before, [p0, where()], rect), 20) and win(title)[:4] == place,
              lambda: (win(title), sorted(changed(before, [p0, where()]).items())[:12], sorted(marks(*rect).items())[:6]))

    rig = deskrig.around(s)
    filled = any(rig.brim("desk", "DESK") or s.frames(3) for _ in range(100))
    check("startx: Mode 1, the taskbar", s.cpc.mode == 1 and line_text(1, 191, 6) == "LinCPC", lambda: line_text(0, 191, 40))
    from_tty2("desknotepad long.txt &", first=True)
    away()

    # Notepad's grid: at column 1 of its window, 14 lines under its title and menu bar (19 lines)
    def note(row, n, col=0):
        x, y = win("Notepad")[:2]
        return grid_text(x + 1 + col, y + 33 + 7 * row, n)

    def laid(cols, rows, first=0):      # its text in a grid of that size, from line first on (the
        def want(r):                    # cursor is on one of its first columns: from the second)
            return (lines[first + r] if first + r < len(lines) else "")[:cols].ljust(cols)
        return all(note(r, cols - 1, 1) == want(r)[1:] for r in range(rows))

    def bar(cols):                      # its scroll bar, two columns after the grid: ink there
        x, y = win("Notepad")[:2]
        ram = s.screen_ram()
        return any(1 in cell(ram, x + cols + 2, yy) for yy in range(y + 34, y + 44))

    check("Notepad as its program made it: 61 columns by 163 lines at (6, 8), 17 lines of 56 columns of its text",
          wait(lambda: win("Notepad") == (6, 8, 61, 163, 0, 0) and laid(56, 17)) and bar(56),
          lambda: (win("Notepad"), note(1, 60), note(16, 60)))
    check("its title, and the desktop beside it", line_text(8, 9, 18, 0) == "Notepad - long.txt" or
          line_text(8, 9, 18) == "Notepad - long.txt", lambda: (line_text(6, 9, 40), line_text(6, 9, 40, 0)))
    check("the desktop beside it", paper(70, 100) and paper(3, 100) and paper(40, 180))
    shot("note")

    # ---- held by its title or an edge: the window stays, its corners show where it would go ----
    home = (6, 8, 61, 163)
    point(col_x(20), 12)
    before, p0 = s.screen_ram(), where()
    press()
    s.frames(30)
    check("the button down on its title, the pointer still: nothing on the screen changes (it would stay as it is)",
          changed(before, [p0, where()]) == {}, lambda: sorted(changed(before, [p0, where()]).items())[:12])
    point(col_x(30), 20)                # ten columns to the right, eight lines down
    held("the pointer moved: four corners there, in XOR, and nothing else; the window where it was", before, p0,
         (16, 16, 61, 163), "Notepad", home)
    shot("corners")
    point(0, 100)
    held("the pointer at the left side of the screen: the corners of that half of the desktop", before, p0,
         (0, 0, 40, 189), "Notepad", home)
    point(col_x(30), 199)
    held("at the bottom: the lower half", before, p0, (0, 95, 80, 94), "Notepad", home)
    point(col_x(30), 20)
    held("and back: the corners of its own size again", before, p0, (16, 16, 61, 163), "Notepad", home)
    mouse(0, 0, 0)
    s.frames(150)
    away()
    ok = wait(lambda: win("Notepad") == (16, 16, 61, 163, 0, 0))
    now = s.screen_ram()
    s.fkey(2)                           # another console and back: the desktop drawn anew, for comparing
    s.frames(150)
    s.fkey(1)
    s.frames(300)
    away()
    check("let go: the window is there, and the screen is as a desktop drawn anew has it (no corner left)",
          ok and changed(now, [where()]) == {}, lambda: (win("Notepad"), sorted(changed(now, [where()]).items())[:12]))
    drag(30, 20, 20, 12)                # (and home again)
    away()
    check("moved back by its title", wait(lambda: win("Notepad") == home + (0, 0) and laid(56, 17)), lambda: win("Notepad"))
    point(col_x(66), 100)               # its right edge held, and taken 16 columns to the left
    before, p0 = s.screen_ram(), where()
    press()
    point(col_x(50), 100)
    held("its right edge held and moved: the corners of the size it would have", before, p0, (6, 8, 45, 163), "Notepad", home)
    point(col_x(66), 100)
    mouse(0, 0, 0)                      # let go where it was taken: nothing changes
    s.frames(100)
    away()
    point(col_x(66), 100)
    check("let go where it was taken: the same size, and no corner left",
          win("Notepad") == home + (0, 0) and changed(before, [p0, where()]) == {},
          lambda: (win("Notepad"), sorted(changed(before, [p0, where()]).items())[:12]))
    away()

    # A window whose size changed is drawn once, when its program has laid it out, and where it was
    # only the strips it left are drawn again (plan item 179): what is on the screen then is what a
    # desktop drawn anew has there (another console and back), every byte of it.
    def anew(what):
        s.frames(100)
        away()
        s.frames(50)
        now = s.screen_ram()
        s.fkey(2)
        s.frames(150)
        s.fkey(1)
        s.frames(300)
        away()
        s.frames(50)
        check("%s: the screen is as a desktop drawn anew has it" % what, changed(now, [where()]) == {},
              lambda: sorted(changed(now, [where()]).items())[:12])

    # ---- the box in its title: the whole desktop, and back ----
    before = s.screen_ram()
    point(col_x(6 + 61 - 12), 13)
    mouse(0, 0, 1)
    s.frames(10)
    mouse(0, 0, 0)
    s.frames(12)                        # (its program lays it out first: nothing is drawn meanwhile,
    held_back = changed(before, [where()]) == {}        # where it was drawn at once with its old inside)
    s.frames(50)
    away()
    check("the box in its title: the whole desktop, 80 columns by 189 lines",
          wait(lambda: win("Notepad") == (0, 0, 80, 189, 1, 0)), lambda: win("Notepad"))
    check("the window was not drawn before its program had laid it out", held_back)
    check("Notepad lays itself out for it: 20 lines of 75 columns, the scroll bar after them",
          wait(lambda: laid(75, 20)) and bar(75), lambda: (note(1, 78), note(19, 78)))
    check("its labels: the file's above the text, the status under it",
          wait(lambda: line_text(1, 21, 5) == "File:" and line_text(7, 21, 14) == "/root/long.txt"
               and line_text(1, 175, 6) == "Opened"),          # (drawn after the text and the scroll bar)
          lambda: (line_text(0, 21, 40), line_text(0, 175, 40)))
    check("the taskbar under it, as it was", line_text(1, 191, 6) == "LinCPC" and line_text(74, 191, 5)[2] == ":",
          lambda: line_text(0, 191, 80))
    anew("the whole desktop")
    shot("full")
    click(1 + 70, 33 + 7 * 2 + 3)       # a click in its third line, column 70: the cursor there
    s.frames(60)
    s.type("Z")
    away()
    lines[2] = lines[2][:70] + "Z" + lines[2][70:]
    check("a click and a key in the larger grid: the letter at column 70 of the third line",
          wait(lambda: note(2, 71) == lines[2][:71] and note(2, 3, 72) == lines[2][72:75]), lambda: note(2, 78))
    click(1, 33 + 3)                    # (the cursor at the start of the text: the view follows it)
    s.frames(60)
    click(80 - 12, 5)
    away()
    check("the box again: the size and the place it had",
          wait(lambda: win("Notepad") == (6, 8, 61, 163, 0, 0)), lambda: win("Notepad"))
    check("and Notepad in 17 lines of 56 columns again, the desktop beside it",
          wait(lambda: laid(56, 17)) and bar(56) and paper(70, 100) and paper(3, 100) and paper(40, 180),
          lambda: (note(1, 60), note(16, 60)))
    anew("its own size again (the strips it left above, below and beside it)")

    # ---- its title let go at a side of the screen ----
    def snap(what, col, y, px2, y2, want, cols, rows):
        drag(col, y, 0, y2, px2)
        away()
        ok = check("its title let go at %s: %d columns by %d lines at (%d, %d)" % (what, want[2], want[3], want[0], want[1]),
                   wait(lambda: win("Notepad") == want + (1, 0)), lambda: (win("Notepad"), state()))
        check("Notepad in %d lines of %d columns there" % (rows, cols), ok and wait(lambda: laid(cols, rows)) and bar(cols),
              lambda: (note(1, 78), note(rows - 1, 78)))

    snap("the left side", 20, 12, 0, 100, (0, 0, 40, 189), 35, 20)
    check("the other half is the desktop", paper(45, 100) and paper(78, 20) and paper(60, 180))
    anew("the left half")
    shot("left")
    snap("the right side", 10, 4, 319, 100, (40, 0, 40, 189), 35, 20)
    check("the left half is the desktop now", paper(5, 100) and paper(38, 20))
    snap("the top", 50, 4, 120, 0, (0, 0, 80, 94), 75, 7)
    check("the lower half is the desktop", paper(5, 100) and paper(70, 180))
    shot("top")
    snap("the bottom", 10, 4, 120, 199, (0, 95, 80, 94), 75, 7)
    check("the upper half is the desktop", paper(5, 20) and paper(70, 90))
    snap("a corner, the top left", 10, 99, 0, 0, (0, 0, 40, 94), 35, 7)
    snap("the corner at the bottom right", 10, 4, 319, 199, (40, 95, 40, 94), 35, 7)
    anew("a quarter, from the quarter across the desktop (nothing of the two in common)")
    shot("corner")
    drag(50, 99, 40, 60)                # taken by its title and let go in the middle of the desktop
    away()
    check("let go elsewhere: its own size again, under the pointer (and on the desktop)",
          wait(lambda: win("Notepad") == (10, 26, 61, 163, 0, 0)), lambda: win("Notepad"))
    check("Notepad in 17 lines of 56 columns", wait(lambda: laid(56, 17)) and bar(56), lambda: (note(1, 60), note(16, 60)))
    click(40, 30)                       # a click on its title, and nothing moved: as it is
    away()
    check("a click on its title moves nothing", win("Notepad") == (10, 26, 61, 163, 0, 0), lambda: win("Notepad"))
    drag(30, 30, 0, 100, 0)             # to the left side, and the box: back where it was before
    away()
    ok = wait(lambda: win("Notepad") == (0, 0, 40, 189, 1, 0))
    click(40 - 12, 5)
    away()
    check("at a side, the box in its title: the size and the place it had before",
          ok and wait(lambda: win("Notepad") == (10, 26, 61, 163, 0, 0)) and wait(lambda: laid(56, 17)),
          lambda: (ok, win("Notepad")))

    # ---- its right edge, its bottom, its corner ----
    drag(70, 100, 60, 100)              # the frame at its right, ten columns to the left
    away()
    check("its right edge dragged ten columns to the left: 51 columns, 46 of text",
          wait(lambda: win("Notepad") == (10, 26, 51, 163, 0, 0)) and wait(lambda: laid(46, 17)) and bar(46)
          and paper(65, 100), lambda: (win("Notepad"), note(1, 60)))
    drag(30, 188, 30, 150)              # its bottom line, up
    away()
    check("its bottom dragged up: 125 lines, 11 of text, the status under them",
          wait(lambda: win("Notepad") == (10, 26, 51, 125, 0, 0)) and wait(lambda: laid(46, 11)) and paper(30, 170)
          and line_text(11, 26 + 19 + 14 + 77 + 2, 8) == "Changed:",
          lambda: (win("Notepad"), note(10, 50), line_text(10, 138, 30)))
    drag(60, 149, 75, 180)              # its corner: both
    away()
    check("its corner dragged out: 66 columns by 155 lines, 15 lines of 61 columns",
          wait(lambda: win("Notepad") == (10, 26, 66, 155, 0, 0)) and wait(lambda: laid(61, 15)) and bar(61),
          lambda: (win("Notepad"), note(1, 70), note(14, 70)))
    shot("sized")
    for _ in range(17):
        s.press(cpctest.K_DOWN)
        s.frames(12)
    away()
    check("the cursor taken down past the last line shown: the text moves up, by the window's lines",
          wait(lambda: laid(61, 15, 3)), lambda: (note(0, 70), note(14, 70)))
    drag(75, 180, 12, 30)               # as small as it goes: its title, its menus and a line
    away()
    check("no smaller than its title, its menu bar and a line: 16 columns by 28 lines",
          wait(lambda: win("Notepad")[:5] == (10, 26, 16, 28, 0)) and paper(30, 60) and paper(12, 60),
          lambda: win("Notepad"))
    shot("least")
    drag(25, 53, 70, 170)               # and large again by its corner
    away()
    check("and out again: 61 columns by 145 lines, the text from the cursor's line (the view followed it)",
          wait(lambda: win("Notepad") == (10, 26, 61, 145, 0, 0)) and wait(lambda: laid(56, 14, 16)),
          lambda: (win("Notepad"), note(0, 60), note(13, 60)))
    for _ in range(17):                 # the cursor back to the first line
        s.press(cpctest.K_UP)
        s.frames(12)
    away()
    check("the cursor taken up again: from the first line, 14 of them", wait(lambda: laid(56, 14)),
          lambda: (note(0, 60), note(13, 60)))

    # ---- a program that is not told: Hello, 34 columns by 74 lines at (20, 30) ----
    click(10 + 61 - 9, 31)              # (Notepad out of the way: minimized)
    away()
    from_tty2("deskhello &")
    away()
    check("Hello: its window, its two buttons, its field",
          wait(lambda: win("Hello") == (20, 30, 34, 74, 0, 0)) and line_text(26, 66, 5) == "Click" and line_text(43, 66, 2) == "OK"
          and line_text(22, 84, 5) == "Name:", lambda: (win("Hello"), line_text(20, 66, 34), line_text(20, 84, 34)))
    drag(53, 80, 45, 80)                # its right edge, eight columns to the left: 26 columns
    away()
    check("narrower than its second button and its field: they are not drawn, the rest is",
          wait(lambda: win("Hello") == (20, 30, 26, 74, 0, 1)) and line_text(26, 66, 5) == "Click"
          and line_text(38, 66, 7) == "       " and line_text(22, 84, 5) == "Name:" and line_text(29, 84, 16) == " " * 16
          and line_text(22, 46, 17) == "Hello from LinCPC" and paper(48, 60),
          lambda: (win("Hello"), line_text(20, 66, 30), line_text(20, 84, 30), line_text(20, 46, 30)))
    shot("cut")
    click(43, 66)                       # where OK was: nothing there to take it
    click(29, 66)                       # Click: the label says so
    away()
    check("a click where the button was does nothing; the button that is drawn works",
          wait(lambda: line_text(22, 46, 15) == "Clicked 1 times") and win("Hello") is not None,
          lambda: (win("Hello"), line_text(20, 46, 30)))
    click(20 + 26 - 12, 35)             # its box: the whole desktop, its controls where they were
    away()
    check("full size: all of it again, at the top left of its window",
          wait(lambda: win("Hello") == (0, 0, 80, 189, 1, 0)) and wait(lambda: line_text(23, 36, 2) == "OK")
          and line_text(6, 36, 5) == "Click" and line_text(2, 54, 5) == "Name:" and line_text(2, 16, 15) == "Clicked 1 times",
          lambda: (win("Hello"), line_text(0, 36, 40), line_text(0, 54, 40)))
    click(80 - 9, 5)                    # minimized, and back from the taskbar: still the whole desktop
    away()
    gone = paper(40, 100)
    click(26, 194)                      # (its button on the taskbar: the second)
    away()
    check("minimized and brought back: still the whole desktop", gone and wait(lambda: line_text(23, 36, 2) == "OK")
          and win("Hello") == (0, 0, 80, 189, 1, 0), lambda: (gone, win("Hello"), line_text(0, 36, 40), line_text(0, 191, 60)))
    click(80 - 12, 5)
    away()
    check("the box again: 26 columns as before, its button and its field not drawn",
          wait(lambda: win("Hello") == (20, 30, 26, 74, 0, 1)) and line_text(38, 66, 7) == "       " and paper(60, 100),
          lambda: (win("Hello"), line_text(20, 66, 30)))
    drag(45, 80, 60, 80)                # wide again
    away()
    check("wider again: the button and the field are back", wait(lambda: win("Hello") == (20, 30, 41, 74, 0, 0))
          and wait(lambda: line_text(43, 66, 2) == "OK"), lambda: (win("Hello"), line_text(20, 66, 40)))
    drag(40, 103, 40, 80)               # its bottom up: 51 lines, the field's line does not fit
    away()
    check("lower than its field: the label and the field are not drawn",
          wait(lambda: win("Hello") == (20, 30, 41, 51, 0, 1)) and line_text(22, 84, 5) != "Name:"
          and line_text(43, 66, 2) == "OK" and paper(30, 90), lambda: (win("Hello"), line_text(20, 84, 40)))
    click(13, 194)                      # Notepad's button on the taskbar: it comes back, in front
    away()
    check("Notepad back from the taskbar, in the size it was given",
          wait(lambda: win("Notepad") == (10, 26, 61, 145, 0, 0)) and wait(lambda: laid(56, 14)),
          lambda: (win("Notepad"), note(0, 60)))
    click(10 + 61 - 12, 31)             # the whole desktop over Hello, and back: Hello under it again
    away()
    ok = wait(lambda: win("Notepad") == (0, 0, 80, 189, 1, 0)) and wait(lambda: laid(75, 20))
    click(80 - 12, 5)
    away()
    check("Notepad over all of it and back: Hello's window is behind it as it was",
          ok and wait(lambda: win("Notepad") == (10, 26, 61, 145, 0, 0)) and paper(5, 100) and paper(75, 100),
          lambda: (ok, win("Notepad"), note(0, 78)))
    shot("both")

    # ---- Markdown: its page wraps at the window's width ----
    click(10 + 61 - 2, 31)              # Notepad's close box, and Hello's: the shell holds four jobs
    wait(lambda: win("Notepad") is None)
    click(20 + 41 - 2, 35)
    check("the close boxes: both programs are gone", wait(lambda: win("Hello") is None and win("Notepad") is None)
          and paper(30, 60), lambda: (win("Hello"), win("Notepad")))
    from_tty2("deskmd para.md &")
    away()
    text = " ".join(words)
    check("Markdown as it comes: 56 columns of the paragraph's one line",
          wait(lambda: win("Markdown") == (6, 8, 61, 163, 0, 0) and grid_text(8, 41, 55) == text[1:56]),
          lambda: (win("Markdown"), grid_text(7, 41, 56)))
    s.ctrl("p")                         # the page: the paragraph in rows of whole words

    def page(x, y, cols, n):            # the page's rows begin with these words, n to a row
        return all(grid_text(x + 1, y + 33 + 7 * r, cols) == " ".join(words[r * n:r * n + n]).ljust(cols)
                   for r in range(3))
    check("its page: 14 words to a row of 56 columns", wait(lambda: page(6, 8, 56, 14)),
          lambda: [grid_text(7, 41 + 7 * r, 56) for r in range(3)])
    click(6 + 61 - 12, 13)
    away()
    check("the whole desktop: the page laid out again, 19 words to a row of 75 columns",
          wait(lambda: win("Markdown") == (0, 0, 80, 189, 1, 0)) and wait(lambda: page(0, 0, 75, 19)),
          lambda: (win("Markdown"), [grid_text(1, 33 + 7 * r, 75) for r in range(3)]))
    shot("page")
    drag(10, 4, 0, 100, 0)
    away()
    check("at the left side: 9 words to a row of 35 columns",
          wait(lambda: win("Markdown") == (0, 0, 40, 189, 1, 0)) and wait(lambda: page(0, 0, 35, 9)),
          lambda: (win("Markdown"), [grid_text(1, 33 + 7 * r, 35) for r in range(3)]))
    s.type("\n")                        # RETURN: the text again, in the window's 35 columns
    away()
    check("RETURN: the text, 35 columns of its line", wait(lambda: grid_text(2, 33, 34) == text[1:35]
          and grid_text(2, 40, 34) == " " * 34), lambda: (grid_text(1, 33, 38), grid_text(1, 40, 38)))
    click(40 - 2, 5)
    check("its close box: gone", wait(lambda: win("Markdown") is None) and paper(20, 100), lambda: win("Markdown"))

    # ---- Files: its list as long and as wide as the window ----
    from_tty2("deskfiles /root &")
    away()

    def listed(x, y, cols, rows):       # long.txt in the list: its name, its size at the end of the row
        for r in range(rows):
            if grid_text(x + 1 + 3, y + 37 + 7 * r, 9) == "long.txt ":
                size = grid_text(x + 1 + cols - 6, y + 37 + 7 * r, 6)        # (and a column after it)
                return size[0] == " " and size[1:5].isdigit() and size[5] == " "
        return False
    check("Files as it comes: 16 rows of 40 columns, a file's size at the end of its row",
          wait(lambda: win("Files") == (10, 4, 45, 160, 0, 0) and listed(10, 4, 40, 16)),
          lambda: (win("Files"), [grid_text(11, 41 + 7 * r, 40) for r in range(5)]))
    click(10 + 45 - 12, 9)
    away()
    check("the whole desktop: 18 rows of 75 columns, the size at the end of the longer row",
          wait(lambda: win("Files") == (0, 0, 80, 189, 1, 0)) and wait(lambda: listed(0, 0, 75, 18)),
          lambda: (win("Files"), [grid_text(1, 37 + 7 * r, 75) for r in range(5)]))
    shot("files")
    drag(10, 4, 0, 0, 319)              # the corner at the top right: a quarter
    away()
    check("a quarter of the desktop: 35 columns, 8 rows", wait(lambda: win("Files") == (40, 0, 40, 94, 1, 0))
          and wait(lambda: listed(40, 0, 35, 8)), lambda: (win("Files"), [grid_text(41, 37 + 7 * r, 35) for r in range(5)]))
    click(80 - 2, 5)
    check("its close box: gone", wait(lambda: win("Files") is None) and paper(60, 50), lambda: win("Files"))

    # ---- Terminal: 80x24 whatever the window; a smaller window shows the part with the cursor ----
    from_tty2("deskterm &")
    away()

    def term(r, n=40, col=0):           # a row of its grid: under the title, from the window's left
        x, y = win("Terminal")[:2]
        return grid_text(x + col, y + 10 + 7 * r, n)

    def typed(text, row, want):         # a line typed in the window in front, and what a row shows then
        s.type(text)
        s.press(0x0D)
        return wait(lambda: want in term(row))
    check("Terminal as it comes: 80 columns by 24 rows, the shell's prompt",
          wait(lambda: win("Terminal") == (0, 0, 80, 179, 0, 0) and "#" in term(0)), lambda: (win("Terminal"), term(0, 80)))
    prompt = term(0).split("#")[0] + "#"
    check("a command in it: its output on the next row, the prompt under it",
          typed("echo first", 1, "first") and wait(lambda: term(2).startswith(prompt)), lambda: [term(r, 60) for r in range(4)])
    drag(79, 178, 39, 80)               # its corner: 40 columns by 81 lines, ten rows
    away()
    check("smaller, by its corner: 40 columns by 10 rows of it, from its first row (the cursor is there)",
          wait(lambda: win("Terminal") == (0, 0, 40, 81, 0, 0)) and wait(lambda: term(0).startswith(prompt + " echo first")
          and term(1).startswith("first") and term(2).startswith(prompt)) and paper(50, 40) and paper(20, 100),
          lambda: (win("Terminal"), [term(r) for r in range(4)]))
    # (each takes two rows: the output of the first three on rows 3, 5 and 7; from the fourth on the
    # cursor is past the tenth row, and the output is on the last row but one)
    ok = all(typed("echo L%d" % k, 8 if k > 3 else 2 * k + 1, "L%d" % k) for k in range(1, 7))
    check("more lines than it has rows: its part follows the cursor, the prompt on its last row",
          ok and wait(lambda: term(9).startswith(prompt) and term(8).startswith("L6") and term(6).startswith("L5")),
          lambda: (ok, [term(r) for r in range(10)]))
    s.type("echo " + "abcdefghijklmnopqrstuvwxyz0123456789ABCDE")
    check("a line longer than it is wide: its part goes to the right with the cursor",
          wait(lambda: "56789ABCDE" in term(9) and not term(9).startswith(prompt)), lambda: term(9))
    s.press(0x0D)
    check("RETURN: from the left again, the line's output and the prompt",
          wait(lambda: term(9).startswith(prompt) and term(8).startswith("abcdefghijklmnopqrstuvwxyz0123456789ABCD")),
          lambda: [term(r) for r in range(7, 10)])
    shot("term")
    click(40 - 12, 5)                   # the whole desktop: all 24 rows of it again
    away()
    check("the whole desktop: its 24 rows of 80 columns again, from the first",
          wait(lambda: win("Terminal") == (0, 0, 80, 189, 1, 0)) and wait(lambda: term(0).startswith(prompt + " echo first")
          and term(1).startswith("first") and term(13).startswith("L6")
          and term(14, 80).startswith(prompt + " echo abcdefghijklmnopqrstuvwxyz0123456789ABCDE")),
          lambda: (win("Terminal"), [term(r, 60) for r in (0, 1, 13, 14, 15, 16)]))
    click(80 - 12, 5)
    away()
    check("the box again: ten rows, the ones the cursor is in",
          wait(lambda: win("Terminal") == (0, 0, 40, 81, 0, 0)) and wait(lambda: term(9).startswith(prompt)
          and term(8).startswith("abcdefghij")), lambda: (win("Terminal"), [term(r) for r in range(7, 10)]))

    # ---- a program in C#: LinCPC.Desktop's EventKind.Size and Window.Place ----
    s.type("deskhellocs -2")
    s.press(0x0D)
    check("a C# program, started in Terminal: its window, its grid",
          wait(lambda: win("Hello C#") == (30, 40, 40, 109, 0, 0) and grid_text(32, 71, 13) == "Hello from C#"),
          lambda: (win("Hello C#"), grid_text(32, 71, 20)))
    drag(69, 100, 77, 100)              # its right edge, eight columns out
    away()
    check("its window wider: the program is told (EventKind.Size) and places its grid (Window.Place)",
          wait(lambda: win("Hello C#") == (30, 40, 48, 109, 0, 0)) and wait(lambda: grid_text(32, 78, 13) == "Size 48 x 90 "
          and grid_text(32, 71, 13) == "Hello from C#"), lambda: (win("Hello C#"), grid_text(32, 71, 40), grid_text(32, 78, 40)))
    click(30 + 48 - 2, 45)              # its close box; Terminal's (exit would do too)
    wait(lambda: win("Hello C#") is None)
    click(40 - 2, 5)
    check("both closed", wait(lambda: win("Hello C#") is None and win("Terminal") is None) and paper(20, 40),
          lambda: (win("Hello C#"), win("Terminal")))

    # ---- the file dialog: its list as long as the window ----
    from_tty2("desknotepad &")
    away()
    wait(lambda: win("Notepad") is not None)
    click(8, 22)                        # File, Open: the dialog
    click(9, 44)
    away()
    check("Notepad's File, Open: the dialog, ten rows, its buttons under them",
          wait(lambda: win("Open") == (14, 12, 45, 146, 0, 0) and line_text(48, 134, 6) == "Cancel"),
          lambda: (win("Open"), win("Notepad"), line_text(14, 134, 45)))
    drag(30, 157, 30, 185)              # its bottom, 28 lines down: four rows more
    away()
    check("its bottom dragged down: 14 rows, the name, the kind and the buttons under them",
          wait(lambda: win("Open") == (14, 12, 45, 174, 0, 0)) and wait(lambda: line_text(48, 162, 6) == "Cancel"
          and line_text(38, 162, 4) == "Open") and line_text(48, 134, 6) != "Cancel",
          lambda: (win("Open"), line_text(14, 162, 45), line_text(14, 134, 45)))
    shot("dialog")
    click(50, 164)                      # Cancel, where it is now
    check("Cancel, in its new place: the dialog is gone", wait(lambda: win("Open") is None), lambda: win("Open"))
    x, y, w = win("Notepad")[:3]
    click(x + w - 2, y + 5)
    wait(lambda: win("Notepad") is None)

    # ---- the SuperBASIC editor: 17 lines of 56 columns are all its memory holds ----
    from_tty2("desksb &")
    away()
    hint = "TAB completes a word  CTRL+W explains it  CTRL+A: help"
    check("SuperBASIC's editor as it comes: its hints under the status",
          wait(lambda: win("SuperBASIC") == (4, 4, 61, 180, 0, 0) and grid_text(5, 4 + 19 + 14 + 119 + 12, 54) == hint),
          lambda: (win("SuperBASIC"), grid_text(5, 168, 56)))
    drag(64, 183, 48, 120)              # its corner: 45 columns by 117 lines
    away()
    # (under 55 columns the hints are the shorter ones, which are whole there: plan item 174)
    check("smaller, by its corner: 40 columns by 8 lines of text, the hints under them, the short ones",
          wait(lambda: win("SuperBASIC") == (4, 4, 45, 117, 0, 0))
          and wait(lambda: grid_text(5, 4 + 19 + 14 + 56 + 12, 40).rstrip() == "TAB completes  ^W explains  ^A help")
          and paper(52, 60) and paper(30, 150), lambda: (win("SuperBASIC"), grid_text(5, 105, 44), grid_text(5, 98, 44)))
    s.type("print 1")
    check("typed into it", wait(lambda: grid_text(6, 4 + 33, 6) == "rint 1"), lambda: grid_text(5, 37, 40))
    click(4 + 45 - 12, 9)
    away()
    check("the whole desktop: its 17 lines of 56 columns, no more, at the top left",
          wait(lambda: win("SuperBASIC") == (0, 0, 80, 189, 1, 0)) and wait(lambda: grid_text(1, 19 + 14 + 119 + 12, 54) == hint
          and grid_text(2, 33, 6) == "rint 1"), lambda: (win("SuperBASIC"), grid_text(1, 164, 56)))
    click(80 - 2, 5)                    # its close box (the text was changed: twice)
    s.frames(100)
    if win("SuperBASIC") is not None:
        click(80 - 2, 5)
    check("closed", wait(lambda: win("SuperBASIC") is None), lambda: win("SuperBASIC"))

    # ---- Web: the page is laid out for the window's width ----
    from_tty2("deskweb /root/w.html &")
    away()

    def web(cols, rows, n):             # the page's paragraph in the grid: n words to a row
        x, y = win("Web")[:2]
        got = [grid_text(x + 1, y + 33 + 7 * r, cols) for r in range(rows)]
        for r in range(rows - 2):
            if got[r].startswith("v00"):
                return all(got[r + k] == " ".join(wwords[k * n:k * n + n]).ljust(cols) for k in range(3))
        return False
    check("Web as it comes: the paragraph, 14 words to a row of 56 columns",
          wait(lambda: win("Web") == (4, 6, 61, 163, 0, 0) and web(56, 17, 14), 160),
          lambda: (win("Web"), [grid_text(5, 39 + 7 * r, 56) for r in range(6)]))
    click(4 + 61 - 12, 11)
    away()
    check("the whole desktop: the page laid out again, 19 words to a row of 75 columns",
          wait(lambda: win("Web") == (0, 0, 80, 189, 1, 0)) and wait(lambda: web(75, 20, 19), 160),
          lambda: (win("Web"), [grid_text(1, 33 + 7 * r, 75) for r in range(6)]))
    shot("web")
    drag(10, 4, 0, 100, 0)
    away()
    check("at the left side: 9 words to a row of 35 columns",
          wait(lambda: win("Web") == (0, 0, 40, 189, 1, 0)) and wait(lambda: web(35, 20, 9), 160),
          lambda: (win("Web"), [grid_text(1, 33 + 7 * r, 35) for r in range(6)]))
    click(40 - 12, 5)
    away()
    check("the box: its own size, and the page as it was (from Web's cache: kept with its width)",
          wait(lambda: win("Web") == (4, 6, 61, 163, 0, 0)) and wait(lambda: web(56, 17, 14), 160),
          lambda: (win("Web"), [grid_text(5, 39 + 7 * r, 56) for r in range(6)]))
    click(4 + 61 - 2, 11)
    check("closed", wait(lambda: win("Web") is None), lambda: win("Web"))

    # ---- Spreadsheet: as many columns and rows of the sheet as the window holds ----
    from_tty2("deskcalc &")
    away()

    def sheet(cols, rows):              # the letters over the columns (but the chosen cell's, A, which
        x, y = win("Spreadsheet")[:2]   # is marked), the number of the last row
        return (grid_text(x + 1, y + 33 + 7, cols, 0).replace(" ", "").replace("?", ""),
                grid_text(x + 1, y + 33 + 7 * (rows - 1), 3, 0).strip())
    check("Spreadsheet as it comes: columns A to G, 16 rows",
          wait(lambda: win("Spreadsheet") == (4, 8, 71, 170, 0, 0) and sheet(66, 18) == ("BCDEFG", "16")),
          lambda: (win("Spreadsheet"), sheet(66, 18)))
    click(4 + 71 - 12, 13)
    away()
    check("the whole desktop: columns A to H, 18 rows",
          wait(lambda: win("Spreadsheet") == (0, 0, 80, 189, 1, 0)) and wait(lambda: sheet(75, 20) == ("BCDEFGH", "18")),
          lambda: (win("Spreadsheet"), sheet(75, 20)))
    s.type("42")
    s.press(0x0D)
    check("a number typed: in its cell", wait(lambda: "42" in grid_text(1, 33 + 14, 14)), lambda: grid_text(1, 47, 30))
    shot("sheet")
    drag(10, 4, 0, 100, 0)              # the left side: 40 columns: three columns of the sheet
    away()
    check("at the left side: columns A to C, the cell still there",
          wait(lambda: win("Spreadsheet") == (0, 0, 40, 189, 1, 0)) and wait(lambda: sheet(30, 20) == ("BC", "18")
          and "42" in grid_text(1, 33 + 14, 14)) and paper(60, 100), lambda: (win("Spreadsheet"), sheet(30, 20)))
    click(40 - 2, 5)                    # (changed: its close box twice)
    s.frames(100)
    if win("Spreadsheet") is not None:
        click(40 - 2, 5)
    check("closed", wait(lambda: win("Spreadsheet") is None), lambda: win("Spreadsheet"))

    # ---- a desktop in Mode 0: 40 columns ----
    click(68, 194)                      # the second desktop
    wait(lambda: s.cpc.mode == 0)
    s.frames(200)
    from_tty2("deskhello &")
    away()
    two = lambda ws=1: [w for w in (hello(i, ws) for i in range(12)) if w]

    def hello(i, ws):                   # the Hello of a desktop (ws: 1 the second, 2 the third)
        e = s.cpc.read_ram(data[0] + syms["g_win"] + 512 * i, 512)
        if not e[0] or bytes(e[18:23]) != b"Hello" or e[498] != ws:
            return None
        return tuple(e[k] | e[k + 1] << 8 for k in (10, 12, 14, 16)) + (e[500], e[501])
    check("Mode 0, the second desktop: Hello, 34 columns of the 40", s.cpc.mode == 0 and wait(lambda: two() == [(6, 30, 34, 74, 0, 0)]),
          lambda: (s.cpc.mode, two()))
    point(col_x(10), 34)                # held by its title and moved: the corners in Mode 0's bytes
    before, p0 = s.screen_ram(), where()
    press()
    point(col_x(8), 44)                 # two columns to the left, ten lines down
    check("Mode 0: a window held and moved has its corners there, a pixel of Mode 0 wide, in the desktop's four pens",
          wait(lambda: cornered(before, [p0, where()], (4, 40, 34, 74)), 20),
          lambda: (two(), sorted(changed(before, [p0, where()]).items())[:12], sorted(marks(4, 40, 34, 74).items())[:6]))
    shot("held0")
    point(col_x(10), 34)                # back where it was taken, and let go: as it was
    mouse(0, 0, 0)
    s.frames(100)
    check("let go where it was: no corner left", changed(before, [p0, where()]) == {} and two() == [(6, 30, 34, 74, 0, 0)],
          lambda: (two(), sorted(changed(before, [p0, where()]).items())[:12]))
    click(6 + 34 - 12, 35)
    away()
    check("its box: the whole desktop is 40 columns here", wait(lambda: two() == [(0, 0, 40, 189, 1, 0)])
          and wait(lambda: line_text(6, 36, 5) == "Click"), lambda: (two(), line_text(0, 36, 40)))
    drag(10, 4, 0, 100, 319)
    away()
    check("its title let go at the right side: 20 columns, the half; its second button does not fit",
          wait(lambda: two() == [(20, 0, 20, 189, 1, 1)]) and wait(lambda: line_text(26, 36, 5) == "Click") and paper(10, 100),
          lambda: (two(), line_text(20, 36, 20)))
    shot("mode0")
    click(26, 194)                      # the first desktop (the numbers begin at column 26 here)
    back = wait(lambda: s.cpc.mode == 1)
    s.frames(200)
    away()
    check("the first desktop again: Mode 1, nothing on it", back and paper(40, 100) and line_text(1, 191, 6) == "LinCPC",
          lambda: (s.cpc.mode, line_text(0, 191, 40)))

    # ---- a desktop in Mode 2: the corners in its bytes ----
    click(70, 194)                      # the third desktop
    wait(lambda: s.cpc.mode == 2)
    s.frames(200)
    from_tty2("deskhello &")
    away()
    ok = wait(lambda: two(2) == [(20, 30, 34, 74, 0, 0)])
    point(col_x(30), 34)
    before, p0 = s.screen_ram(), where()
    press()
    point(col_x(40), 60)                # ten columns to the right, 26 lines down
    check("Mode 2: a window held and moved has its corners there, half a byte wide",
          ok and wait(lambda: cornered(before, [p0, where()], (30, 56, 34, 74)), 20),
          lambda: (s.cpc.mode, two(2), sorted(changed(before, [p0, where()]).items())[:12], sorted(marks(30, 56, 34, 74).items())[:6]))
    shot("held2")
    mouse(0, 0, 0)
    s.frames(150)
    check("let go: the window is there", wait(lambda: two(2) == [(30, 56, 34, 74, 0, 0)]), lambda: two(2))
    click(66, 194)
    back = wait(lambda: s.cpc.mode == 1)
    s.frames(200)
    away()
    check("and the first desktop again", back and paper(40, 100), lambda: s.cpc.mode)

    if shots:                           # the picture of docs/DESKTOP.md: two windows, each half the desktop
        from_tty2("desknotepad doc/notes.txt &")
        away()
        wait(lambda: win("Notepad") is not None)
        drag(20, 12, 0, 100, 0)
        away()
        from_tty2("deskfiles /root/doc &")
        away()
        wait(lambda: win("Files") is not None)
        drag(20, 8, 0, 100, 319)
        away()
        wait(lambda: win("Files") == (40, 0, 40, 189, 1, 0) and win("Notepad") == (0, 0, 40, 189, 1, 0))
        s.frames(300)
        shot("halves")

    # desk's stack: between its data and the deepest the stack came, memory nothing has written to (it was filled
    # after startx: looked for as zeroes, what `desk -k` had left there counted as stack until plan item 243)
    room = rig.margin("desk", "DESK", 86)
    check("desk's stack has room: %d bytes of its memory were never written" % room, filled and room >= 300, (filled, room))
    print("winsize: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
