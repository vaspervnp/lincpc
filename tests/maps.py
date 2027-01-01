#!/usr/bin/env python3
"""The maps of the bridge (bridge/LinCPC.Bridge/Map, plan items 225 and 253), on this PC. In the place of OpenStreetMap stands Osm, a
server of the test's: vector tiles of a small world made up for it, and a search that knows a few places. So nothing
is asked of the real servers, and what is drawn can be said beforehand.

    python3 tests/maps.py           (make test-maps; it needs the .NET 10 SDK)

The world: a sea in the west up to a straight coast, an island in it; a town at the coast with a primary road from west
to east through its middle, a street of its own, a wood, a house; a country and a border.
"""
import http.server, json, math, os, socketserver, struct, sys, threading, time, urllib.error, urllib.parse, urllib.request

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import webrig

ROOT = webrig.ROOT
bad = 0


def check(what, ok, show=None):
    global bad
    print(("ok:   " if ok else "FAIL: ") + what)
    if not ok:
        bad += 1
        if show is not None:
            print("      " + str(show)[:1500])


# ---- the world, in parts of one: x to the east, y to the south
ALL = 1 << 27                           # the map's pixels at zoom 19
TOWN = (9285 * 8192 + 2500, 6460 * 8192 + 4000)     # the town's middle, in those (inside one tile of zoom 14; in Crete)
COAST = TOWN[0] - 1412                  # the sea is west of it
UNIT = 1 / ALL


def near(dx, dy):
    """a place so many pixels of zoom 19 from the town's middle"""
    return ((TOWN[0] + dx) * UNIT, (TOWN[1] + dy) * UNIT)


def scene(z):
    """layer, type, its parts, its tags"""
    out = [("ocean", 3, [[(-.01, -.01), (COAST * UNIT, -.01), (COAST * UNIT, 1.01), (-.01, 1.01), (-.01, -.01)],
                         [near(-6000, -1000), near(-6000, 1000), near(-4000, 1000), near(-4000, -1000), near(-6000, -1000)]], {})]
    out.append(("boundary_labels", 1, [[near(300000, 0)]], dict(name="Χώρα", admin_level=2, way_area=1e12)))
    out.append(("boundaries", 2, [[near(600000, -9e6), near(600000, 9e6)]], dict(admin_level=2, maritime=False)))
    if z >= 5:
        out.append(("streets", 2, [[near(-1000, 0), near(9000, 0)]], dict(kind="primary", rail=False, link=False, tunnel=False)))
    if z >= 4:
        out.append(("place_labels", 1, [[near(0, 900)]], dict(kind="city", name="Πόλη", name_en="Town", population=50000)))
        out.append(("place_labels", 1, [[near(3000, 900)]], dict(kind="village", name="Село", name_en="Village", population=100)))
    if z >= 12:
        out.append(("streets", 2, [[near(600, -1200), near(600, 1200)]], dict(kind="residential", rail=False)))
        out.append(("land", 3, [[near(1500, -1500), near(3000, -1500), near(3000, -500), near(1500, -500), near(1500, -1500)]], dict(kind="forest")))
    if z >= 14:
        out.append(("street_labels", 2, [[near(600, -1200), near(600, 1200)]], dict(kind="residential", name="Οδός Ελιάς")))
        out.append(("buildings", 3, [[near(700, 100), near(800, 100), near(800, 200), near(700, 200), near(700, 100)]], {}))
    return out


# ---- a writer of vector tiles
def varint(n):
    out = bytearray()
    while True:
        out.append(n & 127 | (128 if n > 127 else 0))
        n >>= 7
        if not n:
            return bytes(out)


def field(n, v):
    if isinstance(v, int):
        return varint(n << 3) + varint(v)
    return varint(n << 3 | 2) + varint(len(v)) + v


def value(v):
    if isinstance(v, bool):
        return field(7, int(v))
    if isinstance(v, str):
        return field(1, v.encode())
    if isinstance(v, int):
        return field(5, v)
    return varint(3 << 3 | 1) + struct.pack("<d", v)


zigzag = lambda n: n << 1 if n >= 0 else (-n << 1) - 1


