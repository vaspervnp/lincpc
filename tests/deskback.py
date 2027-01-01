#!/usr/bin/env python3
"""Backups on the desktop (plan item 246): one made, its files looked through, one put back.

    python3 tests/deskback.py           (make test-deskback; the 1MB emulator: no SD card, so they go to /root/bk)
"""
import os, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tests"))
sys.path.insert(0, os.path.join(ROOT, "tools"))
from rig1984 import check, done
from deskrig import Desk, UP, DOWN
BUILD = os.path.join(ROOT, "build", "deskback")
P, T = "deskback", "Backups"


def main():
    os.makedirs(BUILD, exist_ok=True)
    open(BUILD + "/conf.txt", "w", newline="").write("what /home /etc\nto /root/bk\nkeep 2\n")
    open(BUILD + "/a.txt", "w", newline="").write("the first text\n")
    D = "build/desk/"
    rig = Desk("back", [(D + "DESKBACK", "/usr/bin/deskback"), ("build/utils/BACKUP", "/usr/bin/backup"), (BUILD + "/conf.txt", "/etc/backup.conf"), (BUILD + "/a.txt", "/home/cpc/a.txt")],
               apps=[("sdk/desk/backups.app", "backups")], shots=BUILD + "/shot")
    check("everything is in its place", not rig.failed, rig.failed)
    s = rig.s
    say = lambda: rig.label(T, 1)
    rows = lambda: [" ".join(r.replace("~", " ").split()) for r in rig.text(T)]
    full = lambda: [r for r in rows() if r]
    rig.startx("1 0 2 1")
    rig.start("Backups")
    check("from the start menu", rig.wait(lambda: rig.shown(T), 80), rig.windows)
    check("there are none yet", rig.wait(lambda: say().startswith("No backups in"), 60), lambda: (say(), rows()))
    rig.brim(P, "DESKBACK")
    rig.push(T, "Back up now")
    check("how far it is", rig.wait(lambda: say().endswith("...") and say()[0] in "/R", 100, 10), say)
    check("one is made", rig.wait(lambda: say() == "Made, read back and right", 200) and len(full()) == 1 and " files " in full()[0] and full()[0].endswith("K"), lambda: (say(), rows()))
    rig.shot("made")
    rig.cell(T, 0, 5)
    check("a click opens it: its files", rig.wait(lambda: "its files" in rig.label(T, 0) and any(r.endswith("/etc/passwd") for r in full()), 120), lambda: (say(), rows()))
    n = len(full())
    rig.shot("files")
    s.type("a.tx\n", 6)
    check("a part of a path", rig.wait(lambda: say().startswith("1 file") and len(full()) == 1, 80) and full()[0].endswith("/home/cpc/a.txt") and rig.label(T, 0).endswith("with: a.tx"), lambda: (n, say(), rows()))
    rig.shell("echo spoiled > /home/cpc/a.txt", 100)
    rig.push(T, "Put back")
    rig.idle(P)
    check("it asks first", say() == "This file over today's?", say)
    rig.push(T, "Cancel")
    rig.idle(P)
    check("Cancel: nothing happens", "spoiled" in " ".join(rig.shell("cat /home/cpc/a.txt", 100)))
    rig.push(T, "Put back")
    rig.idle(P)
    rig.push(T, "Go on")
    check("Go on: it is back", rig.wait(lambda: say() == "1 put back", 80) and "the first text" in " ".join(rig.shell("cat /home/cpc/a.txt", 100)), say)
    s.cpc.key(0x42) if False else s.type("\x1b", 6)
    rig.wait(lambda: say().startswith(("2", "1")) and len(full()) > 1, 100)
    check("ESC: all its files again", len(full()) > 1 and rig.label(T, 0).endswith("its files"), lambda: (rig.label(T, 0), rows()))
    rig.push(T, "All backups")
    check("and the backups", rig.wait(lambda: rig.label(T, 0) == "The backups there are" and say() == "1 backup", 100), lambda: (rig.label(T, 0), say()))
    for _ in range(2):
        rig.push(T, "Back up now")
        rig.wait(lambda: say().endswith("..."), 40, 5)
        rig.wait(lambda: say() == "Made, read back and right", 200)
    check("two are kept, as the settings say, the last one first", len(full()) == 2 and sorted(l for l in " ".join(rig.shell("ls /root/bk", 100)).split() if l.endswith(".zip"))[0][6:] == "b.zip", rows)
    rig.push(T, "Put back")
    rig.idle(P)
    check("all of one: it says so", say() == "ALL its files over today's?", say)
    rig.push(T, "Go on")
    check("and does it", rig.wait(lambda: say().endswith("put back") and say()[0].isdigit(), 200), say)
    left = rig.margin(P, "DESKBACK", 21)
    check("its stack never came near its data: %d bytes untouched" % left, left > 150)
    rig.close(T, 100)
    check("closed, and nothing is left in /tmp", rig.wait(lambda: not rig.data(P), 60) and ".b" not in " ".join(rig.shell("ls -a /tmp", 100)))
    left = rig.deep("backup", "backup", "../utils/BACKUP", 41)
    check("backup: %s bytes of its stack untouched" % left, left and left > 150)
    left = rig.deep("for i in /root/bk/*.zip; do backup -d /tmp -r $i; done", "backup", "../utils/BACKUP", 41)
    check("backup -r: %s bytes of its stack untouched" % left, left and left > 150)
    return done("deskback")


if __name__ == "__main__":
    sys.exit(main())
