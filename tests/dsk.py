#!/usr/bin/env python3
"""dsk (sdk/dsk, plan item 234): floppies into disc images and back.

    python3 tests/dsk.py                (make test-dsk) in the headless emulator, whose controller keeps the disc's time:
                                        the tracks that fit into a file in memory
    EMU1984=/path/to/1984 ... dsk.py    and in 1984, with images on the SD card and discs in both drives
"""
import ctypes, os, random, re, shutil, struct, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
from rig1984 import Rig, check, done
DSK = os.path.join(ROOT, "build", "dsk", "DSK")


def parse(b):
    """an image: (kind, tracks, sides, {(track, side): [(C, H, R, N, ST1, ST2, data)]})"""
    ext, nt, ns = b[:8] == b"EXTENDED", b[0x30], b[0x31]
    at, out = 256, {}
    for i in range(nt * ns):
        size = b[0x34 + i] * 256 if ext else b[0x32] | b[0x33] << 8
        if not size:
            out[i // ns, i % ns] = []
            continue
        t = b[at:at + size]
        assert t[:12] == b"Track-Info\r\n" and (t[0x10], t[0x11]) == (i // ns, i % ns), (i, t[:32])
        p, l = 256, []
        for k in range(t[0x15]):
            s = t[0x18 + 8 * k:0x20 + 8 * k]
            n = s[6] | s[7] << 8 if ext else 128 << s[3]
            l.append((s[0], s[1], s[2], s[3], s[4], s[5], t[p:p + n]))
            assert len(l[-1][-1]) == n
            p += n
        out[i // ns, i % ns] = l
        at += size
    return ("extended" if ext else "standard"), nt, ns, out


def make(tracks, nt, ns=1, ext=False, gap=0x4E, room=0):    # room: each track has so many bytes (1984 formats none larger)
    body, sizes = b"", []
    for i in range(nt * ns):
        l = tracks.get((i // ns, i % ns), [])
        if not l:
            sizes.append(0)
            continue
        head = bytearray(256)
        head[:12] = b"Track-Info\r\n"
        head[0x10:0x18] = bytes([i // ns, i % ns, 0, 0, l[0][3], len(l), gap, 0xE5])
        for k, s in enumerate(l):
            head[0x18 + 8 * k:0x20 + 8 * k] = bytes(s[:6]) + struct.pack("<H", len(s[6]))
        t = bytes(head) + b"".join(s[6] for s in l)
        t += bytes(-len(t) % 256)
        t += bytes(max(0, room + 256 - len(t)))
        sizes.append(len(t) // 256)
        body += t
    h = bytearray(256)
    h[:34] = b"EXTENDED CPC DSK File\r\nDisk-Info\r\n" if ext else b"MV - CPCEMU Disk-File\r\nDisk-Info\r\n"
    h[0x30], h[0x31] = nt, ns
    if ext:
        h[0x34:0x34 + len(sizes)] = bytes(sizes)
    else:
        assert len(set(sizes)) == 1
        h[0x33] = sizes[0]
    return bytes(h) + body


def ring(l):                            # a track's sectors, whichever comes first
    if not l:
        return l
    k = min(range(len(l)), key=lambda i: l[i][2])
    return l[k:] + l[:k]


def same(a, b, tracks=None):
    return all(ring(a.get(t, [])) == ring(b.get(t, [])) for t in (tracks or set(a) | set(b)))


def differs(a, b):
    return [(t, [(x[:6], y[:6], x[6] == y[6]) for x, y in zip(ring(a.get(t, [])), ring(b.get(t, [])))][:3], len(a.get(t, [])), len(b.get(t, []))) for t in sorted(set(a) | set(b)) if ring(a.get(t, [])) != ring(b.get(t, []))][:3]


def headless():
    import cc
    import cpctest
    from mcp import disc_file
    work = tempfile.mkdtemp(prefix="dsk")
    q = dict(check=True, cwd=work, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), work + "/boot.dsk")
    shutil.copy(DSK, work + "/DSK")
    subprocess.run(["iDSK", "d.dsk", "-n"], **q)
    subprocess.run(["iDSK", "d.dsk", "-i", "DSK", "-t", "2"], **q)
    rnd = random.Random(1)
    order = [0, 5, 1, 6, 2, 7, 3, 8, 4]                 # (as AMSDOS formats: every other one)
    tracks = {(t, 0): [(t, 0, 0xC1 + r, 2, 0, 0, bytes(rnd.randrange(256) for _ in range(512))) for r in order] for t in range(40)}
    open(work + "/x.dsk", "wb").write(make(tracks, 40))
    s = cc.login(work + "/boot.dsk")
    cc.swap(s, work + "/d.dsk")
    cc.until(s, "cp /media/fd0/dsk /usr/bin/dsk", "a")
    cc.until(s, "chmod 755 /usr/bin/dsk", "b")
    s.line("dsk read /tmp/x", 300)
    check("a disc that is mounted is let alone", "umount /media/fd0" in s.text(), s.text())
    cc.until(s, "umount /media/fd0", "u")
    s.cpc.remove_disc()
    lib = sys.modules[type(s.cpc).__module__]._lib

    count = [0]

    def run(cmd):                       # its screen, and the frames it took
        count[0] += 1
        s.line("cd /; clear; %s; echo %drc$?" % (cmd, count[0]), 0)
        n = 0
        while not re.search(r"\b%drc\d" % count[0], s.text()) and n < 9000:
            s.frames(5)
            n += 5
        s.frames(20)
        return s.text(), n
    t, n = run("dsk read -t 3 /tmp/x")
    check("without a disc it says so", "There is no disc in drive A" in t and "rc1" in t, t)
    s.cpc.insert_disc(work + "/x.dsk")
    lib.cpcemu_fdc_timed.argtypes = [ctypes.c_void_p, ctypes.c_int]
    lib.cpcemu_fdc_timed(s.cpc._h, 1)
    t, n = run("date; dsk read -q -t 12 /tmp/x; date")
    m = re.findall(r"13:(\d\d):(\d\d)", t)
    took = int(m[1][0]) * 60 + int(m[1][1]) - int(m[0][0]) * 60 - int(m[0][1]) if len(m) == 2 else 0
    check("twelve tracks, at the disc's own speed", "12 tracks read\n" in t and "rc0" in t, t)
    check("the clock went on meanwhile: %d s of %d" % (took, n // 50), abs(took - n / 50) < 3, t)
    print("      12 tracks: %.1f s, so a disc of 40 %.0f s and the time of the SD card" % (n / 50, 40 * (n / 50 - 1.5) / 12))
    lib.cpcemu_fdc_timed(s.cpc._h, 0)
    subprocess.run(["iDSK", "o.dsk", "-n"], **q)
    cc.swap(s, work + "/o.dsk")
    cc.until(s, "cp /tmp/x /media/fd0/x.dsk", "c", 6000)
    kind, nt, ns, got = parse(disc_file(s.cpc, "X.DSK"))
    check("sector for sector what is on it", (kind, nt, ns) == ("standard", 12, 1) and same(got, tracks, [(t, 0) for t in range(12)]), lambda: ((kind, nt, ns), differs(got, {k: v for k, v in tracks.items() if k[0] < 12})))
    shutil.rmtree(work)


SCRIPT = """cp /mnt/DSK /usr/bin/dsk
chmod 755 /usr/bin/dsk
cd /
dsk read -q -b /mnt/R0.DSK >/mnt/O0.TXT
echo rc$? >>/mnt/O0.TXT
dsk write -q -b -y /mnt/STD.DSK >/mnt/O1.TXT
echo rc$? >>/mnt/O1.TXT
dsk read -q -b /mnt/R1.DSK >>/mnt/O1.TXT
echo > /mnt/D1.TXT
dsk write -q -b -y /mnt/EXT.DSK >/mnt/O2.TXT
echo rc$? >>/mnt/O2.TXT
dsk read -q -b /mnt/R2.DSK >>/mnt/O2.TXT
dsk write -q -b -y /mnt/BAD.DSK >/mnt/O3.TXT
echo rc$? >>/mnt/O3.TXT
dsk format -q -b -y >/mnt/O4.TXT
echo rc$? >>/mnt/O4.TXT
dsk read -q -b /mnt/R4.DSK >>/mnt/O4.TXT
dsk format -q -b -y -s >/mnt/O5.TXT
dsk read -q -b -t 40 /mnt/R5.DSK >>/mnt/O5.TXT
dsk read -q /mnt/RA.DSK >/mnt/O6.TXT
dsk list /mnt/RA.DSK >/mnt/O7.TXT
dsk get /mnt/RA.DSK lcroot.bin /mnt/GOT.BIN >/mnt/O8.TXT
dsk get /mnt/RA.DSK none >>/mnt/O8.TXT
dsk list /mnt/DSK >>/mnt/O8.TXT
echo >/mnt/DONE.TXT
"""


def in_1984():
    from rig1984 import emulator
    rnd = random.Random(3)
    data = lambda n: bytes(rnd.randrange(256) for _ in range(n))
    dat = lambda t: [(t, 0, 0xC1 + r, 2, 0, 0, data(512)) for r in (0, 5, 1, 6, 2, 7, 3, 8, 4)]
    std = {(t, 0): dat(t) for t in range(40)}
    ext = {(t, 0): dat(t) for t in range(42)}
    ext[1, 0] = [(1, 0, 1 + r, 2, 0, 0, data(512)) for r in range(10)]
    ext[2, 0] = [(2, 0, 0x91 + r, 3, 0, 0, data(1024)) for r in range(5)]
    ext[3, 0] = [(3, 0, 1 + r, 1, 0, 0, data(256)) for r in (0, 3, 6, 9, 12, 15, 2, 5, 8, 11, 14, 1, 4, 7, 10, 13)]
    ext[4, 0] = []
    ext[5, 0] = [s[:5] + (0x40 if s[2] in (0xC2, 0xC9) else 0,) + s[6:] for s in ext[5, 0]]
    ext[6, 0] = [(99, 1) + s[2:] for s in ext[6, 0]]            # (numbers that are not the track's)
    err = {(t, 0): dat(t) for t in range(42)}
    err[7, 0] = [s[:4] + ((0x20, 0x20) if s[2] == 0xC4 else (0, 0)) + s[6:] for s in err[7, 0]]
    err[9, 0] = [s[:5] + (0x40 if s[2] in (0xC2, 0xC9) else 0,) + s[6:] for s in err[9, 0]]       # (marked as deleted)
    err[8, 0] = [(8, 0, 1, 2, 0, 0, data(512)), (8, 0, 2, 3, 0, 0, data(1024)), (8, 0, 3, 0, 0, 0, data(128))]
    with Rig(emulator("dsk"), "dsk", "mount /mnt\nsh /mnt/T.SH\n") as r:
        r.put("T.SH", SCRIPT)
        r.put("DSK", open(DSK, "rb").read())
        r.put("STD.DSK", make(std, 40))
        r.put("EXT.DSK", make(ext, 42, ext=True))
        r.put("BAD.DSK", make(err, 42, ext=True))
        open(os.path.join(r.work, "B.DSK"), "wb").write(make(err, 42, ext=True, room=5120))
        r.boot(args=["--disk-b=%s\\B.DSK" % r.win], frames=120000)
        check("1984: the script ran to its end", r.wait("DONE", 1500), lambda: os.listdir(r.sd))
        got = lambda n: parse(open(r.path(n), "rb").read()) if os.path.exists(r.path(n)) else ("none", 0, 0, {})
        k, nt, ns, t = got("R0.DSK")
        check("a disc with an error, and one track with sectors of three sizes: read, and said", (k, nt) == ("extended", 42) and same(t, err) and r.read("O0") == "42 tracks read, 1 sectors with errors\nrc3\n",
              lambda: (k, nt, differs(t, err), r.read("O0")))
        k, nt, ns, t = got("R1.DSK")
        check("an image written, read back and read again", (k, nt) == ("standard", 42) and same(t, std, std) and r.read("O1") == "40 tracks written and read back\nrc0\n42 tracks read\n",
              lambda: (k, nt, differs(t, std), r.read("O1")))
        k, nt, ns, t = got("R2.DSK")
        ext[5, 0] = [s[:5] + (0,) + s[6:] for s in ext[5, 0]]           # (1984 writes no mark of deletion)
        check("42 tracks, other formats, deleted sectors, strange numbers, a track that is empty", (k, nt) == ("extended", 42) and same(t, ext, set(ext) - {(4, 0)}), lambda: (k, nt, differs(t, ext), r.read("O2")))
        check("what cannot be written is said", r.read("O3") == "1 tracks have sectors of several sizes: they cannot be written\n42 tracks written and read back, 1 sectors with errors\nrc3\n"
              or "several sizes" in r.read("O3") and "1 sectors with errors" in r.read("O3") and "rc3" in r.read("O3"), r.read("O3"))
        k, nt, ns, t = got("R4.DSK")
        check("format: DATA", all([s[:4] for s in ring(t.get((i, 0), []))] == [(i, 0, 0xC1 + q, 2) for q in (0, 5, 1, 6, 2, 7, 3, 8, 4)] and all(s[6] == b"\xe5" * 512 for s in t[i, 0]) for i in range(40))
              and "An empty DATA disc" in r.read("O4") and "rc0" in r.read("O4"), lambda: (k, nt, r.read("O4"), t.get((0, 0), [])[:2]))
        k, nt, ns, t = got("R5.DSK")
        check("format -s: SYSTEM", (k, nt) == ("standard", 40) and all(ring(t[i, 0])[0][2] == 0x41 for i in range(40)), lambda: (k, nt, r.read("O5")))
        boot = open(os.path.join(r.work, "T.DSK"), "rb").read()
        check("the disc in drive A", same(got("RA.DSK")[3], parse(boot)[3]), lambda: (differs(got("RA.DSK")[3], parse(boot)[3]), r.read("O6")))
        q = dict(cwd=r.work, capture_output=True, text=True)
        names = re.findall(r"^(\S+) *\. *(\S*) +\d", subprocess.run(["iDSK", "T.DSK", "-l"], **q).stdout, re.M)
        l = r.read("O7").split("\n")
        check("dsk list: its files", sorted(x.split()[0] for x in l[:-2]) == sorted(a + ("." + b if b else "") for a, b in names), lambda: (l, names))
        subprocess.run(["iDSK", "T.DSK", "-g", "LCROOT.BIN"], **q)
        b = open(os.path.join(r.work, "LCROOT.BIN"), "rb").read() if os.path.exists(os.path.join(r.work, "LCROOT.BIN")) else b"?"
        g = open(r.path("GOT.BIN"), "rb").read() if os.path.exists(r.path("GOT.BIN")) else b""
        check("dsk get: a file of it", len(g) > 1000 and b.startswith(g) and len(b) - len(g) < 1024, lambda: (len(g), len(b), g[:20], b[:20]))
        check("what is not in it, what is no image", "none is not in it" in r.read("O8") and "/mnt/DSK is not a disc image" in r.read("O8"), r.read("O8"))


if __name__ == "__main__":
    headless()
    if os.environ.get("EMU1984") or len(sys.argv) > 1:
        in_1984()
    sys.exit(done("dsk"))
