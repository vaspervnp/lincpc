#!/usr/bin/env python3
"""Build the help of SuperBASIC from its source (plan item 165).

    tools/mksbhelp.py sdk/sb/help.src --txt build/sb/help.txt --book build/sb/HELP.HLP
                      [--examples DIR]

The source is one text, sdk/sb/help.src:

    # a comment
    === id | Title | what it is about        a page about a subject
    == id | Title | what they are for        a category: the words that follow are its own
    -- word [word ...] | how it is written   a word (several that are explained together)
    Its first line says what it does, in 56 characters at most.
    More lines, in paragraphs: they are folded to the page's width.
    ! a line kept as it is (a table)
    > a line of an example: a block of them is a whole program, and --examples writes each
    ~ a line of a program that is not a whole one (shown the same, not written out)
    @ words to see also
    %topics %categories %index               (in the page "contents": the lists)

and {word} in a line is a link to that word's page, {text|id} one with another text.

Two files come of it:
  help.txt   word TAB how it is written TAB what it does: for desksb's TAB and CTRL+W
  HELP.HLP   the book that sbhelp shows (sdk/desk/sbhelp.cpp): pages of lines of 54 columns,
             folded here, so that the program only has to draw them

        "SBH2", pages (a byte), names (a byte), the index's page (a byte), 0, the length of the
            names' pool (a word, low byte first as all words here)
        pages + 1 words: where each page starts in the file; the last, where the file ends
        for each page a word and then, after all of those, a byte: where in the page its line
            that says what it is about starts, and that line's length (a search shows it: the
            page's first line that is neither its heading nor how a word is written)
        for each name, in the order of the alphabet, a word and then a byte: where it is in
            the pool, and its page
        the pool: the names, a 0 after each
        the pages, one after the other, lines that end with a newline

    These tables are as sbhelp holds them in memory: it reads each with one read (to open the
    book as lines of text took it a second, plan item 166).

    In a page's line: byte 3 first makes it a heading, 4 the way a word is written, 5 a line
    of a program; 1, two characters (the page, in sixty-fours from "0") text, 2 is a link.
"""
import argparse, os, re, sys, textwrap

W = 54                                  # columns of a page (a grid of 56, a column free each side)
MAXPAGE, MAXLINES = 1900, 60            # what sbhelp holds of one
NAMEW = 14                              # a name in a list, with the space after it
# How a line may be folded again by sbhelp in a window narrower than W (plan item 174): a byte in
# front of a line that goes on from the one before it (a paragraph, the text beside a name), and
# of a row of names in four columns or in two
GOES_ON, NAMES4, NAMES2 = "\x06", "\x07", "\x08"


def die(msg):
    sys.exit("mksbhelp: " + msg)


class Page:
    def __init__(self, pid, title, summary, kind):
        self.id, self.title, self.summary, self.kind = pid, title, summary, kind
        self.body = []                  # ("p", text) ("pre", text) ("ex", [lines], checked) ("see", [names]) ("dir", name)
        self.words, self.syntax, self.cat = [], "", None


def parse(src):
    pages, cur, cat, para, block = [], None, None, [], None
    def flush():
        nonlocal para, block
        if para:
            cur.body.append(("p", " ".join(para)))
            para = []
        if block:
            cur.body.append(block)
            block = None
    for n, raw in enumerate(open(src, encoding="utf-8").read().split("\n"), 1):
        line = raw.rstrip()
        if line.startswith("#"):
            continue
        m = re.match(r"(===|==|--) (.*)", line)
        if m:
            if cur:
                flush()
            f = [x.strip() for x in m.group(2).split("|", 1 if m.group(1) == "--" else -1)]
            if m.group(1) == "--":
                if len(f) != 2 or not cat:
                    die("line %d: a word needs  -- words | how it is written, after a category" % n)
                cur = Page(f[0].split()[0], f[0], None, "word")
                cur.words, cur.syntax, cur.cat = f[0].split(), f[1], cat
            else:
                if len(f) != 3:
                    die("line %d: id | Title | summary" % n)
                cur = Page(f[0], f[1], f[2], "cat" if m.group(1) == "==" else "topic")
                cat = cur if cur.kind == "cat" else None
            cur.line = n
            pages.append(cur)
            continue
        if cur is None:
            if line:
                die("line %d: text before the first page" % n)
            continue
        if cur.kind == "word" and cur.summary is None:
            if not line:
                continue
            cur.summary = line
            continue
        if line[:2] in ("> ", "~ ") or line in (">", "~"):
            if para:
                flush()
            checked = line[0] == ">"
            if block and (block[0] != "ex" or block[2] != checked):
                flush()
            if not block:
                block = ("ex", [], checked)
            block[1].append(line[2:])
            continue
        if block:
            flush()
        if not line:
            flush()
        elif line.startswith("! "):
            flush()
            cur.body.append(("pre", line[2:]))
        elif line.startswith("@ "):
            flush()
            cur.body.append(("see", line[2:].split()))
        elif line.startswith("%"):
            flush()
            cur.body.append(("dir", line[1:].strip()))
        else:
            para.append(line.strip())
    if cur:
        flush()
    return pages


