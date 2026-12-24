#!/usr/bin/env python3
"""Test slides and Slides (sdk/desk/slides.cpp, present.cpp; plan item 204).

    python3 tests/slides.py [SHOTS]     (or: make test-slides; the 1MB emulator)

tests/slides/talk.md is presented on the console: what is on the screen is read back from the
screen's memory with the desktop's fonts, place, letter and pen, and compared with what must be there;
the pictures (made here, one of each mode) are compared byte for byte, the one beside text with the same
picture halved here. Then the keys: items one at a time, back, a number, black, the end. In the desktop the
window Slides: its list, the colours it writes into the file, a new file, a presentation from the slide that is
chosen and the desktop as it was afterwards.
"""
import math, os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import deskrig
from paint import Pic
BUILD = os.path.join(ROOT, "build", "slides")
bad = 0


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        bad += 1
        if show is not None:
            print(show() if callable(show) else show)
    return ok


def table(name):
    t = open(os.path.join(ROOT, "build", "desk", name + ".h")).read()
    v = [int(x) for x in re.findall(r"\d+", t[t.index("{") + 1:t.index("}")])]
    return [bytes(v[k:k + 8]) for k in range(0, len(v), 8)]


GREEK = [chr(c) for c in list(range(0x391, 0x3AA)) + list(range(0x3B1, 0x3CA))] + list("άέήίόύώ")
CHARS = [chr(c) for c in range(32, 127)] + GREEK


# ---------------------------------------------------------------- pictures
def screen(mode, f):                    # the 16K of a picture whose pixel x, y has pen f(x, y)
    w, m = (160, 320, 640)[mode], bytearray(16384)
    for y in range(200):
        at, row = (y & 7) * 2048 + (y >> 3) * 80, [f(x, y) for x in range(w)]
        for i in range(80):
            b = 0
            for k in range(2 << mode):
                p = row[i * (2 << mode) + k]
                if mode == 2:
                    b |= (p & 1) << 7 - k
                elif mode == 1:
                    b |= (p & 1) << 7 - k | (p >> 1 & 1) << 3 - k
                else:
                    b |= (p & 1) << 7 - k | (p >> 1 & 1) << 3 - k | (p >> 2 & 1) << 5 - k | (p >> 3 & 1) << 1 - k
            m[at + i] = b
    return m


