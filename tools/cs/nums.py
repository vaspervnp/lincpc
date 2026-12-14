"""lcs, the C# compiler for LinCPC: numbers.

Which type two numbers are worked out in, how one becomes another, what a
constant looks like in C++ and as text. int and uint are the C++ compiler's
own 32 bits and float its float; long, ulong and double are "big" (types.py):
their arithmetic is a call of csnum.cpp with the addresses of the operands
and of a place for the result.
"""
import math, struct
from . import ranges

from .types import (T, Val, BOOL, BYTE, CHAR, SHORT, USHORT, INT, UINT, SBYTE, LONG, ULONG, FLOAT, DOUBLE, STRING,
                    WIDENS, DECIMAL)

INT_MIN = -2147483648


def single(x):
    """x as a float holds it."""
    try:
        return struct.unpack("<f", struct.pack("<f", x))[0]
    except OverflowError:
        return math.copysign(math.inf, x)


def digits_of(x, is_single):
    """The shortest digits that give x back, and where the point is: x = 0.d1d2... * 10^scale."""
    if is_single:
        for p in range(1, 10):
            text = "%.*e" % (p - 1, x)
            if single(float(text)) == x:
                break
    else:
        text = "%.16e" % x
        for p in range(1, 18):
            t = "%.*e" % (p - 1, x)
            if float(t) == x:
                text = t
                break
    mant, exp = text.split("e")
    digits = mant.replace(".", "").replace("-", "").rstrip("0") or "0"
    return digits, int(exp) + 1


def real_text(x, is_single):
    """What .NET's ToString() makes of a double or a float."""
    if x != x:
        return "NaN"
    if x in (math.inf, -math.inf):
        return "Infinity" if x > 0 else "-Infinity"
    sign = "-" if math.copysign(1.0, x) < 0 else ""
    if x == 0:
        return sign + "0"
    digits, scale = digits_of(abs(x), is_single)
    n = len(digits)
    most = max(n, 9 if is_single else 17)
    if scale > most or scale < -3:
        e = scale - 1
        return "%s%s%sE%s%02d" % (sign, digits[0], "." + digits[1:] if n > 1 else "", "+" if e >= 0 else "-", abs(e))
    if scale <= 0:
        return sign + "0." + "0" * -scale + digits
    if scale >= n:
        return sign + digits + "0" * (scale - n)
    return sign + digits[:scale] + "." + digits[scale:]

from .lex import CsError


