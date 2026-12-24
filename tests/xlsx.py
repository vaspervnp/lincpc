#!/usr/bin/env python3
"""Test xlsx (sdk/desk/xlsx.cpp, plan item 96): a workbook's cells as lines, and lines as a workbook.

    python3 tests/xlsx.py        (or: make test-xlsx)

The workbooks are made here the way Excel makes them (deflated, shared strings, styles, rich text,
shared formulas, a prefix on the tags, a cell without its name) and one large one (its sheet more than
64K of XML, deflate's copies from up to 32K back). On the PC (g++, with the sanitizers) and in the
headless emulator (512K) the cells must be what the test put in; then a workbook written by xlsx -w
must be a zip Python reads, with the cells in its sheet, and xlsx must read it back as it was given.
With LibreOffice (soffice) on the PC, it must open what was written, and compute its formulas.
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


MAIN = "http://schemas.openxmlformats.org/spreadsheetml/2006/main"
REL = "http://schemas.openxmlformats.org/officeDocument/2006/relationships"


def esc(s):
    return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;").replace('"', "&quot;")


def book(sheet, strings, stored=False, level=9):
    """A workbook as Excel writes one: the sheet's <sheetData> and the shared strings' <si> given."""
    parts = {
        "[Content_Types].xml": '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>\r\n<Types xmlns='
        '"http://schemas.openxmlformats.org/package/2006/content-types"><Default Extension="rels" ContentType='
        '"application/vnd.openxmlformats-package.relationships+xml"/><Default Extension="xml" ContentType='
        '"application/xml"/><Override PartName="/xl/workbook.xml" ContentType="application/vnd.openxmlformats-'
        'officedocument.spreadsheetml.sheet.main+xml"/><Override PartName="/xl/worksheets/sheet1.xml" '
        'ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml"/><Override '
        'PartName="/xl/worksheets/sheet2.xml" ContentType="application/vnd.openxmlformats-officedocument.'
        'spreadsheetml.worksheet+xml"/></Types>',
        "_rels/.rels": '<?xml version="1.0"?><Relationships xmlns="http://schemas.openxmlformats.org/package/'
        '2006/relationships"><Relationship Id="rId1" Type="%s/officeDocument" Target="xl/workbook.xml"/>'
        '</Relationships>' % REL,
        "xl/workbook.xml": '<?xml version="1.0"?><workbook xmlns="%s" xmlns:r="%s"><sheets><sheet name="One" '
        'sheetId="1" r:id="rId1"/><sheet name="Two" sheetId="2" r:id="rId2"/></sheets></workbook>' % (MAIN, REL),
        "xl/_rels/workbook.xml.rels": '<?xml version="1.0"?><Relationships xmlns="http://schemas.openxmlformats.'
        'org/package/2006/relationships"><Relationship Id="rId1" Type="%s/worksheet" Target="worksheets/sheet1.'
        'xml"/><Relationship Id="rId2" Type="%s/worksheet" Target="worksheets/sheet2.xml"/></Relationships>'
        % (REL, REL),
        "xl/styles.xml": '<?xml version="1.0"?><styleSheet xmlns="%s"><numFmts count="0"/></styleSheet>' % MAIN,
        "xl/worksheets/sheet2.xml": '<?xml version="1.0"?><worksheet xmlns="%s"><sheetData><row r="1"><c r="A1">'
        '<v>99</v></c></row></sheetData></worksheet>' % MAIN,
        "xl/worksheets/sheet1.xml": '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>\r\n<worksheet '
        'xmlns="%s" xmlns:r="%s"><dimension ref="A1:D9"/><sheetViews><sheetView workbookViewId="0"/>'
        '</sheetViews><sheetData>%s</sheetData><pageMargins left="0.7" right="0.7"/></worksheet>'
        % (MAIN, REL, sheet),
    }
    if strings is not None:
        parts["xl/sharedStrings.xml"] = '<?xml version="1.0"?><sst xmlns="%s" count="%d" uniqueCount="%d">%s' \
            '</sst>' % (MAIN, len(strings), len(strings), "".join(strings))
    b = io.BytesIO()
    with zipfile.ZipFile(b, "w", zipfile.ZIP_STORED if stored else zipfile.ZIP_DEFLATED, compresslevel=level) as z:
        for name in sorted(parts, key=lambda n: (n != "[Content_Types].xml", n)):
            z.writestr(name, parts[name])
    return b.getvalue()


def excel(level=9):
    """Excel's ways: what it writes, and what xlsx must make of it (level 0: deflate's stored blocks)."""
    strings = ["<si><t>Item</t></si>", "<si><t>Price &amp; tax</t></si>",
               '<si><r><t xml:space="preserve">Rich </t></r><r><rPr><b/><sz val="11"/></rPr><t>text</t></r></si>',
               "<si><t>12</t></si>", "<si><t>=not a formula</t></si>",
               "<si><t>καλά</t><rPh sb=\"0\" eb=\"1\"><t>yomi</t></rPh></si>",
               "<si><t>&lt;tag&gt; &#65;&#x42;</t></si>", "<si><t/></si>", "<si><t>TRUE</t></si>"]
    sheet = ('<row r="1" spans="1:4"><c r="A1" t="s"><v>0</v></c><c r="B1" s="1" t="s"><v>1</v></c>'
             '<c r="C1" t="s"><v>2</v></c><c r="D1" t="s"><v>3</v></c></row>'
             '<row r="2"><c r="A2" t="s"><v>4</v></c><c r="B2"><v>1.5</v></c><c r="C2"><v>4</v></c>'
             '<c r="D2"><f>B2*C2</f><v>6</v></c></row>'
             '<row r="3"><c r="A3" t="s"><v>5</v></c><c r="B3"><v>2.25</v></c><c r="C3"><v>1E-3</v></c>'
             '<c r="D3"><f t="shared" ref="D3:D4" si="0">B3*C3+(A1&lt;&gt;"")</f><v>3.00225</v></c></row>'
             '<row r="4"><c r="A4" t="s"><v>6</v></c><c r="B4"><v>-7</v></c><c r="C4" t="b"><v>1</v></c>'
             '<c r="D4"><f t="shared" si="0"/><v>-7.007</v></c></row>'
             '<row r="5"><c r="A5" t="s"><v>7</v></c><c r="B5" t="e"><v>#DIV/0!</v></c>'
             '<c r="C5" t="str"><f>A1&amp;"!"</f><v>Item!</v></c><c r="D5" t="inlineStr"><is><t>inline</t></is>'
             '</c></row>'
             '<x:row r="6"><x:c s="3"><x:v>10</x:v></x:c><x:c><x:v>20</x:v></x:c><x:c r="D6" t="s"><x:v>8</x:v>'
             '</x:c><x:c r="E6"/></x:row>'
             '<row r="12"><c r="AB12"><v>3</v></c></row>')
    want = ["A1\tItem", "B1\tPrice & tax", "C1\tRich text", "D1\t'12",
            "A2\t'=not a formula", "B2\t1.5", "C2\t4", "D2\t=B2*C2\t6",
            "A3\tκαλά", "B3\t2.25", "C3\t1E-3", 'D3\t=B3*C3+(A1<>"")\t3.00225',
            "A4\t<tag> AB", "B4\t-7", "C4\tTRUE", "D4\t-7.007",
            "B5\t#DIV/0!", 'C5\t=A1&"!"\tItem!', "D5\tinline",
            "A6\t10", "B6\t20", "D6\t'TRUE",
            "AB12\t3"]
    return book(sheet, strings, level=level), "\n".join(want).encode("utf-8") + b"\n"


def large():
    """A sheet of more than 64K of XML, its strings and numbers drawn so that deflate copies from far back."""
    rnd = random.Random(96)
    words = ["".join(rnd.choice("abcdefghijklmnopqrstuvwxyz") for _ in range(rnd.randint(3, 9))) for _ in range(300)]
    strings, sheet, want = [], [], []
    for r in range(1, 451):
        cells = []
        for c in "ABCD":
            ref = "%s%d" % (c, r)
            k = rnd.random()
            if k < 0.4:
                s = " ".join(rnd.choice(words) for _ in range(rnd.randint(1, 5)))
                strings.append("<si><t>%s</t></si>" % esc(s))
                cells.append('<c r="%s" s="2" t="s"><v>%d</v></c>' % (ref, len(strings) - 1))
                want.append("%s\t%s" % (ref, s))
            elif k < 0.8:
                v = str(rnd.randint(-99999, 999999))
                cells.append('<c r="%s" s="1"><v>%s</v></c>' % (ref, v))
                want.append("%s\t%s" % (ref, v))
            else:
                f = "SUM(A%d:C%d)*%d" % (r, r, rnd.randint(1, 9))
                cells.append('<c r="%s" s="1"><f>%s</f><v>0</v></c>' % (ref, f))
                want.append("%s\t=%s\t0" % (ref, f))
        sheet.append('<row r="%d" spans="1:4" x14ac:dyDescent="0.25">%s</row>' % (r, "".join(cells)))
    data = book("".join(sheet), strings)
    size = zipfile.ZipFile(io.BytesIO(data)).getinfo("xl/worksheets/sheet1.xml").file_size
    return data, ("\n".join(want) + "\n").encode(), size


CELLS = ("A1\tName\nB1\tAmount\nC1\t'=literal\n"
         "A2\tBread & butter\nB2\t2.5\nC2\t=B2*2\t5\n"
         "A3\t<milk>\nB3\t1.25\nC3\t=B3*2\t2.5\n"
         'A4\tTotal\nB4\t=SUM(B2:B3)\t3.75\nC4\t=A1&"s"\tNames\nD4\tTRUE\n'
         "A5\t'12\nB5\t=1/0\t#DIV/0!\nZ9\t-0.5\n")


def sheet_cells(data):
    """What a workbook's first sheet holds, cell by cell: (ref, type, formula, value, inline text)."""
    x = zipfile.ZipFile(io.BytesIO(data)).read("xl/worksheets/sheet1.xml").decode()
    out = []
    for m in re.finditer(r'<c r="([A-Z]+\d+)"( t="(\w+)")?>(.*?)</c>', x):
        body = m.group(4)
        f = re.search(r"<f>(.*?)</f>", body)
        v = re.search(r"<v>(.*?)</v>", body)
        t = re.search(r"<t[^>]*>(.*?)</t>", body)
        un = lambda g: g.group(1).replace("&lt;", "<").replace("&gt;", ">").replace("&quot;", '"').replace("&amp;", "&") if g else None
        out.append((m.group(1), m.group(3), un(f), un(v), un(t)))
    return out


