#!/usr/bin/env python3
"""Test Let's Go for Vrouves, the C# port of VrouvesCPC (sdk/vrouves), in the headless emulator.

    python3 tests/vrouves.py           (or: make test-vrouves)
    python3 tests/vrouves.py cpp       vrouves2, the same game in C++ (sdk/vrouves2): the same checks

The package comes from its own disc (dist/lincpc-vrouves.dsk) with cpk, as a user installs it,
and the game is played through its keys, the screen read back as bytes:

- the title: the big title and the picture of the village drawn, L (Greek and back) and D (the
  difficulty) change what they should;
- SPACE: stage 1, the village drawn over the whole playfield and the bars below it;
- a defender built where the cursor is (the funds go down), N calls the first wave (the status
  turns to GO!, and the invaders come down the road), short presses of a key that fall between two
  looks of the game at the keyboard counted all the same (the kernel keeps them: GFX_KEYS);
- ESC asks, a second ESC goes back to the title, ESC there ends the game: status 0, and it says
  the points of the best game (those of the wave called early);
- the high scores, built once more with -D HSTEST (as if a game had scored 9999, as VrouvesCPC's
  rasm -DHSTEST=1): the three letters picked with the cursor keys, the table saved in ~/.vrouves
  and shown, the new place in yellow.

It wants an emulator with a RAM expansion: CPCEMU_DIR=build/cpcemu576.
"""
import os, shutil, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cpctest
import cc as cctest

CPP = "cpp" in sys.argv[1:]
NAME = "vrouves2" if CPP else "vrouves"
BUILD = os.path.join(ROOT, "build", "vrouves2test" if CPP else "vrouves")
DISC = os.path.join(ROOT, "dist", "lincpc-vrouves.dsk")
SRC = ["Vrouves.cs", "Game.cs", "Draw.cs", "Title.cs", "Gen.cs"]
K_ESC, K_UP, K_DOWN, K_RIGHT = 0x03, 0x0B, 0x0A, 0x09   # (the emulator's key codes)
bad = 0


def check(what, ok, s=None):
    global bad
    print("%s %s" % ("ok:  " if ok else "FAIL:", what))
    if not ok:
        bad += 1
        if s is not None:
            s.screenshot(os.path.join(BUILD, "fail%d.png" % bad))
            print("      (the screen: %s)" % os.path.join(BUILD, "fail%d.png" % bad))
    return ok


def at(x, y):
    return ((y & 7) << 11) + (y >> 3) * 80 + x


def area(s, y0, y1, x0=0, x1=80):
    r = s.screen_ram()
    return bytes(r[at(x, y)] for y in range(y0, y1) for x in range(x0, x1))


def lit(s, y0, y1, x0=0, x1=80):
    """How many bytes of the area are not pen 0."""
    return sum(1 for b in area(s, y0, y1, x0, x1) if b)


def in_stage(s):
    return lit(s, 17, 18) == 80                 # the village: tiles from edge to edge


def press(s, key, frames=3):
    """A short press: shorter than a turn of the game's loop (GFX_KEYS remembers it)."""
    s.cpc.key_down(key)
    s.frames(frames)
    s.cpc.key_up(key)
    s.frames(4)


def wait(s, test, frames=3000, step=10):
    for _ in range(0, frames, step):
        if test():
            return True
        s.frames(step)
    return test()


def steady(s, y0, y1, frames=40):
    """The area as it is once nothing changes there for a while (a text written in full)."""
    a = area(s, y0, y1)
    while True:
        s.frames(frames)
        b = area(s, y0, y1)
        if b == a:
            return a
        a = b


def ended(s, mark):
    return any(l.startswith(mark + "=") for l in s.text().splitlines())


