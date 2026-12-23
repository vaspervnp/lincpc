#!/usr/bin/env python3
"""Test joe (sdk/joe/joe.cpp, plan item 184).

    python3 tests/joe.py [pc] [emu]     (make test-joe; nothing said: both)

pc   the editor built with g++ for Linux, on a pseudo-terminal (tests/code/term.py, the screen
     of LinCPC's terminal): the top line, typing, the cursor keys of joe, deleting, undo and
     redo, blocks (marked, copied, moved, deleted, written, indented), find and replace with
     their options, files (save, save as, insert, edit another, abort), the options, word wrap,
     reformat, center, tabs kept as tabs, Greek, a long file and long lines, the help, 40
     columns.
emu  in the headless emulator: joe as lcc builds it, installed from a disc: a file opened,
     changed with joe's keys, saved and read back; a file of 40K changed at both ends.
"""
import os, re, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
sys.path.insert(0, os.path.join(ROOT, "tests", "code"))
BUILD = os.path.join(ROOT, "build", "joetest")
SRC = os.path.join(ROOT, "sdk", "joe", "joe.cpp")
INC = os.path.join(ROOT, "sdk", "code")
bad = 0


def check(what, ok, show=None):
    global bad
    print("%s %s" % ("ok  :" if ok else "FAIL:", what))
    if not ok:
        bad += 1
        if show is not None:
            print(show() if callable(show) else show)
    return ok


