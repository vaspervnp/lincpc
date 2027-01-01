#!/usr/bin/env python3
"""Print on the desktop (plan item 233): File, Print of Notepad, Document and Spreadsheet, and its window.

    python3 tests/deskprint.py          (make test-deskprint; the 1MB emulator, whose printer port tests/print.py's
                                        printer reads)
"""
import ctypes, os, re, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tests"))
sys.path.insert(0, os.path.join(ROOT, "tools"))
from rig1984 import check, done
from deskrig import Desk
from print import escp, ghost, canon, lines, a_screen, not_as_dark
from mcp import disc_file
BUILD = os.path.join(ROOT, "build", "deskprint")
P = "desklp"


def main():
    os.makedirs(BUILD, exist_ok=True)
    open(BUILD + "/note.txt", "w", encoding="utf-8").write("Hello from Notepad\nΚαλημέρα κόσμε\n\tthe end\n")
    open(BUILD + "/paper.md", "w", encoding="utf-8").write("# A title\nSome **bold** text\n- an item\n")
    open(BUILD + "/p1.scr", "wb").write(a_screen(1))
    D = "build/desk/"
    rig = Desk("print", [(D + "DESKNOTE", "/usr/bin/desknote"), (D + "DESKLP", "/usr/bin/desklp"), (D + "DESKOPEN", "/usr/bin/deskopen"), ("build/print/LPR", "/usr/bin/lpr"),
                         ("build/print/LPJOB", "/usr/bin/lpjob"), ("build/print/glyphs", "/usr/share/lp/glyphs"), (D + "DESKCALC", "/usr/bin/deskcalc"),
                         (D + "DESKMD", "/usr/bin/deskmd"), (D + "DESKPNT", "/usr/bin/deskpaint"), (BUILD + "/p1.scr", "/root/p1.scr"), (BUILD + "/note.txt", "/root/note.txt"), (BUILD + "/paper.md", "/root/paper.md")],
               apps=[("sdk/desk/calc.app", "calc"), ("sdk/desk/print.app", "print"), ("sdk/desk/markdown.app", "markdown")], shots=BUILD + "/shot", dirs=["/usr/share/lp"])
    check("everything is in its place", not rig.failed, rig.failed)
    s = rig.s
    lib, h = sys.modules[type(s.cpc).__module__]._lib, s.cpc._h
    lib.cpcemu_printed.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_int]
    lib.cpcemu_busy.argtypes = [ctypes.c_void_p, ctypes.c_int]
    got = [b""]

    def printed(n=1, dots=False):                   # n jobs of the printer's, or what came
        b = ctypes.create_string_buffer(1 << 20)

        def more():
            k = lib.cpcemu_printed(h, b, 1 << 20)
            got[0] += b.raw[:k]
            return got[0].count(b"\x1b@") >= 2 * n
        rig.wait(more, 200)
        out, got[0] = got[0], b""
        return ([p if dots else lines(p) for p in escp(out)]) if out else []
    say = lambda k: rig.label("Print", k)
    rig.startx("1 0 2 1")
    # ---- Notepad
    rig.shell("cd /root; desknote note.txt &", 300)
    rig.wait(lambda: rig.shown("Notepad"), 80)
    rig.idle("desknote")
    s.type("Not saved. ")
    rig.idle("desknote")
    rig.menu("Notepad", 0, 4)
    check("Notepad: File, Print", rig.wait(lambda: rig.shown("Print") and say(1), 120), rig.windows)
    rig.idle(P)
    rig.brim(P, "DESKLP")
    rig.shot("notepad")
    check("what, and where to", say(0) == "File: note.txt" and say(1) == "To: the printer port (epson)", lambda: (say(0), say(1)))
    rig.push("Print", "Copies: 1")
    rig.idle(P)
    rig.push("Print", "Print")
    p = printed(2)
    want = [canon(l) for l in ("Not saved. Hello from Notepad", "Καλημέρα κόσμε", "the end", "note.txt 1")]
    check("two copies of the text as it is in the window", p == [want] * 2, p)
    check("and it says so", rig.wait(lambda: say(2) == "On its way to the printer", 60), lambda: say(2))
    rig.idle(P)
    rig.shot("printed")
    # ---- a PDF
    rig.push("Print", "PDF")
    rig.dialog("/tmp/note.pdf")
    check("a PDF", rig.wait(lambda: say(2) == "The PDF is made", 400), lambda: say(2))
    # ---- another printer
    rig.push("Print", "Printer")
    rig.wait(lambda: rig.shown("Printer"), 60)
    rig.idle(P)
    rig.shot("printer")
    rig.push("Printer", "epson")
    rig.idle(P)
    rig.push("Printer", "a4")
    rig.idle(P)
    s.type("\x7f" * 6 + "192.168.7.7\n")
    rig.idle(P)
    check("another printer, by its address", say(1) == "To: 192.168.7.7 (pcl)" and not rig.shown("Printer"), lambda: say(1))
    t = rig.shell("cat .lprc", 100)
    check("kept in ~/.lprc", "printer 192.168.7.7\ntype pcl\npaper letter" in "\n".join(t), t)
    rig.shell("rm .lprc", 100)
    left = rig.margin(P, "DESKLP", 18)
    check("its stack never came near its data: %d bytes untouched" % left, left > 150)
    rig.close("Print", 100)
    check("closed: the editor's copy is gone", rig.wait(lambda: not rig.data(P), 60) and ".pr0" not in " ".join(rig.shell("ls -a /tmp", 100)))
    rig.close("Notepad", 100)
    if rig.shown("Notepad"):
        rig.close("Notepad", 100)
    # ---- a printer that is off: what waits
    lib.cpcemu_busy(h, 1)
    rig.start("Print")
    rig.wait(lambda: rig.shown("Print") and say(1), 100)
    rig.idle(P)
    check("from the start menu: no file yet", say(0) == "File: none yet", lambda: say(0))
    rig.push("Print", "Print")
    rig.dialog("/root/paper.md")
    check("a file by the dialog", rig.wait(lambda: say(2) == "On its way to the printer", 400) and say(0) == "File: paper.md", lambda: (say(0), say(2)))
    s.frames(400)
    rig.idle(P)
    rig.shot("waits")
    # (the list's lines are in the desktop's bank: they are read from the picture by its own font)
    check("the list says that the printer is not ready", "not ready: paper.md" in listed(rig), lambda: listed(rig))
    rig.push("Print", "Away")
    rig.wait(lambda: say(2) == "Taken away", 200)
    rig.idle(P)
    check("Away: nothing waits", say(2) == "Taken away" and "Nothing waits" in listed(rig) and ".lp" not in " ".join(rig.shell("ls -a /tmp", 100)), lambda: (say(2), listed(rig)))
    lib.cpcemu_busy(h, 0)
    rig.push("Print", "Print")
    p = printed()
    check("Markdown, by its name", p == [[canon(l) for l in ("A title", "Some bold text", "• an item", "paper.md 1")]], p)
    rig.close("Print", 100)
    # ---- Spreadsheet
    rig.start("Spreadsheet")
    T = "Spreadsheet"
    rig.wait(lambda: rig.shown(T), 200)
    rig.idle("deskcalc")
    for _ in range(9):                  # (init's two pages lie over its first ones, but for when it has just run)
        s.press(0x81)
        if rig.wait(lambda: rig.brim("deskcalc", "DESKCALC"), 60, 1):
            break
    for _ in range(9):
        s.press(0x80)
    rig.idle("deskcalc")
    for l in (("Fruit", "Weight", "Price"), ("Apples", "12.5", "1.2"), ("Pears", "7", "=B2*C2"), ("", "=SUM(B2:B3)", "")):
        for c in l:
            s.type(c)
            s.type("\t")
            rig.idle("deskcalc")
        for k in (0x81, 0x82, 0x82, 0x82):
            s.press(k)
            rig.idle("deskcalc")
    rig.shot("sheet")
    before = rig.margin("deskcalc", "DESKCALC", 41)
    rig.menu(T, 0, 4)
    rig.wait(lambda: rig.shown("Print") and say(1), 200)
    rig.idle(P)
    rig.push("Print", "Print")
    p = printed()
    check("Spreadsheet: its cells as a table", p == [["Fruit Weight Price", "Apples 12.5 1.2", "Pears 7 15", "19.5", "text 1"]], p)
    left = rig.margin("deskcalc", "DESKCALC", 41)
    check("Spreadsheet's stack never came near its data: %d bytes untouched (%d before Print)" % (left, before), left > 100)
    # ---- Paint: its picture, as dark as its inks (tests/print.py has the same of lpr alone)
    rig.close("Print")
    rig.shell("cd /root; deskpaint p1.scr &", 300)
    rig.wait(lambda: rig.shown("Paint"), 200)
    rig.idle("deskpaint")
    rig.menu("Paint", 0, 4)
    rig.wait(lambda: rig.shown("Print") and say(1), 200)
    rig.idle(P)
    check("Paint: File, Print", say(0) == "File: p1.scr", lambda: (say(0), rig.windows()))
    rig.push("Print", "Print")
    p = printed(dots=True)
    check("the picture, as dark as its inks", len(p) == 1 and not not_as_dark(p[0], 4), lambda: (len(p), not_as_dark(p[0], 4)[:5] if p else None))
    # ---- the PDF, on the PC
    s.fkey(2)
    s.frames(100)
    subprocess.run(["iDSK", "out.dsk", "-n"], cwd=BUILD, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    rig.cctest.swap(s, os.path.join(BUILD, "out.dsk"))
    rig.shell("cp /tmp/note.pdf /media/fd0/note.pdf", 600)
    b = disc_file(s.cpc, "NOTE.PDF")
    open(BUILD + "/note.pdf", "wb").write(b[:b.rindex(b"%%EOF") + 6])
    g = ghost(BUILD + "/note.pdf", BUILD)
    check("the PDF reads as the text", [re.sub(" +", " ", x) for x in g[0]] == ["Not saved. Hello from Notepad", "Καλημέρα κόσμε", "the end", "note.txt 1"], g)
    return done("deskprint")


def listed(rig):                        # the lines of the window's list, as the desktop holds them
    e = rig.raw("Print")
    c = next(e[44 + 45 * k:89 + 45 * k] for k in range(e[2]) if e[44 + 45 * k] == 4)
    at = rig.data("desk") + rig.dsyms["g_items"] + c[7] * 24 * 22
    b = bytes(rig.s.cpc.read_ram(at, c[8] * 22))
    return [b[i:i + 22].split(b"\0")[0].decode("latin-1") for i in range(0, len(b), 22)]


if __name__ == "__main__":
    sys.exit(main())
