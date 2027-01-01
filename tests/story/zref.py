"""zref - a plain Z-machine in Python, for tests/story.py to hold sdk/story against: written from the standard's text, with none of
the other's ways (its memory is one array, its stack a list of routines)."""
import sys

A2 = " \n0123456789.,!?_#'\"/\\-:()"


class Halt(Exception):
    pass


class Z:
    def __init__(self, story, keys, seed=1, limit=5000000):
        self.orig = story
        self.m = bytearray(story)
        self.v = story[0]
        self.keys, self.out, self.rnd, self.limit = list(keys), [], seed, limit
        self.seq = self.cnt = 0
        self.streams, self.screen, self.win = [], True, 0
        self.saved, self.undo = {}, None
        self.stack = [dict(pc=0, loc=[], st=[], var=None, argc=0)]
        self.static = self.w(14)
        self.pc = self.w(6)
        self.tell()
        self.steps = 0

    def tell(self):
        f = self.m[1]
        if self.v == 3:
            self.m[1] = f & 0x8F | 0x20
        else:
            self.m[1] = f & 0x40 | 0x90
            self.m[0x1E:0x22] = bytes([6, ord("L"), 255, 80])
        if self.v >= 5:
            self.m[0x22:0x28] = bytes([0, 80, 0, 255, 1, 1])
            self.m[0x2C:0x2E] = bytes([2, 9])
            self.m[0x11] &= 0x57
        self.m[0x32:0x34] = bytes([1, 0])

    b = lambda self, a: self.m[a]

    def w(self, a):
        return self.m[a] << 8 | self.m[a + 1]

    def sb(self, a, v):
        assert a < self.static, "writes at %x" % a
        self.m[a] = v & 255

    def sw(self, a, v):
        self.sb(a, v >> 8)
        self.sb(a + 1, v)

    def byte(self):
        self.pc += 1
        return self.m[self.pc - 1]

    def get(self, n, peek=False):
        f = self.stack[-1]
        if n == 0:
            return f["st"][-1] if peek else f["st"].pop()
        return f["loc"][n - 1] if n < 16 else self.w(self.w(12) + 2 * (n - 16))

    def set(self, n, v, peek=False):
        f, v = self.stack[-1], v & 0xFFFF
        if n == 0:
            if peek and f["st"]:
                f["st"][-1] = v
            else:
                f["st"].append(v)
        elif n < 16:
            f["loc"][n - 1] = v
        else:
            self.sw(self.w(12) + 2 * (n - 16), v)

    def store(self, v):
        self.set(self.byte(), v)

    def ret(self, v):
        f = self.stack.pop()
        self.pc = f["pc"]
        if f["var"] is not None:
            self.set(f["var"], v)

    def branch(self, yes):
        b = self.byte()
        d = b & 63
        if not b & 64:
            d = d << 8 | self.byte()
            if d > 8191:
                d -= 16384
        if bool(b & 128) == bool(yes):
            if d in (0, 1):
                self.ret(d)
            else:
                self.pc += d - 2

    def unpack(self, p):
        return p * {3: 2, 4: 4, 5: 4, 8: 8}[self.v]

    def call(self, args, store):
        var = self.byte() if store else None
        if not args[0]:
            if store:
                self.set(var, 0)
            return
        back, self.pc = self.pc, self.unpack(args[0])
        loc = []
        for k in range(self.byte()):
            d = 0
            if self.v < 5:
                d = self.byte() << 8
                d |= self.byte()
            loc.append(args[k + 1] if k + 1 < len(args) else d)
        self.stack.append(dict(pc=back, loc=loc, st=[], var=var, argc=len(args) - 1))

    # ---- texts
    def put(self, c):
        if self.streams:
            t = self.streams[-1]
            self.sb(t[0] + 2 + t[1], c)
            t[1] += 1
        elif self.screen and not self.win:
            self.out.append("\n" if c == 13 else chr(c))

    def puts(self, s):
        for c in s:
            self.put(13 if c == "\n" else ord(c))

    def text(self, a, deep=0):
        z, end = [], False
        while not end:
            w = self.w(a)
            a += 2
            end = w & 0x8000
            z += [w >> 10 & 31, w >> 5 & 31, w & 31]
        k = s = 0
        while k < len(z):
            c = z[k]
            k += 1
            if c in (1, 2, 3):
                if k < len(z):
                    self.text(2 * self.w(self.w(0x18) + 2 * (32 * (c - 1) + z[k])), 1)
                    k += 1
                s = 0
            elif c in (4, 5):
                s = c - 3
            elif c == 0:
                self.put(32)
                s = 0
            elif s == 2 and c == 6:
                if k + 1 < len(z):
                    self.put(z[k] << 5 | z[k + 1])
                k += 2
                s = 0
            else:
                ch = (chr(91 + c) if s == 0 else chr(59 + c) if s == 1 else A2[c - 6])
                self.puts(ch)
                s = 0
        return a

    def encode(self, t):
        z = []
        for c in t.lower():
            if c.isalpha():
                z.append(ord(c) - 91)
            elif c in A2[2:]:
                z += [5, 6 + A2.index(c)]
            else:
                z += [5, 6, ord(c) >> 5, ord(c) & 31]
        n = 6 if self.v < 4 else 9
        z = (z + [5] * n)[:n]
        out = b""
        for k in range(0, n, 3):
            out += (z[k] << 10 | z[k + 1] << 5 | z[k + 2] | (k + 3 == n) << 15).to_bytes(2, "big")
        return out

    def tokenise(self, text, parse, dic=0, only=0):
        dic = dic or self.w(8)
        seps = [chr(c) for c in self.m[dic + 1:dic + 1 + self.m[dic]]]
        at = dic + 1 + len(seps)
        each, count = self.m[at], self.w(at + 1)
        size = 4 if self.v < 4 else 6
        known = {bytes(self.m[at + 3 + k * each:at + 3 + k * each + size]): at + 3 + k * each for k in range(count)}
        if self.v < 5:
            a, s = text + 1, ""
            while self.m[a + len(s)]:
                s += chr(self.m[a + len(s)])
            first = 1
        else:
            s = self.m[text + 2:text + 2 + self.m[text + 1]].decode("latin-1")
            first = 2
        toks, k = [], 0
        while k < len(s):
            if s[k] == " ":
                k += 1
            elif s[k] in seps:
                toks.append((k, 1))
                k += 1
            else:
                e = k
                while e < len(s) and s[e] != " " and s[e] not in seps:
                    e += 1
                toks.append((k, e - k))
                k = e
        toks = toks[:self.m[parse]]
        self.sb(parse + 1, len(toks))
        for i, (at, n) in enumerate(toks):
            w = known.get(self.encode(s[at:at + n]), 0)
            if w or not only:
                self.sw(parse + 2 + 4 * i, w)
            self.sb(parse + 4 + 4 * i, n)
            self.sb(parse + 5 + 4 * i, at + first)

    # ---- objects
    def o(self, n):
        return self.w(10) + (62 + 9 * (n - 1) if self.v < 4 else 126 + 14 * (n - 1))

    def rel(self, n, k):
        if not n:
            return 0
        return self.m[self.o(n) + 4 + k] if self.v < 4 else self.w(self.o(n) + 6 + 2 * k)

    def setrel(self, n, k, v):
        if self.v < 4:
            self.sb(self.o(n) + 4 + k, v)
        else:
            self.sw(self.o(n) + 6 + 2 * k, v)

    def remove(self, n):
        p = self.rel(n, 0)
        if p:
            kids, k = [], self.rel(p, 2)
            while k:
                kids.append(k)
                k = self.rel(k, 1)
            i = kids.index(n)
            if i:
                self.setrel(kids[i - 1], 1, self.rel(n, 1))
            else:
                self.setrel(p, 2, self.rel(n, 1))
            self.setrel(n, 0, 0)
            self.setrel(n, 1, 0)

    def props(self, n):                 # number, where its bytes are, how many, in the order they have
        a = self.w(self.o(n) + (7 if self.v < 4 else 12))
        a += 1 + 2 * self.m[a]
        out = []
        while self.m[a]:
            s = self.m[a]
            if self.v < 4:
                num, ln, d = s & 31, (s >> 5) + 1, a + 1
            elif s & 128:
                num, ln, d = s & 63, self.m[a + 1] & 63 or 64, a + 2
            else:
                num, ln, d = s & 63, 1 + (s >> 6 & 1), a + 1
            out.append((num, d, ln))
            a = d + ln
        return out

    def prop(self, n, p):
        return next(((d, ln) for num, d, ln in self.props(n) if num == p), None) if n else None

    def random(self, r):
        r = r - 65536 if r > 32767 else r
        if r <= 0:
            self.seq = self.cnt = 0
            if r < 0:
                if r > -1000:
                    self.seq = -r
                self.rnd = -r
            else:
                self.rnd = 12345 | 1
            return 0
        if self.seq:
            self.cnt = self.cnt + 1 if self.cnt < self.seq else 1
            return (self.cnt - 1) % r + 1
        self.rnd = (self.rnd * 25173 + 13849) & 0xFFFF
        return (self.rnd >> 4 | (self.rnd << 12) & 0xFFFF) % r + 1

    # ---- the steps
    def run(self):
        try:
            while True:
                self.steps += 1
                if self.steps > self.limit:
                    raise Halt("no end")
                self.step()
        except Halt as e:
            self.why = str(e)
        return "".join(self.out)

    def line(self):
        if not self.keys:
            raise Halt("no more keys")
        return self.keys.pop(0)

    def state(self):
        return (bytes(self.m[:self.static]), [dict(f, loc=list(f["loc"]), st=list(f["st"])) for f in self.stack], self.pc)

    def back_to(self, s):
        self.m[:self.static] = s[0]
        self.stack = [dict(f, loc=list(f["loc"]), st=list(f["st"])) for f in s[1]]
        self.pc = s[2]
        self.tell()

    def step(self):
        v, start = self.v, self.pc
        b = self.byte()
        kinds = []
        if b < 128:
            op, form = b & 31, 2
            kinds = [2 if b & 64 else 1, 2 if b & 32 else 1]
        elif b < 192:
            form, op = (0, b & 15) if b >= 176 else (1, b & 15)
            if b == 190 and v >= 5:
                form, op = 4, self.byte()
                t = self.byte()
                kinds = [t >> s & 3 for s in (6, 4, 2, 0)]
            elif form:
                kinds = [b >> 4 & 3]
        else:
            form, op = (2 if b < 224 else 3), b & 31
            t = self.byte()
            kinds = [t >> s & 3 for s in (6, 4, 2, 0)]
            if b in (236, 250):
                t = self.byte()
                kinds += [t >> s & 3 for s in (6, 4, 2, 0)]
        if 3 in kinds:
            kinds = kinds[:kinds.index(3)]
        a = []
        for k in kinds:
            if k == 0:
                x = self.byte() << 8
                a.append(x | self.byte())
            else:
                x = self.byte()
                a.append(x if k == 1 else self.get(x))
        s = [x - 65536 if x > 32767 else x for x in a]
        x, y = (a + [0, 0])[:2]
        sx, sy = (s + [0, 0])[:2]
        if form == 2:
            if op == 1: self.branch(x in a[1:])
            elif op == 2: self.branch(sx < sy)
            elif op == 3: self.branch(sx > sy)
            elif op in (4, 5):
                n = (self.get(x, True) + (1 if op == 5 else -1)) & 0xFFFF
                self.set(x, n, True)
                n = n - 65536 if n > 32767 else n
                self.branch(n > sy if op == 5 else n < sy)
            elif op == 6: self.branch(self.rel(x, 0) == y)
            elif op == 7: self.branch(x & y == y)
            elif op == 8: self.store(x | y)
            elif op == 9: self.store(x & y)
            elif op in (10, 11, 12):
                at, bit = self.o(x) + y // 8, 128 >> y % 8
                if op == 10: self.branch(self.m[at] & bit)
                elif op == 11: self.sb(at, self.m[at] | bit)
                else: self.sb(at, self.m[at] & ~bit)
            elif op == 13: self.set(x, y, True)
            elif op == 14:
                self.remove(x)
                self.setrel(x, 0, y)
                self.setrel(x, 1, self.rel(y, 2))
                self.setrel(y, 2, x)
            elif op == 15: self.store(self.w((x + 2 * y) & 0xFFFF))
            elif op == 16: self.store(self.m[(x + y) & 0xFFFF])
            elif op == 17:
                p = self.prop(x, y)
                self.store(self.w(self.w(10) + 2 * (y - 1)) if not p else self.m[p[0]] if p[1] == 1 else self.w(p[0]))
            elif op == 18: self.store((self.prop(x, y) or (0,))[0])
            elif op == 19:
                n = [p[0] for p in self.props(x)] + [0]
                self.store(n[0] if not y else n[n.index(y) + 1])
            elif op == 20: self.store(x + y)
            elif op == 21: self.store(x - y)
            elif op == 22: self.store(x * y)
            elif op in (23, 24):
                q = abs(sx) // abs(sy) * (1 if (sx < 0) == (sy < 0) else -1)
                self.store(q if op == 23 else sx - q * sy)
            elif op in (25, 26): self.call(a, op == 25)
            elif op == 28:
                del self.stack[y:]
                self.ret(x)
            else: raise Halt("2OP %d at %x" % (op, start))
        elif form == 1:
            if op == 0: self.branch(x == 0)
            elif op in (1, 2):
                r = self.rel(x, op)
                self.store(r)
                self.branch(r)
            elif op == 3: self.store(self.rel(x, 0))
            elif op == 4:
                c = self.m[x - 1]
                self.store(0 if not x else (c >> 5) + 1 if v < 4 else (c & 63 or 64) if c & 128 else 1 + (c >> 6 & 1))
            elif op in (5, 6): self.set(x, self.get(x, True) + (1 if op == 5 else -1), True)
            elif op == 7: self.text(x)
            elif op == 8: self.call(a, True)
            elif op == 9: self.remove(x)
            elif op == 10:
                p = self.w(self.o(x) + (7 if v < 4 else 12))
                if self.m[p]: self.text(p + 1)
            elif op == 11: self.ret(x)
            elif op == 12: self.pc += sx - 2
            elif op == 13: self.text(self.unpack(x))
            elif op == 14: self.store(self.get(x, True))
            elif v < 5: self.store(~x)
            else: self.call(a, False)
        elif form == 0:
            if op in (0, 1): self.ret(1 - op)
            elif op in (2, 3):
                self.pc = self.text(self.pc)
                if op == 3:
                    self.put(13)
                    self.ret(1)
            elif op == 5 or op == 6:
                self.keep(op == 5)
            elif op == 7:
                f = self.m[0x11] & 3
                self.m[:] = self.orig
                self.tell()
                self.m[0x11] = self.m[0x11] & 0xFC | f
                self.stack, self.pc, self.streams, self.screen, self.win = [dict(pc=0, loc=[], st=[], var=None, argc=0)], self.w(6), [], True, 0
            elif op == 8: self.ret(self.get(0))
            elif op == 9:
                if v < 5: self.get(0)
                else: self.store(len(self.stack))
            elif op == 10: raise Halt("quit")
            elif op == 11: self.put(13)
            elif op == 13:
                n = self.w(0x1A) * {3: 2, 4: 4, 5: 4, 8: 8}[v]
                self.branch(sum(self.orig[64:n]) & 0xFFFF == self.w(0x1C))
            elif op == 15: self.branch(True)
            elif op not in (4, 12): raise Halt("0OP %d at %x" % (op, start))
        elif form == 4:
            if op in (2, 3):
                x = sx & 0xFFFFFFFF if op == 3 else x
                x = sx if op == 3 else x
                self.store(x << sy if sy >= 0 else x >> -sy)
            elif op == 4: self.store(4 if x in (1, 4) else 0)
            elif op == 9:
                n = self.pc
                self.undo = self.state()
                self.store(1)
            elif op == 10:
                if self.undo:
                    self.back_to(self.undo)
                    self.store(2)
                else: self.store(0)
            elif op in (0, 1): self.keep(op == 0)
            elif op == 11: self.out.append(chr(x))
            else: raise Halt("EXT %d at %x" % (op, start))
        elif op in (0, 12): self.call(a, True)
        elif op in (25, 26): self.call(a, False)
        elif op == 1: self.sw((x + 2 * y) & 0xFFFF, a[2])
        elif op == 2: self.sb((x + y) & 0xFFFF, a[2])
        elif op == 3:
            d, n = self.prop(x, y)
            if n == 1: self.sb(d, a[2])
            else: self.sw(d, a[2])
        elif op == 4:
            t = self.line()
            self.out.append(t + "\n")
            t = t.lower()
            if v < 5:
                t = t[:self.m[x] - 1]
                for k, c in enumerate(t + "\0"): self.sb(x + 1 + k, ord(c))
            else:
                t = t[:self.m[x]]
                self.sb(x + 1, len(t))
                for k, c in enumerate(t): self.sb(x + 2 + k, ord(c))
            if len(a) > 1 and y: self.tokenise(x, y)
            if v >= 5: self.store(13)
        elif op == 5: self.put(x)
        elif op == 6: self.puts(str(sx))
        elif op == 7: self.store(self.random(x))
        elif op == 8: self.set(0, x)
        elif op == 9:
            n = self.get(0)
            self.set(x, n, True)
        elif op == 11: self.win = x
        elif op == 19:
            if abs(sx) == 1: self.screen = sx > 0
            elif sx == 3: self.streams.append([y, 0])
            elif sx == -3 and self.streams:
                t = self.streams.pop()
                self.sw(t[0], t[1])
        elif op == 23:
            f = a[3] if len(a) > 3 else 0x82
            hit = next((y + k * (f & 127) for k in range(a[2]) if (self.w(y + k * (f & 127)) if f & 128 else self.m[y + k * (f & 127)]) == x), 0)
            self.store(hit)
            self.branch(hit)
        elif op == 24: self.store(~x)
        elif op == 27: self.tokenise(x, y, *a[2:])
        elif op == 28:
            t = bytes(self.m[x + a[2]:x + a[2] + y]).decode("latin-1")
            for k, c in enumerate(self.encode(t) + b"\0\0"[:max(0, 6 - len(self.encode(t)))]): self.sb(a[3] + k, c)
        elif op == 29:
            n = abs(s[2])
            if not y:
                for k in range(n): self.sb(x + k, 0)
            else:
                d = bytes(self.m[x:x + n])
                if s[2] > 0:
                    for k in range(n): self.sb(y + k, d[k])
                else:
                    for k in range(n): self.sb(y + k, self.m[x + k])
        elif op == 30:
            w, h, sk = y, a[2] if len(a) > 2 else 1, a[3] if len(a) > 3 else 0
            for r in range(h):
                if r: self.put(13)
                for k in range(w): self.put(self.m[x + r * (w + sk) + k])
        elif op == 31: self.branch(x <= self.stack[-1]["argc"])
        elif op in (10, 13, 14, 15, 17, 18, 20, 21): pass
        else: raise Halt("VAR %d at %x" % (op, start))

    def keep(self, out):
        self.out.append("Save in [%s]: " % self.name if out else "Restore from [%s]: " % self.name)
        n = self.line()
        self.out.append(n + "\n")
        self.name = n or self.name
        if out:
            self.saved[self.name] = self.state()
            r = 1
        else:
            r = 0
            if self.name in self.saved:
                f = self.m[0x11] & 3
                self.back_to(self.saved[self.name])
                self.m[0x11] = self.m[0x11] & 0xFC | f
                r = 2
                self.win = 0
        self.branch(r) if self.v < 4 else self.store(r)

    name = "lastdisc.sav"


if __name__ == "__main__":
    z = Z(open(sys.argv[1], "rb").read(), sys.stdin.read().splitlines(), int(sys.argv[2]) if len(sys.argv) > 2 else 1)
    sys.stdout.write(z.run())
    print("\n[%s, %d steps]" % (z.why, z.steps), file=sys.stderr)
