#!/usr/bin/env python3
"""The editor of boxes' rooms, and boxes with a file of rooms (plan item 239): keys go in, the screen and the file are read.

    python3 tests/boxedit.py         (make test-boxedit)
"""
import os, shutil, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
import games
from games import Game, solve, UP, DOWN, LEFT, RIGHT, ESC
import cpc
BUILD = os.path.join(ROOT, "build", "games")
RETURN, DEL = cpc.KEY_RETURN, cpc.KEY_DELETE

OTHERS = """; Somebody's rooms\r
\r
; The first
####\r
#@ #####\r
# $    #\r
#.##   #\r
########\r
\r
; Too wide
##########################
#@$.                     #
##########################

; pushes 3
#######
#@ $ .#
#######
; The last one, with a name that is long
  ####
###  #
#. $@#
######
"""


def letters(g, line=192):
    """what p_text has written on a line of the screen, by the font that it takes them from"""
    font = {bytes(g.cpc.read_ram(0x3C00 + c * 8, 8)): chr(c) for c in range(32, 127)}
    g.look()
    out = ""
    for col in range(20):
        rows = bytes(sum((g.pen(col * 4 + x, line + y, n) != 0) << (7 - 2 * x - n) for x in range(4) for n in range(2)) for y in range(8))
        out += font.get(rows, "?")
    return out.rstrip()


