#!/usr/bin/env python3
"""Build a LinCPC executable (format LX 2, see src/k1/exec.asm) from assembler.

    tools/mklx.py prog.asm [-o prog] [--pages N] [--split N] [--far-stack N] [-I dir ...]

The source starts with  include "crt0.asm"  (which does "org LX_ORG") and is
assembled twice with RASM, at address 0 and at another address. Bytes that
differ belong to 16 bit addresses that point into the program: their offsets
become the relocation table. Zero bytes at the end of the image are not
stored: the loader gives them back as zeroed memory.

--pages is the program's private memory (stack and malloc) in 256 byte
pages, 2 to 96; the default is 4.

A program in several parts
--------------------------
A part of a program is what is in the window at one time, and it cannot be
larger than a bank: 15872 bytes. A program that is larger is loaded as up
to 8 parts, each in a bank of its own. For that the source must say what
can be moved about, with lines that start in column 1:

    ;;unit      a routine (a function) follows: it stays in one piece
    ;;each      a routine follows of which every part that names it gets a
                copy of its own, as of the library's (it and the routines
                that call it can then hand each other strings that are in
                the bank instead of in private memory: tools/lcc.py does
                that for the functions "#pragma everypart" names)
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

What a part may hold is counted as if it needed all of the library's
routines that the program uses, which none does: some 2K of every part
stay empty, and a routine that grows pushes those after it into other parts.
"#pragma part NAME ..." in a C++ program (tools/lcc.py) says instead which
functions begin a new part: the parts are as large as they come out, up to
the 15872 bytes, and keep what they held (the desktop, whose drawing is
quick only while what it calls most is beside it).
"""
import argparse, os, re, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DELTA = 0x2301                      # both bytes of a relocated word change
PART_MAX = 62 * 256                 # a bank, without its last two pages
FILE_MAX = 65408                    # bytes of a file of LinCPC, 511 records of a CP/M disc: with one more it would
                                    # come from a disc as 64K, which no file holds (--file-max: less, to try the second)
MAXPARTS = 8
STARTS = []                         # #pragma part: the functions that begin a new part
LASTS = []                          # #pragma last: (label, function, size): memory at the end of that function's part
MAXPAGES = 96                       # of private memory: all processes together have 64, 127 with a RAM expansion
DORG = 0x8000                       # where the data is assembled: anywhere clear of the code
KEEP = 0x80                         # in the header's byte 5: may be started again from its code in memory
KEEP_MAX = 25                       # places of variables in the code that such a program may have,
KEEP_LEN = 128                      # and bytes in one of them (src/k2/keep.asm: LC_MAXV, and its zeroes)
U_USER = 56                         # the kernel's own start of a process area
MARK = re.compile(r"^;;(unit|each|data|libs|bss)\s*$")
FAR = re.compile(r"^(\s*dw\s+)([A-Za-z_]\w*)\s*;;far\s*$")
WORD = re.compile(r"(?<![.\w#])[A-Za-z_]\w*")
LABEL = re.compile(r"^([A-Za-z_]\w*):")


def die(msg):
    sys.exit("mklx: " + msg)


def w(n):
    return (n & 0xFFFF).to_bytes(2, "little")


LIBDEFS = {}                    # lcc --lib-define: names the library asks for with ifdef


