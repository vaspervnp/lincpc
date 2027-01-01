#!/usr/bin/env python3
"""Text adventures (plan item 250): sdk/story, an interpreter for the story files of Infocom's Z-machine.

    python3 tests/story.py [pc]         (make test-story; the 1MB emulator; pc: the first half alone)
    EMU1984=/path/to/1984 ... story.py  and a long story from the SD card of 1984's M4 Board

No story of Infocom's is in this repository, nor was one at hand. Ours are made by tools/mkstory.py: the adventure that the
package brings, and programs made at random (tests/story/zrand.py), whose output is held against that of another interpreter,
written for this in Python (tests/story/zref.py).
"""
import os, re, struct, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
for d in ("tests", "tools", "tests/story"):
    sys.path.insert(0, os.path.join(ROOT, d))
from rig1984 import check, done
import zbench, zrand, zref, zscreen
BUILD = os.path.join(ROOT, "build", "story")
WALK = open(os.path.join(ROOT, "tests", "story", "walk.txt")).read().splitlines()
PC = os.path.join(BUILD, "pc")


def reference(story, keys, limit=400000, name="l.sav"):
    z = zref.Z(story, keys, 7, limit)
    z.name = name
    return z, z.run()


def play(path, keys, frames=96, cwd=None):
    r = subprocess.run([PC, "-s", "7", path], input="\n".join(keys) + "\n", capture_output=True, text=True, errors="replace", timeout=100, cwd=cwd or BUILD,
                       env=dict(os.environ, FRAMES=str(frames)))
    return r.stdout, r.stderr


def one(n, v):                          # a story at random: None, or what differs
    big, frames = ((0, 96), (0, 30), (6000, 40), (20000, 27))[n % 4]
    d, keys = zrand.story(n, v, big)
    f = os.path.join(BUILD, "q%d.z%d" % (n, v))
    open(f, "wb").write(d)
    z, want = reference(d, keys)
    if z.why == "no end":
        os.unlink(f)
        return None
    got, err = play(f, keys, frames)
    os.unlink(f)
    if got == want and not err:
        return None
    k = next((i for i, (x, y) in enumerate(zip(got, want)) if x != y), min(len(got), len(want)))
    return n, v, got[max(0, k - 60):k + 60], want[max(0, k - 60):k + 60], err[:500]


def quetzal(b, story):                  # a kept game, read by its own rules: the memory, the frames, where it goes on
    assert b[:4] == b"FORM" and b[8:12] == b"IFZS" and struct.unpack(">I", b[4:8])[0] == len(b) - 8, (b[:12], len(b))
    at, out = 12, {}
    while at < len(b):
        n = struct.unpack(">I", b[at + 4:at + 8])[0]
        out[b[at:at + 4]] = b[at + 8:at + 8 + n]
        at += 8 + n + (n & 1)
    h = out[b"IFhd"]
    assert len(h) == 13 and h[:2] == story[2:4] and h[2:8] == story[0x12:0x18] and h[8:10] == story[0x1C:0x1E], h
    mem, k, c = bytearray(story[:story[14] << 8 | story[15]]), 0, out[b"CMem"]
    i = 0
    while i < len(c):
        if c[i]:
            mem[k] ^= c[i]
            k += 1
            i += 1
        else:
            k += c[i + 1] + 1
            i += 2
    assert k <= len(mem), (k, len(mem))
    st, frames, i = out[b"Stks"], [], 0
    while i < len(st):
        nl, nw = st[i + 3] & 15, struct.unpack(">H", st[i + 6:i + 8])[0]
        w = struct.unpack(">%dH" % (nl + nw), st[i + 8:i + 8 + 2 * (nl + nw)])
        frames.append(dict(pc=int.from_bytes(st[i:i + 3], "big"), loc=list(w[:nl]), st=list(w[nl:]), var=None if st[i + 3] & 16 else st[i + 4], argc=bin(st[i + 5]).count("1")))
        i += 8 + 2 * (nl + nw)
    frames[0]["var"] = None
    return bytes(mem), frames, int.from_bytes(h[10:13], "big")


