#!/usr/bin/env python3
"""Test a program's code kept in memory between its starts (plan item 198: src/k2/keep.asm).

    python3 tests/keep.py           (or: make test-keep; with CPCEMU_DIR=build/cpcemu1m)
    python3 tests/keep.py 128K      the plain 6128: nothing is kept there, and nothing is lost

sb is built with lcc --keep: its file says that it may be started again from its code in memory,
and lists the places where its library keeps variables in the code. With a RAM expansion the
kernel keeps the code of the last such program when it ends. What is looked at, in the headless
emulator:
  - the file: the mark in its header, the list behind part 0;
  - the first start loads, the second does not: more than a second faster;
  - the code that is kept is, byte for byte, what the loader makes of the file (worked out here:
    the relocations and the far call records), but for the listed places; and at the next start
    those are zeroes again;
  - the pages count as free while they are kept, and the allocator's counts agree;
  - another program at the same path (the file written again, a moment after it ran): the new
    one runs, not the old;
  - memory short: files fill the pool, the kept pages go to them, and the program loads again;
  - its memory at another place: loaded again, and kept again;
  - two at once: both run, one copy is kept, no run of pages is left over.
"""
import ctypes, os, shutil, struct, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, "build", "keep")
LD_KEPT = 0xFE
bad = 0


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        bad += 1
        if show is not None:
            print(show() if callable(show) else show)
    return ok


# ---- the file, and what the loader makes of it (k1/exec.asm) ----------------------------------
def parts_of(path):
    b = open(path, "rb").read()
    assert b[:2] == b"LX" and b[2] == 2, "not an LX 2 file"
    far, nfar = struct.unpack("<HH", b[8:12])
    at, out = 16, []
    for k in range(b[4]):
        size, bss, nrel, ndrel = struct.unpack("<HHHH", b[at:at + 8])
        at += 8
        out.append((b[at:at + size], bss, b[at + size:at + size + nrel], b[at + size + nrel:at + size + nrel + ndrel]))
        at += size + nrel + ndrel
    return b[5], far, nfar, out


def places_of(path):
    """the variables in the code that the file lists behind part 0: (part, offset, length)"""
    code = parts_of(path)[3][0][0]
    n = code[-1]
    return [struct.unpack("<BHH", code[len(code) - 1 - 5 * (n - k):len(code) + 4 - 5 * (n - k)]) for k in range(n)]


def fix(img, table, add):
    p = 0
    for t in table:
        if t == 255:
            p += 255
            continue
        p += t
        w = (img[p] | img[p + 1] << 8) + add & 0xFFFF
        img[p], img[p + 1] = w & 255, w >> 8
        p += 2


def loaded(path, runs, area, descs):
    """runs: (bank index, first page, pages) of each part -> the bytes each part starts as"""
    _, far, nfar, parts = parts_of(path)
    out = []
    for (code, bss, t1, t2), (bi, pg, n) in zip(parts, runs):
        img = bytearray(code) + bytearray(bss)
        fix(img, t1, 0x4000 + pg * 256)
        fix(img, t2, (0x80 + area) * 256 + 56)
        out.append(img)
    for i in range(nfar):
        o = far + 4 * i
        part = out[0][o + 3]
        out[0][o + 2] = (out[0][o + 2] + 0x40 + runs[part][1]) & 255
        out[0][o + 3] = descs[runs[part][0]]
    return out


# ---- the machine's memory -----------------------------------------------------------------------
def bank_ptr(s, desc):
    """the 16K a bank descriptor selects, with a RAM expansion of any size (low/core.asm, bank_set)"""
    import cpc as cpcmod
    lib = cpcmod._lib
    lib.cpcemu_ram_ptr.restype = ctypes.POINTER(ctypes.c_uint8)
    lib.cpcemu_ram_ptr.argtypes = [ctypes.c_void_p, ctypes.c_int]
    if desc == 0xC0:
        idx = 1
    else:
        if desc & 0xC4 == 0xC4:
            group = 0
        else:
            top = desc >> 6
            group = 0x7F - (0x7C + top) if desc & 4 else 0x7F - (0x7B - top)
        v = desc | 0xC4
        idx = 4 * (group * 8 + ((v >> 3) & 7) + 1) + (v & 3)
    return lib.cpcemu_ram_ptr(s.cpc._h, idx)


