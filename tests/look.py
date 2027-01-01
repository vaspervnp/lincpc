#!/usr/bin/env python3
"""Test what is behind the windows, the screen saver, and the programs that open again (sdk/desk/look.cpp, saver.cpp, again.cpp; plan item 261).

    python3 tests/look.py [SHOTS]   (or: make test-look; the 1MB emulator)
"""
import os, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
bad = 0
T = "Screen"


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what), flush=True)
    if not ok:
        bad += 1
        if show is not None:
            print("     ", str(show() if callable(show) else show)[:2500], flush=True)
    return ok


def main():
    import deskrig
    from PIL import Image
    shots = sys.argv[1] if len(sys.argv) > 1 else None
    work = tempfile.mkdtemp(prefix="look")
    # a picture of 320 x 189 in the desktop's four colours, each a region; a small one, to be laid side by side
    pal = [255, 255, 255, 0, 0, 0, 255, 128, 0, 0, 0, 255]
    im = Image.new("P", (320, 189))
    im.putpalette(pal + [0] * 756)
    for y in range(189):
        for x in range(320):
            im.putpixel((x, y), (x // 80 + y // 48) % 4)
    im.save(work + "/big.gif")
    sm = Image.new("P", (32, 20), 1)
    sm.putpalette(pal + [0] * 756)
    for k in range(20):
        sm.putpixel((k, k), 0)
    sm.save(work + "/small.gif")
    # a CPC screen in Mode 0 that keeps its colours: the left half white, the right half a blue; one line of pen 2, black
    scr = bytearray(16384)
    for y in range(200):
        for x in range(80):
            pen = 2 if y == 50 else 0 if x < 40 else 1
            b = sum(((pen >> bit) & 1) << p for bit, p in ((0, 7), (0, 6), (1, 3), (1, 2), (2, 5), (2, 4), (3, 1), (3, 0)))
            scr[(y & 7) * 2048 + (y >> 3) * 80 + x] = b
    scr[2000:2020] = bytes([0, 25, 2, 0] + [0] * 13) + b"LCP"
    open(work + "/blue.scr", "wb").write(scr)
    open(work + "/note.app", "w").write("Notepad\n/usr/bin/desknote\nnotepad\nOffice\n")
    D = "build/desk/"
    rig = deskrig.Desk("look", [(D + "DESKLOOK", "/usr/bin/desklook"), (D + "DESKSAVER", "/usr/bin/desksaver"), (D + "DESKAGAIN", "/usr/bin/deskagain"), (D + "DESKSET", "/usr/bin/desksettings"),
                                (D + "DESKNOTE", "/usr/bin/desknote"), (D + "DESKMINE", "/usr/bin/deskmines"), (D + "DESKOPEN", "/usr/bin/deskopen"), (D + "GIFPIC", "/usr/bin/gifpic"),
                                ("sdk/desk/again.auto", "/usr/share/desk/auto/again"), (work + "/big.gif", "/root/big.gif"), (work + "/small.gif", "/root/small.gif"),
                                (work + "/blue.scr", "/root/blue.scr")],
                       apps=[("sdk/desk/look.app", "look"), (work + "/note.app", "note"), ("sdk/desk/mines.app", "mines")], shots=shots, dirs=["/usr/share/desk/auto"])
    s = rig.s
    check("installed", not rig.failed, rig.failed)
    s.line("echo A letter > /root/a.txt; rm /root/.wallpaper; clear", settle=200)
    rig.startx("1 0 2 1")

    def screen():                       # the 200 lines of 80 bytes
        m = bytes(s.screen_ram()[:0x4000])
        return [m[(y & 7) * 2048 + (y >> 3) * 80:(y & 7) * 2048 + (y >> 3) * 80 + 80] for y in range(200)]

    def free(sc, want, skip=()):        # lines and columns where the desktop itself shows must be want(y) -> 80 bytes: how many bytes are not
        wins = [rig.win(w[1]) for w in rig.windows() if w[0] == 3]
        wrong = n = 0
        px, py = rig.desk("px") // 4, rig.desk("py")
        for y in range(189):
            l = want(y)
            for x in range(80):
                if any(w and w[0] <= x < w[0] + w[2] and w[1] <= y < w[1] + w[3] for w in wins) or (px - 1 <= x <= px + 3 and py - 1 <= y <= py + 10):
                    continue
                n += 1
                wrong += sc[y][x] != l[x]
        return wrong, n

    def idle():
        rig.idle("desklook", "gifpic")

    def msg():
        return rig.label(T, 1)

    check("Screen from the start menu", rig.start(T) and rig.wait(lambda: rig.win(T)), rig.windows)
    idle()
    rig.wait(lambda: rig.brim("desklook", "DESKLOOK"), 60, 1)
    black = bytes([0xF0]) * 80
    check("one colour at first", free(screen(), lambda y: black)[0] == 0, lambda: free(screen(), lambda y: black))

    # ---- a pattern
    rig.push(T, "Pattern: none")
    idle()
    s.frames(100)
    dots = lambda y: bytes([0xFF & 0x88 | 0xF0 & 0x77, 0xF0] * 40) if y % 8 == 0 else bytes([0xF0, 0xF8] * 40) if y % 8 == 4 else black
    r = free(screen(), dots)
    check("a pattern behind the windows: dots", r[0] == 0 and r[1] > 9000, lambda: (r, [l[:8].hex() for l in screen()[:9]]))
    rig.shot("dots")
    rig.push(T, "Pattern: Dots")
    idle()
    s.frames(100)
    rig.shot("bricks")
    sc = screen()
    check("the next one: bricks", sc[0][70:74] == b"\xff\xff\xff\xff" and sc[1][72:76] == b"\xf8\xf0\xf0\xf0", lambda: [l[68:80].hex() for l in sc[:9]])
    # a window that moves shows it again
    x, y = rig.win(T)[:2]
    c = rig.col()
    rig.point((x + 6) * c, y + 4)
    rig.button(True)
    rig.point((x + 16) * c, y + 54)
    rig.button(False)
    s.frames(150)
    brick = lambda y: (b"\xff" * 80 if y % 8 == 0 else bytes([0xF8, 0xF0, 0xF0, 0xF0] * 20) if y % 16 < 8 else bytes([0xF0, 0xF0, 0xF8, 0xF0] * 20))
    r = free(screen(), brick)
    check("a window moved: where it was there are bricks", rig.win(T)[:2] != (x, y) and r[0] == 0, lambda: (r, rig.win(T)))
    left = rig.margin("desklook", "DESKLOOK", 41)
    print("      (its stack: %d bytes untouched)" % left)

    # ---- pictures
    def choose(name):
        rig.push(T, "A picture ...")
        rig.wait(lambda: any(w[1] == "Open" for w in rig.windows()), 80)
        rig.dialog(name)
        rig.wait(lambda: msg() != "A moment ...", 200)
        idle()
        s.frames(150)
    choose("big.gif")
    byte = [0x00, 0xF0, 0x0F, 0xFF]
    sc = screen()                       # (gifpic gives each colour the pens of its light: white and black are pens 0 and 1)
    r = free(sc, lambda y: bytes(byte[(x // 20 + y // 48) % 4] if (x // 20 + y // 48) % 4 < 2 else sc[y][x] for x in range(80)))
    rig.shot("gif")
    check("a GIF", msg() == "It is behind the windows" and r[0] == 0, lambda: (msg(), r))
    choose("small.gif")
    rig.shot("small")
    def diag(y):
        l = bytearray(black * 1)
        k = y % 20
        for x in range(k // 4, 80, 8):
            l[x] = 0xF0 & ~(0x88 >> (k % 4))
        return bytes(l)
    r = free(screen(), diag)
    check("a small one, again and again", r[0] == 0, lambda: (r, [l[:8].hex() for l in screen()[:9]]))
    choose("blue.scr")
    sc = screen()
    rig.shot("scr")
    r = free(sc, lambda y: black if y == 45 else b"\x00" * 40 + b"\xff" * 40)
    check("a CPC screen in Mode 0, its colours in the desktop's four", r[0] == 0, lambda: (r, [l[:3].hex() + l[60:63].hex() for l in sc[40:50]]))
    # the other modes: Mode 0 shows the middle of it, Mode 2 one colour
    left = rig.margin("desklook", "DESKLOOK", 41)
    print("      (its stack: %d bytes untouched)" % left)
    check("room on its stack", left > 200, left)
    rig.push(T, "One colour")
    idle()
    s.frames(100)
    check("one colour again", free(screen(), lambda y: black)[0] == 0 and msg() == "Its colour: in Settings", lambda: (free(screen(), lambda y: black), msg()))
    rig.push(T, "Pattern: none")
    idle()

    # ---- the saver
    rig.push(T, "Screen saver: Stars")
    idle()
    rig.push(T, "Screen saver: Pipes")
    idle()
    for k in ("Never",):
        rig.push(T, k)
        idle()
    t = rig.shell("clear; cat /root/.deskrc")
    check("~/.deskrc has the words, and the others stayed", all(any(l.strip() == w for l in t) for w in ("saver 1", "saving 2", "wall 2", "mode 1 0 2 1")), t)
    s.fkey(1)
    s.frames(100)
    before = screen()
    running = lambda: bool(rig.running("desksave"))
    s.frames(50 * 50)
    check("nothing yet after 50 seconds", not running())
    ok = rig.wait(running, 100, 50)
    check("after a minute or two without a key: the saver", ok)
    s.frames(300)
    sc = screen()
    rig.shot("clock")
    check("   the screen is its own", sum(a != b for l, m in zip(sc, before) for a, b in zip(l, m)) > 6000 and sum(v != 0 for l in sc for v in l) > 300)
    s.cpc.key_down(" ")                 # (the keyboard itself: a letter of s.type has no key that goes down)
    s.frames(10)
    s.cpc.key_up(" ")
    rig.wait(lambda: not running(), 60)
    s.frames(200)
    after = screen()
    n = sum(a != b for y in range(189) for a, b in zip(after[y], before[y]))
    check("a key: the desktop as it was", not running() and n < 80, n)
    rig.shot("after")
    rig.push(T, "Show it")
    check("Show it", rig.wait(running, 60))
    s.frames(200)
    rig.mouse(20, 20)
    check("   the mouse ends it", rig.wait(lambda: not running(), 60))
    s.frames(200)
    rig.push(T, "After 1 minute")
    idle()

    # ---- again
    rig.push(T, "Open all again at start: no")
    rig.wait(lambda: rig.running("deskagai"), 80)
    idle()
    rig.close(T)
    rig.start("Notepad")
    rig.wait(lambda: rig.win("Notepad"), 200)
    rig.idle("desknote")
    rig.menu("Notepad", 0, 1)
    if check("Notepad's dialog", rig.wait(lambda: any(w[1] == "Open" for w in rig.windows()), 80), rig.windows):
        rig.dialog("a.txt")
    rig.wait(lambda: any(w[1].startswith("Notepad - a.txt") for w in rig.windows()), 80)
    rig.start("Mines")
    rig.wait(lambda: rig.win("Mines"), 200)
    s.frames(50 * 35)
    t = rig.shell("clear; cat /root/.reopen; cat /tmp/.session")
    check("~/.reopen has the two, one with its file", any(l.strip() == "/usr/bin/desknote /root/a.txt" for l in t) and any(l.strip() == "/usr/bin/deskmines" for l in t), t)
    s.fkey(1)
    s.frames(100)
    # the desktop ends and starts anew
    c = rig.col()
    rig.click(3 * c, 194, 60)
    e = s.cpc.read_ram(rig.data("desk") + rig.dsyms["g_win"] + 512 * rig.desk("g_menu"), 512)
    try:
        rig.click((e[10] + 6) * c, e[12] + 2 + 10 * len(rig.apps) + 5, 100)
    except TypeError:                   # (it was gone before the button was up)
        rig.mouse(0, 0, 0)
    s.fkey(1)
    check("the desktop ends", rig.wait(lambda: not rig.running("desk") and not rig.running("deskagai"), 60), lambda: [l for l in s.screen() if l.strip()])
    s.frames(100)
    s.line("startx", settle=0)
    for _ in range(160):
        s.frames(25)
        if s.cpc.mode == 1 and rig.data("desk"):
            break
    s.frames(300)
    ok = rig.wait(lambda: rig.win("Mines") and any(w[1].startswith("Notepad - a.txt") for w in rig.windows()), 200)
    check("and anew: both are there, the letter in Notepad", ok, rig.windows)
    rig.idle("desknote")
    check("   the letter itself", any(b"A letter" in l for l in rig.grid("Notepad - a.txt")), lambda: rig.grid("Notepad - a.txt"))
    rig.shot("again")
    check("   the bricks or dots stayed too", sum(v != 0xF0 for v in screen()[4]) > 10)
    print("look: " + ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
