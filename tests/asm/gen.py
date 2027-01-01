"""Sources for the assembler's tests (tests/asm.py): every instruction that the Z80 has, and programs made at random that
RASM reads as well."""
import random

R8 = ["b", "c", "d", "e", "h", "l", "(hl)", "a"]
HALF = ["ixh", "ixl", "iyh", "iyl"]
IND = ["(ix+5)", "(iy-3)", "(ix)", "(iy+127)", "(ix-128)"]
CC = ["nz", "z", "nc", "c", "po", "pe", "p", "m"]


def instructions():
    out = ["ld %s,%s" % (a, b) for a in R8 for b in R8 if not a == b == "(hl)"] + ["ld %s,#12" % a for a in R8]
    for x in HALF:
        for b in "bcdea":
            out += ["ld %s,%s" % (x, b), "ld %s,%s" % (b, x)]
        out.append("ld %s,200" % x)
    out += ["ld %s%s,%s%s" % (p, a, p, b) for p in ("ix", "iy") for a in "hl" for b in "hl"]
    for d in IND:
        for b in "bcdehla":
            out += ["ld %s,%s" % (b, d), "ld %s,%s" % (d, b)]
        out.append("ld %s,99" % d)
    out += ["ld a,(bc)", "ld a,(de)", "ld (bc),a", "ld (de),a", "ld a,(#1234)", "ld (#1234),a", "ld a,i", "ld a,r", "ld i,a", "ld r,a",
            "ld sp,hl", "ld sp,ix", "ld sp,iy"]
    for p in ("bc", "de", "hl", "sp", "ix", "iy"):
        out += ["ld %s,#1234" % p, "ld %s,(#1234)" % p, "ld (#1234),%s" % p, "inc " + p, "dec " + p]
    out += [o + x for o in ("add a,", "adc a,", "sub ", "sbc a,", "and ", "xor ", "or ", "cp ", "inc ", "dec ") for x in R8 + HALF + IND]
    out += [o + "77" for o in ("add a,", "adc a,", "sub ", "sbc a,", "and ", "xor ", "or ", "cp ")]
    out += [o + " hl," + p for p in ("bc", "de", "hl", "sp") for o in ("add", "adc", "sbc")]
    out += ["add %s,%s" % (i, p) for i in ("ix", "iy") for p in ("bc", "de", i, "sp")]
    shifts = ("rlc", "rrc", "rl", "rr", "sla", "sra", "sll", "srl")
    out += [o + " " + x for o in shifts for x in R8 + IND]
    out += ["%s %d,%s" % (o, n, x) for o in ("bit", "res", "set") for n in range(8) for x in R8 + IND[:2]]
    for c in CC:
        out += ["jp %s,#1234" % c, "call %s,#1234" % c, "ret " + c]
    out += ["jp #1234", "call #1234", "ret", "jp (hl)", "jp (ix)", "jp (iy)", "djnz $", "djnz $+100", "jr $-100"]
    out += ["jr %s$" % c for c in ("", "nz,", "z,", "nc,", "c,")] + ["rst %d" % n for n in range(0, 64, 8)]
    for p in ("bc", "de", "hl", "af", "ix", "iy"):
        out += ["push " + p, "pop " + p]
    out += ["ex de,hl", "ex af,af'", "ex (sp),hl", "ex (sp),ix", "ex (sp),iy", "in a,(#FE)", "out (#FE),a", "out (c),0", "im 0", "im 1", "im 2"]
    for b in "bcdehla":
        out += ["in %s,(c)" % b, "out (c),%s" % b]
        for d in IND[:2]:
            out += ["rlc %s,%s" % (d, b), "set 3,%s,%s" % (d, b), "res 7,%s,%s" % (d, b)]
    return out + ("nop halt di ei exx daa cpl scf ccf rla rra rlca rrca neg reti retn ldi ldir ldd lddr cpi cpir cpd cpdr "
                  "ini inir ind indr outi otir outd otdr rrd rld").split()


OPS = [("+", lambda a, b: a + b), ("-", lambda a, b: a - b), ("*", lambda a, b: a * b), ("&", lambda a, b: a & b), ("|", lambda a, b: a | b),
       ("^", lambda a, b: a ^ b), ("<<", lambda a, b: a << b), (">>", lambda a, b: a >> b), ("==", lambda a, b: int(a == b)),
       ("!=", lambda a, b: int(a != b)), ("<", lambda a, b: int(a < b)), (">=", lambda a, b: int(a >= b)),
       ("&&", lambda a, b: int(bool(a and b))), ("||", lambda a, b: int(bool(a or b)))]


