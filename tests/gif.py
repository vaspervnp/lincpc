#!/usr/bin/env python3
"""Test gifpic (sdk/desk/gifpic.cpp, plan item 169): a GIF's picture in the four pens of the desktop.

    python3 tests/gif.py [dir for PNGs of what it made]        (or: make test-gif)

The GIFs are made here, with an LZW of this file's own: few colours and 256, a picture of one colour
(codes that name themselves), noise that fills the 4096 codes many times (a clear code each time,
and without one: the table left full), interlaced, with a transparent colour, a table of colours
of its own, a comment before it, wider and higher than the 224 x 140 it has to fit. What gifpic
must write is worked out here from the pixels, by the rules its head states: the same bytes on the
PC (g++ with the sanitizers, gif.h's loops in C) and in the headless emulator (the loops in
assembly, sdk/lib/libx.asm). With Pillow on the PC, its decoder must read the same pixels from these
GIFs, and gifpic must read a GIF as Pillow writes it.
"""
import math, os, random, shutil, struct, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
BUILD = os.path.join(ROOT, "build", "desk")
bad = 0
BAY = [8, 136, 40, 168, 200, 72, 232, 104, 56, 184, 24, 152, 248, 120, 216, 88]
BITS = [0x00, 0x10, 0x01, 0x11]


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        bad += 1
        if show is not None:
            print(show() if callable(show) else show)
    return ok


# ---- a GIF ----
def lzw(data, mincode, noclear=False):
    clear, end = 1 << mincode, (1 << mincode) + 1
    out, acc, nb = bytearray(), 0, 0
    table, avail, cs = {}, clear + 2, mincode + 1

    def put(code):
        nonlocal acc, nb
        acc |= code << nb
        nb += cs
        while nb >= 8:
            out.append(acc & 255)
            acc >>= 8
            nb -= 8
    put(clear)
    cur = data[0]
    for p in data[1:]:
        key = (cur, p)
        if key in table:
            cur = table[key]
            continue
        put(cur)
        if avail < 4096:
            table[key] = avail
            avail += 1
            if avail > (1 << cs) and cs < 12:
                cs += 1
        elif not noclear:
            put(clear)
            table, avail, cs = {}, clear + 2, mincode + 1
        cur = p
    put(cur)
    put(end)
    if nb:
        out.append(acc & 255)
    return bytes(out)


def rows_of(h, interlaced):
    if not interlaced:
        return list(range(h))
    return [y for a, b in ((0, 8), (4, 8), (2, 4), (1, 2)) for y in range(a, h, b)]


def gif(pix, w, h, pal, interlaced=False, transparent=None, local=False, noclear=False, comment=False):
    pbits = max(1, (len(pal) - 1).bit_length())
    table = b"".join(bytes(c) for c in pal) + bytes(3 * ((1 << pbits) - len(pal)))
    out = bytearray(b"GIF89a" + struct.pack("<HH", w, h))
    out += bytes([0x70 if local else 0xF0 | (pbits - 1), 0, 0]) + (b"" if local else table)
    if comment:
        text = b"made by tests/gif.py " * 20
        out += b"\x21\xFE" + b"".join(bytes([len(text[i:i + 255])]) + text[i:i + 255]
                                      for i in range(0, len(text), 255)) + b"\x00"
    if transparent is not None:
        out += b"\x21\xF9\x04" + bytes([1, 0, 0, transparent, 0])
    out += b"\x2C" + struct.pack("<HHHH", 0, 0, w, h)
    out += bytes([(0x80 | (pbits - 1) if local else 0) | (0x40 if interlaced else 0)]) + (table if local else b"")
    data = b"".join(bytes(pix[y * w:(y + 1) * w]) for y in rows_of(h, interlaced))
    mincode = max(2, pbits)
    z = lzw(data, mincode, noclear)
    out += bytes([mincode]) + b"".join(bytes([len(z[i:i + 255])]) + z[i:i + 255] for i in range(0, len(z), 255))
    return bytes(out + b"\x00\x3B")


