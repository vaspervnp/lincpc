#!/usr/bin/env python3
"""Test editmd and editmdcs, the Markdown editors (sdk/examples/editmd.cpp, editmd.cs), in the headless
emulator.

    python3 tests/editmd.py [cpp|cs] [--shot DIR]     (or: make test-editmd; both by default)

linpk installs the program from the apps disc (dist/lincpc-apps.dsk), and a Markdown file is typed into
it with the keys:
the lines on the screen, the line and column on the top line, DEL and CLR, a line that keeps the
indentation of the one before, a selection cut and pasted (^K ^X ^V), find, the menu (ESC), save,
and a question when the text has changed. The page (^P) is drawn in Mode 2: its rows are read back
from the screen (what is not bold or slanted reads as text), the marks are gone, a list has its
bullets and a code block is inverse; the cursor keys scroll it, RETURN comes back to the text as it
was. The file is read back (head), and opened again (^O). In a window, where there is no Mode 2, the
terminal shows the page. --shot keeps a picture of the page.

It wants an emulator with a RAM expansion: CPCEMU_DIR=build/cpcemu576.
"""
import os, shutil, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cpctest
from cpctest import K_UP, K_DOWN, K_LEFT, K_RIGHT, K_CLR
import cc as cctest

BUILD = os.path.join(ROOT, "build", "editmd")
PROGS = {"cpp": ("EDITMD", "editmd"), "cs": ("EDITMDCS", "editmdcs")}
bad = 0

DOC = ["# LinCPC notes", "", "Some **bold** and *slanted* text, `code` and a [link](http://x).",
       "- one", "- two", "1. first", "> a quote", "---", "```", "int x = 1;", "```", "The end."]
MORE = ["More text %d." % i for i in range(1, 21)]


def check(s, what, test, frames=1500, read=None):
    """Run until test(screen rows) holds."""
    global bad
    for _ in range(0, frames, 10):
        if test((read or (lambda: s.screen()))()):
            print("ok:   %s" % what)
            return True
        s.frames(10)
    bad += 1
    print("FAIL: %s" % what)
    print("\n".join((read or (lambda: s.screen()))()))
    return False


def key(s, k, times=1, wait=15):
    """A key: text, a key code of cpctest, or a control character (CTRL and a letter)."""
    for _ in range(times):
        if isinstance(k, str):
            s.type(k)
        elif 1 <= k <= 26 and k not in (9, 13):
            s.ctrl(chr(k + 96))
        else:
            s.press(k)
        s.frames(wait)


def hold(s, code, times=1):
    """A key held in the keyboard's matrix for a few frames, as the page in Mode 2 reads it (the
    emulator's codes: 0x0B up, 0x0A down, 0x0D RETURN)."""
    for _ in range(times):
        s.cpc.key_down(code)
        s.frames(6)
        s.cpc.key_up(code)
        s.frames(30)


# The rows of the screen: 0 is the console's status bar, 1 the editor's top line, 2-23 the text, 24
# the bottom line.
TOP, BOTTOM = 1, 24


