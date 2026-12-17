#!/usr/bin/env python3
"""Test docx (sdk/desk/docx.cpp, plan item 97): a document as Markdown, and Markdown as a document.

    python3 tests/docx.py        (or: make test-docx; --pc: on the PC only)

The documents are made here the way Word makes them (deflated; styles known by their names, not
their ids; lists of bullets and of numbers, one counted from 1 again; runs split in the middle of a
word, rsids, bookmarks, proofing marks; a hyperlink, a tab, a break, a table, a text box with its
fallback, a rule, UTF-8) and one large one (more than 64K of XML). On the PC (g++, with the
sanitizers) and in the headless emulator (512K) the Markdown must be what the test expects; then a
document written by docx -w must be a zip Python reads, with the paragraphs and runs it should have,
and docx must read it back as it was given. With LibreOffice (soffice) on the PC, it must open what
was written, and what LibreOffice saves again must read as the same Markdown.
"""
import io, os, random, re, shutil, subprocess, sys, tempfile, zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
BUILD = os.path.join(ROOT, "build", "desk")
bad = 0


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        bad += 1
        if show is not None:
            print(show() if callable(show) else show)
    return ok


W = "http://schemas.openxmlformats.org/wordprocessingml/2006/main"
REL = "http://schemas.openxmlformats.org/officeDocument/2006/relationships"
PKG = "http://schemas.openxmlformats.org/package/2006/relationships"
NS = ('xmlns:wpc="http://schemas.microsoft.com/office/word/2010/wordprocessingCanvas" '
      'xmlns:mc="http://schemas.openxmlformats.org/markup-compatibility/2006" xmlns:r="%s" xmlns:w="%s" '
      'xmlns:w14="http://schemas.microsoft.com/office/word/2010/wordml" '
      'xmlns:wps="http://schemas.microsoft.com/office/word/2010/wordprocessingShape" '
      'xmlns:v="urn:schemas-microsoft-com:vml" mc:Ignorable="w14"' % (REL, W))


def document(body, stored=False, level=9, styles=None, numbering=None, links=()):
    """A document as Word writes one: <w:body>'s paragraphs given, with styles, lists and links."""
    rels = ['<Relationship Id="rId1" Type="%s/styles" Target="styles.xml"/>' % REL,
            '<Relationship Id="rId2" Type="%s/settings" Target="settings.xml"/>' % REL,
            '<Relationship Id="rId3" Type="%s/numbering" Target="numbering.xml"/>' % REL,
            '<Relationship Id="rId4" Type="%s/image" Target="media/image1.png"/>' % REL]
    for i, url in enumerate(links):
        rels.append('<Relationship Id="rId%d" Type="%s/hyperlink" Target="%s" TargetMode="External"/>'
                    % (20 + i, REL, url.replace("&", "&amp;")))
    parts = {
        "[Content_Types].xml": '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>\r\n<Types xmlns='
        '"http://schemas.openxmlformats.org/package/2006/content-types"><Default Extension="rels" ContentType='
        '"application/vnd.openxmlformats-package.relationships+xml"/><Default Extension="xml" ContentType='
        '"application/xml"/><Override PartName="/word/document.xml" ContentType="application/vnd.'
        'openxmlformats-officedocument.wordprocessingml.document.main+xml"/></Types>',
        "_rels/.rels": '<?xml version="1.0"?><Relationships xmlns="%s"><Relationship Id="rId1" Type="%s/'
        'officeDocument" Target="word/document.xml"/></Relationships>' % (PKG, REL),
        "word/_rels/document.xml.rels": '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>\r\n'
        '<Relationships xmlns="%s">%s</Relationships>' % (PKG, "".join(rels)),
        "word/settings.xml": '<?xml version="1.0"?><w:settings xmlns:w="%s"><w:zoom w:percent="100"/>'
        '</w:settings>' % W,
        "word/document.xml": '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>\r\n<w:document %s>'
        '<w:body>%s<w:sectPr w:rsidR="00A1"><w:pgSz w:w="11906" w:h="16838"/><w:pgBorders><w:bottom '
        'w:val="single" w:sz="4"/></w:pgBorders></w:sectPr></w:body></w:document>' % (NS, body),
    }
    if styles is not None:
        parts["word/styles.xml"] = '<?xml version="1.0"?><w:styles xmlns:w="%s"><w:latentStyles><w:lsdException ' \
            'w:name="heading 1" w:uiPriority="9" w:qFormat="1"/></w:latentStyles>%s</w:styles>' % (W, styles)
    if numbering is not None:
        parts["word/numbering.xml"] = '<?xml version="1.0"?><w:numbering xmlns:w="%s">%s</w:numbering>' \
            % (W, numbering)
    b = io.BytesIO()
    with zipfile.ZipFile(b, "w", zipfile.ZIP_STORED if stored else zipfile.ZIP_DEFLATED, compresslevel=level) as z:
        for name in sorted(parts, key=lambda n: (n != "[Content_Types].xml", n)):
            z.writestr(name, parts[name])
    return b.getvalue()


