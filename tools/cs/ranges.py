"""lcs, the C# compiler for LinCPC: which int variables never leave 16 bits (plan item 47).

An int is 32 bits, and on a Z80 every addition of two of them is a call. Most of the int variables
of a program are counters, indexes, coordinates and the like that never come near 32767: kept in
16 bits they are added, compared and stored in a few instructions. That is only allowed where the
compiler can prove it, because C# says what an int does when it overflows.

analyze(body, params, declared_type, types) looks at the body of one method (or lambda) before it
is compiled and gives the variables of it that are proven to keep within -32768 .. 32767, each with
the range of the values it can have: {(name, id of its declaration): (lo, hi)}. Two loops that each
declare an i are two variables: one may be proven and the other not. It follows the method statement by statement with a range for each such
variable (an interval of whole numbers), as the values flow: a branch of an if sees what its
condition says (i < n: i is below the highest n), the two ends of an if are joined, a loop is
gone through until its ranges stay the same, with a widening that stops at 16 bits. A variable is
proven when every value it is ever given is inside 16 bits. One that is not drops out, and the
method is looked at again without it, until no more drop out.

What is not a candidate: parameters (a caller can pass anything), variables a lambda or an inner
function uses, ones passed as ref or out, declared in a pattern, by out var, in a foreach, a using
or a deconstruction, and the variables of a method with await. Everything the analysis does not
understand gives a range of None (anything): a variable given such a value drops out.

declared_type(type node) -> the type a local is declared with (None for var, something that is no
type of types.py for anything but numbers). types(node) -> (type, constant value) or None: a name or
member that is not one of the method's own variables (a field, a constant), or a cast.
"""
from .types import T, BYTE, CHAR, SHORT, USHORT, INT, UINT, SBYTE, STRING, array_of

LO, HI = -32768, 32767
SMALL = (BYTE, CHAR, SHORT, USHORT, SBYTE)
WHOLE = SMALL + (INT,)


def fits(r):
    return r is not None and LO <= r[0] and r[1] <= HI


def join(a, b):
    if a is None or b is None:
        return None
    return (min(a[0], b[0]), max(a[1], b[1]))


def type_range(t):
    if t in SMALL or t is INT or t is UINT:
        return t.range()
    if isinstance(t, T) and t.kind == "enum":
        return (LO, HI)                 # (an enum is a number of 16 bits in LinCPC)
    return None


class Unknown(Exception):
    """Something the analysis cannot follow: no variable of the method is proven."""


class Env:
    """The ranges of the candidates at one point of the method; dead: the point cannot be reached."""
    def __init__(self, vals=None, dead=False):
        self.vals = dict(vals or {})
        self.dead = dead

    def copy(self):
        return Env(self.vals, self.dead)

    def join(self, other):
        if self.dead:
            return other.copy()
        if other.dead:
            return self.copy()
        out = Env()
        for k in set(self.vals) | set(other.vals):
            if k in self.vals and k in other.vals:
                out.vals[k] = join(self.vals[k], other.vals[k])
            else:                       # declared on one way only: (C# allows no use where it may be unassigned)
                out.vals[k] = self.vals.get(k, other.vals.get(k))
        return out

    def same(self, other):
        return self.dead == other.dead and self.vals == other.vals


def binop(op, a, b):
    """The range of a op b for two int ranges (None: anything)."""
    if a is None or b is None:
        return None
    (al, ah), (bl, bh) = a, b
    if op == "+":
        return (al + bl, ah + bh)
    if op == "-":
        return (al - bh, ah - bl)
    if op == "*":
        ps = (al * bl, al * bh, ah * bl, ah * bh)
        return (min(ps), max(ps))
    m = max(abs(al), abs(ah))
    if op == "/":                       # never larger than a (a division by 0 throws)
        return (-m, m)
    if op == "%":                       # the sign of a, smaller than b
        n = max(abs(bl), abs(bh)) - 1
        n = min(n, m) if n >= 0 else m
        return (-n if al < 0 else 0, n if ah > 0 else 0)
    if op == "&":
        if al >= 0 and bl >= 0:
            return (0, min(ah, bh))
        if al >= 0:
            return (0, ah)
        if bl >= 0:
            return (0, bh)
    if op in ("&", "|", "^"):
        bits = max(abs(al), abs(ah), abs(bl), abs(bh)).bit_length()
        if al >= 0 and bl >= 0:
            return (0, (1 << bits) - 1)
        return (-(1 << bits), (1 << bits) - 1)
    return None


