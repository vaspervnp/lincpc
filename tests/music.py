#!/usr/bin/env python3
"""Test the music (plan item 201): sdk/include/music.h, play, the desktop's tracker deskmusic.

    python3 tests/music.py [SHOTS]      (or: make test-music; the 1MB emulator)

First the engine alone, on the PC over a model of the system's note queues (tests/music/sim.cpp):
what the chip gets, frame by frame, against what the song and its instruments say it must be,
worked out here from the bytes of the song; songs made at random, a program that comes late, an
effect over a tune. Then on the CPC: the AY's registers in the emulator against the same.
"""
import os, random, re, shutil, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mkmus
BUILD = os.path.join(ROOT, "build", "music")
PER = (1911, 1804, 1703, 1607, 1517, 1432, 1351, 1276, 1204, 1136, 1073, 1012)
bad = 0


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        bad += 1
        if show is not None:
            print(show() if callable(show) else show)
    return ok


def model(b, frames):
    """what must be heard: a list of frames, each three voices: period (0: no tone), noise, volume"""
    tempo, npos, loop = b[4], b[5], b[6]
    ins = [b[32 + 16 * k:48 + 16 * k] for k in range(15)]
    order, pats = b[272:272 + npos], b[272 + npos:]
    out = []
    st = [dict(note=0, vol=0, ins=0, age=0) for _ in range(3)]
    pos = row = tick = 0
    while len(out) < frames:
        if not tick:
            for ch in range(3):
                n, x = pats[order[pos] * 192 + row * 6 + ch * 2:][:2]
                v = st[ch]
                if x & 15:
                    v["ins"] = (x & 15) - 1
                if n:
                    v.update(note=0 if n == 255 else n, vol=ins[v["ins"]][8], age=0)
                if x >> 4:
                    v["vol"] = x >> 4
        fr = []
        for v in st:
            name, vol, att, fade, noise, hit, slide, arp, etc = (lambda i: (i[:8],) + tuple(i[8:]))(ins[v["ins"]])
            age, note, lv = v["age"], v["note"], v["vol"]
            if age < 2 * att:
                lv = max(1, lv * (age // 2 + 1) // (att + 1)) if lv else 0
            elif fade:
                lv -= (age - 2 * att) // fade
            nz = noise & 31 if (noise & 31) and (not hit or age < hit) else 0
            if noise & 128 and not nz:
                lv = 0
            per = 0
            if note and lv > 0 and not noise & 128:
                sp, vib = etc & 15 or 1, etc >> 4
                off = 0
                if arp:
                    note += [0, arp >> 4, arp & 15][age // sp % (3 if arp & 15 else 2)]
                elif vib and not slide:
                    m = age % 12
                    off = vib * (m if m < 3 else 6 - m if m < 9 else m - 12)
                while note > 96:
                    note -= 12
                per = (PER[(note - 1) % 12] >> (note - 1) // 12) + off
                if slide:
                    per += (slide - 256 if slide > 127 else slide) * age
                per = max(1, min(4095, per))
            fr.append((per, nz, lv) if v["note"] and lv > 0 else (0, 0, 0))
            v["age"] += 1
        out.append(fr)
        tick += 1
        if tick == tempo:
            tick, row = 0, row + 1
            if row == 32:
                row, pos = 0, pos + 1
                if pos == npos:
                    if loop >= npos:
                        break
                    pos = loop
    return out


def sim(path, frames, *more):
    r = subprocess.run([os.path.join(BUILD, "sim"), path, str(frames)] + [str(v) for v in more], capture_output=True, text=True)
    out = []
    for l in r.stdout.splitlines():
        v = [int(x) for x in l.split()]
        f = [tuple(v[k:k + 3]) for k in (0, 3, 6)]
        out.append([c if c[2] else (0, 0, 0) for c in f])
    return even(out)


def even(got):
    """the second voice is played a frame behind the others (mus_align): here it is with them"""
    return [[got[k][0], got[k + 1][1], got[k][2]] for k in range(len(got) - 1)]


def unlike(got, want, skip=()):
    """frames where they differ: the volume may be one louder for a frame or two (a fade is counted
    anew at each piece of a note)"""
    miss = []
    for k in range(min(len(got), len(want))):
        for ch in range(3):
            g, w = got[k][ch], want[k][ch]
            if (k, ch) in skip or g == w:
                continue
            if g[:2] == w[:2] and g[2] - w[2] == 1:
                continue
            if g[1:] == w[1:] and 0 < w[0] < 24 and g[0] < 36:      # (over 2.6 kHz, a step from its end)
                continue
            if w == (0, 0, 0) and g[2] == 1:        # (the same, at the last step)
                continue
            miss.append((k, ch, g, w))
    return miss


def noise_song(seed):
    r = random.Random(seed)
    t = ["title Random %d" % seed, "tempo %d" % r.randint(1, 12), "loop %s" % r.choice(["0", "1", "255"])]
    for k in range(1, 16):
        t.append("ins %d I%d vol=%d attack=%d fade=%d noise=%d hit=%d tone=%d slide=%d arp=%d,%d speed=%d vib=%d" % (
            k, k, r.randint(1, 15), r.choice([0, 0, 1, 2, 7]), r.choice([0, 0, 1, 3, 5, 14]), r.choice([0, 0, 0, 5, 31]),
            r.choice([0, 1, 3, 9]), r.choice([1, 1, 1, 0]), r.choice([0, 0, 0, -3, 5, 40]), r.choice([0, 0, 4, 12]),
            r.choice([0, 7]), r.randint(1, 5), r.choice([0, 0, 1, 3])))
    n = r.randint(2, 5)
    t.append("order " + " ".join(str(r.randrange(n)) for _ in range(r.randint(2, 6))))
    for p in range(n):
        t.append("pattern %d" % p)
        for ch in "ABC":
            row, l = 0, []
            while row < 32:
                d = min(r.choice([1, 1, 2, 3, 4, 8, 16]), 32 - row)
                k = r.random()
                l.append("i%d v%d" % (r.randint(1, 15), r.choice([0, 0, 5, 15])))
                l.append((".:%d" if k < .2 else "-:%d" if k < .3 else r.choice(["C2", "F#3", "Bb4", "E6", "B8", "G1"]) + ":%d") % d)
                row += d
            t.append(ch + " " + " ".join(l))
    return mkmus.parse("\n".join(t))


def engine():
    os.makedirs(os.path.join(BUILD, "inc"), exist_ok=True)
    for h in ("snd.h", "music.h"):
        shutil.copy(os.path.join(ROOT, "sdk", "include", h), os.path.join(BUILD, "inc"))
    subprocess.run(["g++", "-funsigned-char", "-O1", "-w", "-I", os.path.join(BUILD, "inc"), "tests/music/sim.cpp", "-o",
                    os.path.join(BUILD, "sim")], cwd=ROOT, check=True)
    songs = {n: mkmus.parse(open(os.path.join(ROOT, "sdk", "music", n + ".txt"), encoding="utf-8").read())
             for n in ("island", "dawn")}
    for n, b in songs.items():
        open(os.path.join(BUILD, n + ".mus"), "wb").write(b)
    for n, b in songs.items():
        p = os.path.join(BUILD, n + ".mus")
        got = sim(p, 6000)[8:]          # (the eight frames of silence that begin it)
        miss = unlike(got, model(b, 5900))
        check("%s: 2 minutes of the chip's registers as the song says" % n, len(got) > 5900 and not miss,
              lambda: (len(got), len(miss), miss[:6]))
    worst, n = [], 0
    for seed in range(60):
        b = noise_song(seed)
        p = os.path.join(BUILD, "random.mus")
        open(p, "wb").write(b)
        got, want = sim(p, 3000)[8:], model(b, 2900)
        miss = unlike(got, want)
        n += min(len(got), len(want))
        if miss or (b[6] == 255) != (len(want) < 2900) and len(want) < 2900:
            worst.append((seed, len(miss), miss[:3]))
    check("60 songs made at random, %d frames" % n, not worst, lambda: (len(worst), worst[:3]))
    p = os.path.join(BUILD, "island.mus")
    want = model(songs["island"], 1500)
    got = sim(p, 1500, 120)[8:]
    miss = unlike(got[230:], want[230:])
    check("a program that does nothing for 2.4 s: the voices are together again afterwards", not miss, lambda: miss[:6])
    got = sim(p, 1500, 0, 208)[8:]
    fx = got[200:226]
    miss = unlike(got, want, {(k, 2) for k in range(199, 232)})
    check("an effect of half a second on channel C: at once, and the tune goes on where it is, in all three",
          [f[2] for f in fx[:3]] == [(300, 7, 15), (320, 7, 15), (340, 7, 15)] and fx[12][2][1] == 20 and not miss,
          lambda: (fx[:14], miss[:6]))
    return songs


GAME = r"""#include <stdio.h>
#include <unistd.h>
#include <gfx.h>
#include <music.h>
#include "island.h"
char bang[12];
int main()                              // a game's loop with a tune, and an effect after two seconds
{
    if (gfx_open(1) < 0 || mus_open(tune) < 0)
        return 1;
    snd_note(bang, 300, 7, 15, 0, 10, 20);
    snd_note(bang + 6, 0, 20, 10, 2, 15, 0);
    mus_start(0, 0);
    for (int k = 0; k < 400 && mus_poll(); k++) {
        gfx_wait();
        if (k == 100)
            mus_effect(2, bang, 2);
    }
    mus_stop();
    gfx_close();
    return 0;
}
"""


class Ear:
    """what the AY plays in the emulator, a frame at a time"""
    def __init__(self, s):
        self.s = s

    def frame(self):
        r = self.s.cpc.psg_regs()
        out = []
        for ch in range(3):
            v = r[8 + ch] & 15
            tone, nz = not r[7] >> ch & 1, not r[7] >> ch + 3 & 1
            out.append((r[ch * 2] | (r[ch * 2 + 1] & 15) << 8 if tone else 0, r[6] & 31 if nz else 0, v) if v else (0, 0, 0))
        return out

    def quiet(self):
        return all(c == (0, 0, 0) for c in self.frame())

    def listen(self, n, wait=1500, late=True):      # from the first sound on, n frames
        while self.quiet() and wait:
            self.s.frames(1)
            wait -= 1
        out, at = [], self.s.word(self.s.sym["JIFFIES"])
        while len(out) < n:             # (after each tick of the system's clock, half way to the next one:
            now = at                    # the emulator's frames are not quite as long as they are)
            while now == at:
                self.s.cpc.run_us(500)
                now = self.s.word(self.s.sym["JIFFIES"])
            self.s.cpc.run_us(7000)
            out += [self.frame()] * (now - at & 0xFFFF)
            at = now
        return even(out[:n]) if late else out[:n]


def heard(got, want, skip=(), shifts=400, near=0):
    """how much of what was heard is what must be, wherever it begins: (frames that differ, where).
    One noise period serves the three channels: it is compared where a voice has the noise alone.
    near: how far a period may be from what it must be (a part of it)"""
    best = (10 ** 6, 0, [])
    for o in range(min(shifts, len(want) - len(got) + 1)):
        miss = []
        for k in range(len(got)):
            for ch in range(3):
                g, w = got[k][ch], want[o + k][ch]
                if (k, ch) in skip:
                    continue
                if abs(g[0] - w[0]) <= w[0] * near and g[2] == w[2] and (g[1] > 0) == (w[1] > 0) or abs(g[0] - w[0]) <= w[0] * near and 0 <= g[2] - w[2] <= 1:
                    continue
                miss.append((k, ch, g, w))
            if len(miss) >= best[0]:
                break
        if len(miss) < best[0]:
            best = (len(miss), o, miss)
        if not miss:
            break
    return best


def cpc(songs, shots):
    import deskrig
    B = os.path.join("build", "music")
    os.makedirs(os.path.join(ROOT, B), exist_ok=True)
    open(os.path.join(ROOT, B, "island.h"), "w").write(mkmus.header(songs["island"]))
    open(os.path.join(ROOT, B, "game.cpp"), "w").write(GAME)
    for src, out, pages in ((B + "/game.cpp", "GAME", "12"), ("tests/paint/sums.cpp", "SUMS", "8")):
        subprocess.run([sys.executable, "tools/lcc.py", src, "-o", os.path.join(ROOT, B, out), "-I", B, "--pages", pages, "--no-map"],
                       cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
    rig = deskrig.Desk("music", [("build/desk/DESKMUS", "/usr/bin/deskmusic"), ("build/PLAY", "/usr/bin/play"),
                                 ("build/desk/DESKOPEN", "/usr/bin/deskopen"), ("build/sb/SB", "/usr/bin/sb"),
                                 (B + "/island.mus", "/root/island.mus"), (B + "/dawn.mus", "/root/dawn.mus"),
                                 (B + "/GAME", "/usr/bin/game"), (B + "/SUMS", "/usr/bin/sums")],
                       apps=[("sdk/desk/music.app", "music")], shots=shots)
    s, ear = rig.s, Ear(rig.s)
    check("installed: the desktop, Music, play, sb", not rig.failed, rig.failed)
    want = {n: model(b, 3000) for n, b in songs.items()}

    # ---- play, on the console
    s.line("clear; play dawn.mus", settle=0)
    got = ear.listen(500)
    m = heard(got, want["dawn"], shifts=5)
    check("play dawn.mus: 10 seconds of the AY's registers as the song says", not m[0], lambda: (m[0], m[1], m[2][:5]))
    check("its name and how long it is", "First light  0:20" in s.text(), s.text)
    s.type("q")
    s.frames(50)
    check("q: silence, and the prompt is back", ear.quiet() and rig.until("echo there", "th"), s.text)
    s.line("clear; play /etc/passwd nothing.mus", settle=300)
    check("what is no song, and no file: it says so", "/etc/passwd is no song" in s.text() and "nothing.mus: No such file" in s.text(), s.text)
    ok = rig.until("play -b -r island.mus", "pb")
    got = ear.listen(400)
    m = heard(got, want["island"], shifts=1500)
    check("play -b: the shell goes on, and the song is right all the same", ok and m[0] < 12, lambda: (m[0], m[1], m[2][:5]))
    s.line("clear; play dawn.mus", settle=200)
    check("another one meanwhile: the sound is taken", "another program has the sound (play -s stops it)" in s.text(), s.text)
    ok = rig.until("play -s", "ps")
    s.frames(20)
    check("play -s: silence", ok and ear.quiet(), s.text)
    s.line("clear; game", settle=0)
    got = ear.listen(380)
    fx = [k for k in range(len(got) - 26) if got[k][2] == (300, 7, 15)][:1]
    skip = {(k, 2) for k in range(fx[0] - 1, fx[0] + 27)} if fx else set()
    m = heard(got, want["island"], skip, 5)
    check("a program with <music.h>, the song in it and an effect over it: both are heard", fx and got[fx[0] + 1][2][0] == 320 and not m[0],
          lambda: (fx, m[0], m[1], m[2][:5]))
    rig.wait(lambda: s.cpc.mode == 2)

    # ---- the tracker
    rig.startx("1 0 2 1")
    check("Music from the start menu", rig.start("Music") and rig.wait(lambda: rig.win("Music")), rig.windows)
    rig.idle("deskmusic")
    M = "Music"
    song = bytearray(songs["island"][:0])
    pats, order = [bytearray(192) for _ in range(24)], [0]
    var = lambda n, k=None: rig.var("deskmusic", "DESKMUS", n, k)

    def same(what, extra=True):
        rig.idle("deskmusic")
        g, o, h = var("g_p", 24 * 192), var("g_o", 64), var("g_h", 272)
        d = [(p, r, c) for p in range(24) for r in range(32) for c in range(6) if g[p * 192 + r * 6 + c] != pats[p][r * 6 + c]]
        check(what, not d and list(o[:len(order)]) == order and h[5] == len(order) and extra,
              lambda: (d[:5], list(o[:8]), order, h[5], extra, rig.text(M)[:12], rig.label(M)))

    def put(p, row, ch, note, ins=None, vol=None):
        c = pats[p]
        k = row * 6 + ch * 2
        if note is not None:
            c[k] = note
        if ins is not None:
            c[k + 1] = c[k + 1] & 0xF0 | ins
        if vol is not None:
            c[k + 1] = c[k + 1] & 15 | vol << 4

    s.type("z")
    r = ear.listen(8, 60)
    check("a key: C-4 sounds at once", 230 <= r[4][0][0] <= 248 and 10 <= r[4][0][2] <= 13, r)
    s.type("s")
    s.type("q")
    s.type("1")
    put(0, 0, 0, 37, 1), put(0, 1, 0, 38, 1), put(0, 2, 0, 49, 1), put(0, 3, 0, 255, 0)
    same("Z, S, Q, 1: C-4, C#4, C-5 and silence, one under the other")
    t = rig.text(M)
    check("and they are in the window", [l[9:14] for l in t[1:5]] == ["C-4 1", "C#4 1", "C-5 1", "===  "], t[:6])
    rig.cell(M, 9, 16)                  # the cursor: row 8, channel B; the piano: E, then F# of the upper octave
    rig.cell(M, 19, 4)
    rig.cell(M, 18, 14 + 7)
    put(0, 8, 1, 41, 1), put(0, 9, 1, 37 + 18, 1)
    same("a click in the pattern, then the piano: E-4, F#5", rig.text(M)[9][16:19] == "E-4")
    rig.cell(M, 7, 35)                  # Sound: the third
    rig.cell(M, 7, 35)
    rig.cell(M, 5, 35)                  # Step 2
    s.type("n")
    s.type("m")
    put(0, 10, 1, 46, 3), put(0, 12, 1, 48, 3)
    same("Sound 3, Step 2: A-4 and B-4 two rows apart", rig.text(M)[8][30:35] == "Pluck")
    rig.cell(M, 11, 21)                 # the volume of that A-4
    s.type("9")
    put(0, 10, 1, None, None, 9)
    rig.cell(M, 11, 20)
    s.type("c")
    put(0, 10, 1, None, 12)
    same("a volume and an instrument typed as digits")
    check("the instrument typed is the one chosen now", rig.text(M)[7][32:34] == "12" and rig.text(M)[8][30:33] == "Hat", lambda: rig.text(M)[7:9])
    was = [bytearray(p) for p in pats]
    rig.cell(M, 11, 16)
    s.type("\x7f")
    pats[0][10 * 6 + 2:10 * 6 + 4] = b"\0\0"
    same("DEL: the cell is empty")
    rig.menu(M, 1, 0)
    pats = [bytearray(p) for p in was]
    same("Undo")
    rig.menu(M, 1, 1)                   # Copy the channel, Paste it into C, Higher twice, Lower
    rig.cell(M, 11, 23)
    rig.menu(M, 1, 2)
    for r in range(32):
        pats[0][r * 6 + 4:r * 6 + 6] = pats[0][r * 6 + 2:r * 6 + 4]
    same("Copy, and Paste into channel C")
    rig.menu(M, 1, 6)
    rig.menu(M, 1, 6)
    rig.menu(M, 1, 7)
    for r in range(32):
        if 0 < pats[0][r * 6 + 4] < 255:
            pats[0][r * 6 + 4] += 1
    same("Higher, Higher, Lower: a half tone up")
    rig.menu(M, 1, 4)                   # Copy all; Insert a position, New pattern in it, Paste all
    rig.menu(M, 3, 0)
    order = [0, 0]
    same("Insert: a second position, with the same pattern", var("g_pos") == 1)
    rig.menu(M, 3, 2)
    order = [0, 1]
    same("New pattern: number 1, an empty one")
    rig.menu(M, 1, 5)
    pats[1] = bytearray(pats[0])
    same("Paste all")
    rig.menu(M, 1, 3)
    for r in range(32):
        pats[1][r * 6 + 4:r * 6 + 6] = b"\0\0"
    same("Clear: its channel C")
    rig.cell(M, 1, 1)
    rig.menu(M, 3, 0)
    order = [0, 0, 1]
    rig.menu(M, 3, 1)
    order = [0, 1]
    same("Insert, Delete")
    rig.menu(M, 3, 5)                   # its name
    rig.wait(lambda: rig.win("Name of"), 40)
    s.frames(60)
    s.type("Two bars\n")
    rig.wait(lambda: not rig.win("Name of"), 40)
    check("Name: it is the song's", var("g_h", 32)[8:32].rstrip(b"\0") == b"Two bars", lambda: var("g_h", 32))
    rig.shot("edit")

    # ---- a sound
    rig.cell(M, 8, 31)
    rig.wait(lambda: rig.win("Sound"), 40)
    s.frames(100)
    x = rig.win("Sound")
    t = rig.text("Sound")
    check("a click on its name: the window of the sound, its numbers", x and t[0][:18] == "Volume       - 9  " and t[5][15:17] == "no", t)
    rig.shot("sound")
    for row, col, n in ((0, 21, 3), (2, 21, 2), (3, 13, 1), (4, 21, 4), (5, 16, 1), (6, 21, 9), (7, 21, 2), (8, 21, 3), (9, 21, 7), (10, 21, 1)):
        for _ in range(n):
            rig.cell("Sound", row, col, settle=15)
    rig.idle("deskmusic")
    b = list(var("g_h", 272)[32 + 11 * 16 + 8:32 + 12 * 16])
    check("each number by its - and +", b == [12, 0, 3, 1, 4, 12, 0x37, 0x23], b)
    rig.push("Sound", ">")
    rig.idle("deskmusic")
    check("> : the next sound", rig.text(M)[7][32:34] == "13" and rig.win("Sound 13") is not None, lambda: rig.text(M)[7:9])
    rig.close("Sound")

    # ---- files
    rig.menu(M, 0, 3)
    rig.dialog("two")
    rig.wait(lambda: rig.label(M) == "Saved", 40)
    head = var("g_h", 272)
    data = head + bytes(order) + b"".join(bytes(p) for p in pats[:2])

    def fletcher(b):
        a = c = 0
        for v in b:
            a = a + v & 0xFFFF
            c = c + a & 0xFFFF
        return [len(b), a, c]

    def sums(path):
        t = [r.strip() for r in rig.shell("sums " + path, 500)]
        k = [r for r in t if r.startswith("sums ")]
        return [int(v) for v in k[0].split()[1:]] if k else t

    got = sums("/root/two.mus")
    check("Save as: the file has the song, byte for byte, and its name is in the title", got == fletcher(data) and rig.win("Music - two.mus")
          and head[:8] == bytes([76, 77, 85, 49, 6, 2, 0, 2]), lambda: (got, fletcher(data), list(head[:8])))
    s.type("z")
    rig.idle("deskmusic")
    rig.menu(M, 0, 1)
    check("Open with a change that is not saved: it asks", rig.wait(lambda: rig.win("Not saved"), 40), rig.windows)
    s.frames(60)
    rig.push("Not saved", "Don't save")
    rig.dialog("island.mus")
    rig.wait(lambda: rig.label(M) == "Opened", 40)
    b = songs["island"]
    h, o, g = var("g_h", 272), var("g_o", 9), var("g_p", 6 * 192)
    check("Don't save, and island.mus opened: its bytes, its first rows in the window", h + o + g == b and rig.text(M)[1][:23] == "01 00 00 D-4 6. D-2 2. ",
          lambda: (h[:12], o, rig.text(M)[:4], rig.label(M)))
    rig.shot("island")

    # ---- playing
    rig.shell("sync")                   # (what was saved goes to the disc now: a sector's transfer holds the
                                        # interrupts off, and the tune with them, in the middle of what is heard)
    rig.cell(M, 10, 31, settle=0)
    got = ear.listen(700)
    m = heard(got, want["island"], shifts=100)
    check("> Song: 14 seconds as the song says, while the window follows it", m[0] < 20, lambda: (m[0], m[1], m[2][:8]))
    k, late = m[1] + 700, []            # (at eight moments: while the pattern scrolls or the next one is drawn the
    for _ in range(8):                  # window is seven rows late, or more, and one moment alone may be such a one)
        row = next((int(bytes(v & 127 for v in r[6:8])) for r in rig.grid(M)[1:17] if r[6] & 128), -99)
        late.append(var("g_pos") * 32 + row - k // 6)
        ear.listen(17)
        k += 17
    check("the row that is heard is the one that shows, a few frames late at most", sum(v in (-3, -2, -1, 0, 1) for v in late) >= 5, late)
    rig.shot("plays")
    rig.cell(M, 12, 31)
    s.frames(10)
    check("Stop: silence", ear.quiet() and not any(r[6] & 128 for r in rig.grid(M)[1:17]))
    pos = var("g_pos")
    s.type(" ")
    one = model(b[:5] + bytes([1, 0]) + b[7:272] + bytes([o[pos]]) + b[281:], 900)
    got = ear.listen(450)
    m = heard(got, one, shifts=5)
    check("SPACE: this pattern alone, again and again", m[0] < 20, lambda: (m[0], m[1], m[2][:5]))
    s.type(" ")
    s.frames(20)
    check("SPACE again: silence", ear.quiet())
    for _ in range(3):                  # in the background (again, if the disc was read while it began: a
        rig.menu(M, 2, 4)               # transfer holds the interrupts off, and a voice that had nothing
        got = ear.listen(400)           # queued just then is ahead of the others from there on)
        m = heard(got, want["island"], shifts=300)
        if m[0] < 20:
            break
        rig.menu(M, 2, 5)
        rig.wait(lambda: not rig.data("play"), 40)
        rig.shell("sync")
    check("Play, Background: it plays without the window's doing", m[0] < 20 and rig.data("play"), lambda: (m[0], m[1], m[2][:5]))
    s.type("z")
    s.frames(100)
    check("a note meanwhile: another program has the sound", rig.label(M) == "Another program has the sound", rig.label(M))
    rig.menu(M, 2, 5)
    rig.wait(lambda: not rig.data("play"), 40)
    s.frames(20)
    check("Background off: silence", ear.quiet())

    # ---- for programs
    rig.menu(M, 1, 0)                   # (that Z is undone)
    rig.menu(M, 0, 5)
    rig.dialog("isl")
    rig.wait(lambda: rig.label(M).startswith("Written"), 400)
    lines = ["/* a song for <music.h>, made by Music */", "const char tune[] = {"]
    lines += ["    " + "".join("%d," % v for v in b[k:k + 18]) for k in range(0, len(b), 18)]
    text = "\n".join(lines) + "0\n};\n"
    got = sums("/root/isl.h")
    check("For C++: the song's bytes as a table", got == fletcher(text.encode()), lambda: (got, fletcher(text.encode())))
    rig.menu(M, 0, 4)
    rig.dialog("isl")
    rig.wait(lambda: rig.label(M) == "Written: sb plays it", 400)
    check("For SuperBASIC: written", rig.label(M) == "Written: sb plays it", rig.label(M))

    # ---- the other modes
    for k, mode in ((2, 0), (3, 2)):
        c = 8 if s.cpc.mode == 0 else 4
        rig.click((320 // c - 15 + 2 * (k - 1) + 1) * c, 194, 300)
        rig.start("Music")
        rig.wait(lambda: len([1 for st, t, e in rig.windows() if t == "Music" and e[498] == k - 1]), 80)
        s.frames(300)
        w = [e for st, t, e in rig.windows() if t == "Music" and e[498] == k - 1]
        check("in Mode %d: its window is there, 40 columns" % mode, s.cpc.mode == mode and w and w[0][14] == 40, lambda: (s.cpc.mode, rig.windows()))
        rig.shot("mode%d" % mode)
        x, y = w[0][10], w[0][12]
        c = 8 if s.cpc.mode == 0 else 4
        rig.click((x + 1 + 9) * c + 2, y + 20 + 1 + 7 * 5 + 3, 60)
        s.type("z")
        s.frames(60)
        i = [e for st, t, e in rig.windows() if t == "Music" and e[498] == k - 1][0]
        import keep
        p = keep.bank_ptr(s, rig.desk("g_tbank") & 255)
        at = 0xC00 + i[44 + 7] * 2048 + 5 * 38 + 9
        check("a click and a key in it: C-4 in row 4", bytes(p[at:at + 5]) == b"C-4 1", lambda: bytes(p[at - 9:at + 20]))
        rig.click((x + 40 - 2) * c, y + 4, 100)
        rig.wait(lambda: rig.win("Not saved"), 40)
        s.frames(60)
        rig.push("Not saved", "Don't save", 100)
        ok = rig.wait(lambda: len(rig.running("deskmusic")) == 1, 60)
        check("closed again, without saving", ok, lambda: rig.running("deskmusic"))
    c = 4
    rig.click((320 // c - 15 + 1) * c, 194, 300)
    rig.wait(lambda: s.cpc.mode == 1, 40)
    s.frames(200)
    rig.cell(M, 3, 12)
    s.frames(100)
    left = rig.margin("deskmusic", "DESKMUS", 41)
    check("its stack never came near its data: %d bytes untouched" % left, left > 250)
    rig.close(M, 100)
    rig.wait(lambda: not rig.data("deskmusic") or rig.win("Not saved"), 40)
    s.frames(60)
    if rig.data("deskmusic"):
        rig.push("Not saved", "Don't save", 100)
    check("closed", rig.wait(lambda: not rig.data("deskmusic"), 40))
    s.fkey(2)
    s.frames(100)
    s.line("clear; sb /root/isl.sb", settle=0)
    got = ear.listen(700, 6000)
    m = heard(got, want["island"], shifts=12, near=.06)     # (a slide begins again at the nearest note after its hit)
    check("sb plays what was written for it: 14 seconds of the same", m[0] < 40, lambda: (m[0], m[1], m[2][:8], s.text()))


def main():
    songs = engine()
    if "engine" not in sys.argv:
        cpc(songs, next((a for a in sys.argv[1:] if a != "engine"), None))
    print("music: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return bad


if __name__ == "__main__":
    sys.exit(1 if main() else 0)