def pictures():
    os.makedirs(BUILD, exist_ok=True)
    out = {}
    for name, mode, inks, f in (
            ("one", 1, [0, 26, 6, 18], lambda x, y: 0 if x < 4 or x > 315 or y < 4 or y > 195 else 1 + int(math.hypot(x - 160, y - 100) / 17) % 3),
            ("zero", 0, [0, 1, 2, 3, 6, 9, 12, 13, 15, 16, 18, 20, 21, 24, 25, 26], lambda x, y: (x // 10 + y // 25) % 16),
            ("two", 2, [1, 24], lambda x, y: int((x - 320) * (y - 100) / 900) & 1)):
        m = screen(mode, f)
        m[2000:2020] = bytes([mode]) + bytes((inks + [0] * 16)[:16]) + b"LCP"
        open(os.path.join(BUILD, name + ".scr"), "wb").write(m)
        out[name] = (mode, inks, m)
    return out


# ---------------------------------------------------------------- the screen, read back
class Glass:
    def __init__(self, s):
        self.s = s
        self.f8 = {b: c for c, b in zip(CHARS[::-1], table("font8")[::-1])}     # (A for the Greek one, too)
        self.f4 = {bytes(v & 15 for v in b): c for c, b in zip(CHARS[::-1], table("font4")[::-1])}
        # what is no letter: the squares of lists, the bars of quotations and code
        self.f8.update({bytes([0, 0] + [255] * 5 + [0]): "*", bytes([0, 0] + [240] * 3 + [0] * 3): "o", bytes([15] * 8): "|"})

        self.as_read = {c: self.f8[b] for c, b in zip(CHARS, table("font8"))}

    def read(self, text):               # that text as it is read back: the first of the letters that look the same
        return "".join(self.as_read[c] for c in text)

    def pens(self):
        self.mode, ram = self.s.cpc.mode, self.s.screen_ram()
        lines = b"".join(ram[(y & 7) * 2048 + (y >> 3) * 80:][:80] for y in range(200))
        return Pic.pens(self.mode, lines)

    def rows(self, paper=0):
        """[(line, column, text, pens)]: every row of text, small or large (a large one's text in <>)"""
        p, out, y = self.pens(), [], 0
        cell = {0: 4, 1: 8, 2: 16}[self.mode]
        while y <= 192:
            small = self.scan(p, y, cell, 1, paper)
            large = y <= 184 and (self.scan(p, y, cell * 2, 2, paper) or self.scan(p, y, cell * 2, 2, paper, 1))
            if small:
                out.append((y,) + small)
                y += 8
            elif large:
                out.append((y, large[0], "<" + large[1] + ">", large[2]))
                y += 16
            else:
                y += 1
        return out

    def scan(self, p, y, cell, tall, paper, odd=0):     # (odd: large letters that begin at an odd column)
        """the letters whose top is line y; None if what is there is not all letters"""
        n = len(p[0]) // cell
        band = [p[y + r * tall][odd * cell // 2:] + [paper] * (odd * cell // 2) for r in range(8)]
        if tall == 2 and any(p[y + 2 * r] != p[y + 2 * r + 1] for r in range(8)):
            return None
        if not any(v != paper for r in band for v in r):
            return None
        text, pens = "", ""
        bits = 4 if self.mode == 0 and tall == 1 else 8
        w = cell // bits
        for c in range(n):
            box = [r[c * cell:(c + 1) * cell] for r in band]
            ink = {v for r in box for v in r} - {paper}
            if not ink:
                text, pens = text + " ", pens + " "
                continue
            if len(ink) > 1:
                return None
            g = bytes(sum((r[k * w] != paper) << (bits - 1 - k) for k in range(bits)) for r in box)
            t = (self.f4 if bits == 4 else self.f8).get(g)
            if t is None and self.mode == 2:    # (bold there: a pixel thicker)
                t = next((ch for b, ch in self.f8.items() if bytes(v | v >> 1 for v in b) == g), None)
            if t is None or any(r[k * w] != r[k * w + j] for r in box for k in range(bits) for j in range(w)):
                return None
            text, pens = text + t, pens + str(ink.pop())
        x = len(text) - len(text.lstrip())
        return x * tall + odd, text.strip(), pens.strip()


def console(rig, pics):
    s = rig.s
    g = Glass(s)
    page = lambda: [(y, x, t) for y, x, t, _ in g.rows()]
    key = lambda k, n=150: (s.type(k), s.frames(n))
    s.line("slides", settle=60)
    check("without a file: how it is called", "usage: slides [-n slide] file.md" in s.text(), s.text)
    s.line("clear; slides /etc/nothing.md", settle=60)
    check("no such file: it says so", "slides: cannot read /etc/nothing.md" in s.text(), s.text)
    s.line("cd /root; slides talk.md", settle=0)
    rig.wait(lambda: s.cpc.mode == 1, 60)
    s.frames(100)
    check("the first slide: in the middle, a title of two rows, Greek with its accents", [r[1:] for r in page()] == [
        (3, "<" + g.read("LinCPC σε ένα CPC") + ">"), (16, "<6128>"), (5, g.read("Ενα μικρό σύστημα, με παράθυρα")),
        (13, g.read("Κάπου, κάποτε"))]
          and abs(page()[0][0] - (199 - page()[-1][0] - 8)) < 12, page)
    rig.shot("1")
    key(" ")
    want = [(0, "<What it is>"), (1, "* A kernel for the Z80, with processes"), (3, "and pipes"), (1, "* Windows in three modes, each desktop"),
            (3, "its own"), (3, "o up to 80 columns"), (3, "o or 16 colours"), (1, "* Programs in C++ and C#"), (1, "1. Turn it on"),
            (1, "2. Log in"), (1, "10. And so on, for a line that is long"), (5, "enough to be wrapped to a second"), (5, "one"), (39, "2")]
    got = g.rows()
    check("lists, one inside the other, numbers, rows wrapped at their words", [r[1:3] for r in got] == want, lambda: got)
    row = next((r for r in got if "three modes" in r[2]), None)
    check("**bold** in the titles' pen, `code` in the second", row and row[3] == "2 1111111 11 22222 222221 1111 1111111"
          and next(r for r in got if "C++" in r[2])[3] == "2 11111111 11 111 111 33", lambda: got)
    rig.shot("2")
    key(" ")
    a = [t for _, _, t, _ in g.rows()]
    key(" ")
    b = [t for _, _, t, _ in g.rows()]
    key("\n")
    c = [t for _, _, t, _ in g.rows()]
    key(" ")
    d = [t for _, _, t, _ in g.rows()]
    check("+ items come one with each key, the others stay where they are", a == ["<One at a time>", "3"] and b == a[:1] + ["* First this one", "3"]
          and c == b[:2] + ["* Then this, with some marks in it", "and a line that follows", "3"] and d[:5] == c[:4] + ["* And the last"], (a, b, c, d))
    check("a quotation after them", d[5:] == ["| Said by someone who was there, at", "| a length that needs two rows.", "3"], d)
    rig.shot("3")
    key(" ")
    got = page()
    check("--- begins a slide too; a paragraph's lines joined, code as it is", [t for _, _, t in got] == [
        "No title, only a heading", "A paragraph whose lines are joined and", "wrapped, since it is Markdown: a_name", "and 2 * 3 stay.",
        "| for (int k = 0; k < 9; k++)", "|     printf(\"# %d\\n\", k);   // **as i", "After the code.", "4"], got)
    rig.shot("4")
    key(" ", 250)
    mode, ink, m = pics["one"]
    p, whole = g.pens(), Pic.pens(1, b"".join(m[(y & 7) * 2048 + (y >> 3) * 80:][:80] for y in range(200)))
    lines = [l for k in range(0, 200, 8) for l in (k, k + 3, k + 4, k + 7)]
    odd = {k: 0 if k % 4 == 0 else 1 for k in lines}
    small = [[whole[y][x + odd[y]] for x in range(0, 320, 2)] for y in lines]
    at = [k for k in range(20, 100) if [r[80:240] for r in p[k:k + 100]] == small]
    got = page()
    check("a picture of Mode 1 with text: half as large, in the middle, the text around it", s.cpc.mode == 1 and at
          and "Under it, a line." in [t for _, _, t in got], lambda: (at, got))
    rig.shot("5")
    for name, n in (("zero", 6), ("two", 7)):
        key(" ", 300)
        mode, ink, m = pics[name]
        ram = s.screen_ram()
        check("a picture of Mode %d alone: the whole screen, as the file has it" % mode, s.cpc.mode == mode
              and all(ram[k * 2048:k * 2048 + 2000] == m[k * 2048:k * 2048 + 2000] for k in range(8)))
    key(" ")
    got = [t for _, _, t, _ in g.rows()]
    check("the last one: \\* is a star, the marks of typography", got == ["<The last>", 'Text *with* stars - and "quotes".', "8"], got)
    key("b", 60)
    fb = s.cpc.framebuffer()
    pal = s.cpc.palette()
    dark = {pal[v] for y in range(100, 220, 7) for v in fb[y * 1024 + 300:y * 1024 + 700]}
    key("b", 60)
    now = [t for _, _, t, _ in g.rows()]
    check("B: black, and any key: the slide again", len(dark) == 1 and now == got, lambda: (dark, now))
    key("3")
    key("\n", 200)
    a = [t for _, _, t, _ in g.rows()]
    check("3 and RETURN: the third, from its beginning", a == ["<One at a time>", "3"], a)
    key(" ")
    key("\x7f", 200)
    a = [t for _, _, t, _ in g.rows()]
    key("\x7f", 200)
    b = [t for _, _, t, _ in g.rows()]
    check("DEL: its items away, then the slide before it", a == ["<One at a time>", "3"] and b[0] == "<What it is>", (a, b))
    key("8")
    key("\n", 200)
    key(" ", 60)
    on = s.cpc.mode
    key(" ", 100)
    check("after the last slide: black, then the console again", on == 1 and rig.wait(lambda: s.cpc.mode == 2, 20) and rig.until("echo there", "th"), s.text)
    s.line("clear; slides -n 4 talk.md", settle=0)
    rig.wait(lambda: s.cpc.mode == 1, 60)
    s.frames(100)
    a = [t for _, _, t, _ in g.rows()]
    left = rig.margin("slides", "SLIDES", 40)
    s.type("q")
    check("-n 4: from the fourth; Q ends", a[0] == "No title, only a heading" and rig.wait(lambda: s.cpc.mode == 2, 20), a)
    check("its stack never came near its data: %d bytes untouched" % left, left > 200)


def desktop(rig):
    s, T = rig.s, "Slides"
    g = Glass(s)
    rig.startx("1 0 2 1")
    check("Slides from the start menu", rig.start(T) and rig.wait(lambda: rig.win(T)), rig.windows)
    rig.idle("deskslides")
    check("no file yet: it says how", rig.label(T) == "File: New, or Open a .md file", rig.label(T))
    rig.menu(T, 0, 1)
    rig.dialog("talk.md")
    rig.wait(lambda: rig.label(T) == "8 slides", 60)
    rows = [r.rstrip() for r in rig.text(T)][:9]
    check("its slides, by their titles; those without one by their first words", rows == [
        "  1  LinCPC σε ένα CPC 6128", "  2  What it is", "  3  One at a time", "  4  No title, only a heading", "  5  A picture with words",
        "  6  (a picture)", "  7  (a picture)", "  8  The last", ""] or rows[1:] == [
        "  2  What it is", "  3  One at a time", "  4  No title, only a heading", "  5  A picture with words",
        "  6  (a picture)", "  7  (a picture)", "  8  The last", ""], rows)
    check("the file's name is in the title", rig.win("Slides - talk.md") is not None, lambda: [t for _, t, _ in rig.windows()])
    rig.shot("list")
    rig.cell(T, 1, 8)
    rig.push(T, "From here", 0)
    rig.wait(lambda: rig.data("slides"), 40)
    s.frames(250)
    a = [t for _, _, t, _ in g.rows()]
    s.type(" ")
    s.frames(150)
    b = [t for _, _, t, _ in g.rows()]
    s.type("q")
    ok = rig.wait(lambda: rig.desk("g_shown") == 1 and not rig.data("slides"), 60)
    check("From here: the slide that is chosen on the whole screen, then the next; Q: the desktop is back",
          a[:1] == ["<What it is>"] and b == ["<One at a time>", "3"] and ok and s.cpc.mode == 1, (a, b, ok))
    rig.idle("deskslides")
    rig.menu(T, 1, 2)                   # Paper
    rig.wait(lambda: rig.label(T) == "The slides have these colours", 40)
    t = "\n".join(rig.shell("clear; head -3 talk.md; wc -c talk.md; ls -a"))
    size = len(open(os.path.join(ROOT, "tests", "slides", "talk.md"), "rb").read().replace(b"\r", b""))
    m = re.search(r"(\d+) +talk.md", t)
    check("Colours, Paper: a line in the file, in the old one's place; nothing else changed", "<!-- colours 26 0 6 2 -->\n# LinCPC" in t.replace(" \n", "\n") .replace("  ", "")
          or "<!-- colours 26 0 6 2 -->" in t and t.count("colours") == 1 and m and 0 <= int(m.group(1)) - (size - 1) < 130 and ".slides.new" not in t, lambda: (t, size))
    rig.menu(T, 0, 0)
    rig.dialog("mine")
    ok = rig.wait(lambda: rig.label(T) == "2 slides", 60)
    check("New: a file with two slides to begin from", ok and [r.rstrip() for r in rig.text(T)][:2] == ["  1  The title", "  2  The second slide"], lambda: rig.text(T)[:3])
    rig.wait(lambda: rig.win("Notepad - mine.md") or rig.win("Notepad"), 60)
    check("and its text opens to be written", any("mine.md" in t for _, t, _ in rig.windows() if t[:6] != "Slides") or rig.data("desknote"),
          lambda: [t for _, t, _ in rig.windows()])
    left = rig.margin("deskslides", "DESKSLID", 28)
    check("its stack never came near its data: %d bytes untouched" % left, left > 200)
    rig.close(next(t for _, t, _ in rig.windows() if t.startswith("Notepad")), 200)
    rig.close(T, 100)
    check("closed", rig.wait(lambda: not rig.data("deskslides"), 40), lambda: (rig.shot("open"), rig.windows()))


def main():
    pics = pictures()
    rig = deskrig.Desk("slides", [("build/desk/SLIDES", "/usr/bin/slides"), ("build/desk/DESKSLID", "/usr/bin/deskslides"),
                                  ("build/desk/DESKOPEN", "/usr/bin/deskopen"), ("build/desk/DESKNOTE", "/usr/bin/desknote"),
                                  ("tests/slides/talk.md", "/root/talk.md")]
                       + [(os.path.join(BUILD, n + ".scr"), "/root/%s.scr" % n) for n in pics],
                       apps=[("sdk/desk/slides.app", "slides")], shots=next(iter(sys.argv[1:]), None))
    check("installed: the desktop, Slides, slides", not rig.failed, rig.failed)
    console(rig, pics)
    desktop(rig)
    print("slides: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return bad


if __name__ == "__main__":
    sys.exit(1 if main() else 0)