def sty(kind, sid, name, extra=""):
    return ('<w:style w:type="%s" w:styleId="%s"><w:name w:val="%s"/>%s<w:rPr><w:b/></w:rPr></w:style>'
            % (kind, sid, name, extra))


STYLES = (sty("paragraph", "Normal", "Normal") + sty("paragraph", "Title", "Title")
          + sty("paragraph", "berschrift2", "heading 2")       # a German Word: the id is not the name
          + sty("paragraph", "MyHeading", "My Heading", '<w:basedOn w:val="berschrift2"/>')
          + sty("paragraph", "IntenseQuote", "Intense Quote")
          + sty("paragraph", "HTMLPreformatted", "HTML Preformatted")
          + sty("paragraph", "ListParagraph", "List Paragraph")
          + sty("character", "Strong", "Strong") + sty("character", "Hyperlink", "Hyperlink"))


def lvl(i, fmt):
    return ('<w:lvl w:ilvl="%d" w:tplc="04090001"><w:start w:val="1"/><w:numFmt w:val="%s"/><w:lvlText '
            'w:val="%s"/><w:lvlJc w:val="left"/><w:pPr><w:ind w:left="%d" w:hanging="360"/></w:pPr></w:lvl>'
            % (i, fmt, "%1." if fmt == "decimal" else "•", 720 * (i + 1)))


NUMBERING = ('<w:abstractNum w:abstractNumId="3" w15:restartNumberingAfterBreak="0"><w:nsid w:val="1A2B"/>'
             '<w:multiLevelType w:val="hybridMultilevel"/>' + lvl(0, "decimal") + lvl(1, "bullet")
             + '</w:abstractNum><w:abstractNum w:abstractNumId="7"><w:multiLevelType w:val="hybridMultilevel"/>'
             + lvl(0, "bullet") + lvl(1, "bullet") + '</w:abstractNum>'
             '<w:num w:numId="1"><w:abstractNumId w:val="7"/></w:num>'
             '<w:num w:numId="2"><w:abstractNumId w:val="3"/></w:num>'
             '<w:num w:numId="5"><w:abstractNumId w:val="3"/><w:lvlOverride w:ilvl="0"><w:startOverride '
             'w:val="1"/></w:lvlOverride></w:num>')


def p(runs, ppr=""):
    return ('<w:p w:rsidR="00B2" w:rsidRDefault="00B2" w14:paraId="1A2B3C4D">%s%s</w:p>'
            % ("<w:pPr>%s</w:pPr>" % ppr if ppr else "", runs))


def r(text, rpr=""):
    return ('<w:r w:rsidRPr="00C3">%s<w:t xml:space="preserve">%s</w:t></w:r>'
            % ("<w:rPr>%s</w:rPr>" % rpr if rpr else "", text))


def ps(style):
    return '<w:pStyle w:val="%s"/>' % style


def li(num, level=0):
    return '%s<w:numPr><w:ilvl w:val="%d"/><w:numId w:val="%d"/></w:numPr>' % (ps("ListParagraph"), level, num)