def session(s, prog, shot):
    t = lambda r, n: r[n + 1]           # line n of the text on the screen (from 1, the top at the top)
    s.line("cd /tmp; %s notes.md" % prog)
    check(s, "the editor starts with a new file", lambda r: r[TOP].startswith(" editmd") and "notes.md" in r[TOP]
          and "line 1  col 1" in r[TOP] and "A new file" in r[BOTTOM])
    for line in DOC + MORE:             # (as fast as a person types: C# draws a screen in a second or so)
        s.type(line + "\n", pace=2 if prog == "editmd" else 6)
        s.settle(quiet=10 if prog == "editmd" else 60)
    check(s, "the text is on the screen, which follows the cursor", lambda r: r[23] == ""
          and r[22] == "More text 20." and "line 33  col 1" in r[TOP] and " * " in r[TOP])
    key(s, 20)                          # ^T: the top
    check(s, "^T: the top", lambda r: t(r, 1) == "# LinCPC notes" and t(r, 4) == "- one" and t(r, 12) == "The end."
          and "line 1  col 1" in r[TOP])
    key(s, K_DOWN, 11)
    key(s, 127)                         # DEL: the line end before the cursor
    check(s, "DEL joins two lines", lambda r: t(r, 11) == "```The end." and "line 11  col 4" in r[TOP])
    key(s, K_CLR)                       # CLR: the character under the cursor
    check(s, "CLR takes the one under the cursor", lambda r: t(r, 11) == "```he end.")
    key(s, "T")
    key(s, K_LEFT)
    key(s, 13)
    check(s, "RETURN breaks it again", lambda r: t(r, 11) == "```" and t(r, 12) == "The end.")
    key(s, K_UP, 7)
    key(s, 5)                           # ^E: the end of "- two"
    key(s, 13)
    key(s, "  - three")
    check(s, "a new line keeps the indentation", lambda r: t(r, 6) == "  - three")
    key(s, 13)
    check(s, "the next one too", lambda r: "line 7  col 3" in r[TOP])
    key(s, 127, 3)
    key(s, 1)                           # ^A
    key(s, K_RIGHT, 2)
    key(s, 11)                          # ^K: the selection starts
    key(s, 5)                           # ^E: and ends here
    check(s, "^K and the cursor select", lambda r: s.inverse()[7][2:9] == "#######")
    key(s, 24)                          # ^X
    check(s, "^X cuts", lambda r: t(r, 6) == "" and t(r, 7) == "1. first")
    key(s, K_DOWN)
    key(s, 5)
    key(s, " ")
    key(s, 22)                          # ^V
    check(s, "^V pastes", lambda r: t(r, 7) == "1. first - three")
    key(s, 127, 8)
    key(s, K_UP)
    key(s, 127, 3)
    check(s, "the line is gone again", lambda r: t(r, 6) == "1. first" and t(r, 5) == "- two")
    key(s, 20)                          # ^T: the top
    key(s, 6)                           # ^F
    s.line("quote")
    check(s, "^F finds", lambda r: "line 7  col 5" in r[TOP])
    key(s, 27)
    check(s, "ESC: the menu", lambda r: " N  New" in r[2] and " Q  Quit" in r[14])
    key(s, "i")
    check(s, "I: about", lambda r: "%s 1.0" % prog in r[BOTTOM] and t(r, 1) == "# LinCPC notes")
    key(s, 19)                          # ^S
    check(s, "^S saves", lambda r: "Saved" in r[BOTTOM] and " * " not in r[TOP])
    key(s, 20)                          # ^T
    key(s, K_DOWN, 2)
    key(s, 16)                          # ^P: the page, from the cursor's line
    first, top = (("rows 4-27 of 32", "rows 1-24 of 32") if prog == "editmd" else ("line 3 ", "line 1 "))
    check(s, "the page: from the cursor's line", lambda r: "PREVIEW  " + first in r[24], 3000)
    hold(s, 0x0B, 3)
    check(s, "the cursor keys scroll it: the marks are gone", lambda r: "LinCPC notes" not in "\n".join(r)
          and r[3].startswith("Some ") and "text, code and a ????." in r[3] and "**" not in r[3]
          and r[4] == " ? one" and r[6] == " 1. first" and r[7][1:] == " ? ?????"
          and "PREVIEW  " + top in r[24], 3000)
    if shot:
        s.screenshot(os.path.join(shot, "%s.ppm" % prog))
        print("the page: %s" % os.path.join(shot, "%s.ppm" % prog))
    inv = s.inverse()
    rows = s.screen()
    code = [i for i, l in enumerate(rows) if l == "int x = 1;"]
    check(s, "a code block is a band of inverse video, the bottom line too", lambda r: code
          and inv[code[0]] == "#" * 80 and inv[24] == "#" * 80, read=lambda: rows)
    hold(s, 0x0D)
    check(s, "RETURN: the text again", lambda r: t(r, 1) == "# LinCPC notes" and r[TOP].startswith(" editmd"))
    key(s, "x")
    key(s, 17)                          # ^Q
    check(s, "^Q asks when the text has changed", lambda r: "Save it?" in r[BOTTOM])
    key(s, "n")
    check(s, "n: the shell", lambda r: any(l.startswith("root@lincpc:/tmp#") for l in r))
    s.line("clear; head -n 14 notes.md")
    check(s, "the file holds the text", lambda r: r[1:15] == DOC[:2] + ["Some **bold** and *slanted* text, `code` and a "
          "[link](http://x)."] + DOC[3:] + ["More text 1.", "More text 2."])
    s.line("clear; %s" % prog)
    check(s, "without a name", lambda r: "(no name)" in r[TOP])
    key(s, 15)                          # ^O
    s.line("notes.md")
    check(s, "^O opens", lambda r: "notes.md" in r[TOP] and t(r, 3).startswith("Some **bold**"))
    key(s, 17)
    check(s, "^Q leaves at once when nothing changed", lambda r: any(l.startswith("root@lincpc:/tmp#") for l in r))


def window(s, progs):
    """In a window there is no Mode 2 for the page: the terminal shows it, with inverse video."""
    s.line("clear; xterm")
    s.frames(100)
    s.fkey(7)                           # desktop 1, where the window is
    s.frames(100)
    s.line("root")
    s.frames(40)
    s.line("lincpc")
    s.frames(150)
    for prog in progs:
        s.line("clear; cd /tmp; %s notes.md" % prog)
        check(s, "%s in a window" % prog, lambda r: any("line 1  col 1" in l for l in r))
        key(s, 16)
        check(s, "%s in a window: the page on the terminal" % prog, lambda r: any("PREVIEW" in l for l in r)
              and any("|LinCPC notes " in l.replace("+", "|") for l in r) and any("|============ " in l.replace("+", "|")
                                                                                   for l in r)
              and any(" o one" in l for l in r) and any("| a quote" in l for l in r)
              and any("Some bold and slanted" in l for l in r))
        key(s, 13)
        check(s, "%s in a window: RETURN, the text again" % prog, lambda r: any("# LinCPC notes" in l for l in r))
        key(s, 17)
        s.frames(100)
    s.line("exit")
    s.frames(100)
    s.fkey(1)
    s.frames(100)


def main():
    which = [a for a in sys.argv[1:] if a in PROGS] or list(PROGS)
    shot = sys.argv[sys.argv.index("--shot") + 1] if "--shot" in sys.argv else None
    apps = os.path.join(ROOT, "dist", "lincpc-apps.dsk")
    if not os.path.exists(apps):
        sys.exit("FAIL: no dist/lincpc-apps.dsk: run make apps first")
    os.makedirs(BUILD, exist_ok=True)
    dsk = os.path.join(BUILD, "editmd.dsk")
    shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
    s = cctest.login(dsk)
    ok = cctest.linpk(s, " ".join(PROGS[p][1] for p in which), disc=apps)
    print("%s linpk installs %s from the apps disc" % ("ok:  " if ok else "FAIL:", " and ".join(
        PROGS[p][1] for p in which)))
    if not ok:
        s.show("screen")
        return 1
    for p in which:
        s.line("clear; rm -f /tmp/notes.md")
        print("-- %s" % PROGS[p][1])
        session(s, PROGS[p][1], shot)
    window(s, [PROGS[p][1] for p in which])
    print("%d failed" % bad if bad else "all passed")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