def main():
    global check

    def check(what, ok, show=None):     # (ok a function: it may take a while)
        if callable(ok):
            for _ in range(60):
                if ok():
                    break
                s.frames(5)
            s.frames(10)
            ok = ok()
        return games.check(what, ok, show)
    import cc as cctest
    import cpctest
    dsk = os.path.join(BUILD, "edit.dsk")
    shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
    cpctest.disc_remove(dsk, "FM", "NEOFETCH", "SERVICE", "CPK")
    open(os.path.join(BUILD, "OTHERS.BIN"), "wb").write(OTHERS.encode())
    for n in ("BOXES", "BOXEDIT", "OTHERS.BIN"):
        subprocess.run(["iDSK", dsk, "-i", os.path.join(BUILD, n), "-t", "2"], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    s = cctest.login(dsk)
    for n in ("boxes", "boxedit"):
        cctest.until(s, "cp /media/fd0/%s /usr/bin/%s; chmod 755 /usr/bin/%s" % (n, n, n), "cp")
    cctest.until(s, "cp /media/fd0/others.bin /root/o.box", "cq")

    # ---- a room from nothing
    g = Game(s, "boxedit", "ea")
    check("boxedit: an empty room", lambda: letters(g, 0).startswith("EDIT  1/ 1") and letters(g) == "H HELP  T TRY  S", lambda: (letters(g, 0), letters(g)))

    def keys(text, hold=4, gap=8):
        for k in text:
            g.tap({"^": UP, "v": DOWN, "<": LEFT, ">": RIGHT}.get(k, k), hold, gap)
    g.tap("t", 3, 8)
    check("T: what is missing is said: the player", lambda: letters(g) == "NO PLAYER YET", lambda: letters(g))
    g.tap("p", 3, 8)
    g.tap("t", 3, 8)
    check("  boxes", lambda: letters(g) == "NO BOXES YET", lambda: letters(g))
    keys(">b>>gv")
    g.tap("t", 3, 8)
    check("  a wall", lambda: letters(g) == "A WALL IS OPEN", lambda: letters(g))
    # around it: it stands on row 5, column 9 to 12; the walls of a room of 6 x 3
    keys(">w<w<w<w<w<w^w^w>w>w>w>w>wvw")
    s.frames(10)
    games.picture(s, "boxedit")
    keys("<<b")
    g.tap("t", 3, 8)
    check("  as many boxes as goals", lambda: letters(g) == "2 BOXES, 1 GOALS", lambda: letters(g))
    keys("b")
    g.tap("t", 3, 20)
    check("T: it is tried", lambda: letters(g, 0).startswith("ROOM  1  PUSH   0") and letters(g) == "U BACK R AGAIN ESC", lambda: (letters(g, 0), letters(g)))
    games.picture(s, "boxtry")
    for k in "dd":
        g.tap(k, 3, 6)
    s.frames(40)
    check("  done: how many pushes", lambda: letters(g) == "2 PUSHES: DONE" and letters(g, 0).startswith("EDIT  1/ 1  1 BOX"), lambda: (letters(g, 0), letters(g)))
    g.tap("m", 3, 8)
    for k in "my 1st":
        g.tap(k, 3, 6)
    g.tap(DEL, 3, 6)
    g.tap("s", 3, 6)
    check("M: its name, typed", lambda: letters(g) == "MY 1SS_", lambda: letters(g))
    g.tap(RETURN, 3, 10)
    # another one, taken away again; and one that is not finished
    g.tap("a", 3, 20)
    check("A: another room", lambda: letters(g, 0).startswith("EDIT  2/ 2  0 BOXES"), lambda: letters(g, 0))
    keys("pbp")
    g.tap("k", 3, 8)
    check("K asks", lambda: letters(g) == "TAKE IT AWAY? Y N", lambda: letters(g))
    g.tap("y", 3, 20)
    check("  and it is gone", lambda: letters(g, 0).startswith("EDIT  1/ 1") and letters(g) == "MY 1SS", lambda: (letters(g, 0), letters(g)))
    g.tap("s", 3, 30)
    check("S", lambda: letters(g) == "SAVED", lambda: letters(g))
    r = g.end()
    check("ESC: out, and how many there are", any("rooms.box has 1 room" in l for l in r), r)
    t = sh(s, "cat rooms.box; ls -a /tmp")
    check("the file", t[:5] == ["; MY 1SS", "; pushes 2", "######", "#@$ .#", "######"] and not any(".box" in l for l in t), t)
    g = Game(s, "boxes rooms.box", "eb")
    check("boxes plays it: its name, its pushes", lambda: letters(g) == "MY 1SS" and letters(g, 0) == "ROOM  1  PUSH   0/ 2", lambda: (letters(g, 0), letters(g)))
    for k in "dd":
        g.tap(k, 3, 6)
    s.frames(60)
    check("  and says when it is done", lambda: letters(g).strip() == "THAT WAS ALL", lambda: letters(g))
    r = g.end()
    check("  out", any("room 1 of 1, 1 solved" in l for l in r), r)

    # ---- the rooms of somebody else
    g = Game(s, "boxes o.box", "ec")
    check("a file of somebody else's: the first", lambda: letters(g) == "Somebody's rooms", lambda: letters(g))
    for k in solve("####/#@ #####/# $    #/#.##   #/########")[1]:
        g.tap(k, 3, 4)
    s.frames(60)
    g.tap(" ", 3, 60)
    check("  the one that is too wide is passed over", lambda: letters(g, 0) == "ROOM  2  PUSH   0/ 3", lambda: letters(g, 0))
    g.tap("n", 3, 60)
    check("  spaces before a row are outside", lambda: letters(g) == "The last one, with a", lambda: letters(g))
    games.picture(s, "boxlast")
    r = g.end()
    check("  three of them", any("room 3 of 3, 1 solved" in l for l in r), r)
    g = Game(s, "boxedit -l 2 o.box", "ed")
    check("the second one, to be changed", lambda: letters(g, 0).startswith("EDIT  2/ 3  1 BOX"), lambda: letters(g, 0))
    g.tap("m", 3, 8)
    g.tap("x", 3, 8)
    g.tap(RETURN, 3, 10)
    g.tap("n", 3, 30)
    check("  N: the next, unchanged", lambda: letters(g, 0).startswith("EDIT  3/ 3") and letters(g) == "The last one, with a", lambda: (letters(g, 0), letters(g)))
    g.tap(ESC, 3, 10)
    check("  ESC asks", lambda: letters(g) == "SAVE IT? Y N", lambda: letters(g))
    g.tap("y", 3, 10)
    s.wait_for("mark_ed=", frames=600)
    shutil.copy(dsk, dsk + ".x")
    got = sh(s, "cat o.box", 200)
    want = [l[:80].rstrip("\r") for l in OTHERS.replace("; pushes 3\n", "; X\n; pushes 3\n").split("\n")]
    check("only that room has changed in the file", len(got) > 17 and got[-18:] == [l for l in want if l.strip()][-18:], got)
    print("boxedit: %s" % ("all ok" if not games.bad else "%d FAILED" % games.bad))
    return games.bad != 0


def sh(s, cmd, n=60):
    s.line("clear; " + cmd, 0)
    s.frames(n)
    return [l.rstrip() for l in s.screen()[1:] if l.strip() and "root@lincpc" not in l]


if __name__ == "__main__":
    sys.exit(main())