def word(level=9):
    """Word's ways: what it writes, and what docx must make of it (level 0: deflate's stored blocks)."""
    body = "".join([
        p(r("The ") + r("Title"), ps("Title") + '<w:rPr><w:b/></w:rPr>'),
        p('<w:proofErr w:type="spellStart"/>' + r("Plain") + '<w:proofErr w:type="spellEnd"/>'
          + r(" text: ") + r("Hel", "<w:b/><w:bCs/>") + '<w:bookmarkStart w:id="0" w:name="x"/>'
          + r("lo", "<w:b/>") + '<w:bookmarkEnd w:id="0"/>' + r(" and", "<w:b w:val=\"0\"/>")
          + r(" an italic", '<w:i/><w:iCs/>') + r(" word", '<w:rStyle w:val="Strong"/>')
          + r("code()", '<w:rFonts w:ascii="Consolas" w:hAnsi="Consolas"/>') + r(".")),
        p(r("A ") + '<w:hyperlink r:id="rId20" w:history="1">' + r("link", '<w:rStyle w:val="Hyperlink"/>')
          + '</w:hyperlink>' + r(", a") + '<w:r><w:tab/><w:t>tab, a</w:t><w:br/><w:t>break.</w:t></w:r>'),
        p(r("A German heading"), ps("berschrift2")),
        p(r("Based on it"), ps("MyHeading")),
        p(r("Bullets")),
        p(r("one"), li(1)), p(r("two"), li(1)), p(r("deeper"), li(1, 1)),
        p(r("first"), li(2)), p(r("second"), li(2)), p(r("between"), ""),
        p(r("again one"), li(5)), p(r("again two"), li(2)),
        p(r("Wise words"), ps("IntenseQuote")),
        p("", '<w:pBdr><w:bottom w:val="single" w:sz="6" w:space="1" w:color="auto"/></w:pBdr>'),
        p(r("if (a &lt; b)"), ps("HTMLPreformatted")), p(r("    return *p;"), ps("HTMLPreformatted")),
        '<w:p/>',
        p(r("# not a heading, *not em*, 2. not an item, [no] link_here")),
        p(r("1. not an item either") + r(" “quoted” — καλά &amp; &lt;b&gt;")),
        '<w:tbl><w:tblPr><w:tblBorders><w:bottom w:val="single"/></w:tblBorders></w:tblPr><w:tr><w:tc><w:tcPr>'
        '<w:tcW w:w="100"/></w:tcPr>' + p(r("cell A")) + '</w:tc><w:tc>' + p(r("cell B")) + '</w:tc></w:tr></w:tbl>',
        p(r("Before the box ") + '<w:r><mc:AlternateContent><mc:Choice Requires="wps"><w:drawing><wps:txbx>'
          '<w:txbxContent>' + p(r("in the box")) + '</w:txbxContent></wps:txbx></w:drawing></mc:Choice>'
          '<mc:Fallback><w:pict><v:textbox><w:txbxContent>' + p(r("in the box")) + '</w:txbxContent>'
          '</v:textbox></w:pict></mc:Fallback></mc:AlternateContent></w:r>' + r("after it.")),
        p(r("Bold and ", "<w:b/>") + r("both", "<w:b/><w:i/>") + r(" then plain")),
    ])
    want = "\n".join([
        "# The Title",
        "Plain text: **Hello** and *an italic* **word**`code()`.",
        "A [link](https://example.com/?a=1&b=2), a tab, a",
        "break.",
        "## A German heading",
        "## Based on it",
        "Bullets",
        "- one", "- two", "  - deeper",
        "1. first", "2. second", "between",
        "1. again one", "2. again two",
        "> Wise words",
        "---",
        "```", "if (a < b)", "    return *p;", "```",
        "",
        "\\# not a heading, \\*not em\\*, 2. not an item, \\[no\\] link\\_here",
        "1\\. not an item either “quoted” — καλά & \\<b>",
        "cell A", "cell B",
        "Before the box after it.",
        "**Bold and *both*** then plain",
    ])
    return (document(body, level=level, styles=STYLES, numbering=NUMBERING,
                     links=["https://example.com/?a=1&b=2"]), want.encode("utf-8") + b"\n")


def large():
    """A document of more than 64K of XML, its words drawn so that deflate copies from far back."""
    rnd = random.Random(97)
    words = ["".join(rnd.choice("abcdefghijklmnopqrstuvwxyz") for _ in range(rnd.randint(3, 9))) for _ in range(300)]
    body, want = [], []
    for i in range(260):
        k = rnd.random()
        a = " ".join(rnd.choice(words) for _ in range(rnd.randint(2, 6)))
        b = " ".join(rnd.choice(words) for _ in range(rnd.randint(1, 4)))
        if k < 0.15:
            body.append(p(r(a), ps("Heading1")))
            want.append("# " + a)
        elif k < 0.4:
            body.append(p(r(a), li(1)))
            want.append("- " + a)
        else:
            body.append(p(r(a) + r(" " + b, "<w:b/>") + r(".")))
            want.append("%s **%s**." % (a, b))
    data = document("".join(body), styles=sty("paragraph", "Heading1", "heading 1"), numbering=NUMBERING)
    size = zipfile.ZipFile(io.BytesIO(data)).getinfo("word/document.xml").file_size
    return data, ("\n".join(want) + "\n").encode(), size