class Book:
    def __init__(self, pages):
        self.pages = pages
        self.byid = {}
        for p in pages:
            for k in dict.fromkeys([p.id] + p.words):
                if k.lower() in self.byid:
                    die("%s is there twice (line %d)" % (k, p.line))
                self.byid[k.lower()] = p
        self.words = sorted((w for p in pages for w in p.words), key=str.lower)
        per = 4 * 20                    # the index: four columns of twenty rows a page
        self.index = []
        for k in range(0, len(self.words), per):
            ip = Page("index%d" % (k // per + 1) if k else "index", "Index" if not k else "Index (%d)" % (k // per + 1),
                      "Every word, in the order of the alphabet", "index")
            ip.list = self.words[k:k + per]
            ip.line = 0
            self.index.append(ip)
            self.byid[ip.id] = ip
        self.all = pages + self.index
        if len(self.all) > 250:
            die("more than 250 pages")
        for k, p in enumerate(self.all):
            p.no = k
        if "contents" not in self.byid or self.byid["contents"].no != 0:
            die("the first page must be: === contents | ...")

    def link(self, pid, text=None):
        p = self.byid.get(pid.lower())
        if not p:
            die("a link to %s, which is no page" % pid)
        return "\x01%c%c%s\x02" % (48 + p.no // 64, 48 + p.no % 64, text if text is not None else pid)

    def marks(self, text, where):       # {word} and {text|id} as links
        def one(m):
            f = m.group(1).split("|")
            return self.link(f[-1].strip(), f[0].strip())
        out = re.sub(r"\{([^{}]+)\}", one, text)
        if "{" in out or "}" in out:
            die("a brace alone in %s" % where)
        return out

    @staticmethod
    def width(s):
        return len(re.sub("\x01..|\x02", "", s))

    def fold(self, text, width=W, indent=""):
        toks, out, cur, word, inside = [], [], "", "", False
        for ch in text:                 # words; a link is one, whatever spaces its text has
            if ch == "\x01":
                inside = True
            elif ch == "\x02":
                inside = False
            if ch == " " and not inside:
                if word:
                    toks.append(word)
                word = ""
            else:
                word += ch
        if word:
            toks.append(word)
        for t in toks:
            if cur and self.width(cur) + 1 + self.width(t) > width:
                out.append(cur)
                cur = indent + t
            else:
                cur = cur + " " + t if cur else t
        if cur:
            out.append(cur)
        return out[:1] + [GOES_ON + l for l in out[1:]]

    def listing(self, items):           # name, then what it is, folded beside it
        out = []
        for pid, text, summary in items:
            name = self.link(pid, text)
            pad = max(NAMEW - len(text), 2)
            rows = textwrap.wrap(summary, W - len(text) - pad) or [""]
            out.append(name + " " * pad + rows[0])
            out += [GOES_ON + " " * (len(text) + pad) + r for r in rows[1:]]
        return out

    def render(self, p):
        L = ["\x03" + (" ".join(p.words) if p.kind == "word" else p.title)]
        if p.kind in ("topic", "cat") and p.no:        # (what it is about: the line a search shows)
            L.append(p.summary)
        if p.kind == "word":
            L += ["\x04" + s.strip() for s in p.syntax.split(" // ")]
            L.append("")
            L += self.fold(self.marks(p.summary, p.id))
        elif p.kind == "index":
            L.append("")
            rows = (len(p.list) + 3) // 4       # (across, then down: a narrower window has
            for r in range(rows):               # two names a row, in the same order)
                row = ""
                for c in range(4):
                    k = r * 4 + c
                    if k < len(p.list):
                        if len(p.list[k]) >= W // 4:
                            die("%s is too long a name for the index: %d columns at most" % (p.list[k], W // 4 - 1))
                        row += self.link(p.list[k]) + " " * (W // 4 - len(p.list[k]))
                L.append(NAMES4 + row.rstrip())
            L.append("")
            others = [q for q in self.index if q is not p]
            L.append("   ".join([self.link(q.id, q.title) for q in others] + [self.link("contents", "Contents")]))
            return L
        for b in p.body:
            if b[0] == "p":
                L.append("")
                L += self.fold(self.marks(b[1], p.id))
            elif b[0] == "pre":
                L.append(self.marks(b[1], p.id))
            elif b[0] == "ex":
                L.append("")
                if p.kind == "word" and b[2]:
                    L.append("For example:")
                L += ["\x05" + x for x in b[1]]
            elif b[0] == "see":
                L.append("")
                L += self.fold("See also: " + "  ".join(self.link(w) for w in b[1]))
            elif b[0] == "dir":
                L.append("")
                if b[1] == "topics":
                    L += self.listing([(q.id, q.title, q.summary) for q in self.pages if q.kind == "topic" and q.no])
                elif b[1] == "categories":      # their titles, in two columns
                    cats = [q for q in self.pages if q.kind == "cat"]
                    for r in range(0, len(cats), 2):    # (across, then down, as the index)
                        if len(cats[r].title) >= W // 2:
                            die("%s is too long a title for two columns" % cats[r].title)
                        row = self.link(cats[r].id, cats[r].title) + " " * (W // 2 - len(cats[r].title))
                        if r + 1 < len(cats):
                            row += self.link(cats[r + 1].id, cats[r + 1].title)
                        L.append(NAMES2 + row.rstrip())
                elif b[1] == "index":
                    L.append("   ".join(self.link(q.id, q.title) for q in self.index))
                else:
                    die("%%%s in %s" % (b[1], p.id))
        if p.kind == "cat":
            L.append("")
            L += self.listing([(q.id, q.words[0], q.summary) for q in self.pages if q.cat is p])
        if p.kind == "word":
            mates = [q for q in self.pages if q.cat is p.cat]
            k = mates.index(p)
            L.append("")
            L.append("In " + self.link(p.cat.id, p.cat.title))
            if len(mates) > 1:
                L.append((("Before: " + self.link(mates[k - 1].id) + "   " if k else "")
                          + ("After: " + self.link(mates[k + 1].id) if k + 1 < len(mates) else "")).rstrip())
        if p.no:
            if p.kind != "word":
                L.append("")
            L.append(self.link("contents", "Contents") + "   " + self.link("index", "Index"))
        return L

    def check(self, p, L):              # (every page is looked at before the first complaint ends it)
        for l in L:
            if self.width(l.lstrip("\x03\x04\x05\x06\x07\x08")) > W:
                self.wrong.append("a line of %d columns in %s (from line %d of the source): %s"
                                  % (self.width(l.lstrip("\x03\x04\x05\x06\x07\x08")), p.id, p.line,
                                     re.sub("\x01..|[\x02-\x08]", "", l)))
        size = sum(len(l.encode("latin-1")) + 1 for l in L)
        if size > MAXPAGE or len(L) > MAXLINES:
            self.wrong.append("the page %s is %d bytes in %d lines: %d and %d at most" % (p.id, size, len(L), MAXPAGE, MAXLINES))

    def names(self):                    # what a search by name finds: every word, every title
        out = []
        for p in self.all:
            if p.kind == "word":
                out += [(w, p) for w in p.words]
            elif p.no and p.kind != "index":
                out.append((p.title, p))
        out.append(("Index", self.index[0]))
        return sorted(out, key=lambda x: x[0].lower())

    def write(self, path):
        bodies, about, self.wrong = [], [], []
        for p in self.all:
            L = self.render(p)
            self.check(p, L)
            bodies.append(("\n".join(L) + "\n").encode("latin-1"))
            at = 0                      # its line that says what it is about: where, how long
            for l in L:
                if l and l[0] not in "\x03\x04":
                    break
                at += len(l) + 1
            else:
                l = ""
            if "\x01" in l[:55] and p.kind == "index":
                l = ""                  # (a page of links alone: nothing is said of it)
            elif "\x01" in l[:55]:
                self.wrong.append("%s: a link in the line that says what the page is about: %r" % (p.id, l))
            about.append((at if l else 0, min(len(l), 255)))
        if self.wrong:
            die("\n  ".join(self.wrong))
        names = self.names()
        if len(names) > 250:
            die("more than 250 names")
        word = lambda v: bytes((v & 255, v >> 8))
        pool, nat = b"", []
        for n, p in names:
            nat.append(len(pool))
            pool += n.encode("latin-1") + b"\0"
        np, nn = len(self.all), len(names)
        head = b"SBH2" + bytes((np, nn, self.index[0].no, 0)) + word(len(pool))
        at = len(head) + 2 * (np + 1) + 3 * np + 3 * nn + len(pool)
        starts = []
        for b in bodies:
            starts.append(at)
            at += len(b)
        if at > 64000:
            die("the book is %d bytes: 64000 at most" % at)
        # (what sbhelp holds of a book: NPAGE, NNAME and POOL of sdk/desk/sbhelp.cpp)
        if np > 140 or nn > 200 or len(pool) > 1700:
            die("the book has %d pages and %d names in %d bytes: sbhelp holds 140, 200 and 1700" % (np, nn, len(pool)))
        tables = (b"".join(word(v) for v in starts + [at]) + b"".join(word(a) for a, n in about)
                  + bytes(n for a, n in about) + b"".join(word(v) for v in nat) + bytes(p.no for n, p in names) + pool)
        open(path, "wb").write(head + tables + b"".join(bodies))
        return at, np, nn


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("src")
    ap.add_argument("--txt")
    ap.add_argument("--book")
    ap.add_argument("--examples")
    a = ap.parse_args()
    pages = parse(a.src)
    for p in pages:
        if p.kind == "word":
            if not p.summary:
                die("%s says nothing (line %d)" % (p.id, p.line))
            first = p.syntax.split(" // ")[0]
            if len(p.summary) > 56 or len(first) > 56:
                die("%s: its first line, or how it is written, is longer than 56 (line %d)" % (p.id, p.line))
    book = Book(pages)
    if a.txt:
        with open(a.txt, "w") as f:    # (in the order of the alphabet: desksb's TAB lists them so)
            for w, p in sorted(((w, p) for p in pages for w in p.words), key=lambda x: x[0].lower()):
                # (a word's own way among several, "repeat // until condition": the one that starts with it)
                ways = p.syntax.split(" // ")
                mine = [v for v in ways if re.match(r"(\w+ = )?%s(\W|$)" % re.escape(w), v)]
                f.write("%s\t%s\t%s\n" % (w, (mine or ways)[0], p.summary))
    if a.book:
        size, np, nn = book.write(a.book)
        print("%s: %d bytes, %d pages, %d names" % (a.book, size, np, nn))
    if a.examples:
        os.makedirs(a.examples, exist_ok=True)
        for f in os.listdir(a.examples):
            os.remove(os.path.join(a.examples, f))
        n = 0
        for p in pages:
            k = 0
            for b in p.body:
                if b[0] == "ex" and b[2]:
                    k += 1
                    n += 1
                    name = re.sub(r"\W", "_", p.id) + ("_%d" % k if k > 1 else "") + ".sb"
                    open(os.path.join(a.examples, name), "w").write("\n".join(b[1]) + "\n")
        print("%s: %d examples" % (a.examples, n))


if __name__ == "__main__":
    main()
