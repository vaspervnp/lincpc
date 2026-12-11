#!/usr/bin/env python3
"""Build a LinCPC executable (format LX 2, see src/k1/exec.asm) from assembler.

    tools/mklx.py prog.asm [-o prog] [--pages N] [--split N] [--far-stack N] [-I dir ...]

The source starts with  include "crt0.asm"  (which does "org LX_ORG") and is
assembled twice with RASM, at address 0 and at another address. Bytes that
differ belong to 16 bit addresses that point into the program: their offsets
become the relocation table. Zero bytes at the end of the image are not
stored: the loader gives them back as zeroed memory.

--pages is the program's private memory (stack and malloc) in 256 byte
pages, 2 to 48; the default is 4.

A program in several parts
--------------------------
A part of a program is what is in the window at one time, and it cannot be
larger than a bank: 15872 bytes. A program that is larger is loaded as up
to 8 parts, each in a bank of its own. For that the source must say what
can be moved about, with lines that start in column 1:

    ;;unit      a routine (a function) follows: it stays in one piece
    ;;data      from here: data that starts with given values
    ;;libs      from here: the includes of the libraries (the linker writes
                its own, so this section is only read by the plain build)
    ;;bss       from here: data that starts as zeroes

tools/lcc.py writes its output like that. The linker measures the units,
fills the parts with them in the order of the source, and gives each part
its own copy of the library routines it uses. The data cannot be in a bank,
because the parts must all see it: it lives in the program's private
memory, so --pages must have room for it. (Part 0 carries its first values
behind its code and the start-up code copies them.)

A routine of another part is called like any other: where a part names a
label of another one, the linker makes it mean a far call record in the
data, RST #20 / address / bank, and the kernel does the rest (ufar in
src/low/core.asm). A line  "dw label ;;far"  in the data stores the address
of such a record, which is how the address of a routine is kept where any
part may call through it (tables of virtual functions). --far-stack is how
deep calls between parts may nest (64); each level is 3 bytes of private
memory.

Without --split the linker makes one part if the program fits in one, and
otherwise fills each part to the brim. --split N starts a new part whenever
the routines of one would pass N bytes: a way to test a program in parts
while it is still small.
"""
import argparse, os, re, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DELTA = 0x2301                      # both bytes of a relocated word change
PART_MAX = 62 * 256                 # a bank, without its last two pages
MAXPARTS = 8
MAXPAGES = 48                       # of private memory: all processes together have 64
DORG = 0x8000                       # where the data is assembled: anywhere clear of the code
U_USER = 56                         # the kernel's own start of a process area
MARK = re.compile(r"^;;(unit|data|libs|bss)\s*$")
FAR = re.compile(r"^(\s*dw\s+)([A-Za-z_]\w*)\s*;;far\s*$")
WORD = re.compile(r"(?<![.\w#])[A-Za-z_]\w*")
LABEL = re.compile(r"^([A-Za-z_]\w*):")


def die(msg):
    sys.exit("mklx: " + msg)


def w(n):
    return (n & 0xFFFF).to_bytes(2, "little")