def main():
    os.makedirs(BUILD, exist_ok=True)
    if not os.path.exists(DISC):
        sys.exit("FAIL: no %s: run make games first" % DISC)
    # the high score build, on a disc of its own beside the boot disc's programs
    prog = os.path.join(BUILD, "VRTEST")
    if CPP:                                     # (lcc has no -D: a source that defines it and takes the game in)
        gen = os.path.join(ROOT, "build", "vrouves2")
        wrap = os.path.join(BUILD, "hstest.cpp")
        open(wrap, "w").write('#define HSTEST 1\n#include "vrouves2.cpp"\n')
        r = subprocess.run([sys.executable, os.path.join(ROOT, "tools", "lcc.py"), wrap, "-I", gen, "-I",
                            os.path.join(ROOT, "sdk", "vrouves2"), "-o", prog, "--pages", "80"],
                           capture_output=True, text=True)
    else:
        r = subprocess.run([sys.executable, os.path.join(ROOT, "tools", "lcs.py")]
                           + [os.path.join(ROOT, "sdk", "vrouves", f) for f in SRC]
                           + ["-o", prog, "--pages", "96", "--fast", "-D", "HSTEST"], capture_output=True, text=True)
    if not check("-D HSTEST builds the game" + (":\n" + r.stdout + r.stderr if r.returncode else ""),
                 r.returncode == 0):
        return 1
    hsdisc = os.path.join(BUILD, "hstest.dsk")
    if os.path.exists(hsdisc):
        os.remove(hsdisc)
    subprocess.run(["iDSK", hsdisc, "-n"], check=True, capture_output=True)
    files = [prog, prog + ".1"]
    if CPP:                                     # (as VR2: iDSK spoils the name of 8 letters and no type)
        shutil.copy(os.path.join(ROOT, "build", "games", "VROUVES2"), os.path.join(BUILD, "VR2"))
        files.append(os.path.join(BUILD, "VR2"))
    for f in files:
        if os.path.exists(f):
            subprocess.run(["iDSK", hsdisc, "-i", f, "-t", "2"], check=True, capture_output=True)

    s = cctest.login(os.path.join(ROOT, "dist", "lincpc.dsk"))
    check("cpk installs vrouves from its disc", cctest.cpk(s, "vrouves", disc=DISC), s)
    ok = cctest.until(s, "ls /usr/share/vrouves/stage20.dat /usr/share/vrouves/tiles.dat", "lsd")
    check("the data in /usr/share/vrouves", ok, s)
    if CPP:                                     # vrouves2 itself, from the test's disc
        cctest.swap(s, hsdisc)
        ok = cctest.until(s, "cp /media/fd0/vr2 /usr/bin/vrouves2", "c0") and \
            cctest.until(s, "chmod 755 /usr/bin/vrouves2", "c00")
        check("vrouves2 copied to /usr/bin", ok, s)

    # ---- the title ----
    s.line("clear; %s; echo vrq=$?" % NAME, settle=0)
    ok = wait(s, lambda: s.cpc.mode == 0 and lit(s, 40, 104) > 4000, 6000)
    check("the title: Mode 0, the picture of the village", ok, s)
    check("the big title in its 16 lines", lit(s, 10, 26) > 200, s)
    hint = steady(s, 181, 189)
    press(s, ord("l"))
    ok = wait(s, lambda: area(s, 181, 189) != hint, 1500)
    check("L: the title in Greek", ok, s)
    press(s, ord("l"))
    ok = wait(s, lambda: area(s, 181, 189) == hint, 1500)
    check("L again: in English", ok, s)
    dif = steady(s, 27, 35)
    press(s, ord("d"))
    ok = wait(s, lambda: area(s, 27, 35) != dif, 1500)
    check("D: another difficulty", ok, s)
    for _ in range(3):                          # (round to medium again: 3 lives; a press once the last
        now = steady(s, 27, 35)                 # one is done: two between two looks are one)
        press(s, ord("d"))
        wait(s, lambda: area(s, 27, 35) != now, 1500)
    ok = wait(s, lambda: steady(s, 27, 35) == dif, 1500)
    check("and round again", ok, s)

    # ---- stage 1 ----
    press(s, ord(" "))
    ok = wait(s, lambda: in_stage(s), 3000)
    check("SPACE: stage 1, the village over the playfield", ok, s)
    s.frames(200)
    check("the bars below it", lit(s, 184, 192) > 60, s)
    funds = area(s, 184, 192, 38, 46)
    for k in (K_DOWN, K_DOWN, K_RIGHT, K_RIGHT, K_RIGHT):   # from (7, 3) to (10, 5), beside the road
        press(s, k)
        s.frames(25)
    press(s, ord(" "))
    ok = wait(s, lambda: area(s, 184, 192, 38, 46) != funds, 1000)
    check("a Cretan built: the funds go down", ok, s)
    status = area(s, 184, 192, 66, 80)
    road = area(s, 28, 40)                      # where the road comes in at the top
    press(s, ord("n"))
    ok = wait(s, lambda: area(s, 184, 192, 66, 80) != status, 1000)
    check("N: the first wave, at once", ok, s)
    ok = wait(s, lambda: area(s, 28, 40) != road, 3000)
    check("the invaders come down the road", ok, s)
    s.frames(500)

    # ---- leaving ----
    press(s, K_ESC)
    banner = lambda: set(area(s, 88, 89)) == {0x03} and set(area(s, 90, 91, 10, 70)) <= {0x3C, 0x03}
    # (its frame in pen 8, a byte of 0x03 in Mode 0; inside, pen 6, 0x3C, and the text)
    ok = wait(s, banner, 500)
    check("ESC: the question, in the banner over the village", ok, s)
    steady(s, 88, 112)
    press(s, K_ESC)
    ok = wait(s, lambda: not in_stage(s) and lit(s, 10, 26) > 200, 3000)
    check("ESC again: the title", ok, s)
    s.frames(300)
    press(s, K_ESC)
    ok = wait(s, lambda: ended(s, "vrq"), 3000)
    lines = s.text().splitlines()
    best = [l for l in lines if l.startswith(NAME + ": ") and "points at best" in l]
    pts = int(best[0].split()[1]) if best else 0
    check("ESC on the title: the game ends with status 0", ok and "vrq=0" in lines, s)
    check("and says its best: %d points (the seconds of the wave called early)" % pts, pts > 0, s)

    # ---- the high scores (built with -D HSTEST) ----
    if not CPP:
        cctest.swap(s, hsdisc)
    ok = cctest.until(s, "cp /media/fd0/vrtest /tmp/vrt", "c1") and \
        (CPP or cctest.until(s, "cp /media/fd0/vrtest.1 /tmp/vrt.1", "c2")) and \
        cctest.until(s, "chmod 755 /tmp/vrt" + ("" if CPP else "; chmod 755 /tmp/vrt.1"), "c3")
    check("the HSTEST build copied", ok, s)
    cctest.until(s, "rm -f /root/.vrouves", "rmh")
    s.line("clear; /tmp/vrt; echo vrh=$?", settle=0)
    ok = wait(s, lambda: s.cpc.mode == 0 and lit(s, 114, 130, 34, 46) > 10, 6000)
    check("9999 points: the three letters to pick, big", ok, s)
    first = area(s, 114, 130, 34, 38)
    press(s, K_UP)                              # A -> the last of the letters
    ok = wait(s, lambda: area(s, 114, 130, 34, 38) != first, 500)
    check("UP: another letter", ok, s)
    def taken():                                # the game has looked at the press (GFX_PRESS takes
        return not any(s.cpc.read_ram(s.sym["KBD_HIT"], 10))    # the kernel's note of it)
    wait(s, taken, 500, 1)                      # (UP above: the letters' area changes before the game
    s.frames(10)                                # takes it, and a RIGHT in the same look was lost: a
    for _ in range(3):                          # change of the kernel's timing showed it, plan item 141)
        press(s, K_RIGHT)
        wait(s, taken, 500, 1)
        s.frames(20)
    ok = wait(s, lambda: lit(s, 58, 66) > 30 and lit(s, 114, 130, 34, 46) < 10, 2000)
    check("three times RIGHT: the table, the new score at the top", ok, s)
    s.frames(100)
    press(s, K_ESC)
    ok = wait(s, lambda: ended(s, "vrh"), 3000)
    check("ESC: the end", ok and "vrh=0" in s.text().splitlines(), s)
    ok = cctest.until(s, "ls -l /root/.vrouves", "lsh")
    row = [l for l in s.text().splitlines() if ".vrouves" in l and "ls" not in l]
    check("the table saved in ~/.vrouves (44 bytes)", ok and row and " 44 " in " %s " % row[0], s)

    print("%d failed" % bad if bad else NAME + ": all ok")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
