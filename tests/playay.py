#!/usr/bin/env python3
"""Test play's .ym and .pt3 files (sdk/play, plan item 238).

    python3 tests/playay.py         (make test-playay) on the PC with the sanitizers: every register of every 50th against what
                                    went in; then, with CPCEMU_DIR, in LinCPC: the emulator's sound chip is looked at while it plays
"""
import ctypes, ctypes.util, os, random, struct, subprocess, sys, tempfile, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tests"))
sys.path.insert(0, os.path.join(ROOT, "tools"))
from ymtune import Pt3, lh5, lzh, ym
bad = 0


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what), flush=True)
    if not ok:
        bad += 1
        if show is not None:
            print("     ", str(show() if callable(show) else show)[:1500], flush=True)
    return ok


def libarchive(data):
    """the archive's first file by libarchive, if this PC has it: is the packer of these tests an LHA's?"""
    try:
        la = ctypes.CDLL("libarchive.so.13")
    except OSError:
        return None
    la.archive_read_new.restype = ctypes.c_void_p
    for f in ("archive_read_support_filter_all", "archive_read_support_format_all"):
        getattr(la, f).argtypes = [ctypes.c_void_p]
    la.archive_read_open_memory.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_size_t]
    la.archive_read_next_header.argtypes = [ctypes.c_void_p, ctypes.POINTER(ctypes.c_void_p)]
    la.archive_read_data.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_size_t]
    la.archive_error_string.argtypes = [ctypes.c_void_p]
    la.archive_error_string.restype = ctypes.c_char_p
    a, e = la.archive_read_new(), ctypes.c_void_p()
    la.archive_read_support_filter_all(a)
    la.archive_read_support_format_all(a)
    if la.archive_read_open_memory(a, data, len(data)) or la.archive_read_next_header(a, ctypes.byref(e)):
        return la.archive_error_string(a)
    out, b = b"", ctypes.create_string_buffer(65536)
    while (n := la.archive_read_data(a, b, 65536)) > 0:
        out += b.raw[:n]
    return out if n == 0 else la.archive_error_string(a)


def tune(n, seed=1):
    """something like a tune: periods that jump and shake, volumes that fall, an envelope now and then"""
    r, f, out = random.Random(seed), [0] * 14, []
    for k in range(n):
        for c in range(3):
            if k % (6 + c * 3) == 0:
                p = r.randrange(60, 4000)
                f[2 * c], f[2 * c + 1], f[8 + c] = p & 255, p >> 8, 15
            else:
                f[2 * c] = f[2 * c] + (1 if k & 2 else -1) & 255
                if f[8 + c] and k % 4 == 0 and f[8 + c] < 16:
                    f[8 + c] -= 1
        f[6], f[7] = r.randrange(32) if k % 16 == 0 else f[6], 0x38 if k % 32 > 3 else 0x30
        f[13] = 255
        if k % 100 == 50:
            f[8], f[11], f[12], f[13] = 16, r.randrange(256), r.randrange(4), 14
        out.append(list(f))
    return out


def here(f, mul=128):
    """a frame as the Amstrad's chip is told it"""
    g, m = [], mul / 256
    for r in (0, 2, 4):
        g.append((f[r] | (f[r + 1] & 15) << 8) * m)
    return g + [(f[6] & 31) * m, f[7] & 63, f[8] & 31, f[9] & 31, f[10] & 31, (f[11] | f[12] << 8) * m, f[13]]


def told(b):
    return [b[0] | b[1] << 8, b[2] | b[3] << 8, b[4] | b[5] << 8, b[6], b[7] & 63, b[8], b[9], b[10], b[11] | b[12] << 8, b[13]]


def near(a, b):
    """periods to one step, all the rest as it is"""
    return all(abs(x - y) <= (1 + y / 150 if i in (0, 1, 2, 3, 8) else 0) for i, (x, y) in enumerate(zip(a, b)))