def geometry(kind, parts):
    out, x, y = b"", 0, 0
    for p in parts:
        pts = p[:-1] if kind == 3 else p
        for k, (px, py) in enumerate(pts):
            if k == 0:
                out += varint(1 << 3 | 1)
            elif k == 1:
                out += varint((len(pts) - 1) << 3 | 2)
            out += varint(zigzag(px - x)) + varint(zigzag(py - y))
            x, y = px, py
        if kind == 3:
            out += varint(1 << 3 | 7)
    return out


def tile(z, x, y, extent=4096):
    layers = {}
    n = 1 << z
    lim = lambda v: max(-(1 << 20), min(1 << 20, v))        # (what lies far away needs no exact place)
    for name, kind, parts, tags in scene(z):
        q = [[(lim(round((a * n - x) * extent)), lim(round((b * n - y) * extent))) for a, b in p] for p in parts]
        if kind == 1 and not (-64 <= q[0][0][0] < extent + 64 and -64 <= q[0][0][1] < extent + 64):
            continue
        layers.setdefault(name, []).append((kind, q, tags))
    out = b""
    for name, features in layers.items():
        keys, values, body = [], [], b""
        for kind, q, tags in features:
            t = b""
            for k, v in tags.items():
                if k not in keys:
                    keys.append(k)
                if (type(v), v) not in values:
                    values.append((type(v), v))
                t += varint(keys.index(k)) + varint(values.index((type(v), v)))
            body += field(2, field(2, t) + field(3, kind) + field(4, geometry(kind, q)))
        out += field(3, field(15, 2) + field(1, name.encode()) + body + b"".join(field(3, k.encode()) for k in keys)
                     + b"".join(field(4, value(v)) for _, v in values) + field(5, extent))
    return out


def degrees(x, y):
    """pixels of zoom 19 -> latitude, longitude"""
    return math.degrees(math.atan(math.sinh(math.pi * (1 - 2 * y / ALL)))), x / ALL * 360 - 180


