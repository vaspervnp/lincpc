"""ymtune - songs for the tests of play (plan item 238): .ym files packed as LHA packs them (-lh5-), and .pt3 modules

    ym(frames, kind="YM6!", clock=2000000, loop=0)      the file's bytes, not packed; frames: lists of 14 (or 16) values
    lzh(data, "TUNE.BIN", level=0)                      an archive with it: a -lh5- packer of its own, of the plainest kind
    Pt3().pattern([...]).song()                         a module written by hand
    pt3_frames(module, n)                               its registers by a player written for the tests, from the format
"""
import struct


def ym(frames, kind="YM6!", clock=2000000, loop=0, hz=50, name="A tune", by="Somebody", comment="made for a test", drums=()):
    n = len(frames)
    if kind in ("YM3!", "YM3b"):
        return kind.encode() + b"".join(bytes(f[r] for f in frames) for r in range(14)) + (struct.pack(">I", loop) if kind == "YM3b" else b"")
    h = kind.encode() + b"LeOnArD!" + struct.pack(">IIHIHIH", n, 1, len(drums), clock, hz, loop, 0)
    h += b"".join(struct.pack(">I", len(d)) + d for d in drums)
    h += b"".join(t.encode("latin-1") + b"\0" for t in (name, by, comment))
    return h + b"".join(bytes(f[r] if r < len(f) else 0 for f in frames) for r in range(16)) + b"End!"


# ---- -lh5- -------------------------------------------------------------------------------------------------------
class Bits:
    def __init__(self):
        self.v, self.n, self.out = 0, 0, bytearray()

    def put(self, v, n):
        self.v, self.n = self.v << n | v & (1 << n) - 1, self.n + n
        while self.n >= 8:
            self.n -= 8
            self.out.append(self.v >> self.n & 255)
        self.v &= (1 << self.n) - 1

    def done(self):
        if self.n:
            self.put(0, 8 - self.n)
        return bytes(self.out)


def lengths(freq, most=16):
    """the lengths of a Huffman code for these numbers, none longer than `most`"""
    import heapq
    used = [i for i, f in enumerate(freq) if f]
    if len(used) < 2:
        return None if used else [0] * len(freq)
    while True:
        h = [(f, i, (i,)) for i, f in enumerate(freq) if f]
        heapq.heapify(h)
        ln = [0] * len(freq)
        while len(h) > 1:
            a, b = heapq.heappop(h), heapq.heappop(h)
            for i in a[2] + b[2]:
                ln[i] += 1
            heapq.heappush(h, (a[0] + b[0], min(a[1], b[1]), a[2] + b[2]))
        if max(ln) <= most:
            return ln
        freq = [f and (f >> 1 | 1) for f in freq]


def codes(ln):
    out, c = [0] * len(ln), 0
    for l in range(1, 17):
        for i, x in enumerate(ln):
            if x == l:
                out[i] = c
                c += 1
        c <<= 1
    return out


def lh5(data, block=16000):
    toks, at, last = [], 0, {}
    while at < len(data):               # the longest of the last places that begin alike
        best, k = 0, data[at:at + 3]
        for p in reversed(last.get(k, [])[-12:]):
            if at - p > 8191:
                break
            n = 3
            while n < 256 and at + n < len(data) and data[p + n] == data[at + n]:
                n += 1
            if n > best:
                best, where = n, at - p - 1
        step = best if best >= 3 else 1
        toks.append((256 + best - 3, where) if best >= 3 else (data[at], None))
        for i in range(at, min(at + step, at + 40)):
            last.setdefault(data[i:i + 3], []).append(i)
        at += step
    b = Bits()
    for s in range(0, len(toks), block):
        part = toks[s:s + block]
        cf, pf = [0] * 510, [0] * 14
        for c, p in part:
            cf[c] += 1
            if p is not None:
                pf[p.bit_length()] += 1
        b.put(len(part), 16)
        cl = lengths(cf)
        if cl:
            n = max(i for i, l in enumerate(cl) if l) + 1
            runs, i, tf = [], 0, [0] * 19
            while i < n:                # the lengths of the large code: runs of noughts, and the others
                if cl[i]:
                    runs.append((cl[i] + 2, 0, 0))
                    i += 1
                else:
                    z = 0
                    while i < n and not cl[i]:
                        z, i = z + 1, i + 1
                    while z:
                        if z < 3 or z == 19:
                            runs.append((0, 0, 0))
                            z -= 1
                        elif z < 19:
                            runs.append((1, z - 3, 4))
                            z = 0
                        else:
                            k = min(z, 531)
                            runs.append((2, k - 20, 9))
                            z -= k
            for r in runs:
                tf[r[0]] += 1
            tl = small(b, tf, 5, 3)
            tc = codes(tl) if tl else None
            b.put(n, 9)
            for t, v, bits in runs:
                if tl:
                    b.put(tc[t], tl[t])
                b.put(v, bits)
            cc = codes(cl)
        else:                           # one letter alone
            b.put(0, 5); b.put(0, 5)
            b.put(0, 9); b.put(cf.index(max(cf)), 9)
        pl = small(b, pf, 4, -1)
        pc = codes(pl) if pl else None
        for c, p in part:
            if cl:
                b.put(cc[c], cl[c])
            if p is not None:
                k = p.bit_length()
                if pl:
                    b.put(pc[k], pl[k])
                if k > 1:
                    b.put(p - (1 << k - 1), k - 1)
    return b.done()