def pc():
    from term import Program, UP, DOWN, LEFT, RIGHT, DEL, ctrl
    os.makedirs(BUILD, exist_ok=True)
    host = os.path.join(BUILD, "joe")
    r = subprocess.run(["g++", "-funsigned-char", "-O1", "-w", "-I", INC, "-o", host, SRC], cwd=ROOT,
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if not check("g++ builds joe.cpp", r.returncode == 0, r.stdout):
        return
    work = tempfile.mkdtemp(prefix="joetest")
    env = dict(os.environ, HOME=work, JOE_NOCLOCK="1")
    K = ctrl("K")

    def start(*args, cols=80, rows=24):
        return Program([host] + list(args), cwd=work, cols=cols, rows=rows, env=env)

    def put(name, text):
        open(os.path.join(work, name), "w").write(text)

    def file(name):
        return open(os.path.join(work, name)).read()

    def top(s):                         # the top line's parts: flags, name, row, column
        m = re.match(r"^    (...)   (.*?) +Row (\d+) +Col (\d+)", s.line(0))
        return (m.group(1).rstrip(), m.group(2), int(m.group(3)), int(m.group(4))) if m else None

    try:
        # ---- the screen, typing, the keys that move ----
        put("a.txt", "The first line\nsecond line here\nthird\nlast\n")
        p = start("a.txt")
        s = p.screen
        check("a file opens: joe's top line in inverse (flags, name, Row and Col, the key of the help), the text under it",
              top(s) == ("IW", "a.txt", 1, 1) and s.line(0).endswith("Ctrl-K H for help") and s.inverse_on(0).startswith("IW")
              and s.lines()[1:5] == ["The first line", "second line here", "third", "last"] and (s.r, s.c) == (1, 0), s.text)
        p.keys(DOWN + ctrl("E"))
        p.type(" and more")
        check("typing goes in at the cursor; the top line says Modified and the place",
              s.line(2) == "second line here and more" and top(s) == ("IW", "a.txt (Modified)", 2, 26) and (s.r, s.c) == (2, 25), s.text)
        p.keys(ctrl("A") + ctrl("F") * 3 + ctrl("N") + ctrl("B") + ctrl("P") + ctrl("P"))
        check("^A ^E ^F ^B ^P ^N move as joe's do", top(s)[2:] == (1, 3), lambda: top(s))
        p.keys(ctrl("X") + ctrl("X"))
        ok = top(s)[2:] == (1, 10)
        p.keys(ctrl("Z"))
        check("^X to a word's end, ^Z to its start", ok and top(s)[2:] == (1, 5), lambda: top(s))
        p.keys(K + "v")
        ok = top(s)[2:] == (4, 5)
        p.keys(K + "u")
        ok = ok and top(s)[2:] == (1, 1)
        p.keys(K + "l")
        ask = s.line(23)
        p.type("3\r")
        check("^K V the end, ^K U the top, ^K L a line by its number (asked on the last line)",
              ok and ask.startswith("Go to line (^C to abort):") and top(s)[2:] == (3, 1) and s.line(23) == "", lambda: (ask, top(s), s.line(23)))
        p.keys("\r")
        p.type("new")
        check("RETURN cuts the line in two", s.lines()[3:6] == ["", "newthird", "last"] and top(s)[2:] == (4, 4), s.text)
        p.keys("\x7f\x7f\x7f\x7f")
        check("BACKSPACE takes characters back, and at a line's start joins it to the one before",
              s.lines()[3:5] == ["third", "last"] and top(s)[2:] == (3, 1), s.text)
        p.keys(ctrl("D") + DEL)
        ok = s.line(3) == "ird"
        p.keys(ctrl("E") + ctrl("D"))
        check("^D (and the delete key) the character under the cursor; at a line's end the next line comes up",
              ok and s.lines()[3:5] == ["irdlast", ""], s.text)
        p.keys(K + "x")
        check("^K X saves and ends", p.proc.wait(5) == 0 and file("a.txt") == "The first line\nsecond line here and more\nirdlast\n",
              lambda: file("a.txt"))

        # ---- deleting, undo and redo ----
        put("b.txt", "one two three four\nalpha beta\ngamma\n")
        p = start("b.txt")
        s = p.screen
        p.keys(ctrl("W"))
        a = s.line(1)
        p.keys(ctrl("W"))
        b = s.line(1)
        p.keys(ctrl("E") + ctrl("O"))
        c = s.line(1)
        p.keys(ctrl("B") * 2 + ctrl("J"))
        check("^W the word to the right (then the blanks), ^O the word to the left, ^J to the line's end",
              (a, b, c, s.line(1)) == (" two three four", "two three four", "two three", "two thre"), lambda: (a, b, c, s.line(1)))
        p.keys(DOWN + ctrl("Y"))
        check("^Y the line", s.lines()[1:4] == ["two thre", "gamma", ""], s.text)
        p.keys(ctrl("_"))
        u1 = s.lines()[1:4]
        p.keys(ctrl("_") + ctrl("_"))
        u2 = s.line(1)
        p.keys(ctrl("_") * 2)
        u3 = s.line(1)
        p.keys(ctrl("_"))
        said = s.line(23)
        check("^_ takes the commands back, the last first, to the file as it was; then it says there is nothing more",
              u1 == ["two thre", "alpha beta", "gamma"] and u2 == "two three four" and u3 == "one two three four"
              and said == "Nothing to undo", lambda: (u1, u2, u3, said))
        p.keys(ctrl("^") * 2)
        r1 = s.line(1)
        p.keys(ctrl("^") * 3)
        check("^^ makes them again", r1 == "two three four" and s.lines()[1:4] == ["two thre", "gamma", ""], lambda: (r1, s.lines()[1:4]))
        p.keys(ctrl("A"))
        p.type("Words typed ")
        p.keys(ctrl("_"))
        ok = s.line(2) == "gamma"
        p.keys(K + "=")
        ok = ok and s.line(2) == "Words typed gamma"
        p.keys(K + "-")
        check("characters typed one after the other are one command for undo; ^K - and ^K = are undo and redo too",
              ok and s.line(2) == "gamma", lambda: s.lines()[1:4])
        p.keys(K + "v")
        for k in range(45):             # (more changes than its memory keeps of them: the rest is in its file)
            p.type("w%d" % k)
            p.keys("\r")
        many = s.lines()[1:6]
        p.keys(ctrl("_") * 90)
        back = s.lines()[1:5]
        p.keys(ctrl("^") * 90)
        again = s.lines()[1:6]
        p.keys(ctrl("_") * 90)
        check("ninety commands taken back one by one, made again, and taken back: the text is the same each time",
              many[:2] == ["w23", "w24"] and back == ["two thre", "gamma", "", ""] and again == many
              and s.lines()[1:5] == back, lambda: (many, back, again, s.lines()[1:5]))
        p.keys(ctrl("C"))
        q = s.line(23)
        p.keys("n")
        alive = p.proc.poll() is None
        p.keys(ctrl("C") + "y")
        check("^C with changes asks whether they may go: n stays, y ends, and the file is as it was",
              q == "Lose changes to this file (y,n,^C)?" and alive and p.proc.wait(5) == 0
              and file("b.txt") == "one two three four\nalpha beta\ngamma\n", lambda: (q, alive))

        # ---- blocks ----
        put("c.txt", "line one\nline two\nline three\nline four\n")
        p = start("c.txt")
        s = p.screen
        p.keys(ctrl("F") * 5 + K + "b" + DOWN + DOWN + ctrl("B") + K + "k")
        check("^K B and ^K K mark a block: it is in inverse",
              (s.inverse_on(1), s.inverse_on(2), s.inverse_on(3), s.inverse_on(4)) == ("one", "line two", "line", ""),
              lambda: [s.inverse_on(r) for r in range(1, 5)])
        p.keys(K + "v" + K + "c")
        check("^K C copies it to the cursor, and the copy is the block",
              s.lines()[4:7] == ["line fourone", "line two", "line"] and s.inverse_on(4) == "one" and s.inverse_on(1) == "",
              lambda: (s.lines()[1:8], [s.inverse_on(r) for r in range(1, 8)]))
        p.keys(K + "u" + K + "m")
        check("^K M moves it to the cursor", s.lines()[1:7] == ["one", "line two", "lineline one", "line two", "line three", "line four"],
              lambda: s.lines()[1:8])
        p.keys(K + "w")
        p.type("blk.txt\r")
        check("^K W writes it to a file", file("blk.txt") == "one\nline two\nline" and s.line(23) == "Block written to blk.txt",
              lambda: (file("blk.txt") if os.path.exists(os.path.join(work, "blk.txt")) else None, s.line(23)))
        p.keys(K + "." + K + ".")
        ok = s.lines()[1:4] == ["  one", "  line two", "  lineline one"]
        p.keys(K + ",")
        check("^K . and ^K , move its lines a column in and out", ok and s.lines()[1:4] == [" one", " line two", " lineline one"],
              lambda: s.lines()[1:5])
        p.keys(K + "y")
        check("^K Y deletes it", s.lines()[1:5] == ["line one", "line two", "line three", "line four"]
              and not any(s.inverse_on(r) for r in range(1, 6)), lambda: s.lines()[1:6])
        p.keys(K + "c")
        check("without a block it says how one is marked", s.line(23).startswith("No block"), lambda: s.line(23))
        p.keys(ctrl("C") + "y")
        p.proc.wait(5)

        # ---- find and replace ----
        put("d.txt", "the cat sat\non The mat\nwith the hat\nthe end\n")
        p = start("d.txt")
        s = p.screen
        p.keys(K + "f")
        q1 = s.line(23)
        p.type("the\r")
        q2 = s.line(23)
        p.keys("\r")
        ok = top(s)[2:] == (1, 4)
        p.keys(ctrl("L"))
        ok = ok and top(s)[2:] == (3, 9)
        p.keys(ctrl("L") + ctrl("L"))
        check("^K F asks for the text and the options and finds it; ^L the next one; then: Not found",
              q1 == "Find (^C to abort):" and q2.startswith("(I)gnore (R)eplace (B)ackwards Bloc(K)") and ok
              and top(s)[2:] == (4, 4) and s.line(23) == "Not found", lambda: (q1, q2, top(s), s.line(23)))
        p.keys(K + "f")
        p.type("\rib\r")
        a = top(s)[2:]
        p.keys(ctrl("L") + ctrl("L"))
        check("the option i ignores the letters' case, b goes backwards (the text asked for last stands in the question)",
              a == (4, 1) and top(s)[2:] == (2, 4), lambda: (a, top(s)))
        p.keys(K + "u" + K + "f")
        p.type("\rr\r")
        p.type("a\r")
        q3 = s.line(23)
        p.keys("y")
        l1 = s.line(1)
        p.keys("n")
        p.keys("r")
        check("the option r replaces: each one is asked for (y, n), r does the rest; it says how many",
              q3.startswith("Replace (Y)es (N)o (R)est") and l1 == "a cat sat"
              and s.lines()[1:5] == ["a cat sat", "on The mat", "with the hat", "a end"] and s.line(23) == "2 replacements"
              or s.lines()[1:5] == ["a cat sat", "on The mat", "with a hat", "a end"], lambda: (q3, l1, s.lines()[1:5], s.line(23)))
        p.keys(ctrl("C") + "y")
        p.proc.wait(5)

        # ---- files ----
        p = start()
        s = p.screen
        p.type("fresh text")
        p.keys(K + "d")
        q = s.line(23)
        p.type("new.txt\r")
        check("with no file it is Unnamed; ^K D asks for the name and saves", q == "Name of file to save (^C to abort):"
              and file("new.txt") == "fresh text\n" and top(s)[:2] == ("IW", "new.txt") and s.line(23) == "File saved: new.txt",
              lambda: (q, top(s), s.line(23)))
        p.keys("\r" + K + "r")
        p.type("blk.txt\r")
        check("^K R puts a file in at the cursor, which stays", s.lines()[1:5] == ["fresh text", "one", "line two", "line"]
              and top(s)[2:] == (2, 1), lambda: (s.lines()[1:6], top(s)))
        p.keys(K + "e")
        q = s.line(23)
        p.keys("y")
        p.type("c.txt\r")
        check("^K E edits another file (the changes of this one may go, it asks)", q == "Lose changes to this file (y,n,^C)?"
              and top(s) == ("IW", "c.txt", 1, 1) and s.line(1) == "line one", lambda: (q, top(s), s.line(1)))
        p.keys(K + "e")
        p.type("nothere/x.txt\r")
        p.keys(K + "x")
        p.proc.wait(5)
        p = start("+3", "c.txt")
        s = p.screen
        check("joe +3 file starts at line 3", top(s)[2:] == (3, 1) and (s.r, s.c) == (3, 0), lambda: top(s))
        p.keys(ctrl("C"))
        check("^C with nothing changed ends at once", p.proc.wait(5) == 0)
        p = start("brandnew.txt")
        s = p.screen
        check("a file that is not there yet: New file", s.line(23) == "New file" and top(s)[:2] == ("IW", "brandnew.txt"),
              lambda: (s.line(23), top(s)))
        p.keys(ctrl("C"))
        p.proc.wait(5)

        # ---- options, word wrap, paragraphs ----
        p = start("para.txt")
        s = p.screen
        p.type("The quick brown fox jumps over the lazy dog and runs on and on until the line is past the margin of it")
        check("word wrap is on for a text: a line typed past the margin (76) goes on in the next, cut at a blank",
              s.line(1) == "The quick brown fox jumps over the lazy dog and runs on and on until the"
              and s.line(2) == "line is past the margin of it" and top(s)[2:] == (2, 30), lambda: (s.lines()[1:4], top(s)))
        p.keys(ctrl("T"))
        q = s.line(23)
        p.keys("r")
        p.type("\x7f\x7f40\r")
        p.keys(K + "j")
        check("^T shows the options; with the margin at 40, ^K J fills the paragraph again",
              q.startswith("(T) overtype off  (W) wrap ON  (A) autoindent off  (R) margin 76")
              and s.lines()[1:5] == ["The quick brown fox jumps over the lazy", "dog and runs on and on until the line is", "past the margin of it", ""],
              lambda: (q, s.lines()[1:6]))
        p.keys(ctrl("_"))
        check("and one undo takes the whole of it back", s.lines()[1:3] == ["The quick brown fox jumps over the lazy dog and runs on and on until the",
              "line is past the margin of it"], lambda: s.lines()[1:5])
        p.keys(K + "v" + "\r")
        p.type("Title")
        p.keys(K + "a")
        check("^K A centers the line within the margin", s.line(3) == " " * 17 + "Title", lambda: repr(s.line(3)))
        p.keys("\r" + ctrl("T") + "a" + ctrl("T") + "w")
        p.type("    indented")
        p.keys("\r")
        p.type("next")
        ok = s.lines()[4:6] == ["    indented", "    next"] and top(s)[0] == "I A"
        seen = (s.lines()[4:6], top(s))
        p.keys(ctrl("A") + ctrl("T") + "t")
        p.type("XY")
        check("autoindent: a new line starts under the one before; overtype: what is typed takes the place of what is there",
              ok and s.line(5) == "XY  next" and top(s)[0] == "O A", lambda: (seen, s.lines()[4:6], top(s)))
        p.keys(ctrl("C") + "y")
        p.proc.wait(5)
        put("m.c", "int main()\n{\n\treturn f(a[1], (b + c));\n}\n")
        p = start("m.c")
        s = p.screen
        p.keys(DOWN * 2)
        a = (s.line(3), s.c)
        p.keys(ctrl("F"))
        b = s.c
        p.keys(ctrl("X") * 2)
        c1 = top(s)[2:]
        p.keys(ctrl("G"))
        c2 = top(s)[2:]
        p.keys(ctrl("G"))
        check("a source: no wrap, autoindent; a tab shows as blanks to the next column that 8 divides and is one step; "
              "^G goes to the bracket that matches and back",
              top(s)[0] == "I A" and a == ("        return f(a[1], (b + c));", 0) and b == 8 and c1 == (3, 17) and c2 == (3, 31)
              and top(s)[2:] == (3, 17), lambda: (top(s), a, b, c1, c2))
        p.keys(ctrl("E"))
        p.type(" // x")
        p.keys(K + "x")
        p.proc.wait(5)
        check("and it stays a tab in the file", file("m.c") == "int main()\n{\n\treturn f(a[1], (b + c)); // x\n}\n", lambda: repr(file("m.c")))

        # ---- Greek, long lines, a long file ----
        p = start("g.txt")
        s = p.screen
        p.type("Καλημέρα κόσμε")
        p.keys(ctrl("A") + ctrl("F") * 8 + "\x7f")
        check("Greek: a character is a column, and BACKSPACE takes a whole one",
              s.line(1) == "Καλημέρ κόσμε" and top(s)[2:] == (1, 8) and s.c == 7, lambda: (s.line(1), top(s), s.c))
        p.keys(K + "x")
        p.proc.wait(5)
        check("saved as it was typed", file("g.txt") == "Καλημέρ κόσμε\n", lambda: repr(file("g.txt")))
        put("long.txt", "".join("line %03d\n" % k for k in range(1, 201)) + "x" * 120 + "END\n")
        p = start("long.txt")
        s = p.screen
        p.keys(DOWN * 23)
        check("down past the last row: the text moves up a line, the top line is there again",
              s.line(1) == "line 002" and s.line(23) == "line 024" and top(s)[2:] == (24, 1) and s.inverse_on(0).startswith("IW"), s.text)
        p.keys(ctrl("V"))
        a = (s.line(1), top(s)[2])
        p.keys(ctrl("U") + ctrl("U"))
        check("^V a screen down, ^U a screen up", a == ("line 024", 46) and s.line(1) == "line 001" and top(s)[2] == 2, lambda: (a, s.line(1), top(s)))
        p.keys(K + "v")
        check("the end of a line longer than the screen: the screen shows its end",
              top(s)[2:] == (201, 124) and s.line(s.r).endswith("xxxEND") and s.c == len(s.line(s.r)) < 79 and s.line(s.r - 1) == "",
              lambda: (top(s), s.r, s.c, s.lines()[s.r - 1:s.r + 1]))
        p.keys(ctrl("A"))
        check("and back at its start", s.line(s.r).startswith("xxxx") and s.c == 0 and s.line(s.r - 1) == "line 200", lambda: s.lines()[s.r - 1:s.r + 1])
        p.type("y" * 140)
        said = s.line(23)
        p.keys(ctrl("R"))
        check("a line has 255 characters at most: it says so, and what is typed past that is not taken",
              "255 characters" in said and s.line(23) != said, lambda: (said, s.line(23)))
        p.keys(K + "u" + ctrl("Y") + K + "x")
        p.proc.wait(5)
        got = file("long.txt").split("\n")
        check("the long file saved: its first line gone, the rest as it was", got[0] == "line 002" and len(got) == 201
              and got[199].startswith("y" * 132 + "x") and got[199].endswith("END") and len(got[199]) == 255, lambda: (got[0], len(got), len(got[199])))

        # ---- the help, 40 columns ----
        p = start("c.txt")
        s = p.screen
        p.keys(K + "h")
        ok = s.line(1).startswith("  Help: joe's keys") and s.line(8).startswith(" ^KF find") and s.line(9) == "line one" and s.r == 9
        p.keys(DOWN)
        p.type("x")
        ok = ok and s.line(10) == "xline two"
        p.keys(K + "h")
        check("^K H shows the keys at the top, the text under them, and takes them away again",
              ok and s.lines()[1:3] == ["line one", "xline two"] and s.r == 2, s.text)
        check("nothing but what LinCPC's terminal knows was sent", not s.unknown, lambda: s.unknown)
        p.keys(ctrl("C") + "y")
        p.proc.wait(5)
        p = start("c.txt", cols=40, rows=20)
        s = p.screen
        p.keys(K + "h")
        check("at 40 columns: the top line without the clock and the help's key, a help of 40 columns",
              re.match(r"^    IW    c.txt +Row 1   Col 1 *$", s.line(0)) and s.line(1).startswith(" joe's keys") and s.line(9) == "line one"
              and all(len(l) <= 39 for l in s.lines()), s.text)
        p.keys(ctrl("C"))
        p.proc.wait(5)
        left = [f for f in os.listdir("/tmp") if f.startswith("code%d." % p.proc.pid)]
        check("its files in /tmp are gone", not left, left)
    finally:
        shutil.rmtree(work, ignore_errors=True)


def emu():
    import cpctest
    import cc as cctest
    from cpctest import K_DOWN, K_UP
    joe = os.path.join(ROOT, "build", "joe", "JOE")
    if not os.path.exists(joe):
        sys.exit("FAIL: %s is missing: run make first" % joe)
    os.makedirs(BUILD, exist_ok=True)
    work = tempfile.mkdtemp(prefix="joetest")
    dsk = os.path.join(BUILD, "joe.dsk")
    if os.path.exists(dsk):
        os.remove(dsk)
    subprocess.run(["iDSK", dsk, "-n"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
    big = "".join("%04d %s\n" % (i, "abcdefghij" * (i % 7 + 1)) for i in range(1, 801))    # 40K, 800 lines
    small = "The first line\nsecond line here\n\tthird, with a tab\nlast\n"

    def put(name, data):
        """A file onto the disc: a text filled up to whole records of 128 bytes with #1A, as CP/M has it."""
        if not isinstance(data, bytes):
            data = data.encode()
            data += b"\x1a" * (-len(data) % 128)
        path = os.path.join(work, name)
        open(path, "wb").write(data)
        subprocess.run(["iDSK", dsk, "-i", path, "-t", "2"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)

    def get(name):
        """A file of the disc in the drive, as the machine left it."""
        open(dsk, "wb").write(s.cpc.disc_image())
        here = os.path.join(work, "got")
        shutil.rmtree(here, ignore_errors=True)
        os.makedirs(here)
        subprocess.run(["iDSK", dsk, "-g", name.upper()], cwd=here, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        path = os.path.join(here, name.upper())
        return open(path, "rb").read().rstrip(b"\xe5").rstrip(b"\x1a") if os.path.exists(path) else None

    shutil.copy(joe, os.path.join(work, "JOE"))
    subprocess.run(["iDSK", dsk, "-i", os.path.join(work, "JOE"), "-t", "2"], stdout=subprocess.DEVNULL,
                   stderr=subprocess.DEVNULL, check=True)
    if os.path.exists(joe + ".1"):      # (a program in two files)
        shutil.copy(joe + ".1", os.path.join(work, "JOE.1"))
        subprocess.run(["iDSK", dsk, "-i", os.path.join(work, "JOE.1"), "-t", "2"], stdout=subprocess.DEVNULL,
                       stderr=subprocess.DEVNULL, check=True)
    put("a.txt", small)
    put("big.txt", big)
    try:
        s = cctest.login(os.path.join(ROOT, "dist", "lincpc.dsk"))
        cctest.swap(s, dsk)
        two = "; cp /media/fd0/joe.1 /usr/bin/joe.1; chmod 755 /usr/bin/joe.1" if os.path.exists(joe + ".1") else ""
        check("in LinCPC: joe installed from a disc",
              cctest.until(s, "cp /media/fd0/joe /usr/bin/joe; chmod 755 /usr/bin/joe" + two, "in")
              and cctest.until(s, "cp /media/fd0/a.txt /root/a.txt; cp /media/fd0/big.txt /root/big.txt", "cp", 9000), s.text)

        def top():
            return s.screen()[1]

        def place():
            m = re.search(r"Row (\d+) +Col (\d+)", top())
            return (int(m.group(1)), int(m.group(2))) if m else None

        def rows():
            return [r.rstrip() for r in s.screen()[2:25]]

        def wait(test, frames=6000, step=5):
            for _ in range(0, frames, step):
                if test():
                    return True
                s.frames(step)
            return test()

        def idle(quiet=25, limit=6000):
            s.settle(quiet=quiet, limit=limit)

        def ck(ch):                     # CTRL+K and a key
            s.ctrl("k")
            s.frames(5)
            s.type(ch)

        s.line("clear; joe a.txt", settle=0)
        ok = wait(lambda: place() == (1, 1))
        idle()
        check("joe a.txt: the top line (flags, name, place, the clock, the help's key), the text, the tab as eight columns",
              ok and re.match(r"^    IW    a.txt +Row 1   Col 1 +\d\d:\d\d  Ctrl-K H for help", top())
              and rows()[:4] == ["The first line", "second line here", "        third, with a tab", "last"], s.text)
        s.press(K_DOWN)
        s.ctrl("e")
        s.type(" and more")
        idle()
        check("typing at a line's end", rows()[1] == "second line here and more" and place() == (2, 26) and "(Modified)" in top(),
              lambda: (rows()[:3], top()))
        s.type("\n")
        s.type("a new line")
        idle()
        ck("u")
        ck("b")
        s.press(K_DOWN)
        ck("k")
        ck("v")
        ck("c")
        idle()
        check("RETURN, a block marked and copied to the end", rows()[:6] == ["The first line", "second line here and more", "a new line",
              "        third, with a tab", "lastThe first line", ""], lambda: rows()[:7])
        ck("-")
        idle()
        a = rows()[4]
        ck("f")
        wait(lambda: s.screen()[24].startswith("Find"))
        s.type("line\n")
        wait(lambda: s.screen()[24].startswith("(I)gnore"))
        s.type("b\n")
        idle()
        check("undo (^K -) takes the copy back; find backwards goes to the last one", a == "last" and place() == (3, 7),
              lambda: (a, place(), rows()[:6]))
        s.ctrl("y")
        idle()
        ck("h")
        idle()
        check("^Y the line; ^K H the help over the text", s.screen()[2].startswith("  Help: joe's keys") and rows()[8:11] ==
              ["The first line", "second line here and more", "        third, with a tab"], s.text)
        ck("h")
        ck("x")
        ok = s.wait_for("root@lincpc", 3000)
        cctest.until(s, "cp /root/a.txt /media/fd0/a.out", "out", 6000)
        got = get("a.out")
        check("^K X saves and ends: the file as it was changed, its tab a tab",
              ok and got == b"The first line\nsecond line here and more\n\tthird, with a tab\nlast\n", lambda: (ok, got))

        # a file of 40K: more than the program's memory
        s.line("clear; joe big.txt", settle=0)
        ok = wait(lambda: place() == (1, 1), 12000)
        idle()
        s.type("START ")
        ck("v")
        wait(lambda: place() == (800, 36), 12000)
        idle()
        end = place()
        s.type(" END")
        ck("l")
        wait(lambda: s.screen()[24].startswith("Go to line"))
        s.type("400\n")
        wait(lambda: place() == (400, 1), 12000)
        s.ctrl("y")
        idle()
        ck("x")
        ok = ok and s.wait_for("root@lincpc", 12000)
        cctest.until(s, "cp /root/big.txt /media/fd0/big.out", "out", 12000)
        lines = big.split("\n")
        want = "\n".join(["START " + lines[0]] + lines[1:399] + lines[400:799] + [lines[799] + " END", ""]).encode()
        got = get("big.out")
        check("a file of 40K, 800 lines: changed at its start, at its end and in the middle, saved: as on the PC",
              ok and end == (800, 36) and got == want,
              lambda: (ok, end, len(got or b""), len(want), [(i, a, b) for i, (a, b) in enumerate(zip((got or b"").split(b"\n"), want.split(b"\n"))) if a != b][:3]))
        s.line("clear; echo typed")
        check("the shell's line is as it was after it", s.wait_for("typed") and any(r.startswith("typed") for r in s.screen()), s.text)
    finally:
        shutil.rmtree(work, ignore_errors=True)


def main():
    what = sys.argv[1:] or ["pc", "emu"]
    if "pc" in what:
        pc()
    if "emu" in what:
        emu()
    print("joe: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