def rasm(src, defs, incs, cwd, out="out"):
    """Assemble src in cwd; what it saves is left there. Returns the text RASM printed."""
    cmd = ["rasm", src, "-o", os.path.join(cwd, out)] + ["-D%s=%d" % d for d in defs.items()]
    for d in incs:
        cmd.append("-I" + d + os.sep)
    r = subprocess.run(cmd, cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if r.returncode != 0:
        sys.stderr.write(r.stdout)
        die("the assembler failed")
    return r.stdout


def diff(a, b, what):
    """The offsets of the words that are DELTA apart in the two images."""
    if len(a) != len(b):
        die("the two assemblies of %s differ in length" % what)
    out, i = [], 0
    while i < len(a):
        if a[i] == b[i]:
            i += 1
            continue
        if i + 1 >= len(a) or ((b[i] | b[i + 1] << 8) - (a[i] | a[i + 1] << 8)) & 0xFFFF != DELTA:
            die("offset %d of %s holds part of an address; only whole 16 bit "
                "addresses can be relocated" % (i, what))
        out.append(i)
        i += 2
    return out


def rebase(img, relocs, org):
    """The words at relocs were assembled for org: make them offsets."""
    img = bytearray(img)
    for r in relocs:
        v = ((img[r] | img[r + 1] << 8) - org) & 0xFFFF
        img[r], img[r + 1] = v & 255, v >> 8
    return img


def table(relocs):
    """A relocation table: for every word the distance from the end of the one before."""
    out, p = bytearray(), 0
    for r in sorted(relocs):
        d = r - p
        while d >= 255:
            out.append(255)
            d -= 255
        out.append(d)
        p = r + 2
    return bytes(out)


def lx(pages, far, nfar, parts):
    """The file. parts: (bytes, zeroes behind them, relocations, relocations of data)."""
    if not 2 <= pages <= MAXPAGES:
        die("--pages must be 2 to %d" % MAXPAGES)
    out = b"LX" + bytes([2, pages, len(parts), 0]) + w(0) + w(far) + w(nfar) + bytes(4)
    for code, bss, rel, drel in parts:
        t1, t2 = table(rel), table(drel)
        out += w(len(code)) + w(bss) + w(len(t1)) + w(len(t2)) + code + t1 + t2
    if len(out) > 65535:
        die("the file would be %d bytes; a file holds 65535 at most" % len(out))
    return out


# ---- one part: the whole source as it is ---------------------------------------

def single(src, incs, tmp):
    """-> (image, zeroes behind it, relocations), or None if it is too large for one part."""
    img = []
    for tag, org in (("a", 0), ("b", DELTA)):
        rasm(src, {"LX_ORG": org}, incs, tmp, tag)
        img.append(open(os.path.join(tmp, tag + ".bin"), "rb").read())
        if len(img[0]) > PART_MAX:
            return None
    a, b = img
    relocs = diff(a, b, "the program")
    code = a.rstrip(b"\0")
    last = max(relocs) + 2 if relocs else 0
    code = a[:max(len(code), last, 1)]
    return code, len(a) - len(code), relocs


# ---- several parts ---------------------------------------------------------------

def sections(text):
    """The marked source -> units, data, bss (lists of lines), or None if it has no units."""
    units, data, bss, cur = [], [], [], []
    for line in text.split("\n"):
        m = MARK.match(line)
        if not m:
            cur.append(line)
        elif m.group(1) == "unit":
            cur = []
            units.append(cur)
        else:
            cur = {"data": data, "libs": [], "bss": bss}[m.group(1)]
    return (units, data, bss) if units else None


def words(lines):
    found = set()
    for l in lines:
        found.update(WORD.findall(l.split(";")[0]))
    return found


class Parts:
    """A program whose units are spread over parts."""

    def __init__(self, units, data, bss, incs, tmp, farstack):
        self.units, self.bss, self.incs, self.tmp, self.farstack = units, bss, incs, tmp, farstack
        self.far = set()                    # what the data keeps the address of
        self.data = []
        for l in data:
            m = FAR.match(l)
            if m:
                self.far.add(m.group(2))
                l = "%s__T_%s" % m.groups()
            self.data.append(l)
        self.home = {}                      # label -> the unit it is in
        for i, u in enumerate(units):
            for l in u:
                m = LABEL.match(l)
                if m:
                    self.home[m.group(1)] = i
        self.uses = [words(u) & set(self.home) for u in units]
        self.n = 0

    def source(self, k, parts, thunks, extra=()):
        """The source of part k, with the data (which every part is assembled with)."""
        where = {u: p for p, us in enumerate(parts) for u in us}
        own = lambda x: where[self.home[x]] if x in self.home else 0
        L = ["        org LX_DORG",
             "__data: dw __fstk                       ; the far stack: its free end",
             "        dw __fstk_end                   ; and its limit"]
        for x in thunks:
            mine = own(x) == k
            L += ["__T_%s:" % x, "        rst #20",
                  "        dw %s" % (x + "-LX_ORG" if mine else "0"), "        db %d" % (k if mine else 0)]
        L += self.data
        L += ['__arg0: db "prog",0', "_errno: dw 0", "__seed: dw 12345", "__dzero:",
              "__brk:  dw 0", "__argv: ds 26", "__olen: db 0", "__obuf: ds 64"]
        L += self.bss
        L += ["__fstk: ds %d" % (3 * self.farstack), "__fstk_end:", "__dend:"]
        seen = set(["_main"]) if k == 0 else set()
        for u in parts[k]:
            seen |= self.uses[u]
        for x in sorted(seen):
            if x in thunks and own(x) != k:
                L.append("%s equ __T_%s" % (x, x))
        L += ['        include "crt0.asm"'] if k == 0 else ['        include "lincpc.inc"', "        org LX_ORG"]
        for u in parts[k]:
            L += ["__u%d:" % u] + self.units[u]
        L += ["__uend:", '        include "libx.asm"', '        include "libc.asm"', "__dimg:", "__cend:"]
        L += list(extra)
        L += ["__info: dw __dend-__dzero",
              '        save "c.bin",LX_ORG,__cend-LX_ORG',
              '        save "d.bin",__data,__dzero-__data',
              '        save "i.bin",__info,2', ""]
        return "\n".join(L)

    def run(self, text, org, dorg, keep=None):
        self.n += 1
        d = os.path.join(self.tmp, "r%d" % self.n)
        os.mkdir(d)
        src = os.path.join(d, "part.asm")
        open(src, "w").write(text)
        if keep:
            open(keep, "w").write(text)
        rasm(src, {"LX_ORG": org, "LX_DORG": dorg, "LX_PARTS": 1}, self.incs, d)
        return [open(os.path.join(d, f), "rb").read() for f in ("c.bin", "d.bin", "i.bin")] + [d]

    def thunks(self, parts):
        """The routines that need a far call record: the ones another part names, and
        the ones the data keeps the address of."""
        where = {u: p for p, us in enumerate(parts) for u in us}
        need = set(self.far)
        for p, us in enumerate(parts):
            for u in us:
                need |= {x for x in self.uses[u] if where[self.home[x]] != p}
        if "_main" in self.home and where[self.home["_main"]] != 0:
            need.add("_main")
        return sorted(need)

    def measure(self):
        """-> sizes of the units, of the start-up code, of all library code, of the data."""
        n = len(self.units)
        tab = ["__utab: dw __u0-LX_ORG"] + ["        dw __u%d-__u%d" % (i + 1, i) for i in range(n - 1)] + \
              ["        dw __uend-__u%d" % (n - 1), "        dw __cend-__uend",
               '        save "u.bin",__utab,%d' % (2 * (n + 2))]
        text = self.source(0, [list(range(n))], sorted(self.far), tab)
        c, d, i, where = self.run(text, 0, 0xE000)
        u = open(os.path.join(where, "u.bin"), "rb").read()
        v = [u[j] | u[j + 1] << 8 for j in range(0, len(u), 2)]
        return v[1:n + 1], v[0], v[n + 1], len(d)

    def link(self, parts, listing=None):
        """Assemble every part three ways. -> (the parts for lx(), where the far
        call records are, how many, the data's sizes)."""
        th = self.thunks(parts)
        out, images, dimg, drel0, dbss = [], [], None, None, 0
        for k in range(len(parts)):
            text = self.source(k, parts, th)
            keep = "%s.part%d" % (listing, k) if listing else None
            ca, da, ia, _ = self.run(text, 0, DORG, keep)
            cb, db, _, _ = self.run(text, DELTA, DORG)
            cc, dc, _, _ = self.run(text, 0, DORG + DELTA)
            what = "part %d" % k
            if da != db:
                die("the data holds the address of code (%s): mark it with ;;far" % what)
            rel, drel = diff(ca, cb, what), diff(ca, cc, what)
            if set(rel) & set(drel):
                die("%s: a word is an address of code and of data at once" % what)
            images.append(da)
            if k == 0:
                drel0, dbss = diff(da, dc, "the data"), ia[0] | ia[1] << 8
                dimg = rebase(da, drel0, DORG)
            elif len(da) != len(dimg):
                die("the data of %s is laid out differently" % what)
            out.append([bytes(rebase(ca, drel, DORG)), 0, rel, drel])
        where = {u: p for p, us in enumerate(parts) for u in us}
        for j, x in enumerate(th):              # every record from the part that knows the routine
            p = where[self.home[x]] if x in self.home else 0
            dimg[4 + 4 * j:8 + 4 * j] = images[p][4 + 4 * j:8 + 4 * j]
        code0 = out[0][0]
        out[0][0] = code0 + bytes(dimg)
        out[0][3] = out[0][3] + [len(code0) + r for r in drel0]
        return out, len(code0) + 4, len(th), len(dimg), dbss


def pack(sizes, caps):
    parts, used = [[]], 0
    for i, s in enumerate(sizes):
        if parts[-1] and used + s > caps[min(len(parts) - 1, len(caps) - 1)]:
            parts.append([])
            used = 0
        parts[-1].append(i)
        used += s
    return parts


def several(text, pages, incs, tmp, split, farstack, listing):
    sec = sections(text)
    if not sec:
        die("the program is larger than %d bytes, and its source does not say how it "
            "can be divided (see the ;;unit lines in tools/mklx.py)" % PART_MAX)
    prog = Parts(sec[0], sec[1], sec[2], incs, tmp, farstack)
    sizes, crt, lib, dsize = prog.measure()
    if split:
        caps = [split]
    else:                                   # every part may need all of the library
        room = PART_MAX - lib - 32
        caps = [room - crt - dsize - 4 * len(sizes)] + [room] * (MAXPARTS - 1)
    for attempt in range(12):
        parts = pack(sizes, caps)
        if len(parts) > MAXPARTS:
            die("the program needs %d parts; %d is the most%s"
                % (len(parts), MAXPARTS, " (choose a larger --split)" if split else ""))
        out, far, nfar, dlen, dbss = prog.link(parts, listing)
        over = [(k, len(p[0]) - PART_MAX) for k, p in enumerate(out) if len(p[0]) > PART_MAX]
        if not over:
            break
        if split:
            die("part %d is %d bytes too large: choose a smaller --split" % over[0])
        for k, extra in over:               # less in that part, and try again
            while len(caps) <= k:
                caps.append(caps[-1])
            caps[k] -= extra + 64
    else:
        die("the program cannot be divided into parts that fit")
    room = pages * 256 - U_USER
    if dlen + dbss + 256 > room:
        die("the data takes %d bytes of private memory: --pages must be at least %d"
            % (dlen + dbss, min(MAXPAGES, (dlen + dbss + 256 + U_USER + 255) // 256))
            + (" (and %d is the most)" % MAXPAGES if dlen + dbss + 256 + U_USER > MAXPAGES * 256 else ""))
    info = {"parts": [len(p[0]) for p in out], "data": dlen + dbss, "far": nfar,
            "relocs": sum(len(p[2]) + len(p[3]) for p in out), "code": sum(len(p[0]) for p in out) - dlen,
            "bss": 0}
    return lx(pages, far, nfar, out), info


def build(src, pages=4, incs=(), split=0, farstack=64, listing=None):
    """-> (the file, what there is to say about it)"""
    incs = [os.path.dirname(os.path.abspath(src))] + list(incs) + \
           [os.path.join(ROOT, "sdk", "lib"), os.path.join(ROOT, "sdk", "include")]
    src = os.path.abspath(src)
    with tempfile.TemporaryDirectory() as tmp:
        one = None if split else single(src, incs, tmp)
        if one is None:
            return several(open(src).read(), pages, incs, tmp, split, farstack, listing)
    code, bss, relocs = one
    info = {"parts": [len(code)], "data": 0, "far": 0, "relocs": len(relocs), "code": len(code), "bss": bss}
    return lx(pages, 0, 0, [(code, bss, relocs, [])]), info


def describe(out, data, info, pages):
    if len(info["parts"]) == 1 and not info["data"]:
        return "%s: %d bytes (code %d, zeroed %d, %d relocations, %d pages of memory)" \
               % (out, len(data), info["code"], info["bss"], info["relocs"], pages)
    return "%s: %d bytes in %d part%s (code %s, data %d, %d far call records, %d relocations, " \
           "%d pages of memory)" \
           % (out, len(data), len(info["parts"]), "" if len(info["parts"]) == 1 else "s",
              " + ".join(str(n) for n in info["parts"]), info["data"], info["far"], info["relocs"], pages)


def main():
    ap = argparse.ArgumentParser(description="assemble a LinCPC LX executable")
    ap.add_argument("source")
    ap.add_argument("-o", "--output")
    ap.add_argument("--pages", type=int, default=4)
    ap.add_argument("--split", type=int, default=0, help="start a new part every N bytes of routines")
    ap.add_argument("--far-stack", type=int, default=64, help="how deep calls between parts nest")
    ap.add_argument("-I", dest="incs", action="append", default=[])
    args = ap.parse_args()
    out = args.output or os.path.splitext(args.source)[0]
    data, info = build(args.source, args.pages, args.incs, args.split, args.far_stack)
    open(out, "wb").write(data)
    print(describe(out, data, info, args.pages))


if __name__ == "__main__":
    main()
