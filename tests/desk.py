#!/usr/bin/env python3
"""Test the desktop (plan item 87, desktop.md): the kernel's desktop module, desk, startx, desk.h.

    python3 tests/desk.py [shot.png]   (or: make test-desk; shot.png: a picture of the desktop)

In the 576K emulator (the headless one has no 1MB board: `desk -k -f` and `startx -f` skip the
test of the memory), as root:
  - `desk -k` as a user is refused, and loads the module as root;
  - startx before the module is loaded says so;
  - startx: Mode 1, the dotted desktop, the taskbar with its start button;
  - the start menu, read from /usr/share/desk/apps, starts a program (sdk/desk/hello.cpp) that
    opens a window through desk.h: its title bar, its label, its buttons, a button on the taskbar;
    a click on a button reaches the program, which changes its label; OK closes it;
  - pushing the pointer against the right edge scrolls the larger desktop, and back;
  - Leave the desktop ends it: Mode 2, the console, the picture's banks free again.
The pointer is moved by writing what the SYMBiFACE II's mouse gives into the kernel's variables
(mouse_dx, mouse_dy, mouse_btn): the headless emulator has no mouse.
"""
import os, re, shutil, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
BUILD = os.path.join(ROOT, "build", "desk")
bad = 0


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        bad += 1
        if show:
            print(show() if callable(show) else show)


