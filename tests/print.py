#!/usr/bin/env python3
"""lpr and lpjob (sdk/print, plan item 233).

    python3 tests/print.py          (make test-print) on the PC, with the sanitizers; then in LinCPC, whose printer
                                    port ends in the emulator (tools/cpcemu576.sh)

What lpr writes is read back by a printer of the test's own: one that knows ESC/P, one that knows PCL 5, and
Ghostscript for the PDF. Each gives the page as rows of letters, those that came as dots too, and all three have to
give the same.
"""
import ctypes, os, random, re, shutil, struct, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
B = os.path.join(ROOT, "build", "print")
bad = 0
ENV = dict(os.environ, LP_GLYPHS=os.path.join(B, "glyphs"), HOME="/nowhere", ASAN_OPTIONS="detect_leaks=0")

d = open(ENV["LP_GLYPHS"], "rb").read()
N = struct.unpack_from("<H", d)[0]
SHAPE = {d[2 + 2 * N + 8 * i:10 + 2 * N + 8 * i]: chr(struct.unpack_from("<H", d, 2 + 2 * i)[0]) for i in reversed(range(N))}
OF = {chr(struct.unpack_from("<H", d, 2 + 2 * i)[0]): d[2 + 2 * N + 8 * i:10 + 2 * N + 8 * i] for i in range(N)}
SEVEN = {}                                      # (small letters on an Epson have seven dots across)
for g, c in SHAPE.items():
    SEVEN.setdefault(bytes(r & 0xFE for r in g), c)


def canon(s):                                   # letters that look alike in the packs' font are one here
    return "".join(SHAPE[OF[c]] if c in OF else c for c in s)


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what), flush=True)
    if not ok:
        bad += 1
        if show is not None:
            print("     ", str(show() if callable(show) else show)[:2500], flush=True)
    return ok


class Page:
    def __init__(self):
        self.text, self.dots = {}, set()        # (y, x) -> (letter, style); dots as (y, x)


def rows(cells, cell, line, top, left):         # {(y, x): letter} as lines of text, by their places
    out = {}
    for (y, x), c in cells.items():
        r, k = (y - top) / line, (x - left) / cell
        assert abs(r - round(r)) < .01 and abs(k - round(k)) < .05, ("not on its place", c, y, x, r, k)
        out.setdefault(round(r), {})[round(k)] = c
    return {r: "".join(l.get(i, " ") for i in range(max(l) + 1)).rstrip() for r, l in out.items() if "".join(l.values()).strip()}