def rasm(src, defs, incs, cwd, out="out", fatal=True):
    """Assemble src in cwd; what it saves is left there, and its labels in sym.txt. Returns the
    text RASM printed (None, if fatal is not set, when the code does not fit in the Z80's 64K)."""
    cmd = ["rasm", src, "-o", os.path.join(cwd, out), "-s", "-os", os.path.join(cwd, "sym.txt")] + \
          ["-D%s=%d" % d for d in list(defs.items()) + list(LIBDEFS.items())]
    for d in incs:
        cmd.append("-I" + d + os.sep)
    r = subprocess.run(cmd, cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
    if r.returncode != 0:
        if not fatal and ("output exceed limit" in r.stdout or "Assembling overwrite" in r.stdout):
            return None
        sys.stderr.write(r.stdout)
        die("the assembler failed")
    return r.stdout


def symbols(d):
    """The labels that RASM wrote to sym.txt in d: NAME (in capitals) -> value."""
    out = {}
    try:
        for line in open(os.path.join(d, "sym.txt")):
            f = line.split()
            if len(f) >= 2 and f[1].startswith("#"):
                out[f[0]] = int(f[1][1:], 16)
    except OSError:
        pass
    return out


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


def lx(pages, far, nfar, parts, keep=False):
    """The file, and a second one (or None). parts: (bytes, zeroes behind them,
    relocations, relocations of data). A file of LinCPC holds 65535 bytes: a
    program that is larger has its last parts in a second file, which the
    loader looks for beside the first under the same name with ".1" behind it.
    keep: bit 7 of the header's byte 5 says that the program may be started again from
    its code in memory (--keep; src/k2/keep.asm). An older kernel sees a part number
    that no part has, and loads the program as any other."""
    if not 2 <= pages <= MAXPAGES:
        die("--pages must be 2 to %d" % MAXPAGES)
    blobs = []
    for code, bss, rel, drel in parts:
        t1, t2 = table(rel), table(drel)
        blobs.append(w(len(code)) + w(bss) + w(len(t1)) + w(len(t2)) + code + t1 + t2)
    head = lambda cut: b"LX" + bytes([2, pages, len(parts), cut]) + w(0) + w(far) + w(nfar) + bytes(4)
    if 16 + sum(len(b) for b in blobs) <= FILE_MAX:
        return head(KEEP if keep else 0) + b"".join(blobs), None
    if keep:
        die("--keep: the program is %d bytes, and only one in a single file can be kept"
            % (16 + sum(len(b) for b in blobs)))
    cut = len(parts)
    while cut > 1 and 16 + sum(len(b) for b in blobs[:cut]) > FILE_MAX:
        cut -= 1
    second = b"".join(blobs[cut:])
    if cut == len(parts) or len(second) > FILE_MAX or 16 + sum(len(b) for b in blobs[:cut]) > FILE_MAX:
        die("the program is %d bytes: more than two files hold" % (16 + sum(len(b) for b in blobs)))
    return head(cut) + b"".join(blobs[:cut]), second


# ---- one part: the whole source as it is ---------------------------------------

def single(src, incs, tmp):
    """-> (image, zeroes behind it, relocations), or None if it is too large for one part."""
    img = []
    for tag, org in (("a", 0), ("b", DELTA)):
        if rasm(src, {"LX_ORG": org}, incs, tmp, tag, fatal=False) is None:
            return None                     # more than 64K: certainly several parts
        img.append(open(os.path.join(tmp, tag + ".bin"), "rb").read())
        if len(img[0]) > PART_MAX:
            return None
        if org == 0:
            syms = symbols(tmp)
    a, b = img
    relocs = diff(a, b, "the program")
    code = a.rstrip(b"\0")
    last = max(relocs) + 2 if relocs else 0
    code = a[:max(len(code), last, 1)]
    return code, len(a) - len(code), relocs, syms


# ---- several parts ---------------------------------------------------------------

def sections(text):
    """The marked source -> units, data, bss, units for every part (lists of
    lines), or None if it has no units."""
    units, each, data, bss, cur = [], [], [], [], []
    for line in text.split("\n"):
        m = MARK.match(line)
        if not m:
            cur.append(line)
        elif m.group(1) in ("unit", "each"):
            cur = []
            (units if m.group(1) == "unit" else each).append(cur)
        else:
            cur = {"data": data, "libs": [], "bss": bss}[m.group(1)]
    return (units, data, bss, each) if units else None


def words(lines):
    found = set()
    for l in lines:
        found.update(WORD.findall(l.split(";")[0]))
    return found


class Parts:
    """A program whose units are spread over parts."""

    def __init__(self, units, data, bss, incs, tmp, farstack, each=()):
        self.units, self.bss, self.incs, self.tmp, self.farstack = units, bss, incs, tmp, farstack
        self.each = list(each)              # routines that every part has a copy of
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
        ehome = {}                          # label -> the routine for every part that it is in
        for i, u in enumerate(self.each):
            for l in u:
                m = LABEL.match(l)
                if m:
                    ehome[m.group(1)] = i
        if self.far & set(ehome):
            die("the data keeps the address of %s, of which every part has a copy" % sorted(self.far & set(ehome))[0])
        copies = lambda u: {ehome[x] for x in words(u) & set(ehome)}
        self.ucopies = [copies(u) for u in units]
        self.ecopies = [copies(u) - {i} for i, u in enumerate(self.each)]
        self.euses = [words(u) & set(self.home) for u in self.each]
        # a program that calls stackguard() wants the check in every part's __enter, not only in that of the
        # part that calls it (libc.asm decides with "ifused _stackguard", part by part)
        self.guard = any("_stackguard" in words(u) for u in list(units) + self.each)
        # a program that calls rerun() gets what crt0.asm needs for a second start; the others pay nothing
        self.rerun = any("_rerun" in words(u) for u in list(units) + self.each)
        self.n = 0
        self.symbols = []                   # of every part as link() made it: its labels -> offsets

    def copies(self, part):
        """The routines for every part that the units of a part need, and those need."""
        need, todo = set(), set()
        for u in part:
            todo |= self.ucopies[u]
        while todo:
            e = todo.pop()
            need.add(e)
            todo |= self.ecopies[e] - need
        return sorted(need)

    def names(self, part):
        """The routines of the program that a part names, its copies included."""
        seen = set()
        for u in part:
            seen |= self.uses[u]
        for e in self.copies(part):
            seen |= self.euses[e]
        return seen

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
        L += ["__prec:"]                    # a record for the start of every part: what bank and page
        for j in range(len(parts)):         # it got (__trace in libc.asm reads them)
            L += ["        rst #20", "        dw 0", "        db %d" % j]
        L += self.data
        L += ['__arg0: db "prog",0', "_errno: dw 0", "__seed: dw 12345", "__ofd: db 1", "__dzero:",
              "__brk:  dw 0", "__argv: ds 26", "__olen: db 0", "__obuf: ds 64"]
        L += ["__sp0: dw 0"] if self.rerun else []
        L += self.bss
        L += ["__fstk: ds %d" % (3 * self.farstack), "__fstk_end:", "__dend:"]
        seen = (set(["_main"]) if k == 0 else set()) | self.names(parts[k])
        for x in sorted(seen):
            if x in thunks and own(x) != k:
                L.append("%s equ __T_%s" % (x, x))
        L += ['        include "crt0.asm"'] if k == 0 else ['        include "lincpc.inc"', "        org LX_ORG"]
        for u in parts[k]:
            L += ["__u%d:" % u] + self.units[u]
        L += ["__uend:"] + (["__guard equ _stackguard"] if self.guard else [])
        for e in self.copies(parts[k]):
            L += self.each[e]
        L += ['        include "libx.asm"', '        include "libc.asm"', "__dimg:", "__cend:"]
        L += list(extra)
        L += [("%s equ 0" % l) if extra else ("%s: ds %d" % (l, n)) for l, _, n in self.lasts(parts[k])]    # (extra: it is only measured)
        L += ["__info: dw __dend-__dzero",
              '        save "c.bin",LX_ORG,__cend-LX_ORG',
              '        save "d.bin",__data,__dzero-__data',
              '        save "i.bin",__info,2', ""]
        return "\n".join(L)

    def lasts(self, part):
        """What "#pragma last" puts at the end of this part: it starts as zeros, and is not in the file."""
        return [x for x in LASTS if self.home.get(x[1]) in part]

    def run(self, text, org, dorg, keep=None, fatal=True, part=0, nparts=1, fill=0):
        self.n += 1
        d = os.path.join(self.tmp, "r%d" % self.n)
        os.mkdir(d)
        src = os.path.join(d, "part.asm")
        open(src, "w").write(text)
        if keep:
            open(keep, "w").write(text)
        defs = {"LX_ORG": org, "LX_DORG": dorg, "LX_PARTS": 1, "LX_PART": part, "LX_NPARTS": nparts}
        if self.rerun:
            defs["LX_RERUN"] = 1
        if fill:
            defs["LX_V"] = fill             # (what the library's variables in the code start as)
        if rasm(src, defs,
                self.incs, d, fatal=fatal) is None:
            return None
        return [open(os.path.join(d, f), "rb").read() for f in ("c.bin", "d.bin", "i.bin")] + [d]

    def thunks(self, parts):
        """The routines that need a far call record: the ones another part names, and
        the ones the data keeps the address of."""
        where = {u: p for p, us in enumerate(parts) for u in us}
        need = set(self.far)
        for p, us in enumerate(parts):
            need |= {x for x in self.names(us) if where[self.home[x]] != p}
        if "_main" in self.home and where[self.home["_main"]] != 0:
            need.add("_main")
        return sorted(need)

    def measure(self):
        """-> sizes of the units, of the start-up code, of the library code, of the data.
        All units are assembled as one part for that; if they are more than the
        Z80 can address, in two groups, in four ..."""
        n = len(self.units)
        step = n
        while True:
            got = self.measure_in([list(range(i, min(i + step, n))) for i in range(0, n, step)])
            if got:
                return got
            if step == 1:
                die("a routine is larger than the memory of the machine")
            step = (step + 1) // 2

    def measure_in(self, groups):
        sizes, crt, lib, dsize = [0] * len(self.units), 0, 0, 0
        th = self.thunks(groups)
        for k, g in enumerate(groups):
            tab = ["__utab: dw __u%d-LX_ORG" % g[0]] + \
                  ["        dw __u%d-__u%d" % (g[j + 1], g[j]) for j in range(len(g) - 1)] + \
                  ["        dw __uend-__u%d" % g[-1], "        dw __cend-__uend",
                   '        save "u.bin",__utab,%d' % (2 * (len(g) + 2))]
            r = self.run(self.source(k, groups, th, tab), 0, 0xA000, fatal=False, part=k, nparts=len(groups))
            if r is None:
                return None
            u = open(os.path.join(r[3], "u.bin"), "rb").read()
            v = [u[j] | u[j + 1] << 8 for j in range(0, len(u), 2)]
            for j, unit in enumerate(g):
                sizes[unit] = v[1 + j]
            if k == 0:
                crt, dsize = v[0], len(r[1])
            lib = max(lib, v[len(g) + 1])       # (a part may need more of it: link() is tried again then)
        return sizes, crt, lib, dsize

    def link(self, parts, listing=None, kept=False):
        """Assemble every part three ways. -> (the parts for lx(), where the far
        call records are, how many, the data's sizes).

        kept (--keep): a fourth time, with the variables that the library keeps in the code
        (its scratch for long numbers, the sprites' lists: every ds with LX_V) filled with 255
        instead of 0. The bytes that differ are those variables, and their places go behind
        part 0, last of all: for each the part (1 byte), the offset in it and the length (2
        bytes each), then how many there are (1 byte). The kernel fills them with zeroes
        when it starts the program again from the code it kept, and nothing else of the
        code may ever be written: the code is then what a load from the file would make."""
        th = self.thunks(parts)
        out, images, dimg, drel0, dbss = [], [], None, None, 0
        self.places = []
        for k in range(len(parts)):
            text = self.source(k, parts, th)
            keep = "%s.part%d" % (listing, k) if listing else None
            n = len(parts)
            ca, da, ia, d0 = self.run(text, 0, DORG, keep, part=k, nparts=n)
            cb, db, _, _ = self.run(text, DELTA, DORG, part=k, nparts=n)
            cc, dc, _, _ = self.run(text, 0, DORG + DELTA, part=k, nparts=n)
            self.symbols.append(symbols(d0))
            what = "part %d" % k
            if kept:
                cv, dv, _, _ = self.run(text, 0, DORG, part=k, nparts=n, fill=255)
                if len(cv) != len(ca) or dv != da:
                    die("--keep: %s is laid out differently with its variables filled" % what)
                i = 0
                while i < len(ca):
                    if ca[i] == cv[i]:
                        i += 1
                        continue
                    j = i
                    while j < len(ca) and ca[j] != cv[j]:
                        if ca[j] != 0 or cv[j] != 255:
                            die("--keep: offset %d of %s is not a variable that starts as zero" % (j, what))
                        j += 1
                    for at in range(i, j, KEEP_LEN):    # (a long one in pieces)
                        self.places.append((k, at, min(KEEP_LEN, j - at)))
                    i = j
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
            more = sum(n for _, _, n in self.lasts(parts[k]))
            if more and k == 0:
                die("#pragma last: not in part 0, whose end is the data's first values")
            if more and len(ca) + more > PART_MAX:      # (a part that is too large by itself: several() tries again)
                die("part %d has %d bytes: %d too many for what is at its end" % (k, len(ca), len(ca) + more - PART_MAX))
            out.append([bytes(rebase(ca, drel, DORG)), more, rel, drel])
        where = {u: p for p, us in enumerate(parts) for u in us}
        for j, x in enumerate(th):              # every record from the part that knows the routine
            p = where[self.home[x]] if x in self.home else 0
            dimg[4 + 4 * j:8 + 4 * j] = images[p][4 + 4 * j:8 + 4 * j]
        code0 = out[0][0]
        out[0][0] = code0 + bytes(dimg)
        out[0][3] = out[0][3] + [len(code0) + r for r in drel0]
        if kept:
            if len(self.places) > KEEP_MAX:
                die("--keep: the code holds variables in %d places; %d is the most" % (len(self.places), KEEP_MAX))
            out[0][0] += b"".join(bytes([k]) + w(at) + w(n) for k, at, n in self.places) + bytes([len(self.places)])
        return out, len(code0) + 4, len(th) + len(parts), len(dimg), dbss


def pack(sizes, caps):
    parts, used = [[]], 0
    for i, s in enumerate(sizes):
        if parts[-1] and used + s > caps[min(len(parts) - 1, len(caps) - 1)]:
            parts.append([])
            used = 0
        parts[-1].append(i)
        used += s
    return parts


def begun(prog, names):
    """the units in parts, a new one at each of the named functions (in the order of the source)"""
    for n in names:
        if "_" + n not in prog.home:
            die("#pragma part names %s, which is no function of the program" % n)
    at = sorted({0, len(prog.units)} | {prog.home["_" + n] for n in names})
    return [list(range(a, b)) for a, b in zip(at, at[1:])]


def live(sec, incs):
    """-> the units, data and bss without the routines nothing calls (functions of a header
    that the program does not use, say): those reached from main, from the data (tables of
    virtual functions), from the routines every part has, and from the library and start-up
    code, which may name a routine of the program."""
    units, data, bss, each = sec
    home = {}
    for i, u in enumerate(units):
        for l in u:
            m = LABEL.match(l)
            if m:
                home[m.group(1)] = i
    roots = {"_main"} | words(data) | words(bss)
    for u in each:
        roots |= words(u)
    for f in ("crt0.asm", "libc.asm", "libx.asm"):
        for d in incs:
            p = os.path.join(d, f)
            if os.path.exists(p):
                roots |= words(open(p, encoding="latin1").read().split("\n")) & set(home)
                break
    keep, todo = set(), {home[x] for x in roots if x in home}
    while todo:
        i = todo.pop()
        keep.add(i)
        todo |= {home[x] for x in words(units[i]) if x in home} - keep
    return [u for i, u in enumerate(units) if i in keep], data, bss


def several(text, pages, incs, tmp, split, farstack, listing, keep=False):
    sec = sections(text)
    if not sec:
        die("the program is larger than %d bytes, and its source does not say how it "
            "can be divided (see the ;;unit lines in tools/mklx.py)" % PART_MAX)
    prog = Parts(*live(sec, incs), incs, tmp, farstack, sec[3])
    sizes, crt, lib, dsize = prog.measure()
    if split:
        caps = [split]
    else:                                   # every part may need all of the library
        room = PART_MAX - lib - 32
        caps = [room - crt - dsize - 4 * len(sizes)] + [room] * (MAXPARTS - 1)
    for attempt in range(12):
        parts = begun(prog, STARTS) if STARTS else pack(sizes, caps)
        if len(parts) > MAXPARTS:
            die("the program needs %d parts; %d is the most%s"
                % (len(parts), MAXPARTS, " (choose a larger --split)" if split else ""))
        prog.symbols = []
        out, far, nfar, dlen, dbss = prog.link(parts, listing, keep)
        over = [(k, len(p[0]) - PART_MAX) for k, p in enumerate(out) if len(p[0]) > PART_MAX]
        if not over:
            break
        if split:
            die("part %d is %d bytes too large: choose a smaller --split" % over[0])
        if STARTS:
            die("part %d is %d bytes too large: begin another earlier (#pragma part)" % over[0])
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
            "bss": 0, "symbols": prog.symbols}
    if keep:
        info["kept"] = prog.places
        info["code"] -= 5 * len(prog.places) + 1
    data, info["second"] = lx(pages, far, nfar, out, keep)
    return data, info