WANT_CELLS = [("A1", "inlineStr", None, None, "Name"), ("B1", "inlineStr", None, None, "Amount"),
              ("C1", "inlineStr", None, None, "=literal"),
              ("A2", "inlineStr", None, None, "Bread & butter"), ("B2", None, None, "2.5", None),
              ("C2", None, "B2*2", "5", None),
              ("A3", "inlineStr", None, None, "<milk>"), ("B3", None, None, "1.25", None),
              ("C3", None, "B3*2", "2.5", None),
              ("A4", "inlineStr", None, None, "Total"), ("B4", None, "SUM(B2:B3)", "3.75", None),
              ("C4", "str", 'A1&"s"', "Names", None), ("D4", "b", None, "1", None),
              ("A5", "inlineStr", None, None, "12"), ("B5", "e", "1/0", "#DIV/0!", None),
              ("Z9", None, None, "-0.5", None)]


def written(what, data, read_back):
    """A workbook xlsx -w wrote: a zip, its cells, and what xlsx reads of it again."""
    try:
        z = zipfile.ZipFile(io.BytesIO(data))
        ok = z.testzip() is None and "xl/workbook.xml" in z.namelist()
    except Exception as e:
        return check("%s: a zip Python reads" % what, False, repr(e))
    check("%s: a zip Python reads, its CRCs right" % what, ok)
    got = sheet_cells(data)
    check("%s: its sheet holds the cells" % what, got == WANT_CELLS, lambda: "\n".join(map(repr, got)))
    check("%s: xlsx reads it back as it was given" % what, read_back == CELLS.encode(), read_back)


