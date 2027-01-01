#!/usr/bin/env python3
"""The web through the bridge (bridge/LinCPC.Bridge/Reader, plan items 228 and 253) on this PC: https pages made simple and
pictures made the bytes of a CPC's screen. The web is a server of this test, with a certificate it made itself: nothing is
asked of the network outside this machine.

    python3 tests/reader.py         (make test-reader; it needs the .NET 10 SDK, openssl and Pillow)
"""
import http.server, io, os, re, shutil, socket, ssl, struct, subprocess, sys, threading, time, zlib

try:
    from PIL import Image
except ImportError:
    Image = None                        # (live.py uses this file too, and no pictures)

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from webrig import ROOT, Bridge

bad = 0
INKS = [25, 0, 15, 2]
LEVEL = (0, 128, 255)


def check(what, ok, show=None):
    global bad
    print(("ok:   " if ok else "FAIL: ") + what)
    if not ok:
        bad += 1
        if show is not None:
            print("      " + str(show() if callable(show) else show)[:1800])


def rgb(c):
    return LEVEL[c // 3 % 3], LEVEL[c // 9], LEVEL[c % 3]


def pens(d):
    """a picture as the site gives it: its mode, its lines of pens, and the colours of the pens"""
    kind, wb, h = d[1:2], d[2], d[3]
    at, ink = (16, INKS + list(d[4:16])) if kind == b"0" else (4, INKS)
    out = []
    for y in range(h):
        row = []
        for v in d[at + y * wb:at + (y + 1) * wb]:
            for k in range({b"0": 2, b"P": 4, b"2": 8}[kind]):
                if kind == b"P":
                    row.append((v >> 7 - k & 1) | (v >> 3 - k & 1) << 1)
                elif kind == b"2":
                    row.append(v >> 7 - k & 1)
                else:
                    q = v << k
                    row.append((q >> 7 & 1) | (q >> 3 & 1) << 1 | (q >> 5 & 1) << 2 | (q >> 1 & 1) << 3)
        out.append(row)
    assert len(d) == at + wb * h, (len(d), wb, h)
    return {b"0": 0, b"P": 1, b"2": 2}[kind], out, ink


def view():
    """a picture with something to see: the sun over hills and a sea"""
    im = Image.new("RGB", (400, 260))
    for y in range(260):
        for x in range(400):
            hill = 150 - 40 * abs((x + 60) % 260 - 130) // 130
            c = (60 + y, 120 + y // 2, 255) if y < hill else (30, 150 - (y - hill) // 2, 40) if y < 170 else (20, 60 + (x * 7 + y * 13) % 40, 190)
            if (x - 300) ** 2 + (y - 60) ** 2 < 900:
                c = (255, 230, 40)
            im.putpixel((x, y), c)
    return im


def file(im, kind, **more):
    b = io.BytesIO()
    im.save(b, kind, **more)
    return b.getvalue()


NEWS = """<!DOCTYPE html><html><head><title>News &amp; more</title><style>p { color: red }</style><script>var secret = 1;</script></head><body>
<nav><a href="/one">Menu one</a> <a href="/two">Menu two</a></nav>
<div class="cookie-banner">We love cookies</div>
<article><h1>A headline</h1><p>The <b>first</b> paragraph \u2013 with \u201cquotes\u201d, caf\u00e9 and \u20ac5. %s</p>
<p>A <a href="sub/page?x=1&amp;y=2">link</a>, <a href="//other.example/a">another</a>, <a href="mailto:a@b.example">mail</a> and <a href="#top">none</a>.</p>
<ul><li>one<li><p>two</p></ul>
<figure><img src="tiny.png" width="1" height="1"><img srcset="small.png 200w, middle.png 400w, large.png 1600w" src="large.png" alt="A view"></figure>
<table><tr><th>Name<th>Size</tr><tr><td>CPC</td><td>128K</td></tr></table>
<form action="/find"><input name="q"><input type="hidden" name="h" value="7"></form>
<form method="post" action="/buy"><input name="card"><input type="submit" value="Buy"></form>
<p style="display:none">Hidden words</p><p>\u0393\u03b5\u03b9\u03ac \u03c3\u03bf\u03c5. \u041f\u0440\u0438\u0432\u0435\u0442. \u4f60\u597d</p></article>
<footer>Copyright for ever</footer></body></html>""" % ("Words enough to be a page. " * 30)

GREEK = "<html><head><title>\u03a4\u03af\u03c4\u03bb\u03bf\u03c2</title></head><body><p>\u039a\u03b1\u03bb\u03b7\u03bc\u03ad\u03c1\u03b1 \u03ba\u03cc\u03c3\u03bc\u03b5</p></body></html>"


def pair(folder):
    """a key and its certificate, which nobody has signed (where there is no openssl, Windows: those that lie there)"""
    key, cert = os.path.join(folder, "key.pem"), os.path.join(folder, "cert.pem")
    if shutil.which("openssl") or not os.path.exists(cert):
        subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-keyout", key, "-out", cert, "-days", "2", "-subj", "/CN=localhost"],
                       check=True, stderr=subprocess.DEVNULL)
    return key, cert


class Web:
    """the web: over https at one port, over http at another"""

    def __init__(self, folder):
        self.asked = []
        outer = self
        long = "".join("<p>Paragraph %d of the long page. %s <a href='/n/%d'>n%d</a></p>\n" % (i, "It goes on and on. " * 8, i, i) for i in range(400))
        turned = Image.new("RGB", (60, 30), (0, 0, 0))              # as a telephone held upright keeps it: turned by 90 degrees
        turned.paste((255, 255, 255), (0, 0, 20, 30))
        exif = Image.Exif()
        exif[0x0112] = 6
        steps = Image.new("L", (80, 20))
        for x in range(80):
            for y in range(20):
                steps.putpixel((x, y), (x // 20) * 85)
        glass = Image.new("RGBA", (40, 40), (0, 0, 0, 0))
        glass.paste((0, 0, 0, 255), (10, 10, 30, 30))
        colours = Image.new("RGB", (120, 20))
        self.used = [26, 6, 18, 2, 24, 13, 8, 20, 4, 16, 0, 25]
        for k, c in enumerate(self.used):
            colours.paste(rgb(c), (k * 10, 0, k * 10 + 10, 20))
        big = struct.pack(">IIBBBBB", 30000, 30000, 8, 2, 0, 0, 0)
        chunk = lambda n, b: struct.pack(">I", len(b)) + n + b + struct.pack(">I", zlib.crc32(n + b))
        html = "text/html; charset=utf-8"
        self.files = {
            "/": (html, NEWS.encode()), "/view": (html, b"<title>View</title><p><img src=middle.png alt='A view'><p>" + b"Under it. " * 40), "/long": (html, ("<title>Long</title><body><main>" + long + "</main>").encode()),
            "/greek1": ("text/html; charset=windows-1253", GREEK.encode("cp1253")), "/greek2": ("text/html", GREEK.replace("<head>", '<head><meta charset="iso-8859-7">').encode("iso-8859-7")),
            "/links": (html, ("<p>%s</p>" % ("words " * 60) + "<a href='/deep?%s'>deep</a>" % ("a=%CE%B1&" * 60)).encode()),
            "/notes.txt": ("text/plain; charset=utf-8", "one < two\n\tthree & four\n".encode() + b"line\n" * 9000), "/a.zip": ("application/zip", b"PK" + bytes(5000)),
            "/code": (html, b"<title>Code</title><h1>Code</h1><p>" + b"Words of the page. " * 30 + b"<pre><code><div>one<br></div><div>  two<br></div><div><br></div><div>three<br></div></code></pre>"
                      b"<pre><span>one\n</span><span>  two\n</span>\nthree\n</pre><pre>one<br>  two<br><br>three</pre><ul><li></li></ul><p>The end"),
            "/data.json": ("application/json", b'{"a": 1}'), "/app": (html, b"<title>App</title><meta name=description content='What it is'><body><div id=root></div><script src=x.js></script>"),
            "/steps.png": ("image/png", file(steps, "PNG")), "/steps.webp": ("image/webp", file(steps.convert("RGB"), "WEBP", lossless=True)), "/steps.gif": ("image/gif", file(steps, "GIF")),
            "/glass.png": ("image/png", file(glass, "PNG")), "/turned.jpg": ("image/jpeg", file(turned, "JPEG", quality=95, exif=exif)),
            "/colours.png": ("image/png", file(colours, "PNG")), "/middle.png": ("image/png", file(view(), "PNG")), "/wide.jpg": ("image/jpeg", file(Image.effect_noise((1600, 900), 60).convert("RGB"), "JPEG")),
            "/bomb.png": ("image/png", b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", big) + chunk(b"IDAT", zlib.compress(bytes(1000))) + chunk(b"IEND", b"")),
            "/broken.png": ("image/png", b"\x89PNG\r\n\x1a\n" + bytes(300)), "/huge": (html, b"<p>" + b"x" * (7 << 20)),
        }

        class H(http.server.BaseHTTPRequestHandler):
            def log_message(self, *a):
                pass

            def do_GET(self):
                outer.asked.append((self.path, dict(self.headers)))
                path = self.path.split("?")[0]
                to = {"/moved": "/greek1", "/round": "/round", "/tofile": "file:///etc/passwd", "/away": "http://127.0.0.1:%d/plain" % outer.port}.get(path)
                if to:
                    self.send_response(302)
                    self.send_header("Location", to)
                    self.send_header("Set-Cookie", "a=b")
                    self.end_headers()
                    return
                if path == "/slow":
                    time.sleep(25)
                kind, body = outer.files.get(path) or ("text/html", b"<title>Lost</title><p>We do not have <b>that</b> page, sorry.")
                if path in ("/deep", "/find", "/plain"):
                    kind, body = "text/html", ("<title>%s</title><p>You asked for %s" % (path[1:], self.path.replace("&", "&amp;"))).encode()
                self.send_response(200 if path in outer.files or path in ("/deep", "/find", "/plain") else 404)
                self.send_header("Content-Type", kind)
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                try:
                    self.wfile.write(body)
                except OSError:
                    pass

        key, cert = pair(folder)
        self.servers = [http.server.ThreadingHTTPServer(("127.0.0.1", 0), H) for _ in range(2)]
        c = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        c.load_cert_chain(cert, key)
        self.servers[0].socket = c.wrap_socket(self.servers[0].socket, server_side=True)
        self.tls, self.port = (s.server_address[1] for s in self.servers)
        for s in self.servers:
            s.handle_error = lambda *a: None
            threading.Thread(target=s.serve_forever, daemon=True).start()


class Reader:
    def __init__(self, bridge, source="127.0.0.1"):
        self.a, self.source = bridge, source
        self.status, b = bridge.ask("/api/web/pass", b"", source=source)
        self.pass_ = b.decode().strip()

    def get(self, path, wish=" 1 56 25 0 15 2", pass_=None, source=None):
        path = path if path.startswith("/api/") else "/api/web/" + path
        return self.a.ask(path, headers={"Pass": (self.pass_ if pass_ is None else pass_) + wish}, source=source or self.source)

    def page(self, path):
        s, d = self.get(path)
        return s, d.decode()


def main():
    folder = os.path.join(ROOT, "build", "webreader")
    os.makedirs(folder, exist_ok=True)
    web = Web(folder)
    S, H = "s/127.0.0.1:%d" % web.tls, "h/127.0.0.1:%d" % web.port
    with Bridge(os.path.join(folder, "bridge"), env=dict(Reader__Anywhere="true", Reader__PerMinute="1000")) as site:
        r = Reader(site)
        check("a pass, for whoever asks from this network", r.status == 200 and re.fullmatch(r"[a-z2-9]{20}", r.pass_), (r.status, r.pass_))
        strange = [dict(Origin="http://evil.example"), {"Sec-Fetch-Site": "cross-site"}, dict(Host="evil.example:%d" % site.port)]
        check("not for a page of somebody's in a browser here, by its own name or by another", [site.ask("/api/web/pass", b"", h)[0] for h in strange] == [403] * 3)
        check("by this PC's names it is found", [site.ask("/api/bridge", headers=dict(Host=h))[0] for h in ("localhost", "192.168.1.7:6128", socket.gethostname().upper() + ":1", socket.gethostname() + ".local")] == [200] * 4)
        check("nothing is fetched without it, with a wrong one, or from another address", r.get(S + "/", pass_="")[0] == 401 and r.get(S + "/", pass_="a" * 20)[0] == 401 and r.get(S + "/", source="127.0.0.2")[0] == 401 and not web.asked)

        # ---- a page
        s, t = r.page(S + "/")
        check("a page over https: its title, its headline, its text, in the letters of the CPC", s == 200 and "<title>News &amp; more</title>" in t
              and "<h1>A headline" in t and 'The first paragraph - with &quot;quotes&quot;, caf' in t and "EUR5" in t and "\u0393\u03b5\u03b9\u03ac \u03c3\u03bf\u03c5" in t and "Privet" in t, t)
        check("no letter that the CPC's font has not", all(c == "\n" or 32 <= ord(c) < 127 or 0x386 <= ord(c) <= 0x3CE for c in t), lambda: sorted(set(c for c in t if ord(c) > 126)))
        check("no scripts, styles, menus, offers, footers, hidden words", not any(w in t for w in ("secret", "color", "Menu one", "cookies", "Copyright", "Hidden")), t)
        check("its links lead through the bridge again, the others are text", 'href="/api/web/%s/sub/page?x=1&amp;y=2">link</a>' % S in t
              and 'href="/api/web/s/other.example/a">another</a>' in t and "mail and none" in t, t)
        check("the picture that is wide enough and no wider, by the bridge too; no dots", 'src="/api/web/i%s/middle.png" alt="A view"' % S in t and "tiny" not in t, t)
        check("lists and tables", "<li>one" in t and "<li>two" in t and "<tr><td>Name<td>Size" in t and "<tr><td>CPC<td>128K" in t, t)
        check("a form that asks, with a button; none that sends more", 'action="/api/web/%s/find"' % S in t and 'type="hidden" name="h" value="7"' in t and "submit" in t and "card" not in t, t)
        check("a form's answer", "You asked for /find?q=a+b&amp;h=7" in r.page(S + "/find?q=a+b&h=7")[1])
        check("the whole page on wish", '"/api/web/S/127.0.0.1:%d/">With its menus' % web.tls in t and all(w in r.page("S" + S[1:] + "/")[1] for w in ("Menu one", "Copyright", "Its text alone")), t[-300:])
        check("http as well", r.page(H + "/")[1].count("A headline") == 1)
        h = web.asked[0][1]
        check("the page's server hears of the bridge, not of the Amstrad", "LinCPC-bridge" in h["User-Agent"] and not any(k in h for k in ("Pass", "Cookie", "X-Forwarded-For", "traceparent")), h)
        check("Greek of the old kinds, as the server or the page says", all("\u039a\u03b1\u03bb\u03b7\u03bc\u03ad\u03c1\u03b1 \u03ba\u03cc\u03c3\u03bc\u03b5" in r.page(S + p)[1] for p in ("/greek1", "/greek2")), lambda: r.page(S + "/greek2"))

        # ---- long ones
        parts, at = [], S + "/long"
        while at:
            s, t = r.page(at)
            parts.append(t)
            m = re.search(r'<a href="([^"]+)">Next part', t)
            at = m and m[1]
        whole = "".join(parts)
        check("a long page comes in parts (%d), each some seconds of the Amstrad's" % len(parts), len(parts) > 4 and all(len(p) < 16500 and p.count("<a ") <= 95 for p in parts), [(len(p), p.count("<a ")) for p in parts])
        check("with all of it, in order", [int(n) for n in re.findall(r"Paragraph (\d+) of", whole)] == list(range(400)))
        check("the server is asked once for all parts", sum(p == "/long" for p, _ in web.asked) == 1)
        s, t = r.page(S + "/links")
        link = re.search(r'href="([^"]+)">deep', t)[1]
        check("an address of hundreds of letters is a short one here", len(link) < 120, link)
        check("and leads there", ("You asked for /deep?" + "a=%CE%B1&amp;" * 60) in r.page(link)[1], r.page(link))
        check("one that is not known any more says so", (lambda x: x[0] == 404 and "too old" in x[1])(r.page("s-aaaabbbbcccc/x.example/")))

        # ---- what is no page
        s, t = r.page(S + "/notes.txt")
        check("text as it stands", s == 200 and "<pre>one &lt; two\n    three &amp; four\n" in t and "Next part" in t, t[:400])
        s, t = r.page(S + "/code")
        check("the text of a program in lines, however the page makes them; an empty list is none", t.count("<pre>one\n  two\n\nthree</pre>") == 3 and "<ul>" not in t, t)
        check("what programs read, as text", "{&quot;a&quot;: 1}" in r.page(S + "/data.json")[1])
        for what, path, words in (("a file", "/a.zip", "no page but a file"), ("a page that is a program", "/app", "What it is"), ("a page that is not there: its words", "/none", "We do not have that page"),
                                  ("round and round", "/round", "without an end"), ("a redirect to a file here", "/tofile", "Only http and https"), ("one of 7 MB", "/huge", "too large"), ("one that does not come", "/slow", "too long")):
            s, t = r.page(S + path)
            check("%s: said in words" % what, words in t and "<title>" in t, (s, t[:500]))
        check("a host that is none, a port where nobody is", "no such host" in r.page("s/no-such-host.invalid/")[1] and "does not answer" in r.page("h/127.0.0.1:1/")[1], (r.page("s/no-such-host.invalid/"), r.page("h/127.0.0.1:1/")))
        check("one that has moved", "\u039a\u03b1\u03bb\u03b7\u03bc\u03ad\u03c1\u03b1" in r.page(S + "/moved")[1] and "asked for /plain" in r.page(S + "/away")[1])
        check("no cookie goes back", not any("Cookie" in h for _, h in web.asked))
        check("no address: refused", [r.get(p)[0] for p in ("x/a.example/", "s/", "s/user:secret@a.example/", "s4444/a.example/")] == [404] * 4)

        # ---- pictures
        want = lambda n, mode, cols=56: r.get("i" + S + n, " %d %d %s" % (mode, cols, " ".join(map(str, INKS))))
        for n in ("/steps.png", "/steps.webp", "/steps.gif"):
            s, d = want(n, 1)
            m, p, _ = pens(d)
            check("%s: four greys are the four pens, by their light" % n[1:], s == 200 and m == 1 and len(p) == 20 and all([l[x] for x in (5, 25, 45, 65)] == [1, 3, 2, 0] for l in p), lambda: p[:3])
        m, p, _ = pens(want("/steps.png", 2)[1])
        check("Mode 2: twice the pixels, two pens, more of the light one from step to step", m == 2 and len(p[0]) == 160
              and (lambda n: n[0] < 40 < n[1] < n[2] < 780 < n[3])([sum(v == 0 for l in p for v in l[k * 40:k * 40 + 40]) for k in range(4)]), lambda: [sum(v == 0 for l in p for v in l[k * 40:k * 40 + 40]) for k in range(4)])
        s, d = want("/colours.png", 0)
        m, p, ink = pens(d)
        check("Mode 0: a picture in twelve of the CPC's colours is in just those", m == 0 and all(ink[p[y][k * 5 + x]] == c for k, c in enumerate(web.used) for y in (3, 10, 16) for x in (1, 2, 3)), lambda: ([ink[v] for v in p[10]], ink))
        m, p, _ = pens(want("/glass.png", 1)[1])
        check("what is transparent is the paper", all(v == 0 for v in p[2] + p[37]) and p[20][20] == 1 and p[20][2] == 0, lambda: p[20])
        m, p, _ = pens(want("/turned.jpg", 1)[1])
        check("a photograph stands as it was taken: 30 pixels by 60, its light part on top", len(p) == 60 and len(p[0]) == 32 and set(p[8][:30]) == {0} and set(p[40][:30]) == {1}, lambda: (len(p), len(p[0]), p[8], p[40]))
        for mode, cols, wb in ((1, 56, 56), (1, 30, 30), (0, 35, 70), (0, 20, 40), (2, 75, 75)):
            s, d = want("/wide.jpg", mode, cols)
            check("a large one fits: Mode %d, %d columns" % (mode, cols), s == 200 and d[2] <= wb and (d[2] >= wb - 4 or d[3] == 133) and 60 <= d[3] <= 133, (s, d[:4]))
        check("one that would fill the memory, one that is damaged, one that is none", [want(n, 1) for n in ("/bomb.png", "/broken.png", "/none")]
              == [(502, b"The picture is too large.\n"), (502, b"No picture that can be shown.\n"), (502, b"The server says 404 Not Found.\n")], lambda: [want(n, 1) for n in ("/bomb.png", "/broken.png", "/none")])
        n = len(web.asked)
        want("/steps.png", 1)
        check("the same one again is not fetched again", len(web.asked) == n)
        # nearer (plan item 242): 80 pixels of four greys, four dots a pixel; which part it was stands behind the lines
        def near(n, z, x, y, mode=1, cols=56):
            s, d = r.get("i" + S + n, " %d %d %s %d %d %d" % (mode, cols, " ".join(map(str, INKS)), z, x, y))
            m, p, _ = pens(d[:-9])
            return p, struct.unpack("<B4h", d[-9:])
        n = len(web.asked)
        p, v = near("/steps.png", 0, 512, 0)
        q, w = near("/steps.png", 2, 0, 0)
        z, u = near("/steps.png", 9, 1024, 9999)
        check("a picture as it is, and which part of it that is", v == (0, 512, 128, 1024, 256) and p == pens(want("/steps.png", 1)[1])[1], lambda: (v, p[:2]))
        check("nearer at its left end: the greys as bands of 80 dots", w == (2, 358, 128, 717, 256) and len(q) == 80 and all([l[x] for x in (5, 75, 85, 155, 165, 220)] == [1, 1, 3, 3, 2, 2] for l in q[4:76]), lambda: (w, len(q), q[10]))
        check("at its right end, no nearer than that and no further", u == (2, 666, 128, 717, 256) and all([l[x] for x in (5, 60, 70, 135, 150, 220)] == [3, 3, 2, 2, 0, 0] for l in z[4:76]), lambda: (u, z[10]))
        check("in the other modes too", len(near("/steps.png", 2, 0, 0, 2)[0][0]) == 448 and len(near("/steps.png", 2, 0, 0, 0, 35)[0][0]) == 140, lambda: (len(near("/steps.png", 2, 0, 0, 2)[0][0]), len(near("/steps.png", 2, 0, 0, 0, 35)[0][0])))
        check("the server is not asked for it again each time", len(web.asked) == n, len(web.asked) - n)
        import urllib.request
        q = urllib.request.Request(site.url + "/api/web/" + S + "/steps.png", headers={"Pass": r.pass_ + " 1 56 25 0 15 2"})
        check("a page that turns out to be a picture says what it is", urllib.request.urlopen(q).headers["Content-Type"].startswith("image/"))
        log = site.said()
        check("nothing went wrong inside, and nobody can read there what was read", "fail:" not in log and "Exception" not in log and "/deep" not in log and str(web.tls) not in log, log[-1500:])

    # ---- as it stands on the internet
    with Bridge(os.path.join(folder, "bridge"), env=dict(Reader__PerMinute="30")) as site:
        r = Reader(site)
        n = len(web.asked)
        no = [r.page(p) for p in (H + "/", "h/127.0.0.1/", "h/localhost/", "h/10.0.0.1/", "h/192.168.1.1/", "h/172.20.0.1/", "h/169.254.169.254/latest/meta-data", "h/[::1]/", "h/[::ffff:127.0.0.1]/",
                                  "h/0.0.0.0/", "h/2130706433/", "h/0x7f.1/", "h/100.64.0.1/", "h/[fe80::1]/", "h/[fd00::1]/", "h/[64:ff9b::7f00:1]/", "h/[2002:7f00:1::]/")]
        check("the PC itself and its network are not for reading", all(s == 502 and ("public internet" in t or "usual ports" in t) for s, t in no) and len(web.asked) == n,
              lambda: [(s, t[-160:]) for s, t in no if "public internet" not in t and "usual ports" not in t])
        got = [r.page("h/127.0.0.1/")[0] for _ in range(20)]
        check("so many in a minute and no more", got[:13] == [502] * 13 and got[13:] == [429] * 7, got)
    with Bridge(os.path.join(folder, "bridge"), "--no-pages") as site:
        check("--no-pages: no pass, no pages, and it says so", site.ask("/api/web/pass", b"")[0] == 404 and site.ask("/api/web/h/a.example/")[0] == 404 and site.ask("/api/bridge") == (200, b"LinCPC Bridge 2.1\nmaps\nend\n"), site.ask("/api/bridge"))
    print("reader: all ok" if not bad else "reader: %d FAILED" % bad)
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
