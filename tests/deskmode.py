#!/usr/bin/env python3
"""Test the desktop in the screen's other modes (plan items 170, 175: Mode 0, 40 columns, colour).

    python3 tests/deskmode.py [SHOTS]     (or: make test-deskmode; the 1MB emulator)

Settings chooses the mode and the desktop takes it at once: the screen is in Mode 0, every
pixel of the desktop twice as wide, 40 columns of it across. What is checked: the taskbar and
its clock in the new width; Settings itself, drawn again; every byte of the screen against the
same picture in Mode 1 (a byte of Mode 1 is two of Mode 0: the first two pixels, the last two);
the pointer and a click (the start menu, a program started from it); a window wider than the
desktop, moved by its title to show its other end; the way back to Mode 1; and a desktop that
starts in Mode 0, as ~/.deskrc says. In Mode 0 a picture is in colour (plan item 175): Web shows
a page's GIF in the sixteen pens, and the screen has every byte of it, the colours of its pens,
a window in front of it, the picture moved and put away. SHOTS: a prefix for pictures of the screen.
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
    import deskrig
    shots = sys.argv[1] if len(sys.argv) > 1 else None
    os.makedirs(BUILD, exist_ok=True)
    src = {"DESKMOD": "desk/kmod.bin", "DESK": "desk/DESK", "STARTX": "desk/STARTX", "DESKSET": "desk/DESKSET",
           "DESKHI": "desk/DESKHI", "DESKNOTE": "desk/DESKNOTE", "DESKWEB": "desk/DESKWEB", "GIFPIC": "desk/GIFPIC",
           "DESKSNK": "desk/DESKSNAKE"}
    desk1 = ("DESK.1",) if os.path.exists(os.path.join(ROOT, "build", "desk", "DESK.1")) else ()   # (desk in two
    for f in desk1:                                                                               # files: item 175)
        src[f] = "desk/DESK.1"
    for name, path in src.items():
        shutil.copy(os.path.join(ROOT, "build", path), os.path.join(BUILD, name))
    for name, app in (("SET.APP", "settings"), ("HI.APP", "hello")):
        b = open(os.path.join(ROOT, "sdk", "desk", "apps", app), "rb").read()
        open(os.path.join(BUILD, name), "wb").write(b + b"\x1a" * (-len(b) % 128))
    import gif as giftest               # a page with a picture in colour for Web (plan item 175)
    spix, sw, sh, spal = giftest.scene_picture()
    open(os.path.join(BUILD, "SCENE.GIF"), "wb").write(giftest.gif(spix, sw, sh, spal))
    scene16 = giftest.expect16(spix, sw, sh, spal, maxh=133)        # what gifpic makes of it for Mode 0
    page = b'<html><body><h1>Colour</h1><p><img src="scene.gif" alt="Scene"></p></body></html>\n'
    open(os.path.join(BUILD, "P.HTM"), "wb").write(page + b"\x1a" * (-len(page) % 128))
    note = "The quick brown fox jumps over the lazy dog, twice. END\n".encode()    # 55 columns: past the 40
    open(os.path.join(BUILD, "FOX.TXT"), "wb").write(note + b"\x1a" * (-len(note) % 128))
    dsk, dsk2 = os.path.join(BUILD, "dm.dsk"), os.path.join(BUILD, "dm2.dsk")
    shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
    cpctest.disc_remove(dsk, "FM", "NEOFETCH", "SERVICE", "CPK", "MORE")
    if os.path.exists(dsk2):
        os.remove(dsk2)
    subprocess.run(["iDSK", "dm2.dsk", "-n"], cwd=BUILD, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for disc, files in (("dm.dsk", ("DESKMOD", "DESK", "STARTX")),          # (the boot disc has room for desk)
                        ("dm2.dsk", ("DESKSET", "DESKHI", "DESKNOTE", "DESKSNK", "SET.APP", "HI.APP", "FOX.TXT", "DESKWEB", "GIFPIC",
                                     "P.HTM", "SCENE.GIF") + desk1)):
        for f in files:
            subprocess.run(["iDSK", disc, "-i", f, "-t", "0" if f.endswith((".APP", ".TXT")) else "2"], cwd=BUILD, check=True,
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
                           "disc2"] + ["cp /media/fd0/desk.1 /usr/bin/desk.1; chmod 755 /usr/bin/desk.1" for _ in desk1] + [
                           "cp /media/fd0/deskset /usr/bin/desksettings", "cp /media/fd0/deskhi /usr/bin/deskhello",
                           "cp /media/fd0/desknote /usr/bin/desknotepad", "cp /media/fd0/fox.txt /root/fox.txt",
                           "chmod 755 /usr/bin/desk /usr/bin/startx /usr/bin/desksettings",
                           "chmod 755 /usr/bin/desknotepad /usr/bin/deskhello",
                           "cp /media/fd0/desksnk /usr/bin/desksnake; chmod 755 /usr/bin/desksnake",
                           "cp /media/fd0/deskweb /usr/bin/deskweb", "cp /media/fd0/gifpic /usr/bin/gifpic",
                           "chmod 755 /usr/bin/deskweb /usr/bin/gifpic", "mkdir /root/web",
                           "cp /media/fd0/p.htm /root/web/p.html", "cp /media/fd0/scene.gif /root/web/scene.gif",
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

    regs = s.cpc.psg_regs               # the AY's registers: channel A's tone and volume
    tone = lambda: (lambda r: (r[0] | (r[1] & 15) << 8) if r[8] & 15 else 0)(regs())
    heard = set()                       # channel A's tones while the desktop started

    def startx(mode):
        s.line("startx", settle=0)
        heard.clear()
        for _ in range(80 * 25):
            s.frames(1)
            heard.add(tone())
            if s.cpc.mode == mode and _ % 25 == 24:
                break
        for _ in range(250):
            s.frames(1)
            heard.add(tone())

    startx(1)
    check("startx: Mode 1", s.cpc.mode == 1, s.text)
    rig = deskrig.around(s)
    filled = any(rig.brim("desk", "DESK") or s.frames(3) for _ in range(100))
    check("no sound as it starts: ~/.deskrc names none", heard == {0}, lambda: sorted(heard))

    nums = [int(v) for v in re.findall(r"\d+", open(os.path.join(ROOT, "build", "desk", "font4.h")).read().split("{", 1)[1])]
    font, font8 = {}, {}
    for c in range(95):
        font.setdefault(tuple(nums[c * 8 + r] & 7 for r in range(1, 8)), chr(32 + c))
        font8.setdefault(tuple(nums[c * 8 + r] & 7 for r in range(8)), chr(32 + c))

    # Mode 2's font (tools/mkfont8.py): a row is the glyph's seven pixels, bits 6-0
    nums = [int(v) for v in re.findall(r"\d+", open(os.path.join(ROOT, "build", "desk", "font8.h")).read().split("{", 1)[1])]
    wfont, wfont8 = {}, {}
    for c in range(95):
        wfont.setdefault(tuple(nums[c * 8 + r] for r in range(1, 8)), chr(32 + c))
        wfont8.setdefault(tuple(nums[c * 8 + r] for r in range(8)), chr(32 + c))

    def at(x, y):
        return (y >> 3) * 80 + (y & 7) * 0x800 + x

    def read2(col, y, n, rows, table, inv, label):  # Mode 2: a cell is a byte; a label's glyph a pixel to the left
        ram = s.screen_ram()
        out = ""
        for c in range(n):
            key = []
            for r in range(rows):
                b = ram[at(col + c, y + r)] ^ (255 if inv else 0)
                key.append(b >> 1 if label else b & 127)
            out += table.get(tuple(key), "?")
        return out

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

    def line_text(col, y, n, pen=1, inv=None):  # a label, a title, a button: the font's 8 rows from y
        if s.cpc.mode == 2:             # (inv: paper on ink, what is on pens 1 and 2 in the other modes)
            return read2(col, y, n, 8, wfont8, pen == 0 if inv is None else inv, True)
        return read(col, y, n, 0, 8, font8, pen)

    def grid_text(col, y, n, pen=1, inv=False):     # a grid's row: the font's rows 1-7, a pixel to the right
        if s.cpc.mode == 2:
            return read2(col, y, n, 7, wfont, inv, False)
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
    # Settings at (16, 12), 38 columns: its title at (18, 13), its menu under it; its controls from line 31: the
    # colours' buttons at lines 45 to 81, the background's at 95, the screen's at 107, Save at (42, 135)
    point(300, 150)                     # (the pointer off the windows)
    s.frames(50)
    button = lambda col: line_text(col + 1, 109, 32).strip()    # the screen's button, inside its frame
    check("Settings: its window is 38 columns, the screen's mode among its buttons",
          wait(lambda: line_text(18, 13, 8) == "Settings") and button(18) == "Desktop 1: Mode 1, 80 columns",
          lambda: (line_text(18, 13, 20), line_text(18, 109, 34)))
    shot("mode1")

    # ---- the sound of the desktop's start (plan item 180) ----
    # Its button is under the mode's: a click is the next tune, heard at once. Chime is C5, E5, G5
    # and a long C6 on channel A: periods 119, 95, 80 and 60.
    sound = lambda col: line_text(col + 1, 121, 32).strip()
    was = sound(18)
    point(col_x(30), 123)
    mouse(0, 0, 1)
    s.frames(10)
    mouse(0, 0, 0)
    played = set()
    for _ in range(110):
        s.frames(1)
        played.add(tone())
    point(300, 170)                     # (the pointer off the button's text)
    s.frames(20)
    check("Settings has a button for it, which says none; a click: Chime, and it is heard",
          was == "Sound at start: none" and sound(18) == "Sound at start: Chime" and {119, 95, 80, 60} <= played,
          lambda: (was, sound(18), sorted(played)))
    s.frames(60)
    check("and silence after it", tone() == 0, tone)

    # ---- the desktop's login at boot (plan item 185): the first button; root's, saved with the rest ----
    boot = lambda col: line_text(col + 1, 34, 32).strip()
    was = boot(18)
    click(30, 36)
    point(300, 170)
    s.frames(20)
    check("Settings has a button for the login at boot, which says off; a click: on",
          was == "Desktop at boot: off" and wait(lambda: boot(18) == "Desktop at boot: on"), lambda: (was, boot(18)))

    # ---- to Mode 0 ----
    click(30, 111)
    point(300, 150)
    check("a click on it: the other mode", wait(lambda: button(18) == "Desktop 1: Mode 0, 40 columns"),
          lambda: line_text(18, 109, 34))
    click(46, 139)                      # Save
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
          and all(ram[at(70 + i, 160 + r)] == 0xC0 for i in range(4) for r in range(8)),
          lambda: [ram[at(75 + i, 150 + r)] for r in range(10) for i in range(4)])
    check("the taskbar across 40 columns: the start button, the desktops, the clock", line_text(1, 191, 6, 1) == "LinCPC"
          and line_text(34, 191, 5)[2] == ":" and line_text(25, 191, 8, 0)[0] == "1",
          lambda: (line_text(0, 191, 40), line_text(25, 191, 8, 0)))
    # the windows start at the left: Settings at (0, 12)
    check("Settings drawn again, at the left: its title, its buttons, what it says",
          line_text(2, 13, 8) == "Settings" and button(2) == "Desktop 1: Mode 0, 40 columns"
          and line_text(2, 137, 5) == "Saved",
          lambda: (line_text(2, 13, 20), line_text(2, 109, 34), line_text(2, 137, 20)))
    check("its button on the taskbar, 7 columns", line_text(11, 191, 5, 0) == "Setti", lambda: line_text(9, 191, 16, 0))
    m0 = bytes(ram)

    # ---- Mode 2 (plan item 171): 80 columns in two pens, letters of eight pixels ----
    click(14, 111)
    point(300, 150)
    check("a click more: Mode 2", wait(lambda: button(2) == "Desktop 1: Mode 2, black/white"),
          lambda: line_text(2, 109, 34))
    click(30, 139)
    wait(lambda: s.cpc.mode == 2)
    s.frames(300)
    point(300, 150)
    s.frames(100)
    ram = s.screen_ram()
    shot("mode2")
    check("Save: the screen is in Mode 2; the taskbar in its letters, the start button paper on ink, the clock ink on paper",
          s.cpc.mode == 2 and line_text(1, 191, 6, inv=True) == "LinCPC" and line_text(74, 191, 5)[2] == ":"
          and line_text(65, 191, 1, inv=True) == "1" and line_text(67, 191, 1) == "2",
          lambda: (s.cpc.mode, line_text(0, 191, 12, inv=True), line_text(62, 191, 18), line_text(62, 191, 18, inv=True)))
    check("Settings in it, at the left: its title paper on ink, its buttons, what it says",
          line_text(2, 13, 8, inv=True) == "Settings" and button(2) == "Desktop 1: Mode 2, black/white"
          and line_text(2, 137, 5) == "Saved" and line_text(3, 47, 32).strip() == "Windows: Pastel yel.",
          lambda: (line_text(0, 13, 20, inv=True), line_text(0, 109, 36), line_text(0, 137, 20), line_text(0, 47, 36)))
    check("its button on the taskbar: the window in front, paper on ink", line_text(11, 191, 8, inv=True) == "Settings",
          lambda: (line_text(9, 191, 16, inv=True), line_text(9, 191, 16)))
    # the window's frame is a column of two pixels of ink; its inside paper; the desktop beside it a
    # grey, every other pixel and the other ones on the next line (its colour is no paper: in ink
    # the windows' titles would be lost in it); the pointer is on the desktop
    grey = lambda y: 0x55 if y & 1 else 0xAA
    check("a frame of two pixels, paper inside it, the desktop a grey, the pointer drawn",
          all(ram[at(0, y)] == 0xC0 and ram[at(20, y)] == 0 and ram[at(37, y)] == 0x03 for y in (66, 93, 132))
          and all(ram[at(x, y)] == grey(y) for y in (0, 30, 66, 93, 187) for x in (40, 55, 79))
          and any(ram[at(75 + i, 150 + r)] != grey(150 + r) for i in range(3) for r in range(10)),
          lambda: ([hex(ram[at(x, 61)]) for x in (0, 1, 20, 36, 37, 38, 40)], [hex(ram[at(75 + i, 152)]) for i in range(3)]))
    m2 = bytes(ram)

    # ---- and Mode 1: the same picture, a byte of Mode 1 for two of Mode 0 ----
    click(14, 111)
    point(300, 150)
    wait(lambda: button(2) == "Desktop 1: Mode 1, 80 columns")
    click(30, 139)
    wait(lambda: s.cpc.mode == 1)
    s.frames(300)
    check("Mode 1 again, by a click more", s.cpc.mode == 1 and line_text(74, 191, 5)[2] == ":"
          and line_text(2, 13, 8) == "Settings", lambda: (s.cpc.mode, line_text(0, 13, 30)))
    point(300, 150)
    s.frames(100)
    m1 = bytes(s.screen_ram())
    shot("back")
    # Settings is at the left in both; its window, down to the button that says the mode (line 106),
    # and the desktop beside it are the same picture: 40 columns of Mode 1 against the 80 bytes of Mode 0
    wrong = []
    for y in range(0, 105):
        for c in range(40):
            b = m1[at(c, y)]
            if (m0[at(2 * c, y)], m0[at(2 * c + 1, y)]) != (b & 0xCC, (b << 2) & 0xCC):
                wrong.append((c, y, hex(b), hex(m0[at(2 * c, y)]), hex(m0[at(2 * c + 1, y)])))
    check("Mode 0 was that picture, pixel for pixel twice as wide (105 lines of 40 columns)", not wrong
          and len(set(m1[at(c, y)] for y in range(105) for c in range(40))) > 8, lambda: wrong[:8])
    # and Mode 2 the same windows: where Mode 1 has paper (pen 0) all through a byte Mode 2 has paper or text,
    # and a byte all of pen 1 (the desktop, a frame's line) is all ink
    wrong = [(c, y, hex(m2[at(c, y)])) for y in range(13, 105) for c in range(38)
             if m1[at(c, y)] == 0xF0 and m2[at(c, y)] != 0xFF]
    lines = sum(1 for y in range(13, 105) for c in range(38) if m1[at(c, y)] == 0xF0)
    check("Mode 2 was that window too: its %d bytes of the text's pen in Mode 1 are ink" % lines, not wrong and lines > 300,
          lambda: wrong[:8])

    # ---- Mode 0 again: the pointer, the start menu, programs ----
    click(14, 111)
    point(300, 150)
    wait(lambda: button(2) == "Desktop 1: Mode 0, 40 columns")
    click(30, 139)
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

    # ---- a program that lays its window out for its size: Notepad, 61 columns on a desktop of 80 ----
    # It is given this desktop's 40 (plan item 174: win_adapt, the desktop's fit_mode) and puts its
    # grid and its scroll bar in them. At the left, (0, 8), with a menu bar: its grid at column 1,
    # line 8 + 33 (as tests/desk.py reads it).
    from_tty2("desknotepad fox.txt &")
    line = note.decode().rstrip()
    point(300, 180)

    def note_row(col, n):
        return grid_text(col, 41, n)
    check("Notepad is as wide as the desktop, 40 columns: 34 of its first line (its cursor on the first), its scroll bar there",
          wait(lambda: note_row(2, 34) == line[1:35] and note_row(37, 3).strip() != "") and line_text(2, 9, 7) == "Notepad",
          lambda: (line_text(0, 9, 40), note_row(0, 40)))
    shot("note0")
    check("no button for it on the taskbar: two fit", line_text(11, 191, 5) == "Setti" and line_text(19, 191, 5) == "Hello",
          lambda: (line_text(9, 191, 16), line_text(9, 191, 16, 0)))
    click(2, 22)                        # File, the first of its menus: dropped under it
    point(300, 180)
    rows = [line_text(1, y, 12) for y in range(27, 60)]
    check("its menu drops inside the desktop", any("Save" in r for r in rows), lambda: rows[:12])
    shot("menu0n")
    click(30, 100)                      # (a click in the window: the menu goes, the cursor after the text)
    s.type("q")
    point(300, 180)
    both = lambda: grid_text(1, 41, 39) + "|" + grid_text(1, 48, 39)
    check("what is typed goes to it", wait(lambda: "q" in both()), both)

    # ---- a window wider than the desktop: Snake, 54 columns and of one size ----
    # Asked for at (12, 20) and moved to the left; a menu bar, its line of scores a column in at
    # line 20 + 22, its field's rows from line 52. Its banner is inverse video: read as ?.
    from_tty2("desksnake &")
    point(300, 180)
    score = "Score 0   Best 0   Speed 1"
    # (" Press a key to start ", 22 cells; when the game is over " Game over. Again? (Y/N) ", 25)
    banner = lambda: max(len(m) for r in range(7, 13) for m in re.findall(r"\?*", grid_text(0, 52 + 7 * r, 40)))
    check("Snake begins at the left: its scores, the banner across its field",
          wait(lambda: line_text(1, 42, 26) == score and banner() == 22) and line_text(2, 21, 5) == "Snake",
          lambda: (line_text(0, 21, 40), line_text(0, 42, 40), [grid_text(0, 52 + 7 * r, 40) for r in range(7, 13)]))
    shot("snake0")
    drag(30, 24, 9, 24)                 # its title, 21 columns to the left: its other end
    point(300, 180)
    check("moved by its title to the left, as far as its right edge: the end of its line of scores",
          wait(lambda: line_text(0, 42, 13) == score[13:26]), lambda: line_text(0, 42, 40))
    shot("snake0b")
    drag(8, 24, 39, 24)                 # 31 columns to the right: no further than its left edge
    point(300, 180)
    check("and to the right again, no further than its left edge", wait(lambda: line_text(1, 42, 26) == score),
          lambda: line_text(0, 42, 40))
    drag(30, 24, 18, 24)                # twelve columns to the left
    point(300, 180)
    check("a part of it shown, from its twelfth column", wait(lambda: line_text(0, 42, 15) == score[11:26]),
          lambda: line_text(0, 42, 40))
    s.type("x")                         # a key: the game begins, and the window whole again from the left
    drag(8, 24, 39, 24)                 # (by then the snake may have met the wall: the other banner)
    point(300, 180)
    check("a key goes to it, drawn while a part of it was off the screen: the banner of the start is gone",
          wait(lambda: banner() != 22, 30), lambda: [grid_text(0, 52 + 7 * r, 40) for r in range(7, 13)])
    s.type("q")                         # Quit: the window goes (Notepad's title is there again)
    check("Q ends it", wait(lambda: line_text(2, 21, 5) != "Snake" and line_text(2, 9, 7) == "Notepad"),
          lambda: (line_text(0, 9, 40), line_text(0, 21, 40)))
    click(12, 194)                      # Settings' button on the taskbar: it comes to the front
    point(300, 180)
    check("a click on a window's button, 7 columns wide: that window in front",
          wait(lambda: line_text(2, 13, 8) == "Settings" and button(2) == "Desktop 1: Mode 0, 40 columns"),
          lambda: (line_text(0, 13, 40), line_text(0, 109, 40)))
    # each desktop has its own mode (plan item 177): the second is in Mode 1 as it ever was
    click(28, 194)                      # the second desktop, and the first again
    wait(lambda: s.cpc.mode == 1)
    s.frames(200)
    point(300, 180)
    ram = s.screen_ram()
    check("a click on the second desktop: the screen in Mode 1, which is that one's, and nothing on it",
          s.cpc.mode == 1 and all(ram[at(x, y)] == 0xF0 for y in range(0, 170, 3) for x in range(80))
          and line_text(74, 191, 5)[2] == ":" and line_text(67, 191, 1, 0) == "2",
          lambda: (s.cpc.mode, line_text(60, 191, 20), line_text(60, 191, 20, 0)))
    click(66, 194)                      # (the desktops' numbers are at the taskbar's other end here)
    wait(lambda: s.cpc.mode == 0)
    s.frames(200)
    point(300, 180)
    check("and on the first: Mode 0 and the windows again", s.cpc.mode == 0 and wait(lambda: line_text(2, 13, 8) == "Settings"),
          lambda: (s.cpc.mode, line_text(0, 13, 40)))

    # ---- colour: a picture in the sixteen pens of Mode 0 (plan item 175) ----
    # Web shows the page's GIF: gifpic makes it sixteen pens (the desktop is in Mode 0: ~/.deskrc), Web
    # sends it as it is, and the desktop puts it on the screen itself. The picture is 120 pixels of
    # Mode 0 by 120 lines, 30 columns, and stands in the page (plan item 182), under the line of its
    # link: 18 rows of the page's 17 in the window, so the page moves up until the link's line is the
    # first, and the picture is the 16 rows under it: 112 of its lines, from line 46 of the screen,
    # at column 1: bytes 2 to 61 of the screen's lines. The rest shows when the page scrolls.
    from_tty2("deskweb /root/web/p.html &")
    wait(lambda: grid_text(1, 39, 6) == "Colour")
    s.frames(150)
    point(300, 180)
    check("Web in Mode 0: its page, the image a link", grid_text(1, 39, 6) == "Colour" and "Scene" in grid_text(1, 53, 12, 2)
          + grid_text(1, 53, 12, 1), lambda: [grid_text(0, 39 + 7 * r, 40) for r in range(4)])
    s.press(0x0D)
    wb, ph = scene16[2], scene16[3]
    want = [scene16[16 + y * wb:16 + (y + 1) * wb] for y in range(ph)]

    full = want
    want = full[:112]                   # (what the window has room for)
    ph = 112

    def pic(x=2, y=46, n=112):
        ram = s.screen_ram()
        return [bytes(ram[at(x + i, y + r)] for i in range(wb)) for r in range(n)]
    for waited in range(200):
        s.frames(25)
        if pic() == want:
            break
    print("      (the picture was there %.1f s after RETURN)" % ((waited + 1) * 0.5))
    for _ in range(40):                 # (Web back at its keys: its status line says how the picture goes away)
        s.frames(10)
        if line_text(1, 160, 6) == "RETURN":
            break
    shot("colour")
    got = pic()
    under = [bytes(s.screen_ram()[at(2 + i, 158 + r)] for i in range(wb)) for r in range(2)]
    check("RETURN: the picture in sixteen pens in the page, under its link's line, which is the window's first now; "
          "every byte of its 112 lines that fit as tests/gif.py works it out, none drawn past the page's window",
          got == want and (wb, len(full)) == (60, 120) and "Scene" in grid_text(1, 39, 12, 2) + grid_text(1, 39, 12, 1)
          and not any(b & 0x33 for l in under for b in l),
          lambda: (wb, len(full), grid_text(0, 39, 40), [l.hex()[:40] for l in under],
                   [(y, got[y].hex()[:40], want[y].hex()[:40]) for y in range(ph) if got[y] != want[y]][:4]))
    check("pens past the desktop's four are on the screen", sum(1 for l in got for b in l if b & 0x33) > 1000,
          lambda: sum(1 for l in got for b in l if b & 0x33))

    def pen(b, right):                  # the pen of a pixel of a Mode 0 byte
        if right:
            b <<= 1
        return (b >> 7 & 1) | (b >> 3 & 1) << 1 | (b >> 5 & 1) << 2 | (b >> 1 & 1) << 3
    try:                                # the colours themselves, as the emulator draws them
        s.frames(3)                     # (a frame drawn after the picture's last bytes: its last line came
                                        # in the frame the loop above ended in, once, and the emulator's
                                        # picture of the screen still had the window's paper there)
        img = s.cpc.image(full_framebuffer=True).convert("RGB")
        level = lambda v: 0 if v < 64 else 1 if v < 192 else 2
        seen = lambda x, y: (lambda c: 9 * level(c[1]) + 3 * level(c[0]) + level(c[2]))(img.getpixel((x, y)))
        W, H = img.size
        rows = [y for y in range(H) if sum(1 for x in range(0, W, 2) if seen(x, y) == 15) > 30]
        y199 = max(rows)                # the start button, orange: 9 columns of the screen's last ten lines
        xs = [x for x in range(W) if seen(x, y199) == 15]
        x0, wide = xs[0], (xs[-1] + 1 - xs[0]) / 36.0
        inks = [25, 0, 15, 2] + list(scene16[4:16])
        bad_ink = []
        for (px, py) in [(x, y) for y in range(2, ph, 9) for x in range(1, 120, 7)]:
            b = want[py][px // 2]
            c = seen(int(x0 + (4 + px + 0.5) * wide), y199 - 199 + 46 + py)
            if c != inks[pen(b, px & 1)]:
                bad_ink.append((px, py, c, inks[pen(b, px & 1)]))
        check("the colours on the screen are the picture's: pens 4 to 15 have its inks (%s)"
              % " ".join(str(k) for k in scene16[4:16]), not bad_ink and len(set(scene16[4:16])) > 5, lambda: bad_ink[:8])
    except ImportError:
        print("      (no Pillow here: the colours the emulator draws are not looked at)")
    # Hello lies at (6, 30), 34 columns by 74 lines: in front, it covers the picture's first 58
    # lines (46 to 103 of the screen) from its sixth column on (byte 10 of its 60)
    click(20, 194)                      # Hello's button on the taskbar
    point(300, 180)
    s.frames(100)
    got = pic()
    shot("covered")
    check("a window in front of it: its own pixels there, in the four pens, and the picture beside and below",
          all(not (b & 0x33) for y in range(104 - 46) for b in got[y][10:])
          and all(got[y][:10] == want[y][:10] for y in range(104 - 46)) and got[104 - 46:] == want[104 - 46:]
          and line_text(8, 31, 5) == "Hello",
          lambda: (line_text(6, 31, 12), [y for y in range(58, ph) if got[y] != want[y]][:6],
                   [y for y in range(58) if any(b & 0x33 for b in got[y][10:])][:6]))
    # (Web's window is at line 6: its title, its menu bar under it, the page's first row at 39)
    click(12, 9)                        # Web's title: in front again
    point(300, 180)
    check("in front again: all of it", wait(lambda: pic() == want), lambda: [y for y in range(ph) if pic()[y] != want[y]][:6])
    drag(12, 9, 12, 5)                  # Web moved by its title: four lines up
    point(300, 180)
    check("moved on the screen with its window", wait(lambda: pic(2, 42) == want),
          lambda: [y for y in range(ph) if pic(2, 42)[y] != want[y]][:6])
    # DOWN: no link further on, the text half a window on (8 lines): the picture's first seven rows
    # are above the window, and its lines from the 50th on, the last among them, are at the window's top
    s.press(cpctest.K_DOWN)
    check("DOWN: the page scrolls on and the picture with it: its lines from the 50th to the last, at the window's top",
          wait(lambda: pic(2, 35, 71) == full[49:]), lambda: [y for y in range(71) if pic(2, 35, 71)[y] != full[49 + y]][:6])
    shot("colour_end")
    s.press(cpctest.K_UP)               # back: the link's line the window's first, and with DOWN it is chosen again
    wait(lambda: pic(2, 42) == want)
    s.frames(60)
    s.press(cpctest.K_DOWN)
    s.frames(150)
    s.press(0x0D)
    s.frames(250)
    ram = s.screen_ram()
    check("RETURN on its link again puts it away: no pen past the four is left on the screen", not any(b & 0x33 for b in ram)
          and grid_text(1, 35, 4) == "Colo",
          lambda: (sum(1 for b in ram if b & 0x33), [grid_text(0, 35 + 7 * r, 40) for r in range(4)]))

    # ---- the second desktop in Mode 2, the first still in Mode 0; a picture in two pens ----
    from_tty2("kill %1; kill %2")       # (Settings and Notepad go: the shell holds four jobs)
    point(300, 180)
    s.frames(100)
    first = bytes(s.screen_ram())
    click(28, 194)
    wait(lambda: s.cpc.mode == 1)
    s.frames(200)
    from_tty2("desksettings &")         # Settings, started here: it is this desktop's
    point(300, 150)
    check("Settings started on the second desktop names it and its mode",
          wait(lambda: line_text(18, 13, 8) == "Settings") and button(18) == "Desktop 2: Mode 1, 80 columns",
          lambda: (line_text(16, 17, 20), line_text(18, 109, 34)))
    click(30, 111)
    click(30, 111)
    point(300, 150)
    check("two clicks: Mode 2", wait(lambda: button(18) == "Desktop 2: Mode 2, black/white"), lambda: line_text(18, 109, 34))
    click(46, 139)
    wait(lambda: s.cpc.mode == 2)
    s.frames(300)
    point(300, 150)
    s.frames(100)
    check("Save: this desktop in Mode 2, its number paper on ink on the taskbar",
          s.cpc.mode == 2 and line_text(2, 13, 8, inv=True) == "Settings" and line_text(2, 137, 5) == "Saved"
          and line_text(67, 191, 1, inv=True) == "2" and line_text(65, 191, 1) == "1",
          lambda: (s.cpc.mode, line_text(0, 13, 20, inv=True), line_text(0, 137, 20), line_text(62, 191, 12)))
    s.fkey(2)
    s.frames(150)
    ok = until(s, "cat /tmp/.deskmode; grep mode /root/.deskrc; ls /etc/deskboot", "dm")
    rows = [r.rstrip() for r in s.screen()]
    check("/tmp/.deskmode names the desktop on the screen and its mode; ~/.deskrc has a mode for each",
          ok and "mode 2" in rows and "desk 2" in rows and "mode 0 2 1 1" in rows, s.text)
    check("and Save, as root, made /etc/deskboot: the desktop's login at the next boot", "/etc/deskboot" in rows, s.text)
    s.line("deskweb /root/web/p.html &")
    s.frames(200)
    s.fkey(1)
    s.frames(200)
    point(300, 180)
    # (its window is where it asks to be, four columns in: on a desktop of 80 columns it fits)
    check("Web in Mode 2: its page in the letters of eight pixels", wait(lambda: grid_text(5, 39, 6) == "Colour"),
          lambda: [grid_text(0, 39 + 7 * r, 40) for r in range(3)])
    s.press(0x0D)                       # the picture: gifpic makes it of this desktop's mode, two pens
    mono = giftest.expect2(spix, sw, sh, spal, maxh=133)
    wb2, ph2 = mono[2], mono[3]         # 120 cells of two pixels by 60 lines: 30 columns, in the page under
                                        # its link's line, the third: at column 5, line 60
    want2 = [mono[4 + y * wb2:4 + (y + 1) * wb2] for y in range(ph2)]

    def pic2():
        ram = s.screen_ram()
        return [bytes(ram[at(5 + i, 60 + r)] for i in range(wb2)) for r in range(ph2)]
    for waited in range(200):
        s.frames(25)
        if pic2() == want2:
            break
    shot("mono")
    got = pic2()
    check("RETURN: the picture in two pens, every byte of the screen as tests/gif.py works it out",
          got == want2 and (wb2, ph2) == (30, 60) and grid_text(5, 39, 6) == "Colour",
          lambda: (wb2, ph2, [grid_text(0, 39 + 7 * r, 40) for r in range(4)],
                   [(y, got[y].hex()[:40], want2[y].hex()[:40]) for y in range(ph2) if got[y] != want2[y]][:4]))
    click(66, 194)                      # the first desktop: Mode 0, and all as it was left
    wait(lambda: s.cpc.mode == 0)
    s.frames(200)
    point(300, 180)
    s.frames(50)
    ram = s.screen_ram()
    bad_at = [(x, y) for y in range(189) for x in range(80) if ram[at(x, y)] != first[at(x, y)]]
    check("the first desktop again: Mode 0, every byte above the taskbar as it was left", s.cpc.mode == 0 and not bad_at,
          lambda: (s.cpc.mode, len(bad_at), bad_at[:6]))
    click(28, 194)                      # and the second: Mode 2, its picture
    wait(lambda: s.cpc.mode == 2)
    s.frames(200)
    point(300, 180)
    check("the second again: Mode 2, and its picture", s.cpc.mode == 2 and wait(lambda: pic2() == want2),
          lambda: (s.cpc.mode, [y for y in range(ph2) if pic2()[y] != want2[y]][:6]))
    click(66, 194)
    wait(lambda: s.cpc.mode == 0)
    s.frames(200)
    # desk's stack: between its data and the deepest the stack came, memory nothing has written to (it was filled
    # after startx: looked for as zeroes, what `desk -k` had left there counted as stack until plan item 243)
    room = rig.margin("desk", "DESK", 86)
    check("desk's stack has room: %d bytes of its memory were never written" % room, filled and room >= 300, (filled, room))

    # ---- a desktop that starts in Mode 0 ----
    from_tty2("grep mode /root/.deskrc")
    s.fkey(2)
    s.frames(150)
    check("~/.deskrc says mode 0 for the first desktop", any(r.startswith("mode 0 2 1 1") for r in s.screen()), s.text)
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
    check("and it plays the tune that was saved with the mode, Chime, as it starts", {119, 95, 80, 60} <= heard,
          lambda: sorted(heard))
    s.frames(100)
    check("silence after it: the sound is given back", tone() == 0, tone)
    ram = s.screen_ram()
    check("the desktop black, the pointer on it", sum(1 for y in range(189) for x in range(80) if ram[at(x, y)] == 0xC0) > 14000,
          lambda: sum(1 for y in range(189) for x in range(80) if ram[at(x, y)] == 0xC0))
    shot("start0")
    print("deskmode: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
