"""lcs, the C# compiler for LinCPC: expressions.

Every e_<kind> method takes a node of the tree and gives a Val: the C++
text for it, its C# type and what is known about it. Types are checked
here, by C#'s rules; what comes out is C++ that needs no checking.
"""
from .lex import CsError
from .parse import Node
from .types import (T, Val, BOOL, BYTE, CHAR, SHORT, USHORT, INT, UINT, SBYTE, LONG, ULONG, FLOAT, DOUBLE, DECIMAL, STRING,
                    OBJECT, VOID, NULL, SB, NEVER, TYPEOBJ, GROUP, WIDENS, array_of, list_of)
from .nums import single
from . import ranges
from .funcs import Arg

INT_MIN = -2147483648


from .names import BUILTIN_NS

class Exprs:
    # ---- small things ----
    def expr(self, n, want=None):
        """want: the type the value is going to be given to, where that is known. GROUP: nothing is
        known, but the name of a method may stand here (an argument of a call)."""
        if n.kind in ("name", "member"):
            v = getattr(self, "e_" + n.kind)(n, want)
        elif n.kind in self.WANTS:
            v = getattr(self, "e_" + n.kind)(n, None if want is GROUP else want)
        else:
            v = getattr(self, "e_" + n.kind)(n)
        v.line = n.line
        return v

    WANTS = ("null", "default", "arrinit", "newarr", "cond", "paren", "int", "lambda", "newobj", "collexpr", "nullcond",
             "switchx", "tuple", "coalesce", "unchecked")

    # ---- where values are ----
    def at(self, place, t, pure=True, simple=None, lval=True):
        """The variable (field, element) that is `place` in C++, as a Val."""
        v = Val("(&%s)" % place if t.big else place, t, lval=lval, pure=pure, simple=simple)
        v.place = place if lval else None
        return v

    def deref(self, ptr, t, pure=True):
        """The variable a C++ pointer points at, as a Val."""
        v = Val(ptr if t.big else "(*%s)" % ptr, t, lval=True, pure=pure, simple=False)
        v.place = "(*%s)" % ptr
        return v

    def put(self, place, v, own=True):
        """C++ that puts the value v in `place`; its own value is that of an assignment.
        own: a struct that lives somewhere already is copied, as C# copies it."""
        if v.t.big:
            return "%s(&%s, %s)" % (self.mov(v.t), place, v.code)
        if own:
            v = self.own(v)
        return "(%s = %s)" % (place, v.code)

    def keep(self, v):
        """A variable of the function for the value v to wait in: (the C++ that fills it, a Val that reads it)."""
        name = self.temp(v.t.ctype())
        out = self.at(name, v.t, lval=False)
        out.nonnull = getattr(v, "nonnull", False)
        out.fresh = getattr(v, "fresh", False)
        return self.put(name, v, own=False), out

    def own(self, v):
        """v as a value of its own: a struct that is somebody's (a variable's, a field's) is copied."""
        if not v.t.is_struct() or getattr(v, "fresh", False):
            return v
        out = Val("((%s)%s->cs_copy())" % (v.t.ctype(), v.code), v.t, pure=False)
        out.fresh = out.nonnull = True
        return out

    def zero(self, t):
        """A new struct of type t, all zeroes."""
        c = t.info
        self.cls_type(c)
        plain = getattr(c, "plain", True)
        out = Val("(new %s)" % c.cname if plain else "(new %s)->%s()" % (c.cname, self.default_ctor(c)), t, pure=False)
        out.fresh = out.nonnull = True
        return out

    def byref(self, place, t):
        """What is handed over for a ref or out parameter: the variable itself."""
        v = Val("(&%s)" % place if t.big else place, t, lval=True)
        v.place = place
        v.byref = True
        return v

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

    def const(self, v, t):
        if t is STRING:
            return Val(self.lit(v), STRING, const=v)
        if t is DECIMAL:                # (no arithmetic on decimals when the program is compiled: the runtime does it)
            return Val(self.number(v, t), t)
        return Val(self.number(v, t), t, const=v)

    def nn(self, v):
        """The object v, with the test that it is not null where that is not known already."""
        if not self.checks or v.const is not None or getattr(v, "nonnull", False) or not v.t.is_ref() or v.t.is_struct():
            return v
        self.rt("cs_xnull")
        if v.t.is_obj() or v.t.kind == "class":
            code = "((%s)cs_nn((Object *)%s))" % (v.t.ctype(), v.code)
        elif v.t.ctype() == "char *":
            code = "cs_ns(%s)" % v.code
        else:
            code = "((%s)cs_ns((char *)%s))" % (v.t.ctype(), v.code)
        out = Val(code, v.t, lval=False, pure=v.pure, simple=v.simple)
        out.nonnull = True
        out.local = getattr(v, "local", None)
        return out

    # ---- conversions ----
    def can(self, v, t):
        """May v become a t without a cast? -> how far that is (0: it is one), or None."""
        c = self.can_std(v, t)
        if c is None and (v.t.is_cls() or t.is_cls()) and self.user_conv(v.t, t, False) is not None:
            return 30                   # an implicit operator of the program's own
        return c

    def user_conv(self, s, t, explicit):
        """The conversion operator a class declares from s to t, or None."""
        names = ("op_implicit", "op_explicit") if explicit else ("op_implicit",)
        for c in [c for x in (s, t) if x.is_cls() for c in x.info.chain()]:
            for name in names:
                for m in c.methods.get(name, []):
                    if m.ret is t and (m.params[0].t is s or self.can_std(Val("", s), m.params[0].t) is not None):
                        return m
        return None

    def can_std(self, v, t):
        s = v.t
        if s is t:
            return 0
        if s is NEVER:
            return 1
        if s is NULL:
            return 1 if t.is_ref() and not t.is_struct() else None
        if s is GROUP:
            return 0 if t.kind == "delegate" else None
        if s.kind == "delegate" and t.kind == "delegate":
            return 0 if s.sig == t.sig else None
        if s.kind == "prim" and t.kind == "prim":
            return self.num_can(v, t)
        if t.kind == "enum":
            return 2 if (s is INT and v.const == 0) else None
        if s.kind == "class" and t.kind == "class":
            d = 0
            for c in s.info.chain():
                if c is t.info:
                    return d
                d += 1
            return None
        if s.is_cls() and t.kind == "iface":
            return 5 if s.info.derives(t.info) else None
        if t is OBJECT and s.is_obj():
            return 10
        if t is OBJECT and (s.kind in ("prim", "enum", "array") or s is STRING):
            return 40                   # boxing
        if t.kind == "nullable" and s.kind in ("prim", "enum", "class"):
            c = self.can_std(v, t.elem)
            return None if c is None else c + 1
        if t.kind == "list" and s.kind in ("array", "class") and self.elem_of(s) is t.elem:
            return 20                   # something to go through where a List is asked for: a List of it
        return None

    def conv(self, v, t, node, explicit=False, what="this"):
        """v as a t, by C#'s rules: a Val of type t."""
        s = v.t
        if s is t:
            return v
        if v.typeinfo is not None:
            self.err("%s is a type, not a value" % self.type_name(v), node)
        if s is GROUP:
            if t.kind != "delegate":
                self.err(getattr(v, "missing", None) or "%s is the name of a method, and %s %s is needed: call it"
                         % (what, self.a(t), t), node)
            return self.group_val(v, t, node)
        if (s.is_cls() or t.is_cls()) and self.can_std(v, t) is None:
            m = self.user_conv(s, t, explicit)
            if m is not None:
                return self.call_method(m, None, [Arg("in", None, node, v)], node)
        if self.can(v, t) is not None:
            if s is NULL:
                return Val("0", t, pure=True)
            if s.kind == "delegate":
                out = Val(v.code, t, pure=v.pure, simple=v.simple)
                out.nonnull = getattr(v, "nonnull", False)
                return out
            if t.kind == "list":
                line = getattr(node, "line", 0)
                fn = Node("member", line, obj=Node("name", line, name="Enumerable", targs=None), name="ToList", targs=None)
                return self.expr(Node("call", line, fn=fn, args=[("in", Node("raw", line, val=v))]))
            if s is NEVER:              # throw where a value is due: the value is never asked for
                if t is VOID:
                    return v
                return Val("(%s, (%s)0)" % (v.code, t.vtype()), t, pure=False)
            if s.kind == "prim" and t.kind == "prim":
                return self.num_conv(v, t)
            if t.kind == "nullable" and s.kind != "nullable":
                return self.box(self.conv(v, t.elem, node), t)
            if t is OBJECT and not s.is_obj():
                return self.box(v, OBJECT)
            if s.is_struct():           # a struct as an object, as an interface: a copy of it
                v = self.own(v)
            if v.const is not None and t.kind in ("prim", "enum") and not isinstance(v.const, str):
                return self.const(v.const, t)
            out = Val("((%s)%s)" % (t.ctype(), v.code), t, pure=v.pure, simple=v.simple)
            out.local = getattr(v, "local", None)
            out.nonnull = getattr(v, "nonnull", False)
            out.fresh = getattr(v, "fresh", False)
            out.is_param = getattr(v, "is_param", False)
            return out
        if explicit:
            if s.kind == "nullable" and t.kind != "nullable":   # (int)x: its value, which must be there
                return self.conv(self.value_of(v), t, node, explicit=True, what=what)
            if s.kind in ("object", "iface") and (t.kind in ("prim", "enum", "array", "nullable") or t is STRING):
                return self.unbox(v, t, node)
            numeric = lambda x: (x.kind == "prim" and x is not BOOL) or x.kind == "enum"
            if numeric(s) and numeric(t):
                if v.const is not None and not s.real and not t.real:
                    if t.kind == "prim" and not self.fits(int(v.const), t) and not getattr(self, "unchecked", False):
                        self.err("the constant %d does not fit in %s %s (C# wants unchecked(...) for that: write "
                                 "unchecked((%s)...) or use a variable)" % (v.const, self.a(t), t, t), node)
                    return self.const(t.wrap(int(v.const)), t)
                if v.const is not None and s.real and not t.real and t.kind == "prim" \
                        and not getattr(self, "unchecked", False):
                    c = v.const
                    if c != c or c in (float("inf"), float("-inf")) or not self.fits(int(c), t):
                        self.err("the constant %s does not fit in %s %s (C# wants unchecked(...) for that, or a "
                                 "variable)" % (self.num_text(c, s), self.a(t), t), node)
                if s.kind == "enum":    # an enum is a number of 16 bits
                    v = Val(v.code, SHORT, const=v.const, pure=v.pure, simple=v.simple)
                if t.kind == "enum":
                    r = self.num_conv(v, SHORT)
                    return Val(r.code, t, const=r.const, pure=r.pure, simple=r.simple)
                return self.num_conv(v, t)
            if s.kind in ("class", "object", "iface") and t.is_cls():
                if s.kind == "class" and t.kind == "class" and not t.info.derives(s.info):
                    self.err("a %s can never be a %s" % (s, t), node)
                self.need_isa()
                return Val("((%s)%s((Object *)%s, %d))" % (t.ctype(), self.rt("cs_cast"), v.code, t.info.id), t,
                           pure=v.pure, simple=False)
        if s is VOID:
            self.err("%s gives no value" % what, node)
        numeric = s.kind in ("prim", "enum") and t.kind in ("prim", "enum") and BOOL not in (s, t)
        self.err("%s is %s %s, and %s %s is needed%s" % (what, self.a(s), s, self.a(t), t,
                 " (a cast would do it)" if numeric else ""), node)

    @staticmethod
    def a(t):
        return "an" if t.name[:1] in "aeiouAEIOU" else "a"

    # ---- constants and names ----
    def e_int(self, n, want=None):
        v, suffix = n.value, n.suffix
        if "u" in suffix and "l" in suffix:
            kinds = (ULONG,)
        elif "u" in suffix:
            kinds = (UINT, ULONG)
        elif "l" in suffix:
            kinds = (LONG, ULONG)
        else:
            kinds = (INT, UINT, LONG, ULONG)
        for t in kinds:
            if self.fits(v, t):
                return self.const(v, t)
        self.err("%d does not fit in 64 bits" % v, n)

    def e_real(self, n):
        text = n.text.replace("_", "")
        kind = text[-1].lower() if text[-1].lower() in "fdm" else "d"
        if text[-1].lower() in "fdm":
            text = text[:-1]
        if kind == "m":                 # 1.10m: 110 with two digits behind the point
            import decimal
            try:
                sign, digits, exp = decimal.Decimal(text).as_tuple()
            except decimal.InvalidOperation:
                self.err("%s is no number" % n.text, n)
            whole = int("".join(str(d) for d in digits))
            if exp > 0:
                whole, exp = whole * 10 ** exp, 0
            if whole >> 96 or -exp > 28:
                self.err("%s does not fit in a decimal" % n.text, n)
            return Val(self.number((whole, -exp), DECIMAL), DECIMAL)
        v = float(text)
        if kind == "f":
            return self.const(single(v), FLOAT)
        return self.const(v, DOUBLE)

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
        if t.is_struct():
            return self.zero(t)
        if t.is_ref():
            return Val("0", NULL)
        return self.const(0.0 if t.real else 0, t)

    def e_paren(self, n, want=None):
        v = self.expr(n.e, want)
        if v.typeinfo is None and v.const is None:
            v.code = "(%s)" % v.code
        return v

    def this_val(self, node=None, t=None):
        """this, as a Val."""
        v = Val(self.this_code(node), t or self.cls_type(self.cls))
        v.nonnull = v.is_this = True
        return v

    def e_this(self, n):
        return self.this_val(n)

    def e_raw(self, n):                 # a value the compiler itself put into the tree
        return n.val

    def e_lambda(self, n, want=None):
        if want is None or want.kind != "delegate":
            self.err("a lambda needs to know what it is to be: give it to a variable or a parameter of a delegate type "
                     "(Func<...>, Action<...>), not to var%s" % ("" if want is None else " or to %s %s" % (self.a(want), want)), n)
        return self.lambda_val(n, want, n)

    def e_throwx(self, n):
        return self.thrown(n.e)

    def e_unchecked(self, n, want=None):    # unchecked(...): a constant that does not fit is cut off without a word
        saved = getattr(self, "unchecked", False)
        self.unchecked = True
        v = self.expr(n.e, want)
        self.unchecked = saved
        if v.typeinfo is None and v.const is None:
            v.code = "(%s)" % v.code
        return v

    def e_discard(self, n):
        v = self.value(n.e)
        return Val("(void)(%s)" % v.code if False else v.code, VOID, pure=False)

    def type_full_name(self, t):
        if t.is_cls():
            return t.info.full_name()
        if t.kind == "enum":
            return (t.info.namespace + "." if t.info.namespace else "") + t.name
        sysname = {"bool": "Boolean", "byte": "Byte", "char": "Char", "short": "Int16", "ushort": "UInt16", "int": "Int32",
                   "uint": "UInt32", "string": "String", "object": "Object", "long": "Int64", "ulong": "UInt64",
                   "float": "Single", "double": "Double", "decimal": "Decimal", "sbyte": "SByte", "void": "Void"}
        if t.name in sysname:
            return "System." + sysname[t.name]
        if t.kind == "array":
            return self.type_full_name(t.elem) + "[]"
        return t.name

    def e_typeof(self, n):
        t = self.type(n.type)
        full = self.type_full_name(t)
        return Val(self.lit(full), TYPEOBJ, const=full)

    def e_base(self, n):
        if self.fn.static or self.cls.base is None:
            self.err("base needs a method of a class that extends another", n)
        if self.lam is not None and not self.lam.byparam:
            self.err("base inside a lambda is not supported: call a method of the class that does it", n)
        v = Val("this", self.cls_type(self.cls.base))
        v.typeinfo = ("base", self.cls.base)
        return v

    def e_typeref(self, n):
        v = Val("", VOID)
        t = self.type(n.type)
        v.typeinfo = ("class", t.info) if t.is_cls() else ("type", t)
        return v

    def group_of(self, n, want, msg, recv=None, missing=None):
        """The name of a method that is not being called: a value only where a delegate is wanted."""
        if not (want is GROUP or (want is not None and want.kind == "delegate")):
            self.err(missing or msg, n)
        v = Val("", GROUP)
        v.group, v.recv, v.missing = n, recv, missing
        return v

    def methods_of(self, c, name):
        """The methods of class c called name, the generic ones too."""
        out = list(c.method_group(name))
        for s in c.scopes():
            out += s.gmethods.get(name, [])
        return out

    def e_name(self, n, want=None):
        name = n.name
        loc = self.lookup(name)
        if loc is not None:
            if loc.const is not None:
                return self.const(loc.const, loc.t)
            if getattr(loc, "func", None) is not None:
                return self.group_of(n, want, "%s is a function: call it" % name)
            if getattr(loc, "ptr", False):      # a ref or out parameter of a big type: the address came in
                v = Val(loc.cname, loc.t, lval=True)
                v.place = "(*%s)" % loc.cname
            else:
                v = self.at(self.var_place(loc), loc.t)
                if getattr(loc, "rng", None) is not None:   # a C++ int: read as a long, as every int is
                    v.rng = loc.rng
                    v.code16 = v.code
                    v.code = "((long)%s)" % v.code
            if not loc.boxed:                   # (a variable a lambda shares can change behind the statement's back)
                v.local = loc.cname
                v.is_param = getattr(loc, "param", False)
            return v
        if self.cls is not None:
            m = self.member_of(self.cls, name, None, n)
            if m is not None:
                return m
            if self.methods_of(self.cls, name):
                return self.group_of(n, want, "%s is a method: call it, or hand it over where a delegate is wanted" % name)
        v = self.type_ref(n, missing=False)
        if v is None:
            owner = self.static_find(name, False, n)    # using static Type: a static member of it
            if owner is not None:
                return self.e_member(Node("member", n.line, obj=owner, name=name, targs=None), want)
            if name in self.spaces:
                self.err("%s is a namespace: a type of it must follow (%s.Type)" % (name, name), n)
            self.err("the name %s does not exist here" % name, n)
        return v

    def type_ref(self, n, missing=True):
        """A name that stands for a type (Console, Point, Color, List<int>): a Val that says which.
        n.qual, where there is one: the namespace written in front of it."""
        name = n.name
        qual = getattr(n, "qual", None)
        v = Val("", VOID)
        other = self.alias(name) if not n.targs and not qual and name not in self.binds_now() else None
        if other is not None and other[0] == "type":    # using Name = Type;
            t = other[1]
            v.typeinfo = ("class", t.info) if t.is_cls() else ("enum", t.info) if t.kind == "enum" else ("type", t)
        elif n.targs:                           # Name<int>: a generic class
            t = self.type(Node("type", n.line, name=name, args=n.targs, rank=0, qual=qual))
            v.typeinfo = ("class", t.info) if t.is_cls() else ("type", t)
        elif name in self.classes:
            self.see(name, self.classes[name].namespace, n)
            self.cls_type(self.classes[name])
            v.typeinfo = ("class", self.classes[name])
        elif name in self.enums:
            self.see(name, self.enums[name].namespace, n)
            v.typeinfo = ("enum", self.enums[name])
        elif name in self.BUILTIN_CLASSES:
            if name in BUILTIN_NS:
                self.see(name, BUILTIN_NS[name], n)
            v.typeinfo = ("builtin", name)
        else:
            t = (None if qual else self.binds_now().get(name)) or self.type_by_name(name)
            if t is None:
                if not missing:
                    return None
                if qual:
                    self.space_of(qual, n)
                self.err("there is no type %s" % ".".join((qual or []) + [name]), n)
            if name in BUILTIN_NS:
                self.see(name, BUILTIN_NS[name], n)
            v.typeinfo = ("class", t.info) if t.is_cls() else ("type", t)
        return v

    def member_of(self, cls, name, obj, node, base=None):
        """Field or property name of class cls, reached through obj (a Val; None: this, or static).
        base: the class base.Name means: its own get and set are called, not what overrides them."""
        f = cls.field(name)
        if f is not None:
            if f.is_const:
                return self.const(self.const_value(f), f.t)
            f.cls.touched = cls.touched = True      # (the class must be there in the C++: gen.py, dormant)
            if f.static:
                return self.at(f.cname, f.t)
            if obj is None:
                if self.fn.static:
                    self.err("%s belongs to an object, and a static method has none" % name, node)
                return self.at("%s->%s" % (self.this_code(node), f.cname), f.t)
            obj = self.nn(obj)
            return self.at("%s->%s" % (obj.code, f.cname), f.t, pure=obj.pure, simple=obj.simple)
        p = cls.prop(name)
        if p is None:
            return None
        if p.static:
            recv = ""
        elif obj is None:
            if self.fn.static:
                self.err("%s belongs to an object, and a static method has none" % name, node)
            recv = self.this_code(node) + "->"
        else:
            obj = self.nn(obj)
            recv = obj.code + "->"
        if p.field is not None:
            return self.at((p.field.cname if p.static else recv + p.field.cname), p.t,
                           pure=obj.pure if obj else True, simple=obj.simple if obj else True)
        if base is not None and not p.static:
            recv = base.cname + "::"
        if p.get is not None:
            v = Val("%s%s(%s)" % (recv, self.need(p.get).cname, self.place_for(p.t) if p.t.big else ""), p.t, pure=False)
            v.fresh = True
        else:
            v = Val("0", p.t, pure=False)
            v.noget = name
        if p.set is not None:
            self.need(p.set)
            v.setter = lambda code, recv=recv, p=p: "%s%s(%s)" % (recv, p.set.cname, code)
        return v

    def e_member(self, n, want=None):
        name = n.name
        space = self.space_chain(n.obj) if n.obj.kind in ("name", "member") else None
        if space is not None:                   # System.IO.File: a type named with its namespace in front
            if space + "." + name in self.spaces and name not in self.classes and name not in self.enums:
                self.err("%s.%s is a namespace: a type of it must follow" % (space, name), n)
            return self.type_ref(Node("name", n.line, name=name, targs=getattr(n, "targs", None), qual=space.split(".")))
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
                    if self.methods_of(what, name):
                        return self.group_of(n, want, "%s.%s is a method: call it" % (what.name, name))
                    v = self.static_more(what, name, n)
                    if v is not None:
                        return v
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
            tname = what if kind == "builtin" else what.name
            v = self.lib_static_get(tname, name, n)
            if v is None:
                more = self.classes.get("cs_" + tname)  # the rest of Console, Environment ...: C# in the prelude
                if more is not None and more.lib:
                    self.cls_type(more)
                    if more.field(name) is not None or more.prop(name) is not None:
                        return self.member_of(more, name, None, n)
            if v is None:
                return self.group_of(n, want, "", missing="%s.%s is not there (or not yet)" % (self.type_name(ov), name))
            return v
        if ov.t.is_cls():
            names = getattr(ov.t, "names", None)
            if names and name in names:         # a part of a tuple by the name the program gave it
                name = "Item%d" % (names.index(name) + 1)
            m = self.member_of(ov.t.info, name, ov, n)
            if m is None:
                if self.methods_of(ov.t.info, name) or self.extensions(name):
                    return self.group_of(n, want, "%s is a method: call it" % name, recv=ov)
                self.err("%s %s has no member %s" % (self.a(ov.t), ov.t, name), n)
            return m
        v = self.member_more(ov, name, n)
        if v is None:
            v = self.lib_get(ov, name, n)
        if v is None:
            return self.group_of(n, want, "", recv=ov,
                                 missing="%s %s has no member %s (or not yet)" % (self.a(ov.t), ov.t, name))
        return v

    # ---- calls ----
    def stable(self, v):
        """Does v give the same whatever else of the statement runs first? A constant does, and a
        variable of the method that nothing in the statement assigns to."""
        if v.const is not None or v.t is NULL or getattr(v, "is_this", False) or getattr(v, "byref", False):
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
                if getattr(v, "byref", False):
                    codes.append(v.code)
                    continue
                fill, kept = self.keep(v)
                pre.append(fill)
                codes.append(kept.code)
            else:
                codes.append(v.code)
        return pre, codes

    def seq(self, pre, code):
        return "(%s, %s)" % (", ".join(pre), code) if pre else code

    def array_from(self, vals, elem, node):
        """A new array that holds these values."""
        tmp = self.temp(array_of(elem).ctype())
        code = ["%s = (%s *)%s(%d, %d, %s)" % (tmp, elem.ctype(), self.rt("cs_newarr"), len(vals), elem.shift(), elem.refs())]
        for k, v in enumerate(vals):
            code.append(self.put("%s[%d]" % (tmp, k), self.conv(v, elem, node, what="the element")))
        out = Val(self.seq(code, tmp), array_of(elem), pure=False)
        out.nonnull = True
        return out

    def call_method(self, m, recv, args, node, virtual=True):
        """Call method m with these arguments (Arg each). recv: the Val of the object (None for a static
        method or for this)."""
        self.need(m)
        vals = []
        if recv is not None:
            vals.append(self.nn(recv))
        bound = self.bind(m.params, args)
        if bound is None:
            self.err("lcs: the arguments of %s do not fit its parameters" % m.name, node)
        for p, entry in zip(m.params, bound):
            if isinstance(entry, tuple) and entry[0] == "default":
                vals.append(self.default_val(p))
            elif isinstance(entry, tuple):      # params T[] rest: the arguments that are left, as an array
                items = entry[1]
                if len(items) == 1 and items[0].val is not None and self.can(items[0].val, p.t) is not None \
                        and items[0].val.t is not NULL:
                    vals.append(self.conv(items[0].val, p.t, node))
                else:
                    vals.append(self.array_from([a.val for a in items], p.t.elem, node))
            elif entry.val is None and entry.node.kind == "lambda":
                vals.append(self.lambda_val(entry.node, p.t, node))
            elif entry.val is None and entry.node.kind == "name":       # out _: a place nobody looks at
                vals.append(self.byref(self.temp(p.t.ctype()), p.t))
            elif entry.val is None:             # out var x: declare it here
                loc = self.hoist(entry.node.name, p.t, entry.node)
                vals.append(self.byref(self.var_place(loc), p.t))
            elif entry.mode == "in":
                a = self.conv(entry.val, p.t, node, what="the argument for %s" % p.name)
                if a.t.is_struct() and not getattr(a, "fresh", False) and not (
                        getattr(a, "local", None) is not None and not self.param_mutated(m, p)):
                    a = self.own(a)     # (a variable of this method goes as it is to a method that leaves it alone)
                vals.append(a)
            else:
                a = entry.val
                vals.append(self.byref(a.place, a.t))
                self.assigned.add(getattr(a, "local", None) or a.place)
        pre, codes = self.ordered(vals)
        ext = getattr(m, "extern", None)
        if ext:                         # a routine of the C library: what C++ hands over by reference, C takes
            if ext.startswith("cs_"):   # as an address
                self.rt(ext)
            codes = ["&%s" % c if getattr(v, "byref", False) else c for c, v in zip(codes, vals)]
        out = [self.place_for(m.ret)] if m.ret.big and m.kind != "ctor" else []    # where a big result goes
        for name, t in getattr(m, "caps", ()):  # a function inside a method: the variables it shares with it
            loc = self.lookup(name)
            if loc is None or not loc.boxed:
                self.err("%s uses the variable %s, which has no value yet where it is called" % (m.name, name), node)
            out.append(loc.cname)
        if m.static:
            code = "%s(%s)" % (m.cname, ", ".join(out + codes))
        elif recv is None and virtual:
            code = "%s->%s(%s)" % (self.this_code(node), m.cname, ", ".join(out + codes))
        elif recv is None:
            if self.lam is not None and not self.lam.byparam:
                self.err("base inside a lambda is not supported: call a method of the class that does it", node)
            code = "%s::%s(%s)" % (m.cls.cname, m.cname, ", ".join(out + codes))
        else:
            code = "%s->%s(%s)" % (codes[0], m.cname, ", ".join(out + codes[1:]))
        ret = m.ret
        if ext and ret is STRING and not ext.startswith("cs_"):
            code = "%s(%s)" % (self.rt("cs_fromc"), code)
        if ext and ret is BOOL:
            code = "(%s != 0)" % code
        out = Val(self.seq(pre, code), ret, pure=False)
        out.fresh = out.nonnull = ret.is_struct() or m.kind == "ctor"
        return out

    def e_call(self, n):
        fn = n.fn
        while fn.kind == "paren":
            fn = fn.e
        if fn.kind == "name":
            name = fn.name
            loc = self.lookup(name)
            if loc is not None:
                if getattr(loc, "func", None) is not None:
                    return self.call_local(loc.func, n)
                v = self.e_name(fn)
                if v.t.kind == "delegate":
                    return self.invoke(v, self.arg_vals(n.args), n)
                self.err("%s is a variable, not a method" % name, n)
            group = self.methods_of(self.cls, name) if self.cls is not None else []
            if not group and self.cls is not None and (self.cls.field(name) or self.cls.prop(name)):
                v = self.member_of(self.cls, name, None, n)
                if v.t.kind == "delegate":
                    return self.invoke(v, self.arg_vals(n.args), n)
                self.err("%s is not a method" % name, n)
            if not group and self.cls is not None and not self.fn.static and name in ("GetType", "ToString", "Equals"):
                v = self.lib_call(self.this_val(n), name, n.args, n)    # what every object has
                if v is not None:
                    return v
            if not group and name == "ReferenceEquals":     # object's own, which every class has
                return self.lib_static_call("object", name, n.args, n)
            if not group:
                owner = self.static_find(name, True, n)     # using static Type: a static method of it
                if owner is not None:
                    return self.e_call(Node("call", n.line, args=n.args,
                                            fn=Node("member", fn.line, obj=owner, name=name, targs=fn.targs)))
                self.err("there is no method %s here" % name, n)
            args = self.arg_vals(n.args)
            m = self.pick(group, args, name, n, targs=fn.targs)
            if not m.static and self.fn.static:
                self.err("%s belongs to an object, and a static method has none" % name, n)
            return self.call_method(m, None, args, n)
        if fn.kind != "member":
            v = self.value(fn)
            if v.t.kind == "delegate":
                return self.invoke(v, self.arg_vals(n.args), n)
            self.err("this cannot be called", n)
        name = fn.name
        ov = self.expr(fn.obj)
        if ov.typeinfo is not None:
            kind, what = ov.typeinfo
            if kind == "class":
                group = [m for m in self.methods_of(what, name) if m.static]
                if not group:
                    f = what.field(name) or what.prop(name)
                    if f is not None and f.static and f.t.kind == "delegate":
                        return self.invoke(self.member_of(what, name, None, n), self.arg_vals(n.args), n)
                    v = self.static_call_more(what, name, n)
                    if v is not None:
                        return v
                    self.err("%s has no static method %s" % (what.name, name), n)
                args = self.arg_vals(n.args)
                return self.call_method(self.pick(group, args, what.name + "." + name, n, targs=fn.targs), None, args, n)
            if kind == "base":
                group = self.methods_of(what, name)
                if not group:
                    self.err("%s has no method %s" % (what.name, name), n)
                args = self.arg_vals(n.args)
                m = self.pick(group, args, "base." + name, n, targs=fn.targs)
                if m.abstract:
                    self.err("base.%s is abstract: there is nothing to call" % name, n)
                return self.call_method(m, None, args, n, virtual=False)
            tname = what if kind == "builtin" else what.name
            v = self.lib_static_call(tname, name, n.args, n)
            if v is None:
                more = self.classes.get("cs_" + tname)  # the rest of Console, Environment ...: C# in the prelude
                if more is not None and more.lib:
                    self.cls_type(more)
                    group = [m for m in self.methods_of(more, name) if m.static]
                    if group:
                        args = self.arg_vals(n.args)
                        return self.call_method(self.pick(group, args, "%s.%s" % (tname, name), n, targs=fn.targs),
                                                None, args, n)
            if v is None:
                self.err("%s.%s is not there (or not yet)" % (tname, name), n)
            return v
        if ov.t.is_cls():
            group = [m for m in self.methods_of(ov.t.info, name)]
            if group:
                args = self.arg_vals(n.args)
                m = self.pick(group, args, "%s.%s" % (ov.t, name), n, targs=fn.targs)
                if m.static:
                    self.err("%s is static: call it as %s.%s" % (name, m.cls.name, name), n)
                return self.call_method(m, ov, args, n)
            if ov.t.info.field(name) or ov.t.info.prop(name):
                v = self.member_of(ov.t.info, name, ov, n)
                if v.t.kind == "delegate":
                    return self.invoke(v, self.arg_vals(n.args), n)
        if ov.t.kind == "delegate" and name == "Invoke":
            return self.invoke(ov, self.arg_vals(n.args), n)
        v = self.call_more(ov, name, n)
        if v is None:
            v = self.lib_call(ov, name, n.args, n)
        if v is None:
            v = self.ext_call(ov, fn, n)
        if v is None:
            self.err("%s %s has no method %s (or not yet)" % (self.a(ov.t), ov.t, name), n)
        return v

    def ext_call(self, ov, fn, n):
        """value.Name(...) where Name is a method written with "this" in front of its first parameter."""
        cands = self.extensions(fn.name)
        if not cands:
            return None
        args = [Arg("in", None, fn.obj, ov)] + self.arg_vals(n.args)
        m = None
        if n is not getattr(self, "as_stmt", None):     # its value is used: list.Reverse() is the one that gives a list
            m = self.pick(cands, args, "", n, targs=fn.targs, value=True)
        if m is None:
            m = self.pick(cands, args, "%s.%s" % (ov.t, fn.name), n, targs=fn.targs)
        return self.call_method(m, None, args, n)

    # ---- operators ----
    def e_unary(self, n):
        op = n.op
        if op == "-" and n.e.kind == "int" and not n.e.suffix:
            if n.e.value == 2147483648:
                return self.const(INT_MIN, INT)
            if n.e.value == 1 << 63:
                return self.const(-(1 << 63), LONG)
        v = self.value(n.e)
        if v.t.is_cls():
            r = self.user_op(op, [v], n)
            if r is not None:
                return r
        if v.t.kind == "nullable":      # -x of an int?: null stays null
            fill, x = self.keep(v)
            r = self.box(self.e_unary_val(op, self.value_of(x, checked=False), n), None)
            return Val("(%s, %s ? %s : (%s)0)" % (fill, x.code, r.code, r.t.ctype()), r.t, pure=False)
        return self.e_unary_val(op, v, n)

    def e_unary_val(self, op, v, n):
        if op == "!":
            if v.t is not BOOL:
                self.err("! needs a bool, and this is %s %s" % (self.a(v.t), v.t), n)
            if v.const is not None:
                return self.const(not v.const, BOOL)
            return Val("(!%s)" % v.code, BOOL, pure=v.pure, simple=v.simple)
        if op == "~" and v.t.kind == "enum":
            return Val("(~%s)" % v.code, v.t, pure=v.pure, simple=v.simple)
        return self.negate(op, v, n)

    def e_binary(self, n):
        op = n.op
        if op == "+":
            return self.plus(n)
        a, b = self.value(n.a), self.value(n.b)
        return self.binop(op, a, b, n)

    def user_op(self, op, vals, n):
        """An operator a class declares for these operands: its call, or None."""
        cands = []
        for v in vals:
            if v.t.is_cls():
                for c in v.t.info.chain() if v.t.kind == "class" else [v.t.info]:
                    cands += [m for m in c.methods.get("op_" + op, []) if len(m.params) == len(vals) and m not in cands]
        if not cands:
            return None
        args = [Arg("in", None, n, v) for v in vals]
        return self.call_method(self.pick(cands, args, "operator " + op, n), None, args, n)

    # ---- ints kept in 16 bits where their range allows it (ranges.py) ----
    RANGES = {"byte": (0, 255), "char": (0, 255), "sbyte": (-128, 127), "short": (-32768, 32767), "ushort": (0, 65535)}

    def rng_of(self, v):
        """The range a whole number v is known to be in, or None."""
        if v.const is not None and type(v.const) is int and v.t.is_num() and not v.t.real and not v.t.big:
            return (v.const, v.const)
        if getattr(v, "rng", None) is not None:
            return v.rng
        if v.t.kind == "prim":
            return self.RANGES.get(v.t.name)
        return None

    def int16(self, code16, r, pure, simple):
        """An int worked out in 16 bits: to everything else a long, as every int is (code16 for what
        works in 16 bits too)."""
        v = Val("((long)%s)" % code16, INT, pure=pure, simple=simple)
        v.rng, v.code16 = r, code16
        return v

    def as16(self, v):
        """v as a C++ int of 16 bits (its value modulo 65536)."""
        if v.const is not None and type(v.const) is int:
            c = v.const & 0xFFFF
            return str(c - 0x10000 if c >= 0x8000 else c)
        if getattr(v, "code16", None) is not None:
            return v.code16
        if getattr(v, "m16", None) is not None:
            return v.m16
        if v.t is SHORT or v.t is SBYTE:
            return v.code
        return "((int)%s)" % v.code

    def binop(self, op, a, b, n):
        ta, tb = a.t, b.t
        pure, simple = a.pure and b.pure, a.simple and b.simple
        if ta.kind == "nullable" or tb.kind == "nullable":
            return self.lifted(op, a, b, n)
        if ta.is_cls() or tb.is_cls():
            r = self.user_op(op, [a, b], n)
            if r is not None:
                return r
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
            return self.shift(op, a, b, n)
        t = self.promote(a, b, n, op)
        if a.const is not None and b.const is not None:
            return self.const(self.fold(op, a.const, b.const, t, n), t)
        if op in ("/", "%") and b.const == 0 and not t.real:
            self.err("division by the constant zero", n)
        if t is INT and op in ("+", "-", "*", "&", "|", "^"):
            r = ranges.binop(op, self.rng_of(a), self.rng_of(b))
            if ranges.fits(r):          # the result fits: worked out modulo 65536 it is the same number
                return self.int16("(%s %s %s)" % (self.as16(a), op, self.as16(b)), r, pure, simple)
        if t is INT and op in ("/", "%"):   # of two numbers of 16 bits, not negative, the divisor not 0:
            ra, rb = self.rng_of(a), self.rng_of(b)     # the C++ division of 16 bits gives the same
            if ra is not None and rb is not None and ra[0] >= 0 and rb[0] >= 1 and ranges.fits(ra) \
                    and ranges.fits(rb):
                r = (ra[0] // rb[1], ra[1] // rb[0]) if op == "/" else (0, min(ra[1], rb[1] - 1))
                return self.int16("(%s %s %s)" % (self.as16(a), op, self.as16(b)), r, pure, simple)
        out = self.arith(op, self.as_num(a, t), self.as_num(b, t), t, n)
        if t in (INT, UINT) and op in ("+", "-", "*", "&", "|", "^") and (a.pure or b.pure):
            # the low 16 bits of + - * & | ^ come from the low 16 bits of the numbers alone: what a cast to
            # short, ushort, byte or char keeps of this is worked out in 16 bits (plan item 69)
            out.m16 = "(%s %s %s)" % (self.as16(a), op, self.as16(b))
        return out

    def small(self, v):
        """Can the number v be compared as 16 bits? -> "s" (as an int), "u" (unsigned), or None."""
        if v.const is not None:
            return "s" if -32768 <= v.const <= 32767 else "u" if 0 <= v.const <= 65535 else None
        if v.t in (BYTE, CHAR, SHORT, SBYTE):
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
        if t.big or t.real:
            return self.compare_big(op, self.as_num(a, t), self.as_num(b, t), t)
        if ranges.fits(self.rng_of(a)) and ranges.fits(self.rng_of(b)):
            return Val("(%s %s %s)" % (self.as16(a), op, self.as16(b)), BOOL, pure=pure, simple=simple)
        sa, sb = self.small(a), self.small(b)
        if sa and sb and (sa == sb or (a.const is not None and a.const >= 0) or (b.const is not None and b.const >= 0)
                          or (a.t in (BYTE, CHAR) or b.t in (BYTE, CHAR))):
            # both fit in 16 bits: no need for 32. (A byte beside an unsigned stays right: it has no sign.)
            if not (sa != sb and ((a.t in (SHORT, SBYTE)) or (b.t in (SHORT, SBYTE)))):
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
        if ta is TYPEOBJ and tb is TYPEOBJ:
            return Val("(%s%s(%s, %s))" % (neg, self.rt("cs_streq"), a.code, b.code), BOOL, pure=pure, simple=False)
        if ta.is_struct() or tb.is_struct():
            if tb.info is not ta.info if (ta.is_struct() and tb.is_struct()) else True:
                self.err("%s cannot compare %s %s with %s %s" % (op, self.a(ta), ta, self.a(tb), tb), n)
            if self.cls is None or not self.cls.lib:
                self.err("%s on %s %s needs an operator %s of its own in the struct: Equals compares its fields"
                         % (op, self.a(ta), ta, op), n)
            pre, (x, y) = self.ordered([a, b])  # (the library's own code, made for a struct: its Equals)
            return Val(self.seq(pre, "(%s%s->Equals((Object *)%s))" % (neg, x, y)), BOOL, pure=False)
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
        if v.t is STRING or v.t is TYPEOBJ:
            return v.const
        if v.t is BOOL:
            return "True" if v.const else "False"
        if v.t is CHAR:
            return chr(v.const)
        if v.t.kind == "enum":
            for name, value in v.t.info.members.items():
                if value == v.const:
                    return name
        if v.t.kind == "prim":
            return self.num_text(v.const, v.t)
        return str(v.const)

    def as_string(self, v, node):
        """v as a string, the way ToString() and + and $"{}" have it."""
        text = self.text_of(v)
        if text is not None:
            return self.const(text, STRING)
        t = v.t
        if t is STRING:
            return v
        if t is TYPEOBJ:
            return Val(v.code, STRING, pure=v.pure, simple=v.simple)
        if t is CHAR:
            return Val("%s(%s)" % (self.rt("cs_ctos"), v.code), STRING, pure=v.pure, simple=False)
        if t is BOOL:
            return Val("%s(%s)" % (self.rt("cs_ztos"), v.code), STRING, pure=v.pure, simple=False)
        if t is UINT:
            return Val("%s(%s)" % (self.rt("cs_utos"), v.code), STRING, pure=v.pure, simple=False)
        if t.big or t.real:
            return Val(self.num_string(v), STRING, pure=v.pure, simple=False)
        if t.is_num():
            return Val("%s((long)%s)" % (self.rt("cs_itos"), v.code), STRING, pure=v.pure, simple=False)
        if t.kind == "enum":
            return Val("%s(%s)" % (self.enum_names(t.info), v.code), STRING, pure=v.pure, simple=False)
        if t.is_obj():
            return Val("%s((Object *)%s)" % (self.rt("cs_ostr"), v.code), STRING, pure=False)
        if t.kind == "array":           # as .NET has it: the name of its type
            return self.const(self.type_full_name(t), STRING)
        self.err("%s %s as text is not supported" % (self.a(t), t), node)

    def append(self, v, fmt, node):
        """The call that adds v to the string being put together."""
        t = v.t
        if fmt:
            kind, digits = fmt[0], fmt[1:]
            if not t.is_num() or t is CHAR or kind not in "XxDdFfNn" or (digits and not digits.isdigit()):
                self.err("the format %r is not supported (X, D, F and N with numbers are)" % fmt, node)
            if t is DECIMAL:
                if kind not in "Ff":
                    self.err("the format %r on a decimal is not supported (F is)" % fmt, node)
                r = "%s(%s, %s, %d)" % (self.rt("cs_mscale"), self.place_for(t), v.code, int(digits) if digits else 2)
                return "%s(%s(%s))" % (self.rt("cs_bs"), self.rt("cs_mtos"), r)
            if kind in "FfNn":          # F2: so many digits behind the point; N2: and the thousands apart
                places = int(digits) if digits else 2
                if t is FLOAT:
                    v = self.num_conv(v, DOUBLE)
                elif not t.real and not t.big:
                    v = self.num_conv(v, LONG)
                how = (0 if v.t is DOUBLE else 1 if v.t is LONG else 2) + (4 if kind in "Nn" else 0)
                return "%s(%s, %d, %d)" % (self.rt("cs_bfix"), v.code, places, how)
            if t.real:
                self.err("the format %r is for whole numbers" % fmt, node)
            width = int(digits) if digits else 0
            if t.big:
                if kind in "Xx":
                    return "%s(%s, %d, %d)" % (self.rt("cs_bqx"), v.code, width, kind == "X")
                return "%s(%s, %d, %d)" % (self.rt("cs_bqd"), v.code, width, t is LONG)
            if kind in "Xx":
                code = "(unsigned long)%s" % v.code if t.bits == 32 else "(unsigned long)(unsigned)%s" % v.code \
                    if t is SHORT else "(unsigned long)(%s & 255)" % v.code if t is SBYTE else "(unsigned long)%s" % v.code
                return "%s(%s, %d, %d)" % (self.rt("cs_bx"), code, width, kind == "X")
            return "%s((long)%s, %d)" % (self.rt("cs_bd"), v.code, width)
        if t is STRING or t is TYPEOBJ:
            return "%s(%s)" % (self.rt("cs_bs"), v.code)
        if t is CHAR:
            return "%s(%s)" % (self.rt("cs_bc"), v.code)
        if t is BOOL:
            return "%s(%s)" % (self.rt("cs_bz"), v.code)
        if t is UINT:
            return "%s(%s)" % (self.rt("cs_bu"), v.code)
        if t.big or t.real:
            return self.num_append(v)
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
                fill, v = self.keep(v)
                pre.append(fill)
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

    def once(self, tv):
        """The variable tv is read and then written (x += 1, x++): its place is worked out once.
        -> (what to do first, the Val to read and write)"""
        if tv.pure and tv.simple:
            return [], tv
        ptr = self.temp(tv.t.ctype() + " *")
        return ["%s = %s" % (ptr, tv.code if tv.t.big else "&" + tv.place)], self.deref(ptr, tv.t)

    def e_assign(self, n):
        op = n.op
        if n.target.kind == "tuple":    # (a, b) = ...
            if op != "=":
                self.err("%s on a tuple of variables" % op, n)
            return self.deconstruct(n)
        tv = self.target(n.target)
        if op == "??=":                 # a ??= b: b goes in only if a is null
            if not tv.t.is_ref() or tv.setter is not None:
                self.err("??= needs a variable that can be null", n)
            vv = self.conv(self.value(n.value, tv.t), tv.t, n, what="the value")
            pre, cur = self.once(tv)
            return Val(self.seq(pre, "(%s ? %s : %s)" % (cur.code, cur.code, self.put(cur.place, vv))), tv.t, pure=False)
        if op == "=":
            vv = self.conv(self.value(n.value, tv.t), tv.t, n, what="the value")
            if tv.setter is not None:
                return Val(tv.setter(vv.code), VOID, pure=False)
            return Val(self.put(tv.place, vv), tv.t, pure=False)
        bop = op[:-1]
        vv = self.value(n.value, tv.t if tv.t.kind == "delegate" else None)
        if tv.setter is not None:       # a property: set(get op value)
            if getattr(tv, "noget", None):
                self.err("%s cannot be read" % tv.noget, n)
            r = self.conv(self.binop_any(bop, Val(tv.code, tv.t, pure=False), vv, n), tv.t, n, explicit=tv.t.is_num())
            return self.set_after(tv, r)
        if tv.t is STRING and bop == "+":
            r = self.build([(Val(tv.code, STRING, pure=tv.pure, simple=tv.simple), None, None), (vv, None, None)], n)
            if not tv.simple:
                self.err("+= on this kind of string is not supported: write a = a + b with a variable", n)
            return Val("(%s = %s)" % (tv.place, r.code), STRING, pure=False)
        if tv.t.kind == "nullable":     # x += 1 on an int?: null stays null
            pre, cur = self.once(tv)
            r = self.conv(self.lifted(bop, Val(cur.code, cur.t, pure=cur.pure, simple=cur.simple), vv, n), tv.t, n)
            return Val(self.seq(pre, self.put(cur.place, r)), tv.t, pure=False)
        if tv.t.is_cls():               # a class with an operator of its own: x = x op y
            pre, cur = self.once(tv)
            r = self.conv(self.binop(bop, Val(cur.code, cur.t, pure=cur.pure, simple=cur.simple), vv, n), tv.t, n)
            return Val(self.seq(pre, self.put(cur.place, r)), tv.t, pure=False)
        if tv.t.kind == "delegate":
            self.err("%s on a delegate (several methods behind one delegate, events) is not supported" % op, n)
        if not (tv.t.is_num() or tv.t.kind == "enum" or tv.t is BOOL):
            self.err("%s does not work on %s %s" % (op, self.a(tv.t), tv.t), n)
        if tv.t.kind == "enum":
            if bop not in ("|", "&", "^") or vv.t is not tv.t:
                self.err("%s on an enum needs another %s" % (op, tv.t), n)
            return Val("(%s %s %s)" % (tv.place, op, vv.code), tv.t, pure=False)
        if tv.t is BOOL:
            if bop not in ("|", "&", "^") or vv.t is not BOOL:
                self.err("%s does not work on a bool" % op, n)
            return Val("(%s %s %s)" % (tv.place, op, vv.code), BOOL, pure=False)
        if not vv.t.is_num():
            self.err("%s needs a number, and this is %s %s" % (op, self.a(vv.t), vv.t), n)
        if not (tv.t.is_small() and tv.t is not SBYTE and vv.t.is_small()):
            # the long way round, as C# defines it: x = (T)(x op y), with x looked up once
            if bop not in ("<<", ">>") and self.can(vv, tv.t) is None:
                self.err("%s: %s %s does not go into %s %s without a cast" % (op, self.a(vv.t), vv.t, self.a(tv.t), tv.t), n)
            pre, cur = self.once(tv)
            r = self.conv(self.binop(bop, Val(cur.code, cur.t, pure=cur.pure, simple=cur.simple), vv, n), tv.t, n,
                          explicit=True)
            return Val(self.seq(pre, self.put(cur.place, r)), tv.t, pure=False)
        if bop in ("<<", ">>"):
            count = str(vv.const & 31) if vv.const is not None else "((int)%s & 31)" % vv.code
            return Val("(%s %s %s)" % (tv.place, op, count), tv.t, pure=False)
        wide = tv.t.bits < 32 and vv.t.bits > tv.t.bits and vv.const is None
        if bop in ("/", "%") and (wide or (tv.t.bits < 32 and vv.const is not None and not self.fits(vv.const, tv.t))):
            # x /= big: the division is done in 32 bits and the result cut down, as C# has it
            if not tv.simple:
                self.err("%s with a larger number on this is not supported: write it out" % op, n)
            r = self.binop(bop, Val(tv.code, tv.t), vv, n)
            return Val("(%s = (%s)%s)" % (tv.place, tv.t.ctype(), r.code), tv.t, pure=False)
        if tv.t.bits == 32 and self.promote(Val(tv.code, tv.t), vv, n, op) is LONG:
            self.err("%s on %s %s and %s %s would give a long: cast one of them" % (op, self.a(tv.t), tv.t,
                                                                                 self.a(vv.t), vv.t), n)
        if vv.const is not None:
            rhs = self.number(tv.t.wrap(vv.const) if bop not in ("/", "%") else vv.const, tv.t)
        elif vv.t is tv.t:
            rhs = vv.code
        else:
            rhs = "((%s)%s)" % (tv.t.ctype(), vv.code)
        if bop in ("/", "%") and vv.const == 0:
            self.err("division by the constant zero", n)
        if bop in ("/", "%") and vv.const is None and self.checks:
            self.rt("cs_xzero")
            rhs = "cs_nz(%s)" % rhs if tv.t.bits == 32 else "((%s)cs_nz((long)%s))" % (tv.t.ctype(), rhs)
        return Val("(%s %s %s)" % (tv.place, op, rhs), tv.t, pure=False)

    def set_after(self, tv, r):
        """tv = r where r was worked out from tv itself (x[i] += 1): what tv's object and index are is
        known by then, and not worked out again."""
        after = getattr(tv, "setter_after", None)
        if after is None:
            return Val(tv.setter(r.code), VOID, pure=False)
        fill, kept = self.keep(r)
        return Val("(%s, %s)" % (fill, after(kept.code)), VOID, pure=False)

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
        t = v.t
        if t.kind == "nullable" and v.setter is None:
            pre, cur = self.once(v)
            one = self.const(1, INT)
            r = self.conv(self.lifted(n.op[0], Val(cur.code, t, pure=cur.pure, simple=cur.simple), one, n), t, n)
            step = self.put(cur.place, r)
            if n.prefix or n is getattr(self, "as_stmt", None):
                return Val(self.seq(pre, step), t, pure=False)
            fill, old = self.keep(Val(cur.code, t))
            return Val(self.seq(pre + [fill, step], old.code), t, pure=False)
        if t.is_cls() and v.setter is None:     # an operator ++ of the class's own: x = op(x)
            pre, cur = self.once(v)
            r = self.user_op(n.op, [Val(cur.code, t, pure=cur.pure, simple=cur.simple)], n)
            if r is not None:
                step = self.put(cur.place, self.conv(r, t, n))
                if n.prefix or n is getattr(self, "as_stmt", None):
                    return Val(self.seq(pre, step), t, pure=False)
                fill, old = self.keep(Val(cur.code, t))
                return Val(self.seq(pre + [fill, step], old.code), t, pure=False)
        if not (t.is_num() or t.kind == "enum"):
            self.err("%s needs a number, and this is %s %s" % (n.op, self.a(t), t), n)
        if v.setter is not None and t.kind == "enum":
            self.err("%s on a property that is an enum is not supported: write it out" % n.op, n)
        one = self.const(1.0 if t.real else 1, DOUBLE if t.real else INT)
        if v.setter is not None:
            if getattr(v, "noget", None):
                self.err("%s cannot be read" % v.noget, n)
            r = self.conv(self.binop(n.op[0], Val(v.code, t, pure=False), one, n), t, n, explicit=True)
            return self.set_after(v, r)
        if t.kind == "enum" or (t.is_small() and t is not SBYTE):
            return Val("(%s%s)" % ((n.op, v.place) if n.prefix else (v.place, n.op)), t, pure=False)
        # long, float, double, sbyte: x = x + 1, with x looked up once; x++ gives what x was
        pre, cur = self.once(v)
        if t in (LONG, ULONG):
            step = "%s(%s, %d)" % (self.rt("cs_qinc"), cur.code, 1 if n.op == "++" else -1)
        else:
            r = self.conv(self.binop(n.op[0], Val(cur.code, t, pure=cur.pure, simple=cur.simple), one, n), t, n,
                          explicit=True)
            step = self.put(cur.place, r)
        if n.prefix or n is getattr(self, "as_stmt", None):
            return Val(self.seq(pre, step), t, pure=False)
        fill, old = self.keep(Val(cur.code, t))
        return Val(self.seq(pre + [fill, step], old.code), t, pure=False)

    def e_cond(self, n, want=None):
        c = self.value(n.cond)
        if c.t is not BOOL:
            self.err("the condition of ?: must be a bool, and this is %s %s" % (self.a(c.t), c.t), n)
        a, b = self.value(n.a, want), self.value(n.b, want)
        if a.t is NEVER or b.t is NEVER:
            t = b.t if a.t is NEVER else a.t
            if t is NEVER:
                t = want if want is not None else INT
        elif a.t is b.t:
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
        ct = t.vtype()
        return Val("(%s ? (%s)%s : (%s)%s)" % (c.code, ct, a.code, ct, b.code), t,
                   pure=c.pure and a.pure and b.pure, simple=c.simple and a.simple and b.simple)

    def e_coalesce(self, n, want=None):
        if n.a.kind == "nullcond":
            return self.coalesce_cond(n, want)
        return self.coalesce(self.value(n.a, want), n)

    def coalesce(self, a, n):
        b = self.value(n.b, a.t)
        if not a.t.is_ref():
            self.err("?? needs something that can be null", n)
        if a.t is NULL:
            return b
        if a.t.kind == "nullable" and b.t.kind != "nullable" and b.t is not NULL:   # x ?? 0: a number
            fill, x = self.keep(a)
            av = self.value_of(x, checked=False)
            t = av.t
            if b.t is not NEVER and self.can(b, t) is None and self.can(av, b.t) is not None:
                t = b.t
            av, b = self.conv(av, t, n), self.conv(b, t, n, what="the right side of ??")
            return Val("(%s, %s ? (%s)%s : (%s)%s)" % (fill, x.code, t.vtype(), av.code, t.vtype(), b.code), t,
                       pure=a.pure and b.pure, simple=False)
        if b.t is not NEVER and self.can(b, a.t) is None and self.can(a, b.t) is not None:
            a = self.conv(a, b.t, n)    # (Derived ?? Base: a Base)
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
        if not t.is_cls() or v.t.kind not in ("class", "object", "iface"):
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
        if v.t.kind in ("object", "iface") and (t.kind in ("nullable", "array") or t is STRING):
            return self.unbox(v, t, n, soft=True)
        if not t.is_cls() or v.t.kind not in ("class", "object", "iface"):
            self.err("as works on objects and classes here", n)
        self.need_isa()
        return Val("((%s)%s((Object *)%s, %d))" % (t.ctype(), self.rt("cs_as"), v.code, t.info.id), t,
                   pure=v.pure, simple=False)

    # ---- elements ----
    def e_index(self, n):
        ov = self.value(n.obj)
        if ov.t.is_cls():
            return self.indexer(ov, n)
        if getattr(n, "rest", None):
            self.err("arrays of several dimensions are not supported: use an array of arrays", n)
        i = self.conv(self.value(n.i), INT, n.i, what="the index")
        t = ov.t
        pure = ov.pure and i.pure
        if t.kind == "array":           # (the array first, then the index: as C# has it, see ordered)
            e = t.elem
            pre, (a, k) = self.ordered([ov, i])
            ptr = self.seq(pre, "(%s *)%s((char *)%s, %s)" % (e.ctype(), self.rt("cs_e%d" % (1 << e.shift())), a, k))
            return self.deref(ptr, e, pure=pure)
        if t is STRING:
            if ov.const is not None and i.const is not None and 0 <= i.const < len(ov.const):
                return self.const(ord(ov.const[i.const]), CHAR)
            pre, (a, k) = self.ordered([ov, i])
            return Val(self.seq(pre, "%s(%s, %s)" % (self.rt("cs_chr"), a, k)), CHAR, pure=pure, simple=False)
        if t.kind == "list":
            self.rt("cs_List")
            pre, (a, k) = self.ordered([self.nn(ov), i])
            return self.deref(self.seq(pre, "(%s *)cs_lat(%s, %s)" % (t.elem.ctype(), a, k)), t.elem, pure=pure)
        if t is SB:
            self.err("the characters of a StringBuilder cannot be reached by index yet", n)
        self.err("%s %s has no elements to index" % (self.a(t), t), n)

    def indexer(self, ov, n):
        """obj[i] or obj[i, j] where the class of obj declares this[...]: its get and set."""
        c = ov.t.info
        nodes = [n.i] + list(getattr(n, "rest", None) or [])
        props = [p for s in c.scopes() for p in s.indexers if len(p.index) == len(nodes)]
        if not props:
            self.err("%s %s has no elements to index%s" % (self.a(ov.t), ov.t, " this way" if c.indexers else ""), n)
        ivs = [self.value(e, props[0].index[k].t if len(props) == 1 else None) for k, e in enumerate(nodes)]
        best, cost = None, None
        for p in props:
            ks = [self.can(iv, q.t) for iv, q in zip(ivs, p.index)]
            if None not in ks and (cost is None or sum(ks) < cost):
                best, cost = p, sum(ks)
        if best is None:
            self.err("%s cannot be indexed by (%s)" % (ov.t, ", ".join(str(iv.t) for iv in ivs)), n)
        p = best
        ivs = [self.conv(iv, q.t, n.i, what="the index") for iv, q in zip(ivs, p.index)]
        vals = [self.nn(ov)] + ivs
        pre = []
        if not all(v.pure and v.simple for v in vals):  # worked out once, in order, whatever follows
            kept = []
            for v in vals:
                if v.const is not None:
                    kept.append(v)
                else:
                    fill, v = self.keep(v)
                    pre.append(fill)
                    kept.append(v)
            vals = kept
        o, ks = vals[0].code, [v.code for v in vals[1:]]
        if p.get is not None:
            out = [self.place_for(p.t)] if p.t.big else []
            v = Val(self.seq(pre, "%s->%s(%s)" % (o, self.need(p.get).cname, ", ".join(out + ks))), p.t, pure=False)
        else:
            v = Val("0", p.t, pure=False)
            v.noget = "this element"
        if p.set is not None:
            self.need(p.set)
            call = lambda code, m=p.set: "%s->%s(%s)" % (o, m.cname, ", ".join(ks + [code]))
            v.setter = lambda code: self.seq(pre, call(code))
            v.setter_after = call
        return v

    def fill(self, tmp, items, elem, node, at):
        """The assignments that put items into something: at(i) is the C++ for element i."""
        out = []
        for k, item in enumerate(items):
            v = self.conv(self.value(item, elem), elem, item, what="the element")
            out.append(self.put(at(k), v))
        return out

    def e_arrinit(self, n, want=None):
        if want is None or want.kind != "array":
            self.err("{ ... } needs an array type in front: new int[] { ... }", n)
        return self.new_array(want.elem, None, n, n)

    def new_array(self, elem, size, init, node):
        kind = elem.refs()
        if init is None and elem.is_struct():   # every element a struct of its own
            sz = self.conv(self.value(size), INT, size, what="the size")
            pre, (a, b) = self.ordered([sz, self.zero(elem)])
            return Val(self.seq(pre, "((%s *)%s(%s, (Object *)%s))" % (elem.ctype(), self.rt("cs_newarrs"), a, b)),
                       array_of(elem), pure=False)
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

    def e_newobj(self, n, want=None):
        if n.type is None:              # new(...): what is expected here
            if want is None:
                self.err("new() needs to know of what: write new Type()", n)
            t = want
        else:
            t = self.type(n.type)
        if t.kind == "iface":
            self.err("%s is an interface: there are no objects of it, only of classes that have it" % t, n)
        if t.kind == "delegate":        # new Action(Method)
            if len(n.args) != 1:
                self.err("new %s takes the method it is to call" % t, n)
            return self.conv(self.value(n.args[0][1], t), t, n)
        if t.kind == "class":
            c = t.info
            if c.abstract:
                self.err("%s is abstract: there are no objects of it" % c.name, n)
            if c.static:
                self.err("%s is static: there are no objects of it" % c.name, n)
            args = self.arg_vals(n.args)
            if c.struct and not args and not any(not m.params for m in c.ctors):
                v = self.zero(t)        # new S(): all zeroes, whatever constructors S has
            elif not c.ctors and not args:
                code = "(new %s)" % c.cname if c.trivial else "(new %s)->%s()" % (c.cname, self.default_ctor(c))
                v = Val(code, t, pure=c.trivial)
                v.nonnull = v.fresh = True
            else:
                if not c.ctors:
                    self.err("%s has no constructor that takes arguments" % c.name, n)
                m = self.pick(c.ctors, args, "new " + c.name, n)
                recv = Val("(new %s)" % c.cname, t)
                recv.nonnull = True
                v = self.call_method(m, recv, args, n)
                v.t = t
                v.nonnull = v.fresh = True
            if n.init:
                v = self.init_object(v, n.init, n)
            return v
        v = self.lib_new(t, n)
        if v is None:
            self.err("new %s is not supported" % t, n)
        return v

    def init_object(self, v, init, n):
        """new T { X = 1 }, new T { a, b }, new T { [k] = v }, new T { { k, v } }: the object, filled."""
        t = v.t
        c = t.info
        tmp = self.temp(t.ctype())
        code = ["%s = %s" % (tmp, self.own(v).code)]
        tv = Val(tmp, t)
        tv.nonnull = True
        raw = Node("raw", n.line, val=tv)
        for kind, name, e, line in init:
            if kind == "member":
                m = self.member_of(c, name, tv, n)
                if m is None:
                    self.err("%s has no member %s" % (c.name, name), n)
                if e.kind == "arrinit" and m.t.kind != "array":       # X = { 1, 2 }: added to what X holds
                    for item in e.items:
                        add = Node("call", line, fn=Node("member", line, obj=Node("raw", line, val=m), name="Add", targs=None),
                                   args=[("in", item)])
                        code.append(self.expr(add).code)
                    continue
                val = self.conv(self.value(e, m.t), m.t, e, what="the value for %s" % name)
                code.append(m.setter(val.code) if m.setter is not None else self.put(m.place, val))
            elif kind == "index":
                target = Node("index", line, obj=raw, i=name)
                code.append(self.expr(Node("assign", line, op="=", target=target, value=e)).code)
            else:
                items = e if kind == "pair" else [e]
                add = Node("call", line, fn=Node("member", line, obj=raw, name="Add", targs=None),
                           args=[("in", item) for item in items])
                code.append(self.expr(add).code)
        out = Val(self.seq(code, tmp), t, pure=False)
        out.nonnull = out.fresh = True
        return out

