#!/usr/bin/env python3
"""SuperBASIC for LinCPC (plan item 155): sdk/sb/sb.cpp, the interpreter.

    python3 tests/sb.py              (or: make test-sb)

tests/sb/*.sb are the text programs of SuperBasic CPC's own tests (two of them without what runs
the CPC's machine code), each with what it must print in its first lines ('= ...).

  1. the interpreter built for the PC (g++ -DPC) runs them all;
  2. the one built for LinCPC runs them in the headless emulator (a RAM expansion: 96 pages),
     and says where a mistake is.
"""
import os, re, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
BUILD = os.path.join(ROOT, "build", "sb")
PROGS = os.path.join(ROOT, "tests", "sb")
bad = 0


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        bad += 1
        if show is not None:
            print(show() if callable(show) else show)
    return ok


def programs():
    out = []
    for f in sorted(os.listdir(PROGS)):
        if f.endswith(".sb"):
            src = open(os.path.join(PROGS, f), encoding="latin-1").read()
            out.append((f, [l[3:] if l.startswith("'= ") else "" for l in src.split("\n") if l.startswith("'=")]))
    return out


TUNE = """env 1, 1, 6, 9, 8
music @tune
for i = 1 to 60 : frame : next
sfx 3, @zap
for i = 1 to 10 : frame : next
music 0
sound 2, 300, 9, 5
end
:tune words @lead, 0, @bass
:lead bytes &91, &25, 4, &29, 4, &2C, 8, &FE
:bass bytes &A3, 12, &8A, 13, 2, 0, 1, &FF
:zap bytes &A3, 1, &8F, &3D, 3, &A0, &85, 20, 4, &FF
"""
TUNE_NOTES = [                          # (first a rest for each voice: they begin together, plan item 201)
    "snd 0: period 0 noise 0 vol 0 fade 0 frames 8 slide 0",
    "snd 1: period 0 noise 0 vol 0 fade 0 frames 9 slide 0",
    "snd 2: period 0 noise 0 vol 0 fade 0 frames 8 slide 0",
    "snd 2: period 955 noise 0 vol 10 fade 0 frames 24 slide 0",
    "snd 0: period 238 noise 0 vol 12 fade 1 frames 24 slide 0",
    "snd 2: period 0 noise 0 vol 0 fade 0 frames 12 slide 0",
    "snd 0: period 189 noise 0 vol 12 fade 1 frames 24 slide 0",
    "snd 0: period 159 noise 0 vol 12 fade 1 frames 48 slide 0",
    "snd 2: period 59 noise 0 vol 15 fade 0 frames 3 slide 0",
    "snd 2: period 0 noise 5 vol 15 fade 0 frames 4 slide 0",
    "snd 1: period 300 noise 0 vol 9 fade 0 frames 5 slide 0",
]
USES_SHEET = """mode 1
blitm @hero0, 8, 0
print point(8, 0); point(9, 0); point(8, 1); point(9, 1); point(10, 0)
end
include "hero.sb"
"""
SCREEN = """mode 1
fill 0, 0, 320, 8, 3
locate 1, 3 : print "A"
sound 1, 200, 12, 3
"""