def on_pc():
    os.makedirs(BUILD, exist_ok=True)
    r = subprocess.run(["g++", "-funsigned-char", "-fpermissive", "-w", "-g", "-fsanitize=address,undefined", "-o", PC, os.path.join(ROOT, "sdk", "story", "story.cpp")],
                       capture_output=True, text=True)
    if not check("it builds on the PC", r.returncode == 0, r.stderr[:2000]):
        return
    made = {}
    for v in (3, 4, 5, 8):
        r = subprocess.run([sys.executable, "tools/mkstory.py", "sdk/story/lastdisc.story", "build/story/l.z%d" % v], cwd=ROOT, capture_output=True, text=True)
        b = made[v] = open(BUILD + "/l.z%d" % v, "rb").read()
        z, want = reference(b, WALK)
        got, err = play("l.z%d" % v, WALK)
        check("The last disc in version %d, from its beginning to its end: both interpreters say the same (%d steps)" % (v, z.steps),
              got == want and not err and "60 points of 60, in 36 moves" in got and "Done." in got, (got[-300:], want[-300:], err[:500]))
        z, want = reference(b, WALK)
        try:                            # the game that was kept, taken up by the other one
            z = zref.Z(b, WALK[WALK.index("go up") + 3:], 7)
            z.back_to(quetzal(open(BUILD + "/t.sav", "rb").read(), b))
            z.branch(2) if v < 4 else z.store(2)
            t = z.run()
        except Exception as e:
            t = repr(e)
        check("  its kept game goes on in the other one, to the same end", t == want[want.rindex("Done.\n"):] and "60 points of 60" in t, (t[:500], want[want.rindex("Done.\n"):][:500]))
    with ThreadPoolExecutor(6) as ex:
        bad = [x for x in ex.map(lambda a: one(*a), [(n, v) for n in range(150) for v in (3, 4, 5, 8)]) if x]
    check("600 programs made at random, in little and in much memory: the same", not bad, bad[:2])
    junk = []
    for n, b in enumerate([b"", b"no story", bytes(64), bytes([3]) + bytes(63), bytes([5]) + b"\xff" * 2000, made[3][:3000], made[5][:900], bytes([6]) + made[5][1:], bytes([9]) + bytes(90)]):
        open(BUILD + "/junk.z5", "wb").write(b)
        got, err = play("junk.z5", ["look"] * 5)
        if err or "[story: " not in got:
            junk.append((n, got[-200:], err[:700]))
    import random
    rnd = random.Random(3)
    for n in range(300):                # bytes of a true story changed: it may say what it likes, but it ends, and touches only its own
        b = bytearray(made[(3, 5)[n & 1]])
        for _ in range(rnd.randrange(1, 12)):
            b[rnd.randrange(0 if n % 5 == 0 else 64, len(b))] = rnd.randrange(256)
        open(BUILD + "/junk.z5", "wb").write(b)
        try:
            r = subprocess.run(["timeout", "2", PC, "-s", "7", "junk.z5"], input="\n".join(WALK[:12]) + "\n", capture_output=True, text=True, errors="replace", cwd=BUILD)
            if r.stderr:
                junk.append((n, r.stdout[-200:], r.stderr[:900]))
        except subprocess.TimeoutExpired:
            junk.append((n, "no end"))
    check("files that are no stories, and 300 with bytes changed: no word from the sanitizers", not junk, (len(junk), junk[:1]))


RC = """export PATH=/bin:/sbin:/usr/bin
hostname lincpc
mount /mnt
sh /mnt/T.SH
"""


def on_1984(emu):                       # a story of 120K from the SD card, where such a one has to be
    import time
    from rig1984 import Rig
    with Rig(emu, "story", RC) as rig:
        rig.put("STORY", open(os.path.join(BUILD, "STORY"), "rb").read())
        b = zbench.wide()
        rig.put("WIDE.Z3", b)
        rig.put("GO.TXT", "go\n" * 5)
        rig.put("ONE.TXT", "go\n")
        rig.put("T.SH", "cp /mnt/STORY /usr/bin/story\nchmod 755 /usr/bin/story\necho > /mnt/S0.TXT\nstory /mnt/WIDE.Z3 < /mnt/ONE.TXT > /tmp/o1\necho > /mnt/S1.TXT\n"
                "story /mnt/WIDE.Z3 < /mnt/GO.TXT > /tmp/o5\necho > /mnt/S5.TXT\ncp /tmp/o5 /mnt/OUT.TXT\necho > /mnt/DONE.TXT\n")
        rig.boot()
        ok = rig.wait("S0", 200)
        t = [time.time()]
        for n in ("S1", "S5"):
            ok = ok and rig.wait(n, 300)
            t.append(time.time())
        ok = ok and rig.wait("DONE", 60)
        want = reference(b, ["go"] * 5)[1]
        got = rig.read("OUT").replace("\r", "")
        check("in 1984, a story of %dK on the SD card: as on the PC" % (len(b) >> 10), ok and got.rstrip("\0") == want, (got[-300:], want[-300:]))
        turn = ((t[2] - t[1]) - (t[1] - t[0])) / 4
        check("  a turn of 4,000 instructions in 120 places of it: %.1f s" % turn, turn < 25, t)