class Gen:
    """a program: text() is its source. Nothing in it depends on where it is but whole addresses, if `moves`"""

    def __init__(self, seed, moves):
        self.r = random.Random(seed)
        self.moves = moves
        self.const, self.labels, self.macros = [], ["lab%d" % k for k in range(self.r.randint(3, 25))], []
        self.plain = [i for i in instructions() if "$" not in i and "1234" not in i]

    def number(self):
        r, v = self.r, self.r.choice((self.r.randint(0, 9), self.r.randint(0, 255), self.r.randint(0, 65535)))
        return r.choice(("%d" % v, "#%X" % v, "#%x" % v, "%%%s" % bin(v)[2:], "0x%X" % v)), v

    def sum(self, deep=0):              # a sum and what it comes to: 0 to 65535 at every step
        r = self.r
        k = r.random()
        if deep > 1 or k < 0.35:
            if self.const and r.random() < 0.3:
                return r.choice(self.const)
            return self.number()
        for _ in range(30):
            a, x = self.sum(deep + 1)
            b, y = self.sum(deep + 1)
            s, f = r.choice(OPS)
            if s in ("<<", ">>"):
                y = r.randint(0, 9)
                b = str(y)
            v = f(x, y)
            if 0 <= v <= 65535:
                sp = r.choice(("", " "))
                return "(%s%s%s%s%s)" % (a, sp, s, sp, b), v
        return self.number()

    def bare(self):                     # without brackets: the signs bind by themselves
        r = self.r
        n = r.randint(2, 4)             # (never more than 65535 on the way: RASM counts on, we have 16 bits)
        x = [str(r.randint(0, 12)) for _ in range(n)]
        o = [r.choice(("+", "*", "&", "|", "^", "==", "!=", "<", ">", "<=", ">=")) for _ in range(n - 1)]
        k = r.randrange(n)
        if 0 < k and (k == n - 1 or o[k] not in "+*") and r.random() < 0.4:
            o[k - 1], x[k] = r.choice(("<<", ">>")), str(r.randint(0, 2))
        return x[0] + "".join(" %s %s" % p for p in zip(o, x[1:]))

    def address(self):
        r = self.r
        a = r.choice(self.labels)
        return r.choice((a, a + "+%d" % r.randint(0, 99), "%s-%d" % (a, r.randint(0, 9)), "(%s+2*%d)" % (a, r.randint(0, 9)),
                         "%d+%s" % (r.randint(0, 9), a), "%s+(%s-%s)" % (a, r.choice(self.labels), r.choice(self.labels))))

    def text_(self):
        q = self.r.choice("\"'")
        t = "".join(self.r.choice("abc XYZ,;:()12#{+") for _ in range(self.r.randint(2, 12)))
        return q + t.replace("{", "") + q

    def line(self, deep=0):
        r, k = self.r, self.r.random()
        if k < 0.35:
            return ["        " + r.choice(self.plain)]
        if k < 0.50:
            i = r.choice(("ld hl,%s", "ld (%s),hl", "ld bc,(%s)", "jp %s", "call nz,%s", "ld a,(%s)", "ld ix,%s", "ld (%s),sp", "dw %s", "dw %s,7"))
            a = self.address()
            return ["        " + i % (a if "(%s" in i or a[0] != "(" else "0+" + a)]     # (jp (x) is not jp x)
        if k < 0.58:
            return ["        db " + ",".join(r.choice((self.text_(), "(%s)&255" % self.sum()[0], "-%d" % r.randint(1, 128), "'%s'" % r.choice("aZ9;"))) for _ in range(r.randint(1, 4)))]
        if k < 0.68:
            return ["        dw " + ",".join(r.choice((self.sum()[0], self.bare(), "%s-%s" % (r.choice(self.labels), r.choice(self.labels)))) for _ in range(r.randint(1, 3)))]
        if k < 0.72:
            return ["        ds %d%s" % (r.randint(0, 20), r.choice(("", ",%d" % r.randint(0, 255))))]
        if k < 0.78 and not deep:
            self.n = getattr(self, "n", 0) + 1
            s, v = self.sum()
            self.const.append(("c%d" % self.n, v))
            return ["c%d%sequ %s" % (self.n, r.choice((" ", "  ", "\t")), s)]
        if k < 0.84 and deep < 2:
            s, v = self.sum()
            n = len(self.const)
            a = self.block(deep + 1)
            out = ["        if %s" % s] + a
            if r.random() < 0.6:
                out += ["        else"] + self.block(deep + 1)
            del self.const[n:]
            return out + ["        endif"]
        if k < 0.89 and deep < 2:
            return ["        repeat %d" % r.randint(1, 4)] + self.block(deep + 1) + ["        rend"]
        if k < 0.95 and self.macros and deep < 2:
            m, n = r.choice(self.macros)
            return ["        %s %s" % (m, ",".join(str(r.randint(0, 255)) for _ in range(n)))]
        return ["        ld %s,%s ; a word; and: more" % (r.choice("abcdehl"), str(r.randint(0, 255))), "        nop : inc hl:dec de"]

    def block(self, deep):
        return [x for _ in range(self.r.randint(1, 3)) for x in self.line(deep)]

    def macro(self, k):
        n = self.r.randint(1, 4)
        a = ["p%s" % "abcd"[i] for i in range(n)]
        self.macros.append(("mac%d" % k, n))
        body = ["        db {%s},{%s}+0" % (self.r.choice(a), self.r.choice(a)) for _ in range(self.r.randint(1, 3))]
        return ["        macro mac%d %s" % (k, ",".join(a))] + body + ["        ld a,{%s}" % a[0], "@so     djnz @so", "        mend"]

    def text(self):
        out = ["; made at random"]
        for k in range(self.r.randint(0, 3)):
            out += self.macro(k)
        for k, a in enumerate(self.labels):
            out += [a + self.r.choice((":", "")) + self.r.choice(("", " nop", " ld a,%d" % k))]
            for _ in range(self.r.randint(0, 7)):
                out += self.line()
            if self.r.random() < 0.4:
                out += [".so     dec b", "        jr nz,.so"]
        return "\n".join(out) + "\n"