class Machine:
    def __init__(self, s):
        self.s, self.sym = s, s.sym

    def procs(self):
        out = {}
        for k in range(24):
            e = self.s.cpc.read_ram(self.sym["PROCTAB"] + 64 * k, 64)
            if e[0]:
                out.setdefault(e[52:60].split(b"\0")[0].decode("latin1"), []).append((k, e))
        return out

    def runs(self, owner):
        tab = self.s.cpc.read_ram(self.sym["LD_TAB"], 48 * 4)
        return [(tab[i + 2], tab[i + 1], tab[i + 3]) for i in range(0, 192, 4) if tab[i] == owner]

    def owners(self):
        tab = self.s.cpc.read_ram(self.sym["LD_TAB"], 48 * 4)
        return sorted({tab[i] for i in range(0, 192, 4) if tab[i]})

    def descs(self):
        return self.s.cpc.read_ram(self.sym["BANK_TAB"], 255)

    def code(self, runs):
        d = self.descs()
        return [ctypes.string_at(bank_ptr(self.s, d[bi]), 0x4000)[pg * 256:(pg + n) * 256] for bi, pg, n in runs]

    def free(self):
        """(pages_free, the sum of the banks' own counts)"""
        n = self.s.byte(self.sym["NBANKS"])
        return self.s.word(self.sym["PAGES_FREE"]), sum(self.s.cpc.read_ram(self.sym["BANK_FREE"], n))

    def keep_var(self, name, value=None):
        """a variable of k2/keep.asm, in user bank 2 (#C7)"""
        p = bank_ptr(self.s, 0xC7)
        at = self.sym[name] - 0x4000
        if value is not None:
            p[at] = value
        return p[at]

    def counts_agree(self):
        pf, banks = self.free()
        kept = sum(n for _, _, n in self.runs(LD_KEPT))
        return pf == banks + kept, (pf, banks, kept)

    def gone(self, name, frames=3000):
        for _ in range(frames // 5):
            if name not in self.procs():
                return True
            self.s.frames(5)
        return False

    def timed(self, cmd, done, limit=4000):
        """jiffies from a command line to a row that done() takes"""
        s = self.s
        s.line("clear", settle=0)
        s.frames(60)
        t0 = s.word(self.sym["JIFFIES"])
        s.line(cmd, settle=0)
        n = 0
        while not any(done(r) for r in s.screen()) and n < limit:
            s.frames(1)
            n += 1
        n = (s.word(self.sym["JIFFIES"]) - t0) & 0xFFFF
        s.frames(10)                    # (the row may still be on its way to the screen)
        return n, [r.rstrip() for r in s.screen() if r.strip()]


def differ(want, mem, places=()):
    """where the code in memory is not what the loader makes: [(part, offset)], the listed places left out"""
    skip = {(k, at + i) for k, at, n in places for i in range(n)}
    return [(k, i) for k, (w, m) in enumerate(zip(want, mem)) for i in range(len(w)) if w[i] != m[i] and (k, i) not in skip]


def build(work):
    for name in ("ka", "kb"):
        r = subprocess.run([sys.executable, os.path.join(ROOT, "tools", "lcc.py"),
                            os.path.join(ROOT, "tests", "keep", name + ".cpp"), "-o", os.path.join(work, name.upper()),
                            "--pages", "8", "--keep", "--no-map"], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        if r.returncode:
            sys.exit("FAIL: %s does not compile:\n%s" % (name, r.stdout))
    text = {"P0.SB": "for i = 1 to 3\n  print i\nnext\ntotal = 7\nprint total\n",
            "P3.SB": "t = 0\nfor i = 1 to 3000\n  t = t + 1\nnext\nprint \"done\"; t\n"}
    for name, t in text.items():
        b = t.encode()
        open(os.path.join(work, name), "wb").write(b + b"\x1a" * (-len(b) % 128))
    b = open(os.path.join(ROOT, "tests", "sb", "loops.sb"), "rb").read()
    open(os.path.join(work, "P1.SB"), "wb").write(b + b"\x1a" * (-len(b) % 128))
    shutil.copy(os.path.join(ROOT, "build", "sb", "SB"), os.path.join(work, "SB"))


def disc(work, names):
    import cpctest
    dsk = os.path.join(work, "keep.dsk")
    shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
    cpctest.disc_remove(dsk, "FM", "NEOFETCH", "SERVICE", "MORE", "HELLO", "CPK")
    for n in names:
        subprocess.run(["iDSK", dsk, "-i", os.path.join(work, n), "-t", "2" if "." not in n else "0"], check=True,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return dsk


def plain():
    """the plain 6128: the code that keeps programs is not there (its pages are pool), and a
    program that may be kept runs as any other, every time"""
    import cc as cctest
    os.makedirs(BUILD, exist_ok=True)
    build(BUILD)
    s = cctest.login(disc(BUILD, ("KA", "KB")))
    m = Machine(s)
    check("128K: no RAM expansion", s.byte(s.sym["NBANKS"]) < 6, lambda: s.byte(s.sym["NBANKS"]))
    cctest.until(s, "cp /media/fd0/ka /tmp/ka; cp /media/fd0/kb /tmp/kb; chmod 755 /tmp/ka /tmp/kb", "c0")
    s.frames(150)
    f0 = m.free()
    rows = []
    for k in range(3):
        cctest.until(s, "/tmp/ka; /tmp/kb", "r%d" % k)
        rows.append([r.rstrip() for r in s.screen() if r.startswith(("one", "two"))])
    check("128K: a program that may be kept runs, three times over", rows == [["one 300001", "two 300001"]] * 3, rows)
    check("128K: nothing is kept, and no page is lost", m.owners() == [] and m.free() == f0 and f0[0] == f0[1],
          lambda: (m.owners(), f0, m.free()))
    print("keep (128K): %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


def main():
    if sys.argv[1:] == ["128K"]:
        return plain()
    import cc as cctest
    os.makedirs(BUILD, exist_ok=True)
    build(BUILD)
    SB = os.path.join(BUILD, "SB")
    cut, _, _, parts = parts_of(SB)
    places = places_of(SB)
    check("sb's file says that it may be kept: the mark in its header, %d parts without zeroed memory of their own"
          % len(parts), cut == 0x80 and all(p[1] == 0 for p in parts), cut)
    check("and lists the variables in its code: %s" % ", ".join("%d bytes in part %d" % (n, k) for k, at, n in places),
          0 < len(places) <= 25 and all(0 < n <= 128 and at + n <= len(parts[k][0]) for k, at, n in places), places)
    s = cctest.login(disc(BUILD, ("SB", "KA", "KB", "P0.SB", "P1.SB", "P3.SB")))
    m = Machine(s)
    cctest.until(s, "cp /media/fd0/sb /usr/bin/sb; cp /media/fd0/ka /tmp/ka0; cp /media/fd0/kb /tmp/kb; cd /tmp", "c0")
    cctest.until(s, "chmod 755 /usr/bin/sb ka0 kb; cp /media/fd0/p0.sb p0.sb", "c1")    # (98 characters a line)
    cctest.until(s, "cp /media/fd0/p1.sb p1.sb; cp /media/fd0/p3.sb p3.sb", "c2")
    s.frames(200)
    said = lambda r: "in order" in r or " in line " in r
    f0 = m.free()
    check("before anything: the counts of free pages agree, and nothing is kept", m.counts_agree()[0] and not m.owners(),
          lambda: (m.counts_agree(), m.owners()))

    # ---- the first start loads, the second does not ---------------------------------------------
    cold, rows = m.timed("sb -c p0.sb", said)
    m.gone("sb")
    kept = m.runs(LD_KEPT)
    check("sb ended: its %d parts are kept (%d pages), and are nobody's" % (len(kept), sum(n for _, _, n in kept)),
          len(kept) == len(parts) and m.owners() == [LD_KEPT] and m.keep_var("LC_ST") == 2,
          lambda: (kept, m.owners(), m.keep_var("LC_ST")))
    check("the pages count as free: as many as before it ran, and the banks' counts agree with them",
          m.free()[0] == f0[0] and m.counts_agree()[0], lambda: (f0, m.free(), m.counts_agree()))
    area = m.keep_var("LC_AREA")
    want = loaded(SB, kept, area, m.descs())
    d = differ(want, m.code(kept), places)
    check("the kept code is what the loader makes of the file, byte for byte, but for the listed variables", not d, d[:8])
    warm, rows2 = m.timed("sb -c p0.sb", said)
    m.gone("sb")
    check("the second start does not load: %.2f s, the first %.2f s" % (warm / 50, cold / 50),
          warm + 50 <= cold and [r for r in rows if said(r)] == [r for r in rows2 if said(r)], lambda: (rows, rows2))
    check("and the same pages are kept again", m.runs(LD_KEPT) == kept and m.counts_agree()[0],
          lambda: (kept, m.runs(LD_KEPT), m.counts_agree()))

    # ---- at a start from the kept code the variables are zeroes again ---------------------------
    dirty = [(k, at, bytes(m.code(kept)[k][at:at + n])) for k, at, n in places]
    s.line("clear; sb -w p1.sb", settle=0)
    first = None
    for _ in range(4000):                   # as soon as the process is there
        s.cpc.run_us(1000)
        if "sb" in m.procs():
            slot = m.procs()["sb"][0][0]
            first = m.runs(slot + 1)
            if first:
                break
    d = differ(want, m.code(first)) if first else ["no sb"]
    check("a start from the kept code: the same pages, and the code is what the loader makes, every byte "
          "(the variables held %s)" % ", ".join(v.hex() for _, _, v in dirty if any(v)), first == kept and not d,
          lambda: (first, kept, d[:8]))
    for _ in range(100):
        s.frames(25)
        if any("press a key" in r for r in s.screen()):
            break
    exp = [l[3:].rstrip() for l in open(os.path.join(ROOT, "tests", "sb", "loops.sb")).read().split("\n") if l.startswith("'= ")]
    got = [r.rstrip() for r in s.screen()]
    check("and the program it runs says what it should (tests/sb/loops.sb: %d lines)" % len(exp),
          all(e in got for e in exp), lambda: (exp, got))
    s.type(" ")
    m.gone("sb")
    d = differ(want, m.code(m.runs(LD_KEPT)), places)
    check("after that run, too, only the listed variables have changed", m.runs(LD_KEPT) == kept and not d, d[:8])

    # ---- another program at the same path ----------------------------------------------------------
    cctest.until(s, "cp ka0 ka; ./ka", "k1")
    one = [r.rstrip() for r in s.screen() if r.startswith(("one", "two"))]
    s.frames(150)
    cctest.until(s, "./ka", "k2")
    one2 = [r.rstrip() for r in s.screen() if r.startswith(("one", "two"))]
    check("another program that may be kept: it runs, twice, and the long number it prints is right both times",
          one == ["one 300001"] and one2 == ["one 300001"], lambda: (one, one2))
    check("one program is kept at a time: that one now, and sb's pages are free",
          len(m.runs(LD_KEPT)) == 1 and m.counts_agree()[0] and f0[0] - 80 < m.free()[0] <= f0[0],
          lambda: (m.runs(LD_KEPT), m.counts_agree(), f0))
    cctest.until(s, "cp kb ka; ./ka", "k3")
    two = [r.rstrip() for r in s.screen() if r.startswith(("one", "two"))]
    check("the file written again with another program: the new one runs, not the kept one", two == ["two 300001"], two)
    cctest.until(s, "cp ka0 ka; ./ka; cp kb ka; ./ka; ./ka; cp ka0 ka; ./ka", "k4")
    quick = [r.rstrip() for r in s.screen() if r.startswith(("one", "two"))]
    check("written and run in the same moment, again and again: every start is the file's program",
          quick == ["one 300001", "two 300001", "two 300001", "one 300001"], quick)

    # ---- memory short: the kept pages are given back ----------------------------------------------
    cctest.until(s, "sb -c p0.sb", "m0")
    m.gone("sb")
    kept = m.runs(LD_KEPT)
    pf = m.free()[0]
    check("sb is kept again (%d pages of %d free)" % (sum(n for _, _, n in kept), pf), len(kept) == len(parts), kept)
    n = pf * 256 // os.path.getsize(SB) + 2
    for k in range(0, n, 3):
        cctest.until(s, "; ".join("cp /usr/bin/sb f%d" % i for i in range(k, min(n, k + 3))), "m1", frames=20000)
    check("files fill the memory (%d copies of sb asked for): the kept pages went to them, and the counts agree"
          % n, not m.runs(LD_KEPT) and m.counts_agree()[0] and m.free()[0] < 256 and m.keep_var("LC_ST") == 0,
          lambda: (m.runs(LD_KEPT), m.counts_agree(), m.keep_var("LC_ST"), [r.rstrip() for r in s.screen() if r.strip()]))
    for k in range(0, n, 6):
        cctest.until(s, "rm %s" % " ".join("f%d" % i for i in range(k, min(n, k + 6))), "m2", frames=6000)
    again, rows3 = m.timed("sb -c p0.sb", said)
    m.gone("sb")
    check("the files gone, sb loads again (%.2f s) and is kept" % (again / 50),
          any("in order" in r for r in rows3) and again > warm + 50 and len(m.runs(LD_KEPT)) == len(parts)
          and m.counts_agree()[0], lambda: (rows3, again, m.runs(LD_KEPT), m.counts_agree()))

    # ---- its memory at another place ----------------------------------------------------------------
    area = m.keep_var("LC_AREA")
    m.keep_var("LC_AREA", area - 1)         # (as if it had been kept from a start somewhere else)
    moved, rows4 = m.timed("sb -c p0.sb", said)
    m.gone("sb")
    check("kept for memory at another place: it is loaded for this one (%.2f s), and kept for it" % (moved / 50),
          any("in order" in r for r in rows4) and moved > warm + 50 and m.keep_var("LC_AREA") == area
          and len(m.runs(LD_KEPT)) == len(parts) and m.counts_agree()[0],
          lambda: (rows4, moved, m.keep_var("LC_AREA"), area, m.runs(LD_KEPT)))

    # ---- two at once ------------------------------------------------------------------------------------
    s.line("clear; sb p3.sb > /tmp/o3 &", settle=0)
    for _ in range(400):                    # (the one in the background is there, and runs)
        s.frames(5)
        if "sb" in m.procs():
            break
    cctest.until(s, "sb -c p0.sb; sb -c p0.sb", "t2", frames=20000)
    rows5 = [r.rstrip() for r in s.screen() if r.strip()]
    both = len(m.procs().get("sb", []))
    m.gone("sb", 20000)
    cctest.until(s, "cat /tmp/o3", "t3")
    rows5 += [r.rstrip() for r in s.screen() if r.strip()]
    check("two at once, one of them twice: each says what it should",
          sum("in order" in r for r in rows5) == 2 and "done3000" in rows5 and both == 1, lambda: (rows5, both))
    check("afterwards one copy is kept, no run of pages is left over, and the counts agree",
          m.owners() == [LD_KEPT] and len(m.runs(LD_KEPT)) == len(parts) and m.counts_agree()[0],
          lambda: (m.owners(), m.runs(LD_KEPT), m.counts_agree()))
    # (the copy that is kept ran beside the other one, with its memory wherever there was room:
    #  the next start, alone, may have to load; the one after it does not)
    beside = m.keep_var("LC_AREA")
    m.timed("sb -c p0.sb", said)
    m.gone("sb")
    last, _ = m.timed("sb -c p0.sb", said)
    check("and a start alone again does not load (%.2f s; the copy kept from the two was for memory at page %d, "
          "alone it is at %d)" % (last / 50, beside, m.keep_var("LC_AREA")), last + 50 <= cold, last)
    print("keep: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
