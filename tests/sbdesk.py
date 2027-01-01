#!/usr/bin/env python3
"""Test SuperBASIC on the desktop: desksb, its editor (sdk/desk/sbedit.cpp), with sb behind it.

    python3 tests/sbdesk.py [SHOTS]     (or: make test-sbdesk)

The desktop is started on the first console and the editor from its start menu, as a person starts
it, with a program that has a mistake in it. (Started from the second console the editor's memory
lay elsewhere, and the test passed where a person's Check said "sb does not start": plan item 183.)
What the window shows is read back glyph by glyph, as tests/desk.py does:
  - the program's lines in the grid;
  - CTRL+K: sb -c finds the mistake, the status says it, the cursor goes to its line;
  - TAB: several words fit (they are shown), then one (it is completed); a name of the program's;
  - CTRL+W: how the word at the cursor is written;
  - CTRL+A: the help's book (sbhelp, plan item 165), started by the desktop at that word's page:
    a search by name as letters are typed, RETURN and a click follow a link, left goes back, a
    search through the text of every page, ESC closes it;
  - CTRL+K with the help's window open and the editor in front (plan item 183), and again after:
    in order; CTRL+R: the program runs in a Terminal window, which stays until a key; nothing of a
    check or a run is left in the system's table; the Terminal's window closed by its box while sb
    waits: sb is hung up with it;
  - the start menu starts a second editor (the desktop and the program it starts have 127 pages
    between them at most: with 54 pages desksb did not open, plan item 161).

It wants the 1MB emulator: CPCEMU_DIR=build/cpcemu1m. SHOTS: a prefix for pictures of the screen.
"""
import os, re, shutil, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, "build", "sbdesk")
bad = 0
PROG = "for i = 1 to 3\n  prnt i\nnext\n"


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
    from cpctest import K_RIGHT, K_DOWN, K_CLR
    import cc as cctest
    os.makedirs(BUILD, exist_ok=True)
    shots = sys.argv[1] if len(sys.argv) > 1 else None
    src = {"DESKMOD": "desk/kmod.bin", "DESK": "desk/DESK", "STARTX": "desk/STARTX", "DESKTERM": "desk/DESKTERM",
           "DESKSB": "desk/DESKSB", "SB": "sb/SB", "SBHELP": "desk/SBHELP", "HELP.HLP": "sb/HELP.HLP"}
    desk1 = ("DESK.1",) if os.path.exists(os.path.join(ROOT, "build", "desk", "DESK.1")) else ()   # (desk in two
    for f in desk1:                                                                               # files: item 175)
        src[f] = "desk/DESK.1"
    for name, path in src.items():
        shutil.copy(os.path.join(ROOT, "build", path), os.path.join(BUILD, name))
    shutil.copy(os.path.join(ROOT, "build", "sb", "help.txt"), os.path.join(BUILD, "HELP.TXT"))
    # (the menu's entry with the test's program: the editor is started as a person starts it, by
    # the desktop, and lies where it lies then: plan item 183)
    app = open(os.path.join(ROOT, "sdk", "desk", "sbedit.app"), "rb").read()
    assert b"/usr/bin/desksb\n" in app
    app = app.replace(b"/usr/bin/desksb\n", b"/usr/bin/desksb /root/t.sb\n")
    open(os.path.join(BUILD, "SB.APP"), "wb").write(app + b"\x1a" * (-len(app) % 128))
    open(os.path.join(BUILD, "T.SB"), "wb").write(PROG.encode() + b"\x1a" * (-len(PROG) % 128))
    dsk = os.path.join(BUILD, "sbdesk.dsk")
    dsk2 = os.path.join(BUILD, "sbdesk2.dsk")
    dsk3 = os.path.join(BUILD, "sbdesk3.dsk")       # (the help and its book: the second disc is full)
    shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
    cpctest.disc_remove(dsk, "FM", "NEOFETCH", "SERVICE", "CPK", "MORE")
    dsk4 = os.path.join(BUILD, "sbdesk4.dsk")       # (the compiler: plan item 240)
    shutil.copy(os.path.join(ROOT, "build", "sb", "SBC"), os.path.join(BUILD, "SBC"))
    shutil.copy(os.path.join(ROOT, "build", "sb", "sbrt"), os.path.join(BUILD, "SBRT"))
    for d in (dsk2, dsk3, dsk4):
        if os.path.exists(d):
            os.remove(d)
        subprocess.run(["iDSK", os.path.basename(d), "-n"], cwd=BUILD, check=True, stdout=subprocess.DEVNULL,
                       stderr=subprocess.DEVNULL)
    for disc, files in ((dsk, ("DESKMOD", "DESK", "STARTX", "DESKTERM")),
                        (dsk2, ("DESKSB", "SB", "HELP.TXT", "T.SB", "SB.APP") + desk1),
                        (dsk3, ("SBHELP", "HELP.HLP")), (dsk4, ("SBC", "SBRT"))):
        for f in files:
            subprocess.run(["iDSK", os.path.basename(disc), "-i", f, "-t", "0" if f in ("HELP.TXT", "T.SB", "SB.APP", "HELP.HLP") else "2"],
                           cwd=BUILD, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        if cpctest.disc_free(disc)[0] < 0:
            sys.exit("FAIL: the test disc %s is full" % disc)
    s = cctest.login(dsk)
    until = cctest.until
    failed = []
    for i, c in enumerate(["mkdir /usr/lib; mkdir /usr/share", "mkdir /usr/share/desk; mkdir /usr/share/sb",
                           "mkdir /usr/lib/desk; mkdir /usr/share/desk/apps",
                           "cp /media/fd0/deskmod /usr/lib/desk/kmod.bin",
                           "cp /media/fd0/desk /usr/bin/desk", "cp /media/fd0/startx /usr/bin/startx",
                           "cp /media/fd0/deskterm /usr/bin/deskterm",
                           "chmod 755 /usr/bin/desk /usr/bin/startx /usr/bin/deskterm",
                           "disc2"] + ["cp /media/fd0/desk.1 /usr/bin/desk.1; chmod 755 /usr/bin/desk.1" for _ in desk1] + [
                           "cp /media/fd0/desksb /usr/bin/desksb", "cp /media/fd0/sb /usr/bin/sb",
                           "chmod 755 /usr/bin/desksb /usr/bin/sb",
                           "cp /media/fd0/help.txt /usr/share/sb/help.txt", "cp /media/fd0/t.sb /root/t.sb",
                           "cp /media/fd0/sb.app /usr/share/desk/apps/superbasic",
                           "disc3",
                           "cp /media/fd0/sbhelp /usr/bin/sbhelp; chmod 755 /usr/bin/sbhelp",
                           "cp /media/fd0/help.hlp /usr/share/sb/help.hlp", "disc4",
                           "cp /media/fd0/sbc /usr/bin/sbc; chmod 755 /usr/bin/sbc", "cp /media/fd0/sbrt /usr/share/sb/sbrt"]):
        if c in ("disc2", "disc3", "disc4"):
            cctest.swap(s, dsk2 if c == "disc2" else dsk3 if c == "disc3" else dsk4)
            continue
        r = until(s, c, "i%d" % i, 6000)        # (the book is 57K from a disc: a minute)
        if not r and i >= 3:
            failed.append(c)
    check("installed: the desktop, Terminal, desksb, sb, its help and the help's book", not failed, lambda: (failed, s.text()))
    mk = open(os.path.join(ROOT, "Makefile")).read()
    pages = {m.group(1): int(m.group(2)) for m in re.finditer(r"lcc\.py sdk/desk/(\w+)\.cpp .*--pages (\d+)", mk)}
    # (started by another program, not by the desktop: with that one's pages)
    helper = {"gifpic": "web", "xlsx": "calc", "unzip": "zipwin", "epub": "bookwin"}
    over = sorted(n for n, v in pages.items() if n != "desk" and v + pages[helper.get(n, "desk")] > 127)
    check("every program of the desktop has pages the desktop can start it with (127 with its own %d)"
          % pages["desk"], "sbedit" in pages and not over, lambda: over)
    check("desk -k loads the module", until(s, "desk -k", "k2"), s.text)
    s.line("startx", settle=0)
    for _ in range(60):
        s.frames(25)
        if s.cpc.mode == 1:
            break
    s.frames(150)
    check("startx: Mode 1", s.cpc.mode == 1, s.text)
    def at(x, y):
        return (y >> 3) * 80 + (y & 7) * 0x800 + x

    nums = [int(v) for v in re.findall(r"\d+", open(os.path.join(ROOT, "build", "desk", "font4.h")).read().split("{", 1)[1])]
    font, font8 = {}, {}
    for c in range(95):
        font.setdefault(tuple(nums[c * 8 + r] & 7 for r in range(1, 8)), chr(32 + c))
        font8.setdefault(tuple(nums[c * 8 + r] & 7 for r in range(8)), chr(32 + c))

    def grid_text(xb, y, cols):         # a grid's row: glyphs of rows 1-7 of the font, a pixel to the right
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

    def shot(name):
        if shots:
            s.cpc.screenshot("%s.%s.png" % (shots, name), scale=2, aspect=True)

    # the editor's window is at (4, 4): its grid at line 4 + 19 + 14, a column in; the status and the
    # two lines under it at 14 + 17 * 7 + 2 and + 12 of the window
    GX, GY = 5, 4 + 19 + 14
    ST = 4 + 19 + 14 + 17 * 7 + 2
    row = lambda r: grid_text(GX, GY + 7 * r, 40).rstrip()
    status = lambda: line_text(GX, ST, 32).rstrip()
    hint = lambda k: grid_text(GX, ST + 10 + 7 * (k - 1), 56).rstrip()     # (a grid of two rows under it)

    def wait(test, n=60):
        for _ in range(n):
            if test():
                return True
            s.frames(25)
        return test()

    # the mouse, as tests/desk.py moves it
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

    def point(x, y):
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

    def click(x, y):
        point(x, y)
        mouse(0, 0, 1)
        s.frames(10)
        mouse(0, 0, 0)
        s.frames(40)


    def procs():                        # the system's table: (name, state) of each process
        out = []
        for k in range(24):
            e = s.cpc.read_ram(sym["PROCTAB"] + 64 * k, 64)
            if e[0]:
                out.append((e[52:60].split(b"\0")[0].decode("latin1"), e[0]))
        return out

    def left(*names):                   # none of these programs is in the table, running or ended
        for _ in range(40):
            if not [n for n, st in procs() if n in names]:
                return True
            s.frames(25)
        return False

    # the start menu, with the mouse: its two lines are SuperBASIC and Leave
    s.frames(150)
    click(8, 195)
    click(12, 189 - 24 + 2 + 4)
    point(300, 30)                      # (the pointer where no check reads)
    shot("editor")
    # (the cursor's cell is inverse and reads as ?: the first of the text)
    check("desksb t.sb: the program is in its grid", wait(lambda: row(0)[1:] == "or i = 1 to 3")
          and row(1) == "  prnt i" and row(2) == "next", lambda: [row(r) for r in range(4)] + [status()])
    check("and the keys are named under it", wait(lambda: hint(1).startswith("TAB completes a word")
          and hint(2).endswith("CTRL+S saves")), lambda: (hint(1), hint(2)))
    s.ctrl("k")
    check("CTRL+K: sb -c finds the mistake, and the status says where",
          wait(lambda: status() == "A mistake" and hint(1) == "Syntax error in line 2"), lambda: (status(), hint(1)))
    check("the cursor is on that line", row(0) == "for i = 1 to 3" and row(1)[1:] == " prnt i",
          lambda: [row(r) for r in range(3)])
    for _ in range(4):                  # after "pr": "nt" out (a key at a time, as a person types:
        s.press(K_RIGHT)                # the desktop takes one event's keys while it draws the last)
        s.frames(25)
    for _ in range(2):
        s.press(K_CLR)
        s.frames(25)
    s.press(9)                          # TAB: preshift, print, proc
    check("TAB with several words that fit: they are shown", wait(lambda: hint(1) == "preshift  print  proc")
          and row(1).rstrip() in ("  pr i", "  pr?i"), lambda: (hint(1), row(1)))
    s.type("i")
    s.press(9)
    check("TAB with one: the word is completed", wait(lambda: row(1)[:7] == "  print"), lambda: (row(1), hint(1)))
    s.ctrl("w")
    check("CTRL+W: how the word at the cursor is written, and what it does",
          wait(lambda: hint(1) == "print [item] [; item] ... [;]" and hint(2).startswith("Prints numbers and strings")),
          lambda: (hint(1), hint(2)))
    s.press(K_DOWN)                     # a line of its own, with a name; then the name completed
    s.press(K_DOWN)
    s.frames(20)
    s.type("total = 7\nprint to")
    s.press(9)
    check("TAB: a name the program has", wait(lambda: row(4)[:11] == "print total"), lambda: [row(r) for r in range(5)])
    # the help's book: sbhelp at (16, 40), its grid a column in at line 40 + 10 + 14; a heading, a
    # link and the way a word is written have colours of their own (any_text reads those too)
    HX, HY = 17, 64

    def any_text(xb, y, cols):          # a row of cells of any pens: what is not the cell's ground
        ram = s.screen_ram()
        out = ""
        for c in range(cols):
            pens = [[((ram[at(xb + c, y + r)] >> (7 - p)) & 1) | (((ram[at(xb + c, y + r)] >> (3 - p)) & 1) << 1)
                     for p in range(4)] for r in range(7)]
            flat = [v for line in pens for v in line]
            ground = max(set(flat), key=flat.count)
            rows = tuple(sum((line[p] != ground) << (3 - p) for p in (1, 2, 3)) for line in pens)
            out += font.get(rows) or font6.get(rows[:6], "?")       # (a link's last line is its underline)
        return out

    font6 = {}
    for c in range(95):
        font6.setdefault(tuple(nums[c * 8 + r] & 7 for r in range(1, 7)), chr(32 + c))
    hrow = lambda r: any_text(HX, HY + 7 * r, 56)[1:].rstrip()
    hrows = lambda: [hrow(r) for r in range(16)]
    for _ in range(6):                  # the cursor from the end of "print total" to its first word
        s.press(cpctest.K_LEFT)
        s.frames(15)
    point(300, 30)                      # (the pointer where no check reads)
    s.ctrl("a")
    check("CTRL+A: the help's book, at the page of the word at the cursor: how it is written, what it does",
          wait(lambda: hrow(0) == "print" and hrow(1) == "print [item] [; item] ... [;]"
               and hrow(3) == "Prints numbers and strings; ; keeps the line.", 120), hrows)
    shot("help")
    check("its example, with its Copy button", wait(lambda: hrow(10).split() == ["For", "example:", "Copy"] and hrow(11) == 'a = 7 : n$ = "ANNA"'
          and hrow(12) == 'print "Hello "; n$; ", you have "; a'), hrows)
    s.type(" ")
    check("SPACE turns the page: links to the words that go with it, to its category, to the contents",
          wait(lambda: "See also: locate pen paper str$ hex$ cls" in hrows() and "In Text" in hrows()
               and "Contents   Index" in hrows()), hrows)
    s.type("spr")
    check("typed: the names that have it, each with what it is",
          wait(lambda: hrow(0) == "Look for: spr" and [r.split("  ")[0] for r in hrows()[2:7]]
               == ["Pictures and sprites", "sprite", "spriteoff", "Sprites", "sprites"]
               and hrow(4).endswith("Sprite n is no longer drawn.") and hrow(8) == "Look in the text of every page"), hrows)
    shot("find")
    s.press(13)
    check("RETURN follows the link that is marked: a page about a subject",
          wait(lambda: hrow(0) == "Pictures and sprites" and hrow(1).startswith("How a picture is written")), hrows)
    s.press(cpctest.K_LEFT)
    check("the left cursor key goes back: the list again", wait(lambda: hrow(0) == "Look for: spr"), hrows)
    click((HX + 1 + 3) * 4, HY + 7 * 3 + 3)         # the second name of the list: sprite
    point(300, 30)
    check("a click on a link: that word's page", wait(lambda: hrow(0) == "sprite"
          and hrow(1) == "sprite n, picture, x, y"), hrows)
    click((16 + 1 + 12) * 4, 40 + 10 + 5)           # Contents
    point(300, 30)
    check("Contents: the subjects, and the words by what they are for",
          wait(lambda: hrow(0) == "SuperBASIC help" and any(r.startswith("Getting started") for r in hrows())), hrows)
    wide = hrows()                      # (its first paragraph as the book has it, in 54 columns)
    # the help's window the whole desktop (plan items 172, 178): 20 rows of the page, not 16
    click((16 + 61 - 12) * 4 + 2, 45)
    point(318, 196)
    big = lambda r: any_text(1, 24 + 7 * r, 56)[1:].rstrip()
    check("the help's window on the whole desktop: the page from its top, in 20 rows",
          wait(lambda: big(0) == "SuperBASIC help" and any(big(r) for r in range(16, 20))), lambda: [big(r) for r in range(20)])
    shot("helpbig")
    click((80 - 12) * 4 + 2, 5)
    point(300, 30)
    check("the box again: its own size, the page in it", wait(lambda: hrow(0) == "SuperBASIC help"
          and any(r.startswith("Getting started") for r in hrows())), hrows)
    s.type("wall")
    check("a text that is in no name: the list says so, and offers the text of every page",
          wait(lambda: hrow(0) == "Look for: wall" and hrow(2).startswith("No word and no page")
               and hrow(4) == "Look in the text of every page"), hrows)
    s.press(13)
    for waited in range(240):
        s.frames(5)
        if hrow(0).startswith("In the text"):
            break
    print("      (the text of every page looked through in %.1f s)" % ((waited + 1) * 0.1))
    found = lambda: [r.split("  ")[0] for r in hrows()[2:8] if r]
    check("RETURN on it: the pages whose text has it", wait(lambda: hrow(0) == "In the text of every page: wall"
          and found() == ["mapget", "Pictures and sprites", "pixels"]), hrows)
    shot("text")
    # The help's window open and the editor in front, as a person has it: Check still starts sb.
    # (The user, 2026-12-22: "sb does not start (/usr/bin/sb)". The editor and the desktop are
    # all the memory there is, and what the editor started had to lie beside the editor.)
    click(8 * 4 + 2, 8)                 # the editor's title: its window in front
    point(300, 196)
    s.ctrl("k")
    check("the help's window open, the editor in front: CTRL+K checks the program",
          wait(lambda: status() == "Checked" and hint(1).startswith("t.sb: in order, 5 lines"), 120),
          lambda: (status(), hint(1), hint(2)))
    shot("both")
    names = lambda: [n for n, st in procs()]
    check("and nothing of the check is left in the system's table: the login's shell alone, no sb",
          wait(lambda: names().count("sh") == 1 and "sb" not in names()), procs)
    click(70 * 4 + 2, 100)              # the help's window again (what the editor's leaves of it)
    point(300, 30)
    # The help's window let go at the left side of the screen: half of it, 40 columns, as a desktop
    # in Mode 0 gives it (plan item 174). The page is folded again for the columns there are: the
    # same words, in more and shorter lines; the buttons are closer, Contents at column 8.
    def held():
        return s.cpc.read_ram(data[0] + syms["g_mb"], 1)[0] & 1

    point((16 + 10) * 4, 44)            # its title
    mouse(0, 0, 1)
    for _ in range(25):                 # (the button down, and desk knows: an event at the end of one
        s.frames(2)                     # of its turns wakes nothing: again)
        if held():
            break
        s.cpc.write_ram(sym["MOUSE_EVT"], b"\x01")
    point(1, 90)
    mouse(0, 0, 0)
    s.frames(150)
    click((8 + 3) * 4, 10 + 5)          # Contents
    point(300, 196)
    nrow = lambda r: any_text(1, 24 + 7 * r, 35)[1:].rstrip()

    def para(rows):                     # the first paragraph of the page: its lines, from the third row
        out = []
        for r in rows[2:]:
            if not r:
                break
            out.append(r)
        return out
    narrow = lambda: [nrow(r) for r in range(20)]
    check("the help's window as the left half of the screen: its page folded again for 33 columns, the same words",
          wait(lambda: nrow(0) == "SuperBASIC help" and " ".join(para(narrow())) == " ".join(para(wide))
               and len(para(narrow())) > len(para(wide)) and max(len(r) for r in narrow()) <= 33),
          lambda: (para(wide), narrow()[:10]))
    shot("half")
    s.press(27)
    check("ESC closes the help: the editor again", wait(lambda: row(0) == "for i = 1 to 3") and left("sbhelp"),
          lambda: ([row(r) for r in range(3)], procs()))
    s.ctrl("k")
    check("CTRL+K: in order now (saved first)", wait(lambda: status() == "Checked"
          and hint(1).startswith("t.sb: in order, 5 lines")), lambda: (status(), hint(1)))
    click(80, 18)                       # Run, Compile (plan item 240)
    click(80, 48)
    point(300, 30)
    check("Run, Compile: sbc makes the program t of it, and the status says so",
          wait(lambda: status() == "Compiled" and re.match(r"t: \d+ bytes of machine code, 5 lines, a file of 4\dK", hint(1)), 200)
          and left("sbc", "sleep", "sh2"), lambda: (status(), hint(1), procs()))
    s.ctrl("r")
    # Terminal's window is at (0, 0): its rows from line 10
    trow = lambda r: grid_text(0, 10 + 7 * r, 60).rstrip()
    check("CTRL+R: the program runs in a Terminal window, which waits for a key",
          wait(lambda: any("press a key" in trow(r) for r in range(8)), 120)
          and [trow(r) for r in range(4)] == ["1", "2", "3", "7"], lambda: [trow(r) for r in range(8)])
    shot("run")
    s.press(32)
    check("a key: the window closes, the editor is there again", wait(lambda: row(0) == "for i = 1 to 3"
          and status() == "Runs in a Terminal window"), lambda: (row(0), status()))
    check("and nothing of the run is left in the system's table: no Terminal, no sb", left("deskterm", "sb"), procs)
    s.ctrl("r")                         # once more, and the window closed by its box while sb waits
    ran = wait(lambda: any("press a key" in trow(r) for r in range(8)), 120) and "sb" in [n for n, st in procs()]
    click((80 - 3) * 4 + 2, 4)
    point(300, 30)
    check("CTRL+R again, the Terminal's window closed by its box: sb is hung up with it",
          ran and wait(lambda: row(0) == "for i = 1 to 3") and left("deskterm", "sb"), lambda: (ran, row(0), procs()))
    # A program that draws has the whole screen (plan item 195): the desktop gives it its own and
    # has it back at the program's end. The editor knows such a program by its words, which it
    # holds as numbers (draws() in sdk/desk/sbedit.cpp): made here again from the words.
    def number(w):                      # (the sum of its letters, each time 33 times the sum so far, in 16 bits)
        h = 0
        for c in w:
            h = (h * 33 + ord(c)) & 0xFFFF
        return h - 65536 if h > 32767 else h
    ed = open(os.path.join(ROOT, "sdk", "desk", "sbedit.cpp"), encoding="utf-8").read().split("int draws()", 1)[1]
    ed = ed.split("\n}\n", 1)[0]
    draw = "mode plot line fill blit blitx blitm sprites tile drawmap scroll preshift".split()
    sums = [int(v) for v in re.findall(r"h == (-?\d+)", ed)]
    missing = sorted(sums) != sorted(number(w) for w in draw + ["rem"])
    missing = [missing] if missing else []
    missing += [w for w in draw + ["rem"] if not re.search(r"n [!=]= %d\b[^\n]*\n?[^\n]*c != '%s'" % (len(w), w[0]), ed)]
    sb = open(os.path.join(ROOT, "sdk", "sb", "sbgfx.h"), encoding="utf-8").read().split("void gstmt(", 1)[1]
    early = set(re.findall(r"K_([A-Z]+)", sb.split("!gready()", 1)[0]))        # (the words that take no screen)
    names = re.findall(r'"([a-z$]+)"', open(os.path.join(ROOT, "sdk", "sb", "sb.cpp"), encoding="utf-8").read()
                       .split("const char *g_kw[", 1)[1].split("};", 1)[0])
    takes = ["mode"] + [w for w in names[names.index("plot"):names.index("preshift") + 1] if w.upper() not in early]
    check("the editor's numbers are those of the %d words with which sb takes the screen" % len(draw),
          not missing and sorted(takes) == sorted(draw), lambda: (missing, takes))
    for _ in range(8):                  # (the cursor is in the last line, before total: to its end)
        s.press(K_RIGHT)
        s.frames(8)
    s.type('\nrem mode 2\nprint "plot"')
    s.frames(50)
    s.ctrl("r")
    check("a drawing word in a remark and in a string: the program runs in a Terminal window as before",
          wait(lambda: any("press a key" in trow(r) for r in range(8)), 120) and s.cpc.mode == 1
          and [trow(r) for r in range(5)] == ["1", "2", "3", "7", "plot"], lambda: [trow(r) for r in range(8)])
    s.press(32)
    wait(lambda: row(0) == "for i = 1 to 3")
    left("deskterm", "sb")
    s.type('\nmode 0\nfill 0, 0, 160, 100, 3')
    s.frames(50)
    s.ctrl("r")
    drawn = lambda: (s.cpc.mode == 0 and s.screen_ram()[at(40, 50)] == 0xCC and s.screen_ram()[at(70, 99)] == 0xCC
                     and s.screen_ram()[at(40, 150)] == 0)
    names = lambda: [n for n, st in procs()]
    check("mode and fill: CTRL+R gives the program the whole screen, in Mode 0 with what it drew",
          wait(drawn, 160) and "sb" in names() and "deskterm" not in names(), lambda: (s.cpc.mode, procs()))
    shot("whole")
    s.frames(100)
    check("the picture stays when the program has ended", drawn() and "sb" in names(), lambda: (s.cpc.mode, procs()))
    s.press(32)
    check("one key: the desktop is back in its mode, the editor with the program",
          wait(lambda: s.cpc.mode == 1 and row(0) == "for i = 1 to 3" and row(7) == "mode 0", 160) and left("sb"),
          lambda: (s.cpc.mode, [row(r) for r in range(9)], procs()))
    s.type('\nz = 0 : print 1 / z')
    s.frames(50)
    s.ctrl("r")
    check("a mistake while it runs: the picture goes, the console says where, and waits for a key",
          wait(lambda: s.cpc.mode != 0 and "Division by zero in line 10" in s.text() and "press a key" in s.text(), 160),
          lambda: (s.cpc.mode, s.text()))
    s.press(32)
    check("a key: the desktop again", wait(lambda: s.cpc.mode == 1 and row(0) == "for i = 1 to 3", 160) and left("sb"),
          lambda: (s.cpc.mode, procs()))
    for _ in range(19):                 # that line out, a loop without an end in its place
        s.press(127)
        s.frames(8)
    s.type(':again\ngoto again')
    s.frames(50)
    s.ctrl("r")
    looping = wait(drawn, 160) and "sb" in names()
    s.frames(100)
    s.ctrl("c")
    check("a program that does not end: CTRL+C ends it, and the desktop is back with the editor",
          looping and wait(lambda: s.cpc.mode == 1 and row(0) == "for i = 1 to 3", 160) and left("sb")
          and "desk" in names() and "desksb" in names(), lambda: (looping, s.cpc.mode, procs(), s.text()))
    click(8, 195)                       # the start menu again: a second editor
    click(12, 189 - 24 + 2 + 4)
    point(300, 30)
    check("the start menu starts a second one: two editors in the system's table, the program in the new one's window",
          wait(lambda: [n for n, st in procs()].count("desksb") == 2 and row(0)[1:] == "or i = 1 to 3"
               and status()[1:] == "pened" and hint(1).startswith("TAB completes a word")),   # (O reads as 0)
          lambda: ([row(r) for r in range(3)], status(), hint(1), procs()))
    shot("menu")
    print("sbdesk: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