MD = """# A Title

Some **bold** text, *italic* and `code`, a [link](https://example.com/a?b=1&c=2) & <https://lincpc.org>.

## Second level
- one
- two
  - deeper
1. first
2. second
Between.
1. again
> A quote, *with em*
---
```
int main() { return *p < 0; }
  indented
```
\\# not a heading, \\*stars\\*, 3. no item, a\\_b
Last line with ***both*** marks, καλά.
"""


def paragraphs(data):
    """What a document holds, paragraph by paragraph: (style, list, level, border, [(marks, text)])."""
    x = zipfile.ZipFile(io.BytesIO(data)).read("word/document.xml").decode()
    out = []
    un = lambda s: s.replace("&lt;", "<").replace("&gt;", ">").replace("&quot;", '"').replace("&amp;", "&")
    for m in re.finditer(r"<w:p>(.*?)</w:p>", x):
        body = m.group(1)
        st = re.search(r'<w:pStyle w:val="(\w+)"/>', body)
        num = re.search(r'<w:ilvl w:val="(\d+)"/><w:numId w:val="(\d+)"/>', body)
        runs = []
        for rm in re.finditer(r"(<w:hyperlink [^>]*>)?<w:r>(<w:rPr>(.*?)</w:rPr>)?<w:t[^>]*>(.*?)</w:t></w:r>", body):
            rpr = rm.group(3) or ""
            marks = "".join(k for k, t in (("b", "<w:b/>"), ("i", "<w:i/>"), ("c", "Courier"), ("l", "Hyperlink"))
                            if t in rpr)
            runs.append((marks, un(rm.group(4))))
        out.append((st.group(1) if st else None, int(num.group(2)) if num else None,
                    int(num.group(1)) if num else None, "<w:bottom" in body, runs))
    return out


WANT_PARAS = [
    ("Heading1", None, None, False, [("", "A Title")]),
    (None, None, None, False, []),
    (None, None, None, False, [("", "Some "), ("b", "bold"), ("", " text, "), ("i", "italic"), ("", " and "),
                               ("c", "code"), ("", ", a "), ("l", "link"), ("", " & "), ("l", "https://lincpc.org"),
                               ("", ".")]),
    (None, None, None, False, []),
    ("Heading2", None, None, False, [("", "Second level")]),
    ("ListParagraph", 1, 0, False, [("", "one")]), ("ListParagraph", 1, 0, False, [("", "two")]),
    ("ListParagraph", 1, 1, False, [("", "deeper")]),
    ("ListParagraph", 2, 0, False, [("", "first")]), ("ListParagraph", 2, 0, False, [("", "second")]),
    (None, None, None, False, [("", "Between.")]),
    ("ListParagraph", 3, 0, False, [("", "again")]),
    ("Quote", None, None, False, [("", "A quote, "), ("i", "with em")]),
    (None, None, None, True, []),
    ("Code", None, None, False, [("", "int main() { return *p < 0; }")]),
    ("Code", None, None, False, [("", "  indented")]),
    (None, None, None, False, [("", "# not a heading, *stars*, 3. no item, a_b")]),
    (None, None, None, False, [("", "Last line with "), ("bi", "both"), ("", " marks, καλά.")]),
]


# what docx reads of it: a link whose words are its url is written [url](url)
MD_BACK = MD.replace("<https://lincpc.org>", "[https://lincpc.org](https://lincpc.org)")


