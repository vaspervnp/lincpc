#!/usr/bin/env python3
"""Books (plan item 247): epub (sdk/desk/epub.cpp) on the PC with the sanitizers, with books made here; then the window in LinCPC.

    python3 tests/book.py               (make test-book; the window only with CPCEMU_DIR, the 1MB emulator)
"""
import html, io, os, random, re, subprocess, sys, unicodedata, zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tests"))
sys.path.insert(0, os.path.join(ROOT, "tools"))
from rig1984 import check, done
BUILD = os.path.join(ROOT, "build", "book")
TEXT, BREAK, HEAD, SUB, QUOTE, ITEM, PRE, RULE, MORE, END = range(16, 26)


def book(parts, title="A <Book> & more", author="Ό Συγγραφέας", ncx=True, folder="OEBPS/", titles=None, entry=None, extra=()):
    """an .epub: parts [(name, body)], titles {name: title}"""
    b = io.BytesIO()
    esc = lambda n: n.replace(" ", "%20").replace("&", "&amp;")
    with zipfile.ZipFile(b, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("mimetype", "application/epub+zip", zipfile.ZIP_STORED)
        z.writestr("META-INF/container.xml", '<?xml version="1.0"?><container xmlns="urn:x"><rootfiles><rootfile media-type="application/oebps-package+xml" full-path="%scontent.opf"/></rootfiles></container>' % folder)
        items = "".join('<item media-type="application/xhtml+xml" id="p%d" href="%s"/>\n' % (i, esc(n)) for i, (n, _) in enumerate(parts))
        items += '<item id="pic" href="cover.jpg" media-type="image/jpeg"/>'
        items += '<item id="ncx" href="toc.ncx" media-type="application/x-dtbncx+xml"/>' if ncx else '<item id="nav" href="nav/nav.xhtml" properties="scripted nav" media-type="application/xhtml+xml"/>'
        z.writestr(folder + "content.opf", '''<?xml version="1.0" encoding="utf-8"?>\n<package xmlns="http://www.idpf.org/2007/opf" version="2.0">
<metadata xmlns:dc="http://purl.org/dc/elements/1.1/"><dc:title id="t">%s</dc:title><dc:creator opf:role="aut">%s</dc:creator><dc:title>Second</dc:title></metadata>
<manifest>%s</manifest><!-- a > comment --><spine toc="ncx">%s</spine></package>''' % (html.escape(title), html.escape(author), items, "".join('<itemref idref="p%d"/>' % i for i in range(len(parts)))))
        t = titles or {}
        if ncx:
            z.writestr(folder + "toc.ncx", '<ncx><docTitle><text>no</text></docTitle><navMap>%s</navMap></ncx>' % "".join(
                '<navPoint id="n%d"><navLabel><text>%s</text></navLabel><content src="%s#a1"/></navPoint><navPoint><navLabel><text>under it</text></navLabel><content src="%s#a2"/></navPoint>' % (i, html.escape(t[n]), esc(n), esc(n))
                for i, (n, _) in enumerate(parts) if n in t))
        else:
            z.writestr(folder + "nav/nav.xhtml", '<html><body><nav epub:type="toc"><ol>%s</ol></nav></body></html>' % "".join('<li><a class="x" href="../%s#b">\n <span>%s</span>\n</a></li>' % (esc(n), html.escape(t[n])) for n, _ in parts if n in t))
        z.writestr(folder + "cover.jpg", random.Random(1).randbytes(30000))
        for n, body in parts:
            z.writestr(folder + n, '<?xml version="1.0" encoding="utf-8"?>\n<!DOCTYPE html>\n<html xmlns="http://www.w3.org/1999/xhtml">\n<head>\n<title>not this</title><style>p > b { color: red }</style>\n</head>\n<body class="c">\n%s\n</body>\n</html>\n' % body)
        for n, d in extra:
            z.writestr(n, d)
    return b.getvalue()


def plain(s):                           # letters as epub gives them (letters.h)
    out = []
    special = {"…": "...", "•": "*", "·": ".", "—": "-", "–": "-", "“": '"', "”": '"', "„": '"', "«": '"', "»": '"', "’": "'", "‘": "'", "\u00ad": "", "\u00a0": " ", "ß": "s", "ł": "l", "Ł": "L", "€": "?", "漢": "?", "😀": "?"}
    for c in s:
        if c in special:
            out.append(special[c])
        elif c < "\x7f" or "\u0380" <= c < "\u0400":
            out.append(c)
        elif "\u1f00" <= c < "\u2000":
            d = unicodedata.normalize("NFD", c)
            a = d[0] + ("\u0301" if any(m in d for m in "\u0300\u0301\u0342") else "")
            out.append(unicodedata.normalize("NFC", a))
        else:
            out.append(unicodedata.normalize("NFD", c)[0])
    return "".join(out)


def on_pc():
    exe = os.path.join(BUILD, "epub")
    r = subprocess.run(["g++", "-std=c++11", "-funsigned-char", "-Wall", "-Wno-unused-function", "-Wno-unknown-pragmas", "-Wno-parentheses", "-g", "-fsanitize=address,undefined",
                        "-fno-sanitize-recover=undefined", "-I", os.path.join(ROOT, "build", "desk"), "-o", exe, os.path.join(ROOT, "sdk", "desk", "epub.cpp")], capture_output=True, text=True)
    if not check("epub builds cleanly with g++", r.returncode == 0 and not r.stderr, r.stderr[:3000]):
        return
    path, out = os.path.join(BUILD, "b.epub"), os.path.join(BUILD, "out")

    def run(*a):
        r = subprocess.run([exe, *map(str, a), out], capture_output=True, text=True, errors="replace")
        if "anitizer" in r.stderr or "runtime error" in r.stderr:
            check("no word from the sanitizers: %s" % (a,), False, r.stderr[:2500])
        return r

    def info(b):
        open(path, "wb").write(b)
        r = run("-i", path)
        if r.returncode:
            return r.stderr
        b = open(out, "rb").read()
        assert len(b) % 96 == 0, len(b)
        l = [b[i:i + 95].decode("utf-8") for i in range(0, len(b), 96)]
        return l[0].rstrip(), l[1].rstrip(), int(l[2]), [(tuple(int(x) for x in (p[:10], p[10:20], p[20:30], p[30:32])), p[32:].rstrip()) for p in l[3:]]

    def part(where, piece=0):
        r = run("-p", path, *where, piece)
        check("a part is read", r.returncode == 0, r) if r.returncode else None
        return open(out, "rb").read()

    def lines(b):
        return [(l[0], l[1:].decode("utf-8", "replace")) for l in b.split(b"\n")[:-1]]
    many = [("Text/ch %d.xhtml" % i, "<p>Part %d</p>" % i) for i in range(40)]
    for ncx, folder in ((True, "OEBPS/"), (False, "a/b/"), (True, "")):
        got = info(book(many, ncx=ncx, folder=folder, titles={many[2][0]: "Κεφάλαιο Α’", many[7][0]: "Seven & a half", many[39][0]: "The last, with a title that is longer than all the room that a line of the list has for one"}))
        check("what is in a book (%s, in %s)" % ("toc.ncx" if ncx else "nav", folder or "the root"), got[:3] == ("A <Book> & more", "Ό Συγγραφέας", 40) and [(i, t) for i, (_, t) in enumerate(got[3]) if t] ==
              [(2, "Κεφάλαιο Α'"), (7, "Seven & a half"), (39, "The last, with a title that is longer than all the room that a")] and all(w[3] == 8 and w[2] > 200 for w, _ in got[3]), got)
        check("  its parts, in their order", all(lines(part(got[3][k][0])) == [(TEXT, "Part %d" % k), (END, "")] for k in (0, 7, 39)))
    doc = """<h1 id="x">Κεφάλαιο <em>πρώτο</em></h1>
<p class="a">It was a <b>dark</b> and
   stormy&nbsp;night &#8212; <i>so   they</i> say&hellip;</p><p>“Τί εἶναι;” ρώτησε ὁ ἄνθρωπος τῆς ἀγορᾶς.</p>
<p>line one<br/>line two<br />
 <br/>line four</p><hr/>
<blockquote><p>A quote</p><p>of two</p></blockquote>
<ul><li>first</li><li><p>second</p><ol><li>in it</li><li>too</li></ol></li><li>third</li></ul><h3>Small</h3>
<pre>  a &lt; b
\tc   d

e</pre><table><tr><td>1</td><td>two</td></tr><tr><th>x</th></tr></table>
<!-- <p>not > this</p> --><script>if (a < b) "x"</script><div>naïve Żółw 漢 😀 x<sup>2</sup></div><p>  </p><p/><div><span> <b> bold </b>after</span></div><img src="a.png" alt="x"/>"""
    got = info(book([("c.xhtml", doc)]))
    l = lines(part(got[3][0][0]))
    want = [(HEAD, "Κεφάλαιο \2πρώτο"), (TEXT, "It was a \1dark\3 and stormy night - \2so   they\3 say..."), (TEXT, '"Τί είναι;" ρώτησε ο άνθρωπος τής αγοράς.'),
            (TEXT, "line one"), (BREAK, "line two"), (BREAK, ""), (BREAK, "line four"), (RULE, ""), (QUOTE, "A quote"), (QUOTE, "of two"),
            (ITEM, "- first"), (ITEM, "- second"), (ITEM, "1. in it"), (ITEM, "2. too"), (ITEM, "- third"), (SUB, "Small"), (PRE, "  a < b"), (PRE, " c   d"), (PRE, ""), (PRE, "e"),
            (TEXT, "1 two"), (TEXT, "x"), (TEXT, "naive Zolw ? ? x2"), (TEXT, "\1bold \3after"), (TEXT, "[picture]"), (END, "")]
    for a, b in zip(l, want):
        if not (a == b or (a[0], " ".join(a[1].split())) == (b[0], " ".join(b[1].split())) and a[0] != PRE):
            check("a page of all kinds: %r" % (b,), False, a)
    check("a page of all kinds, line for line", len(l) == len(want), l)
    # ---- random pages: no letter lost, whatever the blocks that come from inflate
    rnd = random.Random(247)
    words = ["the", "Ένας", "καφές", "—", "“so”", "it’s", "naïve", "ἄνθρωπος", "&amp;", "&#945;", "&#x3b2;", "x…", "1984", "ψωμὶ", "·", "a\u00a0b", "Łódź"]
    for k in range(30):
        body, text = [], []
        for _ in range(rnd.randrange(1, 400)):
            w = [rnd.choice(words) for _ in range(rnd.randrange(1, 30))]
            tags = rnd.choice(["p", "div", "li", "h2", "blockquote"])
            t = rnd.choice([" ", "\n", "  \n\t", " "]).join("<%s>%s</%s>" % (i, x, i) if (i := rnd.choice(["", "", "", "b", "i", 'span class="s > t"'.replace(" > ", " ")])) and " " not in i else x for x in w)
            body.append("<%s>%s</%s>" % (tags, t, tags))
            text.append(plain(html.unescape(" ".join(w))))
        got = info(book([("c.xhtml", "\n".join(body))]))
        if isinstance(got, str):
            check("random page %d" % k, False, got)
            break
        seen, piece = [], 0
        while True:
            b = part(got[3][0][0], piece)
            l = lines(b)
            seen += l[:-1]
            if l[-1][0] == END:
                break
            check("a piece is not much longer than 40000 bytes", 40000 <= len(b) < 43000, len(b)) if not 40000 <= len(b) < 43000 else None
            piece += 1
        flat = lambda s: "".join(s.split())
        have = flat("".join(re.sub("[\1\2\3]", "", t[2:] if c == ITEM else t) for c, t in seen))
        if have != flat("".join(text)):
            check("random page %d: all its letters" % k, False, (len(have), len(flat("".join(text))), next((have[i - 20:i + 20], flat("".join(text))[i - 20:i + 20]) for i in range(len(have)) if have[:i + 1] != flat("".join(text))[:i + 1])))
            break
    else:
        check("30 random pages, some in pieces: no letter lost", piece >= 0)
    # ---- damaged ones
    check("what is no book: said", "not a book" in info(b"PK nothing of the kind" * 50) and "not a book" in info(zipfile_of({"a": b"x"})))
    good = book(many[:5])
    for k in range(150):
        b = bytearray(good)
        for _ in range(rnd.choice((1, 3, 20))):
            b[rnd.randrange(len(b))] = rnd.randrange(256)
        open(path, "wb").write(b)
        r = run("-i", path)
        if r.returncode not in (0, 1):
            check("a damaged book %d ends in words" % k, False, r)
            break
        if r.returncode == 0:
            l = open(out, "rb").read()
            for i in range(3, len(l) // 96):
                w = l[96 * i:96 * i + 32].split()
                if len(w) == 4 and all(x.isdigit() for x in w):
                    open(path, "wb").write(b)
                    run("-p", path, *[x.decode() for x in w], 0)
    else:
        check("150 damaged books: no crash", True)


def zipfile_of(files):
    b = io.BytesIO()
    with zipfile.ZipFile(b, "w") as z:
        for n, d in files.items():
            z.writestr(n, d)
    return b.getvalue()


P, T = "deskbook", "Books"


def in_lincpc():
    """the window: every page of a chapter, back, the contents, and the place kept"""
    from deskrig import Desk
    rnd = random.Random(5)
    words = "the old man looked at the sea and said nothing for a while because Ένας καφές στο λιμάνι της Χώρας ήταν πάντα αρκετός — “so” it’s late".split()
    say_ = lambda n: " ".join(rnd.choice(words) for _ in range(n))
    ones = ["<h1>Κεφάλαιο %d</h1>\n" % (k + 1) + "\n".join("<p>%s</p>" % say_(rnd.randrange(3, 90)) for _ in range(n)) for k, n in enumerate((60, 9, 2))]
    text = [plain(html.unescape(re.sub("<[^>]*>", " ", o))) for o in ones]
    open(BUILD + "/NOVEL", "wb").write(book([("t/one.xhtml", ones[0]), ("t/two.xhtml", ones[1]), ("t/three.xhtml", ones[2])], title="The Harbour", author="Nobody", titles={"t/one.xhtml": "First", "t/two.xhtml": "Δεύτερο", "t/three.xhtml": "Third"}))
    r = subprocess.run([BUILD + "/epub", "-i", BUILD + "/NOVEL", BUILD + "/out"], check=True)
    open(BUILD + "/where", "w").write(" ".join(open(BUILD + "/out", "rb").read()[3 * 96:3 * 96 + 32].decode().split()))
    open(BUILD + "/BAD", "wb").write(b"not a zip at all" * 30)
    D = "build/desk/"
    rig = Desk("book", [(D + "DESKBOOK", "/usr/bin/deskbook"), (D + "EPUB", "/usr/bin/epub"), (D + "DESKOPEN", "/usr/bin/deskopen"), (D + "DESKFILE", "/usr/bin/deskfiles"),
                        (BUILD + "/NOVEL", "/root/novel.epub"), (BUILD + "/BAD", "/root/bad.epub")], apps=[("sdk/desk/books.app", "books")], shots=BUILD + "/shot")
    check("everything is in its place", not rig.failed, rig.failed)
    s = rig.s
    t = [T]

    def there(f):                       # (epub's memory may lie over the desktop's just now)
        for _ in range(20):
            try:
                return f()
            except (TypeError, IndexError, StopIteration):
                rig.present()
                s.frames(5)
        return f()
    say = lambda: there(lambda: rig.label(t[0]))
    rows = lambda: there(lambda: [r.rstrip() for r in rig.page(t[0])[0]])
    rig.startx("1 0 2 1")
    rig.start("Books")
    check("from the start menu: no books yet", rig.wait(lambda: rig.shown(T), 80) and rig.wait(lambda: say() == "Book, Open: an .epub file", 40), lambda: (rig.windows(), say()))
    rig.idle(P)
    rig.brim(P, "DESKBOOK")
    s.type("o")
    rig.dialog("/root/bad.epub")
    check("what is no book: said", rig.wait(lambda: say() == "not a book (.epub)", 80), say)
    s.type("o")
    rig.dialog("/root/novel.epub")
    t[0] = "The Harbour"
    t0 = s.cpc.frame if hasattr(s.cpc, "frame") else 0
    first = rig.wait(lambda: rig.shown(t[0]) and "Κεφάλαιο 1" in rows()[0], 200, 10)
    check("the first page", first and rig.wait(lambda: say().startswith("0%  part 1 of 3, page 1"), 60), lambda: (say(), rows()))
    rig.shot("page")
    st = rig.page(t[0])[1]
    check("  a heading in its own colour", set(st[0][:10]) == {4} and set(st[2]) == {0}, st[:3])
    rig.wait(lambda: not rig.data("epub"), 400)
    flat = lambda x: "".join(x.split())
    seen, pages = [], []
    for k in range(40):
        rig.idle(P)
        if "part 1 " not in say():
            break
        pages.append(rows())
        seen += pages[-1]
        was = say()
        s.type(" ")
        rig.wait(lambda: say() != was and say() != "Reading ...", 200, 5)
    # (a capital letter has no accent on the desktop)
    bare = lambda x: unicodedata.normalize("NFC", "".join(c for c in unicodedata.normalize("NFD", x) if c != "\u0301"))
    have, want = bare(flat("".join(seen))), bare(flat(text[0]))
    check("%d pages of the first chapter: no letter lost, none twice" % len(pages), have == want, lambda: (len(have), len(want), next(((have[i - 20:i + 30], want[i - 20:i + 30]) for i in range(min(len(have), len(want))) if have[i] != want[i]), 0)))
    check("no word is cut, no row is longer than the window", all(len(r) <= 58 for r in seen) and len(pages) > 8)
    check("then the next one", say().startswith(("7", "8", "9")) and "part 2 of 3, page 1" in say() and "Κεφάλαιο 2" in rows()[0], lambda: (say(), rows()))
    s.type("b")
    check("back: the last page of the chapter before", rig.wait(lambda: "part 1 of 3, page %d" % len(pages) in say(), 400) and rows() == pages[-1], lambda: (say(), rows()))
    s.type("b")
    rig.wait(lambda: "page %d" % (len(pages) - 1) in say(), 60)
    check("and the one before that", rows() == pages[-2], lambda: (rows(), pages[-2]))
    place = rows()
    s.type("c")
    check("the contents, with the chapter where one is", rig.wait(lambda: say() == "3 chapters", 60) and [r for r in rows() if r] == ["The Harbour, Nobody", "First", "Δευτερο" if False else "Δεύτερο", "Third"], lambda: (say(), rows()))
    rig.shot("contents")
    rig.cell(t[0], 4, 5)
    rig.idle(P)
    rig.cell(t[0], 4, 5)
    check("a chapter from there", rig.wait(lambda: "part 3 of 3, page 1" in say(), 200) and "Κεφάλαιο 3" in rows()[0], lambda: (say(), rows()))
    s.type("nn ")
    rig.idle(P)
    check("there is none behind it", say() == "The end" or "part 3 of 3" in say(), say)
    s.type("p")
    rig.wait(lambda: "part 2 of 3" in say(), 200)
    s.type(" ")
    rig.wait(lambda: "part 2 of 3, page 2" in say(), 100)
    place = rows()
    left = rig.margin(P, "DESKBOOK", 23)
    check("its stack never came near its data: %d bytes untouched" % left, left > 120)
    rig.close(t[0], 200)
    check("closed, and nothing is left in /tmp", rig.wait(lambda: not rig.data(P), 80) and ".b" not in " ".join(rig.shell("ls -a /tmp", 100)))
    left = rig.deep("epub -i /root/novel.epub /tmp/o", "epub", "EPUB", 86)
    check("epub -i: %s bytes of its stack untouched" % left, left and left > 150)
    where = open(BUILD + "/where").read()
    left = rig.deep("epub -p /root/novel.epub %s 0 /tmp/o" % where, "epub", "EPUB", 86)
    check("epub -p: %s bytes of its stack untouched" % left, left and left > 150)
    print("      a chapter of %d letters: %.1f s" % (len(text[0]), rig.took / 50))
    t[0] = T
    rig.start("Books")
    rig.wait(lambda: rig.shown(T), 80)
    check("the book is in the list, with how much was read", rig.wait(lambda: say() == "1 book", 60) and re.fullmatch(r"\s*\d+%  The Harbour, Nobody", rows()[2]), lambda: (say(), rows()))
    s.type("\n")
    t[0] = "The Harbour"
    check("and opens where it was closed", rig.wait(lambda: rig.shown(t[0]) and "part 2 of 3, page 2" in say(), 300) and rows() == place, lambda: (say(), rows(), place))


if __name__ == "__main__":
    os.makedirs(BUILD, exist_ok=True)
    on_pc()
    if os.environ.get("CPCEMU_DIR"):
        in_lincpc()
    sys.exit(done("book"))
