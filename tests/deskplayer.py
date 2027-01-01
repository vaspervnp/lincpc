#!/usr/bin/env python3
"""Player on the desktop (plan item 238): a folder's songs, one after the other, .ym, .pt3 and .mus; the chip is listened to.

    python3 tests/deskplayer.py         (make test-deskplayer; the 1MB emulator)
"""
import os, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tests"))
sys.path.insert(0, os.path.join(ROOT, "tools"))
from rig1984 import check, done
from deskrig import Desk
from playay import hears, here, paced, module
from ymtune import lzh, ym
BUILD = os.path.join(ROOT, "build", "deskplayer")
P, T = "deskplayer", "Player"


def main():
    os.makedirs(BUILD, exist_ok=True)
    f = paced(3000)
    files = {"ONE.YM": lzh(ym(f[:400], clock=1000000, name="The first", by="Nobody")), "TWO.PT3": module().song(),
             "FOUR.YM": lzh(ym(f[1000:3000], clock=1000000, name="The fourth one, whose name is long", by="Somebody else")),
             "BAD.YM": b"YM7!LeOnArD!" + bytes(200)}
    for n, b in files.items():
        open(os.path.join(BUILD, n), "wb").write(b)
    D = "build/desk/"
    here_ = lambda n: (BUILD + "/" + n, "/root/" + n.lower())
    rig = Desk("player", [(D + "DESKPLR", "/usr/bin/deskplayer"), (D + "DESKOPEN", "/usr/bin/deskopen"), ("build/PLAY", "/usr/bin/play"),
                          ("build/play/PLAYAY", "/usr/bin/playay"), ("build/play/YMOPEN", "/usr/bin/ymopen"), here_("ONE.YM"), here_("TWO.PT3"),
                          ("build/dawn.mus", "/root/three.mus"), here_("FOUR.YM"), here_("BAD.YM")],
               apps=[("sdk/desk/player.app", "player")], shots=BUILD + "/shot")
    check("everything is in its place", not rig.failed, rig.failed)
    s = rig.s
    line = lambda k: rig.label(T, k)
    lines = lambda: [line(k) for k in range(4)]
    loud = lambda: any(v & 31 for v in s.cpc.psg_regs()[8:11])
    rig.startx("1 0 2 1")
    rig.start("Player")
    check("from the start menu", rig.wait(lambda: rig.shown(T), 80), rig.windows)
    rig.idle(P)
    rig.brim(P, "DESKPLR")
    rig.shot("list")
    names = rig.items(T)
    check("the home directory's songs, all kinds", sorted(names) == ["bad.ym", "four.ym", "one.ym", "three.mus", "two.pt3"], names)
    order = {n: k for k, n in enumerate(names)}
    rig.push(T, "Then: next")
    rig.push(T, "Then: again")
    rig.choose(T, order["four.ym"])
    check("a line: reading, then it plays", rig.wait(lambda: line(2).startswith("Reading") or loud(), 200, 5) and rig.wait(loud, 400, 10), lines)
    r = hears(s, [here(x, 256) for x in f[1000:3000]], 300)
    print("      %d%% of its frames are heard, %d%% in their time, the latest %s ms late" % (100 * r[0], 100 * r[1], r[3]))
    check("  at its pace, with the desktop beside it", r[0] > .9 and r[1] > .75, r)
    rig.wait(lambda: line(3).startswith("#"), 40)
    check("  the name, cut; who made it; how far it is", line(0) == "The fourth one, whose name" and line(1) == "by Somebody else" and " of 0:40" in line(2) and "#" in line(3) and "." in line(3), lines)
    rig.shot("plays")
    rig.push(T, "Stop")
    check("Stop: silence", rig.wait(lambda: not loud(), 60) and line(2) == "" and line(3) == "", lines)
    rig.push(T, "Then: stop")
    # one after the other: the order is the folder's, so from the one before the .pt3 on
    seq = names[order["one.ym"]:]
    rig.choose(T, order["one.ym"])
    check("the next song: it is heard", rig.wait(lambda: line(0) == "The first" and "of 0:08" in line(2), 400, 10), lines)
    nxt = names[(order["one.ym"] + 1) % len(names)]
    title = {"two.pt3": "A module", "three.mus": "three.mus", "four.ym": "The fourth one, whose name", "bad.ym": "bad.ym"}
    if order["one.ym"] + 1 < len(names):
        check("  and after it the next of the list (%s)" % nxt, rig.wait(lambda: line(0) == title[nxt], 800, 25), lines)
    else:
        check("  the last of the list: silence", rig.wait(lambda: not loud() and line(2) == "", 800, 25), lines)
    rig.choose(T, order["three.mus"])
    check("one of Music's own", rig.wait(lambda: line(0) == "three.mus" and loud() and line(2).startswith("0:0"), 200, 10), lines)
    rig.choose(T, order["bad.ym"])
    rig.wait(lambda: line(0) == "bad.ym", 100, 5)
    nxt = names[order["bad.ym"] + 1] if order["bad.ym"] + 1 < len(names) else None
    check("one that cannot be played: that is said, or the next one plays", rig.wait(lambda: line(0) == (title.get(nxt, "The first") if nxt else "bad.ym") and (nxt or "not known" in line(2) + " " + line(3)), 400, 5), lines)
    rig.push(T, "Then: next")
    rig.push(T, "Then: again")
    rig.choose(T, order["bad.ym"])
    check("  and by itself", rig.wait(lambda: "a kind of .ym that is not known here" == line(2) + " " + line(3), 200, 5), lines)
    rig.push(T, "Then: stop")
    rig.push(T, "Then: next")
    rig.choose(T, order["two.pt3"])
    rig.wait(lambda: line(0) == "A module" and loud(), 200, 10)
    left = rig.margin(P, "DESKPLR", 16)
    check("its stack never came near its data: %d bytes untouched" % left, left > 150)
    rig.close(T, 100)
    n = sum(1 for _ in range(100) if s.frames(3) or loud())
    check("closed: the music goes on, round and round", rig.wait(lambda: not rig.data(P), 60) and n > 80, n)
    out = rig.shell("play -s; sleep 1; ls -a /tmp; ps", 300)
    check("play -s ends it, nothing is left in /tmp", not loud() and ".ay" not in " ".join(out) and ".playing" not in " ".join(out), out)
    # from Files, and from a command: a file, its folder is listed
    rig.shell("deskplayer /root/one.ym &", 300)
    check("with a song's name: its folder, and it plays", rig.wait(lambda: rig.shown(T) and line(0) == "The first" and loud(), 400, 10), lambda: (rig.windows(), lines()))
    rig.push(T, "Stop")
    rig.close(T, 100)
    return done("deskplayer")


if __name__ == "__main__":
    sys.exit(main())