class Nums:
    # ---- constants ----
    def number(self, v, t):
        """The constant v of type t as C++ text."""
        if t is BOOL:
            return "1" if v else "0"
        if t is DECIMAL:                # v: a whole number, or (digits as a number, how many behind the point)
            digits, scale = v if isinstance(v, tuple) else (v, 0)
            neg, digits = digits < 0, abs(digits)
            if digits >> 96 or scale > 28:
                raise CsError("the number does not fit in a decimal", 0, self.path)
            return self.konst(digits & 0xFFFFFFFF, (digits >> 32) & 0xFFFFFFFF, digits >> 64,
                              scale | (0x80000000 if neg and digits else 0))
        if t in (LONG, ULONG):
            v &= (1 << 64) - 1
            return self.konst(v & 0xFFFFFFFF, v >> 32)
        if t is DOUBLE:
            bits = struct.unpack("<Q", struct.pack("<d", v))[0]
            return self.konst(bits & 0xFFFFFFFF, bits >> 32)
        if t is FLOAT:
            if v != v or v in (math.inf, -math.inf):
                return "(1.0e30 * 1.0e30)" if v > 0 else "(-1.0e30 * 1.0e30)"      # (the C++ compiler has no NaN)
            text = repr(float(v))
            if "e" not in text and "." not in text:
                text += ".0"
            if "e" in text and "." not in text.split("e")[0]:
                text = text.replace("e", ".0e")
            return "(%s)" % text if v < 0 or text.startswith("-") else text
        if v == INT_MIN:
            return "((long)0x80000000)"
        return "(%d)" % v if v < 0 else str(v)

    def konst(self, *words):
        """Eight bytes of constant (a long, a double), or sixteen (a decimal): the C++ for their address."""
        if words not in self.konsts:
            self.konsts[words] = "cs_K%d" % (len(self.konsts) + 1)
        return "((%s *)%s)" % ("cs_Q" if len(words) == 2 else "cs_M", self.konsts[words])

    def konst_lines(self, text):
        return ["const unsigned long %s[%d] = { %s };" % (name, len(words), ", ".join(str(w) for w in words))
                for words, name in self.konsts.items() if name + ")" in text]

    def mov(self, t):
        """The routine that copies a value of the big type t."""
        return self.rt("cs_mmov" if t.bits == 128 else "cs_qmov")

    # ---- one number as another ----
    def num_can(self, v, t):
        """May the number v become a t without a cast? -> how far that is, or None."""
        s = v.t
        if s is BOOL or t is BOOL:
            return None
        if t.name in WIDENS.get(s.name, ()):
            return 1 + WIDENS[s.name].index(t.name)
        if v.const is not None and not t.real and t is not CHAR:
            if s is INT or (s is LONG and t is ULONG):  # a constant that fits
                lo, hi = t.range()
                return 2 if lo <= v.const <= hi else None
        return None

    def place_for(self, t):
        """A variable of the function for a big value: the C++ for its address."""
        return "&" + self.temp(t.ctype())

    def num_conv(self, v, t):
        """The number v as a t, the way a cast does it (what does not fit is cut off)."""
        s = v.t
        if s is t:
            return v
        if s is DECIMAL or t is DECIMAL:
            return self.dec_conv(v, t)
        if v.const is not None and not isinstance(v.const, str):
            c = v.const
            if t.real:
                c = float(c)
                if t is FLOAT:
                    c = single(c)
            else:
                if s.real:
                    c = 0 if (c != c or c in (math.inf, -math.inf)) else int(c)
                c = t.wrap(int(c))
            return self.const(c, t)
        keep = dict(pure=v.pure, simple=v.simple)
        if t is SBYTE:
            inner = v if not (s.big or s.real) else self.num_conv(v, INT)
            # its low eight bits, the eighth the sign: worked out where it stands, in 16 bits (plan item 69)
            m = getattr(inner, "m16", None) or getattr(inner, "code16", None)
            return Val("(((%s & 255) ^ 128) - 128)" % (m or "((int)%s)" % inner.code), t, pure=v.pure, simple=v.simple)
        if not s.big and not t.big:
            if s is FLOAT and t.bits < 32:
                return Val("((%s)(long)%s)" % (t.ctype(), v.code), t, **keep)
            if t is FLOAT and s.bits < 32:
                return Val("((float)(long)%s)" % v.code, t, **keep)
            if t is FLOAT and s is UINT:
                return Val("%s(%s)" % (self.rt("cs_utof"), v.code), t, pure=v.pure, simple=False)
            if s is FLOAT and t is UINT:
                return Val("%s(%s)" % (self.rt("cs_ftou"), v.code), t, pure=v.pure, simple=False)
            out = Val("((%s)%s)" % (t.ctype(), v.code), t, **keep)
            if t in (SHORT, USHORT, BYTE, CHAR) and s in (INT, UINT) and \
                    (getattr(v, "m16", None) or getattr(v, "code16", None)):
                out = Val("((%s)%s)" % (t.ctype(), self.as16(v)), t, **keep)  # (worked out in 16 bits: Val.m16)
            r = None if s.real or t.real else self.rng_of(v)
            if r is not None and t in (INT, SHORT, USHORT, BYTE, SBYTE, CHAR) and \
                    t.wrap(r[0]) == r[0] and t.wrap(r[1]) == r[1]:
                out.rng = r                     # (int)e of an enum, a byte, a short: what is known of the
                if t is INT:                    # value stays known, and so does its form in 16 bits
                    out.code16 = self.as16(v)
            return out
        if t in (LONG, ULONG):
            if s in (LONG, ULONG):
                return Val(v.code, t, **keep)
            if s is DOUBLE:
                return Val("%s(%s, %s, %d)" % (self.rt("cs_dtq"), self.place_for(t), v.code, t is LONG), t,
                           pure=v.pure, simple=False)
            if s is FLOAT:
                return self.num_conv(self.num_conv(v, DOUBLE), t)
            if s is UINT:
                return Val("%s(%s, %s)" % (self.rt("cs_qfu"), self.place_for(t), v.code), t, pure=v.pure, simple=False)
            return Val("%s(%s, (long)%s)" % (self.rt("cs_qfi"), self.place_for(t), v.code), t, pure=v.pure, simple=False)
        if t is DOUBLE:
            if s is FLOAT:
                return Val("%s(%s, %s)" % (self.rt("cs_dff"), self.place_for(t), v.code), t, pure=v.pure, simple=False)
            if s in (LONG, ULONG):
                return Val("%s(%s, %s, %d)" % (self.rt("cs_dfq"), self.place_for(t), v.code, s is LONG), t,
                           pure=v.pure, simple=False)
            if s is UINT:
                return Val("%s(%s, %s)" % (self.rt("cs_dfu"), self.place_for(t), v.code), t, pure=v.pure, simple=False)
            return Val("%s(%s, (long)%s)" % (self.rt("cs_dfi"), self.place_for(t), v.code), t, pure=v.pure, simple=False)
        # from a big one to a small one
        if s in (LONG, ULONG):
            if t is FLOAT:
                return self.num_conv(self.num_conv(v, DOUBLE), FLOAT)
            return Val("((%s)(%s)->lo)" % (t.ctype(), v.code), t, **keep)
        if t is FLOAT:                  # (s is double)
            return Val("%s(%s)" % (self.rt("cs_dtf"), v.code), t, pure=v.pure, simple=False)
        q = Val("%s(%s, %s, %d)" % (self.rt("cs_dtq"), self.place_for(LONG), v.code, 2 if t is UINT else 3), LONG,
                pure=v.pure, simple=False)          # (through an int, or a uint: what does not fit is the largest of those)
        return Val("((%s)(%s)->lo)" % (t.ctype(), q.code), t, pure=v.pure, simple=False)

    def promote(self, a, b, node, op):
        """The type two numbers are worked out in, by C#'s rules."""
        for v in (a, b):
            if not v.t.is_num():
                self.err("%s does not work on %s %s" % (op, self.a(v.t), v.t), node)
        ta, tb = a.t, b.t
        if DECIMAL in (ta, tb):
            other = tb if ta is DECIMAL else ta
            if other.real:
                self.err("%s on a decimal and %s %s: C# wants a cast on one of them, (decimal)x or (double)x"
                         % (op, self.a(other), other), node)
            return DECIMAL
        if DOUBLE in (ta, tb):
            return DOUBLE
        if FLOAT in (ta, tb):
            return FLOAT
        nonneg = lambda v: v.const is not None and v.const >= 0
        if ULONG in (ta, tb):
            for v in (a, b):
                if v.t.signed and not nonneg(v):
                    self.err("%s on a ulong and %s %s has no type to give its result: cast one of them"
                             % (op, self.a(v.t), v.t), node)
            return ULONG
        if LONG in (ta, tb):
            return LONG
        if UINT in (ta, tb):
            for v in (a, b):
                if v.t.signed and not nonneg(v):
                    return LONG         # a uint and an int: both fit in a long
            return UINT
        return INT

    def as_num(self, v, t):
        return self.num_conv(v, t)

    # ---- arithmetic ----
    def fold(self, op, a, b, t, node):
        """a op b for two constants of type t."""
        if t.real:
            a, b = float(a), float(b)
            if op == "/":
                if b == 0:
                    r = math.nan if (a == 0 or a != a) else math.copysign(math.inf, a) * math.copysign(1.0, b)
                else:
                    r = a / b
            elif op == "%":
                r = math.nan if b == 0 or a in (math.inf, -math.inf) else math.fmod(a, b)
            else:
                try:
                    r = {"+": a + b, "-": a - b, "*": a * b}[op]
                except OverflowError:
                    r = math.inf
            return single(r) if t is FLOAT else r
        mask = t.bits - 1
        if op in ("/", "%"):
            if b == 0:
                self.err("division by the constant zero", node)
            q = abs(a) // abs(b)
            if (a < 0) != (b < 0):
                q = -q
            return t.wrap(q if op == "/" else a - q * b)
        if op == "<<":
            return t.wrap(a << (b & mask))
        if op == ">>":
            return t.wrap(a >> (b & mask))
        return t.wrap({"+": a + b, "-": a - b, "*": a * b, "&": a & b, "|": a | b, "^": a ^ b}[op])

    def arith(self, op, a, b, t, node):
        """a op b, both of type t already: + - * / % & | ^"""
        pure, simple = a.pure and b.pure, a.simple and b.simple
        if op in ("&", "|", "^") and (t.real or t is DECIMAL):
            self.err("%s does not work on %s %s" % (op, self.a(t), t), node)
        if t is DECIMAL:
            pre, (x, y) = self.ordered([a, b])
            if op in ("/", "%"):
                code = "%s(%s, %s, %s, %d)" % (self.rt("cs_mdiv"), self.place_for(t), x, y, op == "%")
            elif op == "*":
                code = "%s(%s, %s, %s)" % (self.rt("cs_mmul"), self.place_for(t), x, y)
            else:
                code = "%s(%s, %s, %s, %d)" % (self.rt("cs_madd"), self.place_for(t), x, y, op == "-")
            return Val(self.seq(pre, code), t, pure=pure, simple=False)
        if t in (LONG, ULONG):
            if op in ("/", "%") and b.const is None and self.checks:
                b = Val("%s(%s)" % (self.rt("cs_qnz"), b.code), t, pure=b.pure, simple=False)
            pre, (x, y) = self.ordered([a, b])
            if op in ("/", "%"):
                how = (1 if op == "%" else 0) + (2 if t is ULONG else 0)
                code = "%s(%s, %s, %s, %d)" % (self.rt("cs_qdiv"), self.place_for(t), x, y, how)
            elif op in ("&", "|", "^"):
                code = "%s(%s, %s, %s, '%s')" % (self.rt("cs_qbit"), self.place_for(t), x, y, op)
            else:
                fn = {"+": "cs_qadd", "-": "cs_qsub", "*": "cs_qmul"}[op]
                code = "%s(%s, %s, %s)" % (self.rt(fn), self.place_for(t), x, y)
            return Val(self.seq(pre, code), t, pure=pure, simple=False)
        if t is DOUBLE:
            fn = {"+": "cs_dadd", "-": "cs_dsub", "*": "cs_dmul", "/": "cs_ddiv", "%": "cs_dmod"}[op]
            pre, (x, y) = self.ordered([a, b])
            return Val(self.seq(pre, "%s(%s, %s, %s)" % (self.rt(fn), self.place_for(t), x, y)), t, pure=pure, simple=False)
        if t is FLOAT:
            if op == "%":
                pre, (x, y) = self.ordered([a, b])
                return Val(self.seq(pre, "%s(%s, %s)" % (self.rt("cs_fmodf"), x, y)), t, pure=pure, simple=False)
            return Val("(%s %s %s)" % (a.code, op, b.code), t, pure=pure, simple=simple)
        if op in ("/", "%") and b.const is None and self.checks:
            self.rt("cs_xzero")
            b = Val("%s(%s)" % ("cs_nzu" if t is UINT else "cs_nz", b.code), t, pure=b.pure, simple=b.simple)
        return Val("(%s %s %s)" % (a.code, op, b.code), t, pure=pure, simple=simple)

    def shift(self, op, a, b, node):
        """a << b, a >> b"""
        if not a.t.is_num() or not b.t.is_num() or a.t.real or b.t.real or DECIMAL in (a.t, b.t):
            self.err("%s needs two whole numbers" % op, node)
        if b.t.big:
            self.err("the count of %s is an int" % op, node)
        t = a.t if a.t in (UINT, LONG, ULONG) else INT
        if a.const is not None and b.const is not None:
            return self.const(self.fold(op, a.const, b.const, t, node), t)
        if t is INT and b.const is not None and 0 <= (b.const & 31) < 16:
            k, ra = b.const & 31, self.rng_of(a)
            if ra is not None:
                r = (ra[0] << k, ra[1] << k) if op == "<<" else (ra[0] >> k, ra[1] >> k)
                if ranges.fits(r) and (op == "<<" or ranges.fits(ra)):
                    return self.int16("(%s %s %d)" % (self.as16(a), op, k), r, a.pure and b.pure, a.simple and b.simple)
        if t is INT and b.const is None:        # a count known to be 0 to 15, a number of 16 bits
            ra, rb = self.rng_of(a), self.rng_of(b)
            if ra is not None and rb is not None and 0 <= rb[0] and rb[1] < 16 and ranges.fits(ra):
                ends = [x << k if op == "<<" else x >> k for x in ra for k in rb]
                r = (min(ends), max(ends))
                if ranges.fits(r):
                    pre, (x, y) = self.ordered([Val(self.as16(a), SHORT, pure=a.pure, simple=a.simple),
                                                Val(self.as16(b), SHORT, pure=b.pure, simple=b.simple)])
                    return self.int16(self.seq(pre, "(%s %s %s)" % (x, op, y)), r, a.pure and b.pure, False)
        a = self.num_conv(a, t)
        if a.const is not None and not t.big:   # (a literal is a C++ int, of 16 bits: 1 << 15 would be
            a = Val("((%s)%s)" % (t.ctype(), a.code), t, pure=True, simple=True)     # negative)
        mask = t.bits - 1
        count = str(b.const & mask) if b.const is not None else "((int)%s & %d)" % (b.code, mask)
        pure, simple = a.pure and b.pure, a.simple and b.simple
        if t.big:
            pre, (x, count) = self.ordered([a, Val(count, INT, const=b.const, pure=b.pure, simple=b.simple)])
            if op == "<<":
                code = "%s(%s, %s, %s)" % (self.rt("cs_qshl"), self.place_for(t), x, count)
            else:
                code = "%s(%s, %s, %s, %d)" % (self.rt("cs_qshr"), self.place_for(t), x, count, t is LONG)
            return Val(self.seq(pre, code), t, pure=pure, simple=False)
        out = Val("(%s %s %s)" % (a.code, op, count), t, pure=pure, simple=simple)
        if op == "<<" and t in (INT, UINT) and b.const is not None and (b.const & mask) < 16:
            out.m16 = "(%s << %d)" % (self.as16(a), b.const & mask)    # (its low 16 bits: see Val.m16)
        return out

    def negate(self, op, v, node):
        """-v, ~v, +v"""
        if not v.t.is_num() or (op == "~" and (v.t.real or v.t is DECIMAL)):
            self.err("%s does not work on %s %s" % (op, self.a(v.t), v.t), node)
        if v.t is DECIMAL:
            if op == "+":
                return v
            return Val("%s(%s, %s)" % (self.rt("cs_mneg"), self.place_for(DECIMAL), v.code), DECIMAL, pure=v.pure, simple=False)
        t = v.t if v.t in (UINT, LONG, ULONG, FLOAT, DOUBLE) else INT
        rv = self.rng_of(v) if t is INT and v.const is None else None
        if rv is not None and ranges.fits(rv) and op in ("-", "~") and (op == "~" or rv[0] > ranges.LO):
            r = (-rv[1], -rv[0]) if op == "-" else (-rv[1] - 1, -rv[0] - 1)
            return self.int16("(%s%s)" % (op, self.as16(v)), r, v.pure, v.simple)
        if op == "-" and t is UINT:
            t = LONG                    # -(uint) is a long
        if op == "-" and t is ULONG:
            self.err("- does not work on a ulong", node)
        if v.const is not None:
            c = v.const
            if t.real:
                r = -c if op == "-" else c
                return self.const(single(r) if t is FLOAT else float(r), t)
            return self.const(t.wrap(-c if op == "-" else ~c if op == "~" else c), t)
        v = self.num_conv(v, t)
        if op == "+":
            return v
        if t in (LONG, ULONG):
            fn = "cs_qneg" if op == "-" else "cs_qnot"
            return Val("%s(%s, %s)" % (self.rt(fn), self.place_for(t), v.code), t, pure=v.pure, simple=False)
        if t is DOUBLE:
            return Val("%s(%s, %s)" % (self.rt("cs_dneg"), self.place_for(t), v.code), t, pure=v.pure, simple=False)
        out = Val("(%s%s)" % (op, v.code), t, pure=v.pure, simple=v.simple)
        if t in (INT, UINT):
            out.m16 = "(%s%s)" % (op, self.as16(v))   # (its low 16 bits: see Val.m16)
        return out

    def compare_big(self, op, a, b, t):
        """a op b for two numbers of a big type or two floats: a bool."""
        pure, simple = a.pure and b.pure, a.simple and b.simple
        if t is FLOAT:
            return Val("(%s %s %s)" % (a.code, op, b.code), BOOL, pure=pure, simple=simple)
        pre, (x, y) = self.ordered([a, b])      # (they are a routine's arguments: C#'s order is seen to)
        if t is DECIMAL:
            code = "(%s(%s, %s) %s 0)" % (self.rt("cs_mcmp"), x, y, op)
        elif t is DOUBLE:               # which of less, equal, greater, unordered makes it true
            mask = {"<": 1, "<=": 3, ">": 4, ">=": 6, "==": 2, "!=": 13}[op]
            code = "%s(%s, %s, %d)" % (self.rt("cs_dtest"), x, y, mask)
        elif op in ("==", "!="):
            code = "(%s%s(%s, %s))" % ("!" if op == "!=" else "", self.rt("cs_qeq"), x, y)
        else:
            code = "(%s(%s, %s) %s 0)" % (self.rt("cs_qcmp" if t is LONG else "cs_qcmpu"), x, y, op)
        return Val(self.seq(pre, code), BOOL, pure=pure, simple=False)

    # ---- as text ----
    def num_text(self, c, t):
        """The constant c of numeric type t as ToString() gives it."""
        if t.real:
            return real_text(c, t is FLOAT)
        return str(c)

    def num_string(self, v):
        """The C++ for ToString() of a big or real number."""
        t = v.t
        if t is DECIMAL:
            return "%s(%s)" % (self.rt("cs_mtos"), v.code)
        if t in (LONG, ULONG):
            return "%s(%s, %d)" % (self.rt("cs_qtos"), v.code, t is LONG)
        if t is DOUBLE:
            return "%s(%s)" % (self.rt("cs_dtos"), v.code)
        return "%s(%s)" % (self.rt("cs_ftos"), v.code)

    def num_append(self, v):
        """The call that adds a big or real number to the string being put together."""
        t = v.t
        if t is DECIMAL:
            return "%s(%s(%s))" % (self.rt("cs_bs"), self.rt("cs_mtos"), v.code)
        if t in (LONG, ULONG):
            return "%s(%s, %d)" % (self.rt("cs_bq"), v.code, t is LONG)
        if t is DOUBLE:
            return "%s(%s)" % (self.rt("cs_br"), v.code)
        return "%s(%s)" % (self.rt("cs_bf"), v.code)

    # ---- decimal ----
    def dec_conv(self, v, t):
        """A number as a decimal, a decimal as another kind of number."""
        s = v.t
        keep = dict(pure=v.pure, simple=False)
        if t is DECIMAL:
            if v.const is not None and not s.real:
                return Val(self.number(int(v.const), DECIMAL), DECIMAL)
            out = self.place_for(DECIMAL)
            if s in (LONG, ULONG):
                return Val("%s(%s, %s, %d)" % (self.rt("cs_mfq"), out, v.code, s is LONG), t, **keep)
            if s is DOUBLE:
                return Val("%s(%s, %s, 15)" % (self.rt("cs_mfd"), out, v.code), t, **keep)
            if s is FLOAT:
                return Val("%s(%s, %s, 7)" % (self.rt("cs_mfd"), out, self.num_conv(v, DOUBLE).code), t, **keep)
            if s is UINT:
                return Val("%s(%s, %s)" % (self.rt("cs_mfu"), out, v.code), t, **keep)
            return Val("%s(%s, (long)%s)" % (self.rt("cs_mfi"), out, v.code), t, **keep)
        # a decimal as something else: its whole part, or the nearest double
        if t is DOUBLE:
            return Val("%s(%s, %s)" % (self.rt("cs_mtd"), self.place_for(DOUBLE), v.code), t, **keep)
        if t is FLOAT:
            return self.num_conv(self.dec_conv(v, DOUBLE), FLOAT)
        if t in (LONG, ULONG):
            return Val("%s(%s, %s, %d)" % (self.rt("cs_mtq"), self.place_for(t), v.code, 0 if t is LONG else 1), t, **keep)
        q = Val("%s(%s, %s, %d)" % (self.rt("cs_mtq"), self.place_for(LONG), v.code, 3 if t is UINT else 2), LONG, **keep)
        low = Val("((%s)(%s)->lo)" % ((UINT if t is UINT else INT).ctype(), q.code), UINT if t is UINT else INT, **keep)
        return low if t in (INT, UINT) else self.num_conv(low, t)