def expect(pix, w, h, pal, interlaced=False, transparent=None, maxw=224, maxh=140, pens="1320"):
    """what gifpic writes for these pixels"""
    lum = [(r + 2 * g + b) >> 2 for r, g, b in pal] + [0] * (256 - len(pal))
    if transparent is not None:
        lum[transparent] = 255
    s = 1
    while s < 8 and (w // s > maxw or h // s > maxh):
        s += 1
    wo, ho = min(max(w // s, 1), maxw), min(max(h // s, 1), maxh)
    share = [(l << 8) // (s if interlaced else s * s) for l in lum]
    pat = [BITS[int(c)] for c in pens]
    out = bytearray(b"LP" + bytes([(wo + 3) >> 2, ho]))
    for y in range(ho):
        sums = [0] * wo
        for ry in ([y * s] if interlaced else range(y * s, y * s + s)):
            for i in range(wo):
                sums[i] += sum(share[pix[ry * w + i * s + j]] for j in range(s))
        byte = k = 0
        for i in range(wo):
            l = (sums[i] & 0xFFFF) >> 8
            l = 255 if l >= 250 else l
            byte = (byte << 1 | pat[(3 * l + BAY[(y & 3) * 4 + (i & 3)]) >> 8]) & 255
            k += 1
            if k == 4 or i == wo - 1:
                out.append((byte << (4 - k)) & 255)
                byte = k = 0
    return bytes(out)


def expect2(pix, w, h, pal, interlaced=False, transparent=None, maxw=224, maxh=140, inks=(25, 0, 15, 2)):
    """what gifpic -m 2 writes for these pixels: the picture in the two pens of Mode 2 (plan item 171): the
    cells of Mode 1's picture, each two pixels with a threshold of its own. inks: the desktop's pens."""
    lum = [(r + 2 * g + b) >> 2 for r, g, b in pal] + [0] * (256 - len(pal))
    if transparent is not None:
        lum[transparent] = 255
    s = 1
    while s < 8 and (w // s > maxw or h // s > maxh):
        s += 1
    wo, ho = min(max(w // s, 1), maxw), min(max(h // s, 1), maxh)
    share = [(l << 8) // (s if interlaced else s * s) for l in lum]
    inv = 255 if inks[0] < inks[1] else 0
    out = bytearray(b"L2" + bytes([(wo + 3) >> 2, ho]))
    for y in range(ho):
        sums = [0] * wo
        for ry in ([y * s] if interlaced else range(y * s, y * s + s)):
            for i in range(wo):
                sums[i] += sum(share[pix[ry * w + i * s + j]] for j in range(s))
        byte = k = 0
        for i in range(wo):
            l = (sums[i] & 0xFFFF) >> 8
            l = 255 if l >= 250 else l
            t = BAY[(y & 3) * 4 + (i & 1) * 2:][:2]
            byte = (byte << 2 | (l + t[0] < 256) << 1 | (l + t[1] < 256)) & 255
            k += 1
            if k == 4 or i == wo - 1:
                out.append(((byte ^ inv) << (2 * (4 - k))) & 255)
                byte = k = 0
    return bytes(out)


def expect16(pix, w, h, pal, interlaced=False, transparent=None, maxw=152, maxh=140, inks=(25, 0, 15, 2)):
    """what gifpic -m 0 writes for these pixels: the picture in the sixteen pens of Mode 0 (plan item 175).
    inks: the colours of the desktop's pens 0 to 3."""
    rgb = [tuple(c) for c in pal] + [(0, 0, 0)] * (256 - len(pal))
    if transparent is not None:         # the paper: pen 0's colour (a colour: 9 green + 3 red + blue, each 0-2)
        k = inks[0]
        rgb[transparent] = tuple((0, 128, 255)[v] for v in (k // 3 % 3, k // 9, k % 3))
    s = 1
    while s < 8 and (w // (2 * s) > maxw or h // s > maxh):
        s += 1
    sx = 2 * s                          # (a pixel of Mode 0 is two wide: a cell is twice as many pixels across)
    wo, ho = min(max(w // sx, 1), maxw), min(max(h // s, 1), maxh)
    share = [[(c[k] << 8) // (sx if interlaced else sx * s) for c in rgb] for k in range(3)]
    codes, count = [], [0] * 27
    for y in range(ho):
        sums = [[0] * wo for _ in range(3)]
        for ry in ([y * s] if interlaced else range(y * s, y * s + s)):
            for i in range(wo):
                for j in range(sx):
                    p = pix[ry * w + i * sx + j]
                    for k in range(3):
                        sums[k][i] += share[k][p]
        row = []
        for i in range(wo):
            t, c = BAY[(y & 3) * 4 + (i & 3)], 0
            for k in (1, 0, 2):         # green, red, blue
                v = (sums[k][i] & 0xFFFF) >> 8
                c = c * 3 + (2 if v >= 250 else ((2 * v) >> 8) + ((((2 * v) & 255) + t) >> 8))
            row.append(c)
            count[c] += 1
        codes.append(row)
    ink16 = list(inks)                  # pens 4 to 15: the colours it has most of, beyond the desktop's
    while len(ink16) < 16:
        best, most = -1, 0
        for c in range(27):
            if c not in ink16 and count[c] > most:
                best, most = c, count[c]
        if best < 0:
            break
        ink16.append(best)
    n = len(ink16)
    ink16 += [0] * (16 - n)
    left = []                           # a colour without a pen: the nearest
    for c in range(27):
        pen, near = 0, 1000
        for q in range(n):
            k = ink16[q]
            d = 4 * (c // 9 - k // 9) ** 2 + 3 * (c // 3 % 3 - k // 3 % 3) ** 2 + 2 * (c % 3 - k % 3) ** 2
            if d < near:
                pen, near = q, d
        left.append((0x80 if pen & 1 else 0) | (0x08 if pen & 2 else 0) | (0x20 if pen & 4 else 0) | (0x02 if pen & 8 else 0))
    wb = 2 * ((wo + 3) >> 2)
    out = bytearray(b"L0" + bytes([wb, ho]) + bytes(ink16[4:]))
    for row in codes:
        line = bytearray(wb)
        for i in range(0, wo, 2):
            line[i // 2] = left[row[i]] | (left[row[i + 1]] >> 1 if i + 1 < wo else 0)
        out += line
    return bytes(out)


def scene_picture():
    """a sun over hills, 240 x 120 in six colours and their mixtures: pixels, width, height, colours
    (tests/deskmode.py shows it in Web, in Mode 0)"""
    pix = []
    pal = [(40, 60, 200), (250, 230, 60), (30, 140, 40), (20, 70, 20), (255, 255, 255), (200, 80, 30)]
    for y in range(120):
        for x in range(240):
            c = 0
            if (x - 170) ** 2 + (y - 35) ** 2 < 500:
                c = 1
            elif y > 70 + 12 * math.sin(x / 25.0):
                c = 2 if y < 95 + 8 * math.sin(x / 13.0) else 3
            elif (x // 30 + y // 12) % 7 == 0 and y < 40:
                c = 4
            if y > 108:
                c = 5
            pix.append(c)
    return pix, 240, 120, pal


def colour(k):
    """a colour of the CPC, 0-26, as red, green and blue"""
    return tuple((0, 128, 255)[v] for v in (k // 3 % 3, k // 9, k % 3))


def png(pic, path):
    """a .pic as a PNG in the desktop's colours, for a look (with Pillow)"""
    try:
        from PIL import Image
    except ImportError:
        return
    wb, h = pic[2], pic[3]
    if pic[1:2] == b"2":                # Mode 2: eight pixels a byte, half as wide as high, two pens
        im = Image.new("RGB", (wb * 8, h))
        for y in range(h):
            for x in range(wb * 8):
                im.putpixel((x, y), (0, 0, 0) if pic[4 + y * wb + x // 8] << (x & 7) & 128 else (255, 255, 128))
        im.resize((wb * 12, h * 3), Image.NEAREST).save(path)
        return
    if pic[1:2] == b"0":                # Mode 0: two pixels a byte, twice as wide as high, sixteen pens
        inks = [colour(k) for k in (25, 0, 15, 2)] + [colour(k) for k in pic[4:16]]
        im = Image.new("RGB", (wb * 2, h))
        for y in range(h):
            for x in range(wb * 2):
                b = pic[16 + y * wb + x // 2] << (x & 1)
                im.putpixel((x, y), inks[(b >> 7 & 1) | (b >> 3 & 1) << 1 | (b >> 5 & 1) << 2 | (b >> 1 & 1) << 3])
        im.resize((wb * 12, h * 3), Image.NEAREST).save(path)
        return
    inks = [(255, 255, 128), (0, 0, 0), (255, 128, 0), (0, 0, 255)]
    im = Image.new("RGB", (wb * 4, h))
    for y in range(h):
        for x in range(wb * 4):
            b = pic[4 + y * wb + x // 4]
            p = x & 3
            im.putpixel((x, y), inks[((b >> (7 - p)) & 1) | ((b >> (3 - p)) & 1) << 1])
    im.resize((wb * 12, h * 3), Image.NEAREST).save(path)


def pictures():
    """name -> (GIF, what gifpic must write, its arguments)"""
    rnd = random.Random(169)
    grey = [(i, i, i) for i in range(256)]
    four = [(0, 0, 0), (255, 255, 255), (255, 0, 0), (0, 0, 255)]
    out = {}

    def add(name, pix, w, h, pal, args=(), **kw):
        ekw = {k: v for k, v in kw.items() if k in ("interlaced", "transparent")}
        for a, b in zip(args[::2], args[1::2]):
            ekw[{"-w": "maxw", "-h": "maxh", "-p": "pens"}[a]] = b if a == "-p" else int(b)
        out[name] = (gif(pix, w, h, pal, **kw), expect(pix, w, h, pal, **ekw), list(args), (pix, w, h, pal))
    add("four", [(x // 2 + y // 2) & 3 for y in range(8) for x in range(8)], 8, 8, four)
    add("one", [3] * (100 * 50), 100, 50, four)                         # (a code that names itself, over and over)
    add("ramp", [(x * 255) // 223 for y in range(40) for x in range(224)], 224, 40, grey)
    noise = [rnd.randrange(256) for _ in range(120 * 90)]
    add("noise", noise, 120, 90, grey)                                  # (the table full, cleared, again)
    add("full", noise, 120, 90, grey, noclear=True)                     # (and left full)
    photo = []                                                          # light and dark with a grain: what a photograph is
    for y in range(200):
        for x in range(320):
            v = 128 + 100 * ((x - 160) * (y - 100)) // 16000 + ((x * 7 + y * 13) % 23) - 11
            if (x - 100) ** 2 + (y - 80) ** 2 < 1600:
                v = 230 - (x + y) % 9
            if 200 < x < 290 and 120 < y < 180:
                v = 30 + (x * y) % 17
            photo.append(max(0, min(255, v)))
    add("photo", photo, 320, 200, grey)                                 # (half as large: 160 x 100)
    add("laced", photo, 320, 200, grey, interlaced=True, comment=True)
    pal = [(rnd.randrange(256), rnd.randrange(256), rnd.randrange(256)) for _ in range(37)]
    small = [rnd.randrange(37) if (x // 6 + y // 5) & 1 else 5 for y in range(45) for x in range(61)]
    add("local", small, 61, 45, pal, local=True, transparent=5, interlaced=True)
    wide = [(x // 40 + y // 40) & 3 for y in range(400) for x in range(640)]
    add("wide", wide, 640, 400, four)                                   # (a third: 213 x 133)
    add("tall", [((y // 10) * 20) & 255 for y in range(900) for x in range(30)], 30, 900, grey)   # (the most, 8, and cut)
    add("box", photo, 320, 200, grey, args=("-w", "100", "-h", "70", "-p", "0231"))

    # ---- the sixteen pens of Mode 0 (plan item 175): gifpic -m 0 ----
    def add16(name, pix, w, h, pal, args=(), **kw):
        ekw = {k: v for k, v in kw.items() if k in ("interlaced", "transparent")}
        for a, b in zip(args[::2], args[1::2]):
            ekw[{"-w": "maxw", "-h": "maxh"}[a]] = int(b)
        out[name] = (gif(pix, w, h, pal, **kw), expect16(pix, w, h, pal, **ekw), ["-m", "0"] + list(args), (pix, w, h, pal))
    bars = [colour(k) for k in (0, 6, 24, 18, 20, 2, 8, 26)]            # eight colours of the CPC, as they are
    add16("bars", [x // 20 for y in range(40) for x in range(160)], 160, 40, bars)
    rain = [(int(127.5 + 127.5 * math.sin(i / 256 * 6.283)), int(127.5 + 127.5 * math.sin(i / 256 * 6.283 + 2.094)),
             int(127.5 + 127.5 * math.sin(i / 256 * 6.283 + 4.189))) for i in range(256)]
    add16("rainbow", [(x * 255 // 319 + y) & 255 for y in range(200) for x in range(320)], 320, 200, rain)  # (all 27, twelve pens)
    scene, _, _, spal = scene_picture()
    add16("scene", scene, 240, 120, spal)
    add16("laced16", small, 61, 45, pal, local=True, transparent=5, interlaced=True)
    add16("tiny16", [(x + y) & 3 for y in range(3) for x in range(5)], 5, 3, four)
    add16("cut16", scene, 240, 120, spal, args=("-w", "40", "-h", "30"))

    # ---- the two pens of Mode 2 (plan item 171): gifpic -m 2 ----
    def add2(name, pix, w, h, pal, args=(), **kw):
        ekw = {k: v for k, v in kw.items() if k in ("interlaced", "transparent")}
        for a, b in zip(args[::2], args[1::2]):
            ekw[{"-w": "maxw", "-h": "maxh"}[a]] = int(b)
        out[name] = (gif(pix, w, h, pal, **kw), expect2(pix, w, h, pal, **ekw), ["-m", "2"] + list(args), (pix, w, h, pal))
    add2("ramp2", [(x * 255) // 223 for y in range(40) for x in range(224)], 224, 40, grey)   # (every shade)
    add2("photo2", photo, 320, 200, grey)                               # (half as large: 160 cells, 320 pixels)
    add2("scene2", scene, 240, 120, spal)
    add2("laced2", small, 61, 45, pal, local=True, transparent=5, interlaced=True)       # (61 cells: a last byte of one)
    return out


# ---- 1. on the PC ----
def on_pc(work, pics, shots):
    exe = os.path.join(work, "gifpic")
    r = subprocess.run(["g++", "-std=c++11", "-funsigned-char", "-Wall", "-Wno-unused-function", "-g",
                        "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined", "-idirafter",
                        os.path.join(ROOT, "sdk", "include"), "-o", exe, os.path.join(ROOT, "sdk", "desk", "gifpic.cpp")],
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if not check("gifpic.cpp builds cleanly with g++", r.returncode == 0 and "warning" not in r.stdout, r.stdout):
        return
    for name, (data, want, args, _) in pics.items():
        p, o = os.path.join(work, name + ".gif"), os.path.join(work, name + ".pic")
        open(p, "wb").write(data)
        r = subprocess.run([exe] + (args or ["-p", "1320"]) + [p, o], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        got = open(o, "rb").read() if os.path.exists(o) else None
        check("on the PC, %s.gif (%d bytes): a picture of %d x %d%s"
              % (name, len(data), want[2] * {b"0": 2, b"2": 8}.get(want[1:2], 4), want[3],
                 {b"0": " in sixteen pens", b"2": " in two pens"}.get(want[1:2], "")),
              r.returncode == 0 and got == want and not r.stderr,
              lambda: (r.returncode, r.stderr, got[:4] if got else got, len(got or b""), len(want),
                       next((i for i in range(min(len(got or b""), len(want))) if got[i] != want[i]), None)))
        if shots and got:
            png(got, os.path.join(shots, name + ".png"))
    for name, data, why in (("text", b"This is no picture at all.\n", b"not a GIF picture"),
                            ("cut", pics["photo"][0][:9000], b""),
                            ("huge", gif([0] * 1100, 1100, 1, [(0, 0, 0), (255, 255, 255)]), b"too large")):
        p, o = os.path.join(work, name + ".gif"), os.path.join(work, name + ".pic")
        open(p, "wb").write(data)
        r = subprocess.run([exe, p, o], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        if name == "cut":           # (a file that ends early: the lines that came, the rest paper)
            got = open(o, "rb").read()
            want = pics["photo"][1]
            lines = next((y for y in range(100) if got[4 + y * 40:44 + y * 40] != want[4 + y * 40:44 + y * 40]), 100)
            check("on the PC, a GIF cut short: its first lines, then paper", r.returncode == 0 and len(got) == len(want)
                  and 0 < lines < 100 and not any(got[4 + lines * 40:]), (r.returncode, r.stderr, lines))
        else:
            check("on the PC, %s: refused, with why" % ("a file that is no GIF" if name == "text" else
                                                         "a picture 1100 pixels wide"),
                  r.returncode == 1 and why in r.stderr, r.stderr)
    try:
        from PIL import Image
    except ImportError:
        print("      (no Pillow here: its decoder and its GIFs are not tried)")
        return
    for name in ("noise", "full", "laced", "local", "four"):
        pix, w, h, pal = pics[name][3]
        im = Image.open(os.path.join(work, name + ".gif"))
        ok = im.size == (w, h) and (name == "local" or list(im.tobytes()) == list(pix))
        check("Pillow reads %s.gif as it was made" % name, ok, im.size)
    pix, w, h, pal = pics["photo"][3]
    im = Image.new("P", (w, h))
    im.putpalette([v for c in pal for v in c])
    im.putdata(pix)
    for lace in (0, 1):                 # (Pillow interlaces unless told not to)
        p, o = os.path.join(work, "pil%d.gif" % lace), os.path.join(work, "pil%d.pic" % lace)
        im.save(p, optimize=False, interlace=lace)
        r = subprocess.run([exe, "-p", "1320", p, o], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        back = Image.open(p)
        back.load()
        bpal = back.getpalette() if back.mode == "P" else [v for i in range(256) for v in (i, i, i)]   # (greys: L)
        want = expect(list(back.tobytes()), w, h, [tuple(bpal[i * 3:i * 3 + 3]) for i in range(len(bpal) // 3)],
                      interlaced=bool(lace))
        check("a GIF as Pillow writes it%s" % (", interlaced" if lace else ""),
              r.returncode == 0 and open(o, "rb").read() == want, r.stderr)


# ---- 2. in the emulator ----
def on_cpc(work, pics, shots):
    import cc as cctest
    py = sys.executable
    os.makedirs(BUILD, exist_ok=True)
    subprocess.run([py, "tools/lcc.py", "sdk/desk/gifpic.cpp", "-o", os.path.join(BUILD, "GIFPIC"), "--pages", "76"],
                   cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
    names = list(pics)
    discs = []
    files = {"GIFPIC": open(os.path.join(BUILD, "GIFPIC"), "rb").read()}
    short = {}
    for k, name in enumerate(names):
        short[name] = "G%d.GIF" % k
        files[short[name]] = pics[name][0]
    files["BAD.GIF"] = b"This is no picture at all.\n"
    left, disc = 170 * 1024, {}
    for f, data in files.items():       # (a disc holds 178K: as many discs as they need)
        size = (len(data) + 1023) // 1024 * 1024
        if size > left:
            discs.append(disc)
            left, disc = 170 * 1024, {}
        disc[f] = data
        left -= size
    discs.append(disc)
    paths = []
    for k, disc in enumerate(discs):
        dsk = os.path.join(work, "g%d.dsk" % k)
        subprocess.run(["iDSK", dsk, "-n"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
        for f, data in disc.items():
            open(os.path.join(work, f), "wb").write(data + b"\x1a" * (-len(data) % 128))
            subprocess.run(["iDSK", os.path.basename(dsk), "-i", f, "-t", "2"], cwd=work, stdout=subprocess.DEVNULL,
                           stderr=subprocess.DEVNULL, check=True)
        paths.append(dsk)
    s = cctest.login(os.path.join(ROOT, "dist", "lincpc.dsk"))
    until = cctest.until
    count = [0]
    frames0 = s.frames

    def frames(n=1):
        count[0] += n
        return frames0(n)
    s.frames = frames

    def get(dsk, name):
        open(dsk, "wb").write(s.cpc.disc_image())
        here = os.path.join(work, "got")
        shutil.rmtree(here, ignore_errors=True)
        os.makedirs(here)
        subprocess.run(["iDSK", dsk, "-g", name.upper()], cwd=here, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        p = os.path.join(here, name.upper())
        return open(p, "rb").read() if os.path.exists(p) else None

    for k, (dsk, disc) in enumerate(zip(paths, discs)):
        cctest.swap(s, dsk)
        if k == 0:
            ok = until(s, "cp /media/fd0/gifpic /usr/bin/gifpic", "i1") and until(s, "chmod 755 /usr/bin/gifpic", "i2")
            check("installed", ok, s.text)
        for name in names:
            f = short[name]
            if f not in disc:
                continue
            data, want, args, _ = pics[name]
            ok = until(s, "cp /media/fd0/%s /tmp/a.gif" % f.lower(), "c" + name, 6000)
            count[0] = 0
            ok = ok and until(s, "gifpic %s /tmp/a.gif /tmp/a.pic" % " ".join(args or ["-p", "1320"]), "r" + name, 30000)
            took = count[0] / 50.0
            ok = ok and until(s, "rm /media/fd0/%s; cp /tmp/a.pic /media/fd0/a.out" % f.lower(), "g" + name, 6000)
            got = get(dsk, "a.out")
            check("in LinCPC, %s.gif: the same picture (%.0f s)" % (name, took),
                  ok and got is not None and got[:len(want)] == want and len(got) - len(want) < 1024,    # (a disc's file: whole K)
                  lambda: (s.text()[-300:], len(got or b""), len(want),
                           next((i for i in range(min(len(got or b""), len(want))) if got[i] != want[i]), None)))
            until(s, "rm /media/fd0/a.out /tmp/a.pic", "d" + name)
            if name == "bars":          # the mode and the pens as ~/.deskrc has them, with no -m (/tmp/a.gif is still it)
                pix, w, h, pal = pics["bars"][3]
                want = expect16(pix, w, h, pal, inks=(26, 1, 6, 18))
                ok = until(s, "echo pens 26 1 6 18 > /root/.deskrc; echo mode 0 >> /root/.deskrc", "rc")
                ok = ok and until(s, "gifpic /tmp/a.gif /tmp/a.pic", "rcg", 30000)
                ok = ok and until(s, "cp /tmp/a.pic /media/fd0/a.out", "rco", 6000)
                got = get(dsk, "a.out")
                check("in LinCPC, with mode 0 and other pens in ~/.deskrc: sixteen pens, the desktop's four those",
                      ok and got is not None and got[:len(want)] == want,
                      lambda: (s.text()[-300:], (got or b"")[:16], want[:16]))
                check("its file of colours is gone", not until(s, "ls /tmp/a.pic~", "tmp"), s.text)
                # the mode of the desktop on the screen, which desk writes, before ~/.deskrc's (plan item 177)
                want = expect2(pix, w, h, pal, inks=(26, 1, 6, 18))
                ok = until(s, "echo mode 2 > /tmp/.deskmode; echo desk 3 >> /tmp/.deskmode", "dm")
                ok = ok and until(s, "gifpic /tmp/a.gif /tmp/a.pic", "dmg", 30000)
                ok = ok and until(s, "cp /tmp/a.pic /media/fd0/a.out", "dmo", 6000)
                got = get(dsk, "a.out")
                check("in LinCPC, with mode 2 in /tmp/.deskmode: two pens, whatever ~/.deskrc says",
                      ok and got is not None and got[:len(want)] == want,
                      lambda: (s.text()[-300:], (got or b"")[:16], want[:16]))
                until(s, "rm /root/.deskrc /tmp/.deskmode /media/fd0/a.out /tmp/a.pic", "rcd")
        if "BAD.GIF" in disc:
            ok = until(s, "gifpic /media/fd0/bad.gif /tmp/b.pic", "bad", 3000)
            check("in LinCPC, a file that is no GIF: refused, with why",
                  not ok and any("not a GIF picture" in r for r in s.screen()) and any(r.startswith("bad=1") for r in s.screen()),
                  s.text)


def main():
    shots = sys.argv[1] if len(sys.argv) > 1 else None
    if shots:
        os.makedirs(shots, exist_ok=True)
    work = tempfile.mkdtemp(prefix="giftest")
    pics = pictures()
    on_pc(work, pics, shots)
    if os.environ.get("GIF_PC_ONLY") != "1":
        on_cpc(work, pics, shots)
    shutil.rmtree(work, ignore_errors=True)
    print("gif: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