class Analysis:
    def __init__(self, types):
        self.types = types
        self.cands = set()              # (name, id of its declaration): each variable on its own
        self.cur = {}                   # name -> the declaration of it that is in scope here
        self.decl = {}                  # name -> its declared type (the method's variables)
        self.consts = {}                # name -> the value of a const int of the method
        self.seen = {}                  # name -> the range of every value it was given
        self.bad = set()
        self.loops = []                 # (break envs, continue envs) of the loops being gone through
        self.marks = [0]                # the constants of the method: where a widening stops first

    # ---- the type and range of an expression ----
    def type_of(self, n):
        k = n.kind
        if k == "name":
            if n.name in self.consts:
                return INT
            if n.name in self.decl:
                t = self.decl[n.name]
                return t if isinstance(t, T) else None
            return self.ext(n)[0]
        if k in ("int",):
            return INT if n.suffix in ("", None) else None
        if k == "char":
            return CHAR
        if k == "paren" or k == "unchecked":
            return self.type_of(n.e)
        if k == "cast":
            return self.ext(n)[0]
        if k == "index":
            t = self.type_of(n.obj)
            if t is not None and t.kind == "array" and not n.rest:
                return t.elem
            if t is STRING:
                return CHAR
            return None
        if k == "unary" and n.op in ("-", "+", "~"):
            return INT if self.type_of(n.e) in WHOLE else None
        if k == "binary" and n.op in ("+", "-", "*", "/", "%", "&", "|", "^"):
            return INT if self.type_of(n.a) in WHOLE and self.type_of(n.b) in WHOLE else None
        if k == "binary" and n.op in ("<<", ">>"):
            return INT if self.type_of(n.a) in WHOLE and self.type_of(n.b) in WHOLE else None
        if k == "cond":
            a, b = self.type_of(n.a), self.type_of(n.b)
            if a is b:
                return a
            return INT if a in WHOLE and b in WHOLE else None
        if k == "assign":
            return self.type_of(n.target)
        if k == "incdec":
            return self.type_of(n.e)
        if k == "call":
            f = n.fn
            if f.kind == "member" and f.obj.kind == "name" and f.obj.name == "Math" and "Math" not in self.decl \
                    and f.name in ("Abs", "Min", "Max", "Sign", "Clamp") \
                    and all(self.type_of(a if a.kind != "named" else a.e) in WHOLE for mode, a in n.args):
                return INT
            return self.ext(n)[0]
        if k == "member":
            if n.name in ("Length", "Count"):
                t = self.type_of(n.obj)
                if t is not None and (t is STRING or t.kind in ("array", "list")):
                    return INT
            return self.ext(n)[0]
        return None

    def ext(self, n):
        """(type, constant value) of what is not the method's own, as types() says: (None, None) if unknown."""
        try:
            r = self.types(n)
        except Exception:
            r = None
        if r is None or not isinstance(r[0], T):
            return (None, None)
        return r

    def value(self, n, env):
        """The range of the whole number n has, with its effects on env (None: unknown or no int)."""
        k = n.kind
        if k == "int":
            if n.suffix not in ("", None):
                return None
            return (n.value, n.value)
        if k == "char":
            v = n.value if isinstance(n.value, int) else (ord(n.value) if isinstance(n.value, str) and len(n.value) == 1 else None)
            return (v, v) if v is not None else None
        if k in ("paren", "unchecked"):
            return self.value(n.e, env)
        if k == "name":
            if self.key(n.name):
                return env.vals.get(n.name)
            if n.name in self.consts:
                return (self.consts[n.name], self.consts[n.name])
            if n.name not in self.decl:
                t, c = self.ext(n)
                if isinstance(c, int) and t in WHOLE:
                    return (c, c)
            return type_range(self.type_of(n))
        if k == "member":
            self.effects(n.obj, env)
            if n.name in ("Length", "Count") and self.type_of(n) is INT:
                return (0, HI)          # nothing in 64K is longer
            t, c = self.ext(n)
            if isinstance(c, int) and t in WHOLE:
                return (c, c)
            return type_range(t)
        if k == "index":
            self.effects(n.obj, env)
            self.effects(n.i, env)
            for r in n.rest or ():
                self.effects(r, env)
            return type_range(self.type_of(n))
        if k == "cast":
            r = self.value(n.e, env)
            t = self.ext(n)[0]
            tr = type_range(t)
            if tr is None:
                return None
            if r is not None and tr[0] <= r[0] and r[1] <= tr[1]:
                return r
            return tr
        if k == "unary":
            r = self.value(n.e, env)
            if r is None:
                return None
            if n.op == "-":
                return (-r[1], -r[0])
            if n.op == "+":
                return r
            if n.op == "~":
                return (-r[1] - 1, -r[0] - 1)
            return None
        if k == "binary":
            if n.op in ("&&", "||"):
                tr, fa = self.cond(n, env)
                env.vals, env.dead = tr.join(fa).vals, False
                return None
            if n.op == "??":            # the right side only sometimes: joined with not at all
                self.effects(n.a, env)
                other = env.copy()
                self.effects(n.b, other)
                env.vals = env.join(other).vals
                return None
            if n.op in ("==", "!=", "<", ">", "<=", ">=", "is", "as"):
                self.effects(n.a, env)
                self.effects(n.b, env)
                return None
            ta, tb = self.type_of(n.a), self.type_of(n.b)
            a = self.value(n.a, env)
            b = self.value(n.b, env)
            if n.op in ("<<", ">>"):
                if a is None or b is None or b[0] != b[1] or not 0 <= b[0] < 16 or ta not in WHOLE:
                    return None
                s = b[0]
                return (a[0] << s, a[1] << s) if n.op == "<<" else (a[0] >> s, a[1] >> s)
            if ta not in WHOLE or tb not in WHOLE:
                return None
            return binop(n.op, a, b)
        if k == "cond":
            t, f = self.cond(n.cond, env)
            a = self.value(n.a, t)
            b = self.value(n.b, f)
            env.vals = t.join(f).vals
            return join(a, b)
        if k == "assign":
            return self.assign(n, env)
        if k == "incdec":
            return self.incdec(n, env)
        if k == "call":
            return self.call(n, env)
        self.effects_of(n, env)
        return None

    def call(self, n, env):
        args = []
        vals = []
        for mode, a in n.args:
            e = a.e if a.kind == "named" else a
            args.append(e)
            vals.append(self.value(e, env) if mode == "in" else None)
        f = n.fn
        if f.kind == "member" and f.obj.kind == "name" and f.obj.name == "Math" and "Math" not in self.decl:
            if all(self.type_of(a) in WHOLE for a in args):
                if f.name == "Abs" and len(vals) == 1 and vals[0] is not None and vals[0][0] > -(1 << 31):
                    m = max(abs(vals[0][0]), abs(vals[0][1]))
                    lo = 0 if vals[0][0] <= 0 <= vals[0][1] else min(abs(vals[0][0]), abs(vals[0][1]))
                    return (lo, m)
                if f.name in ("Min", "Max") and len(vals) == 2 and None not in vals:
                    fn = min if f.name == "Min" else max
                    return (fn(vals[0][0], vals[1][0]), fn(vals[0][1], vals[1][1]))
                if f.name == "Sign" and len(vals) == 1:
                    return (-1, 1)
                if f.name == "Clamp" and len(vals) == 3 and vals[1] is not None and vals[2] is not None:
                    return (min(vals[1][0], vals[2][0]), max(vals[1][1], vals[2][1]))
        self.effects(f, env)
        t = self.ext(n)[0]
        return type_range(t) if t in SMALL else None

    def effects(self, n, env):
        if n is not None and hasattr(n, "kind"):
            self.value(n, env)

    def effects_of(self, n, env):
        """What n (no number this analysis follows) does to the candidates: its assignments, in order."""
        from .funcs import walk
        hit = []

        def see(x):
            if x.kind in ("lambda", "localfunc"):
                return False
            if x.kind in ("assign", "incdec"):
                hit.append(x)
                return False
        walk(n, see)
        if not hit:
            return
        before = env.copy()             # (some of them may be skipped, as in a?.b or a switch expression)
        for x in hit:
            self.value(x, env)
        env.vals = before.join(env).vals

    # ---- assignments ----
    def give(self, name, r):
        """The candidate name gets a value in the range r."""
        if not fits(r):
            self.bad.add(name)
            return
        self.seen[name] = join(self.seen[name], r) if name in self.seen else r

    def assign(self, n, env):
        tgt = n.target
        if tgt.kind == "name" and self.key(tgt.name):
            if n.op == "=":
                r = self.value(n.value, env)
            elif n.op in ("+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "<<=", ">>="):
                b = self.value(n.value, env)
                op = n.op[:-1]
                a = env.vals.get(tgt.name)
                if op in ("<<", ">>"):
                    if a is None or b is None or b[0] != b[1] or not 0 <= b[0] < 16:
                        r = None
                    else:
                        r = (a[0] << b[0], a[1] << b[0]) if op == "<<" else (a[0] >> b[0], a[1] >> b[0])
                elif self.type_of(n.value) not in WHOLE:
                    r = None
                else:
                    r = binop(op, a, b)
            else:
                r = None
            self.give(self.key(tgt.name), r)
            env.vals[tgt.name] = r if fits(r) else None
            return env.vals[tgt.name]
        self.effects(tgt.obj if tgt.kind == "member" else None, env)
        if tgt.kind == "index":
            self.effects(tgt.obj, env)
            self.effects(tgt.i, env)
        r = self.value(n.value, env)
        if n.op == "=" and tgt.kind not in ("name", "member", "index"):
            raise Unknown()             # (a, b) = ...: handled by the candidates' exclusions
        return r if n.op == "=" else None

    def incdec(self, n, env):
        e = n.e
        if e.kind == "name" and self.key(e.name):
            old = env.vals.get(e.name)
            d = 1 if n.op == "++" else -1
            new = None if old is None else (old[0] + d, old[1] + d)
            self.give(self.key(e.name), new)
            env.vals[e.name] = new if fits(new) else None
            return new if n.prefix else old
        self.effects(e.obj if e.kind == "member" else None, env)
        if e.kind == "index":
            self.effects(e.obj, env)
            self.effects(e.i, env)
        return None

    # ---- conditions ----
    def cond(self, c, env):
        """The envs where c is true and where it is false (c's effects done)."""
        if c is None:
            return env.copy(), Env(dead=True)
        k = c.kind
        if k == "paren":
            return self.cond(c.e, env)
        if k == "unary" and c.op == "!":
            t, f = self.cond(c.e, env)
            return f, t
        if k == "bool":
            if c.value:
                return env.copy(), Env(dead=True)
            return Env(dead=True), env.copy()
        if k == "binary" and c.op == "&&":
            t1, f1 = self.cond(c.a, env)
            t2, f2 = self.cond(c.b, t1)
            return t2, f1.join(f2)
        if k == "binary" and c.op == "||":
            t1, f1 = self.cond(c.a, env)
            t2, f2 = self.cond(c.b, f1)
            return t1.join(t2), f2
        if k == "binary" and c.op in ("<", ">", "<=", ">=", "==", "!="):
            a = self.value(c.a, env)
            b = self.value(c.b, env)
            t, f = env.copy(), env.copy()
            if self.type_of(c.a) in WHOLE and self.type_of(c.b) in WHOLE:
                self.refine(c.a, c.op, b, t, f)
                flip = {"<": ">", ">": "<", "<=": ">=", ">=": "<=", "==": "==", "!=": "!="}[c.op]
                self.refine(c.b, flip, a, t, f)
            return t, f
        self.value(c, env)
        return env.copy(), env.copy()

    def refine(self, x, op, r, t, f):
        """x op (a value in r): what that says of the candidate x where it is true (t) and false (f)."""
        while x.kind == "paren":
            x = x.e
        if x.kind != "name" or not self.key(x.name) or r is None:
            return
        name = x.name

        def cut(env, lo, hi):
            v = env.vals.get(name)
            if v is None or env.dead:
                return
            nl, nh = max(v[0], lo), min(v[1], hi)
            if nl > nh:
                env.dead = True         # (it cannot be: nothing reaches there)
            else:
                env.vals[name] = (nl, nh)
        big = 1 << 40
        if op == "<":
            cut(t, -big, r[1] - 1)
            cut(f, r[0], big)
        elif op == "<=":
            cut(t, -big, r[1])
            cut(f, r[0] + 1, big)
        elif op == ">":
            cut(t, r[0] + 1, big)
            cut(f, -big, r[1])
        elif op == ">=":
            cut(t, r[0], big)
            cut(f, -big, r[1] - 1)
        elif op in ("==", "!="):
            yes, no = (t, f) if op == "==" else (f, t)
            cut(yes, r[0], r[1])
            v = no.vals.get(name)
            if r[0] == r[1] and v is not None and not no.dead:     # not that one number: off the ends
                if v[0] == r[0]:
                    cut(no, r[0] + 1, big)
                elif v[1] == r[0]:
                    cut(no, -big, r[0] - 1)

    def key(self, name):
        """The candidate the name is here, or None."""
        k = self.cur.get(name)
        return k if k in self.cands else None

    # ---- statements ----
    def stmts(self, ss, env):
        for s in ss:
            env = self.stmt(s, env)
        return env

    def loop(self, env, head, body):
        """A loop: head(env) -> (env where it goes on, env where it ends); body(env) -> env at its end.
        Returns the env after the loop."""
        h = env.copy()
        for i in range(20):
            self.loops.append(([], []))
            go, out = head(h.copy())
            end = body(go)
            brk, cont = self.loops.pop()
            for c in cont:
                end = end.join(c)
            nxt = env.join(end)
            for k, v in list(nxt.vals.items()):
                old = h.vals.get(k)
                if v is None or old is None:
                    continue
                if old[0] <= v[0] and v[1] <= old[1]:
                    nxt.vals[k] = old   # inside what was assumed: that holds
                elif i >= 3:            # still growing: widen to the next constant of the method, then to 16 bits
                    lo, hi = old
                    marks = self.marks if i < 8 else ()
                    if v[0] < old[0]:
                        lo = max([c for c in marks if c <= v[0]] or [LO])
                    if v[1] > old[1]:
                        hi = min([c for c in marks if c >= v[1]] or [HI])
                    w = (lo, hi)
                    if i >= 14 or not fits(w):
                        w = None
                        if self.key(k):
                            self.bad.add(self.key(k))
                    nxt.vals[k] = w
            if nxt.same(h):
                result = out
                for b in brk:
                    result = result.join(b)
                return result
            h = nxt
        raise Unknown()

    def stmt(self, s, env):
        if s.kind in ("block", "for", "foreach", "using", "switch", "try"):
            saved = dict(self.cur)      # the names declared inside go out of scope at the end
            try:
                return self.stmt1(s, env)
            finally:
                self.cur = saved
        return self.stmt1(s, env)

    def stmt1(self, s, env):
        if env.dead:
            return env
        k = s.kind
        if k == "block":
            return self.stmts(s.stmts, env)
        if k == "empty":
            return env
        if k == "expr":
            self.value(s.e, env)
            return env
        if k == "local":
            for name, init, line in s.decls:
                if init is not None and init.kind == "arrinit":
                    self.effects_of(init, env)
                r = self.value(init, env) if init is not None and init.kind != "arrinit" else None
                self.cur[name] = (name, id(s))
                if self.key(name):
                    if init is not None:
                        self.give(self.key(name), r)
                    env.vals[name] = r if fits(r) else None
                else:
                    env.vals.pop(name, None)
            return env
        if k == "if":
            t, f = self.cond(s.cond, env)
            t = self.stmt(s.then, t)
            if s.other is not None:
                f = self.stmt(s.other, f)
            return t.join(f)
        if k == "while":
            return self.loop(env, lambda e: self.cond(s.cond, e), lambda e: self.stmt(s.body, e))
        if k == "do":
            def head(e):
                e = self.stmt(s.body, e)
                brk, cont = self.loops[-1]
                for c in cont:
                    e = e.join(c)
                del cont[:]
                return self.cond(s.cond, e)
            # (the body is in head: the loop's body is nothing more)
            return self.loop(env, head, lambda e: e)
        if k == "for":
            for i in s.init:
                env = self.stmt(i, env)

            def body(e):
                e = self.stmt(s.body, e)
                brk, cont = self.loops[-1]
                for c in cont:
                    e = e.join(c)
                del cont[:]
                for st in s.step:
                    self.value(st, e)
                return e
            return self.loop(env, lambda e: self.cond(s.cond, e), body)
        if k == "foreach":
            self.value(s.e, env)

            def head(e):
                return e.copy(), e.copy()
            return self.loop(env, head, lambda e: self.stmt(s.body, e))
        if k == "switch":
            self.value(s.e, env)
            self.loops.append(([], []))
            fall = Env(dead=True)
            for labels, ss, line in s.sections:
                for l in labels:
                    if l is not None and getattr(l, "kind", None) == "pattern" and l.when is not None:
                        self.effects_of(l.when, env)
                e = env.copy().join(fall) if not fall.dead else env.copy()
                fall = self.stmts(ss, e)
            brk, cont = self.loops.pop()
            out = fall
            for b in brk:
                out = out.join(b)
            if cont:                    # a continue of the loop around the switch
                if not self.loops:
                    raise Unknown()
                self.loops[-1][1].extend(cont)
            has_default = any(None in labels for labels, ss, line in s.sections)
            if not has_default:
                out = out.join(env)
            return out
        if k in ("break", "continue"):
            if not self.loops:
                raise Unknown()
            self.loops[-1][0 if k == "break" else 1].append(env.copy())
            return Env(dead=True)
        if k == "return":
            if s.e is not None:
                self.value(s.e, env)
            return Env(dead=True)
        if k == "throw":
            if getattr(s, "e", None) is not None:
                self.value(s.e, env)
            return Env(dead=True)
        if k == "try":
            before = env.copy()
            after = self.stmt(s.body, env.copy())
            # a catch can begin anywhere in the body: every value given there may be held
            assigned = [name for name in assigned_in(s.body) if self.key(name)]
            start = before.join(after) if not after.dead else before.copy()
            for name in assigned:
                kk = self.key(name)
                start.vals[name] = self.seen.get(kk) if kk not in self.bad else None
            out = after
            for ty, name, when, body, cline in s.catches or ():
                e = start.copy()
                if when is not None:
                    self.effects_of(when, e)
                out = out.join(self.stmt(body, e))
            if s.final is not None:
                for name in assigned_in(s.final):
                    if self.key(name):
                        self.bad.add(self.key(name))    # (a return or break through it would not see it)
                fin = out.join(start)
                fin = self.stmt(s.final, fin)
                if out.dead:
                    return Env(dead=True)
                return self.stmt(s.final, out)
            return out
        if k == "uncheckedblock":
            return self.stmt(s.body, env)
        if k == "using":
            if s.e is not None:
                self.value(s.e, env)
            if s.decl is not None:
                self.effects_of(s.decl, env)
            return self.stmt(s.body, env) if s.body is not None else env
        if k == "localfunc":
            return env
        raise Unknown()


def assigned_in(n):
    from .funcs import walk
    out = set()

    def see(x):
        if x.kind in ("assign",) and x.target.kind == "name":
            out.add(x.target.name)
        if x.kind == "incdec" and x.e.kind == "name":
            out.add(x.e.name)
        if x.kind == "local":
            for name, init, line in x.decls:
                out.add(name)
    walk(n, see)
    return out


def candidates(body, declared_type):
    """The int variables of the body that may be kept in 16 bits, and the declared types of all.
    declared_type(type node) -> a type of types.py (None for var)."""
    from .funcs import walk, lambdas_in, free_names
    decl, ints, excluded, consts = {}, set(), set(), {}
    awaits = []

    def see(x):
        k = x.kind
        if k in ("lambda", "localfunc"):
            return False
        if k == "await":
            awaits.append(x)
        if k == "local" and not x.const:
            t0 = declared_type(x.type) if x.type is not None else None
            for name, init, line in x.decls:
                t = t0
                if t is None and init is not None and init.kind == "newarr" and init.type is not None:
                    et = declared_type(init.type)
                    t = array_of(et) if isinstance(et, T) else None
                if name in decl and decl[name] is not t:
                    excluded.add(name)          # two variables of one name and two types
                decl[name] = t
                if t is INT or (t is None and init is not None and init.kind == "int" and init.suffix in ("", None)):
                    ints.add((name, id(x)))
                    decl[name] = INT
        if k == "local" and x.const:
            for name, init, line in x.decls:
                excluded.add(name)
                if init is not None and init.kind == "int" and init.suffix in ("", None):
                    consts[name] = init.value
        if k in ("outvar", "declexpr", "pvar"):
            nm = getattr(x, "name", None)
            if nm:
                excluded.add(nm)
        if k == "foreach":
            excluded.add(x.name)
            for nm in getattr(x, "names", None) or ():
                excluded.add(nm)
        if k == "call":
            for mode, a in x.args:
                if a.kind == "named":
                    a = a.e
                if mode in ("ref", "out") and a.kind == "name":
                    excluded.add(a.name)
        if k == "unary" and x.op in ("ref", "out", "&"):
            if x.e.kind == "name":
                excluded.add(x.e.name)
        if k == "assign" and x.target.kind == "tuple":
            for it in x.target.items:
                if getattr(it, "kind", None) == "name":
                    excluded.add(it.name)
        if k == "using" and x.decl is not None:
            for name, init, line in getattr(x.decl, "decls", ()):
                excluded.add(name)
    walk(body, see)
    for lam in lambdas_in(body):
        excluded |= free_names(lam)
    if awaits:
        return set(), decl, consts
    return set(k for k in ints if k[0] not in excluded), decl, consts


def analyze(body, params, declared_type, types):
    """{name: (lo, hi)} for the int variables of the method that stay within 16 bits."""
    try:
        cands, decl, consts = candidates(body, declared_type)
    except Exception:
        return {}
    from .funcs import walk
    nums = {0}

    def see(x):
        if x.kind == "int" and isinstance(x.value, int) and LO <= x.value <= HI:
            nums.update((x.value - 1, x.value, x.value + 1))
    walk(body, see)
    nums.update(v + d for v in consts.values() for d in (-1, 0, 1))
    marks = sorted(c for c in nums if LO <= c <= HI)
    for p in params:
        cands = set(k for k in cands if k[0] != p.name)
        decl[p.name] = p.t if getattr(p, "mode", "in") == "in" else None
    for _ in range(20):
        if not cands:
            return {}
        a = Analysis(types)
        a.cands, a.decl, a.consts = set(cands), dict(decl), consts
        a.marks = marks
        try:
            for part in body:
                if part is None:
                    continue
                if isinstance(part, list):
                    continue            # (a constructor's chain: its arguments are no assignments here)
                if part.kind == "block":
                    a.stmt(part, Env())
                else:                   # => expression
                    a.value(part, Env())
        except Unknown:
            return {}
        except (AttributeError, TypeError, KeyError):
            return {}
        if not a.bad:
            return dict((k, a.seen.get(k, (0, 0))) for k in cands)
        cands -= a.bad
    return {}