class Osm:
    """OpenStreetMap's tiles and a Nominatim, for the site: what it was asked is in .asked (path, headers, when)"""
    def __init__(self):
        self.asked, self.down, self.broken, self.changed = [], False, False, "Mon, 01 Dec 2025 10:00:00 GMT"
        self.slow, self.now, self.most = 0, 0, 0       # an answer takes so long; so many are at work, and were at most
        osm = self

        class Answer(http.server.BaseHTTPRequestHandler):
            protocol_version = "HTTP/1.1"

            def do_GET(self):
                osm.asked.append((self.path, dict(self.headers), time.time()))
                osm.now += 1
                osm.most = max(osm.most, osm.now)
                time.sleep(osm.slow)
                osm.now -= 1
                p = urllib.parse.urlparse(self.path)
                status, body, more = 200, b"", {}
                if osm.down:
                    status = 503
                elif p.path.startswith("/tiles/"):
                    if self.headers.get("If-Modified-Since") == osm.changed:
                        status = 304
                    else:
                        z, x, y = (int(v) for v in p.path[7:-4].split("/"))
                        body, more = tile(z, x, y), {"Last-Modified": osm.changed}
                        if osm.broken:
                            body = body[:len(body) // 2] + b"\xff" * 20
                elif p.path == "/search":
                    body = json.dumps(osm.places(urllib.parse.parse_qs(p.query))).encode()
                else:
                    status = 404
                self.send_response(status)
                for k, v in more.items():
                    self.send_header(k, v)
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

            def log_message(self, *_):
                pass

        class Server(socketserver.ThreadingMixIn, http.server.HTTPServer):
            daemon_threads = True
        self.server = Server(("127.0.0.1", 0), Answer)
        self.url = "http://127.0.0.1:%d" % self.server.server_address[1]

    def places(self, q):
        """as Nominatim's format=jsonv2 has them"""
        def one(name, kind, x, y, half):
            (n, w), (s, e) = degrees(x - half, y - half), degrees(x + half, y + half)
            lat, lon = degrees(x, y)
            return dict(lat="%.7f" % lat, lon="%.7f" % lon, category="place", type=kind, addresstype=kind, name=name.split(",")[0], display_name=name,
                        boundingbox=["%.7f" % v for v in (s, n, w, e)])
        text = q["q"][0].lower()
        if text in ("πόλη", "town"):
            return [one("Πόλη, Χώρα", "city", TOWN[0], TOWN[1] + 900, 4000)]
        if text == "chania":                    # (a real one, for LIVE=1 of tests/deskmaps.py)
            return [one("Χανιά, Δήμος Χανίων, Κρήτη, Ελλάδα", "city", 76063423, 52928211, 20000), one("Chania, Κρήτη, Ελλάδα", "station", 76063423, 52928211, 900)]
        if text == "all":
            return [one("Πόλη, Χώρα", "city", TOWN[0], TOWN[1] + 900, 4000), one("Село, Χώρα", "village", TOWN[0] + 3000, TOWN[1] + 900, 700),
                    one("Οδός Ελιάς, Πόλη, 731 00, Χώρα", "road", TOWN[0] + 600, TOWN[1], 60)]
        return []

    def settings(self):
        return dict(Map__Tiles=self.url + "/tiles/{z}/{x}/{y}.mvt", Map__Search=self.url + "/search")

    def __enter__(self):
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        return self

    def __exit__(self, *_):
        self.server.shutdown()


# ---- what a map must show
def pens(b, mode):
    """the bytes of a line -> a pen for each of its pixels"""
    if mode == 2:
        return [v >> 7 - n & 1 for v in b for n in range(8)]
    if mode == 1:
        return [(v >> 7 - n & 1) | (v >> 3 - n & 1) << 1 for v in b for n in range(4)]
    return [(v >> 7 - n & 1) | (v >> 3 - n & 1) << 1 | (v >> 5 - n & 1) << 2 | (v >> 1 - n & 1) << 3 for v in b for n in range(2)]


class Map:
    def __init__(self, site):
        self.site = site

    def get(self, path):
        try:
            r = urllib.request.urlopen(self.site.url + "/api/map/" + path, timeout=30)
        except urllib.error.HTTPError as e:
            r = e
        self.headers = r.headers
        return r.status, r.read()

    def ask(self, path):
        """... and again while it is in the site's queue, as the program does"""
        while True:
            s, b = self.get(path)
            if s != 503:
                return s, b
            time.sleep(3)

    def part(self, mode, z, x, y, w=80, h=200, more=""):
        s, b = self.ask("%d/%d/%d/%d/%dx%d%s" % (mode, z, x, y, w, h, more))
        assert s == 200 and len(b) == w * h, (s, b[:80])
        return [b[k * w:k * w + w] for k in range(h)]

    def around(self, mode, z, dx=0, dy=0, w=80, h=200):
        """the part whose middle is so far from the town's, in pixels of zoom 19; and where its corner is, in zoom z's"""
        x = ((TOWN[0] + dx) >> 19 - z) // 4 - w // 2
        y = ((TOWN[1] + dy) >> 19 - z) - h // 2
        return self.part(mode, z, x, y, w, h), x * 4, y


SEA = {1: (0x7, 0xD), 2: (0x88, 0x22)}  # what is ink in a byte of the sea, on even lines and on odd ones


def sea(b, line, mode):
    """is that byte (no coast in it) water?"""
    k = SEA.get(mode)
    return b == (0x77, 0xDD)[line & 1] if mode == 1 else b == k[line & 1] if mode == 2 else pens(bytes([b]), 0) == [5, 5]


def drawing(m):
    print("--- what is drawn")
    for mode in (0, 1, 2):
        rows, x, y = m.around(mode, 16, dx=-1400)
        coast = ((COAST >> 3) - x) // 4
        ok = all(sea(r[c], y + k, mode) for k, r in enumerate(rows) for c in range(coast - 1))
        land = all(r[c] == 0 for r in rows[20:60] for c in range(coast + 2, 70))
        check("mode %d: the sea up to the coast, land behind it" % mode, ok and land and 0 < coast < 80, (coast, rows[0].hex()))
        edge = pens(rows[30], mode)
        per = {0: .5, 1: 1, 2: 2}[mode]
        at = int(((COAST >> 3) - x) * per)
        check("mode %d: the shore is a line, at its place" % mode, edge[at - 1] == {0: 11, 1: 3, 2: 1}[mode] and edge[at] == 0, edge[at - 6:at + 6])
    rows, x, y = m.around(1, 13)
    road = (TOWN[1] >> 6) - y
    at = ((TOWN[0] + 3000 >> 6) - x) // 4
    check("a primary road at zoom 13: orange between two black lines", [rows[road + k][at] for k in (-1, 0, 1)] == [0xF0, 0x0F, 0xF0],
          [rows[road + k][at] for k in range(-3, 4)])
    rows, x, y = m.around(0, 13)
    check("... in mode 0 orange alone", all(rows[road + k][at] == 0x0C for k in (-1, 0, 1)), [hex(rows[road + k][at]) for k in range(-3, 4)])
    rows, x, y = m.around(1, 16, dx=2000, dy=-1000)
    c = ((TOWN[0] + 2000 >> 3) - x) // 4
    dots = sum(bin(rows[k][c + i]).count("1") for k in range(80, 96) for i in range(4))
    check("a wood is a few dots", dots == 16, dots)
    rows, x, y = m.around(1, 17, dx=750, dy=150)
    c, k = ((TOWN[0] + 750 >> 2) - x) // 4, (TOWN[1] + 150 >> 2) - y
    check("a house is every other pixel in orange", rows[k][c] in (5, 10) and rows[k + 1][c] == 15 - rows[k][c], (rows[k][c], rows[k + 1][c]))
    low = m.part(1, 3, 0, 0, 80, 200)
    check("the world at zoom 3: the border is not in the sea", all(sea(b, 100, 1) for b in low[100][:30]), low[100].hex())


sys.path.insert(0, os.path.join(ROOT, "tools"))
import mkfont4, mkfont8, mkmapfont


def small(c):
    """a letter of the desktop's small font: eight rows of four"""
    rows = mkfont4.G[c] if c in mkfont4.G else mkfont4.GREEK[mkfont8.NAMES.index(c)]
    return [[ch == "#" for ch in r] + [False] for r in rows]


def large(c):
    g = mkfont8.glyphs()[ord(c) - 32 if ord(c) < 127 else 95 + mkfont8.NAMES.index(c)]
    return [[ch == "#" for ch in r] + [False] for r in g]


def found(p, text, glyph, ink):
    """where in a picture (its lines, a pen each pixel) the text stands: its ink that pen, what is beside it another"""
    want = [sum((glyph(c)[k] for c in text), []) for k in range(8)]
    n = len(want[0])
    on = [(k, i) for k in range(8) for i in range(n) if want[k][i]]
    off = [(k, i) for k in range(8) for i in range(n) if not want[k][i] and any(want[k][max(0, i - 1):i + 2])]
    for y in range(len(p) - 7):
        for x in range(len(p[0]) - n + 1):
            if p[y + on[0][0]][x + on[0][1]] == ink and all(p[y + k][x + i] == ink for k, i in on) and all(p[y + k][x + i] != ink for k, i in off):
                return x, y
    return None


def names(m):
    print("--- names")
    have = open(os.path.join(webrig.BRIDGE, "Map", "MapFonts.cs"), encoding="utf-8").read()
    check("the bridge's fonts are the desktop's (tools/mkmapfont.py)", have == mkmapfont.text())
    there = lambda rows, mode, text, glyph, ink: found([pens(r, mode) for r in rows], text, glyph, ink)

    rows, x, y = m.around(1, 14, dy=900)
    at = there(rows, 1, "Πόλη", large, 1)
    want = ((TOWN[0] >> 5) - x - 16, (TOWN[1] + 900 >> 5) - y - 4)
    check("the city's name in large letters, its middle at its place", at == want, (at, want))
    at = there(m.around(1, 14, dx=3000, dy=900)[0], 1, "Village", small, 1)
    check("a village named in letters LinCPC lacks has its English name", at is not None, at)
    check("a street's name at zoom 17", any(there(m.around(1, 17, dx=600, dy=k)[0], 1, "Οδός Ελιάς", small, 1) for k in (-800, 0, 800)))
    check("... not yet at zoom 16", not any(there(m.around(1, 16, dx=600, dy=k)[0], 1, "Οδός Ελιάς", small, 1) for k in (-800, 0, 800)))
    check("mode 2: the city's name in paper on ink", there(m.around(2, 14, dy=900)[0], 2, "Πόλη", large, 0) is not None)
    check("mode 0: in dark red", there(m.around(0, 14, dy=900)[0], 0, "Πόλη", small, 12) is not None)
    check("a country at zoom 4, in capitals", there(m.around(1, 4, dx=300000)[0], 1, "ΧΩΡΑ", small, 1) is not None)


def parts(m):
    print("--- any part of it")
    for mode in (0, 1, 2):
        x, y = (TOWN[0] >> 4) // 128 // 4 * 128 + 100, (TOWN[1] >> 4) // 512 * 512 + 450      # (over the corner of four sheets)
        big = m.part(mode, 15, x, y)
        some = [m.part(mode, 15, x + a, y + b, w, h) == [r[a:a + w] for r in big[b:b + h]] for a, b, w, h in ((0, 0, 1, 1), (17, 33, 40, 100), (27, 61, 2, 3), (79, 199, 1, 1))]
        check("mode %d: a part of a part is the same" % mode, all(some), some)
    whole = m.part(1, 15, x, y)
    turned = m.part(1, 15, x, y, more="?first=32")
    check("first=32: from that line on, then those above", turned == whole[32:] + whole[:32])
    round_ = 64 << 3
    check("the world goes round", m.part(1, 3, -40, 700) == m.part(1, 3, round_ - 40, 700) == m.part(1, 3, 2 * round_ - 40, 700))
    top = m.part(1, 3, 0, -50, 8, 100)
    check("above it there is paper", not any(any(r) for r in top[:50]) and any(any(r) for r in top[50:]))
    check("zoom 1 is one sheet, 19 the last", m.part(1, 1, 0, 0) and m.part(1, 19, (TOWN[0]) // 4, TOWN[1]))
    for path in ("3/5/0/0/80x200", "1/0/0/0/80x200", "1/20/0/0/80x200", "1/5/0/0/81x200", "1/5/0/0/80x201", "1/5/0/0/0x5"):
        s, b = m.get(path)
        check("refused: " + path, s == 400 and b == b"there is no such part of the map\n", (s, b))
    m.get("1/5/0/0/1x1")
    check("no lines in the head that only a browser reads", "Content-Security-Policy" not in m.headers and len(str(m.headers)) < 260, m.headers)


def store(m, osm, site):
    print("--- how OpenStreetMap is asked")
    head = osm.asked[0][1]
    check("who asks is said, with an address to read of it and a mail address, and no more", head.get("User-Agent") == "LinCPC-bridge/2.1 (+https://github.com/vaspervnp/lincpc; maps@example.com)" and "Referer" not in head and "traceparent" not in head
          and "no-cache" not in str(head), head)
    deep = max(int(p.split("/")[2]) for p, _, _ in osm.asked if p.startswith("/tiles/"))
    paths = [p for p, _, _ in osm.asked]
    check("no zoom that they do not have, nothing twice", deep == 14 and len(paths) == len(set(paths)), (deep, len(paths), len(set(paths))))
    n = len(osm.asked)
    # another place, its tile made a week old in the store
    at = lambda k: ((TOWN[0] >> 9) // 4 + 128 * k, TOWN[1] >> 9)
    m.part(1, 10, *at(5), 1, 1)
    check("one part, one tile", len(osm.asked) == n + 1, osm.asked[n:])
    folder = os.path.join(site.folder, "data", "map", "9")
    files = lambda: [os.path.join(d, f) for d, _, fs in os.walk(folder) for f in fs]
    new = max(files(), key=os.path.getmtime)
    old = time.time() - 8 * 86400
    os.utime(new, (old, old))
    m.part(2, 10, *at(5), 1, 1)         # (another mode: its sheet is not in memory)
    check("after a week it is asked whether there is a newer one", len(osm.asked) == n + 2 and osm.asked[-1][1].get("If-Modified-Since") == osm.changed, osm.asked[-1])
    check("... and is good for another week", time.time() - os.path.getmtime(new) < 60)
    os.utime(new, (old, old))
    osm.down = True
    check("they do not answer: the old one serves", m.part(0, 10, *at(5), 1, 1))
    s, b = m.get("1/10/%d/%d/1x1" % at(6))
    check("... and where there is none it is said, in 32 letters", s == 502 and b == b"OpenStreetMap does not answer\n" and len(b) <= 33, (s, b))
    n = len(osm.asked)
    for _ in range(5):
        m.get("1/10/%d/%d/1x1" % at(6))
    check("... without asking them again at once", len(osm.asked) == n, len(osm.asked) - n)
    osm.down, osm.broken = False, True
    s, b = m.get("1/10/%d/%d/1x1" % at(7))
    check("a damaged tile", (s, b) == (502, b"OpenStreetMap sent no map\n"), (s, b))
    osm.broken = False


def search(m, osm):
    print("--- the search")
    osm.asked.clear()
    s, b = m.get("find?q=" + urllib.parse.quote("Πόλη"))
    got = [l.split("\t") for l in b.decode().split("\n")]
    want = (TOWN[0] // 4, TOWN[1] + 900)
    check("a place: where, how near, what, its name", s == 200 and got[1:] == [["end"], [""]] and abs(int(got[0][0]) - want[0]) < 3 and abs(int(got[0][1]) - want[1]) < 3
          and got[0][2:] == ["13", "city", "Πόλη, Χώρα"], (s, b.decode(), want))
    q = urllib.parse.parse_qs(urllib.parse.urlparse(osm.asked[0][0]).query)
    check("asked as Nominatim wants it", q["format"] == ["jsonv2"] and "LinCPC-bridge" in osm.asked[0][1]["User-Agent"] and "viewbox" not in q, osm.asked[0])
    m.get("find?q=" + urllib.parse.quote("  ΠΌΛΗ "))
    check("the same again comes from the store", len(osm.asked) == 1, osm.asked)
    s, b = m.get("find?q=all&z=15&x=%d&y=%d" % (TOWN[0] // 4, TOWN[1]))
    names_ = [l.split("\t")[-1] for l in b.decode().split("\n")[:-2]]
    check("three; a part of a name in other letters is left out", names_ == ["Πόλη, Χώρα", "Χώρα", "Οδός Ελιάς, Πόλη, 731 00, Χώρα"], b.decode())
    q = urllib.parse.parse_qs(urllib.parse.urlparse(osm.asked[1][0]).query)
    lat, lon = degrees(*TOWN)
    w, n, e, s_ = (float(v) for v in q["viewbox"][0].split(","))
    check("where the map stands goes along, but roughly", w < lon < e and s_ < lat < n and all(len(v.partition(".")[2]) <= 1 for v in q["viewbox"][0].split(",")), q)
    check("nothing was found", m.get("find?q=nowhere") == (200, b"end\n"))
    osm.down = True
    s, b = m.get("find?q=else")
    osm.down = False
    check("the search is down", (s, b) == (502, b"The search does not answer\n"), (s, b))
    s, b = m.get("find?q=")
    check("nothing is asked for", s == 502 and len(b) <= 33, (s, b))


def queue(site, osm):
    """one request in a second, as they came: with the pause that the site has by itself"""
    print("--- the queue")
    m = Map(site)
    x0, y0 = (TOWN[0] >> 6) // 512, (TOWN[1] >> 6) // 512       # (a sheet of zoom 13 is a tile of zoom 12)
    one = lambda k, mode=1: "%d/13/%d/%d/1x1" % (mode, (x0 + k) * 128 + 5, y0 * 512 + 5)
    tile = lambda k: "/tiles/12/%d/%d.mvt" % (x0 + k, y0)
    got = {}

    def go(name, path, get="ask"):
        def run():
            a = Map(site)
            t = time.time()
            s, b = getattr(a, get)(path)
            got[name] = (s, b, time.time() - t, a.headers.get("Retry-After"))
        t = threading.Thread(target=run)
        t.start()
        time.sleep(.06)                         # (so they come one after the other)
        return t

    def asked():
        return [urllib.parse.unquote(p.split("&")[-1]) if p.startswith("/search") else p for p, _, _ in osm.asked]

    def gaps():
        when = [t for _, _, t in osm.asked]
        return [round(b - a, 3) for a, b in zip(when, when[1:])]

    # tiles and searches of twelve people, not in the order of their numbers
    osm.asked.clear()
    order = [7, 2, 9, "q=eins", 4, 11, 1, "q=zwei", 8, 3, 10, 5]
    all_ = [go(k, one(k) if isinstance(k, int) else "find?" + k) for k in order]
    time.sleep(.3)
    s, b = m.get(one(5))
    check("who is far back is told so at once, and when to ask again", s == 503 and b[:20] == b"In the queue: about " and len(b) <= 33 and 9 <= int(b.split()[4]) <= 12
          and m.headers["Retry-After"] == "3", (s, b))
    m.get(one(7))                               # (in the store by now)
    t = time.time()
    s, b = m.get(one(7, 2))
    check("what is in the store does not wait", s == 200 and time.time() - t < .5, (s, time.time() - t))
    [t.join() for t in all_]
    check("twelve requests, tiles and searches, as they came", asked() == [tile(k) if isinstance(k, int) else k for k in order], asked())
    check("one in a second", len(osm.asked) == 12 and min(gaps()) > .95 and max(gaps()) < 1.2, gaps())
    check("everybody got theirs", all(got[k][0] == 200 for k in order), {k: v[:2] for k, v in got.items()})

    osm.asked.clear()
    time.sleep(1.1)
    t = time.time()
    [t_.join() for t_ in [go("a", one(20)), go("b", one(20, 0)), go("c", one(20, 2)), go("d", one(20))]]
    check("the same for four of them is one request, and nobody waits when the line is empty", asked() == [tile(20)] and time.time() - t < 1 and all(got[k][0] == 200 for k in "abcd"),
          (asked(), time.time() - t))

    # they are slow: still one at a time
    osm.asked.clear()
    osm.slow, osm.most = 2.5, 0
    all_ = [go(k, one(k), "get") for k in range(30, 35)]
    [t.join() for t in all_]
    s, b, secs, _ = got[34]
    check("nobody is kept for longer than an Amstrad waits", s == 503 and 7.5 < secs < 9.5, (s, b, secs))
    s, b = m.ask(one(34))
    check("slow answers: one at a time, in their order", s == 200 and osm.most == 1 and asked() == [tile(k) for k in range(30, 35)], (s, osm.most, asked()))
    osm.slow = 0

    # nobody comes back for theirs
    osm.asked.clear()
    all_ = [go(k, one(k), "get") for k in range(100, 230)]
    [t.join() for t in all_]
    full = [k for k in range(100, 230) if got[k][1] == b"Many are waiting for a map\n"]
    check("the line has an end", 0 < len(full) < 12 and all(got[k][0] == 503 for k in full), full)
    t = time.time()
    s, b = m.ask(one(300))
    n = len(osm.asked)
    check("what nobody waits for any more is left out", s == 200 and 15 < n < 40 and asked()[-1] == tile(300), (s, n, time.time() - t, asked()[-3:]))
    check("... and the pace was kept", min(gaps()) > .95, gaps())
    osm.asked.clear()
    s, b = m.ask(one(229))
    check("... and it comes when somebody asks again", s == 200 and asked() == [tile(229)], (s, b, asked()))


def main():
    folder = os.path.join(ROOT, "build", "bridge-maps")
    with Osm() as osm:
        with webrig.Bridge(folder, "--contact", "maps@example.com", env=dict(osm.settings(), Map__Pause="0")) as site:
            m = Map(site)
            drawing(m)
            names(m)
            parts(m)
            store(m, osm, site)
            search(m, osm)
            log = site.said()
            check("the bridge's log has the damaged tile and no other fault", log.count("fail:") == 1 and "cannot be read" in log, log[-1500:])
        with webrig.Bridge(folder + "3", env=osm.settings()) as site:
            queue(site, osm)
            log = site.said()
            check("nothing went wrong in it", "fail:" not in log and "Exception" not in log, log[-1500:])
        n = len(osm.asked)
        with webrig.Bridge(folder + "2", env=dict(Map__Tiles=osm.url + "/tiles/{z}/{x}/{y}.mvt")) as site:
            m = Map(site)
            s, b = m.get("find?q=town")
            check("without the setting there is no search, and nobody is asked", s == 501 and b == b"The PC has no search set up\n" and len(osm.asked) == n, (s, b))
    print("maps: all ok" if not bad else "maps: %d FAILED" % bad)
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