def written(what, data, read_back):
    """A document docx -w wrote: a zip, its paragraphs, and what docx reads of it again."""
    try:
        z = zipfile.ZipFile(io.BytesIO(data))
        ok = z.testzip() is None and "word/document.xml" in z.namelist()
        rels = z.read("word/_rels/document.xml.rels").decode()
    except Exception as e:
        return check("%s: a zip Python reads" % what, False, repr(e))
    check("%s: a zip Python reads, its CRCs right" % what, ok)
    got = paragraphs(data)
    check("%s: its paragraphs and runs" % what, got == WANT_PARAS, lambda: "\n".join(map(repr, got)))
    check("%s: the links' urls" % what, 'Target="https://example.com/a?b=1&amp;c=2" TargetMode="External"' in rels
          and 'Target="https://lincpc.org" TargetMode="External"' in rels, rels)
    check("%s: docx reads it back as it was given" % what, read_back == MD_BACK.encode(), read_back)


def libreoffice(exe, data, work):
    soffice = shutil.which("soffice")
    if not soffice:
        print("      (no LibreOffice: what docx wrote is not opened by it)")
        return
    lo = os.path.join(work, "lo")
    os.makedirs(lo, exist_ok=True)
    src = os.path.join(work, "lo.docx")
    open(src, "wb").write(data)
    for to in ("txt:Text", 'docx:MS Word 2007 XML'):
        subprocess.run([soffice, "--headless", "--convert-to", to, "--outdir", lo, src], stdout=subprocess.DEVNULL,
                       stderr=subprocess.DEVNULL, timeout=180)
    txt = os.path.join(lo, "lo.txt")
    got = open(txt, encoding="utf-8-sig").read().split("\n") if os.path.exists(txt) else []
    check("LibreOffice opens what docx wrote", got[:3] == ["A Title", "", "Some bold text, italic and code, a link & "
                                                           "https://lincpc.org."] and "    1. first" in got, got)
    again = os.path.join(lo, "lo.docx")
    res = subprocess.run([exe, again], stdout=subprocess.PIPE, stderr=subprocess.PIPE) if os.path.exists(again) else None
    # (LibreOffice puts a / after the bare url)
    check("what LibreOffice saves of it reads as the same Markdown", res is not None and res.stdout.replace(b"lincpc.org/)", b"lincpc.org)") == MD_BACK.encode(),
          lambda: res and (res.stdout.decode(errors="replace"), res.stderr))