def build(src, pages=4, incs=(), split=0, farstack=64, listing=None, keep=False):
    """-> (the file, what there is to say about it). keep: a program that the kernel may start
    again from its code in memory; it is built in parts, however small (its data is then in its
    private memory, which every start makes anew)."""
    incs = [os.path.dirname(os.path.abspath(src))] + list(incs) + \
           [os.path.join(ROOT, "sdk", "lib"), os.path.join(ROOT, "sdk", "include")]
    src = os.path.abspath(src)
    with tempfile.TemporaryDirectory() as tmp:
        one = None if split or keep or LASTS else single(src, incs, tmp)
        if one is None:
            return several(open(src).read(), pages, incs, tmp, split, farstack, listing, keep)
    code, bss, relocs, syms = one
    info = {"parts": [len(code)], "data": 0, "far": 0, "relocs": len(relocs), "code": len(code), "bss": bss,
            "symbols": [syms]}
    return lx(pages, 0, 0, [(code, bss, relocs, [])])[0], info


def describe(out, data, info, pages):
    if len(info["parts"]) == 1 and not info["data"]:
        return "%s: %d bytes (code %d, zeroed %d, %d relocations, %d pages of memory)" \
               % (out, len(data), info["code"], info["bss"], info["relocs"], pages)
    second = info.get("second")
    kept = info.get("kept")
    return "%s: %d bytes%s in %d part%s (code %s, data %d, %d far call records, %d relocations, " \
           "%d pages of memory)%s" \
           % (out, len(data), " and %d in %s.1" % (len(second), os.path.basename(out)) if second else "",
              len(info["parts"]), "" if len(info["parts"]) == 1 else "s",
              " + ".join(str(n) for n in info["parts"]), info["data"], info["far"], info["relocs"], pages,
              "" if kept is None else "; kept in memory between starts (%d bytes of variables in the code, in %d places)"
              % (sum(n for _, _, n in kept), len(kept)))