def small(b, freq, bits, special):
    ln = lengths(freq)
    if ln is None:
        b.put(0, bits)
        b.put(max(range(len(freq)), key=lambda i: freq[i]), bits)
        return None
    n = max([i for i, l in enumerate(ln) if l], default=-1) + 1
    if not n:
        b.put(0, bits); b.put(0, bits)
        return None
    b.put(n, bits)
    i = 0
    while i < n:
        l = ln[i]
        i += 1
        if l < 7:
            b.put(l, 3)
        else:
            b.put((1 << l - 3) - 2, l - 3)
        if i == special:
            z = 0
            while z < 3 and i < len(ln) and not ln[i] and i < n:
                z, i = z + 1, i + 1
            b.put(z, 2)
    return ln


def crc16(d):
    c = 0
    for x in d:
        c ^= x
        for _ in range(8):
            c = c >> 1 ^ (0xA001 if c & 1 else 0)
    return c


def lzh(data, name="TUNE.BIN", level=0, method="-lh5-"):
    p = lh5(data) if method == "-lh5-" else data
    n, crc = name.encode(), struct.pack("<H", crc16(data))
    if level == 2:
        ext = struct.pack("<H", 3 + len(n)) + b"\1" + n + struct.pack("<H", 0)
        h = method.encode() + struct.pack("<III", len(p), len(data), 0) + b"\x20\2" + crc + b"M" + ext
        h = struct.pack("<H", len(h) + 2) + h
        return h + p + b"\0"
    ext = b""
    if level == 1:
        x = b"\1" + n
        ext = x + struct.pack("<H", 0)
        tail = b"M" + struct.pack("<H", len(ext) + 0)
        n = b""
        size = len(p) + len(ext)
    else:
        tail, size = b"", len(p)
    h = method.encode() + struct.pack("<III", size, len(data), 0x5B6C5B6C) + bytes([0x20, level, len(n)]) + n + crc + tail
    return bytes([len(h), sum(h) & 255]) + h + ext + p + b"\0"


# ---- ProTracker 3 ------------------------------------------------------------------------------------------------
class Pt3:
    """samples: {1-31: (loop, [(b0, b1, tone), ...])}; ornaments: {0-15: (loop, [half tones])}; patterns: three strings of bytes each"""
    def __init__(self, version=6, speed=3, table=1, loop=0):
        self.head = version, speed, table, loop
        self.samples = {1: (0, [(1, 0x8F, 0)])}
        self.ornaments = {0: (0, [0])}
        self.patterns, self.order = [], []

    def song(self, name="A module", by="Somebody"):
        v, speed, table, loop = self.head
        h = bytearray(b"ProTracker 3.%d compilation of " % v)
        h += name.encode().ljust(32) + b" by " + by.encode().ljust(32) + b" "
        assert len(h) == 0x63, len(h)
        h += bytes([table, speed, len(self.order), loop]) + bytes(2 + 64 + 32) + bytes(3 * p for p in self.order) + b"\xFF"

        def put(at):
            struct.pack_into("<H", h, at, len(h))
        put(0x67)
        pats = len(h)
        h += bytes(6 * len(self.patterns))
        for i, p in enumerate(self.patterns):
            for c in range(3):
                put(pats + 6 * i + 2 * c)
                h += bytes(p[c]) + b"\0"
        for k in range(32):
            loop_, steps = self.samples.get(k, self.samples[1])
            put(0x69 + 2 * k)
            h += bytes([loop_, len(steps)]) + b"".join(bytes([a, b]) + struct.pack("<h", t) for a, b, t in steps)
        for k in range(16):
            loop_, steps = self.ornaments.get(k, self.ornaments[0])
            put(0xA9 + 2 * k)
            h += bytes([loop_, len(steps)]) + bytes(s & 255 for s in steps)
        return bytes(h)
