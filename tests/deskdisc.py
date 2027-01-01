#!/usr/bin/env python3
"""Discs on the desktop (plan item 234), over a stand-in for dsk (tests/dsk/dsk.cpp): what it asks for, what it shows.

    python3 tests/deskdisc.py           (make test-deskdisc; the 1MB emulator)
"""
import os, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tests"))
sys.path.insert(0, os.path.join(ROOT, "tools"))
from rig1984 import check, done
from deskrig import Desk
BUILD = os.path.join(ROOT, "build", "deskdisc")
P, T = "deskdisc", "Discs"


def main():
    os.makedirs(BUILD, exist_ok=True)
    subprocess.run([sys.executable, "tools/lcc.py", "tests/dsk/dsk.cpp", "-o", BUILD + "/DSK", "--pages", "8"], cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
    D = "build/desk/"
    rig = Desk("discs", [(D + "DESKDSK", "/usr/bin/deskdisc"), (D + "DESKOPEN", "/usr/bin/deskopen"), (BUILD + "/DSK", "/usr/bin/dsk")], apps=[("sdk/desk/discs.app", "discs")], shots=BUILD + "/shot")
    check("everything is in its place", not rig.failed, rig.failed)
    say = lambda k: rig.label(T, k)
    asked = lambda: [l.strip() for l in rig.shell("cat /tmp/asked; echo; echo >/tmp/game.dsk", 100) if l.startswith(("read", "write", "format"))]
    rig.startx("1 0 2 1")
    rig.start("Discs")
    check("from the start menu", rig.wait(lambda: rig.shown(T), 80), rig.windows)
    rig.idle(P)
    rig.brim(P, "DESKDSK")
    rig.push(T, "Disc to file")
    rig.dialog("/tmp/game.dsk")
    check("a disc into a file: how far it is", rig.wait(lambda: say(0).startswith("Track 2") and "#" in say(1) and "." in say(1), 100), lambda: (say(0), say(1)))
    rig.shot("reads")
    rig.close(T)
    check("it does not close meanwhile", bool(rig.win(T)))
    check("and what came of it, on two lines", rig.wait(lambda: say(0) + "|" + say(1) == "40 tracks written and read back,|9 sectors with errors", 100), lambda: (say(0), say(1)))
    check("what dsk was asked", asked() == ["read /tmp/game.dsk"], asked)
    rig.push(T, "File to disc")
    rig.dialog("/tmp/game.dsk")
    rig.idle(P)
    check("before a disc is written it asks", say(1) == "in drive A. Go on?" and rig.push(T, "Cancel"), lambda: (say(0), say(1)))
    rig.idle(P)
    check("Cancel: nothing happens", say(0) == "" and asked() == ["read /tmp/game.dsk"], lambda: (say(0), asked()))
    rig.push(T, "Drive: A")
    rig.idle(P)
    rig.push(T, "File to disc")
    rig.dialog("/tmp/game.dsk")
    rig.idle(P)
    rig.shot("asks")
    rig.push(T, "Go on")
    rig.wait(lambda: say(0).startswith("40 tracks"), 200)
    check("Go on: in drive B", asked() == ["write -y -b /tmp/game.dsk"], asked)
    rig.push(T, "Empty SYSTEM disc")
    rig.idle(P)
    rig.push(T, "Go on")
    check("an empty disc; what went wrong is said", rig.wait(lambda: say(0) == "The disc is closed to writing", 200) and asked() == ["format -s -y -b"], lambda: (say(0), asked()))
    left = rig.margin(P, "DESKDSK", 16)
    check("its stack never came near its data: %d bytes untouched" % left, left > 150)
    rig.close(T, 100)
    check("closed, and nothing is left in /tmp", rig.wait(lambda: not rig.data(P), 60) and ".dd" not in " ".join(rig.shell("ls -a /tmp", 100)))
    return done("deskdisc")


if __name__ == "__main__":
    sys.exit(main())
