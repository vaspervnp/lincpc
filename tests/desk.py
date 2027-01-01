#!/usr/bin/env python3
"""Test the desktop (plan item 87, desktop.md): the kernel's desktop module, desk, startx, desk.h.

    python3 tests/desk.py [shot.png]   (or: make test-desk; shot.png: a picture of the desktop)

In the 1MB emulator (build/cpcemu1m: tools/cpcemu576.sh 1m), as root:
  - startx before the module is loaded says so; `desk -k` loads it;
  - startx: Mode 1, the desktop in one colour, the taskbar with its start button;
  - the start menu, read from /usr/share/desk/apps, starts a program (sdk/desk/hello.cpp) that
    opens a window through desk.h: its title bar, its label, its buttons, a button on the taskbar;
    a click on a button reaches the program, which changes its label; OK closes it;
  - pushing the pointer against the right edge scrolls nothing (no larger desktop); four desktops,
    a window minimized and sent to the next one;
  - Terminal: a shell in a grid, `echo` in it, `exit` closes it; its window closed by its box: the
    shell is hung up with it, and the next Terminal runs the line that is typed (plan item 183);
    what the desktop started and has ended is off the system's table;
  - Notepad: typing in its grid, its File menu, Save under a name typed into the desktop's dialog
    (deskopen, plan item 162: Open, the type changed, Save as, Cancel), the name in its title, Quit;
  - Files: the home directory in a grid, the file Notepad saved; a second click on it opens it
    in Notepad;
  - Leave the desktop ends it: Mode 2, the console, the picture's banks free again.
The text of a grid is read back from the screen, glyph by glyph, with the desktop's font.
The pointer is moved by writing what the SYMBiFACE II's mouse gives into the kernel's variables
(mouse_dx, mouse_dy, mouse_btn): the headless emulator has no mouse.
"""
import os, re, shutil, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
BUILD = os.path.join(ROOT, "build", "desk")
bad = 0
PICTURE = None                          # what gifpic must make of the Web test's picture (build)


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
    subprocess.run([py, "tools/mkblob.py", "sdk/desk/pic.asm", "build/desk/pic.h", "pic", "gaps"], cwd=ROOT,
                   check=True, stdout=subprocess.DEVNULL)
    subprocess.run([py, "tools/mkfont4.py", "build/desk/font4.h"], cwd=ROOT, check=True,
                   stdout=subprocess.DEVNULL)
    subprocess.run([py, "tools/mkfont8.py", "build/desk/font8.h"], cwd=ROOT, check=True,
                   stdout=subprocess.DEVNULL)
    for cmd in ("mkfont4.py build/desk/chartfont.h chart", "mkblob.py sdk/desk/paint.asm build/desk/pixr.h paint gaps -DPIXONLY=1"):
        subprocess.run([py] + ("tools/" + cmd).split(), cwd=ROOT, check=True, stdout=subprocess.DEVNULL)     # (Spreadsheet's charts)
    subprocess.run([py, "tools/mkicons.py", "build/desk/icons.h"], cwd=ROOT, check=True,
                   stdout=subprocess.DEVNULL)
    for src, out, pages in (("sdk/desk/desk.cpp", "DESK", "86"), ("sdk/desk/startx.cpp", "STARTX", "4"),
                            ("sdk/desk/hello.cpp", "DESKHI", "8"), ("sdk/desk/about.cpp", "DESKABT", "10"),
                            ("sdk/desk/settings.cpp", "DESKSET", "10"), ("sdk/desk/tasks.cpp", "DESKTSK", "10"),
                            ("sdk/desk/term.cpp", "DESKTERM", "16"), ("sdk/desk/notepad.cpp", "DESKNOTE", "29"),
                            ("sdk/desk/files.cpp", "DESKFILE", "17"), ("sdk/desk/filedlg.cpp", "DESKOPEN", "16"), ("sdk/desk/markdown.cpp", "DESKMD", "29"),
                            ("sdk/desk/calc.cpp", "DESKCALC", "41"), ("sdk/desk/xlsx.cpp", "XLSX", "44"),
                            ("sdk/desk/docedit.cpp", "DESKDOC", "29"), ("sdk/desk/docx.cpp", "DOCX", "40"),
                            ("sdk/desk/mailwin.cpp", "DESKMAIL", "35"), ("sdk/examples/mail.cpp", "MAIL", "80"),
                            ("sdk/desk/web.cpp", "DESKWEB", "32"), ("sdk/desk/snake.cpp", "DESKSNK", "8"),
                            ("sdk/desk/gifpic.cpp", "GIFPIC", "76")):
        subprocess.run([py, "tools/lcc.py", src, "-o", os.path.join(BUILD, out), "-I", "build/desk",
                        "--pages", pages, "--file-max", "65408"] + (["--small"] if out == "DESKCALC" else []), cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
    subprocess.run([py, "tools/lcs.py", "sdk/desk/hellocs.cs", "-o", os.path.join(BUILD, "DESKHICS"), "--pages",
                    "20"], cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
    import xlsx as xltest               # a workbook for Spreadsheet (plan item 96), as Excel writes one
    open(os.path.join(BUILD, "BOOK.XLS"), "wb").write(xltest.book(
        '<row r="1"><c r="A1" t="s"><v>0</v></c><c r="B1" t="s"><v>1</v></c><c r="C1" t="s"><v>2</v></c>'
        '<c r="D1" t="s"><v>3</v></c></row><row r="2"><c r="A2" t="s"><v>4</v></c><c r="B2"><v>1.5</v></c>'
        '<c r="C2"><v>4</v></c><c r="D2"><f>B2*C2</f><v>6</v></c></row><row r="3"><c r="A3" t="s"><v>5</v></c>'
        '<c r="B3"><v>2.25</v></c><c r="C3"><v>2</v></c><c r="D3"><f>B3*C3</f><v>4.5</v></c></row><row r="4">'
        '<c r="A4" t="s"><v>6</v></c><c r="D4"><f>SUM(D2:D3)</f><v>10.5</v></c></row>'
        '<row r="6"><c r="A6" t="s"><v>7</v></c></row>',     # (Greek: plan item 116)
        ["<si><t>%s</t></si>" % w for w in ("Item", "Price", "Qty", "Total", "Apples", "Pears", "Sum", "Ελιές")]))
    import docx as dxtest               # a document for Document (plan item 97), as Word writes one
    open(os.path.join(BUILD, "LETTER.DOC"), "wb").write(dxtest.document(
        dxtest.p(dxtest.r("Letter"), dxtest.ps("Title"))
        + dxtest.p(dxtest.r("Dear ") + dxtest.r("friend", "<w:b/>") + dxtest.r(", hello."))
        + dxtest.p(dxtest.r("one item"), dxtest.li(1))
        + dxtest.p(dxtest.r("Καλημέρα")),          # (Greek: plan item 116)
        styles=dxtest.STYLES, numbering=dxtest.NUMBERING))
    lines = ["rm /usr/bin/deskcalc /usr/bin/xlsx /usr/bin/deskdoc /usr/bin/docx /usr/bin/deskmd",
             "rm /usr/bin/deskhellocs /root/doc.md /root/note.txt /tmp/kmod /tmp/kmodx /tmp/letter.md",
             "rm /usr/bin/deskterm /usr/bin/desknote /usr/bin/desktasks /usr/bin/desksettings /usr/bin/deskabout"]
    # (the RAM file system has 96 files: what the first session used goes first)
    lines += ["echo System >> /usr/share/desk/apps/%s" % f for f in ("about", "settings", "tasks", "terminal")]
    lines += ["echo Accessories >> /usr/share/desk/apps/notepad", "echo Games >> /usr/share/desk/apps/hello"]
    for k, l in enumerate(("Mail", "/usr/bin/deskmail", "mail", "Internet")):
        lines.append("echo %s %s /usr/share/desk/apps/mail" % (l, ">>" if k else ">"))
    for g in range(1, 24):              # 23 games, with Hello and Snake 25: two columns, and scrolling
        for k, l in enumerate(("'Game %02d'" % g, "/usr/bin/deskhi", "play", "Games")):
            lines.append("echo %s %s /usr/share/desk/apps/g%02d" % (l, ">>" if k else ">", g))
    lines += ["mail --setup", "echo 'Meet at one. Γεια σου, ώρα μία.' | mail -s Lunch root"]
    lines += ["rm /usr/bin/deskfiles /root/book.xlsx /usr/share/desk/apps/files /usr/bin/deskhi",
              "rm /root/.deskrc /usr/lib/desk/kmod.bin", "mkdir /root/web",
              "cp /media/fd0/desksnk /usr/bin/desksnake", "chmod 755 /usr/bin/desksnake", "cp /media/fd0/a.htm /root/web/a.html",
              "cp /media/fd0/b.htm /root/web/b.html", "cp /media/fd0/deskweb /usr/bin/deskweb",
              "chmod 755 /usr/bin/deskweb", "cp /media/fd0/pic.gif /root/web/pic.gif",
              "cp /media/fd0/gifpic /usr/bin/gifpic", "chmod 755 /usr/bin/gifpic"]
    for k, l in enumerate(("Web", "'/usr/bin/deskweb /root/web/a.html'", "web", "Internet")):
        lines.append("echo %s %s /usr/share/desk/apps/web" % (l, ">>" if k else ">"))
    lines.append("cp /media/fd0/snake.app /usr/share/desk/apps/snake")
    pages = {"A.HTM": '<html><head><title>Page A</title></head><body><h1>Welcome Καλημέρα</h1>\n<p>This is the first '
             'one. <a href="b.html">Go to B</a> now.</p><ul><li>Ten</li><li>Two &amp; three</li></ul>'
             '<p><img src="pic.gif" alt="A picture"><img src="dot.gif" width="1" height="1"></p></body></html>\n',
             "B.HTM": "<html><head><title>Page B</title></head><body><pre>\n" + "".join(
                 "Line %02d of B%s\n" % (k, "." * 43 + "Z" if k == 1 else "") for k in range(1, 31)) + '</pre><a href="a.html">Back to A</a></body></html>\n'}
    import gif as giftest               # a picture for Web (plan item 169), 160 x 100: a sun over two
    import math                         # lines of hills, light at the top and dark below

    def scene(x, y):
        if (x - 118) ** 2 + (y - 28) ** 2 <= 15 ** 2:
            return 255
        far, near = 60 + 9 * math.sin(x / 19.0), 78 + 7 * math.sin(x / 11.0 + 1.3)
        if y >= near:
            return max(0, 70 - (y - int(near)) * 3)
        if y >= far:
            return 120 - (y - int(far)) * 2
        return 235 - y * 95 // 60
    gpix = [max(0, min(255, int(scene(x, y)))) for y in range(100) for x in range(160)]
    grey = [(i, i, i) for i in range(256)]
    open(os.path.join(BUILD, "PIC.GIF"), "wb").write(giftest.gif(gpix, 160, 100, grey))
    global PICTURE
    PICTURE = giftest.expect(gpix, 160, 100, grey, maxw=224, maxh=133)
    pages["SNAKE.APP"] = open(os.path.join(ROOT, "sdk", "desk", "snake.app")).read()
    pages["GR.MD"] = "Γεια σου κόσμε\n"      # (a line of Greek for Markdown: plan item 116)
    for name, text in pages.items():    # (Web on local pages: the headless emulator has no network)
        b = text.encode()
        open(os.path.join(BUILD, name), "wb").write(b + b"\x1a" * (-len(b) % 128))
    t = ("\n".join(lines) + "\n").encode()     # the second session's start menu (plan item 112), mail
    open(os.path.join(BUILD, "MKAPPS"), "wb").write(t + b"\x1a" * (-len(t) % 128))
    shutil.copy(os.path.join(BUILD, "kmod.bin"), os.path.join(BUILD, "DESKMOD"))
    km = bytearray(open(os.path.join(BUILD, "kmod.bin"), "rb").read())   # one built for another
    km[7 + 2 * (km[5] | km[6] << 8) + 11] ^= 0x5A                       # kernel: its stamp differs
    open(os.path.join(BUILD, "DESKMODX"), "wb").write(km)


def main():
    import cpctest
    import cc as cctest
    os.makedirs(BUILD, exist_ok=True)
    build()
    dsk = os.path.join(BUILD, "desk.dsk")
    shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
    cpctest.disc_remove(dsk, "FM", "NEOFETCH", "SERVICE", "CPK", "MORE")    # (room: DESK is 65K)
    dsk2 = os.path.join(BUILD, "desk2.dsk")     # (the boot disc has no room for them all: a second one,
    dsk3 = os.path.join(BUILD, "desk3.dsk")     #  a third, and a fourth for the second session)
    dsk4 = os.path.join(BUILD, "desk4.dsk")
    dsk5 = os.path.join(BUILD, "desk5.dsk")     # (Spreadsheet's)
    for d in (dsk2, dsk3, dsk4, dsk5):
        if os.path.exists(d):
            os.remove(d)
        subprocess.run(["iDSK", os.path.basename(d), "-n"], cwd=BUILD, check=True, stdout=subprocess.DEVNULL,
                       stderr=subprocess.DEVNULL)
    # (desk is a program in two files once it is over the 65,408 bytes of one: plan item 175)
    DESK1 = ("DESK.1",) if os.path.exists(os.path.join(BUILD, "DESK.1")) else ()
    for disc, files in ((dsk, ("DESKMOD", "DESK", "STARTX", "DESKHI", "DESKABT", "DESKSET")),    # (the boot disc: full)
                        (dsk4, ("DESKWEB", "A.HTM", "B.HTM", "DESKSNK", "SNAKE.APP", "GIFPIC", "PIC.GIF")),
                        (dsk2, ("DESKNOTE", "DESKFILE", "DESKOPEN", "DESKHICS", "DESKMODX", "DESKMD", "DESKTSK") + DESK1),
                        (dsk5, ("DESKCALC", "XLSX", "BOOK.XLS")),
                        (dsk3, ("DESKDOC", "DOCX", "LETTER.DOC", "DESKMAIL", "MAIL", "MKAPPS", "DESKTERM", "GR.MD"))):
        for f in files:                 # (iDSK with cwd set: it mangles long paths)
            subprocess.run(["iDSK", os.path.basename(disc), "-i", f, "-t", "2"], cwd=BUILD, check=True,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        if cpctest.disc_free(disc)[0] < 0:
            sys.exit("FAIL: the test disc %s is full" % disc)
    s = cctest.login(dsk)
    until = cctest.until
    sym = s.sym
    ok = True
    for i, c in enumerate(["mkdir /usr/lib; mkdir /usr/share", "mkdir /usr/share/desk",
                           "mkdir /usr/lib/desk; mkdir /usr/share/desk/apps",
                           "cp /media/fd0/deskmod /usr/lib/desk/kmod.bin",
                           "cp /media/fd0/desk /usr/bin/desk", "cp /media/fd0/startx /usr/bin/startx",
                           "cp /media/fd0/deskhi /usr/bin/deskhi", "cp /media/fd0/deskabt /usr/bin/deskabout",
                           "cp /media/fd0/deskset /usr/bin/desksettings",
                           "chmod 755 /usr/bin/desk /usr/bin/startx", "chmod 755 /usr/bin/deskhi",
                           "chmod 755 /usr/bin/deskabout /usr/bin/desksettings",
                           "disc2"] + ["cp /media/fd0/desk.1 /usr/bin/desk.1; chmod 755 /usr/bin/desk.1" for _ in DESK1] + [
                           "cp /media/fd0/desktsk /usr/bin/desktasks", "chmod 755 /usr/bin/desktasks",
                           "cp /media/fd0/desknote /usr/bin/desknote",
                           "cp /media/fd0/deskfile /usr/bin/deskfiles",
                           "chmod 755 /usr/bin/desknote /usr/bin/deskfiles",
                           "cp /media/fd0/deskopen /usr/bin/deskopen", "chmod 755 /usr/bin/deskopen",
                           "cp /media/fd0/deskhics /usr/bin/deskhellocs", "chmod 755 /usr/bin/deskhellocs",
                           "cp /media/fd0/deskmodx /tmp/kmodx",
                           "cp /media/fd0/deskmd /usr/bin/deskmd", "chmod 755 /usr/bin/deskmd",
                           "disc5", "cp /media/fd0/deskcalc /usr/bin/deskcalc", "cp /media/fd0/xlsx /usr/bin/xlsx",
                           "chmod 755 /usr/bin/deskcalc /usr/bin/xlsx", "cp /media/fd0/book.xls /root/book.xlsx",
                           "disc3", "cp /media/fd0/deskdoc /usr/bin/deskdoc", "cp /media/fd0/docx /usr/bin/docx",
                           "chmod 755 /usr/bin/deskdoc /usr/bin/docx", "cp /media/fd0/letter.doc /root/letter.docx",
                           "cp /media/fd0/deskmail /usr/bin/deskmail", "cp /media/fd0/mail /usr/bin/mail",
                           "chmod 755 /usr/bin/deskmail /usr/bin/mail", "cp /media/fd0/mkapps /root/mkapps",
                           "cp /media/fd0/deskterm /usr/bin/deskterm", "chmod 755 /usr/bin/deskterm"]):
        if c in ("disc2", "disc3", "disc5"):
            cctest.swap(s, dsk2 if c == "disc2" else dsk3 if c == "disc3" else dsk5)
            continue
        r = until(s, c, "i%d" % i)
        ok = ok and (r or i < 2)
    check("installed", ok, s.text)
    ok = until(s, "echo Hello > /usr/share/desk/apps/hello", "a1")
    ok = ok and until(s, "echo /usr/bin/deskhi >> /usr/share/desk/apps/hello", "a2")
    ok = ok and until(s, "echo hello >> /usr/share/desk/apps/hello", "a3")
    for i, (f, n, c) in enumerate((("about", "'About this CPC'", "deskabout"), ("settings", "Settings", "desksettings"),
                                   ("tasks", "Tasks", "desktasks"), ("terminal", "Terminal", "deskterm"),
                                   ("notepad", "Notepad", "desknote"), ("files", "Files", "deskfiles"))):
        ok = ok and until(s, "echo %s > /usr/share/desk/apps/%s" % (n, f), "b%d" % i)
        ok = ok and until(s, "echo /usr/bin/%s >> /usr/share/desk/apps/%s" % (c, f), "c%d" % i)
        ok = ok and until(s, "echo %s >> /usr/share/desk/apps/%s" % (
            {"about": "info", "files": "folder"}.get(f, f), f), "d%d" % i)
    check("the entries of the start menu", ok, s.text)
    ok = True                           # a Markdown file for Markdown (plan item 95), opened from Files
    for i, l in enumerate(("# Title", "Some **bold** and *em* text", "- item", "[link](http://x)", "```",
                           "code", "```")):
        ok = ok and until(s, "echo '%s' %s /root/doc.md" % (l, ">>" if i else ">"), "md%d" % i)
    ok = ok and until(s, "cat /media/fd0/gr.md >> /root/doc.md", "mdg")      # (Greek: from a file)
    check("a Markdown file written", ok, s.text)
    check("startx before the module: it says so",
          not until(s, "startx", "sx") and "module is not loaded" in s.text(), s.text)
    ok = until(s, "cp /usr/lib/desk/kmod.bin /tmp/kmod; cp /tmp/kmodx /usr/lib/desk/kmod.bin", "kx")
    ok = ok and not until(s, "desk -k", "kx2") and "built for another kernel" in s.text()
    check("desk -k: a module built for another kernel is refused, with why", ok, s.text)
    until(s, "cp /tmp/kmod /usr/lib/desk/kmod.bin", "kx3")
    check("desk -k loads the module (1MB)", until(s, "desk -k", "k2"), s.text)

    def free_k():                       # what the status bar says is free
        s.frames(60)
        m = re.search(r"free (\d+)K", s.screen()[0])
        return int(m.group(1)) if m else -1

    free0 = free_k()
    s.line("startx", settle=0)
    for _ in range(60):
        s.frames(25)
        if s.cpc.mode == 1:
            break
    s.frames(150)
    check("startx: Mode 1", s.cpc.mode == 1, s.text)
    ram = s.screen_ram()

    def at(x, y):
        return (y >> 3) * 80 + (y & 7) * 0x800 + x

    check("the desktop is one colour, black (pen 1)", ram[at(40, 50)] == 0xF0, lambda: hex(ram[at(40, 50)]))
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
    data = [None, None]                 # where desk's data is; how far into its area (a second
                                        # desk is found by that, whatever its clock says)
    def where():
        if data[0] is None:
            pt = sym["PROCTAB"]
            for k in range(24):
                e = s.cpc.read_ram(pt + 64 * k, 64)
                if e[0] and e[52:56] == b"desk":
                    area = 0x8000 + e[12] * 256
                    if data[1] is not None:
                        data[0] = area + data[1]
                        break
                    mem = s.cpc.read_ram(area, 0xFF00 - area)
                    at_ = mem.find(b"13:")
                    if at_ >= 0:
                        data[0] = area + at_ - syms["g_clock"]
                        data[1] = data[0] - area
        if data[0] is None:
            return None
        return s.word(data[0] + syms["px"]), s.word(data[0] + syms["py"])

    # DESK_PROF=1: where the machine's time goes in the first session (from startx to Leave), by
    # samples of the PC every 200 us: LOW and the kernel's banks by build/lincpc.sym, desk's parts
    # by DESK.map (the banks of its parts from their records, R in the map), other programs by name
    prof = {"on": False, "n": 0, "hits": {}, "banks": None}
    ksym = {}
    for l in open(os.path.join(ROOT, "build", "lincpc.sym")):
        f = l.split()
        if len(f) >= 3 and f[1].startswith("#") and f[2][0] == "B":
            ksym.setdefault(int(f[2][1:]), []).append((int(f[1][1:], 16), f[0]))
    for v in ksym.values():
        v.sort()
    dparts = {}                         # desk's part -> [(offset, function)]
    rec_off, part = 0, -1
    for l in open(os.path.join(BUILD, "DESK.map")):
        if l.startswith("P "):
            part = int(l[2:])
            dparts[part] = []
        elif l.startswith("f ") and part >= 0:
            dparts[part].append((int(l[2:6], 16), l.split()[2]))
        elif l.startswith("R "):
            rec_off = int(l[2:6], 16)

    def name_of(table, addr):
        import bisect
        i = bisect.bisect_right(table, (addr, "\xff")) - 1
        return table[i][1] if i >= 0 else "?"

    def sample():
        pc = s.cpc.pc
        bank = s.cpc.read_ram(sym["CUR_BANK"], 1)[0]
        if pc < 0x4000:
            key = "LOW " + name_of(ksym[0], pc)
        elif pc < 0x8000 and bank in (0xC4, 0xC5, 0xC6, 0xC7):
            key = "%s %s" % (("K1", "K2", "U1", "U2")[bank - 0xC4], name_of(ksym[bank - 0xC0], pc))
        elif pc < 0x8000:
            if prof["banks"] is None and data[0] is not None:
                recs = s.cpc.read_ram(data[0] + rec_off, 4 * len(dparts))
                prof["banks"] = {recs[4 * k + 3]: k for k in range(len(dparts))}
            k = (prof["banks"] or {}).get(bank)
            key = "desk P%d %s" % (k, name_of(dparts[k], pc - 0x4000)) if k is not None else "bank %02X" % bank
        else:
            key = "HIGH"
        prof["hits"][key] = prof["hits"].get(key, 0) + 1
        prof["n"] += 1
        if os.environ.get("DESK_PROF") == "2" and key in ("LOW FAR_RD", "LOW FAR_WR"):
            import ctypes                # (build/cpcemu1m with cpcemu_get_sp added)
            lib = sys.modules[type(s.cpc).__module__]._lib
            lib.cpcemu_get_sp.restype = ctypes.c_uint16
            lib.cpcemu_get_sp.argtypes = [ctypes.c_void_p]
            sp = lib.cpcemu_get_sp(s.cpc._h)
            st = s.cpc.read_ram(sp, 16)
            who = []
            for i in range(0, 16, 2):
                a = st[i] | st[i + 1] << 8
                if 0x4000 <= a < 0x8000:
                    who.append("K1? " + name_of(ksym[4], a))
                elif 0x100 <= a < 0x4000:
                    who.append("LOW " + name_of(ksym[0], a))
            ck = key + " <- " + " / ".join(who[:3])
            prof["callers"] = prof.get("callers", {})
            prof["callers"][ck] = prof["callers"].get(ck, 0) + 1

    real_frames = s.frames

    def frames(n=1):
        if not prof["on"]:
            return real_frames(n)
        for _ in range(n * 100):
            s.cpc.run_us(200)
            sample()
    s.frames = frames

    def prof_report():
        tot = prof["n"] or 1
        print("      profile: %d samples (%.1f s)" % (prof["n"], prof["n"] * 0.0002))
        groups = {}
        for k, v in prof["hits"].items():
            g = k.split()[0] if not k.startswith("desk") else "desk"
            groups[g] = groups.get(g, 0) + v
        print("      by part: " + ", ".join("%s %.1f%%" % (g, 100.0 * v / tot)
                                         for g, v in sorted(groups.items(), key=lambda x: -x[1])))
        for k, v in sorted(prof["hits"].items(), key=lambda x: -x[1])[:40]:
            print("      %5.1f%%  %s" % (100.0 * v / tot, k))
        for k, v in sorted(prof.get("callers", {}).items(), key=lambda x: -x[1])[:25]:
            print("      %5.1f%%  %s" % (100.0 * v / tot, k))

    def point(x, y):                    # the pointer to (x, y) of the screen, in pixels: what is left
        for _ in range(20):             # to go, until desk has it there (it may be busy drawing)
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

    shots = sys.argv[1] if len(sys.argv) > 1 else None

    def shot(name):
        if shots:
            s.cpc.screenshot("%s.%s.png" % (shots, name), scale=2, aspect=True)

    prof["on"] = bool(os.environ.get("DESK_PROF"))
    press(8, 195)                       # the start button
    shot("menu")
    ram = s.screen_ram()
    check("the start menu opens over the taskbar: the button black now", ram[at(2, 191)] == 0xF0,
          lambda: hex(ram[at(2, 191)]))
    icon = [ram[at(1, 189 - 84 + 3 + 10 * k + r)] for k in range(8) for r in range(7)]
    check("its lines have icons (the third line of their files)", all(any(icon[k * 7:k * 7 + 7]) for k in range(8)),
          lambda: icon)
    isrc = open(os.path.join(ROOT, "build", "desk", "icons.h")).read()
    idata = [int(v) for v in re.findall(r"\d+", isrc.split("icons[", 1)[1].split("{", 1)[1].split("}", 1)[0])]

    def icon_at(k):                     # the 14 bytes of the menu's line k, where its icon goes
        return [ram[at(x, 189 - 84 + 3 + 10 * k + r)] for r in range(7) for x in (1, 2)]

    check("the icons named: About's is info, Terminal's terminal",
          icon_at(0) == idata[11 * 14:12 * 14] and icon_at(6) == idata[7 * 14:8 * 14],
          lambda: (icon_at(0), idata[11 * 14:12 * 14]))
    s.press(cpctest.K_UP)               # a cursor key (ESC [ A on the terminal) moves the pointer: it
    s.frames(60)                        # is not the ESC that closes the menu (with no mouse, the menu
    ram = s.screen_ram()                # closed under the pointer on its way to a line)
    check("a cursor key leaves the start menu open", ram[at(2, 191)] == 0xF0, lambda: hex(ram[at(2, 191)]))
    s.press(27)                         # ESC alone closes it
    s.frames(60)
    ram = s.screen_ram()
    check("ESC closes the start menu", ram[at(2, 191)] != 0xF0, lambda: hex(ram[at(2, 191)]))
    press(8, 195)                       # (open again) and closes again
    press(8, 195)
    def item(k):                        # the start menu's line k (About, Files, Hello, Notepad, Settings,
        press(8, 195)                   # Tasks, Terminal, Leave)
        press(12, 189 - 84 + 2 + 10 * k + 4)

    # the text of a grid on the screen: its glyphs, rows 1-7 of the font, a pixel to the right
    font = {}
    src = open(os.path.join(ROOT, "build", "desk", "font4.h")).read().split("{", 1)[1]
    nums = [int(v) for v in re.findall(r"\d+", src)]
    for c in range(95):
        font.setdefault(tuple(nums[c * 8 + r] & 7 for r in range(1, 8)), chr(32 + c))
    # then the Greek letters (plan item 116), in font4's order; one drawn as a Latin one reads as it
    GK = "ΑΒΓΔΕΖΗΘΙΚΛΜΝΞΟΠΡ·ΣΤΥΦΧΨΩαβγδεζηθικλμνξοπρςστυφχψωάέήίόύώ"
    for k, ch in enumerate(GK):
        font.setdefault(tuple(nums[(95 + k) * 8 + r] & 7 for r in range(1, 8)), ch)

    def reads_as(text):                 # what a grid's text reads back as, glyph by glyph
        out = ""
        for ch in text:
            g = 95 + GK.index(ch) if ch in GK else ord(ch) - 32
            out += font.get(tuple(nums[g * 8 + r] & 7 for r in range(1, 8)), "?")
        return out

    def cells(ram, xb, y):              # the glyph's three pixels of pen 1, row by row
        rows = []
        for r in range(7):
            b, v = ram[at(xb, y + r)], 0
            for p in (1, 2, 3):
                if (b >> (7 - p)) & 1 and not (b >> (3 - p)) & 1:
                    v |= 1 << (3 - p)
            rows.append(v)
        return tuple(rows)

    def grid_text(xb, y, cols):
        ram = s.screen_ram()
        return "".join(font.get(cells(ram, xb + c, y), "?") for c in range(cols))

    font8 = {}                          # the same for text of the 4x8 font (labels, lists): rows 0-7
    for c in range(95):
        font8.setdefault(tuple(nums[c * 8 + r] & 7 for r in range(8)), chr(32 + c))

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

    item(2)                             # Hello
    for _ in range(40):
        s.frames(25)
        ram = s.screen_ram()
        if ram[at(40, 31)] == 0x0F:     # an orange title bar
            break
    s.frames(150)                       # (all of it drawn)
    ram = s.screen_ram()
    shot("hello")
    check("the program's window: an orange title bar", ram[at(40, 31)] == 0x0F, lambda: hex(ram[at(40, 31)]))
    where()
    nwb = s.word(data[0] + syms["g_nwb"]) if data[0] is not None else None
    check("with 1MB the windows have pictures of their own: four banks for them (%s)" % nwb, nwb == 4)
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
    # no larger desktop (plan item 115): the pointer pushed against the right edge, twice, moves nothing
    point(318, 100)
    mouse(40, 0)
    s.frames(30)
    mouse(40, 0)
    s.frames(60)
    ram = s.screen_ram()
    check("pushing the pointer at the right edge scrolls nothing: the window where it was",
          ram[at(40, 31)] == 0x0F, lambda: hex(ram[at(40, 31)]))
    press((20 + 18 + 3) * 4, 30 + 10 + 24 + 4)      # OK: the program ends, its window goes
    s.frames(150)
    ram = s.screen_ram()
    check("OK: the program closes its window", ram[at(40, 31)] == 0xF0, lambda: hex(ram[at(40, 31)]))
    item(5)                             # Tasks: a list of what runs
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
    item(4)                             # Settings
    s.frames(300)
    shot("settings")
    press((16 + 2 + 5) * 4, 16 + 10 + 14 + 5)       # the colour of the windows: the next one
    s.frames(60)
    press((16 + 2 + 5) * 4, 16 + 10 + 64 + 5)       # Background: from black to the next pen, orange
    s.frames(60)
    press((16 + 26 + 3) * 4, 16 + 10 + 104 + 5)    # Save
    s.frames(400)
    shot("saved")
    ram = s.screen_ram()
    check("Settings: the background another pen, orange, at once", ram[at(70, 150)] == 0x0F,
          lambda: hex(ram[at(70, 150)]))
    for _ in range(3):                  # and back to black
        press((16 + 2 + 5) * 4, 16 + 10 + 64 + 5)
        s.frames(60)
    press((16 + 26 + 3) * 4, 16 + 10 + 104 + 5)    # Save
    s.frames(400)
    ram = s.screen_ram()
    check("and back to black", ram[at(70, 150)] == 0xF0, lambda: hex(ram[at(70, 150)]))
    press((16 + 38 - 3) * 4, 20)        # its close box (38 columns: it fits Mode 0 too, plan item 170)
    s.frames(150)
    item(0)                             # About this CPC
    s.frames(300)
    shot("about")
    ram = s.screen_ram()
    check("About: its window", ram[at(40, 25)] == 0x0F, lambda: hex(ram[at(40, 25)]))
    # its title bar's boxes (columns 53 minimize, 56 the next desktop, 59 close), the taskbar's
    # desktops 1-4 (columns 65, 67, 69, 71: the one on the screen black)
    check("the taskbar: four desktops, the first on the screen", ram[at(66, 195)] == 0xF0
          and ram[at(68, 195)] == 0x10, lambda: (hex(ram[at(66, 195)]), hex(ram[at(68, 195)])))
    press(53 * 4 + 4, 28)               # minimize
    s.frames(100)
    ram = s.screen_ram()
    check("minimize: the window goes, the desktop black where it was", ram[at(40, 25)] == 0xF0,
          lambda: hex(ram[at(40, 25)]))
    press(12 * 4, 195)                  # its button on the taskbar
    s.frames(150)
    ram = s.screen_ram()
    check("its button on the taskbar brings it back", ram[at(40, 25)] == 0x0F, lambda: hex(ram[at(40, 25)]))
    press(56 * 4 + 4, 28)               # to the next desktop
    s.frames(100)
    ram = s.screen_ram()
    check("the box beside the close box: the window goes to desktop 2", ram[at(40, 25)] == 0xF0
          and ram[at(66, 195)] == 0xF0, lambda: (hex(ram[at(40, 25)]), hex(ram[at(66, 195)])))
    press(67 * 4 + 4, 195)              # desktop 2
    s.frames(150)
    ram = s.screen_ram()
    check("desktop 2 on the screen: the window there, in front", ram[at(40, 25)] == 0x0F
          and ram[at(68, 195)] == 0xF0 and ram[at(66, 195)] == 0x10,
          lambda: (hex(ram[at(40, 25)]), hex(ram[at(68, 195)]), hex(ram[at(66, 195)])))
    s.press(0x0D)                       # RETURN: the program takes the key and closes
    s.frames(200)
    ram = s.screen_ram()
    check("a key reaches the program in front: About closes on RETURN", ram[at(40, 25)] == 0xF0,
          lambda: hex(ram[at(40, 25)]))
    # Terminal: the window at the screen's top left, the grid under its title bar (line 10)
    item(6)
    for _ in range(40):
        s.frames(25)
        if "#" in grid_text(0, 10, 40):
            break
    shot("terminal")
    check("Terminal: the shell's prompt in its grid", "#" in grid_text(0, 10, 40),
          lambda: grid_text(0, 10, 40))
    s.type("echo hi from the grid")
    s.press(0x0D)
    for _ in range(40):
        s.frames(25)
        if "hi from the grid" in grid_text(0, 17, 40):
            break
    shot("echo")
    check("a command typed in it runs: its output on the next row",
          "hi from the grid" in grid_text(0, 17, 40), lambda: (grid_text(0, 10, 40), grid_text(0, 17, 40)))
    # a C# program started in Terminal: its window at (30, 40), a menu bar, its grid at line 71
    s.type("deskhellocs")
    s.press(0x0D)
    for _ in range(60):
        s.frames(25)
        if grid_text(32, 71, 20).startswith("Hello from C#"):
            break
    shot("csharp")
    if not grid_text(32, 71, 20).startswith("Hello from C#"):
        print("terminal rows:", [grid_text(0, 10 + 7 * r, 80) for r in range(8)])
    check("C# (LinCPC.Desktop): a window from Terminal, its grid written",
          grid_text(32, 71, 20).startswith("Hello from C#"), lambda: grid_text(32, 71, 20))
    press((30 + 2 + 5) * 4, 59 + 76 + 6)            # Count
    for _ in range(20):
        s.frames(25)
        if grid_text(32, 78, 20).startswith("Clicks: 1"):
            break
    check("a click on its button reaches the C# program", grid_text(32, 78, 20).startswith("Clicks: 1"),
          lambda: grid_text(32, 78, 20))
    s.type("Ana")
    s.press(0x0D)
    for _ in range(20):
        s.frames(25)
        if grid_text(32, 85, 20).startswith("Hello, Ana"):
            break
    check("typing into its field, RETURN: EventKind.Enter with the text", grid_text(32, 85, 20).startswith("Hello, Ana"),
          lambda: grid_text(32, 85, 20))
    press((30 + 14) * 4 + 4, 59 + 78 + 3)          # its icon: a click
    for _ in range(20):
        s.frames(25)
        if "the icon" in grid_text(32, 85, 20):
            break
    check("an icon control: a click reaches the program, an icon in its grid",
          "the icon" in grid_text(32, 85, 20) and grid_text(32, 85, 2) != "  ", lambda: grid_text(32, 85, 20))
    press(33 * 4, 40 + 10 + 4)                      # its Demo menu: Fill the list
    s.frames(60)
    press(34 * 4, 40 + 10 + 9 - 1 + 2 + 4)
    for _ in range(20):
        s.frames(25)
        if line_text(33, 122, 5).startswith("Two"):
            break
    shot("csmenu")
    check("the list filled from the menu: an icon before its first line", line_text(33, 122, 5).startswith("Two")
          and line_text(36, 113, 5)[1:3] == "ne", lambda: (line_text(36, 113, 5), line_text(33, 122, 5)))
    press(49 * 4 + 4, 126)                          # the list's scroll bar: down
    s.frames(100)
    shot("listbar")
    check("the list's scroll bar: its down arrow scrolls it", line_text(33, 113, 5).startswith("Two"),
          lambda: line_text(33, 113, 5))
    press((30 + 34) * 4 + 4, 59 + 12 + 20)          # the scroll bar control: down
    for _ in range(20):
        s.frames(25)
        if grid_text(32, 71, 20).startswith("Clicks: 1"):
            break
    check("a scroll bar control: EventKind.Scroll, the program scrolls its grid",
          grid_text(32, 71, 20).startswith("Clicks: 1"), lambda: grid_text(32, 71, 20))
    press((30 + 26 + 5) * 4, 59 + 76 + 6)           # OK: it ends, and says so in Terminal
    for _ in range(40):
        s.frames(25)
        if "closed" in grid_text(0, 31, 60):
            break
    check("OK ends it, back in Terminal", "window 1 closed" in grid_text(0, 31, 60), lambda: grid_text(0, 31, 60))
    s.type("exit")
    s.press(0x0D)
    s.frames(300)
    ram = s.screen_ram()
    check("exit: the shell ends and the window goes", ram[at(40, 5)] == 0xF0, lambda: hex(ram[at(40, 5)]))
    # A Terminal's window closed by its box: its shell is hung up with it. (Plan item 183: the shell
    # lived on, reading a terminal that the next Terminal's window was given again, and the two
    # shells shared the keys typed there: "sh: sll: command not found" for ls.) And what the
    # desktop started and has ended is off the system's table: nothing asked for those before.
    def table():
        out = []
        for k in range(24):
            e = s.cpc.read_ram(sym["PROCTAB"] + 64 * k, 64)
            if e[0]:
                out.append((e[52:60].split(b"\0")[0].decode("latin1"), e[0]))
        return out

    def settled(shells):                # no Terminal, the shells there were, nothing that has ended
        for _ in range(60):
            names = [n for n, st in table()]
            if "deskterm" not in names and names.count("sh") == shells and 5 not in [st for n, st in table()]:
                return True
            s.frames(25)
        return False

    shells = [n for n, st in table()].count("sh")
    check("what the desktop started and has ended is off the system's table", settled(shells), table)
    item(6)
    for _ in range(40):
        s.frames(25)
        if "#" in grid_text(0, 10, 40):
            break
    opened = "#" in grid_text(0, 10, 40) and [n for n, st in table()].count("sh") == shells + 1
    press((80 - 3) * 4 + 1, 4)          # its close box
    check("Terminal's window closed by its box: its shell is hung up with it", opened and settled(shells),
          lambda: (opened, table()))
    item(6)                             # the next one has the terminal to itself: what is typed is what runs
    for _ in range(40):
        s.frames(25)
        if "#" in grid_text(0, 10, 40):
            break
    for ch in "echo one two three":     # (a key at a time, as a person types)
        s.type(ch)
        s.frames(6)
    s.press(0x0D)
    for _ in range(40):
        s.frames(25)
        if "one two three" in grid_text(0, 17, 40):
            break
    check("the next Terminal: the line typed is the line run", grid_text(0, 10, 60).rstrip().endswith("# echo one two three")
          and grid_text(0, 17, 40).rstrip() == "one two three", lambda: (grid_text(0, 10, 60), grid_text(0, 17, 40)))
    s.type("exit")
    s.press(0x0D)
    s.frames(300)
    check("exit: nothing of it is left", settled(shells), table)
    # Notepad: at (6, 8); the menu bar under the title, the field, the grid at line 8 + 19 + 14
    item(3)
    s.frames(300)
    shot("notepad")
    s.type("Hello notepad")
    s.press(0x0D)
    s.type("line two")
    for waited in range(60):
        s.frames(25)
        if grid_text(7, 48, 20).startswith("line two"):
            break
    print("      (Notepad showed it %.1f s after the last key)" % ((waited + 1) * 0.5))
    shot("noted")
    check("Notepad: what is typed is in its grid", grid_text(7, 41, 20).startswith("Hello notepad")
          and grid_text(7, 48, 20).startswith("line two"), lambda: (grid_text(7, 41, 20), grid_text(7, 48, 20)))

    def menu(k):                        # Notepad's File menu, its item k (New, Open, Save, Save as, Quit)
        press(9 * 4, 8 + 10 + 4)
        s.frames(60)
        press(10 * 4, 8 + 10 + 9 - 1 + 2 + 10 * k + 4)

    press(9 * 4, 8 + 10 + 4)
    s.frames(60)
    shot("filemenu")
    ram = s.screen_ram()
    check("its File menu drops from the menu bar", ram[at(8, 8 + 19 + 3 + 10)] != 0xF0, lambda: hex(ram[at(8, 40)]))
    press(10 * 4, 8 + 10 + 9 - 1 + 2 + 20 + 4)       # Save: no name yet, the Save dialog asks for one
    # the dialog (deskopen, plan item 162) at (14, 12): its labels at 12 + 10 + 100, + 112 and + 126
    dlg = lambda y, n=32: line_text(15, 22 + y, n).rstrip()
    for _ in range(40):                 # (its labels come one after the other: all of them)
        s.frames(25)
        if dlg(100) == "Name: _" and dlg(112, 12) == "Type: txt":
            break
    shot("savedlg")
    check("Save without a name: the dialog, in the home directory, for .txt files",
          dlg(100) == "Name: _" and dlg(112, 12) == "Type: txt" and dlg(2) == "/root",
          lambda: (dlg(2), dlg(100), dlg(112, 12)))
    s.type("note")
    for _ in range(20):
        s.frames(25)
        if dlg(100) == "Name: note_":
            break
    check("what is typed is the name", dlg(100) == "Name: note_", lambda: dlg(100))
    s.press(0x0D)                       # (no .something: .txt, the type, is added)
    for _ in range(40):
        s.frames(25)
        if line_text(8, 9, 20).rstrip() == "Notepad - note.txt":
            break
    shot("notesaved")
    check("RETURN saves it: the file's name in the window's title, its path under the menus",
          line_text(8, 9, 20).rstrip() == "Notepad - note.txt" and line_text(13, 8 + 19 + 2, 20).rstrip() == "/root/note.txt",
          lambda: (line_text(8, 9, 24), line_text(13, 8 + 19 + 2, 20)))
    menu(0)                             # New: no name, an empty text
    for _ in range(20):
        s.frames(25)
        if line_text(8, 9, 20).rstrip() == "Notepad":
            break
    check("New: the title is the program's name alone", line_text(8, 9, 20).rstrip() == "Notepad"
          and not grid_text(7, 41, 20)[1:].strip(), lambda: (line_text(8, 9, 20), grid_text(7, 41, 20)))
    menu(1)                             # Open: the dialog's list at line 12 + 10 + 27
    files = lambda: [grid_text(15, 49 + 7 * r, 40)[3:].rstrip() for r in range(10)]
    for _ in range(40):
        s.frames(25)
        if "note.txt" in files() and dlg(112, 12) == "Type: txt":
            break
    shot("opendlg")
    check("Open: the dialog lists the directories and the .txt files, not the others",
          "note.txt" in files() and "doc.md" not in files() and dlg(112, 12) == "Type: txt", files)
    s.press(9)                          # TAB: the type; md in place of txt, RETURN
    for _ in range(3):
        s.press(127)
        s.frames(15)
    s.type("md")
    s.press(0x0D)
    for _ in range(40):
        s.frames(25)
        if "doc.md" in files() and dlg(112, 12) == "Type: md":
            break
    check("the user changes the type: the .md files", "doc.md" in files() and "note.txt" not in files()
          and dlg(112, 12) == "Type: md", lambda: (files(), dlg(112, 12)))
    s.type("nothere.txt")
    s.press(0x0D)
    for _ in range(20):
        s.frames(25)
        if dlg(126) == "No such file":
            break
    check("a name that is not there: it says so, and stays", dlg(126) == "No such file", lambda: dlg(126))
    for _ in range(11):
        s.press(127)
        s.frames(12)
    s.type("note.txt")
    point(200, 170)                     # (the pointer off Notepad's text, where the menu left it)
    s.press(0x0D)
    for _ in range(40):
        s.frames(25)
        if grid_text(7, 41, 20)[1:].startswith("ello notepad"):
            break
    check("a name typed, RETURN: Notepad opens it, and its title says so",
          grid_text(7, 41, 20)[1:].startswith("ello notepad") and line_text(8, 9, 20).rstrip() == "Notepad - note.txt",
          lambda: (grid_text(7, 41, 20), line_text(8, 9, 20)))
    menu(3)                             # Save as: the dialog with the name; Cancel leaves all as it was
    for _ in range(40):
        s.frames(25)
        if dlg(100) == "Name: note.txt_":
            break
    ok = dlg(100) == "Name: note.txt_"
    s.press(0x0D)
    for _ in range(20):
        s.frames(25)
        if dlg(126).startswith("It is there"):
            break
    check("Save as: the file's name is there; one that exists is asked about first",
          ok and dlg(126) == "It is there: Save again replaces", lambda: (dlg(100), dlg(126)))
    press((14 + 32 + 3) * 4, 22 + 110 + 6)      # Cancel
    for _ in range(20):
        s.frames(25)
        if grid_text(7, 41, 20)[1:].startswith("ello notepad"):
            break
    check("Cancel closes the dialog: Notepad as it was", grid_text(7, 41, 20)[1:].startswith("ello notepad")
          and line_text(8, 9, 20).rstrip() == "Notepad - note.txt", lambda: (grid_text(7, 41, 20), line_text(8, 9, 20)))
    menu(1)                             # Open once more: ESC is Cancel (desk 2.18; it did nothing before)
    for _ in range(40):
        s.frames(25)
        if dlg(100).startswith("Name: "):
            break
    ok = dlg(100).startswith("Name: ")
    s.press(27)
    point((14 + 32 + 3) * 4, 22 + 110 + 6)      # (the pointer off the text: it lay on the "lo" of Hello
    for _ in range(20):                         # where the menu's item was, and the check passed only
        s.frames(25)                            # while the window was being drawn again)
        if grid_text(7, 41, 20)[1:].startswith("ello notepad"):
            break
    check("ESC closes the dialog as Cancel does", ok and grid_text(7, 41, 20)[1:].startswith("ello notepad")
          and line_text(8, 9, 20).rstrip() == "Notepad - note.txt", lambda: (ok, dlg(100), grid_text(7, 41, 20), line_text(8, 9, 20)))
    # The desktop asleep (plan item 197). It woke every five seconds, for its clock and for the
    # programs that had ended, and a tenth of a second after everything that came; a large program
    # whose memory lies over the desktop's (sb under the SuperBASIC editor's Check) stood still
    # half a second each time. Now it sleeps to its clock's next minute; a key, the mouse, a
    # message and the end of a program of its own wake it.
    def desk_proc():
        for k in range(24):
            e = s.cpc.read_ram(sym["PROCTAB"] + 64 * k, 64)
            if e[0] and e[52:60].split(b"\0")[0] == b"desk":
                return e
        return None

    where()
    clock = lambda: bytes(s.cpc.read_ram(data[0] + syms["g_clock"], 5))
    longest, sleeps, last, was, changes = 0, 0, None, clock(), []
    for k in range(330):                # 66 s: one minute begins in it, or two
        s.frames(10)
        e = desk_proc()
        t = (e[16] | e[17] << 8) if e and e[0] == 4 else None   # (blocked: asleep, and for how long)
        if t is not None:
            longest = max(longest, t)
            if last is None or t > last:        # (a timer that went up: it woke and slept again)
                sleeps += 1
        last = t
        if clock() != was:
            was = clock()
            changes.append(k)
    print("      (the idle desktop in 66 s: %d sleeps, the longest %.1f s; its clock changed %d times)"
          % (sleeps, longest / 50, len(changes)))
    check("the idle desktop sleeps to its clock's next minute, not five seconds at a time",
          250 < longest <= 3005 and sleeps <= 6, lambda: (longest, sleeps))
    check("and the clock still turns with the minute", 1 <= len(changes) <= 2 and
          (len(changes) < 2 or -7 <= changes[1] - changes[0] - 300 <= 2), lambda: changes)   # (the first may come a
    # second late: while the desktop is awake, after what this suite did just before, it looks once a second)
    before = grid_text(7, 41, 20)
    s.press(cpctest.K_RIGHT)
    for waited in range(40):
        s.frames(5)
        if grid_text(7, 41, 20) != before:
            break
    check("a key wakes it from that sleep at once (Notepad's cursor moved in %d frames)" % ((waited + 1) * 5),
          waited < 10 and grid_text(7, 41, 20) != before, lambda: (before, grid_text(7, 41, 20)))
    src = open(os.path.join(ROOT, "sdk", "desk", "desk.cpp"), encoding="utf-8").read()
    room = re.search(r"char \*m = \(char \*\)malloc\((\d+)\);", src)
    size = os.path.getsize(os.path.join(BUILD, "kmod.bin"))
    check("the module fits the room desk -k reads it into (%d bytes of %s)" % (size, room and room.group(1)),
          room is not None and size <= int(room.group(1)), lambda: size)
    menu(5)                             # Quit
    s.frames(200)
    ram = s.screen_ram()
    check("Quit closes it", ram[at(30, 12)] == 0xF0, lambda: hex(ram[at(30, 12)]))
    check("and the end of its program woke the desktop: Notepad is off the system's table already",
          "notepad" not in [n for n, st in table()] and 5 not in [st for n, st in table()], table)
    # Files: at (10, 4); its grid at line 4 + 10 + 27, a column in
    item(1)
    s.frames(400)
    shot("files")
    rows = [grid_text(11, 41 + 7 * r, 40) for r in range(8)]
    row = [r for r, t in enumerate(rows) if "note.txt" in t]
    check("Files: the home directory, with the file Notepad saved", row != [], lambda: rows)
    check("each line with an icon", row != [] and rows[row[0]][:2] != "  ", lambda: rows)
    if row:
        y = 41 + 7 * row[0] + 3
        press(13 * 4, y)
        s.frames(60)
        ram = s.screen_ram()
        check("a click chooses it: orange", ram[at(30, y)] in (0x0F, 0x2F, 0x4F, 0x8F) or ram[at(30, y)] & 0x0F,
              lambda: hex(ram[at(30, y)]))
        press(13 * 4, y)                # again: Notepad opens it
        for waited in range(30):
            s.frames(25)
            if grid_text(7, 41, 20)[1:].startswith("ello notepad"):
                break
        print("      (Notepad showed its text %.1f s after the click)" % ((waited + 1) * 0.5))
        shot("opened")                  # (its first cell is the cursor, inverted)
        check("a second click opens it in Notepad", grid_text(7, 41, 20)[1:].startswith("ello notepad"),
              lambda: grid_text(7, 41, 20))
        menu(5)
        s.frames(200)
    # Markdown: doc.md in Files, a second click opens it in Markdown (at (6, 8), as Notepad)
    rows = [grid_text(11, 41 + 7 * r, 40) for r in range(8)]
    row = [r for r, t in enumerate(rows) if "doc.md" in t]
    check("Files lists doc.md", row != [], lambda: rows)
    if row:
        y = 41 + 7 * row[0] + 3         # (clicked far right: the pointer stays where no check looks)
        press(45 * 4, y)
        s.frames(60)
        press(45 * 4, y)
        for waited in range(120):
            s.frames(25)
            if grid_text(7, 41, 20)[1:].startswith(" Title") and \
                    grid_text(7, 41 + 7 * 7, 14) == reads_as("Γεια σου κόσμε"):    # (its rows may come
                break                                                          # in two draws)
        print("      (Markdown showed its text %.1f s after the click)" % ((waited + 1) * 0.5))
        shot("markdown")
        check("a .md file opens in Markdown: its text, marks and all",
              grid_text(7, 41, 20)[1:].startswith(" Title") and grid_text(7, 48, 30).startswith("Some **bold**"),
              lambda: (grid_text(7, 41, 20), grid_text(7, 48, 30)))
        check("its Greek line in the editor (plan item 116)", grid_text(7, 41 + 7 * 7, 14) == reads_as("Γεια σου κόσμε"),
              lambda: (reads_as("Γεια σου κόσμε"), grid_text(7, 41 + 7 * 7, 20)))

        def pen_at(xb, y, pen):         # a pixel of `pen` in the cell's glyph rows
            ram = s.screen_ram()
            for r in range(7):
                b = ram[at(xb, y + r)]
                for p in (1, 2, 3):
                    if ((b >> (7 - p)) & 1) == (pen & 1) and ((b >> (3 - p)) & 1) == (pen >> 1) and pen:
                        return True
            return False

        s.ctrl("p")                     # the page
        for waited in range(80):
            s.frames(25)
            if s.screen_ram()[at(7 + 30, 69 + 3)] == 0x0F:       # (the last row: code)
                break
        print("      (the page %.1f s after CTRL+P)" % ((waited + 1) * 0.5))
        shot("mdpage")
        r1 = grid_text(7, 48, 30)
        ram = s.screen_ram()
        check("CTRL+P: the page, the marks gone", r1.startswith("Some ") and r1[9:14] == " and "
              and "*" not in r1, lambda: r1)
        check("# a heading: pale yellow on blue across the page",
              ram[at(7 + 30, 41 + 3)] == 0xFF and not pen_at(8, 41, 1), lambda: hex(ram[at(7 + 30, 44)]))
        check("**strong** in blue, *em* in orange", pen_at(7 + 5, 48, 3) and pen_at(7 + 14, 48, 2)
              and not pen_at(7 + 5, 48, 1), lambda: r1)
        check("- an item: a bullet, its text", grid_text(7, 55, 6)[2:] == "item", lambda: grid_text(7, 55, 10))
        check("[a link](url): its text, underlined", ram[at(7, 62 + 6)] == 0xFF and ram[at(10, 62 + 6)] == 0xFF
              and ram[at(12, 62 + 6)] != 0xFF, lambda: [hex(ram[at(x, 68)]) for x in range(7, 14)])
        check("and on the page, after the code", grid_text(7, 76, 14) == reads_as("Γεια σου κόσμε"),
              lambda: (reads_as("Γεια σου κόσμε"), grid_text(7, 76, 20)))
        check("``` code ```: black on orange, the fences gone", grid_text(7, 69, 4) == "code"
              and ram[at(7 + 30, 69 + 3)] == 0x0F, lambda: (grid_text(7, 69, 10), hex(ram[at(37, 72)])))
        s.press(0x0D)                   # RETURN: the text again
        for _ in range(40):
            s.frames(25)
            if "**bold**" in grid_text(7, 48, 30):
                break
        ram = s.screen_ram()
        check("RETURN: the text again, plain", "Some **bold**" in grid_text(7, 48, 30)
              and ram[at(7 + 30, 41 + 3)] == 0x00, lambda: (grid_text(7, 48, 30), hex(ram[at(37, 44)])))
        menu(5)                         # Quit
        s.frames(200)
    # Spreadsheet: book.xlsx in Files, a second click opens it (at (4, 8): the grid at column 5, line 41;
    # the cells' line, the letters, then rows 1, 2 ... at 55, 62 ...; columns A, B ... at 8, 17 ...)
    rows = [grid_text(11, 41 + 7 * r, 40) for r in range(8)]
    row = [r for r, t in enumerate(rows) if "book.xlsx" in t]
    check("Files lists book.xlsx", row != [], lambda: rows)
    if row:
        y = 41 + 7 * row[0] + 3
        press(45 * 4, y)
        s.frames(60)
        press(45 * 4, y)
        for waited in range(160):
            s.frames(25)
            if grid_text(8, 76, 36).strip().endswith("10.5"):
                break
        print("      (Spreadsheet showed the workbook %.1f s after the click)" % ((waited + 1) * 0.5))
        shot("calc")
        rws = [grid_text(8, 55 + 7 * r, 36) for r in range(4)]
        check("a .xlsx file opens in Spreadsheet: its cells, the formulas worked out", rws == [
            "Item     Price    Qty      Total    ", "Apples        1.5        4        6 ",
            "Pears        2.25        2      4.5 ", "Sum                            10.5 "], lambda: rws)
        for _ in range(40):             # (the rows are drawn in turns)
            if grid_text(8, 55 + 7 * 5, 5) == reads_as("Ελιές"):
                break
            s.frames(25)
        check("its Greek cell (A6, plan item 116)", grid_text(8, 55 + 7 * 5, 5) == reads_as("Ελιές"),
              lambda: (reads_as("Ελιές"), grid_text(8, 55 + 7 * 5, 9)))
        ram = s.screen_ram()
        check("the columns' letters: pale yellow on blue, A to G", ram[at(28, 48 + 3)] == 0xFF and
              all(ram[at(8 + 9 * c + 4, 48 + 3)] != 0xFF for c in range(1, 7)),
              lambda: [hex(ram[at(8 + 9 * c + 4, 51)]) for c in range(7)])
        check("the cell chosen (A1): black on orange, its name and what it holds on the top line",
              ram[at(8 + 6, 55 + 6)] == 0x0F and grid_text(5 + 4, 41, 4) == "Item", lambda: (
                  hex(ram[at(14, 61)]), grid_text(5, 41, 20)))

        def cell_click(col, row):       # a cell, then the pointer off the cells read
            press((8 + 9 * col + 2) * 4, 55 + 7 * (row - 1) + 3)
            point(20, 150)

        def calc_wait(xb, y, n, want):
            for w in range(80):
                s.frames(25)
                if grid_text(xb, y, n) == want:
                    break
            return grid_text(xb, y, n)

        cell_click(4, 2)                # E2: a formula
        s.type("=D2*2")
        s.press(0x0D)
        got = calc_wait(8 + 36, 62, 8, "      12")
        check("a formula typed into E2: its value", got == "      12", lambda: got)
        cell_click(1, 2)                # B2: 3, and what depends on it follows
        s.type("3")
        s.press(0x0D)
        for w in range(80):             # (row 2, then row 4: drawn one after the other)
            s.frames(25)
            got = grid_text(8, 62, 45)
            if got == "Apples          3        4       12       24 " and \
                    grid_text(8, 76, 36) == "Sum                            16.5 ":
                break
        check("B2 changed: D2, D4 and E2 again", got == "Apples          3        4       12       24 " and
              grid_text(8, 76, 36) == "Sum                            16.5 ", lambda: (got, grid_text(8, 76, 36)))
        cell_click(4, 3)                # E3: an error, in orange
        s.type("=E2/(D2-12)")
        s.press(0x0D)
        for w in range(80):             # (an error's text is orange: not read here as text)
            s.frames(25)
            ram = s.screen_ram()
            orange = [ram[at(8 + 36 + k, 69 + r)] for k in range(1, 8) for r in range(7)]
            if sum(1 for b in orange if b & 0x0F and not b & 0xF0) > 10:
                break
        check("=E2/(D2-12): an error, in orange (#DIV/0!)", sum(1 for b in orange if b & 0x0F and not b & 0xF0) > 10
              and not any(b & 0xF0 for b in orange), lambda: [hex(b) for b in orange])
        cell_click(5, 6)                # F6, F7 and their SUM in F8: 12, then 24 when F6 changes
        for t in ("5", "7", "=SUM(F6:F7)"):     # (the row was told from what it showed by a sum, and
            s.type(t)                           # "12" and "24" had the same: plan item 152)
            s.press(0x0D)
        got = calc_wait(8 + 45, 104, 8, "      12")
        check("=SUM(F6:F7) of 5 and 7: 12", got == "      12", lambda: got)
        cell_click(5, 6)
        s.type("17")
        s.press(0x0D)
        got = calc_wait(8 + 45, 104, 8, "      24")
        check("F6 changed to 17: the SUM under it says 24", got == "      24", lambda: got)
        s.ctrl("s")                     # saved through xlsx -w
        s.frames(100)
        for w in range(80):
            s.frames(25)
            if line_text(5, 169, 5) == "Saved":
                break
        print("      (Spreadsheet saved it %.1f s after CTRL+S)" % ((w + 5) * 0.5))
        check("CTRL+S: Saved", line_text(5, 169, 5) == "Saved", lambda: line_text(5, 169, 30))
        press((4 + 3) * 4, 8 + 10 + 4)  # File, Quit
        s.frames(60)
        press((4 + 4) * 4, 8 + 10 + 9 - 1 + 2 + 50 + 4)
        s.frames(200)
    # Document: letter.docx in Files, a second click opens it in Document (at (6, 8), as Markdown), on
    # its page; RETURN its text as Markdown, a line typed, CTRL+S: docx -w
    rows = [grid_text(11, 41 + 7 * r, 40) for r in range(8)]
    row = [r for r, t in enumerate(rows) if "letter.docx" in t]
    check("Files lists letter.docx", row != [], lambda: rows)
    if row:
        y = 41 + 7 * row[0] + 3
        press(45 * 4, y)
        s.frames(60)
        press(45 * 4, y)
        for waited in range(200):
            s.frames(25)
            if grid_text(7, 48, 20).startswith("Dear "):
                break
        print("      (Document showed its page %.1f s after the click)" % ((waited + 1) * 0.5))
        shot("document")
        ram = s.screen_ram()
        r1 = grid_text(7, 48, 30)
        check("a .docx file opens in Document, on its page: the marks gone", r1.startswith("Dear ")
              and r1[11:19] == ", hello." and "*" not in r1, lambda: r1)
        check("its title: a heading, pale yellow on blue across the page", ram[at(7 + 30, 41 + 3)] == 0xFF,
              lambda: hex(ram[at(37, 44)]))
        check("its list's item: a bullet", grid_text(7, 55, 10)[2:] == "one item", lambda: grid_text(7, 55, 10))
        check("its Greek paragraph (plan item 116)", grid_text(7, 62, 8) == reads_as("Καλημέρα"),
              lambda: (reads_as("Καλημέρα"), grid_text(7, 62, 12)))
        s.press(0x0D)                   # RETURN: its text, as Markdown
        for _ in range(40):
            s.frames(25)
            if "**friend**" in grid_text(7, 48, 30) and grid_text(7, 55, 10) == "- one item" \
                    and grid_text(7, 41, 8)[1:] == " Letter":   # (the rows are drawn in turns)
                break
        check("RETURN: the document as Markdown", grid_text(7, 41, 8)[1:] == " Letter" and   # (# : the cursor)
              grid_text(7, 48, 23) == "Dear **friend**, hello." and grid_text(7, 55, 10) == "- one item",
              lambda: [grid_text(7, 41 + 7 * k, 30) for k in range(3)])
        s.type("Hi there")
        s.press(0x0D)
        for _ in range(40):
            s.frames(25)
            if grid_text(7, 41, 8)[1:] == "i there":
                break
        s.ctrl("s")                     # saved through docx -w
        s.frames(100)
        for w in range(100):
            s.frames(25)
            if line_text(7, 162, 5) == "Saved":
                break
        print("      (Document saved it %.1f s after CTRL+S)" % ((w + 5) * 0.5))
        check("a line typed, CTRL+S: Saved", line_text(7, 162, 5) == "Saved", lambda: line_text(7, 162, 30))
        menu(5)                         # Quit
        s.frames(200)
    press((10 + 45 - 3) * 4, 8)         # Files' close box
    s.frames(150)
    if prof["on"]:
        prof["on"] = False
        prof_report()
    item(7)                             # Leave the desktop
    for _ in range(40):
        s.frames(25)
        if s.cpc.mode == 2:
            break
    s.frames(100)
    check("Leave the desktop: Mode 2 and the console", s.cpc.mode == 2, s.text)
    ok = until(s, "echo back", "bk")
    check("the shell goes on", ok, s.text)
    check("Settings wrote ~/.deskrc", until(s, "grep 'pens 26 0 15 2' /root/.deskrc && grep 'background 1' /root/.deskrc", "rc"), s.text)
    check("Notepad saved its lines", until(s, "grep 'line two' /root/note.txt", "nt"), s.text)
    ok = until(s, "xlsx /root/book.xlsx /tmp/book.txt", "xr", 6000)
    ok = ok and until(s, "grep =D2 /tmp/book.txt | grep 24", "xg") and until(s, "grep B2 /tmp/book.txt | grep 3", "xh")
    ok = ok and until(s, "grep E3 /tmp/book.txt | grep DIV", "xi")
    if not ok:
        until(s, "cat /tmp/book.txt", "xc")
    check("Spreadsheet saved the workbook: xlsx reads its new cells", ok, s.text)
    ok = until(s, "docx /root/letter.docx /tmp/letter.md", "dr", 6000)
    ok = ok and until(s, "grep 'Hi there' /tmp/letter.md", "dg") and until(s, "grep friend /tmp/letter.md", "dh")
    if not ok:
        until(s, "cat /tmp/letter.md", "dc")
    check("Document saved the document: docx reads it with the new line", ok, s.text)
    until(s, "rm /tmp/letter.md /tmp/book.txt /root/letter.docx", "rmd")    # (a stored document is
    #                                       larger than Word's deflated one: the file system's pages)
    free1 = free_k()
    check("the picture's banks are free again (%dK before, %dK after)" % (free0, free1),
          free0 > 0 and abs(free1 - free0) <= 4, s.text)

    # A second session (plan items 112 and 98): the programs in categories, Games two columns that
    # scroll; Mail on the local mailbox: a message read, one written to oneself and deleted
    cctest.swap(s, dsk4)                # (Web and its pages are on the fourth disc)
    ok = until(s, "sh /root/mkapps", "ma", 6000) and "No space" not in s.text()
    ok = until(s, "rm /root/mkapps /etc/motd /etc/issue /etc/login.defs", "ma2") and ok   # (room for Web's
    #                                   cache and Snake: 96 files)
    check("categories for the start menu, 23 games and Snake, a local mail, Web's pages", ok, s.text)
    data[0] = None
    s.line("startx", settle=0)
    for _ in range(60):
        s.frames(25)
        if s.cpc.mode == 1:
            break
    s.frames(150)
    check("startx again: Mode 1", s.cpc.mode == 1, s.text)
    shot("again")
    for _ in range(20):                 # (the desktop drawn first)
        s.frames(25)
        if s.screen_ram()[at(40, 100)] == 0xF0:
            break
    press(8, 195)                       # the start menu: Accessories, Games, Internet, System, Leave
    for waited in range(80):            # (the first time it reads the 32 files of the programs)
        s.frames(25)
        if line_text(4, 135 + 3 + 40, 5) == "Leave":
            break
    print("      (the start menu of 32 programs %.1f s after the click)" % ((waited + 1) * 0.5 + 1))
    got = [line_text(4, 135 + 3 + 10 * k, 17).rstrip() for k in range(5)]
    shot("cats")
    check("the start menu: the categories in the order of their names, then Leave",
          got == ["Accessories", "Games", "Internet", "System", "Leave the desktop"], lambda: got)
    press(12, 135 + 2 + 10 + 4)         # Games: 25 in two columns, 11 rows and the arrows
    s.frames(100)
    shot("games")
    got = [(line_text(28, 68 + 10 * r, 7), line_text(52, 68 + 10 * r, 7)) for r in (0, 10)]
    check("Games beside it: two columns, and a row of arrows below", got == [("Game 01", "Game 02"),
          ("Game 21", "Game 22")] and line_text(28, 68 + 110, 7) != "Game 23", lambda: got)
    press((24 + 40) * 4, 65 + 3 + 110 + 3)      # down, twice
    s.frames(50)
    press((24 + 40) * 4, 65 + 3 + 110 + 3)
    s.frames(50)
    got = (line_text(28, 68, 7), line_text(28, 68 + 100, 5))
    check("its arrows scroll it: Game 05 on top, Snake at the bottom", got == ("Game 05", "Snake"), lambda: got)
    press((24 + 4) * 4, 65 + 3 + 110 + 3)       # and up
    s.frames(50)
    check("and back up a row", line_text(28, 68, 7) == "Game 03", lambda: line_text(28, 68, 7))
    press(12, 135 + 2 + 20 + 4)         # Internet: Mail
    s.frames(60)
    check("another category: its menu instead", line_text(28, 157 + 3, 4) == "Mail" and line_text(28, 68, 7)
          != "Game 03", lambda: (line_text(28, 160, 4), line_text(28, 68, 7)))
    press(28 * 4, 157 + 2 + 4)

    def label():                        # Mail's top line (at (6, 8): the label at (1, 2))
        return line_text(7, 29, 44).rstrip()

    for waited in range(240):
        s.frames(25)
        if label().startswith("Local mail"):
            break
    print("      (Mail showed the list %.1f s after the click)" % ((waited + 1) * 0.5))
    shot("mail")
    check("Mail from the start menu: the local mailbox, one message, new",
          label() == "Local mail: 1 message, 1 new", lambda: label())
    s.press(0x0D)                       # read it (mail, 80 pages beside desk's 86 and Mail's
    for waited in range(480):           # 30, lies over desk and is copied in and out: 11 s; 10 to
                                        # 205 before plan item 134)
        s.frames(25)
        rows = [grid_text(7, 41 + 7 * r, 30) for r in range(8)]
        if any(r.startswith(reads_as("Meet at one. Γεια σου, ώρα μία.")[:30]) for r in rows):
            break
    print("      (Mail showed the message %.1f s after RETURN)" % ((waited + 1) * 0.5))
    check("RETURN reads it", any(r.startswith("Meet at one.") for r in rows), lambda: rows)
    greek = reads_as("Meet at one. Γεια σου, ώρα μία.")[:30]      # (the 30 columns read)
    check("its Greek letters drawn (UTF-8 in a styled grid: plan item 116)", any(r.startswith(greek) for r in rows),
          lambda: (greek, rows))
    s.press(27)                         # ESC: the list, the message read now
    for _ in range(40):
        s.frames(25)
        if label() == "Local mail: 1 message" and grid_text(7, 41, 13) == "  root@lincpc":
            break                       # (a row may come in two messages now: plan item 116)
    check("ESC: the list again, the message read", label() == "Local mail: 1 message"
          and grid_text(7, 41, 13) == "  root@lincpc" and grid_text(7 + 18, 41, 5) == "Lunch",
          lambda: (label(), grid_text(7, 41, 30)))
    s.type("n")                         # a new one, to oneself
    s.frames(50)
    s.type("root")
    s.press(cpctest.K_DOWN)
    s.type(" Test")
    s.press(cpctest.K_DOWN)             # the empty line, then the text
    s.press(cpctest.K_DOWN)
    s.type("Hi back")
    for _ in range(40):
        s.frames(25)
        rows = [grid_text(7, 41 + 7 * r, 14) for r in range(4)]
        if rows[3].startswith("Hi back") and rows[2] == " " * 14:
            break
    check("n: a message to write, its To and Subject lines", rows[0] == "To: root      " and
          rows[1].startswith("Subject: Test") and rows[2] == " " * 14 and rows[3].startswith("Hi bac"),
          lambda: rows)
    s.ctrl("x")                         # sent: local, so it is in the list
    for waited in range(480):
        s.frames(25)
        if label().startswith("Local mail: 2") and line_text(7, 155, 4) == "Sent":
            break
    print("      (Mail sent it %.1f s after CTRL+X)" % ((waited + 1) * 0.5))
    check("CTRL+X sends it: two messages now, one new", label() == "Local mail: 2 messages, 1 new"
          and line_text(7, 155, 4) == "Sent", lambda: (label(), line_text(7, 155, 20)))
    s.type("d")
    s.frames(50)
    s.type("d")                         # d twice: the newest, the one sent, deleted
    for waited in range(240):
        s.frames(25)
        if label() == "Local mail: 1 message":     # (whole: a label is drawn a band at a time)
            break
    check("d twice deletes it", label() == "Local mail: 1 message", lambda: label())
    # Mail's window the whole desktop (plan items 172, 178: the box in its title): the list, and a
    # message read, in the grid's new place (its label at (1, 21), its rows from (1, 33))
    press((6 + 61 - 12) * 4 + 2, 13)
    for _ in range(80):
        s.frames(25)
        if line_text(1, 21, 21) == "Local mail: 1 message" and grid_text(1, 33, 13) == "  root@lincpc":
            break
    check("Mail on the whole desktop: its label and its list where the window is now",
          line_text(1, 21, 21) == "Local mail: 1 message" and grid_text(1, 33, 13) == "  root@lincpc"
          and grid_text(1 + 18, 33, 5) == "Lunch", lambda: (line_text(0, 21, 40), grid_text(1, 33, 40)))
    s.press(0x0D)
    for waited in range(480):
        s.frames(25)
        rows = [grid_text(1, 33 + 7 * r, 30) for r in range(8)]
        if any(r.startswith("Meet at one.") for r in rows):
            break
    check("and a message read there", any(r.startswith("Meet at one.") for r in rows), lambda: rows)
    s.press(27)
    for _ in range(80):
        s.frames(25)
        if grid_text(1, 33, 13) == "  root@lincpc":
            break
    press((80 - 12) * 4 + 2, 5)         # the box again: the size it had
    for _ in range(80):
        s.frames(25)
        if label() == "Local mail: 1 message" and grid_text(7, 41, 13) == "  root@lincpc":
            break
    check("the box again: its own size, the list in it", label() == "Local mail: 1 message"
          and grid_text(7, 41, 13) == "  root@lincpc", lambda: (label(), grid_text(7, 41, 30)))
    s.type("q")
    s.frames(200)

    # Web (plan item 99) on two local pages: the first page, a link followed, a page scrolled, Back
    # from the cache; the window at (4, 6): its grid at column 5, line 39, its status at line 160
    press(8, 195)
    s.frames(60)
    press(12, 135 + 2 + 20 + 4)         # Internet: Mail, Web
    s.frames(60)
    check("Internet: Mail and Web", line_text(28, 157 + 3, 4) == "Mail" and line_text(28, 167 + 3, 3) == "Web",
          lambda: (line_text(28, 160, 4), line_text(28, 170, 3)))
    press(28 * 4, 167 + 2 + 4)

    def web_rows(n=6, w=30):
        return [grid_text(5, 39 + 7 * r, w) for r in range(n)]

    for waited in range(240):
        s.frames(25)
        if web_rows(1)[0].startswith("Welcome"):
            break
    print("      (Web showed its page %.1f s after the click)" % ((waited + 1) * 0.5))
    for _ in range(40):                 # (until it has all come: its first link chosen)
        s.frames(25)
        if line_text(5, 160, 6) == "/root/":
            break
    shot("web")
    rows = web_rows()
    check("Web: the page as text, its heading, its list", rows[0].startswith("Welcome") and
          rows[2].startswith("This is the first one.") and rows[4].startswith("* Ten") and
          rows[5].startswith("* Two & three"), lambda: (rows, line_text(5, 160, 40)))
    check("its heading's Greek drawn (plan item 116)", rows[0].startswith(reads_as("Welcome Καλημέρα")),
          lambda: (reads_as("Welcome Καλημέρα"), rows[0]))
    check("its first link chosen: black on orange, its address below",
          grid_text(5 + 23, 39 + 14, 7) == "Go to B" and line_text(5, 160, 16) == "/root/web/b.html",
          lambda: (grid_text(5 + 23, 53, 7), line_text(5, 160, 30)))
    s.press(0x0D)                       # RETURN: B
    for waited in range(240):
        s.frames(25)
        if web_rows(1)[0].startswith("Line 01 of B"):
            break
    print("      (Web showed B %.1f s after RETURN)" % ((waited + 1) * 0.5))
    for _ in range(40):                 # (and until it has all come: the status says its title)
        s.frames(25)
        if line_text(5, 160, 6) == "Page B":
            break
    check("RETURN follows it", web_rows(1)[0].startswith("Line 01 of B"), lambda: (web_rows(),
          line_text(5, 160, 40)))
    s.type(" ")                         # SPACE: a window's height on
    for _ in range(40):
        s.frames(25)
        if web_rows(1)[0].startswith("Line 17"):
            break
    check("SPACE: further down the page", web_rows(1)[0].startswith("Line 17 of B"), lambda: (web_rows(),
          line_text(5, 160, 40)))
    # (B's first line reaches the grid's last column, the 56th: a row's message holds 55 characters)
    check("no letter of the line before left in the last column", grid_text(5 + 55, 39, 1) == " ",
          lambda: web_rows(2, 56))
    s.press(cpctest.K_LEFT)             # LEFT: Back, from the cache
    for waited in range(240):
        s.frames(5)
        if web_rows(1)[0].startswith("Welcome") and grid_text(5 + 23, 39 + 14, 7) == "Go to B":
            break
    print("      (Back to A %.1f s after LEFT, from the cache)" % ((waited + 1) * 0.1))
    check("LEFT: back to A, at once from the cache, its link chosen again", web_rows(1)[0].startswith("Welcome")
          and waited < 80 and grid_text(5 + 23, 39 + 14, 7) == "Go to B",   # (3.4 to 7.4 s: as desk and
          lambda: (waited, web_rows(), line_text(5, 160, 40)))      # Web's children take turns over pages
    # A picture of the page (plan items 169 and 182): [A picture] in the text is a link; RETURN has
    # gifpic make the GIF the desktop's and shows it in the page, under the line of its link: the
    # page moves up for its 15 rows (100 lines), the link's line still in the window. It scrolls
    # with the page and is cut where the page's window ends; RETURN on the link again puts it away.
    # (The dot beside it, 1 x 1, has no place in the text.)
    s.press(cpctest.K_DOWN)
    for _ in range(40):
        s.frames(25)
        if line_text(5, 160, 17) == "/root/web/pic.gif":
            break
    check("a picture of the page is a link, [its alt]: chosen, its address below",
          grid_text(5, 39 + 49, 12) == "[A picture] " and line_text(5, 160, 17) == "/root/web/pic.gif",
          lambda: (web_rows(8), line_text(5, 160, 40)))
    s.press(0x0D)
    wb, ph = PICTURE[2], PICTURE[3]
    want = [PICTURE[4 + y * wb:4 + (y + 1) * wb] for y in range(ph)]

    def link_row():                     # the row of the grid the picture's link is in, -1 none
        for r in range(17):
            if grid_text(5, 39 + 7 * r, 12) == "[A picture] ":
                return r
        return -1

    def shown(y0, first=0, n=None):     # the screen from line y0: lines first.. of the picture
        ram = s.screen_ram()
        return [bytes(ram[at(5 + i, y0 + y)] for i in range(wb)) for y in range((ph - first) if n is None else n)]
    for waited in range(240):
        s.frames(25)
        if link_row() >= 0 and shown(39 + 7 * (link_row() + 1)) == want:
            break
    print("      (the picture was there %.1f s after RETURN)" % ((waited + 1) * 0.5))
    for _ in range(40):                 # (and Web back at its keys: the status line says how it goes away)
        s.frames(10)
        if line_text(5, 160, 31) == "RETURN again closes the picture":
            break
    shot("picture")
    check("the status line says how the picture goes away", line_text(5, 160, 31) == "RETURN again closes the picture",
          lambda: line_text(5, 160, 40))
    lr = link_row()
    got = shown(39 + 7 * (lr + 1))
    check("RETURN: the picture in the page, under the line of its link, every pixel of it; the page moved up for it "
          "(the link's line is the window's second)",
          got == want and lr == 1 and (wb, ph) == (40, 100) and line_text(12, 15, 7) != "Picture",
          lambda: (lr, wb, ph, line_text(12, 15, 10), web_rows(4),
                   [(y, got[y].hex(), want[y].hex()) for y in range(ph) if got[y] != want[y]][:4]))
    # UP: the link before, half a window up: the page's first line is the window's, the picture's
    # rows are the 9th to the 17th, the window's last: 63 of its lines show, and nothing of it is
    # drawn past them (the status line under the page is whole)
    s.press(cpctest.K_UP)
    for _ in range(60):
        s.frames(10)
        if web_rows(1)[0].startswith("Welcome") and shown(39 + 56, 0, 63) == want[:63]:
            break
    shot("picture_cut")
    under = [bytes(s.screen_ram()[at(5 + i, 39 + 119 + y)] for i in range(wb)) for y in range(2)]
    check("UP: the page scrolls back and the picture with it, cut at the window's end: 63 of its lines, the rest not drawn",
          web_rows(1)[0].startswith("Welcome") and shown(39 + 56, 0, 63) == want[:63]
          and all(b == 0x00 for l in under for b in l) and line_text(5, 160, 4) != "    ",
          lambda: (web_rows(2), [y for y in range(63) if shown(39 + 56, 0, 63)[y] != want[y]][:6],
                   [l.hex() for l in under], line_text(5, 160, 40)))
    # the scroll bar's lower arrow, ten times: a line each. The link's line leaves the window, then
    # the picture's first rows: after ten its first 14 lines are above the window, the rest from the
    # window's first line on.
    for _ in range(10):
        press((4 + 58) * 4 + 4, 39 + 119 - 4)
        s.frames(40)
    for _ in range(60):
        s.frames(10)
        if shown(39, 14) == want[14:]:
            break
    shot("picture_top")
    check("scrolled on by the bar: its first two rows are above the window, its lines from the fifteenth on at the "
          "window's top, the field above the page untouched",
          shown(39, 14) == want[14:] and line_text(5, 27, 3) == "Go:" and not web_rows(1)[0].startswith("Welcome"),
          lambda: (web_rows(3), [y for y in range(ph - 14) if shown(39, 14)[y] != want[14 + y]][:6], line_text(5, 27, 10)))
    # (no link is chosen there: UP twice is the page's top, DOWN twice its second link, the picture's)
    for k in (cpctest.K_UP, cpctest.K_UP, cpctest.K_DOWN, cpctest.K_DOWN):
        s.press(k)
        s.frames(120)
    for _ in range(40):
        s.frames(25)
        if line_text(5, 160, 17) == "/root/web/pic.gif":
            break
    chosen = line_text(5, 160, 17)
    s.press(0x0D)
    for _ in range(60):
        s.frames(25)
        if web_rows(1)[0].startswith("Welcome") and line_text(5, 160, 23) == "The picture is put away":
            break
    ram = s.screen_ram()
    check("RETURN on its link again puts it away: the page as it was, its lines only, and it says so",
          chosen == "/root/web/pic.gif" and web_rows(1)[0].startswith("Welcome") and link_row() == 7
          and line_text(5, 160, 23) == "The picture is put away"
          and all(ram[at(5 + i, 39 + 56 + y)] == 0x00 for i in range(wb) for y in range(63)),
          lambda: (chosen, web_rows(9), line_text(5, 160, 40)))
    s.type("q")
    s.frames(200)

    # Snake (plan item 102), the last of Games: its window at (12, 20), the score at (13, 42), the
    # field (with its wall) at column 13, line 52, a square two cells; the snake and the wall are
    # cells in inverse video, which grid_text reads as ?
    press(8, 195)
    s.frames(60)
    press(12, 135 + 2 + 10 + 4)         # Games
    s.frames(100)
    for _ in range(2):                  # down, twice: Snake at the bottom of the left column
        press((24 + 40) * 4, 65 + 3 + 110 + 3)
        s.frames(50)
    press(28 * 4, 68 + 100 + 3)

    def snake_row(r):
        return grid_text(13, 52 + 7 * r, 52)

    for waited in range(120):
        s.frames(25)
        if line_text(13, 42, 5) == "Score":
            break
    s.frames(100)
    print("      (Snake showed its field %.1f s after the click)" % ((waited + 1) * 0.5))
    shot("snake")
    row = snake_row(8)
    check("Snake: the score, the field in its wall, the snake three squares long in the middle",
          line_text(13, 42, 26) == "Score 0   Best 0   Speed 1" and snake_row(0) == "?" * 52
          and row[:2] == "??" and row[22:28] == "??????" and row[28:50] == " " * 22 and row[50:] == "??",
          lambda: (line_text(13, 42, 30), snake_row(0), row))
    s.type("x")                         # a key starts it: food somewhere
    food = None
    for _ in range(20):
        s.frames(10)
        for r in range(1, 17):
            if "()" in snake_row(r):
                food = (r, snake_row(r).index("()"))
                break
        if food:
            break
    check("a key starts it: food on the field", food is not None, lambda: [snake_row(r) for r in range(18)])
    for waited in range(80):            # on to the right, into the wall: 11 squares at 160 ms
        s.frames(10)
        if snake_row(8)[48:50] == "??" and "?" * 20 in snake_row(9):
            break
    print("      (the snake hit the wall %.1f s after the start)" % ((waited + 1) * 0.2))
    shot("snakewall")
    check("it runs to the right into the wall: Game over across the field", snake_row(8)[48:50] == "??"
          and "?" * 20 in snake_row(9) and waited < 40, lambda: (waited, snake_row(8), snake_row(9)))
    s.type("y")                         # again: a new snake
    s.frames(100)
    row = snake_row(8)
    check("y: a new game, the snake back in the middle", row[22:28] == "??????" and row[28:50] == " " * 22,
          lambda: row)
    s.type("x")
    s.press(cpctest.K_UP)               # up, into the wall above (from the middle, a square or two
    for waited in range(80):            # on as the keys come in one message or in two: not on to
        s.frames(10)                    # the right wall at 48)
        if "??" in snake_row(1)[22:38]:
            break
    check("UP turns it: up to the top of the field", "??" in snake_row(1)[22:38],
          lambda: [snake_row(r) for r in range(10)])
    s.frames(100)
    s.type("n")                         # no more: the window goes
    for _ in range(40):
        s.frames(10)
        if line_text(13, 42, 5) != "Score":
            break
    check("n: no more, the window closed", line_text(13, 42, 5) != "Score", lambda: line_text(13, 42, 30))

    press(8, 195)
    press(12, 135 + 2 + 40 + 4)         # Leave the desktop
    for _ in range(40):
        s.frames(25)
        if s.cpc.mode == 2:
            break
    s.frames(100)
    ok = s.cpc.mode == 2 and until(s, "mail -H > /tmp/mh", "mh") and until(s, "grep Lunch /tmp/mh", "mh2")
    ok = ok and not until(s, "grep Test /tmp/mh", "mh3")
    check("left; the mailbox holds Lunch, read, and not the one deleted", ok, s.text)
    ok = until(s, "ls /tmp/web/c0 /tmp/web/c1 /tmp/web/index", "wc")
    check("Web's cache: the two pages, and its index; its own files gone",
          ok and not until(s, "ls /tmp/web/*t", "wc2"), s.text)
    print("desk: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