def write(out, data, info):
    """The program file; and what does not fit in it, beside it."""
    open(out, "wb").write(data)
    if info.get("second"):
        open(out + ".1", "wb").write(info["second"])
    elif os.path.exists(out + ".1"):
        os.remove(out + ".1")               # (of an earlier, larger build)


def main():
    ap = argparse.ArgumentParser(description="assemble a LinCPC LX executable")
    ap.add_argument("source")
    ap.add_argument("-o", "--output")
    ap.add_argument("--pages", type=int, default=4)
    ap.add_argument("--split", type=int, default=0, help="start a new part every N bytes of routines")
    ap.add_argument("--far-stack", type=int, default=64, help="how deep calls between parts nest")
    ap.add_argument("--file-max", type=int, default=FILE_MAX,
                    help="bytes a file holds: what is more goes to a second file (for testing)")
    ap.add_argument("--keep", action="store_true",
                    help="the kernel may start it again from its code in memory (a RAM expansion)")
    ap.add_argument("-I", dest="incs", action="append", default=[])
    args = ap.parse_args()
    globals()["FILE_MAX"] = args.file_max
    out = args.output or os.path.splitext(args.source)[0]
    data, info = build(args.source, args.pages, args.incs, args.split, args.far_stack, keep=args.keep)
    write(out, data, info)
    print(describe(out, data, info, args.pages))


if __name__ == "__main__":
    main()
