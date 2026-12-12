"""lcs, the C# compiler for LinCPC: expressions.

Every e_<kind> method takes a node of the tree and gives a Val: the C++
text for it, its C# type and what is known about it. Types are checked
here, by C#'s rules; what comes out is C++ that needs no checking.
"""
from .lex import CsError
from .types import (T, Val, BOOL, BYTE, CHAR, SHORT, USHORT, INT, UINT, STRING, OBJECT, VOID, NULL, SB,
                    WIDENS, array_of, list_of)

INT_MIN = -2147483648


class Exprs:
    # ---- small things ----
    def expr(self, n, want=None):
        v = getattr(self, "e_" + n.kind)(n, want) if n.kind in self.WANTS else getattr(self, "e_" + n.kind)(n)
        v.line = n.line
        return v

    WANTS = ("null", "default", "arrinit", "newarr", "cond", "paren", "int")

    def value(self, n, want=None):
        """An expression that must be a value (not the name of a type, not void)."""
        v = self.expr(n, want)
        if v.typeinfo is not None:
            self.err("%s is a type, not a value" % self.type_name(v), n)
        if v.t is VOID:
            self.err("this gives no value", n)
        return v

    def type_name(self, v):
        kind, what = v.typeinfo
        return what if isinstance(what, str) else what.name

    def number(self, v, t):
        """The constant v of type t as C++ text."""
        if t is BOOL:
            return "1" if v else "0"
        if v == INT_MIN:
            return "((long)0x80000000)"
        return "(%d)" % v if v < 0 else str(v)

    def const(self, v, t):
        if t is STRING:
            return Val(self.lit(v), STRING, const=v)
        return Val(self.number(v, t), t, const=v)

    # ---- conversions ----
    def can(self, v, t):
        """May v become a t without a cast? -> how far that is (0: it is one), or None."""
        s = v.t
        if s is t:
            return 0
        if s is NULL:
            return 1 if t.is_ref() else None
        if s.kind == "prim" and t.kind == "prim":
            if t.name in WIDENS.get(s.name, ()):
                return 1
            if v.const is not None and s is INT and t.is_num() and t is not CHAR:
                lo, hi = t.range()
                return 2 if lo <= v.const <= hi else None
            return None
        if t.kind == "enum":
            return 2 if (s is INT and v.const == 0) else None
        if s.kind == "class" and t.kind == "class":
            d = 0
            for c in s.info.chain():
                if c is t.info:
                    return d
                d += 1
            return None
        if t is OBJECT and s.is_obj():
            return 10
        return None

    def conv(self, v, t, node, explicit=False, what="this"):
        """v as a t, by C#'s rules: a Val of type t."""
        s = v.t
        if s is t:
            return v
        if v.typeinfo is not None:
            self.err("%s is a type, not a value" % self.type_name(v), node)
        if self.can(v, t) is not None:
            if s is NULL:
                return Val("0", t, pure=True)
            if v.const is not None and t.kind in ("prim", "enum") and not isinstance(v.const, str):
                return self.const(v.const, t)
            out = Val("((%s)%s)" % (t.ctype(), v.code), t, pure=v.pure, simple=v.simple)
            out.local = getattr(v, "local", None)
            return out
        if explicit:
            if s.is_int_like() and t.is_int_like():
                if v.const is not None:
                    if t.kind == "prim" and not self.fits(int(v.const), t):
                        self.err("the constant %d does not fit in %s %s (C# wants unchecked(...) for that, which is "
                                 "not supported: use a variable)" % (v.const, self.a(t), t), node)
                    return self.const(t.wrap(int(v.const)), t)
                return Val("((%s)%s)" % (t.ctype(), v.code), t, pure=v.pure, simple=v.simple)
            if s.kind in ("class", "object") and t.kind == "class":
                if s.kind == "class" and not t.info.derives(s.info):
                    self.err("a %s can never be a %s" % (s, t), node)
                self.need_isa()
                return Val("((%s)%s((Object *)%s, %d))" % (t.ctype(), self.rt("cs_cast"), v.code, t.info.id), t,
                           pure=v.pure, simple=False)
        if s.kind in ("string", "array", "prim", "enum") and t is OBJECT:
            self.err("a %s as an object (boxing) is not supported yet" % s, node)
        if s is VOID:
            self.err("%s gives no value" % what, node)
        self.err("%s is %s %s, and %s %s is needed%s" % (what, self.a(s), s, self.a(t), t,
                 " (a cast would do it)" if s.is_int_like() and t.is_int_like() else ""), node)

    @staticmethod
    def a(t):
        return "an" if t.name[:1] in "aeiouAEIOU" else "a"

    def promote(self, a, b, node, op):
        """The type two numbers are worked out in: int, or uint."""
        for v in (a, b):
            if not v.t.is_num():
                self.err("%s does not work on %s %s" % (op, self.a(v.t), v.t), node)
        if a.t is UINT or b.t is UINT:
            for v in (a, b):
                if v.t.signed and not (v.const is not None and v.const >= 0):
                    self.err("%s on an int and a uint would give a long, which is 64 bits: cast one of them" % op, node)
            return UINT
        return INT

    def as_num(self, v, t):
        """The number v in the type t (int or uint) it is worked out in."""
        if v.t is t:
            return v
        if v.const is not None:
            return self.const(v.const, t)
        return Val("((%s)%s)" % (t.ctype(), v.code), t, pure=v.pure, simple=v.simple)

    # ---- constants and names ----
    def e_int(self, n, want=None):
        v = n.value
        if not n.unsigned and v <= 2147483647:
            return Val(str(v), INT, const=v)
        if v <= 4294967295:
            return Val(str(v), UINT, const=v)
        self.err("%d does not fit in 32 bits (long is not supported)" % v, n)

    def e_char(self, n):
        return Val(str(n.value), CHAR, const=n.value)

    def e_str(self, n):
        return Val(self.lit(n.value), STRING, const=n.value)

    def e_bool(self, n):
        return Val("1" if n.value else "0", BOOL, const=n.value)

    def e_null(self, n, want=None):
        return Val("0", NULL)

    def e_default(self, n, want=None):
        t = self.type(n.type) if n.type is not None else want
        if t is None:
            self.err("default of what? Write default(Type)", n)
        if t.is_ref():
            return Val("0", NULL)
        return self.const(0, t)

    def e_paren(self, n, want=None):
        v = self.expr(n.e, want)
        if v.typeinfo is None and v.const is None:
            v.code = "(%s)" % v.code
        return v

    def e_this(self, n):
        if self.fn.static:
            self.err("this in a static method", n)
        return Val("this", self.cls_type(self.cls))

    def e_base(self, n):
        if self.fn.static or self.cls.base is None:
            self.err("base needs a method of a class that extends another", n)
        v = Val("this", self.cls_type(self.cls.base))
        v.typeinfo = ("base", self.cls.base)
        return v

    def e_typeref(self, n):
        v = Val("", VOID)
        v.typeinfo = ("type", self.type(n.type))
        return v

    def e_name(self, n):
        name = n.name
        loc = self.lookup(name)
        if loc is not None:
            if loc.const is not None:
                return self.const(loc.const, loc.t)
            v = Val(loc.cname, loc.t, lval=True)
            v.local = loc.cname
            return v
        if self.cls is not None:
            m = self.member_of(self.cls, name, None, n)
            if m is not None:
                return m
            if self.cls.method_group(name):
                self.err("%s is a method: call it (methods as values are not supported)" % name, n)
        v = Val("", VOID)
        if name in self.classes:
            v.typeinfo = ("class", self.classes[name])
        elif name in self.enums:
            v.typeinfo = ("enum", self.enums[name])
        elif name in self.BUILTIN_CLASSES:
            v.typeinfo = ("builtin", name)
        else:
            t = self.type_by_name(name)
            if t is None:
                self.err("the name %s does not exist here" % name, n)
            v.typeinfo = ("type", t)
        return v

    def member_of(self, cls, name, obj, node, base=None):
        """Field or property name of class cls, reached through obj (a Val; None: this, or static).
        base: the class base.Name means: its own get and set are called, not what overrides them."""
        f = cls.field(name)
        if f is not None:
            if f.is_const:
                return self.const(f.const, f.t)
            if f.static:
                return Val(f.cname, f.t, lval=True)
            if obj is None:
                if self.fn.static:
                    self.err("%s belongs to an object, and a static method has none" % name, node)
                return Val("this->" + f.cname, f.t, lval=True)
            return Val("%s->%s" % (obj.code, f.cname), f.t, lval=True, pure=obj.pure, simple=obj.simple)
        p = cls.prop(name)
        if p is None:
            return None
        if p.static:
            recv = ""
        elif obj is None:
            if self.fn.static:
                self.err("%s belongs to an object, and a static method has none" % name, node)
            recv = "this->"
        else:
            recv = obj.code + "->"
        if p.field is not None:
            return Val((p.field.cname if p.static else recv + p.field.cname), p.t, lval=True,
                       pure=obj.pure if obj else True, simple=obj.simple if obj else True)
        if base is not None and not p.static:
            recv = base.cname + "::"
        if p.get is not None:
            v = Val("%s%s()" % (recv, p.get.cname), p.t, pure=False)
        else:
            v = Val("0", p.t, pure=False)
            v.noget = name
        if p.set is not None:
            v.setter = lambda code, recv=recv, p=p: "%s%s(%s)" % (recv, p.set.cname, code)
        return v

    def e_member(self, n):
        name = n.name
        if n.obj.kind == "name" and self.lookup(n.obj.name) is None:
            first = n.obj.name          # Color.Red where a property is called Color too: the type is meant
            if first in self.enums and name in self.enums[first].members:
                e = self.enums[first]
                return Val(self.number(e.members[name], e.t), e.t, const=e.members[name])
        ov = self.expr(n.obj)
        if ov.typeinfo is not None:
            kind, what = ov.typeinfo
            if kind == "class":
                m = self.member_of(what, name, None, n) if (what.field(name) or what.prop(name)) else None
                if m is None:
                    self.err("%s has no member %s" % (what.name, name), n)
                f = what.field(name) or what.prop(name)
                if not f.static and not getattr(f, "is_const", False):
                    self.err("%s.%s belongs to an object: it needs one in front" % (what.name, name), n)
                return m
            if kind == "enum":
                if name not in what.members:
                    self.err("%s has no member %s" % (what.name, name), n)
                return Val(self.number(what.members[name], what.t), what.t, const=what.members[name])
            if kind == "base":
                m = self.member_of(what, name, Val("this", ov.t), n, base=what)
                if m is None:
                    self.err("%s has no member %s" % (what.name, name), n)
                return m
            v = self.lib_static_get(what if kind == "builtin" else what.name, name, n)
            if v is None:
                self.err("%s.%s is not there (or not yet)" % (self.type_name(ov), name), n)
            return v
        if ov.t.kind == "class":
            m = self.member_of(ov.t.info, name, ov, n)
            if m is None:
                self.err("%s %s has no member %s" % (self.a(ov.t), ov.t, name), n)
            return m
        v = self.lib_get(ov, name, n)
        if v is None:
            self.err("%s %s has no member %s (or not yet)" % (self.a(ov.t), ov.t, name), n)
        return v

    # ---- calls ----
    def arg_vals(self, args):
        """The arguments of a call as Vals; (mode, Val) each."""
        out = []
        for mode, e in args:
            if e.kind == "outvar" or (mode == "out" and e.kind == "name" and e.name == "_" and self.lookup("_") is None):
                out.append((mode, e))           # declared when the method is known (its type may come from there)
            else:
                v = self.value(e)
                if mode != "in" and not v.lval:
                    self.err("%s needs a variable" % mode, e)
                out.append((mode, v))
        return out

    def pick(self, methods, args, what, node):
        """The method the arguments mean, by C#'s rules made simple: the one they fit with the fewest conversions."""
        best, best_cost = None, None
        for m in methods:
            if len(m.params) != len(args):
                continue
            cost = 0
            for p, (mode, a) in zip(m.params, args):
                if mode != p.mode:
                    cost = None
                    break
                if isinstance(a, Val):
                    c = self.can(a, p.t) if mode == "in" else (0 if a.t is p.t else None)
                else:                           # out var x / out int x / out _
                    c = 0 if (a.kind == "name" or a.type is None or self.type(a.type) is p.t) else None
                if c is None:
                    cost = None
                    break
                cost += c
            if cost is not None and (best_cost is None or cost < best_cost):
                best, best_cost = m, cost
        if best is None:
            given = ", ".join(("%s " % mode if mode != "in" else "") + (str(a.t) if isinstance(a, Val) else "var")
                              for mode, a in args)
            have = "; ".join("(%s)" % ", ".join(("%s " % p.mode if p.mode != "in" else "") + str(p.t) for p in m.params)
                             for m in methods)
            self.err("%s does not take (%s); it takes %s" % (what, given, have or "nothing by that name"), node)
        return best

    def stable(self, v):
        """Does v give the same whatever else of the statement runs first? A constant does, and a
        variable of the method that nothing in the statement assigns to."""
        if v.const is not None or v.t is NULL or v.code == "this" or getattr(v, "byref", False):
            return True
        return v.pure and getattr(v, "local", None) is not None and v.local not in self.assigned

    def ordered(self, vals):
        """C# works its arguments out from left to right, the C++ compiler from right to left.
        Where that can show (one of them does something, and another could see it), those in front get a
        variable of their own first. -> (assignments to do first, the texts to use)"""
        busy = [i for i, v in enumerate(vals) if not v.pure]
        if not busy:
            return [], [v.code for v in vals]
        last = busy[-1]
        last_too = any(not self.stable(v) for v in vals[last + 1:])
        pre, codes = [], []
        for i, v in enumerate(vals):
            if (i < last and not self.stable(v)) or (i == last and last_too):
                t = self.temp(v.t.ctype())
                pre.append("%s = %s" % (t, v.code))
                codes.append(t)
            else:
                codes.append(v.code)
        return pre, codes

    def seq(self, pre, code):
        return "(%s, %s)" % (", ".join(pre), code) if pre else code

    def call_method(self, m, recv, args, node, virtual=True):
        """Call method m. recv: the Val of the object (None for a static method or for this)."""
        vals = []
        if recv is not None:
            vals.append(recv)
        for p, (mode, a) in zip(m.params, args):
            if not isinstance(a, Val) and a.kind == "name":     # out _: a place nobody looks at
                vals.append(Val(self.temp(p.t.ctype()), p.t, lval=True))
                vals[-1].byref = True
            elif not isinstance(a, Val):        # out var x: declare it here
                loc = self.hoist(a.name, p.t, a)
                vals.append(Val(loc.cname, p.t, lval=True))
                vals[-1].byref = True
            elif mode == "in":
                vals.append(self.conv(a, p.t, node, what="the argument for %s" % p.name))
            else:
                vals.append(Val(a.code, a.t, lval=True))
                vals[-1].byref = True
                self.assigned.add(a.code)
        pre, codes = self.ordered(vals)
        if m.static:
            code = "%s(%s)" % (m.cname, ", ".join(codes))
        elif recv is None:
            code = "%s%s(%s)" % ("this->" if virtual else m.cls.cname + "::", m.cname, ", ".join(codes))
        else:
            code = "%s->%s(%s)" % (codes[0], m.cname, ", ".join(codes[1:]))
        return Val(self.seq(pre, code), m.ret, pure=False)

    def e_call(self, n):
        fn = n.fn
        if fn.kind == "name":
            name = fn.name
            if self.lookup(name) is not None:
                self.err("%s is a variable, not a method" % name, n)
            group = self.cls.method_group(name) if self.cls is not None else []
            if not group:
                self.err("there is no method %s here" % name, n)
            args = self.arg_vals(n.args)
            m = self.pick(group, args, name, n)
            if not m.static and self.fn.static:
                self.err("%s belongs to an object, and a static method has none" % name, n)
            return self.call_method(m, None, args, n)
        if fn.kind != "member":
            self.err("this cannot be called", n)
        name = fn.name
        ov = self.expr(fn.obj)
        if ov.typeinfo is not None:
            kind, what = ov.typeinfo
            if kind == "class":
                group = [m for m in what.method_group(name) if m.static]
                if not group:
                    self.err("%s has no static method %s" % (what.name, name), n)
                args = self.arg_vals(n.args)
                return self.call_method(self.pick(group, args, what.name + "." + name, n), None, args, n)
            if kind == "base":
                group = what.method_group(name)
                if not group:
                    self.err("%s has no method %s" % (what.name, name), n)
                args = self.arg_vals(n.args)
                m = self.pick(group, args, "base." + name, n)
                if m.abstract:
                    self.err("base.%s is abstract: there is nothing to call" % name, n)
                return self.call_method(m, None, args, n, virtual=False)
            tname = what if kind == "builtin" else what.name
            v = self.lib_static_call(tname, name, n.args, n)
            if v is None:
                self.err("%s.%s is not there (or not yet)" % (tname, name), n)
            return v
        if ov.t.kind == "class":
            group = ov.t.info.method_group(name)
            if group:
                args = self.arg_vals(n.args)
                m = self.pick(group, args, "%s.%s" % (ov.t, name), n)
                if m.static:
                    self.err("%s is static: call it as %s.%s" % (name, m.cls.name, name), n)
                return self.call_method(m, ov, args, n)
        v = self.lib_call(ov, name, n.args, n)
        if v is None:
            self.err("%s %s has no method %s (or not yet)" % (self.a(ov.t), ov.t, name), n)
        return v

    # ---- operators ----
    def e_unary(self, n):
        op = n.op
        if op == "-" and n.e.kind == "int" and n.e.value == 2147483648 and not n.e.unsigned:
            return Val(self.number(INT_MIN, INT), INT, const=INT_MIN)
        v = self.value(n.e)
        if op == "!":
            if v.t is not BOOL:
                self.err("! needs a bool, and this is %s %s" % (self.a(v.t), v.t), n)
            if v.const is not None:
                return self.const(not v.const, BOOL)
            return Val("(!%s)" % v.code, BOOL, pure=v.pure, simple=v.simple)
        if op == "~" and v.t.kind == "enum":
            return Val("(~%s)" % v.code, v.t, pure=v.pure, simple=v.simple)
        if not v.t.is_num():
            self.err("%s does not work on %s %s" % (op, self.a(v.t), v.t), n)
        t = UINT if v.t is UINT else INT
        if op == "-" and t is UINT:
            if v.const is None:
                self.err("- on a uint would give a long, which is 64 bits: cast it to int first", n)
            t = INT
        if v.const is not None:
            c = v.const
            return self.const(t.wrap(-c if op == "-" else ~c if op == "~" else c), t)
        v = self.as_num(v, t)
        if op == "+":
            return v
        return Val("(%s%s)" % (op, v.code), t, pure=v.pure, simple=v.simple)

    def fold(self, op, a, b, t, node):
        if op in ("/", "%"):
            if b == 0:
                self.err("division by the constant zero", node)
            q = abs(a) // abs(b)
            if (a < 0) != (b < 0):
                q = -q
            return t.wrap(q if op == "/" else a - q * b)
        if op == "<<":
            return t.wrap(a << (b & 31))
        if op == ">>":
            return t.wrap(a >> (b & 31))
        return t.wrap({"+": a + b, "-": a - b, "*": a * b, "&": a & b, "|": a | b, "^": a ^ b}[op])

    def e_binary(self, n):
        op = n.op
        if op == "+":
            return self.plus(n)
        a, b = self.value(n.a), self.value(n.b)
        return self.binop(op, a, b, n)

    def binop(self, op, a, b, n):
        ta, tb = a.t, b.t
        pure, simple = a.pure and b.pure, a.simple and b.simple
        if op in ("&&", "||"):
            if ta is not BOOL or tb is not BOOL:
                self.err("%s needs two bools" % op, n)
            if a.const is not None and b.const is not None:
                return self.const((a.const and b.const) if op == "&&" else (a.const or b.const), BOOL)
            return Val("(%s %s %s)" % (a.code, op, b.code), BOOL, pure=pure, simple=simple)
        if op in ("==", "!="):
            return self.equal(op, a, b, n)
        if op in ("<", ">", "<=", ">="):
            if ta.kind == "enum" and tb is ta:
                return Val("(%s %s %s)" % (a.code, op, b.code), BOOL, pure=pure, simple=simple)
            return self.compare(op, a, b, n)
        if op in ("&", "|", "^"):
            if ta is BOOL and tb is BOOL:
                return Val("(%s %s %s)" % (a.code, op, b.code), BOOL, pure=pure, simple=simple)
            if ta.kind == "enum" and tb is ta:
                if a.const is not None and b.const is not None:
                    return self.const(self.fold(op, a.const, b.const, ta, n), ta)
                return Val("(%s %s %s)" % (a.code, op, b.code), ta, pure=pure, simple=simple)
        if op in ("<<", ">>"):
            if not ta.is_num() or not tb.is_num():
                self.err("%s needs two numbers" % op, n)
            t = UINT if ta is UINT else INT
            if a.const is not None and b.const is not None:
                return self.const(self.fold(op, a.const, b.const, t, n), t)
            a = self.as_num(a, t)
            count = str(b.const & 31) if b.const is not None else "((int)%s & 31)" % b.code
            return Val("(%s %s %s)" % (a.code, op, count), t, pure=pure, simple=simple)
        t = self.promote(a, b, n, op)
        if a.const is not None and b.const is not None:
            return self.const(self.fold(op, a.const, b.const, t, n), t)
        if op in ("/", "%") and b.const == 0:
            self.err("division by the constant zero", n)
        a, b = self.as_num(a, t), self.as_num(b, t)
        return Val("(%s %s %s)" % (a.code, op, b.code), t, pure=pure, simple=simple)

    def small(self, v):
        """Can the number v be compared as 16 bits? -> "s" (as an int), "u" (unsigned), or None."""
        if v.const is not None:
            return "s" if -32768 <= v.const <= 32767 else "u" if 0 <= v.const <= 65535 else None
        if v.t in (BYTE, CHAR, SHORT):
            return "s"
        if v.t is USHORT:
            return "u"
        return None

    def compare(self, op, a, b, n):
        t = self.promote(a, b, n, op)
        pure, simple = a.pure and b.pure, a.simple and b.simple
        if a.const is not None and b.const is not None:
            x, y = a.const, b.const
            return self.const({"<": x < y, ">": x > y, "<=": x <= y, ">=": x >= y, "==": x == y, "!=": x != y}[op], BOOL)
        sa, sb = self.small(a), self.small(b)
        if sa and sb and (sa == sb or (a.const is not None and a.const >= 0) or (b.const is not None and b.const >= 0)
                          or (a.t in (BYTE, CHAR) or b.t in (BYTE, CHAR))):
            # both fit in 16 bits: no need for 32. (A byte beside an unsigned stays right: it has no sign.)
            if not (sa != sb and ((a.t is SHORT) or (b.t is SHORT))):
                return Val("(%s %s %s)" % (a.code, op, b.code), BOOL, pure=pure, simple=simple)
        a, b = self.as_num(a, t), self.as_num(b, t)
        return Val("(%s %s %s)" % (a.code, op, b.code), BOOL, pure=pure, simple=simple)

    def equal(self, op, a, b, n):
        ta, tb = a.t, b.t
        pure, simple = a.pure and b.pure, a.simple and b.simple
        neg = "!" if op == "!=" else ""
        if ta is STRING and tb is STRING:
            if a.const is not None and b.const is not None:
                return self.const((a.const == b.const) == (op == "=="), BOOL)
            return Val("(%s%s(%s, %s))" % (neg, self.rt("cs_streq"), a.code, b.code), BOOL, pure=pure, simple=False)
        if ta.is_num() and tb.is_num():
            return self.compare(op, a, b, n)
        if ta is BOOL and tb is BOOL or (ta.kind == "enum" and tb is ta):
            if a.const is not None and b.const is not None:
                return self.const((a.const == b.const) == (op == "=="), BOOL)
            return Val("(%s %s %s)" % (a.code, op, b.code), BOOL, pure=pure, simple=simple)
        if ta.is_ref() and tb.is_ref():
            if ta is NULL and tb is NULL:
                return self.const(op == "==", BOOL)
            if ta is not NULL and tb is not NULL and self.can(a, tb) is None and self.can(b, ta) is None:
                self.err("%s %s and %s %s can never be the same object" % (self.a(ta), ta, self.a(tb), tb), n)
            return Val("((char *)%s %s (char *)%s)" % (a.code, op, b.code), BOOL, pure=pure, simple=simple)
        self.err("%s cannot compare %s %s with %s %s" % (op, self.a(ta), ta, self.a(tb), tb), n)

    # ---- strings put together ----
    def plus(self, n):
        """a + b + c: numbers are added; from the first string on, everything is text."""
        operands = []
        e = n
        while e.kind == "binary" and e.op == "+":
            operands.append(e.b)
            e = e.a
        operands.append(e)
        operands.reverse()
        vals = [self.value(o) for o in operands]
        acc, pieces = vals[0], None
        for v, o in zip(vals[1:], operands[1:]):
            if pieces is None and acc.t is not STRING and v.t is not STRING:
                acc = self.binop("+", acc, v, n)
            elif pieces is None:
                pieces = [acc, v]
            else:
                pieces.append(v)
        if pieces is None:
            return acc
        return self.build([(p, None, None) for p in pieces], n)

    def text_of(self, v):
        """What a constant looks like as text, by C#'s rules; None when v is no constant."""
        if v.t is NULL:
            return ""
        if v.const is None:
            return None
        if v.t is STRING:
            return v.const
        if v.t is BOOL:
            return "True" if v.const else "False"
        if v.t is CHAR:
            return chr(v.const)
        if v.t.kind == "enum":
            for name, value in v.t.info.members.items():
                if value == v.const:
                    return name
        return str(v.const)

    def as_string(self, v, node):
        """v as a string, the way ToString() and + and $"{}" have it."""
        text = self.text_of(v)
        if text is not None:
            return self.const(text, STRING)
        t = v.t
        if t is STRING:
            return v
        if t is CHAR:
            return Val("%s(%s)" % (self.rt("cs_ctos"), v.code), STRING, pure=v.pure, simple=False)
        if t is BOOL:
            return Val("%s(%s)" % (self.rt("cs_ztos"), v.code), STRING, pure=v.pure, simple=False)
        if t is UINT:
            return Val("%s(%s)" % (self.rt("cs_utos"), v.code), STRING, pure=v.pure, simple=False)
        if t.is_num():
            return Val("%s((long)%s)" % (self.rt("cs_itos"), v.code), STRING, pure=v.pure, simple=False)
        if t.kind == "enum":
            return Val("%s(%s)" % (self.enum_names(t.info), v.code), STRING, pure=v.pure, simple=False)
        if t.is_obj():
            return Val("%s((Object *)%s)" % (self.rt("cs_ostr"), v.code), STRING, pure=False)
        self.err("%s %s as text is not supported" % (self.a(t), t), node)

    def append(self, v, fmt, node):
        """The call that adds v to the string being put together."""
        t = v.t
        if fmt:
            kind, digits = fmt[0], fmt[1:]
            if not t.is_num() or t is CHAR or kind not in "XxDd" or (digits and not digits.isdigit()):
                self.err("the format %r is not supported (X and D with numbers are)" % fmt, node)
            width = int(digits) if digits else 0
            if kind in "Xx":
                code = "(unsigned long)%s" % v.code if t.bits == 32 else "(unsigned long)(unsigned)%s" % v.code \
                    if t is SHORT else "(unsigned long)%s" % v.code
                return "%s(%s, %d, %d)" % (self.rt("cs_bx"), code, width, kind == "X")
            return "%s((long)%s, %d)" % (self.rt("cs_bd"), v.code, width)
        if t is STRING:
            return "%s(%s)" % (self.rt("cs_bs"), v.code)
        if t is CHAR:
            return "%s(%s)" % (self.rt("cs_bc"), v.code)
        if t is BOOL:
            return "%s(%s)" % (self.rt("cs_bz"), v.code)
        if t is UINT:
            return "%s(%s)" % (self.rt("cs_bu"), v.code)
        if t.is_num():
            return "%s((long)%s)" % (self.rt("cs_bi"), v.code)
        return "%s(%s)" % (self.rt("cs_bs"), self.as_string(v, node).code)

    def build(self, parts, node):
        """A string from parts, each (Val, alignment or None, format or None).
        -> a Val whose .pieces is (what to do first, the calls that add the parts)."""
        merged = []                     # constants that follow one another become one
        for v, align, fmt in parts:
            text = self.text_of(v) if not align and not fmt else None
            if text is not None:
                if text == "":
                    continue
                if merged and merged[-1][0].const is not None and merged[-1][0].t is STRING and not merged[-1][1]:
                    merged[-1] = (self.const(merged[-1][0].const + text, STRING), None, None)
                else:
                    merged.append((self.const(text, STRING), None, None))
            else:
                merged.append((v, align, fmt))
        if not merged:
            return self.const("", STRING)
        if len(merged) == 1 and merged[0][0].t is STRING and not merged[0][1]:
            v = merged[0][0]
            if v.const is not None:
                return v
        pre, calls = [], []
        busy = [i for i, (v, align, fmt) in enumerate(merged) if not v.pure or v.t.is_obj()]
        last = busy[-1] if busy else -1
        for i, (v, align, fmt) in enumerate(merged):
            if v.t.is_obj():            # ToString() is the program's own code: it runs before the pieces are joined
                v = self.as_string(v, node)
            if v.t.kind == "enum" and v.const is None:
                v = self.as_string(v, node)
            if not v.simple or (i < last and not self.stable(v)):       # (in front of one that does something)
                t = self.temp(v.t.ctype())
                pre.append("%s = %s" % (t, v.code))
                v = Val(t, v.t)
            if align:
                try:
                    width = int(align)
                except ValueError:
                    self.err("the width %r of the { } must be a number" % align, node)
                mark = self.temp("unsigned")
                calls.append("%s = cs_bn" % mark)
                calls.append(self.append(v, fmt, node))
                calls.append("%s(%s, %d)" % (self.rt("cs_bpad"), mark, width))
            else:
                calls.append(self.append(v, fmt, node))
        code = self.seq(pre + ["%s()" % self.rt("cs_b0")] + calls, "%s()" % self.rt("cs_bend"))
        out = Val(code, STRING, pure=all(v.pure for v, _, _ in parts), simple=False)
        out.pieces = (pre, calls)
        return out

    def e_interp(self, n):
        parts = []
        for p in n.parts:
            if p[0] == "text":
                parts.append((self.const(p[1], STRING), None, None))
            else:
                parts.append((self.value(p[1]), p[2], p[3]))
        return self.build(parts, n)

    # ---- assignment ----
    def target(self, n):
        v = self.expr(n)
        if v.typeinfo is not None:
            self.err("%s is a type: it cannot be assigned to" % self.type_name(v), n)
        if not v.lval and v.setter is None:
            self.err("this cannot be assigned to", n)
        if getattr(v, "local", None) is not None:
            self.assigned.add(v.local)
        return v

    def e_assign(self, n):
        op = n.op
        tv = self.target(n.target)
        if op == "=":
            vv = self.conv(self.value(n.value, tv.t), tv.t, n, what="the value")
            if tv.setter is not None:
                return Val(tv.setter(vv.code), VOID, pure=False)
            return Val("(%s = %s)" % (tv.code, vv.code), tv.t, pure=False)
        bop = op[:-1]
        vv = self.value(n.value)
        if tv.setter is not None:       # a property: set(get op value)
            if getattr(tv, "noget", None):
                self.err("%s cannot be read" % tv.noget, n)
            r = self.conv(self.binop_any(bop, Val(tv.code, tv.t, pure=False), vv, n), tv.t, n, explicit=tv.t.is_num())
            return Val(tv.setter(r.code), VOID, pure=False)
        if tv.t is STRING and bop == "+":
            r = self.build([(Val(tv.code, STRING, pure=tv.pure, simple=tv.simple), None, None), (vv, None, None)], n)
            if not tv.simple:
                self.err("+= on this kind of string is not supported: write a = a + b with a variable", n)
            return Val("(%s = %s)" % (tv.code, r.code), STRING, pure=False)
        if not tv.t.is_int_like():
            self.err("%s does not work on %s %s" % (op, self.a(tv.t), tv.t), n)
        if tv.t.kind == "enum":
            if bop not in ("|", "&", "^") or vv.t is not tv.t:
                self.err("%s on an enum needs another %s" % (op, tv.t), n)
            return Val("(%s %s %s)" % (tv.code, op, vv.code), tv.t, pure=False)
        if tv.t is BOOL:
            if bop not in ("|", "&", "^") or vv.t is not BOOL:
                self.err("%s does not work on a bool" % op, n)
            return Val("(%s %s %s)" % (tv.code, op, vv.code), BOOL, pure=False)
        if not vv.t.is_num():
            self.err("%s needs a number, and this is %s %s" % (op, self.a(vv.t), vv.t), n)
        if bop in ("<<", ">>"):
            count = str(vv.const & 31) if vv.const is not None else "((int)%s & 31)" % vv.code
            return Val("(%s %s %s)" % (tv.code, op, count), tv.t, pure=False)
        wide = tv.t.bits < 32 and vv.t.bits > tv.t.bits and vv.const is None
        if bop in ("/", "%") and (wide or (tv.t.bits < 32 and vv.const is not None and not self.fits(vv.const, tv.t))):
            # x /= big: the division is done in 32 bits and the result cut down, as C# has it
            if not tv.simple:
                self.err("%s with a larger number on this is not supported: write it out" % op, n)
            r = self.binop(bop, Val(tv.code, tv.t), vv, n)
            return Val("(%s = (%s)%s)" % (tv.code, tv.t.ctype(), r.code), tv.t, pure=False)
        if tv.t.bits == 32:
            self.promote(Val(tv.code, tv.t), vv, n, op)
        if vv.const is not None:
            rhs = self.number(tv.t.wrap(vv.const) if bop not in ("/", "%") else vv.const, tv.t)
        elif vv.t is tv.t:
            rhs = vv.code
        else:
            rhs = "((%s)%s)" % (tv.t.ctype(), vv.code)
        if bop in ("/", "%") and vv.const == 0:
            self.err("division by the constant zero", n)
        return Val("(%s %s %s)" % (tv.code, op, rhs), tv.t, pure=False)

    @staticmethod
    def fits(c, t):
        lo, hi = t.range()
        return lo <= c <= hi

    def binop_any(self, op, a, b, n):
        if op == "+" and (a.t is STRING or b.t is STRING):
            return self.build([(a, None, None), (b, None, None)], n)
        return self.binop(op, a, b, n)

    def e_incdec(self, n):
        v = self.target(n.e)
        if not v.t.is_int_like():
            self.err("%s needs a number, and this is %s %s" % (n.op, self.a(v.t), v.t), n)
        if v.setter is not None and v.t.kind == "enum":
            self.err("%s on a property that is an enum is not supported: write it out" % n.op, n)
        if v.setter is not None:
            if getattr(v, "noget", None):
                self.err("%s cannot be read" % v.noget, n)
            one = self.binop(n.op[0], Val(v.code, v.t, pure=False), Val("1", INT, const=1), n)
            r = self.conv(one, v.t, n, explicit=True)
            return Val(v.setter(r.code), VOID, pure=False)
        return Val("(%s%s)" % ((n.op, v.code) if n.prefix else (v.code, n.op)), v.t, pure=False)

    def e_cond(self, n, want=None):
        c = self.value(n.cond)
        if c.t is not BOOL:
            self.err("the condition of ?: must be a bool, and this is %s %s" % (self.a(c.t), c.t), n)
        a, b = self.value(n.a, want), self.value(n.b, want)
        if a.t is b.t:
            t = a.t
        elif self.can(a, b.t) is not None:
            t = b.t
        elif self.can(b, a.t) is not None:
            t = a.t
        elif want is not None and self.can(a, want) is not None and self.can(b, want) is not None:
            t = want
        else:
            self.err("the two sides of ?: are %s %s and %s %s: which should the result be?"
                     % (self.a(a.t), a.t, self.a(b.t), b.t), n)
        if c.const is not None:
            return self.conv(a if c.const else b, t, n)
        a, b = self.conv(a, t, n), self.conv(b, t, n)
        if t is NULL:
            return Val("0", NULL)
        ct = t.ctype()
        return Val("(%s ? (%s)%s : (%s)%s)" % (c.code, ct, a.code, ct, b.code), t,
                   pure=c.pure and a.pure and b.pure, simple=c.simple and a.simple and b.simple)

    def e_coalesce(self, n):
        a = self.value(n.a)
        b = self.value(n.b, a.t)
        if not a.t.is_ref():
            self.err("?? needs something that can be null", n)
        if a.t is NULL:
            return b
        b = self.conv(b, a.t, n, what="the right side of ??")
        t = self.temp(a.t.ctype())
        return Val("((%s = %s) ? %s : %s)" % (t, a.code, t, b.code), a.t, pure=a.pure and b.pure, simple=False)

    def e_cast(self, n):
        t = self.type(n.type)
        v = self.value(n.e, t)
        return self.conv(v, t, n, explicit=True, what="this")

    def e_isnull(self, n):
        v = self.value(n.e)
        if not v.t.is_ref():
            self.err("only a reference can be null", n)
        return Val("((char *)%s %s 0)" % (v.code, "!=" if n.negated else "=="), BOOL, pure=v.pure, simple=v.simple)

    def e_is(self, n):
        t = self.type(n.type)
        v = self.value(n.e)
        if t.kind != "class" or v.t.kind not in ("class", "object"):
            self.err("is works on objects and classes here, not on %s %s and %s" % (self.a(v.t), v.t, t), n)
        self.need_isa()
        if n.name is None:
            code = "%s((Object *)%s, %d)" % (self.rt("cs_is"), v.code, t.info.id)
        else:                           # is Class name: a variable that holds it when it is one
            loc = self.hoist(n.name, t, n)
            code = "((%s = (%s)%s((Object *)%s, %d)) != 0)" % (loc.cname, t.ctype(), self.rt("cs_as"), v.code, t.info.id)
        if n.negated:
            code = "(!%s)" % code
        return Val(code, BOOL, pure=v.pure and n.name is None, simple=False)

    def e_as(self, n):
        t = self.type(n.type)
        v = self.value(n.e)
        if t.kind != "class" or v.t.kind not in ("class", "object"):
            self.err("as works on objects and classes here", n)
        self.need_isa()
        return Val("((%s)%s((Object *)%s, %d))" % (t.ctype(), self.rt("cs_as"), v.code, t.info.id), t,
                   pure=v.pure, simple=False)

    # ---- elements ----
    def e_index(self, n):
        ov = self.value(n.obj)
        i = self.conv(self.value(n.i), INT, n.i, what="the index")
        t = ov.t
        pure = ov.pure and i.pure
        if t.kind == "array":           # (the array first, then the index: as C# has it, see ordered)
            e = t.elem
            pre, (a, k) = self.ordered([ov, i])
            code = "(*%s)" % self.seq(pre, "(%s *)%s((char *)%s, %s)" % (e.ctype(), self.rt("cs_e%d" % (1 << e.shift())), a, k))
            return Val(code, e, lval=True, pure=pure, simple=False)
        if t is STRING:
            if ov.const is not None and i.const is not None and 0 <= i.const < len(ov.const):
                return self.const(ord(ov.const[i.const]), CHAR)
            pre, (a, k) = self.ordered([ov, i])
            return Val(self.seq(pre, "%s(%s, %s)" % (self.rt("cs_chr"), a, k)), CHAR, pure=pure, simple=False)
        if t.kind == "list":
            self.rt("cs_List")
            pre, (a, k) = self.ordered([ov, i])
            code = "(*%s)" % self.seq(pre, "(%s *)cs_lat(%s, %s)" % (t.elem.ctype(), a, k))
            return Val(code, t.elem, lval=True, pure=pure, simple=False)
        if t is SB:
            self.err("the characters of a StringBuilder cannot be reached by index yet", n)
        self.err("%s %s has no elements to index" % (self.a(t), t), n)

    def fill(self, tmp, items, elem, node, at):
        """The assignments that put items into something: at(i) is the C++ for element i."""
        out = []
        for k, item in enumerate(items):
            v = self.conv(self.value(item, elem), elem, item, what="the element")
            out.append("%s = %s" % (at(k), v.code))
        return out

    def e_arrinit(self, n, want=None):
        if want is None or want.kind != "array":
            self.err("{ ... } needs an array type in front: new int[] { ... }", n)
        return self.new_array(want.elem, None, n, n)

    def new_array(self, elem, size, init, node):
        kind = elem.refs()
        if init is None:
            sz = self.conv(self.value(size), INT, size, what="the size")
            return Val("((%s *)%s(%s, %d, %s))" % (elem.ctype(), self.rt("cs_newarr"), sz.code, elem.shift(), kind),
                       array_of(elem), pure=sz.pure, simple=False)
        if size is not None:
            sz = self.value(size)
            if sz.const != len(init.items):
                self.err("the size and the number of values do not agree", node)
        tmp = self.temp(array_of(elem).ctype())
        items = init.items
        code = ["%s = (%s *)%s(%d, %d, %s)" % (tmp, elem.ctype(), self.rt("cs_newarr"), len(items), elem.shift(), kind)]
        code += self.fill(tmp, items, elem, node, lambda k: "%s[%d]" % (tmp, k))
        return Val(self.seq(code, tmp), array_of(elem), pure=False)

    def e_newarr(self, n, want=None):
        if n.type is None:              # new[] { a, b }: the type of the first value
            if want is not None and want.kind == "array":
                elem = want.elem
            else:
                if not n.init.items:
                    self.err("new[] { } has no values to take a type from", n)
                elem = self.value(n.init.items[0]).t
                if elem is NULL:
                    self.err("new[] { null ... }: of what type?", n)
        else:
            elem = self.type(n.type)
        return self.new_array(elem, n.size, n.init, n)

    def e_newobj(self, n):
        t = self.type(n.type)
        if t.kind == "class":
            c = t.info
            if c.abstract:
                self.err("%s is abstract: there are no objects of it" % c.name, n)
            if c.static:
                self.err("%s is static: there are no objects of it" % c.name, n)
            args = self.arg_vals(n.args)
            if not c.ctors and not args:
                code = "(new %s)" % c.cname if c.trivial else "(new %s)->%s()" % (c.cname, self.default_ctor(c))
                v = Val(code, t, pure=c.trivial)
            else:
                if not c.ctors:
                    self.err("%s has no constructor that takes arguments" % c.name, n)
                m = self.pick(c.ctors, args, "new " + c.name, n)
                v = self.call_method(m, Val("(new %s)" % c.cname, t), args, n)
                v.t = t
            if n.init:
                tmp = self.temp(t.ctype())
                code = ["%s = %s" % (tmp, v.code)]
                for kind, name, e, line in n.init:
                    if kind != "member":
                        self.err("a list of values needs a collection: this is %s %s" % (self.a(t), t), n)
                    m = self.member_of(c, name, Val(tmp, t), n)
                    if m is None:
                        self.err("%s has no member %s" % (c.name, name), n)
                    val = self.conv(self.value(e, m.t), m.t, e, what="the value for %s" % name)
                    code.append(m.setter(val.code) if m.setter is not None else "%s = %s" % (m.code, val.code))
                v = Val(self.seq(code, tmp), t, pure=False)
            return v
        v = self.lib_new(t, n)
        if v is None:
            self.err("new %s is not supported" % t, n)
        return v