def escp(b, small=False):
    """an Epson with seven wires: x in 1/720 inch, y in 1/216"""
    assert max(b) < 128, "a byte that the CPC's cable cannot carry"
    pages, p, x, y, i, st, wide = [], Page(), 0, 0, 0, set(), 1
    pitch = 72
    while i < len(b):
        c = b[i]
        i += 1
        if c == 27:
            k = chr(b[i])
            i += 1
            if k == "@": st, wide, pitch = set(), 1, 72
            elif k in "EF": (st.add if k == "E" else st.discard)("b")
            elif k in "45": (st.add if k == "4" else st.discard)("i")
            elif k == "-": (st.add if b[i] else st.discard)("u"); i += 1
            elif k == "W": wide = 2 if b[i] else 1; i += 1
            elif k == "C": length = b[i]; i += 1
            elif k == "J": y += b[i]; i += 1
            elif k == "L":
                n = b[i] + 256 * b[i + 1]
                i += 2
                for q in b[i:i + n]:
                    p.dots |= {(y + 3 * w, x) for w in range(1, 8) if q >> (7 - w) & 1}
                    x += 6
                i += n
            else:
                raise AssertionError("ESC " + k)
        elif c == 13: x = 0
        elif c == 12:
            pages.append(p)
            p, x, y = Page(), 0, 0
        elif c == 15: pitch = 42
        elif c >= 32:
            if c > 32 or "u" in st:
                p.text[y, x] = (chr(c), "".join(sorted(st)) + ("W" if wide == 2 else ""))
            x += pitch * wide
        else:
            raise AssertionError("byte %d" % c)
    assert not p.text and not p.dots and length == 70
    out = []
    for p in pages:
        cells, big = {k: v[0] for k, v in p.text.items()}, {y for (y, x), v in p.text.items() if "W" in v[1]}
        p.style = {k: v[1] for k, v in p.text.items()}
        left = set(p.dots)
        for y in sorted({y for y, x in p.dots}):        # the letters among the dots: their first row is a line's
            pass
        w = 7 if small else 12
        for y in range(3, 70 * 36, 36):
            for wide in (1, 2):
                for k in range(0, 5760 // pitchof(small, wide)):
                    x = k * pitchof(small, wide)
                    if not any((y + 3 * r, x + 6 * c) in left for r in range(8) for c in range(w * wide)):
                        continue
                    col = {c * 8 // (w * wide): c for c in range(w * wide)}
                    g = bytes(sum(((y + 3 * r, x + 6 * c) in left) << (7 - q) for q, c in col.items()) for r in range(8))
                    shape = SEVEN if w * wide == 7 else SHAPE
                    if g in shape:
                        cells[y, x] = shape[g]
                        left -= {(y + 3 * r, x + 6 * c) for r in range(8) for c in range(w * wide)}
        p.left = left
        p.rows = {}
        for y in {y for y, x in cells}:
            wide = 2 if any(cells[k] != " " and "W" in p.style.get(k, "") for k in cells if k[0] == y) else 1
            p.rows.update({(y - 3) // 36 if y % 36 == 3 else y // 36: v for v in rows({k: c for k, c in cells.items() if k[0] == y}, pitchof(small, wide), 36, y, 0).values()})
        out.append(p)
    return out


def pitchof(small, wide): return (42 if small else 72) * wide


def pcl(b):
    """a LaserJet: x and y in 1/300 inch"""
    pages, i, x, y, res, r, st, pitch = [], 0, 0, 0, 75, None, {}, 12
    p = Page()
    while i < len(b):
        c = b[i]
        i += 1
        if c == 27 and chr(b[i]) == "E":
            i += 1
        elif c == 27:
            m = re.match(rb"([&*()])([a-z]?)((?:[-+]?[\d.]*[a-z])*[-+]?[\d.]*[A-Z@])", b[i:i + 60])
            assert m, b[i:i + 40]
            i += m.end()
            head = (m[1] + m[2]).decode()
            for v, k in re.findall(r"([-+]?[\d.]*)([a-zA-Z@])", m[3].decode()):
                k = head + k.upper()
                n = float(v or 0)
                if k == "*pX": x = n
                elif k == "*pY": y = n
                elif k == "*tR": res = n
                elif k == "*rA": r = (y, x)
                elif k == "*rB": r = None
                elif k == "*bW":
                    n = int(n)
                    row = b[i:i + n]
                    i += n
                    y0, x0 = r
                    p.dots.add((y0, x0, res, row))
                    r = (y0 + 300 / res, x0)
                elif k == "(sH": pitch = n
                elif k in ("(sB", "(sS"): st[k] = n
                elif k in ("&dD", "&d@"): st["u"] = k == "&dD"
                elif k in ("&lA", "&lO", "&lE", "(U", "(sP", "(sV", "(sT"): pass
                else: raise AssertionError(k)
        elif c == 12:
            pages.append(p)
            p = Page()
        elif c >= 32:
            if c > 32:
                p.text[y, x] = (bytes([c]).decode("cp1252"), ("b" if st.get("(sB") else "") + ("i" if st.get("(sS") else "") + ("u" if st.get("u") else "") + ("W" if pitch == 8 else ""))
            x += 300 / pitch
        else:
            raise AssertionError("byte %d" % c)
    assert not p.text and not p.dots
    for p in pages:
        cells, by = {k: v[0] for k, v in p.text.items()}, {}
        p.style = {k: v[1] for k, v in p.text.items()}
        for y, x, res, row in p.dots:
            if len(row) == 80:                  # (a picture's)
                continue
            by.setdefault((x, res), {})[y] = row
        p.rows = {}
        for (x, res), g in by.items():
            for y in [y for y in g if y - 300 / res not in g]:
                run = [g.get(y + k * 300 / res, b"") for k in range(8)]
                for k in range(len(run[0])):
                    s = bytes(q[k] for q in run)
                    cells[y + {100: 21, 150: 14, 75: 28}[res], x + k * {100: 25, 150: 15, 75: 37.5}[res]] = SHAPE.get(s, "\0")
        for y in {y for y, x in cells}:
            one = {k: c for k, c in cells.items() if k[0] == y}
            big = (y - 220) % 50 == 30
            cell = 37.5 if big else 15 if any((x - 169) % 25 for _, x in one) else 25
            p.rows[(y - 220) // 50] = next(iter(rows(one, cell, 50, y, 169).values()), "")
    return pages


def ghost(path, work):
    """the PDF's text by Ghostscript, a page a list of lines, empty ones and the indent left out"""
    r = subprocess.run(["gs", "-q", "-dNOPAUSE", "-dBATCH", "-sDEVICE=txtwrite", "-sOutputFile=" + work + "/gs%d.txt", path], capture_output=True, text=True)
    assert r.returncode == 0 and not r.stdout.strip() and not r.stderr.strip(), r.stdout + r.stderr
    out, k = [], 1
    while os.path.exists(work + "/gs%d.txt" % k):
        out.append([l.strip() for l in open(work + "/gs%d.txt" % k, encoding="utf-8").read().split("\n") if l.strip()])
        os.unlink(work + "/gs%d.txt" % k)
        k += 1
    return out


def lines(p): return [re.sub(" +", " ", canon(p.rows[r])).strip() for r in sorted(p.rows) if p.rows[r].strip()]
def squeeze(l): return [re.sub(" +", " ", x) for x in l]


MARKDOWN = """# LinCPC and Ελληνικά
Some **bold words**, some *slanted* ones, `code_x`, and a [link](http://x.y). A longer paragraph follows here, so that the line has to break between two of its words, and then once more when even that has not been enough.
## Δεύτερος τίτλος
Καλημέρα κόσμε: ά έ ή ί ό ύ ώ, και **έντονα** γράμματα. Zażółć gęślą jaźń. Ça va, déjà vu.
- one item
- another item that is long enough to go on to a second line, where it has to stand under its own beginning
1. first
2. second (with \\* and \\\\ backslash) snake_case 2 * 3
> a quote

---
```
int main() { return 0; }   // *code*
```
"""


def build(work):
    exe = os.path.join(work, "lpr")
    r = subprocess.run(["g++", "-std=c++11", "-funsigned-char", "-Wall", "-Wno-unused-function", "-Wno-write-strings", "-g", "-fsanitize=address,undefined",
                        "-fno-sanitize-recover=undefined", "-o", exe, os.path.join(ROOT, "sdk/print/lpr.cpp")], capture_output=True, text=True)
    check("lpr builds cleanly with g++", r.returncode == 0 and not r.stderr, r.stderr[:3000])
    return exe


def on_pc(work):
    exe = build(work)

    def lpr(kind, *a, name="t", inp=None):
        out = os.path.join(work, name + (".pdf" if kind == "pdf" else ".prn"))
        r = subprocess.run([exe, "-t", kind, "-o", out] + list(a), cwd=work, env=ENV, capture_output=True, input=inp)
        assert b"anitizer" not in r.stderr and b"runtime error" not in r.stderr, r.stderr.decode()[:3000]
        return r, open(out, "rb").read() if os.path.exists(out) else b""

    def three(what, *a, small=False):
        e, c = escp(lpr("epson", *a)[1], small), pcl(lpr("pcl", *a)[1])
        lpr("pdf", *a)
        g = ghost(work + "/t.pdf", work)
        return e, c, g

    open(work + "/t.md", "w", encoding="utf-8").write(MARKDOWN)
    # (the headline's room differs from printer to printer; it is short enough for all)
    e, c, g = three("markdown", "t.md")
    want = ["LinCPC and Ελληνικά", "Some bold words, some slanted ones, code_x, and a link. A longer paragraph", "follows here, so that the line has to break between two of its words, and then",
            "once more when even that has not been enough.", "Δεύτερος τίτλος", "Καλημέρα κόσμε: ά έ ή ί ό ύ ώ, και έντονα γράμματα. Zażółć gęślą jaźń. Ça va,", "déjà vu.", "• one item",
            "• another item that is long enough to go on to a second line, where it has to", "stand under its own beginning", "1. first", "2. second (with * and \\ backslash) snake_case 2 * 3", "| a quote", "-" * 80,
            "int main() { return 0; } // *code*"]
    look = [canon(l) for l in want]
    check("Markdown, ESC/P", lines(e[0]) == look and len(e) == 1 and not e[0].left, lambda: "\n".join(lines(e[0])))
    check("Markdown, PCL", lines(c[0]) == look and len(c) == 1, lambda: "\n".join(lines(c[0])))
    check("Markdown, PDF", squeeze(g[0]) == want and len(g) == 1, lambda: "\n".join(g[0]))
    for n, p in (("ESC/P", e[0]), ("PCL", c[0])):
        by = {}
        for k in sorted(p.text):
            by.setdefault(p.style[k], []).append(p.text[k][0])
        by = {k: "".join(v) for k, v in by.items()}
        check("its bold, slanted, underlined and large letters, " + n, by.get("b") == "boldwords" and by.get("i") == "slantedaquote" and by.get("u", "").replace(" ", "") == "link"
              and by.get("bW") == "LinCPCand", by)

    rnd = random.Random(5)
    text = "".join("line %d\t%s\n" % (i, "".join(rnd.choice("abc XYZ(){}\\~αβγΔΩώéñž€") for _ in range(rnd.randrange(0, 170)))) for i in range(150))
    text += "\f" + "after the form feed\n" + "x" * 80 + "\n" + "\n" * 70 + "end"
    open(work + "/t.txt", "w", encoding="utf-8").write(text)

    def model(cols, per):                               # the pages as they have to be
        pages, page = [], []
        for part_no, part in enumerate(text.split("\f")):
            if part_no and page:
                pages.append(page)
                page = []
            for l in (part[:-1] if part.endswith("\n") else part).split("\n"):
                l = l.expandtabs(8)
                for k in range(0, max(len(l), 1), cols):
                    if len(page) == per:
                        pages.append(page)
                        page = []
                    page.append(l[k:k + cols].rstrip())
        return pages + [page]
    for small in (0, 1):
        a = ["-c"] * small + ["t.txt"]
        want = model(132 if small else 80, 62)
        e, c, g = three("text", *a, small=bool(small))
        for n, p in (("ESC/P", e), ("PCL", c)):
            got = [[q.rows.get(r, "") if small and n == "ESC/P" else canon(q.rows.get(r, "")) for r in range(62)] for q in p]
            ref = [[canon(l) for l in q] + [""] * (62 - len(q)) for q in want]
            if small and n == "ESC/P":          # (seven dots: some more look alike)
                ref = [["".join(SEVEN[bytes(r & 0xFE for r in OF[c])] if c in OF else c for c in l) for l in q] for q in ref]
            check("150 lines and more%s, %s: every letter on its place" % (", 132 on a line" * small, n), got == ref, lambda: [(x, y) for u, v in zip(got, ref) for x, y in zip(u, v) if x != y][:3] or (len(got), len(ref)))
        ref = [squeeze(l.strip() for l in q if l.strip()) for q in want]
        got = [squeeze(q) for q in g]
        check("the same as PDF", got == [q for q in ref] , lambda: [(x, y) for u, v in zip(got, ref) for x, y in zip(u, v) if x != y][:3] or (len(got), len(ref)))
    r, b = lpr("epson", "-p", "-T", "My title", "t.txt")
    e = escp(b)
    check("-p: the title and the number under each page", all(q.rows.get(61) == "My title" + " " * (72 - len(str(k + 1))) + str(k + 1) for k, q in enumerate(e)) and len(e) > 3 and not any(60 in q.rows for q in e), lambda: [q.rows.get(61) for q in e])
    r, b = lpr("text", "t.md")
    check("a printer for text alone gets letters alone", b.endswith(b"\f") and max(b) < 127 and b.startswith(b"LinCPC and ????????\r\n") and b.count(b"\r\n") == 16, b)
    a, b = lpr("epson", "-", inp=MARKDOWN.encode())[1], lpr("epson", "-m", "-", inp=MARKDOWN.encode())[1]
    check("-m, and what comes in", b == lpr("epson", "t.md")[1] and a != b)
    lpr("pdf", "t.md", "t.txt", "t.md")
    check("three files: each begins a page", [g[0][:10] for g in ghost(work + "/t.pdf", work) if g[0].startswith("LinCPC")] == ["LinCPC and"] * 2)
    r, b = lpr("epson", "none", "t.md")
    check("a file that is not there is said, the others are printed", r.returncode == 1 and b"none: No such file" in r.stderr and b == lpr("epson", "t.md")[1], r)
    r, b = lpr("epson", "none")
    check("nothing to print: no file is left", r.returncode == 1 and b == b"" and not os.path.exists(work + "/t.prn") or b, r)
    r = [subprocess.run([exe] + a.split(), env=ENV, capture_output=True) for a in ("-z", "-n 0 x", "-t fax x", "-o")]
    check("what it does not know", [x.returncode for x in r] == [2] * 4 and b"epson, pcl, pdf or text" in r[2].stderr, r)
    cells = "A1\tFruit\nB1\tWeight\nC1\t'12\nA2\tΜήλα\nB2\t12.5\nC2\t=B2*2\t25\nA4\tx\nB4\t=1/0\t#DIV/0!\n@\t1\tA1:B2\t0\t0\t9\t9\n"
    open(work + "/s.cel", "w", encoding="utf-8").write(cells)
    p, = escp(lpr("epson", "s.cel")[1])
    check("a sheet's cells as a table", [canon(p.rows.get(k, "")) for k in range(4)] == [canon(l) for l in ("Fruit  Weight   12", "Μήλα      12.5  25", "", "x      #DIV/0!")] and max(p.rows) == 3, p.rows)
    cells = "".join("%s%d\t%s\n" % (chr(65 + c), r, "%s%d" % (chr(97 + c), r) * 5) for r in range(1, 71) for c in range(26))
    open(work + "/s.cel", "w").write(cells)
    e = escp(lpr("epson", "s.cel")[1], True)
    want = [" ".join("%s%d" % (chr(97 + c), r) * 5 for c in cs) for cs in (range(0, 7), range(7, 14), range(14, 21), range(21, 26)) for r in range(1, 71)]
    check("a wide one: small letters, and what does not fit behind it", [re.sub(" +", " ", q.rows[k]) for q in e for k in sorted(q.rows)] == want and len(e) == 8, lambda: (len(e), [q.rows.get(0) for q in e]))
    raw = bytes(range(256)) * 9
    open(work + "/raw", "wb").write(raw)
    check("-r: as it is", lpr("epson", "-r", "raw")[1] == raw)
    pictures(work, lpr)
    return lpr


inks = [26, 0, 6, 11, 2, 18, 24, 13, 1, 3, 9, 12, 15, 20, 23, 25]
lum = lambda k: (k % 3 * 11 + k // 3 % 3 * 30 + k // 9 * 59) / 200


def a_screen(mode):                     # 16 by 8 fields, each of a pen
    m = bytearray(16384)
    n, npen = [160, 320, 640][mode], [16, 4, 2][mode]
    pen = lambda x, y: (x * 16 // n + y // 25) % npen
    for y in range(200):
        for i in range(80):
            v, per = 0, n // 80
            for q in range(per):
                p = pen(i * per + q, y)
                if mode == 2: v |= p << (7 - q)
                elif mode == 1: v |= (p & 1) << (7 - q) | (p >> 1) << (3 - q)
                else: v |= ((p & 1) << 7 | (p >> 1 & 1) << 3 | (p >> 2 & 1) << 5 | (p >> 3 & 1) << 1) >> q
            m[(y & 7) * 2048 + (y >> 3) * 80 + i] = v
    m[2000:2020] = bytes([mode] + inks) + b"LCP"
    return bytes(m)


def not_as_dark(p, npen):               # a page of the matrix printer's: the fields that are not as dark as their inks
    dark = lambda x, y: sum((72 + 3 + 3 * r, 720 + 6 * c) in p.dots for r in range(y * 36 + 8, y * 36 + 28) for c in range(x * 40 + 8, x * 40 + 32)) / (20 * 24)
    return [(x, y, dark(x, y), 1 - lum(inks[(x + y) % npen])) for x in range(16) for y in range(8) if abs(dark(x, y) - 1 + lum(inks[(x + y) % npen])) > .07]


def pictures(work, lpr):
    from PIL import Image
    for mode in (0, 1, 2):
        npen = [16, 4, 2][mode]
        open(work + "/p%d.scr" % mode, "wb").write(a_screen(mode))
        r, _ = lpr("pdf", "p%d.scr" % mode)
        subprocess.run(["gs", "-q", "-dNOPAUSE", "-dBATCH", "-sDEVICE=png16m", "-r144", "-sOutputFile=" + work + "/p.png", work + "/t.pdf"], check=True, capture_output=True)
        im = Image.open(work + "/p.png").convert("RGB")
        lev = lambda k: (k // 3 % 3 * 127.5, k // 9 * 127.5, k % 3 * 127.5)
        off = lambda x, y: im.getpixel((int(2 * (57.5 + 480 * (x + .5) / 16)), int(2 * (842 - (392 + 360 - 360 * (y + .5) / 8)))))
        wrong = [(x, y) for x in range(16) for y in range(8) if any(abs(a - b) > 3 for a, b in zip(off(x, y), lev(inks[(x + y) % npen])))]
        check("a screen of Mode %d as PDF: its colours, where they belong" % mode, r.returncode == 0 and not wrong, wrong)
        p, = pcl(lpr("pcl", "p%d.scr" % mode)[1])
        rows_ = [q[3] for q in sorted(p.dots)]
        black = lambda x, y: sum(rows_[r][c] >> b & 1 for r in range(y * 60 + 12, y * 60 + 48) for c in range(x * 5 + 1, x * 5 + 4) for b in range(8)) / (36 * 24)
        wrong = [(x, y, black(x, y), 1 - lum(inks[(x + y) % npen])) for x in range(16) for y in range(8) if abs(black(x, y) - 1 + lum(inks[(x + y) % npen])) > .07]
        check("as PCL: as dark as they are", len(rows_) == 480 and not wrong, wrong[:5])
        p, = escp(lpr("epson", "p%d.scr" % mode)[1])
        ys, xs = sorted({y for y, x in p.dots}), sorted({x for y, x in p.dots})
        wrong = not_as_dark(p, npen)
        check("as ESC/P: as dark as they are", not wrong, wrong[:5])
    open(work + "/no.scr", "wb").write(b"no")
    r, b = lpr("pdf", "no.scr")
    check("no screen of the CPC's", r.returncode == 1 and b"no screen" in r.stderr and not b, r)


SCRIPT = """cd /tmp
lpr t.md; sleep 3
echo == epson
lpr -t pdf -o /tmp/o.pdf p1.scr t.md
echo pdf=$?
cp /tmp/o.pdf /media/fd0/o.pdf
lpr -t pcl -o /tmp/o.pcl t.md; cp /tmp/o.pcl /media/fd0/o.pcl
echo == files
cat t.md | lpr -m -w
echo pipe=$?
echo == pipe
"""


def in_lincpc(work, lpr):
    import cpctest
    import cc
    from mcp import disc_file
    q = dict(check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    disc = lambda n: os.path.join(work, n)
    shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), disc("lincpc.dsk"))
    subprocess.run(["iDSK", disc("data.dsk"), "-n"], **q)
    open(disc("t.sh"), "w").write(SCRIPT)
    for src, n in ((B + "/LPR", "LPR"), (B + "/LPJOB", "LPJOB"), (B + "/glyphs", "GLYPHS"), (disc("t.md"), "T.MD"), (disc("t.sh"), "T.SH"), (disc("p1.scr"), "P1.SCR")):
        os.makedirs(disc("disc"), exist_ok=True)
        b = open(src, "rb").read()
        open(disc("disc/" + n), "wb").write(b + (b"\x1a" * (-len(b) % 128) if n[0] == "T" else b""))
        subprocess.run(["iDSK", disc("data.dsk"), "-i", disc("disc/" + n), "-t", "2"], **q)
    s = cc.login(disc("lincpc.dsk"))
    cc.swap(s, disc("data.dsk"))
    lib, h = sys.modules[type(s.cpc).__module__]._lib, s.cpc._h
    lib.cpcemu_printed.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_int]
    lib.cpcemu_busy.argtypes = [ctypes.c_void_p, ctypes.c_int]

    def printed():
        b = ctypes.create_string_buffer(1 << 20)
        n = lib.cpcemu_printed(h, b, 1 << 20)
        return b.raw[:n]
    printed()
    for l in ("cd /media/fd0; cp lpr /usr/bin/lpr; cp lpjob /usr/bin/lpjob", "chmod 755 /usr/bin/lpr; chmod 755 /usr/bin/lpjob",
              "mkdir /usr/share; mkdir /usr/share/lp; cp glyphs /usr/share/lp/glyphs", "cp t.md /tmp/t.md; cp t.sh /tmp/t.sh; cp p1.scr /tmp/p1.scr"):
        s.line(l + "; echo = $?", 20)
        s.wait_for("= 0\n", 6000)
        s.line("clear", 20)
    s.line("sh /tmp/t.sh", 50)
    want = lpr("epson", "t.md")[1]
    s.wait_for("== epson", 9000)
    got = printed()
    check("LinCPC: Markdown to the printer port, as on the PC", got == want, lambda: (len(got), len(want), s.text()[-600:]))
    s.wait_for("== files", 20000)
    f = lambda n: disc_file(s.cpc, n)
    want = lpr("pdf", "p1.scr", "t.md")[1]
    check("LinCPC: a picture and a text into a PDF, as on the PC", f("O.PDF")[:len(want)] == want and "pdf=0" in s.text(), lambda: (len(f("O.PDF")), len(want), s.text()[-600:]))
    want = lpr("pcl", "t.md")[1]
    check("LinCPC: PCL, as on the PC", f("O.PCL")[:len(want)] == want, lambda: (len(f("O.PCL")), len(want)))
    s.wait_for("== pipe", 9000)
    want = lpr("epson", "t.md")[1]
    got = printed()
    check("LinCPC: -w, from a pipe", got == want and "pipe=0" in s.text(), lambda: (len(got), len(want), s.text()[-600:]))
    # the queue: a printer that is off, three jobs, one of them taken away
    s.line("clear", 50)
    lib.cpcemu_busy(h, 1)
    s.line("cd /tmp; echo one > 1; echo two > 2; echo three > 3; echo == made", 50)
    s.wait_for("== made\n", 1000)
    s.line("clear", 50)
    s.line("lpr 1; lpr -n 3 2; lpr 3; sleep 4; lpr -q; echo == q", 600)
    s.wait_for("== q\n", 3000)
    t = s.text()
    jobs = re.findall(r"^(\d+) +(not ready|waits|printing) +1K +port +(\d)", t, re.M)
    check("LinCPC: lpr -q: the printer is off, two wait", [(a, b) for _, a, b in sorted(jobs, key=lambda j: j[2])] == [("not ready", "1"), ("waits", "2"), ("waits", "3")] and not printed(), t)
    if len(jobs) == 3:
        by = {b: n for n, _, b in jobs}
        s.line("clear; lpr -k %s; lpr -k 9999; echo rc=$?" % by["1"], 100)
        s.wait_for("rc=1", 1000)
        check("LinCPC: lpr -k", "9999: there is no such job" in s.text() and "rc=1" in s.text(), s.text())
        lib.cpcemu_busy(h, 0)
        s.frames(1200)
        b = printed()
        t = [[p.rows[0] for p in escp(x + b"\f") if p.rows] for x in b.split(b"\f")[:-1]] if b else []
        t = [x[0] for x in t if x]
        check("LinCPC: the printer is on: the others come, one three times", sorted(t) == ["three", "two", "two", "two"] and t.index("three") in (0, 3), (t, b[:300]))
        s.line("clear; lpr -q; ls -a /tmp", 300)
        check("LinCPC: the queue is empty, and nothing is left of it", "nothing waits" in s.text() and ".lp" not in s.text() and ".ll" not in s.text(), s.text())
    # a printer that takes 50 bytes at a time, and is busy between them
    lib.cpcemu_busy(h, 50)
    s.line("clear; lpr t.md", 100)
    got = b""
    for _ in range(600):
        s.frames(5)
        b = printed()
        got += b
        if got.endswith(b"\x1b@") and len(got) > 10:
            break
    check("LinCPC: a slow printer loses nothing", got == want, (len(got), len(want)))
    lib.cpcemu_busy(h, 0)


def over_the_net(work, lpr):
    """in 1984, whose M4 Board reaches this PC: a printer that listens here"""
    import socket, threading
    from rig1984 import Rig, address, emulator
    jobs, srv = [], socket.create_server(("0.0.0.0", 9100))

    def listen():
        while True:
            try:
                c, _ = srv.accept()
            except OSError:
                return
            b = b""
            while True:
                k = c.recv(4096)
                if not k:
                    break
                b += k
            jobs.append(b)
            c.close()
    threading.Thread(target=listen, daemon=True).start()
    me = address()
    sh = """cp /mnt/LPR /usr/bin/lpr
cp /mnt/LPJOB /usr/bin/lpjob
chmod 755 /usr/bin/lpr
chmod 755 /usr/bin/lpjob
mkdir /usr/share
mkdir /usr/share/lp
cp /mnt/GLYPHS /usr/share/lp/glyphs
cp /mnt/T.MD /tmp/t.md
cd /tmp
echo printer %s >/root/.lprc
echo type pcl >>/root/.lprc
lpr -n 2 t.md
lpr -P %s:9101 t.md
lpr -w -t pdf /mnt/P1.SCR t.md
sleep 8
lpr -q >/mnt/Q.TXT
lpr -t pdf -o /mnt/OUT.PDF /mnt/P1.SCR t.md
echo > /mnt/DONE.TXT
""" % (me, me)
    with Rig(emulator("print"), "print", "mount /mnt\nsh /mnt/T.SH\n") as r:
        r.put("T.SH", sh)
        for n, f in (("LPR", B + "/LPR"), ("LPJOB", B + "/LPJOB"), ("GLYPHS", B + "/glyphs"), ("T.MD", work + "/t.md"), ("P1.SCR", work + "/p1.scr")):
            r.put(n, open(f, "rb").read())
        r.boot()
        check("1984: the script ran to its end", r.wait("DONE", 400))
        a, b = lpr("pcl", "t.md")[1], lpr("pdf", "p1.scr", "t.md")[1]
        check("1984: over the network, two copies of the one and one of the other, to the byte", sorted(jobs) == sorted([a, a, b]), lambda: ([len(j) for j in jobs], len(a), len(b)))
        q = r.read("Q")
        check("1984: the printer that is not there is waited for", len(re.findall("no answer", q)) == 1 and q.count("\n") == 2, q)
        p = r.path("OUT.PDF")
        check("1984: a PDF on the SD card", os.path.exists(p) and open(p, "rb").read() == b)
    srv.close()


def main():
    work = tempfile.mkdtemp(prefix="print")
    lpr = on_pc(work)
    if os.environ.get("CPCEMU_DIR"):
        in_lincpc(work, lpr)
    if os.environ.get("EMU1984"):
        over_the_net(work, lpr)
    if not bad:
        shutil.rmtree(work)
    print("print: %s" % ("all ok" if not bad else "%d FAILED (%s)" % (bad, work)))
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