def build():
    py = sys.executable
    subprocess.run([py, "tools/mklgmod.py", "desk"], cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
    subprocess.run([py, "tools/mkblob.py", "sdk/desk/pic.asm", "build/desk/pic.h", "pic"], cwd=ROOT,
                   check=True, stdout=subprocess.DEVNULL)
    subprocess.run([py, "tools/mkfont4.py", "build/desk/font4.h"], cwd=ROOT, check=True,
                   stdout=subprocess.DEVNULL)
    for src, out, pages in (("sdk/desk/desk.cpp", "DESK", "80"), ("sdk/desk/startx.cpp", "STARTX", "4"),
                            ("sdk/desk/hello.cpp", "DESKHI", "8"), ("sdk/desk/about.cpp", "DESKABT", "10"),
                            ("sdk/desk/settings.cpp", "DESKSET", "10"), ("sdk/desk/tasks.cpp", "DESKTSK", "10")):
        subprocess.run([py, "tools/lcc.py", src, "-o", os.path.join(BUILD, out), "-I", "build/desk",
                        "--pages", pages], cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
    shutil.copy(os.path.join(BUILD, "kmod.bin"), os.path.join(BUILD, "DESKMOD"))


def main():
    import cpctest
    import cc as cctest
    os.makedirs(BUILD, exist_ok=True)
    build()
    dsk = os.path.join(BUILD, "desk.dsk")
    shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
    cpctest.disc_remove(dsk, "FM", "NEOFETCH", "SERVICE", "CPK")
    for f in ("DESKMOD", "DESK", "STARTX", "DESKHI", "DESKABT", "DESKSET", "DESKTSK"):
        subprocess.run(["iDSK", dsk, "-i", os.path.join(BUILD, f), "-t", "2"], check=True,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    s = cctest.login(dsk)
    until = cctest.until
    sym = s.sym
    ok = True
    for i, c in enumerate(["mkdir /usr/lib; mkdir /usr/share", "mkdir /usr/share/desk",
                           "mkdir /usr/lib/desk; mkdir /usr/share/desk/apps",
                           "cp /media/fd0/deskmod /usr/lib/desk/kmod.bin",
                           "cp /media/fd0/desk /usr/bin/desk", "cp /media/fd0/startx /usr/bin/startx",
                           "cp /media/fd0/deskhi /usr/bin/deskhi", "cp /media/fd0/deskabt /usr/bin/deskabout",
                           "cp /media/fd0/deskset /usr/bin/desksettings", "cp /media/fd0/desktsk /usr/bin/desktasks",
                           "chmod 755 /usr/bin/desk /usr/bin/startx", "chmod 755 /usr/bin/deskhi",
                           "chmod 755 /usr/bin/deskabout /usr/bin/desksettings", "chmod 755 /usr/bin/desktasks"]):
        r = until(s, c, "i%d" % i)
        ok = ok and (r or i < 2)
    check("installed", ok, s.text)
    ok = until(s, "echo Hello > /usr/share/desk/apps/hello", "a1")
    ok = ok and until(s, "echo /usr/bin/deskhi >> /usr/share/desk/apps/hello", "a2")
    for i, (f, n, c) in enumerate((("about", "'About this CPC'", "deskabout"), ("settings", "Settings", "desksettings"),
                                   ("tasks", "Tasks", "desktasks"))):
        ok = ok and until(s, "echo %s > /usr/share/desk/apps/%s" % (n, f), "b%d" % i)
        ok = ok and until(s, "echo /usr/bin/%s >> /usr/share/desk/apps/%s" % (c, f), "c%d" % i)
    check("the entries of the start menu", ok, s.text)
    check("startx before the module: it says so",
          not until(s, "startx -f", "sx") and "module is not loaded" in s.text(), s.text)
    check("desk -k: needs 1MB", not until(s, "desk -k", "k1") and "needs 1MB" in s.text(), s.text)
    check("desk -k -f loads the module", until(s, "desk -k -f", "k2"), s.text)

    def free_k():                       # what the status bar says is free
        s.frames(60)
        m = re.search(r"free (\d+)K", s.screen()[0])
        return int(m.group(1)) if m else -1

    free0 = free_k()
    s.line("startx -f", settle=0)
    for _ in range(60):
        s.frames(25)
        if s.cpc.mode == 1:
            break
    s.frames(150)
    check("startx: Mode 1", s.cpc.mode == 1, s.text)
    ram = s.screen_ram()

    def at(x, y):
        return (y >> 3) * 80 + (y & 7) * 0x800 + x

    check("the desktop is dotted blue and black", ram[at(40, 50)] in (0xFA, 0xF5), lambda: hex(ram[at(40, 50)]))
    check("the taskbar: its top line black, the start button orange",
          ram[at(40, 189)] == 0xF0 and ram[at(3, 192)] in (0x0F,) or ram[at(3, 191)] == 0x0F,
          lambda: (hex(ram[at(40, 189)]), hex(ram[at(3, 192)])))
    def mouse(dx, dy, btn=None):        # what the SYMBiFACE II's mouse would give (dy: up +): added
        while dx or dy or btn is not None:  # to what the kernel has not taken yet, as mouse_poll does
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

    # where desk's pointer is: its px and py, found through desk's map (its data starts where the
    # text of its clock, g_clock, is less g_clock's place)
    syms = {}
    for l in open(os.path.join(BUILD, "DESK.map")):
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

    def point(x, y):                    # the pointer to (x, y) of the screen, in pixels: what is left
        for _ in range(20):             # to go, until desk has it there (it may be busy drawing)
            p = where()
            if p == (x, y):
                return
            mouse(x - p[0], p[1] - y)
            s.frames(10)

    def press(x, y):
        point(x, y)
        mouse(0, 0, 1)
        s.frames(10)
        mouse(0, 0, 0)
        s.frames(40)

    shots = sys.argv[1] if len(sys.argv) > 1 else None

    def shot(name):
        if shots:
            s.cpc.screenshot("%s.%s.png" % (shots, name), scale=2, aspect=True)

    press(8, 195)                       # the start button
    shot("menu")
    ram = s.screen_ram()
    check("the start menu opens over the taskbar: the button black now", ram[at(2, 191)] == 0xF0,
          lambda: hex(ram[at(2, 191)]))
    press(8, 195)                       # and closes again
    def item(k):                        # the start menu's line k (About, Hello, Settings, Tasks, Leave)
        press(8, 195)
        press(12, 189 - 54 + 2 + 10 * k + 4)

    item(1)                             # Hello
    for _ in range(40):
        s.frames(25)
        ram = s.screen_ram()
        if ram[at(40, 31)] == 0x0F:     # an orange title bar
            break
    s.frames(150)                       # (all of it drawn)
    ram = s.screen_ram()
    shot("hello")
    check("the program's window: an orange title bar", ram[at(40, 31)] == 0x0F, lambda: hex(ram[at(40, 31)]))
    check("its label, inside the pale window", ram[at(22, 48)] != 0x00 and ram[at(45, 48)] == 0x00,
          lambda: (hex(ram[at(22, 48)]), hex(ram[at(45, 48)])))
    check("the taskbar has a button for it, black (it has the keyboard)", ram[at(18, 192)] == 0xF0,
          lambda: hex(ram[at(18, 192)]))
    before = bytes(ram[at(22, 46 + k)] for k in range(8)) + bytes(ram[at(23, 46 + k)] for k in range(8))
    press((20 + 2 + 3) * 4, 30 + 10 + 24 + 4)       # its Click button
    s.frames(100)
    shot("clicked")
    ram = s.screen_ram()
    after = bytes(ram[at(22, 46 + k)] for k in range(8)) + bytes(ram[at(23, 46 + k)] for k in range(8))
    check("a click on its button reaches the program: the label changes", before != after)
    s.type("Ana")
    s.frames(60)
    shot("typing")
    s.press(0x0D)
    s.frames(150)
    ram = s.screen_ram()
    again = bytes(ram[at(22, 46 + k)] for k in range(8)) + bytes(ram[at(23, 46 + k)] for k in range(8))
    shot("typed")
    check("typing goes into its field, RETURN to the program: the label changes again", again != after
          and ram[at(30, 30 + 10 + 42 + 4)] != 0x00, lambda: hex(ram[at(30, 86)]))
    # the larger desktop: the pointer pushed against the right edge, twice
    point(318, 100)
    mouse(40, 0)
    s.frames(30)
    mouse(40, 0)
    s.frames(60)
    shot("scrolled")
    ram = s.screen_ram()
    check("pushing the pointer at the right edge scrolls: the window 8 columns to the left",
          ram[at(32, 31)] == 0x0F and ram[at(53 - 8 + 1, 31)] in (0xFA, 0xF5), lambda: (hex(ram[at(32, 31)]),
          hex(ram[at(46, 31)])))
    point(0, 100)
    mouse(-40, 0)
    s.frames(30)
    mouse(-40, 0)
    s.frames(60)
    ram = s.screen_ram()
    check("and back at the left edge", ram[at(40, 31)] == 0x0F, lambda: hex(ram[at(40, 31)]))
    press((20 + 18 + 3) * 4, 30 + 10 + 24 + 4)      # OK: the program ends, its window goes
    s.frames(150)
    ram = s.screen_ram()
    check("OK: the program closes its window", ram[at(40, 31)] in (0xFA, 0xF5), lambda: hex(ram[at(40, 31)]))
    item(3)                             # Tasks: a list of what runs
    s.frames(400)
    ram = s.screen_ram()
    shot("tasks")
    row = bytes(ram[at(27 + k, 45)] for k in range(12))
    check("Tasks: its list holds the processes", any(b not in (0x00,) for b in row), lambda: row.hex())
    press((24 + 2 + 5) * 4, 20 + 10 + 12 + 4)       # its first line
    s.frames(60)
    shot("chosen")
    ram = s.screen_ram()
    check("a line chosen in the list: orange", ram[at(40, 43)] == 0x0F, lambda: hex(ram[at(40, 43)]))
    press((24 + 40 - 3) * 4, 24)        # its close box
    s.frames(150)
    item(2)                             # Settings
    s.frames(300)
    shot("settings")
    press((16 + 2 + 5) * 4, 16 + 10 + 42 + 5)       # the colour of the windows: the next one
    s.frames(60)
    press((16 + 30 + 3) * 4, 16 + 10 + 92 + 5)      # Save
    s.frames(150)
    shot("saved")
    press((16 + 44 - 3) * 4, 20)        # its close box
    s.frames(150)
    item(0)                             # About this CPC
    s.frames(300)
    shot("about")
    ram = s.screen_ram()
    check("About: its window", ram[at(40, 25)] == 0x0F, lambda: hex(ram[at(40, 25)]))
    s.press(0x0D)                       # RETURN: the program takes the key and closes
    s.frames(200)
    ram = s.screen_ram()
    check("a key reaches the program in front: About closes on RETURN", ram[at(40, 25)] in (0xFA, 0xF5),
          lambda: hex(ram[at(40, 25)]))
    item(4)                             # Leave the desktop
    for _ in range(40):
        s.frames(25)
        if s.cpc.mode == 2:
            break
    s.frames(100)
    check("Leave the desktop: Mode 2 and the console", s.cpc.mode == 2, s.text)
    ok = until(s, "echo back", "bk")
    check("the shell goes on", ok, s.text)
    check("Settings wrote ~/.deskrc", until(s, "grep 'pens 26 0 15 2' /root/.deskrc", "rc"), s.text)
    free1 = free_k()
    check("the picture's banks are free again (%dK before, %dK after)" % (free0, free1),
          free0 > 0 and abs(free1 - free0) <= 4, s.text)
    print("desk: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