# ---- 1. on the PC ----
def on_pc(work, wd, wdwant, big, bigwant):
    exe = os.path.join(work, "docx")
    res = subprocess.run(["g++", "-std=c++11", "-funsigned-char", "-Wall", "-Wno-unused-function", "-g",
                        "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined",
                        "-o", exe, os.path.join(ROOT, "sdk", "desk", "docx.cpp")],
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if not check("docx.cpp builds cleanly with g++", res.returncode == 0 and "warning" not in res.stdout, res.stdout):
        return
    for name, data, want in (("word", wd, wdwant), ("large", big, bigwant), ("level0", word(0)[0], wdwant)):
        path = os.path.join(work, name + ".docx")
        open(path, "wb").write(data)
        res = subprocess.run([exe, path], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        check("on the PC, %s.docx as Markdown" % name, res.returncode == 0 and res.stdout == want and not res.stderr,
              lambda: (res.stdout.decode(errors="replace")[:3000], res.stderr))
    plain = os.path.join(work, "plain.docx")
    open(plain, "wb").write(document(p(r("Just this.")), stored=True))
    res = subprocess.run([exe, plain], stdout=subprocess.PIPE)
    check("on the PC, a document stored, without styles, lists or links", res.stdout == b"Just this.\n", res.stdout)
    res = subprocess.run([exe, os.path.join(ROOT, "README.md")], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    check("on the PC, a file that is no document: refused, with why",
          res.returncode == 1 and b"not a document" in res.stderr, res.stderr)
    md = os.path.join(work, "text.md")
    open(md, "w", encoding="utf-8").write(MD)
    out = os.path.join(work, "w.docx")
    res = subprocess.run([exe, "-w", md, out], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    check("on the PC, docx -w", res.returncode == 0 and os.path.exists(out), res.stderr)
    back = subprocess.run([exe, out], stdout=subprocess.PIPE).stdout
    written("on the PC", open(out, "rb").read(), back)
    libreoffice(exe, open(out, "rb").read(), work)


# ---- 2. in the emulator ----
def on_cpc(work, wd, wdwant, big, bigwant):
    import cpctest
    import cc as cctest
    py = sys.executable
    subprocess.run([py, "tools/lcc.py", "sdk/desk/docx.cpp", "-o", os.path.join(BUILD, "DOCX"), "--pages", "40"],
                   cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
    dsk = os.path.join(work, "x.dsk")
    subprocess.run(["iDSK", dsk, "-n"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
    mdb = MD.encode()
    files = {"DOCX": open(os.path.join(BUILD, "DOCX"), "rb").read(), "A.DOC": wd, "B.DOC": big,
             "C.MD": mdb + b"\x1a" * (-len(mdb) % 128)}
    for name, data in files.items():
        open(os.path.join(work, name), "wb").write(data)
        subprocess.run(["iDSK", "x.dsk", "-i", name, "-t", "2"], cwd=work, stdout=subprocess.DEVNULL,
                       stderr=subprocess.DEVNULL, check=True)
    if cpctest.disc_free(dsk)[0] < 0:
        sys.exit("FAIL: the test disc is full")
    s = cctest.login(os.path.join(ROOT, "dist", "lincpc.dsk"))
    cctest.swap(s, dsk)
    until = cctest.until
    ok = until(s, "cp /media/fd0/docx /usr/bin/docx", "i1") and until(s, "chmod 755 /usr/bin/docx", "i2")
    ok = ok and until(s, "cp /media/fd0/a.doc /tmp/a.docx", "i3") and until(s, "cp /media/fd0/b.doc /tmp/b.docx", "i4")
    check("installed", ok, s.text)

    def get(name):
        open(dsk, "wb").write(s.cpc.disc_image())
        here = os.path.join(work, "got")
        shutil.rmtree(here, ignore_errors=True)
        os.makedirs(here)
        subprocess.run(["iDSK", dsk, "-g", name.upper()], cwd=here, stdout=subprocess.DEVNULL,
                       stderr=subprocess.DEVNULL)
        p = os.path.join(here, name.upper())
        return open(p, "rb").read() if os.path.exists(p) else None

    count = [0]
    frames0 = s.frames

    def frames(n=1):
        count[0] += n
        return frames0(n)
    s.frames = frames

    for name, want, frames in (("a", wdwant, 8000), ("b", bigwant, 200000)):
        count[0] = 0
        ok = until(s, "docx /tmp/%s.docx /tmp/%s.md" % (name, name), "r" + name, frames)
        print("      (%s read in %.0f s)" % (name, count[0] / 50.0))
        ok = ok and until(s, "cp /tmp/%s.md /media/fd0/%s.out" % (name, name), "g" + name)
        got = get(name + ".out")
        got = got.rstrip(b"\xe5").rstrip(b"\x1a") if got else got
        check("in LinCPC, %s as Markdown" % {"a": "Word's ways", "b": "the large document"}[name],
              ok and got == want, lambda: (s.text(), got[:1500] if got else got))
    count[0] = 0
    ok = until(s, "docx -w /media/fd0/c.md /tmp/w.docx", "w1", 20000)
    print("      (written in %.0f s)" % (count[0] / 50.0))
    ok = ok and until(s, "docx /tmp/w.docx /tmp/w.md", "w2", 20000)
    ok = ok and until(s, "cp /tmp/w.docx /media/fd0/w.doc; cp /tmp/w.md /media/fd0/w.out", "w3")
    check("in LinCPC, docx -w and docx again", ok, s.text)
    data = get("w.doc")
    back = get("w.out")
    if data:
        written("in LinCPC", data.rstrip(b"\x1a"), back.rstrip(b"\xe5").rstrip(b"\x1a") if back else b"")
    ok = until(s, "ls /tmp", "t1")
    check("the files of /tmp it used are gone", ok and not any("docx" in r and r.strip().endswith(
        (".x", ".l", ".o")) for r in s.screen()), s.text)


def main():
    work = tempfile.mkdtemp(prefix="docxtest")
    wd, wdwant = word()
    big, bigwant, size = large()
    print("      (the large document: %d bytes, its text %d bytes of XML)" % (len(big), size))
    on_pc(work, wd, wdwant, big, bigwant)
    if "--pc" not in sys.argv:
        os.makedirs(BUILD, exist_ok=True)
        on_cpc(work, wd, wdwant, big, bigwant)
    shutil.rmtree(work, ignore_errors=True)
    print("docx: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