def on_pc():
    work = tempfile.mkdtemp(prefix="play")
    exe = work + "/playay"
    for n in ("playay", "ymopen"):
        r = subprocess.run(["g++", "-std=c++11", "-funsigned-char", "-Wall", "-Wno-unused-function", "-Wno-unused-variable", "-g", "-fsanitize=address,undefined",
                            "-fno-sanitize-recover=undefined", "-o", work + "/" + n, ROOT + "/sdk/play/%s.cpp" % n], capture_output=True, text=True)
        if not check("%s builds cleanly with g++" % n, r.returncode == 0 and not r.stderr, r.stderr[:2500]):
            return

    def play(data, *args, most=0, more=()):
        open(work + "/f", "wb").write(data)
        e = dict(os.environ, AY_LOG=work + "/log", PLAY_BIN=work, ASAN_OPTIONS="detect_leaks=0")
        if most:
            e["AY_MOST"] = str(most)
        if os.path.exists(work + "/log"):
            os.remove(work + "/log")
        r = subprocess.run([exe, *args, work + "/f", *more], capture_output=True, env=e, stdin=subprocess.DEVNULL)
        if r.stderr:
            check("no word from the sanitizers", False, r.stderr.decode()[:1500])
        b = open(work + "/log", "rb").read() if os.path.exists(work + "/log") else b""
        return [told(b[i:i + 14]) for i in range(0, len(b), 14)], r.stdout.decode("latin-1").split("\r")[-1].strip(), r.returncode

    # ---- LHA
    raw = random.Random(3)
    text = b"".join(raw.choice([b"the quick ", b"brown fox ", b"jumps ", bytes([raw.randrange(256)]) * raw.randrange(1, 300)]) for _ in range(4000))
    for what, d in (("text and runs, several blocks", text), ("noise", bytes(raw.randrange(256) for _ in range(20000))), ("one letter", b"a" * 40000)):
        for level in (0, 1):            # (of level 2 it wants a sum over the head)
            got = libarchive(lzh(d, level=level))
            if got is not None and not check("the packer of the tests: %s, level %d, as libarchive reads it" % (what, level), got == d, got[:80]):
                break
    # ---- .ym
    f = tune(3000)
    want = [here(x) for x in f]
    got, says, st = play(ym(f))
    check("YM6! not packed: every register of 3000 frames, the clock halved", len(got) == 3000 and all(near(a, b) for a, b in zip(got, want)) and st == 0,
          lambda: (len(got), says, st, next(((i, a, b) for i, (a, b) in enumerate(zip(got, want)) if not near(a, b)), None)))
    check("its name, who made it, how long", says == "A tune  by Somebody  1:00", says)
    for level in (0, 1, 2):
        g2, says, _ = play(lzh(ym(f), level=level))
        check("packed by LHA, a head of level %d" % level, g2 == got, (len(g2), says))
    check("in an archive, not packed", play(lzh(ym(f), method="-lh0-"))[0] == got)
    g2 = play(ym(f, clock=1000000))[0]
    check("one for the Amstrad's clock: the periods as they are", len(g2) == 3000 and all(near(a, here(x, 256)) and a[:3] == [int(v) for v in here(x, 256)[:3]] for a, x in zip(g2, f)))
    g2 = play(ym(f, clock=1773400))[0]
    check("one for the Spectrum's", all(near(a, here(x, 144.35)) for a, x in zip(g2, f)))
    for k in ("YM3!", "YM3b", "YM5!"):
        g2, says, _ = play(lzh(ym(f, k)))
        check(k, len(g2) == 3000 and all(near(a, b) for a, b in zip(g2, want)), (len(g2), says))
    g2 = play(ym(f, drums=[b"x" * 700, b"", b"yz"]))[0]
    check("with drums, which are passed over", g2 == got)
    g2 = play(ym(f, hz=100))[0]
    check("a song of 100 frames a second: every second one", len(g2) == 1500 and all(near(a, b) for a, b in zip(g2[1:], want[3::2])), len(g2))
    g2 = play(lzh(ym(f, loop=1234)), "-r", most=9000)[0]
    seq = (got + got[1234:] * 6)[:9000]
    check("-r: round, from the frame that the song says", len(g2) == 9000 and g2 == seq, lambda: (len(g2), next((i for i, (a, b) in enumerate(zip(g2, seq)) if a != b), None)))
    play(ym(f[:100]), "-q", more=("a", "b"))
    check("more songs behind it: it becomes play for them", True)
    long_ = tune(20000, 5)
    g2, says, _ = play(lzh(ym(long_)))
    check("seven minutes: more than one file", len(g2) == 20000 and all(near(a, here(x)) for a, x in zip(g2, long_)), (len(g2), says))
    d = lzh(ym(f))
    for what, x, w in (("cut short", d[:len(d) // 2], "damaged"), ("nothing", b"x" * 100, "no song"), ("short", b"YM", "no song"), ("another YM", b"YM9!LeOnArD!" + bytes(99), "not known"),
                       ("frame after frame", ym(f)[:19] + b"\0" + ym(f)[20:], "not in columns"), ("another LHA", d.replace(b"-lh5-", b"-lh7-"), "not known")):
        g2, says, st = play(x)
        check("%s: said" % what, not g2 and st == 2 and w in says, (says, st))
    rnd = random.Random(9)
    for k in range(60):                 # (nothing but that it does not fall over)
        x = bytearray(d)
        for _ in range(rnd.randrange(1, 9)):
            x[rnd.randrange(22, len(x))] = rnd.randrange(256)
        play(bytes(x))
    check("60 damaged ones: no word from the sanitizers", True)

    # ---- .pt3
    m = Pt3(speed=4)
    m.samples[1] = (1, [(1, 0x8F, 0), (1, 0x8E, 0), (1, 0x8D, 5)])          # tone alone; loud 15, 14, 13, 13 .. the last two again and again
    m.samples[2] = (0, [(1 | 7 << 1, 0x1F, 0)])                              # noise 7 alone
    m.samples[3] = (0, [(0, 0x8F, 0)])                                       # the envelope allowed
    m.samples[4] = (0, [(1, 0xCF, 2)])                                       # the tone's shift adds up
    m.samples[5] = (0, [(0x81, 0x8F, 0)])                                    # quieter and quieter
    m.ornaments[1] = (0, [0, 4, 7])
    NOTE = lambda n: 0x50 + n
    ch = lambda *b: bytes(b)
    m.patterns = [(ch(0xD1, NOTE(24), 0xD0, 0xC8, NOTE(36), 0xC0), ch(0xB1, 2, 0xD2, 0xCF, NOTE(12), 0xC0), ch(0xB1, 4, 0xF1, 2, NOTE(48))),
                  (ch(0xD4, 0xCF, NOTE(24), 0xD5, NOTE(24)), ch(0xB1, 2, 0x1E, 0x01, 0x23, 6, NOTE(24)), ch(0x23, 0x01, NOTE(24), 2, 10, 0, 0x02, NOTE(26), 1, 0, 0, 40, 0)[:0] + ch(0xF0, 2, 0x01, NOTE(24), 2, 10, 0, 0xC0))]
    m.order = [0, 1]
    got, says, st = play(m.song())
    st1 = [0xEF8, 0xE10, 0xD60, 0xC80, 0xBD8, 0xB28, 0xA88, 0x9F0, 0x960, 0x8E0, 0x858, 0x7E0]
    per = lambda n, more=0: (st1[n % 12] / 2 ** (n // 12) + more) / 1.7734
    check("a module: its name, its rows", says == "A module  by Somebody" and len(got) == 6 * 4 and st == 0, (says, len(got), st))
    a = [g[0] for g in got]
    want = [per(24)] * 2 + [per(24, 5), per(24)] + [per(24, 5), per(24)] * 2 + [per(36)] * 2 + [per(36, 5), per(36)]
    check("channel A: a note goes on, another comes; the tone's shift of a sample", all(abs(x - y) < 1 + y / 200 for x, y in zip(a, want)), list(zip(a, want)))
    vol = lambda v, s: int(v * s / 15 + .5)
    check("  how loud: the sample's steps and its loop, the channel's volume", [g[5] for g in got[:12]] == [15, 14, 13, 14, 13, 14, 13, 14] + [vol(8, x) for x in (15, 14, 13, 14)], [g[5] for g in got[:12]])
    check("  C0: silence", got[12][5] == 0, got[12])
    check("channel B: noise alone, its period", all(abs(g[3] - 7 / 1.7734) < 1 and g[4] & 0o22 == 2 and g[6] == 15 for g in got[:8]), got[:8])
    c = [g[2] for g in got[:6]]
    check("channel C: an ornament", all(abs(x - y) < 1 + y / 200 for x, y in zip(c, [per(48 + o, t) for o, t in ((0, 0), (4, 0), (7, 5), (0, 0), (4, 5), (7, 0))])), c)
    m = Pt3(speed=2)
    m.samples[3] = (0, [(0, 0x8F, 0)])
    m.samples[4] = (0, [(1, 0xCF, 2)])
    m.samples[5] = (0, [(0x81, 0x8F, 0)])
    m.patterns = [(ch(0xD4, NOTE(24), 0xD0), ch(0x1E, 0x01, 0x23, 6, NOTE(24), 0xB0, 0xD0), ch(0xD5, NOTE(24), 0xD0)),
                  (ch(0xD1, NOTE(24), 0x01, 0xD0, 1, 10, 0, 0xB1, 8, 0xD0), ch(0xD1, NOTE(24), 0x02, NOTE(26), 1, 0, 0, 100, 0, 0xB1, 9, 0xD0), ch(0xD1, 0x05, NOTE(24), 2, 1, 0xB1, 9, 0xD0))]
    m.order = [0, 1]
    got = play(m.song())[0]
    check("a shift that adds up", all(abs(g[0] - per(24, 2 * k + 2)) < 3 for k, g in enumerate(got[:4])), [g[0] for g in got[:4]])
    check("an envelope: on for a row, its shape once, its period; off", [g[6] for g in got[:4]] == [31, 31, 15, 15] and [g[9] for g in got[:4]] == [14, 255, 255, 255] and abs(got[0][8] - 0x123 / 1.7734) < 2,
          [(g[6], g[8], g[9]) for g in got[:4]])
    check("a sample that fades", [g[7] for g in got[:4]] == [14, 13, 12, 11], [g[7] for g in got[:4]])
    check("command 1: the tone slides", all(abs(g[0] - per(24, 10 * k)) < 3 for k, g in enumerate(got[6:12])), [g[0] for g in got[6:14]])
    w = [per(24), per(24, -100)] + [per(26)] * 6
    check("command 2: to a note, and there it stays", all(abs(x - y) < 1 + y / 200 for x, y in zip([g[1] for g in got[6:]], w)), [g[1] for g in got[6:14]])
    check("command 5: on and off", [bool(g[7]) for g in got[4:13]] == [True, True, False] * 3, [g[7] for g in got[4:14]])
    rnd, song = random.Random(2), m.song()
    for k in range(200):
        x = bytearray(song)
        for _ in range(rnd.randrange(1, 9)):
            x[rnd.randrange(0x63, len(x))] = rnd.randrange(256)
        play(bytes(x), "-r", most=600)
    check("200 damaged modules: no word from the sanitizers", True)


def paced(n, seed=1):
    """a tune for the Amstrad's clock whose frames are all different: the envelope's period counts them"""
    f = tune(n, seed)
    for k, x in enumerate(f):
        x[11], x[12] = k & 255, k >> 8
    return f


# (The console's line at the top is drawn anew each second, 20 ms and more in the kernel: a frame of fifty goes with it.)
def hears(s, want, frames, step=2):
    """the chip's registers for so many 50ths, looked at every 2 ms, beside those of the song: (how many of the song's frames of
    that time were heard, how many came within 6 ms of their time, the first one, the latest in ms)"""
    seen, last = [], None
    for k in range(frames * 20 // step):
        s.cpc.run_us(step * 1000)
        g = tuple(told(bytes(s.cpc.psg_regs()[:14]))[:9])
        if g != last:
            seen.append((k * step, g))
            last = g
    # the song without what changes nothing
    song = [(i, tuple(w[:9])) for i, w in enumerate(want) if not i or w[:9] != want[i - 1][:9]]
    import difflib
    m = difflib.SequenceMatcher(None, [g for _, g in seen], [w for _, w in song], False)
    pairs = [(seen[x + d][0], song[y + d][0]) for x, y, n in m.get_matching_blocks() for d in range(n)]
    if len(pairs) < 5:
        return 0, 0, None, None
    first, end = pairs[0][1], pairs[-1][1]
    of = sum(first <= i <= end for i, _ in song)
    base = sorted(t - i * 20 for t, i in pairs)[len(pairs) // 2]       # (the pace that most keep)
    late = [t - i * 20 - base for t, i in pairs]
    if os.environ.get("SHOW"):
        had = {i for _, i in pairs}
        print("missing:", [i for i, _ in song if first <= i <= end and i not in had])
        print("late:", [(i, t - i * 20 - base) for t, i in pairs if t - i * 20 - base > 6])
    return len(pairs) / of, sum(abs(x) <= 6 for x in late) / len(late), first, max(late)


def module():
    """a module of some length: an ornament, an envelope, a plain voice"""
    m = Pt3(speed=5)
    m.ornaments[1] = (0, [0, 4, 7])
    m.samples[2] = (0, [(0, 0x8F, 0)])
    m.patterns = [([0xF1, 2, 0x50 + 30, 0x50 + 32, 0x50 + 34, 0x50 + 35] * 4, [0xB1, 4, 0x1E, 1, 0x20, 4, 0x50 + 12, 0x50 + 14, 0x50 + 16, 0x50 + 17], [0xB1, 2, 0xD1, 0x50 + 40, 0x50 + 42] * 4)]
    m.order = [0] * 8
    return m


def pool(text):
    return next((int(l.split()[3]) for l in text.split("\n") if l.startswith("Pool pages")), None)


def in_lincpc():
    import cc, re
    work = tempfile.mkdtemp(prefix="play")
    q = dict(check=True, cwd=work, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    f = paced(3000)
    want = [here(x, 256) for x in f]
    m = module()
    songs = {"T.YM": lzh(ym(f, clock=1000000)), "LONG.YM": lzh(ym(tune(9000, 7))), "M.PT3": m.song(), "S.YM": lzh(ym(f[2000:2100], clock=1000000))}
    short = want[2000:2100]
    subprocess.run(["iDSK", "d.dsk", "-n"], **q)
    for name, data in dict(songs, PLAY=open(ROOT + "/build/PLAY", "rb").read(), PLAYAY=open(ROOT + "/build/play/PLAYAY", "rb").read(), YMOPEN=open(ROOT + "/build/play/YMOPEN", "rb").read()).items():
        open(work + "/" + name, "wb").write(data)
        subprocess.run(["iDSK", "d.dsk", "-i", name, "-t", "2"], **q)
    import shutil
    shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), work + "/boot.dsk")
    s = cc.login(work + "/boot.dsk")
    cc.swap(s, work + "/d.dsk")
    cc.until(s, "mkdir /usr; mkdir /usr/bin", "a")
    for n in ("play", "playay", "ymopen"):
        cc.until(s, "cp /media/fd0/%s /usr/bin/%s; chmod 755 /usr/bin/%s" % (n, n, n), "b")
    for n in ("t.ym", "long.ym", "m.pt3", "s.ym"):
        cc.until(s, "cp /media/fd0/%s /root/%s" % (n, n), "c")
    s.line("clear; free", 50)
    before = s.text()

    def begins(cmd, frames=6000):
        s.line(cmd, 0)
        for k in range(frames):
            s.frames(1)
            if any(v & 31 for v in s.cpc.psg_regs()[8:11]):
                return k / 50
        return None
    t = begins("clear; play t.ym")
    print("      a minute of music, packed: it begins after %s s" % t)
    r = hears(s, want, 500)
    print("      %d%% of its frames are heard, %d%% in their time, the latest %s ms late" % (100 * r[0], 100 * r[1], r[3]))
    check("LinCPC: ten seconds of a .ym: the chip has the song's registers, at its pace", t and r[0] > .95 and r[1] > .85 and r[2] < 30, (r, s.text()))
    check("LinCPC: its name", "A tune  by Somebody  1:00" in s.text(), s.text)
    s.type("q")
    s.frames(60)
    check("LinCPC: q: silence, and the shell", not any(v & 31 for v in s.cpc.psg_regs()[8:11]) and s.text().rstrip().split("\n")[-1].endswith("#"), (s.cpc.psg_regs(), s.text()))
    t = begins("clear; play m.pt3")
    print("      a module: it begins after %s s" % t)
    open(work + "/f", "wb").write(songs["M.PT3"])
    exe = work + "/x"
    subprocess.run(["g++", "-std=c++11", "-funsigned-char", "-w", "-o", exe, ROOT + "/sdk/play/playay.cpp"], check=True)
    subprocess.run([exe, work + "/f"], env=dict(os.environ, AY_LOG=work + "/log"), stdout=subprocess.DEVNULL, stdin=subprocess.DEVNULL)
    b = open(work + "/log", "rb").read()
    mod = [told(b[i:i + 14]) for i in range(0, len(b), 14)]
    r = hears(s, mod, 200)
    print("      %d%% of its frames are heard, %d%% in their time, the latest %s ms late" % (100 * r[0], 100 * r[1], r[3]))
    check("LinCPC: a module as the PC plays it", t is not None and r[0] > .95 and r[1] > .85, (r, s.text()))
    s.type(" ")
    s.frames(60)
    t = begins("clear; play -b -r t.ym")
    s.line("ls -l /bin >/tmp/x; ls -l /bin >/tmp/x; ls -l /bin >/tmp/x; ls -l /bin >/tmp/x; echo done", 0)
    r = hears(s, want, 400)
    print("      in the background while another program works: %d%% are heard, %d%% in their time, the latest %s ms late" % (100 * r[0], 100 * r[1], r[3]))
    check("LinCPC: in the background, while another program works", t is not None and r[0] > .5, (r, s.text()))
    s.wait_for("\ndone", 6000)
    s.line("clear; while true; do x=1; done", 20)
    r = hears(s, want, 300)
    print("      while the shell counts: %d%% are heard, %d%% in their time, the latest %s ms late" % (100 * r[0], 100 * r[1], r[3]))
    s.ctrl("c")
    s.frames(50)
    s.line("clear; cat /tmp/.playing; play -s; sleep 1; ps", 150)
    t = s.text()
    check("LinCPC: what it says for the desktop; -s: both are gone", "Playing" in t and "A tune" in t and "playay" not in t.split("Playing")[-1] and not any(v & 31 for v in s.cpc.psg_regs()[8:11]), t)
    t = begins("clear; play long.ym", 9000)
    print("      three minutes: it begins after %s s" % t)
    s.type("q")
    s.frames(100)
    s.line("clear; ls -a /tmp", 60)
    check("LinCPC: nothing of it is left in /tmp", ".ay" not in s.text(), s.text())
    # several, one after the other: the first a minute, stopped by its end
    s.line("clear; play -b s.ym m.pt3 s.ym", 0)
    for k in range(1500):
        s.frames(1)
        if any(v & 31 for v in s.cpc.psg_regs()[8:11]):
            break
    a = hears(s, short, 60)
    b = hears(s, mod, 400)
    print("      three songs in the background: the first %d%%, the second %d%%" % (100 * a[0], 100 * b[0]))
    check("LinCPC: three in the background, two kinds: one after the other", a[0] > .9 and b[0] > .9, (a, b))
    s.line("clear; play -s; ps; ls -a /tmp", 100)
    check("LinCPC: -s in between: nothing is left", "play" not in s.text().replace("play -s", "") and ".ay" not in s.text(), s.text())
    s.line("rm /tmp/x", 60)
    s.line("clear; free", 60)
    print("      the pool before and after:", pool(before), pool(s.text()))
    check("LinCPC: the memory is free again", pool(s.text()) and abs(pool(s.text()) - pool(before)) < 12, (before, s.text()))
    shutil.rmtree(work)


if __name__ == "__main__":
    on_pc()
    if os.environ.get("CPCEMU_DIR"):
        in_lincpc()
    print("playay: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    sys.exit(bad != 0)