def libreoffice(data, work):
    soffice = shutil.which("soffice")
    if not soffice:
        print("      (no LibreOffice: what xlsx wrote is not opened by it)")
        return
    p = os.path.join(work, "lo.xlsx")
    open(p, "wb").write(data)
    subprocess.run([soffice, "--headless", "--convert-to", "csv", "--outdir", work, p], stdout=subprocess.DEVNULL,
                   stderr=subprocess.DEVNULL, timeout=180)
    csv = os.path.join(work, "lo.csv")
    got = [l.rstrip(",") for l in open(csv).read().split("\n")] if os.path.exists(csv) else []
    check("LibreOffice opens what xlsx wrote and computes it", got[:5] == [
        "Name,Amount,=literal", "Bread & butter,2.5,5", "<milk>,1.25,2.5", "Total,3.75,Names,TRUE",
        "12,#DIV/0!"] and got[8] == "," * 25 + "-0.5", "\n".join(got))


# ---- 1. on the PC ----
def on_pc(work, xl, xlwant, big, bigwant):
    exe = os.path.join(work, "xlsx")
    r = subprocess.run(["g++", "-std=c++11", "-funsigned-char", "-Wall", "-Wno-unused-function", "-g",
                        "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined", "-include", "sys/stat.h",
                        "-o", exe, os.path.join(ROOT, "sdk", "desk", "xlsx.cpp")],
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if not check("xlsx.cpp builds cleanly with g++", r.returncode == 0 and "warning" not in r.stdout, r.stdout):
        return
    for name, data, want in (("excel", xl, xlwant), ("large", big, bigwant), ("level0", excel(0)[0], xlwant)):
        p = os.path.join(work, name + ".xlsx")
        open(p, "wb").write(data)
        r = subprocess.run([exe, p], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        check("on the PC, the cells of %s.xlsx" % name, r.returncode == 0 and r.stdout == want and not r.stderr,
              lambda: (r.stdout.decode(errors="replace")[:2000], r.stderr))
    stored = os.path.join(work, "stored.xlsx")
    open(stored, "wb").write(book('<row r="1"><c r="A1"><v>1</v></c></row>', None, stored=True))
    r = subprocess.run([exe, stored], stdout=subprocess.PIPE)
    check("on the PC, a workbook stored, without shared strings", r.stdout == b"A1\t1\n", r.stdout)
    r = subprocess.run([exe, os.path.join(ROOT, "README.md")], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    check("on the PC, a file that is no workbook: refused, with why",
          r.returncode == 1 and b"not a workbook" in r.stderr, r.stderr)
    cells = os.path.join(work, "cells.txt")
    open(cells, "w").write(CELLS)
    out = os.path.join(work, "w.xlsx")
    r = subprocess.run([exe, "-w", cells, out], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    check("on the PC, xlsx -w", r.returncode == 0 and os.path.exists(out), r.stderr)
    back = subprocess.run([exe, out], stdout=subprocess.PIPE).stdout
    written("on the PC", open(out, "rb").read(), back)
    libreoffice(open(out, "rb").read(), work)


# ---- 2. in the emulator ----
def on_cpc(work, xl, xlwant, big, bigwant):
    import cpctest
    import cc as cctest
    py = sys.executable
    subprocess.run([py, "tools/lcc.py", "sdk/desk/xlsx.cpp", "-o", os.path.join(BUILD, "XLSX"), "--pages", "44"],
                   cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
    dsk = os.path.join(work, "x.dsk")
    subprocess.run(["iDSK", dsk, "-n"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
    files = {"XLSX": open(os.path.join(BUILD, "XLSX"), "rb").read(), "A.XLS": xl, "B.XLS": big,
             "C.TXT": CELLS.encode() + b"\x1a" * (-len(CELLS) % 128)}
    for name, data in files.items():
        open(os.path.join(work, name), "wb").write(data)
        subprocess.run(["iDSK", "x.dsk", "-i", name, "-t", "2"], cwd=work, stdout=subprocess.DEVNULL,
                       stderr=subprocess.DEVNULL, check=True)
    if cpctest.disc_free(dsk)[0] < 0:
        sys.exit("FAIL: the test disc is full")
    s = cctest.login(os.path.join(ROOT, "dist", "lincpc.dsk"))
    cctest.swap(s, dsk)
    until = cctest.until
    ok = until(s, "cp /media/fd0/xlsx /usr/bin/xlsx", "i1") and until(s, "chmod 755 /usr/bin/xlsx", "i2")
    ok = ok and until(s, "cp /media/fd0/a.xls /tmp/a.xlsx", "i3") and until(s, "cp /media/fd0/b.xls /tmp/b.xlsx", "i4")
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

    for name, want, frames in (("a", xlwant, 6000), ("b", bigwant, 200000)):
        count[0] = 0
        ok = until(s, "xlsx /tmp/%s.xlsx /tmp/%s.txt" % (name, name), "r" + name, frames)
        print("      (%s read in %.0f s)" % (name, count[0] / 50.0))
        ok = ok and until(s, "cp /tmp/%s.txt /media/fd0/%s.out" % (name, name), "g" + name)
        got = get(name + ".out")
        got = got.rstrip(b"\xe5").rstrip(b"\x1a") if got else got
        check("in LinCPC, the cells of %s" % {"a": "Excel's ways", "b": "the large workbook"}[name],
              ok and got == want, lambda: (s.text(), got[:1500] if got else got))
    count[0] = 0
    ok = until(s, "xlsx -w /media/fd0/c.txt /tmp/w.xlsx", "w1", 20000)
    print("      (written in %.0f s)" % (count[0] / 50.0))
    ok = ok and until(s, "xlsx /tmp/w.xlsx /tmp/w.txt", "w2", 20000)
    ok = ok and until(s, "cp /tmp/w.xlsx /media/fd0/w.xls; cp /tmp/w.txt /media/fd0/w.out", "w3")
    check("in LinCPC, xlsx -w and xlsx again", ok, s.text)
    data = get("w.xls")
    back = get("w.out")
    if data:
        written("in LinCPC", data.rstrip(b"\x1a"), back.rstrip(b"\xe5").rstrip(b"\x1a") if back else b"")
    ok = until(s, "ls /tmp", "t1")
    check("the files of /tmp it used are gone", ok and not any("xlsx" in r and ("." in r) and r.strip().endswith(
        (".x", ".s", ".o")) for r in s.screen()), s.text)


def main():
    work = tempfile.mkdtemp(prefix="xlsxtest")
    xl, xlwant = excel()
    big, bigwant, size = large()
    print("      (the large workbook: %d bytes, its sheet %d bytes of XML)" % (len(big), size))
    on_pc(work, xl, xlwant, big, bigwant)
    if "--pc" not in sys.argv:
        os.makedirs(BUILD, exist_ok=True)
        on_cpc(work, xl, xlwant, big, bigwant)
    shutil.rmtree(work, ignore_errors=True)
    print("xlsx: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