def main():
    if "cpc" in sys.argv[1:] and os.path.exists(PC):    # (the second half alone)
        for v in (3, 5):
            subprocess.run([sys.executable, "tools/mkstory.py", "sdk/story/lastdisc.story", "build/story/l.z%d" % v], cwd=ROOT, capture_output=True)
    else:
        on_pc()
    if "pc" in sys.argv[1:]:
        return done("story")
    from deskrig import Desk, symbols
    put = lambda n, b: open(os.path.join(BUILD, n), "wb" if isinstance(b, bytes) else "w").write(b)
    files = [("build/story/STORY", "/usr/bin/story"), ("build/utils/DIFF", "/usr/bin/diff"), ("build/desk/DESKFILE", "/usr/bin/deskfiles"), ("build/story/lastdisc.z3", "/usr/share/story/lastdisc.z3")]
    put("walk.txt", "\n".join(WALK) + "\n")       # (.txt: the rig pads the others to 128 bytes)
    files.append(("build/story/walk.txt", "/root/walk"))
    for v in (3, 5):
        put("want%d.txt" % v, reference(open(BUILD + "/l.z%d" % v, "rb").read(), WALK)[1])
        files += [("build/story/l.z%d" % v, "/root/l.z%d" % v), ("build/story/want%d.txt" % v, "/root/want%d" % v)]
    rnd = []
    for k in range(12):
        v, n = (3, 4, 5, 8)[k % 4], 1000 + k
        while True:
            d, keys = zrand.story(n, v, (0, 0, 15000, 30000)[k % 4] if k > 3 else 0)
            z, t = reference(d, keys, 3000)
            if z.why == "quit":
                break
            n += 100
        put("e%d.z%d" % (k, v), d)
        put("k%d.txt" % k, "\n".join(keys) + "\n")
        put("r%d.txt" % k, t)
        files += [("build/story/e%d.z%d" % (k, v), "/root/e%d.z%d" % (k, v)), ("build/story/k%d.txt" % k, "/root/k%d" % k), ("build/story/r%d.txt" % k, "/root/r%d" % k)]
        rnd.append((k, v))
    put("wide.z3", zbench.wide(3, 170))     # (a file of the RAM file system has 64K at most)
    put("sums.z3", zbench.sums())
    put("screen.z5", zscreen.build())
    files += [("build/story/" + n, "/root/" + n) for n in ("wide.z3", "sums.z3", "screen.z5")]
    rig = Desk("story", files, apps=[("sdk/desk/apps/files", "files"), ("sdk/story/story.app", "story")], shots=BUILD + "/shot", dirs=["/usr/share/story"])
    check("everything is in its place", not rig.failed, rig.failed)
    s = rig.s
    lines = lambda: [l.rstrip() for l in s.screen()]
    last = lambda: ([l for l in lines() if l] or [""])[-1]

    def go(cmd, prompt, n=3000):        # what a command takes until this is the last line, in seconds
        s.type(cmd + "\n", 3)
        t = 0
        while t < n and not (t > 4 and last() == prompt):
            s.frames(1)
            t += 1
        return t / 50
    for v in (3, 5):
        ok = rig.until("story -s 7 l.z%d < walk > out%d" % (v, v), "a%d" % v, 30000)
        check("The last disc, version %d, on the machine: as on the PC" % v, ok and rig.until("diff out%d want%d" % (v, v), "b%d" % v), s.text)
    bad = []
    for k, v in rnd:
        if not rig.until("story -s 7 e%d.z%d < k%d > o%d" % (k, v, k, k), "c%d" % k, 20000) or not rig.until("diff o%d r%d" % (k, k), "d%d" % k):
            bad.append((k, v, lines()))
    check("12 programs at random, 6 of them with more memory than there is room for: the same", not bad, bad[:2])
    # its stack: behind its data comes its heap, to the last of its blocks
    low = []
    for cmd in ("story -s 7 l.z5 < walk > /dev/null", "story -s 7 e%d.z%d < k%d > /dev/null" % (rnd[7][0], rnd[7][1], rnd[7][0])):
        rig.deep(cmd, "story", "../story/STORY", 96)
        low.append(rig.low)
    s.line("clear", settle=20)
    go("story l.z5", ">")
    sy = symbols(BUILD + "/STORY.map")
    base = rig.data("story")
    top = s.word(base + sy["g_fr"]) + 256 * s.word(base + sy["g_nf"])
    left = [x - top if x else None for x in low]
    check("its stack has never come to its heap (%s bytes left), which has %d blocks" % (left, s.word(base + sy["g_nf"])), all(x and x > 300 for x in left), (low, top))
    # played by hand
    t = [go(c, ">") for c in ("look", "x letter", "n", "move pot", "take key", "open door", "n")]
    check("a turn of the game: %.1f s at most" % max(t), max(t) < 2.5, t)
    s.press(0x80)                       # (the line before, by the cursor key)
    s.frames(50)
    check("the cursor key brings the last line", last() == ">n", last())
    s.type("\x7f", 5)
    go("quit", "[A key ends it]")
    s.type(" ")
    s.frames(50)
    for f, what in (("sums", "8,000 instructions"), ("wide", "4,000, all over a story of 60K")):
        s.line("clear", settle=20)
        a = go("story %s.z3" % f, ">")
        t = go("go", ">")
        check("%s: %.1f s (it begins in %.1f)" % (what, t, a), t < (5 if f == "sums" else 11))
        s.ctrl("c")
        s.frames(100)
    # the screen
    s.line("clear", settle=20)
    s.type("story screen.z5\n")
    rig.wait(lambda: last().endswith("key:"), 60)
    l = lines()[1:]
    check("an upper window of three lines", l[0] == "TOP LEFT" and l[1] == " " * 29 + "middle" and l[2] == " " * 69 + "right" and l[3] == "Below. A key:", l[:5])
    rig.shot("upper")
    s.type("q")
    rig.wait(lambda: last().endswith("Another:"), 20)
    s.press(0x80)
    rig.wait(lambda: last().startswith("Timed:"), 60, 2)
    l = lines()[1:]
    text = "\n".join(l)
    check("keys: a letter, the cursor key; a box stays when its window has gone", "113 Another: 129" in text and "A box of words" in text, l)
    rig.wait(lambda: "[MORE]" in last(), 60)
    check("a read with a time, and the page stops when it is full", last() == "[MORE]" and any("Timed: ... gave 0" in l for l in lines()), lines())
    rig.shot("more")
    for _ in range(3):
        if last() == "[MORE]":
            s.type(" ")
            s.frames(100)
    check("the line stays on top when the rest has moved", lines()[1] == "TOP LEFT" and last() == "Type:", lines())
    go("hello there", "[A key ends it]")
    check("a line of 11 letters", any("13 letters 11" in l for l in lines()), lines())
    s.type(" ")
    s.frames(50)
    # from the desktop, which gives it the whole screen
    rig.startx()
    rig.start("The last disc")
    check("from the start menu, on the whole screen", rig.wait(lambda: rig.data("story") and any("THE LAST DISC" in l for l in lines()), 120), lines)
    rig.shot("desk")
    go("quit", "[A key ends it]")
    s.type(" ")
    check("  and back", rig.wait(lambda: not rig.data("story") and s.cpc.mode == 1, 100), lambda: s.cpc.mode)
    emu = os.environ.get("EMU1984")
    if emu and os.path.exists(os.path.join(emu, "1984.exe")):
        on_1984(emu)
    else:
        print("(1984: EMU1984 is not set)")
    return done("story")


if __name__ == "__main__":
    sys.exit(main())