def main():
    import cpctest
    import cc as cctest
    os.makedirs(BUILD, exist_ok=True)
    pc = os.path.join(BUILD, "sbpc")
    subprocess.run(["g++", "-DPC", "-funsigned-char", "-fpermissive", "-w", "-o", pc, os.path.join(ROOT, "sdk", "sb", "sb.cpp")], check=True)
    part, where = -1, {}
    for l in open(os.path.join(BUILD, "SB.map")):
        if l.startswith("P "):
            part = int(l[2:])
        elif l.startswith("f ") and part >= 0:
            where.setdefault(l.split()[2], part)
    hot = ("run", "bin", "primary", "unary", "place", "fetch", "store", "assign", "call", "expr")
    check("sb's parts: the routines that run a program are all in one (a call between parts is 0.2 ms)",
          len(set(where.get(f, -1 - k) for k, f in enumerate(hot))) == 1, lambda: [(f, where.get(f)) for f in hot])
    # (plan item 196) what makes tokens of a line, and what reads the file, each in one part; the
    # statements that run now and then with the two they call
    sets = (("tokenise", "sym_find", "sym_new", "label_get", "name_add", "declare"), ("load", "getline"),
            ("rare", "frames", "data_item"))
    check("and the routines that read a program: the tokens' in one part, the file's in one",
          all(len(set(where.get(f, -1 - k) for k, f in enumerate(g))) == 1 for g in sets),
          lambda: [[(f, where.get(f)) for f in g] for g in sets])
    # the lists of names live in memory that is free while a program is read: do they fit?
    src = open(os.path.join(ROOT, "sdk", "sb", "sb.cpp"), encoding="utf-8").read()
    nsym, nlab = [min(int(v) for v in re.findall(r"%s = (\d+)" % n, src)) for n in ("NSYM", "NLAB")]   # (the CPC's: the PC has more)
    words = len(re.findall(r'"[^"]+"', src.split("const char *g_kw[", 1)[1].split("};", 1)[0]))
    check("the names' lists fit where they are kept: %d words of the language, %d symbols, %d labels"
          % (words, nsym, nlab), 32 + words <= 768 - 600 and 32 + nsym + 16 + nlab <= 2 * nsym
          and max(words, nsym, nlab) < 255, (words, nsym, nlab))
    for f, want in programs():
        r = subprocess.run([pc, f], cwd=PROGS, capture_output=True, timeout=30)
        got = r.stdout.decode("latin-1").split("\n")
        if got and got[-1] == "":
            got.pop()
        check("PC: %s" % f, got == want, lambda: "got  %s\nwant %s" % (got, want))
    work = tempfile.mkdtemp(prefix="sbtest")
    try:
        # the help's book (plan item 165, sdk/sb/help.src): it builds, every word of the language that
        # desksb completes has a page, and every example in it is a program that sb finds in order
        ex = os.path.join(work, "helpex")
        r = subprocess.run([sys.executable, os.path.join(ROOT, "tools", "mksbhelp.py"), os.path.join(ROOT, "sdk", "sb", "help.src"),
                            "--txt", os.path.join(work, "help.txt"), "--book", os.path.join(work, "HELP.HLP"),
                            "--examples", ex], capture_output=True, text=True)
        check("the help's book builds of sdk/sb/help.src", r.returncode == 0, r.stdout + r.stderr)
        if r.returncode == 0:
            words = [l.split("\t")[0] for l in open(os.path.join(work, "help.txt"))]
            book = open(os.path.join(work, "HELP.HLP"), "rb").read()     # (its tables: tools/mksbhelp.py)
            np, nn, plen = book[4], book[5], book[8] | book[9] << 8
            pool = book[10 + 2 * (np + 1) + 3 * np + 3 * nn:][:plen]
            listed = pool.split(b"\0")[:-1]
            names = set(n.decode().lower() for n in listed)
            check("the help: %d words, in the order of the alphabet, each with a page of the book" % len(words),
                  book[:4] == b"SBH2" and len(listed) == nn and len(words) > 120 and words == sorted(words, key=str.lower)
                  and all(w.lower() in names for w in words),
                  lambda: [w for w in words if w.lower() not in names])
            wrong = []
            for f in sorted(os.listdir(ex)):
                r = subprocess.run([pc, "-c", f], cwd=ex, capture_output=True, text=True, timeout=30,
                                   env=dict(os.environ, SB_NOSCREEN="1"))
                if r.returncode or "in order" not in r.stdout:
                    wrong.append((f, (r.stdout + r.stderr).strip()))
            check("the help: its %d examples are programs in order (sb -c)" % len(os.listdir(ex)),
                  len(os.listdir(ex)) > 60 and not wrong, wrong)
        # sound: what a tune, an effect over it and a plain tone queue for the system to play
        open(os.path.join(work, "tune.sb"), "w").write(TUNE)
        r = subprocess.run([pc, "tune.sb"], cwd=work, capture_output=True, timeout=30, env=dict(os.environ, SB_SOUND="1"))
        got = [l for l in r.stderr.decode().split("\n") if l]
        check("PC: music, sfx and sound queue the notes of their streams", got == TUNE_NOTES,
              lambda: "got  %s\nwant %s" % (got, TUNE_NOTES))
        open(os.path.join(work, "noscr.sb"), "w").write('mode 1 : plot 1, 1, 1 : blit @p, 0, 0\nprint "text"; point(1, 1)\n:p bytes 1, 1, 255\n')
        r = subprocess.run([pc, "noscr.sb"], cwd=work, capture_output=True, timeout=30, env=dict(os.environ, SB_NOSCREEN="1"))
        check("PC: with no screen to take the drawing is left out and the text goes on",
              r.returncode == 0 and r.stdout.decode().endswith("text-1\n"), r.stdout)
        open(os.path.join(work, "SCR.SB"), "w").write(SCREEN)
        dsk = os.path.join(BUILD, "sb.dsk")
        shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
        cpctest.disc_remove(dsk, "FM", "NEOFETCH", "SERVICE", "MORE", "HELLO", "CPK")
        files = [(os.path.join(BUILD, "SB"), "SB")]
        for k, (f, _) in enumerate(programs()):         # (a name of the disc has 8 characters)
            files.append((os.path.join(PROGS, f), "T%02d.SB" % k))
        files.append((os.path.join(PROGS, "SHAPE.BIN"), "SHAPE.BIN"))
        open(os.path.join(work, "BAD.SB"), "w").write('print "one"\nx = 1 +\nprint "two"\n')
        open(os.path.join(work, "RANGE.SB"), "w").write('dim a(3)\ni = 4\nprint "before"\na(i) = 1\n')
        files += [(os.path.join(work, "BAD.SB"), "BAD.SB"), (os.path.join(work, "RANGE.SB"), "RANGE.SB")]
        files.append((os.path.join(work, "SCR.SB"), "SCR.SB"))
        open(os.path.join(work, "SPR.SB"), "w").write(USES_SHEET)
        files.append((os.path.join(work, "SPR.SB"), "SPR.SB"))
        files.append((os.path.join(BUILD, "SBSPRITE"), "SBSPR"))
        dsk2 = os.path.join(BUILD, "sb2.dsk")           # (the last three on a disc of their own: the first is full)
        subprocess.run(["iDSK", dsk2, "-n"], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        for path, name in files:
            p = os.path.join(work, name)
            if path != p:
                b = open(path, "rb").read()
                if name.endswith(".SB"):
                    b = b + b"\x1a" * (-len(b) % 128)
                open(p, "wb").write(b)
            subprocess.run(["iDSK", dsk2 if name in ("SCR.SB", "SPR.SB", "SBSPR") else dsk, "-i", p, "-t", "2" if name in ("SB", "SHAPE.BIN", "SBSPR") else "0"], check=True,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        if min(cpctest.disc_free(d)[0] for d in (dsk, dsk2)) < 0:       # (iDSK says nothing: a file loses its end)
            sys.exit("FAIL: a test disc is full")
        s = cctest.login(dsk)
        ok = cctest.until(s, "cp /media/fd0/sb /tmp/sb; chmod 755 /tmp/sb", "c0")   # (a line takes 98 characters)
        ok = cctest.until(s, "cp /media/fd0/shape.bin /tmp/SHAPE.BIN; cd /tmp", "c1") and ok
        check("the interpreter is on the machine", ok, s.text)
        def shown():
            got = [r.rstrip() for r in s.screen()[1:] if not r.startswith("root@")]
            while got and got[-1] == "":
                got.pop()
            return got

        for k, (f, want) in enumerate(programs()):
            cctest.until(s, "cp /media/fd0/t%02d.sb /tmp/p.sb" % k, "cp")
            t0 = s.word(s.sym["JIFFIES"])
            cctest.until(s, "/tmp/sb p.sb > /tmp/out", "mx", frames=40000)
            took = (s.word(s.sym["JIFFIES"]) - t0) & 0xFFFF
            if f == "sieve.sb":
                print("      (sieve.sb: %.1f s)" % (took / 50.0))
            s.line("clear; cat /tmp/out", settle=0)
            s.frames(200)
            got = shown()
            if f == "timers.sb":        # (the time is the machine's own here: a turn of the loop is
                # longer than a frame, so more ticks go by; what is called, and in which order, holds)
                ok = len(got) >= 6 and got[-1].startswith("done ") and got[-1].endswith(" 1") \
                    and sum(1 for l in got if l.startswith("boom ")) == 1 \
                    and all(l.startswith("tick ") for l in got[:-1] if not l.startswith("boom "))
                check("LinCPC: timers.sb (ticks every few frames, one boom, then none)", ok, got)
                continue
            check("LinCPC: %s" % f, got == want, lambda: "got  %s\nwant %s" % (got, want))
        for f, want in (("bad.sb", ["one", "Syntax error in line 2"]), ("range.sb", ["before", "Subscript out of range in line 4"])):
            cctest.until(s, "cp /media/fd0/%s /tmp/p.sb" % f, "cp")
            ok = cctest.until(s, "/tmp/sb p.sb", "mx")
            got = [r for r in shown() if r]
            check("LinCPC: %s says where, and ends with status 1" % f, not ok and got[:len(want)] == want
                  and got[len(want):] == ["mx=1"], lambda: got)
        # the screen of its own, as it is seen: mode 1, a bar, a letter of the system's font; the
        # picture stays until a key, and then the console is back
        cctest.swap(s, dsk2)
        cctest.until(s, "cp /media/fd0/scr.sb /tmp/p.sb; clear", "cp")
        s.line("/tmp/sb p.sb", settle=0)
        for _ in range(60):
            s.frames(10)
            if s.byte(s.sym["GA_MODE"]) & 3 == 1 and s.screen_ram()[80 * 2 + 1] != 0:
                break
        s.frames(60)
        ram = s.screen_ram()
        font = s.cpc.read_ram(s.sym["FONT_BASE"] if "FONT_BASE" in s.sym else 0x3C00, 1024)
        def at(x, y):
            return ((y & 7) << 11) + (y >> 3) * 80 + x
        letter = all(ram[at(0, 16 + r)] == (font[65 * 8 + r] >> 4) << 4 and ram[at(1, 16 + r)] == (font[65 * 8 + r] & 15) << 4
                     for r in range(8))
        check("LinCPC: mode 1 takes the screen; fill, and print in the system's font",
              s.byte(s.sym["GA_MODE"]) & 3 == 1 and s.cpc.mode == 1 and all(ram[at(x, y)] == 0xFF for x in (0, 79) for y in (0, 7))
              and ram[at(0, 8)] == 0 and letter, lambda: (s.cpc.mode, ram[0], [ram[at(0, 16 + r)] for r in range(8)]))
        s.press(ord(" "))
        s.frames(150)
        check("LinCPC: the picture stays until a key; then the console again, in Mode 2",
              s.cpc.mode == 2 and any(r.startswith("root@") for r in s.screen()), lambda: (s.cpc.mode, s.screen()[:4]))
        # the sprite editor (sdk/sb/sbsprite.cpp), on its own screen in the sheet's mode: two dots of
        # pen 1 and one of pen 2, saved as a sheet and as lines of SuperBASIC; a new sheet in Mode 0
        # and one in Mode 2; then a program that includes the lines draws the picture
        from cpctest import K_RIGHT, K_DOWN
        def keys(seq, wait=25):
            for k in seq:
                for ch in (k if isinstance(k, str) else [k]):
                    s.press(ord(ch) if isinstance(ch, str) else ch)
                    s.frames(wait)
        def in_mode(m):
            for _ in range(60):
                if s.cpc.mode == m:
                    break
                s.frames(10)
            s.frames(250)
            return s.cpc.mode == m
        cctest.until(s, "cp /media/fd0/sbspr /tmp/sbsprite; chmod 755 /tmp/sbsprite; clear", "cs")
        s.line("/tmp/sbsprite", settle=0)
        ok = in_mode(1)
        keys([" ", K_RIGHT, " ", K_DOWN, "x", " "])
        s.frames(100)
        ram = s.screen_ram()
        check("sbsprite: Mode 1; SPACE puts dots of the pen, large on the left and small on the right",
              ok and ram[at(0, 0)] == 0xF0 and ram[at(1, 0)] == 0xF0 and ram[at(1, 8)] == 0x0F and ram[at(0, 8)] == 0
              and ram[at(34, 0)] == 0xC0 and ram[at(34, 1)] == 0x04, lambda: (s.cpc.mode, [hex(ram[at(x, y)])
              for x, y in ((0, 0), (1, 0), (1, 8), (0, 8), (34, 0), (34, 1))]))
        keys([27, "w", "hero", 13])
        s.frames(150)
        keys([27, "s", 13])
        s.frames(150)
        keys([27, "n", "0", 13, "8", 13, "8", 13])
        m0 = in_mode(0)
        keys([27, "n", "2", 13, 13, 13])
        m2 = in_mode(2)
        keys([27, "q"])
        s.frames(200)
        check("a new sheet in Mode 0, one in Mode 2; ESC Q: the console again",
              m0 and m2 and s.cpc.mode == 2 and any(r.startswith("root@") for r in s.screen()), lambda: (m0, m2, s.screen()[:4]))
        cctest.until(s, "cp /media/fd0/spr.sb /tmp/p.sb; /tmp/sb p.sb > /tmp/out", "mx", frames=6000)
        s.line("clear; cat /tmp/out; ls -l hero.spr; head -n 5 hero.sb", settle=0)
        s.frames(250)
        got = shown()
        check("the sheet as lines of SuperBASIC, included by a program: blitm draws the picture",
              got[:1] == ["11020"] and len(got) > 5 and " 155 " in got[1] and got[4] == ":hero0 bytes 4, 16"
              and got[5] == 'pixelsm 1, "11.............."' and got[6] == 'pixelsm 1, ".2.............."', lambda: got)
        s.line("clear; /tmp/sbsprite hero", settle=0)
        ok = in_mode(1)
        ram = s.screen_ram()
        check("sbsprite hero: the sheet is loaded again", ok and ram[at(0, 1)] == 0xF0 and ram[at(1, 8)] == 0x0F
              and ram[at(2, 1)] == 0, lambda: (s.cpc.mode, hex(ram[at(0, 1)]), hex(ram[at(1, 8)])))  # (line 0: the cursor's)
        # the map: a second, empty picture; TAB; the map is full of tile 0, and SPACE puts tile 1
        keys(["n", 9])
        s.frames(400)
        ram = s.screen_ram()
        full = ram[at(0, 1)] == 0x04 and ram[at(4, 1)] == 0x04 and ram[at(76, 161)] == 0x04
        keys(["x", " ", K_RIGHT, K_DOWN])
        s.frames(100)
        ram = s.screen_ram()
        check("TAB: the map, cells of the sheet's pictures; X the next tile, SPACE puts it",
              full and ram[at(0, 1)] == 0 and ram[at(4, 1)] == 0x04 and ram[at(0, 17)] == 0x04,
              lambda: (full, [hex(ram[at(x, y)]) for x, y in ((0, 1), (4, 1), (0, 17), (76, 161))]))
        keys([27, "s", "land", 13])
        s.frames(150)
        keys([9])
        ok = in_mode(1)
        ram = s.screen_ram()
        keys([27, "q", "q"])
        s.frames(200)
        s.line("clear; ls -l land.map", settle=0)
        s.frames(150)
        got = shown()
        check("TAB again: the pictures; the map saved, a byte a cell and six more (20 by 11)",
              ok and ram[at(34, 0)] == 0 and len(got) == 1 and " 226 " in got[0], lambda: (hex(ram[at(34, 0)]), got))
        s.line("clear; /tmp/sb -c p.sb; /tmp/sb", settle=0)
        s.frames(300)
        got = [r.rstrip() for r in s.screen()[1:] if r.strip() and not r.startswith("root@")]
        check("sb -c: in order; sb alone: its usage", len(got) >= 2 and got[0].startswith("p.sb: in order, ")
              and got[1].startswith("usage: sb [-c | -w] FILE.SB"), got)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print("sb: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
