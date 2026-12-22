#!/usr/bin/env python3
"""Test the desktop in the screen's other modes (plan item 170: Mode 0, 40 columns).

    python3 tests/deskmode.py [SHOTS]     (or: make test-deskmode; the 1MB emulator)

Settings chooses the mode and the desktop takes it at once: the screen is in Mode 0, every
pixel of the desktop twice as wide, 40 columns of it across. What is checked: the taskbar and
its clock in the new width; Settings itself, drawn again; every byte of the screen against the
same picture in Mode 1 (a byte of Mode 1 is two of Mode 0: the first two pixels, the last two);
the pointer and a click (the start menu, a program started from it); a window wider than the
desktop, moved by its title to show its other end; the way back to Mode 1; and a desktop that
starts in Mode 0, as ~/.deskrc says. SHOTS: a prefix for pictures of the screen.
"""
import os, re, shutil, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, "build", "deskmode")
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
    shots = sys.argv[1] if len(sys.argv) > 1 else None
    os.makedirs(BUILD, exist_ok=True)
    src = {"DESKMOD": "desk/kmod.bin", "DESK": "desk/DESK", "STARTX": "desk/STARTX", "DESKSET": "desk/DESKSET",
           "DESKHI": "desk/DESKHI", "DESKNOTE": "desk/DESKNOTE"}
    for name, path in src.items():
        shutil.copy(os.path.join(ROOT, "build", path), os.path.join(BUILD, name))
    for name, app in (("SET.APP", "settings"), ("HI.APP", "hello")):
        b = open(os.path.join(ROOT, "sdk", "desk", "apps", app), "rb").read()
        open(os.path.join(BUILD, name), "wb").write(b + b"\x1a" * (-len(b) % 128))
    note = "The quick brown fox jumps over the lazy dog, twice. END\n".encode()    # 55 columns: past the 40
    open(os.path.join(BUILD, "FOX.TXT"), "wb").write(note + b"\x1a" * (-len(note) % 128))
    dsk, dsk2 = os.path.join(BUILD, "dm.dsk"), os.path.join(BUILD, "dm2.dsk")
    shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
    cpctest.disc_remove(dsk, "FM", "NEOFETCH", "SERVICE", "CPK", "MORE")
    if os.path.exists(dsk2):
        os.remove(dsk2)
    subprocess.run(["iDSK", "dm2.dsk", "-n"], cwd=BUILD, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for disc, files in (("dm.dsk", ("DESKMOD", "DESK", "STARTX")),          # (the boot disc has room for desk)
                        ("dm2.dsk", ("DESKSET", "DESKHI", "DESKNOTE", "SET.APP", "HI.APP", "FOX.TXT"))):
        for f in files:
            subprocess.run(["iDSK", disc, "-i", f, "-t", "0" if "." in f else "2"], cwd=BUILD, check=True,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    if cpctest.disc_free(dsk)[0] < 0 or cpctest.disc_free(dsk2)[0] < 0:
        sys.exit("FAIL: a test disc is full")
    s = cctest.login(dsk)
    until = cctest.until
    failed = []
    for i, c in enumerate(["mkdir /usr/lib; mkdir /usr/share", "mkdir /usr/share/desk",
                           "mkdir /usr/lib/desk; mkdir /usr/share/desk/apps",
                           "cp /media/fd0/deskmod /usr/lib/desk/kmod.bin",
                           "cp /media/fd0/desk /usr/bin/desk", "cp /media/fd0/startx /usr/bin/startx",
                           "disc2",                 # (a line of the shell holds 98 characters)
                           "cp /media/fd0/deskset /usr/bin/desksettings", "cp /media/fd0/deskhi /usr/bin/deskhello",
                           "cp /media/fd0/desknote /usr/bin/desknotepad", "cp /media/fd0/fox.txt /root/fox.txt",
                           "chmod 755 /usr/bin/desk /usr/bin/startx /usr/bin/desksettings",
                           "chmod 755 /usr/bin/desknotepad /usr/bin/deskhello",
                           "cp /media/fd0/set.app /usr/share/desk/apps/settings",
                           "cp /media/fd0/hi.app /usr/share/desk/apps/hello"]):
        if c == "disc2":
            cctest.swap(s, dsk2)
            continue
        if not until(s, c, "i%d" % i) and i >= 3:
            failed.append(c)
    check("installed: the desktop, Settings, Hello, Notepad", not failed, failed)
    until(s, "rm /root/.deskrc", "rc")  # (none: the desktop as it comes)
    check("desk -k loads the module", until(s, "desk -k", "k2"), s.text)

    def startx(mode):
        s.line("startx", settle=0)
        for _ in range(80):
            s.frames(25)
            if s.cpc.mode == mode:
                break
        s.frames(250)

    startx(1)
    check("startx: Mode 1", s.cpc.mode == 1, s.text)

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
        return read(col, y, n, 0, 8, font8, pen)

    def grid_text(col, y, n, pen=1):    # a grid's row: the font's rows 1-7, a pixel to the right
        return read(col, y, n, 1, 7, font, pen)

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

    def drag(col, y, col2, y2):
        point(col_x(col), y)
        mouse(0, 0, 1)
        s.frames(10)
        point(col_x(col2), y2)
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

    # ---- Mode 1, as ever ----
    check("Mode 1: the taskbar across 80 columns, the clock at its end", line_text(1, 191, 6) == "LinCPC"
          and line_text(74, 191, 5)[2] == ":", lambda: (line_text(0, 191, 40), line_text(40, 191, 40)))
    from_tty2("desksettings &", first=True)
    # Settings at (16, 16), 38 columns: its title at (18, 17); its controls from line 26: the colours'
    # buttons at lines 40 to 76, the background's at 90, the screen's at 102, Save at (42, 118)
    point(300, 150)                     # (the pointer off the windows)
    s.frames(50)
    button = lambda col: line_text(col + 1, 104, 32).strip()    # the screen's button, inside its frame
    check("Settings: its window is 38 columns, the screen's mode among its buttons",
          wait(lambda: line_text(18, 17, 8) == "Settings") and button(18) == "Screen: Mode 1, 80 columns",
          lambda: (line_text(18, 17, 20), line_text(18, 104, 34)))
    shot("mode1")

    # ---- to Mode 0 ----
    click(30, 106)
    point(300, 150)
    check("a click on it: the other mode", wait(lambda: button(18) == "Screen: Mode 0, 40 columns"),
          lambda: line_text(18, 104, 34))
    click(46, 122)                      # Save
    wait(lambda: s.cpc.mode == 0)
    s.frames(300)
    check("Save: the screen is in Mode 0", s.cpc.mode == 0, lambda: s.cpc.mode)
    point(300, 150)
    s.frames(100)
    ram = s.screen_ram()
    shot("mode0")
    check("no pen past the four on it", not any(b & 0x33 for b in ram),
          lambda: [(i, hex(b)) for i, b in enumerate(ram) if b & 0x33][:8])
    check("the pointer is drawn, in Mode 0's pixels", any(ram[at(75 + i, 150 + r)] != 0xC0 for i in range(4) for r in range(10))
          and all(ram[at(70 + i, 140 + r)] == 0xC0 for i in range(4) for r in range(8)),
          lambda: [ram[at(75 + i, 150 + r)] for r in range(10) for i in range(4)])
    check("the taskbar across 40 columns: the start button, the desktops, the clock", line_text(1, 191, 6, 1) == "LinCPC"
          and line_text(34, 191, 5)[2] == ":" and line_text(25, 191, 8, 0)[0] == "1",
          lambda: (line_text(0, 191, 40), line_text(25, 191, 8, 0)))
    # the windows start at the left: Settings at (0, 16)
    check("Settings drawn again, at the left: its title, its buttons, what it says",
          line_text(2, 17, 8) == "Settings" and button(2) == "Screen: Mode 0, 40 columns"
          and line_text(2, 120, 5) == "Saved",
          lambda: (line_text(2, 17, 20), line_text(2, 104, 34), line_text(2, 120, 20)))
    check("its button on the taskbar, 7 columns", line_text(11, 191, 5, 0) == "Setti", lambda: line_text(9, 191, 16, 0))
    m0 = bytes(ram)

    # ---- and back: the same picture, a byte of Mode 1 for two of Mode 0 ----
    click(14, 106)
    point(300, 150)
    wait(lambda: button(2) == "Screen: Mode 1, 80 columns")
    click(30, 122)
    wait(lambda: s.cpc.mode == 1)
    s.frames(300)
    check("Mode 1 again, by the same two clicks", s.cpc.mode == 1 and line_text(74, 191, 5)[2] == ":"
          and line_text(2, 17, 8) == "Settings", lambda: (s.cpc.mode, line_text(0, 17, 30)))
    point(300, 150)
    s.frames(100)
    m1 = bytes(s.screen_ram())
    shot("back")
    # Settings is at the left in both; its window, down to the button that says the mode (line 101),
    # and the desktop beside it are the same picture: 40 columns of Mode 1 against the 80 bytes of Mode 0
    wrong = []
    for y in range(0, 100):
        for c in range(40):
            b = m1[at(c, y)]
            if (m0[at(2 * c, y)], m0[at(2 * c + 1, y)]) != (b & 0xCC, (b << 2) & 0xCC):
                wrong.append((c, y, hex(b), hex(m0[at(2 * c, y)]), hex(m0[at(2 * c + 1, y)])))
    check("Mode 0 was that picture, pixel for pixel twice as wide (100 lines of 40 columns)", not wrong
          and len(set(m1[at(c, y)] for y in range(100) for c in range(40))) > 8, lambda: wrong[:8])

    # ---- Mode 0 again: the pointer, the start menu, programs ----
    click(14, 106)
    point(300, 150)
    wait(lambda: button(2) == "Screen: Mode 0, 40 columns")
    click(30, 122)
    wait(lambda: s.cpc.mode == 0)
    s.frames(300)
    click(3, 194)                       # the start button
    s.frames(100)
    shot("menu0")
    # two categories and Leave: the menu's window is 24 columns, 34 lines, over the taskbar
    rows = [line_text(4, 189 - 34 + 3 + 10 * r, 17) for r in range(3)]
    check("a click on the start button, in Mode 0's columns: the start menu",
          rows[2].strip() == "Leave the desktop" and "Accessories" in " ".join(rows), lambda: rows)
    k = 0 if rows[0].startswith("Accessories") else 1
    click(6, 189 - 34 + 6 + 10 * k)     # Accessories: its menu beside, over the end of the start menu
    s.frames(100)
    shot("cat0")
    check("a category's menu, inside the 40 columns", line_text(20, 189 - 34 + 5 + 10 * k, 5) == "Hello",
          lambda: [line_text(16, 189 - 34 + 3 + 10 * k + d, 24) for d in range(4)])
    click(24, 189 - 34 + 8 + 10 * k)    # Hello: 34 columns wide, asked for at (20, 30): moved to fit
    check("Hello started from it: its window whole on the desktop, at (6, 30)",
          wait(lambda: line_text(8, 31, 5) == "Hello"), lambda: [line_text(0, 31 + d, 40) for d in range(3)])
    shot("hello0")
    check("two buttons on the taskbar, of 7 columns", line_text(11, 191, 5) == "Setti" and line_text(19, 191, 5, 0) == "Hello",
          lambda: (line_text(9, 191, 16), line_text(9, 191, 16, 0)))

    # ---- a window wider than the desktop: Notepad, 61 columns ----
    from_tty2("desknotepad fox.txt &")
    # at the left, (0, 8), with a menu bar: its grid at column 1, line 8 + 33 (as tests/desk.py reads it)
    line = note.decode().rstrip()
    point(300, 180)

    def note_row(col, n):
        return grid_text(col, 41, n)
    check("Notepad, 61 columns, begins at the left: 39 columns of its first line (its cursor on the first)",
          wait(lambda: note_row(2, 38) == line[1:39]) and line_text(2, 9, 7) == "Notepad",
          lambda: (line_text(0, 9, 40), note_row(0, 40)))
    shot("note0")
    check("no button for it on the taskbar: two fit", line_text(11, 191, 5) == "Setti" and line_text(19, 191, 5) == "Hello",
          lambda: (line_text(9, 191, 16), line_text(9, 191, 16, 0)))
    click(2, 22)                        # File, the first of its menus: dropped under it
    point(300, 180)
    rows = [line_text(1, y, 12) for y in range(27, 60)]
    check("its menu drops inside the desktop", any("Save" in r for r in rows), lambda: rows[:12])
    shot("menu0n")
    click(30, 100)                      # (a click in the window: the menu goes)
    drag(30, 12, 9, 12)                 # its title, 21 columns to the left: its other end
    point(300, 180)
    check("moved by its title to the left, as far as its right edge: the end of the line",
          wait(lambda: note_row(0, 35) == line[20:55]), lambda: (note_row(0, 40), line_text(0, 9, 40)))
    shot("note0b")
    drag(8, 12, 39, 12)                 # 31 columns to the right: no further than its left edge
    point(300, 180)
    check("and to the right again, no further than its left edge", wait(lambda: note_row(2, 38) == line[1:39]),
          lambda: note_row(0, 40))
    drag(30, 12, 18, 12)                # twelve columns to the left
    point(300, 180)
    check("a part of it shown, from its twelfth column", wait(lambda: note_row(0, 40) == line[11:51]),
          lambda: note_row(0, 40))
    s.type("q")                         # a key, where its cursor is (the click that closed the menu put it
    s.frames(100)                       # after the text), and the window whole again from the left
    drag(8, 12, 39, 12)
    point(300, 180)
    both = lambda: grid_text(1, 41, 39) + "|" + grid_text(1, 48, 39)
    check("what is typed goes to it, drawn while a part of it was off the screen", wait(lambda: "q" in both()), both)
    click(12, 194)                      # Settings' button on the taskbar: it comes to the front
    point(300, 180)
    check("a click on a window's button, 7 columns wide: that window in front",
          wait(lambda: line_text(2, 17, 8) == "Settings" and button(2) == "Screen: Mode 0, 40 columns"),
          lambda: (line_text(0, 17, 40), line_text(0, 104, 40)))
    click(28, 194)                      # the second desktop, and the first again
    point(300, 180)
    ram = s.screen_ram()
    check("a click on the second desktop: nothing on it", all(ram[at(x, y)] == 0xC0 for y in range(0, 170, 3) for x in range(80)),
          lambda: line_text(0, 17, 40))
    click(26, 194)
    point(300, 180)
    check("and on the first: the windows again", wait(lambda: line_text(2, 17, 8) == "Settings"), lambda: line_text(0, 17, 40))

    # ---- a desktop that starts in Mode 0 ----
    from_tty2("grep mode /root/.deskrc")
    s.fkey(2)
    s.frames(150)
    check("~/.deskrc says mode 0", any(r.startswith("mode 0") for r in s.screen()), s.text)
    s.line("kill %1; kill %2; kill %3")
    s.frames(100)
    s.fkey(1)
    s.frames(200)
    click(3, 194)
    s.frames(100)
    click(6, 189 - 34 + 6 + 20)         # Leave the desktop
    for _ in range(80):
        s.frames(25)
        if s.cpc.mode == 2:
            break
    check("Leave the desktop: the console again", s.cpc.mode == 2, lambda: s.cpc.mode)
    s.frames(100)
    startx(0)
    data.clear()
    check("startx: Mode 0 at once, the taskbar across 40 columns", s.cpc.mode == 0 and line_text(1, 191, 6) == "LinCPC"
          and line_text(34, 191, 5)[2] == ":", lambda: (s.cpc.mode, line_text(0, 191, 40)))
    ram = s.screen_ram()
    check("the desktop black, the pointer on it", sum(1 for y in range(189) for x in range(80) if ram[at(x, y)] == 0xC0) > 14000,
          lambda: sum(1 for y in range(189) for x in range(80) if ram[at(x, y)] == 0xC0))
    shot("start0")
    print("deskmode: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
