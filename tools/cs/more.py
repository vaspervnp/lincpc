"""lcs, the C# compiler for LinCPC: patterns, switch as an expression, ?., ??=, await, [a, b].

A pattern is what stands behind "is", behind "case" and in the arms of a
switch expression. Each becomes a test in C++; a pattern that names a
variable (is Circle c) gives it its value on the way.

    shape is Circle { Radius: > 10 } c
        ((c = (Circle *)cs_as(shape, 7)) != 0 && c->Radius > 10)

await: a method marked async runs to its end when it is called, like any
other. Its Task<T> is the value itself, and await takes it as it is. There
is one thread of control in a program here, so nothing is lost by that
except the waiting.
"""
import copy
from .lex import CsError, tokens
from .parse import Node, Parser
from .funcs import walk, lambdas_in, free_names
from .types import (T, Val, BOOL, BYTE, CHAR, SHORT, USHORT, INT, UINT, SBYTE, LONG, ULONG, FLOAT, DOUBLE, STRING,
                    OBJECT, VOID, NULL, SB, NEVER, TYPEOBJ, GROUP, array_of, list_of)

ONCE = ("pconst", "prel", "pvar", "pany")       # patterns that look at their subject one time


class More:
    # ---- hooks of expr.py: members that are neither the program's nor lib.py's ----
    def static_more(self, cls, name, node):
        inner = self.classes.get(name)  # Outer.Inner: a class declared inside another
        if inner is not None and inner.node is not None and getattr(inner.node, "outer", None) == cls.name:
            self.cls_type(inner)
            v = Val("", VOID)
            v.typeinfo = ("class", inner)
            return v
        e = self.enums.get(name)
        if e is not None and getattr(e.node, "outer", None) == cls.name:
            v = Val("", VOID)
            v.typeinfo = ("enum", e)
            return v
        return None

    def static_call_more(self, cls, name, n):
        return None

    # ---- boxes: object o = 5, int? x ----
    def box(self, v, t):
        """The value v in a box of its own: a Val of type t (object, T?; None: T?)."""
        s = v.t
        bt = self.box_type(s)
        c = bt.info
        if t is None:
            t = self.nullable_of(s)
        tmp = self.temp(bt.ctype())
        made = "(%s = new %s, %s, (%s)%s)" % (tmp, c.cname, self.put("%s->%s" % (tmp, c.fields["v"].cname), v),
                                             t.ctype(), tmp)
        if s is STRING or s.kind == "array":    # a null stays a null
            fill, kept = self.keep(v)
            made = "(%s, %s ? (%s = new %s, %s, (%s)%s) : (%s)0)" % (
                fill, kept.code, tmp, c.cname, self.put("%s->%s" % (tmp, c.fields["v"].cname), kept), t.ctype(), tmp,
                t.ctype())
        out = Val(made, t, pure=False)
        out.nonnull = s is not STRING and s.kind != "array"
        return out

    def value_of(self, v, checked=True):
        """What the box v (an int?) holds. checked: with the test that it is there."""
        c = v.t.info
        code = v.code
        if checked and not getattr(v, "nonnull", False):
            code = "((%s)%s((Object *)%s))" % (v.t.ctype(), self.rt("cs_nv"), code)
        return self.at("%s->%s" % (code, c.fields["v"].cname), v.t.elem, pure=v.pure, simple=False, lval=False)

    def unbox(self, v, t, node, soft=False):
        """(int)o, (string)o, o as string: what the object holds, if it holds one of those.
        soft: null instead of an exception when it does not (as)."""
        inner = t.elem if t.kind == "nullable" else t
        bt = self.box_type(inner)
        self.need_isa()
        how = self.rt("cs_as" if soft else "cs_cast")
        ptr = "((%s)%s((Object *)%s, %d))" % (bt.ctype(), how, v.code, bt.info.id)
        if t.kind == "nullable":
            return Val("((%s)%s)" % (t.ctype(), ptr), t, pure=v.pure, simple=False)
        field = bt.info.fields["v"].cname
        if t is STRING or t.kind == "array":    # null is a string too
            tmp = self.temp(bt.ctype())
            return Val("((%s = %s) ? %s->%s : (%s)0)" % (tmp, ptr, tmp, field, t.ctype()), t, pure=v.pure, simple=False)
        self.rt("cs_xnull")
        return self.at("((%s)cs_nn((Object *)%s))->%s" % (bt.ctype(), ptr, field), t, pure=v.pure, simple=False, lval=False)

    def lifted(self, op, a, b, n):
        """An operator on numbers that may be missing (int?): with a null among them, == and != look at
        that, the comparisons are false and arithmetic gives null."""
        if a.t is NULL or b.t is NULL:
            x = b if a.t is NULL else a
            if op not in ("==", "!="):
                self.err("%s with null" % op, n)
            return Val("((char *)%s %s 0)" % (x.code, op), BOOL, pure=x.pure, simple=x.simple)
        pre, tests, vals = [], [], []
        for v in (a, b):
            if not (v.pure and v.simple):
                fill, v = self.keep(v)
                pre.append(fill)
            if v.t.kind == "nullable":
                tests.append(v.code)
                vals.append(self.value_of(v, checked=False))
            else:
                vals.append(v)
        r = self.binop(op, vals[0], vals[1], n)
        both = " && ".join(tests)
        if op == "==":
            code = "(%s ? %s : !%s && !%s)" % (both, r.code, tests[0], tests[1]) if len(tests) == 2 \
                else "(%s && %s)" % (both, r.code)
            return Val(self.seq(pre, code), BOOL, pure=a.pure and b.pure, simple=False)
        if op == "!=":
            code = "(%s ? %s : ((%s != 0) != (%s != 0)))" % (both, r.code, tests[0], tests[1]) if len(tests) == 2 \
                else "(!%s || %s)" % (both, r.code)
            return Val(self.seq(pre, code), BOOL, pure=a.pure and b.pure, simple=False)
        if r.t is BOOL and op in ("<", ">", "<=", ">="):
            return Val(self.seq(pre, "(%s && %s)" % (both, r.code)), BOOL, pure=a.pure and b.pure, simple=False)
        boxed = self.box(r, None)
        return Val(self.seq(pre, "(%s ? %s : (%s)0)" % (both, boxed.code, boxed.t.ctype())), boxed.t, pure=False)

    def member_more(self, ov, name, node):
        t = ov.t
        if t.kind == "nullable":
            if name == "HasValue":
                return Val("((char *)%s != 0)" % ov.code, BOOL, pure=ov.pure, simple=ov.simple)
            if name == "Value":
                return self.value_of(ov)
        if t.kind == "task":
            if name == "Result" and t.elem is not VOID:
                return Val(ov.code, t.elem, pure=False)
            if name in ("IsCompleted", "IsCompletedSuccessfully"):
                return Val("(%s, 1)" % ov.code if t.elem is not VOID else "1", BOOL, pure=False)
        return None

    def call_more(self, ov, name, n):
        t = ov.t
        if t.kind == "nullable":
            if name == "GetValueOrDefault":
                vals = self.ins(n.args, n, (0, 1), "GetValueOrDefault", [t.elem])
                other = self.conv(vals[0], t.elem, n) if vals else self.e_default(Node("default", n.line, type=None), t.elem)
                fill, x = self.keep(ov)
                av = self.value_of(x, checked=False)
                return Val("(%s, %s ? (%s)%s : (%s)%s)" % (fill, x.code, t.elem.vtype(), av.code, t.elem.vtype(), other.code),
                           t.elem, pure=ov.pure, simple=False)
            if name == "ToString" and not n.args:
                return Val("%s((Object *)%s)" % (self.rt("cs_ostr"), ov.code), STRING, pure=False)
        if t.kind == "task":
            if name in ("Wait", "GetResult"):
                self.ins(n.args, n, 0, "Task." + name)
                return Val(ov.code, VOID if name == "Wait" else t.elem, pure=False)
            if name in ("GetAwaiter", "ConfigureAwait", "AsTask"):
                return ov
        return None

    # ---- async, await, Task ----
    def ret_type(self, fn):
        """What return hands back in method fn: for an async method, what its Task holds."""
        r = fn.ret
        if r is not None and r.kind == "task" and (getattr(fn, "is_async", False) or r.elem is VOID):
            return r.elem
        return r

    def e_await(self, n):
        v = self.expr(n.e)
        if v.typeinfo is not None or v.t.kind != "task":
            self.err("await waits for a Task, and this is %s" % ("a type" if v.typeinfo is not None
                                                                  else "%s %s" % (self.a(v.t), v.t)), n)
        return Val(v.code, v.t.elem, pure=False)

    def task_static(self, name, args, node):
        """Task.Name(...)"""
        what = "Task." + name
        if name == "FromResult":
            v = self.ins(args, node, 1, what)[0]
            return Val(v.code, self.task_of(v.t), pure=v.pure, simple=False)
        if name == "Delay":
            v = self.conv(self.ins(args, node, 1, what)[0], INT, node, what="the milliseconds")
            return Val("%s(%s)" % (self.rt("cs_sleep"), v.code), self.task_of(VOID), pure=False)
        if name == "Run":
            if len(args) != 1 or args[0][1].kind != "lambda" or args[0][1].params:
                self.err("Task.Run takes a lambda without parameters: Task.Run(() => ...)", node)
            lam = args[0][1]
            t = self.probe(lam, [])
            if t is None:
                t = VOID
            if t.kind == "task":
                t = t.elem
            dt = self.delegate_of("Func<%s>" % t if t is not VOID else "Action", [], t)
            fv = self.lambda_val(lam, dt, node)
            out = [self.place_for(t)] if t.big else []
            return Val("%s->Invoke(%s)" % (fv.code, ", ".join(out)), self.task_of(t), pure=False)
        if name in ("WhenAll", "WaitAll"):
            vals = self.ins(args, node, what=what)
            if any(v.t.kind != "task" for v in vals):
                self.err("%s takes tasks" % what, node)
            return Val("(%s)" % ", ".join([v.code for v in vals] or ["0"]), self.task_of(VOID), pure=False)
        return None

    # ---- a ?. b ----
    def nullcond_parts(self, n):
        """obj?.rest -> (C++ that takes obj and is true when it is not null, the Val of rest)."""
        ov = self.value(n.obj)
        if not ov.t.is_ref() or ov.t is NULL:
            self.err("?. needs something that can be null, and this is %s %s" % (self.a(ov.t), ov.t), n)
        tmp = self.temp(ov.t.ctype())
        held = Val(tmp, ov.t)
        held.nonnull = True
        self.holes[id(n.hole)] = held
        test = "(%s = %s)" % (tmp, ov.code)
        if n.rest.kind == "nullcond":   # a?.b?.c: both must be there
            more, rv = self.nullcond_parts(n.rest)
            return "(%s && %s)" % (test, more), rv
        rv = self.expr(n.rest)
        if rv.typeinfo is not None:
            self.err("%s is a type, not a value" % self.type_name(rv), n)
        return test, rv

    def e_hole(self, n):
        return self.holes[id(n)]

    def e_nullcond(self, n, want=None):
        test, rv = self.nullcond_parts(n)
        if rv.t is VOID or (rv.t.kind == "task" and rv.t.elem is VOID):
            return Val("(%s ? (%s, 0) : 0)" % (test, rv.code), VOID, pure=False)
        if rv.t.is_ref():
            return Val("(%s ? %s : (%s)0)" % (test, rv.code, rv.t.ctype()), rv.t, pure=False)
        return self.nullcond_value(test, rv, n)

    def nullcond_value(self, test, rv, n):
        boxed = self.box(rv, None)      # a?.Length: an int?
        return Val("(%s ? %s : (%s)0)" % (test, boxed.code, boxed.t.ctype()), boxed.t, pure=False)

    def coalesce_cond(self, n, want):
        """a?.b ?? c where b is a number: the number, or c."""
        test, rv = self.nullcond_parts(n.a)
        if rv.t.is_ref():
            return self.coalesce(Val("(%s ? %s : (%s)0)" % (test, rv.code, rv.t.ctype()), rv.t, pure=False), n)
        if rv.t is VOID:
            self.err("the left side of ?? gives no value", n)
        b = self.value(n.b, rv.t)
        t = rv.t
        if b.t is not NEVER and self.can(b, t) is None and self.can(rv, b.t) is not None:
            t = b.t
        a, b = self.conv(rv, t, n), self.conv(b, t, n, what="the right side of ??")
        return Val("(%s ? (%s)%s : (%s)%s)" % (test, t.vtype(), a.code, t.vtype(), b.code), t, pure=False)

    # ---- [a, b, c] ----
    def e_collexpr(self, n, want=None):
        if want is None:
            self.err("[ ... ] needs to know what it is to be: an array, a List (not var)", n)
        if want.kind == "array":
            return self.array_from([self.value(e, want.elem) for e in n.items], want.elem, n)
        init = [("item", None, e, e.line) for e in n.items]
        node = Node("newobj", n.line, type=None, args=[], init=init or None)
        return self.e_newobj(node, want)

    # ---- tuples ----
    def tuple_parts(self, t, count, node):
        """The names of the members that the parts of a value of type t are, when it is taken apart."""
        if t.is_cls():
            c = t.info
            has = lambda name: c.prop(name) is not None or c.field(name) is not None
            if c.generic is not None and c.generic.name == "ValueTuple" and len(c.targs) == count:
                return ["Item%d" % (k + 1) for k in range(count)]
            if c.positional and len(c.positional) == count:
                return list(c.positional)
            if count == 2 and has("Key") and has("Value"):
                return ["Key", "Value"]
        self.err("%s %s cannot be taken apart into %d variables" % (self.a(t), t, count), node)

    def e_tuple(self, n, want=None):
        if any(e.kind == "declexpr" for e in n.items):
            self.err("variables are declared in a tuple only where it is assigned to: (int a, int b) = ...", n)
        wants = [None] * len(n.items)
        if want is not None and want.is_cls() and want.info.generic is not None \
                and want.info.generic.name == "ValueTuple" and len(want.info.targs) == len(n.items):
            wants = list(want.info.targs)
        vals = [self.value(e, w) for e, w in zip(n.items, wants)]
        types = []
        for v, w, e in zip(vals, wants, n.items):
            if w is not None and self.can(v, w) is not None:
                types.append(w)
            elif v.t is NULL or v.t is NEVER:
                self.err("null in a tuple: of what type? Write (string)null, or give the tuple's type", e)
            else:
                types.append(v.t)
        t = self.tuple_of(types, n.names or (getattr(want, "names", None) if None not in wants else None), n)
        c = t.info
        self.cls_type(c)
        tmp = self.temp(t.ctype())
        code = ["%s = new %s" % (tmp, c.cname)]
        for k, (v, ty) in enumerate(zip(vals, types)):
            code.append(self.put("%s->%s" % (tmp, c.fields["Item%d" % (k + 1)].cname), self.conv(v, ty, n)))
        out = Val(self.seq(code, tmp), t, pure=False)
        out.fresh = out.nonnull = True
        return out

    def deconstruct(self, n):
        """(a, b) = (b, a);  var (x, y) = point;  (int q, int r) = Divide(7, 2);"""
        targets = n.target.items
        pre, vals = [], []
        if n.value.kind == "tuple" and len(n.value.items) == len(targets):
            for e in n.value.items:     # all the values first, then the variables: (a, b) = (b, a) swaps
                v = self.value(e)
                if v.const is None:
                    fill, v = self.keep(v)
                    pre.append(fill)
                vals.append(v)
        else:
            v = self.value(n.value)
            parts = self.tuple_parts(v.t, len(targets), n)
            if not (v.pure and v.simple):
                fill, v = self.keep(v)
                pre.append(fill)
            v.nonnull = True
            for part in parts:
                vals.append(self.value(Node("member", n.line, obj=Node("raw", n.line, val=v), name=part, targs=None)))
        for target, v in zip(targets, vals):
            if target.kind == "declexpr":
                if target.name == "_":
                    continue
                t = self.type(target.type) if target.type is not None else v.t
                if t is NULL:
                    self.err("var %s: the value has no type to take" % target.name, target)
                loc = self.hoist(target.name, t, target)
                pre.append(self.put(self.var_place(loc), self.conv(v, t, target, what="the value of %s" % target.name)))
            elif target.kind == "name" and target.name == "_" and self.lookup("_") is None:
                continue
            elif target.kind == "tuple":
                self.err("a tuple inside a tuple of variables is not supported: take it apart in two steps", target)
            else:
                tv = self.target(target)
                val = self.conv(v, tv.t, target, what="the value")
                pre.append(tv.setter(val.code) if tv.setter is not None else self.put(tv.place, val))
        return Val("(%s)" % ", ".join(pre or ["0"]), VOID, pure=False)

    def e_with(self, n):
        """record with { X = 1 }: a copy with some members changed."""
        v = self.value(n.e)
        t = v.t
        if not t.is_cls() or not (t.info.struct or t.info.record):
            self.err("with copies a record or a struct, and this is %s %s" % (self.a(t), t), n)
        tmp = self.temp(t.ctype())
        code = ["%s = (%s)%s->cs_copy()" % (tmp, t.ctype(), self.nn(v).code)]
        tv = Val(tmp, t)
        tv.nonnull = True
        for name, e in n.sets:
            m = self.member_of(t.info, name, tv, n)
            if m is None:
                self.err("%s has no member %s" % (t, name), n)
            val = self.conv(self.value(e, m.t), m.t, e, what="the value for %s" % name)
            code.append(m.setter(val.code) if m.setter is not None else self.put(m.place, val))
        out = Val(self.seq(code, tmp), t, pure=False)
        out.fresh = out.nonnull = True
        return out

    # ---- structs: who changes what ----
    @staticmethod
    def root_of(n):
        """x in x.a.b[i]: the name the chain starts at (None if it starts elsewhere), and whether it is a chain."""
        chained = False
        while n.kind in ("member", "index", "paren"):
            chained = chained or n.kind != "paren"
            n = n.obj if n.kind != "paren" else n.e
        return (n.name if n.kind == "name" else "this" if n.kind == "this" else None), chained

    def param_mutated(self, m, p):
        """Does method m change the struct it was handed as parameter p? (Then it must get a copy.)"""
        cache = m.__dict__.setdefault("cs_mut", {})
        if p.name not in cache:
            body = [getattr(m, "body", None), getattr(m, "expr", None)]
            if body == [None, None]:
                cache[p.name] = False   # (a delegate, a method of the runtime)
            else:
                cache[p.name] = self.changes(body, {p.name}, p.t.info)
        return cache[p.name]

    def changes(self, body, names, cls, own=False):
        """Does the code assign to a member of one of these variables, or call a method on it that does?
        own: the names are the fields of the struct the code is a method of."""
        found = []

        def see(x):
            k = x.kind
            if k in ("assign", "incdec"):
                root, chained = self.root_of(x.target if k == "assign" else x.e)
                if root in names and (chained or own):
                    found.append(x)
                if own and root == "this":
                    found.append(x)
            elif k == "call":
                fn = x.fn
                if fn.kind == "member":
                    root, chained = self.root_of(fn.obj)
                    if (root in names or (own and root == "this" and not chained)) and \
                            (chained or cls is None or self.struct_mutates(cls, fn.name)):
                        found.append(x)
                elif fn.kind == "name" and own and cls is not None and self.struct_mutates(cls, fn.name):
                    found.append(x)
                for mode, a in x.args:
                    if mode != "in" and self.root_of(a)[0] in names:
                        found.append(x)
            elif k in ("lambda", "localfunc"):
                if free_names(x) & names:
                    found.append(x)
        walk(body, see)
        return bool(found)

    def struct_mutates(self, cls, name):
        """Does a method called name of struct cls change the struct?"""
        memo = cls.__dict__.setdefault("cs_mutates", {})
        if name not in memo:
            memo[name] = False          # (while it is being found out: a method that calls itself)
            fields = set(cls.fields) | set(cls.props)
            for m in cls.methods.get(name, []):
                if not m.static and self.changes([m.body, m.expr], fields, cls, own=True):
                    memo[name] = True
        return memo[name]

    # ---- what the compiler writes for a struct and for a record ----
    def type_text(self, tn):
        return tn.name + ("<%s>" % ", ".join(self.type_text(a) for a in tn.args) if tn.args else "") + \
            ("?" if getattr(tn, "nullable", False) else "") + "[]" * tn.rank

    def record_members(self, node):
        """The names of the members a record shows and compares, those of its base records first."""
        names = []
        base = None
        if node.bases:
            b = self.classes.get(node.bases[0].name)
            g = self.generics.get((node.bases[0].name, len(node.bases[0].args)))
            bn = b.node if b is not None else g.node if g is not None else None
            if bn is not None and bn.kind == "class" and bn.is_record:
                base = bn
                names += self.record_members(bn)
        for p in (node.record or []):
            if p.name not in names:
                names.append(p.name)
        for m in node.members:          # (what ToString shows: the public fields and properties, computed ones too)
            if (m.kind == "prop" and m.get is not None or m.kind == "field" and not m.const) and "static" not in m.mods \
                    and "public" in m.mods and getattr(m, "index", None) is None and m.name not in names \
                    and not m.name.startswith("cs_"):
                names.append(m.name)
        return names

    def stream_class(self, node):
        """A stream of the program's own, written for .NET, overrides CanSeek, Length, Position, Seek and
        SetLength. The Stream of the prelude has them as plain members over cs_length and cs_seek (so that
        a stream without a place carries little): the class's own stand in front of them, and the two ask it."""
        names = ("CanSeek", "Length", "Position", "Seek", "SetLength")
        own = [m for m in node.members if m.kind in ("prop", "method") and m.name in names and "override" in m.mods]
        for m in own:
            m.mods = m.mods - {"override"}
        if {"CanSeek", "Length", "Seek"} <= set(m.name for m in own):
            text = "public override int cs_length() => CanSeek ? (int)Length : -1;\n" \
                   "public override int cs_seek(int offset, int origin) => CanSeek ? (int)Seek(offset, (SeekOrigin)origin) : -1;\n"
            p = Parser(tokens(text, self.path), self.path)
            while p.tok()[0] != "eof":
                for m in p.member(node.name, node.namespace):
                    walk(m, lambda x: setattr(x, "line", node.line))
                    node.members.append(m)

    def synthesize(self, c):
        """A struct compares and hashes by its fields; a record also has the properties and the constructor
        of its (int X, int Y), ToString, == and !=. Written as C# and read like the rest of the class."""
        node = c.node
        if node.kind == "class" and not node.iface and node.bases and node.bases[0].name == "Stream" and not c.lib:
            self.stream_class(node)
        if node.kind != "class" or node.iface or not (node.struct or node.is_record):
            return
        if node.struct:
            c.struct = True
        if node.is_record:
            c.positional = [p.name for p in (node.record or [])]
        if getattr(node, "synth", False):
            return
        node.synth = True
        line = node.line
        have = set(m.name for m in node.members if m.kind in ("prop", "field", "method"))
        inherited = []
        base_record = False
        if node.is_record and node.bases:
            b = self.classes.get(node.bases[0].name)
            if b is not None and b.node is not None and b.node.kind == "class" and b.node.is_record:
                inherited = self.record_members(b.node)
                base_record = True
        full = node.name + ("<%s>" % ", ".join(node.tparams) if node.tparams else "")
        text = []
        added = []
        for p in (node.record or []):
            if p.name not in have and p.name not in inherited:
                text.append("public %s %s { get; set; }" % (self.type_text(p.type), p.name))
        mine = []                       # the fields this class compares itself: (name, its type as written)
        for p in (node.record or []):
            if p.name not in inherited:
                mine.append((p.name, p.type))
        for m in node.members:
            if (m.kind == "prop" and m.auto or m.kind == "field" and not m.const) and "static" not in m.mods \
                    and getattr(m, "index", None) is None and m.name not in [x[0] for x in mine]:
                mine.append((m.name, m.type))
        if node.record and not any(m.kind == "ctor" and len(m.params) == len(node.record) for m in node.members):
            stmts = [Node("expr", line, e=Node("assign", line, op="=",
                                               target=Node("member", line, obj=Node("this", line), name=p.name, targs=None),
                                               value=Node("name", line, name=p.name, targs=None)))
                     for p in node.record if p.name not in inherited]
            chain = ("base", node.base_args) if getattr(node, "base_args", None) is not None else None
            added.append(Node("ctor", line, params=node.record, chain=chain, body=Node("block", line, stmts=stmts),
                              mods={"public"}))
        eq, hashes = [], []
        for name, tn in mine:
            t = self.type(tn)
            if t.is_struct():
                eq.append("cs_x.%s.Equals(%s)" % (name, name))
                hashes.append("%s.GetHashCode()" % name)
            elif t.kind in ("prim", "enum") or t is STRING:
                eq.append("cs_x.%s == %s" % (name, name))
                hashes.append("%s.GetHashCode()" % name if t is not STRING else
                              "((object)%s == null ? 0 : %s.GetHashCode())" % (name, name))
            else:
                eq.append("object.Equals(cs_x.%s, %s)" % (name, name))
                hashes.append("((object)%s == null ? 0 : %s.GetHashCode())" % (name, name))
        if "Equals" not in have:
            test = ["cs_o is %s cs_x" % full] + (["base.Equals(cs_o)"] if base_record else []) + eq
            text.append("public override bool Equals(object cs_o) => %s;" % " && ".join(test))
        if "GetHashCode" not in have:
            h = "base.GetHashCode()" if base_record else "0"
            for x in hashes:
                h = "(%s) * 31 + %s" % (h, x)
            text.append("public override int GetHashCode() => %s;" % h)
        if node.is_record:
            if "ToString" not in have:
                names = self.record_members(node)
                shown = " + \", \" + ".join('"%s = " + %s' % (name, name) for name in names)
                text.append('public override string ToString() => "%s {%s }";' % (node.name, "") if not names else
                            'public override string ToString() => "%s { " + %s + " }";' % (node.name, shown))
            if not any(m.kind == "method" and m.name == "op_==" for m in node.members):
                text.append("public static bool operator ==(%s cs_a, %s cs_b) => (object)cs_a == (object)cs_b || "
                            "((object)cs_a != null && cs_a.Equals(cs_b));" % (full, full))
                text.append("public static bool operator !=(%s cs_a, %s cs_b) => !(cs_a == cs_b);" % (full, full))
        if text:
            p = Parser(tokens("\n".join(text) + "\n", self.path), self.path)
            while p.tok()[0] != "eof":
                for m in p.member(node.name, node.namespace):
                    walk(m, lambda x: setattr(x, "line", line))
                    added.append(m)
        node.members += added

    # ---- JSON: the methods of cs_Json<T> (sdk/cs/lib/System.Text.Json.cs) ----
    JSON_NUMBERS = {"byte": "Byte", "sbyte": "SByte", "short": "Int16", "ushort": "UInt16", "int": "Int32", "uint": "UInt32",
                    "long": "Int64", "ulong": "UInt64", "float": "Single", "double": "Double", "decimal": "Decimal"}

    def json_class(self, c):
        """Write(to, value) and Read(from, options) for the type T that this cs_Json<T> is for. .NET asks the
        type itself what is in it; here that is known now, and written out. The types of its parts get names
        of their own in the class, cs_P0, cs_P1 ..."""
        t = c.targs[0]
        parts = []

        def of(part):                   # cs_Json for the type of a part
            c.binds["cs_P%d" % len(parts)] = part
            parts.append(part)
            return "cs_Json<cs_P%d>" % (len(parts) - 1)

        if t is OBJECT:
            write = "if (value == null) to.Raw(\"null\"); "
            for k, name in enumerate(("string", "int", "bool", "double", "long")):
                write += "else if (value is %s v%d) cs_Json<%s>.Write(to, v%d); " % (name, k, name, k)
            write += "else throw new NotSupportedException(\"JsonSerializer: an object of this type inside an object field\");"
            read = "return from;"
        elif t.kind == "prim" and t.name in self.JSON_NUMBERS:
            name = "System." + self.JSON_NUMBERS[t.name]
            write = "to.Number(value);" if t.real and t.name != "decimal" else "to.Raw(value.ToString());"
            read = 'if (!%s.TryParse(cs_JsonIn.Number("%s", from), out T v)) cs_JsonIn.Bad("%s", from); return v;' % (
                t.name, name, name)
        elif t is BOOL:
            write, read = 'to.Raw(value ? "true" : "false");', "return cs_JsonIn.Flag(from);"
        elif t is CHAR:
            write, read = "cs_JsonIn.PutLetter(to, value);", "return cs_JsonIn.Letter(from);"
        elif t is STRING:
            write, read = "to.Text(value);", 'return cs_JsonIn.Text("System.String", from);'
        elif t.kind == "enum":
            write, read = "to.Raw(((int)value).ToString());", "return (T)cs_Json<int>.Read(from, options);"
        elif t.kind == "nullable":
            write = 'if (value == null) to.Raw("null"); else %s.Write(to, value.Value);' % of(t.elem)
            read = "if (cs_JsonIn.IsNull(from)) return null; return cs_Json<cs_P0>.Read(from, options);"
        elif t.kind == "array" and t.elem is BYTE:      # (bytes are text in JSON: base 64)
            write = "to.Raw(value == null ? \"null\" : \"\\\"\" + Convert.ToBase64String(value) + \"\\\"\");"
            read = 'string s = cs_JsonIn.Text("System.Byte[]", from); return s == null ? null : Convert.FromBase64String(s);'
        elif t.kind in ("array", "list"):
            j = of(t.elem)
            write = 'if (value == null) { to.Raw("null"); return; } to.Open(\'[\'); foreach (var x in value) ' \
                    "%s.Write(to, x); to.Close(']');" % j
            read = 'if (cs_JsonIn.IsNull(from)) return null; cs_JsonIn.Want(JsonValueKind.Array, "%s", from); ' \
                   "var all = new List<cs_P0>(); foreach (var e in from.EnumerateArray()) all.Add(%s.Read(e, options)); " \
                   "return all%s;" % (t, j, ".ToArray()" if t.kind == "array" else "")
        elif t.kind == "class":
            write, read = self.json_object(c, t.info, of)
        else:
            self.err("JsonSerializer has no JSON for %s %s: it takes numbers, bool, char, string, enums, arrays, List, "
                     "Dictionary, HashSet, DateTime, classes, structs and records" % (self.a(t), t), c.node)
        text = "public static void Write(cs_JsonOut to, T value) { %s }\npublic static T Read(JsonElement from, " \
               "JsonSerializerOptions options) { %s }\n" % (write, read)
        node = copy.copy(c.node)
        node.members = []
        p = Parser(tokens(text, self.path), self.path)
        while p.tok()[0] != "eof":
            for m in p.member(node.name, node.namespace):
                walk(m, lambda x: setattr(x, "line", node.line))
                node.members.append(m)
        c.node = node

    def json_object(self, c, info, of):
        """The bodies of Write and Read for a class, a struct, a record; and for those of the library that
        have a shape of their own in JSON."""
        name = info.generic.name if info.generic is not None else info.name
        if name == "JsonElement":
            return "if (value == null) to.Raw(\"null\"); else value.cs_Put(to);", "return from;"
        if name in ("JsonNode", "JsonObject", "JsonArray", "JsonValue"):
            as_ = "" if name == "JsonNode" else "?.As%s()" % name[4:]
            return "JsonNode.cs_PutNode(to, value);", "return JsonNode.cs_Of(from)%s;" % as_
        if name == "DateTime" and info.lib:
            return 'to.Text(value.ToString("yyyy-MM-ddTHH:mm:ss"));', "return cs_JsonIn.Date(from);"
        nothing = 'if (value == null) { to.Raw("null"); return; } '
        null = "if (cs_JsonIn.IsNull(from)) return null; "
        want = 'cs_JsonIn.Want(JsonValueKind.%%s, "%s", from); ' % info.full_name()
        if name == "Dictionary" and info.lib:
            k, v = info.targs
            if k is not STRING and k.name not in self.JSON_NUMBERS:
                self.err("JsonSerializer writes a Dictionary whose keys are strings or numbers, not %s" % k, c.node)
            j = of(v)
            c.binds["cs_K"] = k
            return nothing + "to.Open('{'); foreach (var x in value) { to.Name(x.Key%s); %s.Write(to, x.Value); } " \
                "to.Close('}');" % ("" if k is STRING else ".ToString()", j), \
                null + want % "Object" + "var all = new T(); foreach (var p in from.EnumerateObject()) " \
                "all[%s] = %s.Read(p.Value, options); return all;" % ("p.Name" if k is STRING else "%s.Parse(p.Name)" % k, j)
        if name == "HashSet" and info.lib:
            j = of(info.targs[0])
            return nothing + "to.Open('['); foreach (var x in value) %s.Write(to, x); to.Close(']');" % j, \
                null + want % "Array" + "var all = new T(); foreach (var e in from.EnumerateArray()) " \
                "all.Add(%s.Read(e, options)); return all;" % j
        if info.lib and name != "KeyValuePair":
            self.err("JsonSerializer has no JSON for %s: put what you need of it into a class of your own" % info.name, c.node)
        write = "to.Open('{'); " if info.struct else nothing + "to.Open('{'); "
        read = "" if info.struct else null
        read += want % "Object" + "JsonElement e; "
        found, props = [], {}           # (name in C#, how its name in JSON is said, cs_Json for it, can be set, is a field)
        b = info
        while b is not None:            # (those of the class first, then those of what it extends)
            self.resolve_class(b)
            for n in b.node.members:
                if n.kind not in ("prop", "field") or "public" not in n.mods or "static" in n.mods or n.name in props \
                        or getattr(n, "index", None) is not None or getattr(n, "const", False):
                    continue
                if n.kind == "prop" and (n.get is None or n.get.hidden):
                    continue
                attrs = dict((a[:-9] if a.endswith("Attribute") else a, args) for a, args in getattr(n, "attrs", ()))
                props[n.name] = None
                if "JsonIgnore" in attrs:
                    continue
                t = b.fields[n.name].t if n.name in b.fields else b.props[n.name].t
                said = None
                if attrs.get("JsonPropertyName"):
                    said = attrs["JsonPropertyName"][0][1]
                    if said.kind != "str":
                        self.err("[JsonPropertyName(...)] takes a string", n)
                    said = said.value
                props[n.name] = (n.name, said, of(t), n.kind == "field" or (n.set is not None and not n.set.hidden),
                                 n.kind == "field", t)
                found.append(props[n.name])
            b = b.base
        for x, said, j, _, field, _ in found:
            one = "to.%s; %s.Write(to, value.%s); " % (
                'Prop("%s")' % x if said is None else 'Name("%s")' % self.json_escaped(said), j, x)
            write += "if (to.Options.IncludeFields) { %s} " % one if field else one
        write += "to.Close('}');"
        if info.abstract or info.iface:
            return write, 'throw new NotSupportedException("Deserialization of interface or abstract types is not ' \
                          "supported. Type '%s'.\");" % info.full_name()
        ctors = [m for m in info.ctors if m.node is not None and "public" in m.node.mods]
        taken, args = set(), []
        if ctors and not info.struct and not any(not m.params for m in ctors):
            if len(ctors) > 1:
                return write, 'throw new NotSupportedException("Deserialization of types without a parameterless ' \
                              "constructor or a singular parameterized constructor is not supported. Type '%s'.\");" \
                              % info.full_name()
            for k, p in enumerate(ctors[0].params):
                at = [f for f in found if f[0].lower() == p.name.lower()]
                if not at:
                    self.err("JsonSerializer: the parameter %s of %s's constructor has no property of its name"
                             % (p.name, info.name), c.node)
                x, said, j, _, _, t = at[0]
                taken.add(x)
                tn = j[8:-1]
                read += "%s a%d = default(%s); %s if (e != null) a%d = %s.Read(e, options); " % (
                    tn, k, tn, self.json_member(x, said), k, j)
                args.append("a%d" % k)
        read += "var v = new T(%s); " % ", ".join(args)
        for x, said, j, settable, field, _ in found:
            if x not in taken and settable:
                read += "%s if (e != null%s) v.%s = %s.Read(e, options); " % (
                    self.json_member(x, said), " && options.IncludeFields" if field else "", x, j)
        return write, read + "return v;"

    @staticmethod
    def json_escaped(s):
        return s.replace("\\", "\\\\").replace('"', '\\"')

    def json_member(self, name, said):
        if said is None:
            return 'e = cs_JsonIn.Member(from, "%s", options);' % name
        return 'e = cs_JsonIn.Named(from, "%s", options);' % self.json_escaped(said)

    # ---- foreach over an object ----
    def foreach_class(self, n, v, ind):
        """foreach over a collection of the library (cs_next, cs_item) or over anything with
        GetEnumerator(): written out as the loop it stands for, and that compiled."""
        c = v.t.info
        line = n.line
        self.nhidden += 1
        e, i = "cs_e%d" % self.nhidden, "cs_i%d" % self.nhidden
        name = lambda s: Node("name", line, name=s, targs=None)
        num = lambda k: Node("int", line, value=k, suffix="")
        call = lambda obj, m, *args: Node("call", line, fn=Node("member", line, obj=obj, name=m, targs=None),
                                          args=[("in", a) for a in args])
        local = lambda ty, s, init: Node("local", line, type=ty, decls=[(s, init, line)], const=False)
        raw = Node("raw", line, val=v)
        if self.methods_of(c, "cs_item"):
            first = local(None, e, raw)
            init = local(Node("type", line, name="int", args=[], rank=0), i,
                         call(name(e), "cs_next", Node("unary", line, op="-", e=num(1))))
            cond = Node("binary", line, op=">=", a=name(i), b=num(0))
            step = Node("assign", line, op="=", target=name(i), value=call(name(e), "cs_next", name(i)))
            body = Node("block", line, stmts=[local(n.type, n.name, call(name(e), "cs_item", name(i))), n.body])
            loop = Node("for", line, init=[init], cond=cond, step=[step], body=body)
        elif self.methods_of(c, "GetEnumerator"):
            first = local(None, e, call(raw, "GetEnumerator"))
            item = Node("member", line, obj=name(e), name="Current", targs=None)
            loop = Node("while", line, cond=call(name(e), "MoveNext"),
                        body=Node("block", line, stmts=[local(n.type, n.name, item), n.body]))
        else:
            self.err("foreach goes through an array, a List, a string, a collection or anything with GetEnumerator(), "
                     "not %s %s" % (self.a(v.t), v.t), n)
        return self.s_block(Node("block", line, stmts=[first, loop]), ind)

    # ---- patterns ----
    def subject(self, v, once=False):
        """v where a pattern can look at it more than once: (C++ to do first, or None; the Val)."""
        if once or (v.pure and v.simple):
            return None, v
        fill, kept = self.keep(v)
        return fill, kept

    def looks_once(self, p):
        if p.kind == "pnot":
            return self.looks_once(p.p)
        return p.kind in ONCE or (p.kind == "ptype" and not p.props)

    def e_ispat(self, n):
        v = self.value(n.e)
        fill, sv = self.subject(v, self.looks_once(n.p))
        test = self.pattern_test(n.p, sv, n)
        if fill is not None:
            return Val("(%s, %s)" % (fill, test.code), BOOL, pure=False)
        return test

    def truth(self, yes):
        return Val("1" if yes else "0", BOOL, const=bool(yes))

    def both(self, op, a, b, node):
        """a && b, a || b of two tests."""
        if a.const is not None and b.const is None:     # (a constant in front decides or drops out)
            if (op == "&&") == bool(a.const):
                return b
            return a
        return self.binop(op, a, b, node)

    def pattern_test(self, p, sv, node):
        """The test that the value sv fits pattern p: a Val of type bool."""
        k = p.kind
        t = sv.t
        if k == "pany":
            return self.truth(True)
        if k == "pvar":
            loc = self.hoist(p.name, t, p)
            return Val("(%s, 1)" % self.put(self.var_place(loc), sv), BOOL, pure=False)
        if k == "pnot":
            inner = self.pattern_test(p.p, sv, node)
            if inner.const is not None:
                return self.truth(not inner.const)
            return Val("(!%s)" % inner.code, BOOL, pure=inner.pure, simple=inner.simple)
        if k in ("pand", "por"):
            a = self.pattern_test(p.a, sv, node)
            b = self.pattern_test(p.b, sv, node)
            return self.both("&&" if k == "pand" else "||", a, b, p)
        if k == "prel":
            c = self.value(p.e, t)
            if c.const is None:
                self.err("a pattern compares with a constant", p)
            if t.kind in ("object", "iface"):           # o is > 5: an int in a box, and more than 5
                held = self.runtime_test(Node("ptype", p.line, type=None, name=None, props=[1], toks=None), sv, c.t, node)
                return self.both("&&", held[0], self.binop(p.op, held[1], c, p), p)
            if not (t.is_num() or t.kind == "enum" or t.kind == "nullable"):
                self.err("%s in a pattern compares numbers, and this is %s %s" % (p.op, self.a(t), t), p)
            return self.binop(p.op, sv, c, p)
        if k == "pconst":
            c = self.value(p.e, t)
            if c.t is NULL:
                if not t.is_ref():
                    self.err("%s %s is never null" % (self.a(t), t), p)
                return Val("((char *)%s == 0)" % sv.code, BOOL, pure=sv.pure, simple=sv.simple)
            if c.const is None:
                self.err("a pattern compares with a constant (or names a type)", p)
            if t.kind == "nullable":
                return self.lifted("==", sv, c, p)
            if t.kind in ("object", "iface"):           # o is 5, o is "text": what the box holds
                held = self.runtime_test(Node("ptype", p.line, type=None, name=None, props=[1], toks=None), sv, c.t, node)
                return self.both("&&", held[0], self.equal("==", held[1], c, p), p)
            if self.can(c, t) is not None:
                c = self.conv(c, t, p)
            return self.equal("==", sv, c, p)
        return self.type_test(p, sv, node)

    def type_test(self, p, sv, node):
        """Type, Type name, Type { Prop: pattern }, { Prop: pattern } name"""
        t = sv.t
        ty = t
        if p.type is not None:
            try:
                ty = self.type(p.type)
            except CsError:
                if p.toks is None or p.name is not None or p.props is not None:
                    raise
                # no type of that name: a constant then (Color.Red, Limits.Max)
                e = Parser(list(p.toks), self.path).binary(7)
                return self.pattern_test(Node("pconst", p.line, e=e), sv, node)
        narrowed = sv
        if t.kind == "nullable" and (ty is t.elem or p.type is None):   # x is int n, x is { } n: it is there
            test = Val("((char *)%s != 0)" % sv.code, BOOL, pure=sv.pure, simple=sv.simple)
            narrowed = self.value_of(sv, checked=False)
            if p.name is not None:
                loc = self.hoist(p.name, t.elem, p)
                test = self.both("&&", test, Val("(%s, 1)" % self.put(self.var_place(loc), narrowed), BOOL, pure=False), p)
        elif ty is t or (p.type is None) or (self.can(sv, ty) is not None and ty.kind != "nullable" and ty is not OBJECT) \
                or (ty is OBJECT and t.is_ref()):
            # it is one already: all that is asked is that it is there
            test = Val("((char *)%s != 0)" % sv.code, BOOL, pure=sv.pure, simple=sv.simple) \
                if t.is_ref() and not getattr(sv, "nonnull", False) else self.truth(True)
            if ty is not t:
                narrowed = self.conv(sv, ty, p)
            if p.name is not None:
                loc = self.hoist(p.name, ty, p)
                test = self.both("&&", test, Val("(%s, 1)" % self.put(self.var_place(loc), narrowed), BOOL, pure=False), p)
        else:
            test, narrowed = self.runtime_test(p, sv, ty, node)
        for name, sub in (p.props or ()):
            held = Val(narrowed.code, narrowed.t, pure=narrowed.pure, simple=narrowed.simple)
            held.nonnull = True
            mv = self.value(Node("member", p.line, obj=Node("raw", p.line, val=held), name=name, targs=None))
            fill, kept = self.subject(mv, self.looks_once(sub))
            inner = self.pattern_test(sub, kept, node)
            if fill is not None:
                inner = Val("(%s, %s)" % (fill, inner.code), BOOL, pure=False)
            test = self.both("&&", test, inner, p)
        return test

    def runtime_test(self, p, sv, ty, node):
        """Is the object sv of type ty? -> (the test, sv as a ty where the test holds)."""
        t = sv.t
        if t.kind in ("object", "iface") and (ty.kind in ("prim", "enum", "array", "nullable") or ty is STRING):
            # what a box holds: is it a box of that type?
            inner = ty.elem if ty.kind == "nullable" else ty
            bt = self.box_type(inner)
            self.need_isa()
            tmp = self.temp(bt.ctype())
            code = "((%s = (%s)%s((Object *)%s, %d)) != 0)" % (tmp, bt.ctype(), self.rt("cs_as"), sv.code, bt.info.id)
            held = self.at("%s->%s" % (tmp, bt.info.fields["v"].cname), inner, lval=False)
            if p.name is not None:
                loc = self.hoist(p.name, inner, p)
                code = "(%s && (%s, 1))" % (code, self.put(self.var_place(loc), held))
                held = self.at(self.var_place(loc), inner, lval=False)
            return Val(code, BOOL, pure=False), held
        if not ty.is_cls() or t.kind not in ("class", "object", "iface"):
            self.err("%s %s can never be %s %s" % (self.a(t), t, self.a(ty), ty), p)
        if t.kind == "class" and ty.kind == "class" and not ty.info.derives(t.info):
            self.err("%s %s can never be %s %s" % (self.a(t), t, self.a(ty), ty), p)
        self.need_isa()
        if p.name is None and not p.props:
            return Val("%s((Object *)%s, %d)" % (self.rt("cs_is"), sv.code, ty.info.id), BOOL,
                       pure=sv.pure, simple=False), sv
        if p.name is not None:
            place = self.var_place(self.hoist(p.name, ty, p))
        else:
            place = self.temp(ty.ctype())
        code = "((%s = (%s)%s((Object *)%s, %d)) != 0)" % (place, ty.ctype(), self.rt("cs_as"), sv.code, ty.info.id)
        narrowed = Val(place, ty)
        narrowed.nonnull = True
        return Val(code, BOOL, pure=False), narrowed

    # ---- switch as an expression ----
    def e_switchx(self, n, want=None):
        v = self.value(n.e)
        fill, sv = self.subject(v)
        arms = []
        for pat, when, e, line in n.arms:
            self.scopes.append({})
            test = self.pattern_test(pat, sv, n)
            if when is not None:
                c = self.value(when)
                if c.t is not BOOL:
                    self.err("when needs a bool, and this is %s %s" % (self.a(c.t), c.t), when)
                test = self.both("&&", test, c, when)
            arms.append((test, self.value(e, want), e))
            self.scopes.pop()
        t = None
        for test, val, e in arms:       # the type: the one all arms can become
            if val.t is NEVER or val.t is NULL:
                continue
            if t is None or (self.can(val, t) is None and self.can(Val("", t), val.t) is not None):
                t = val.t
        if t is None:
            t = want if want is not None else (OBJECT if any(val.t is NULL for _, val, _ in arms) else None)
        if t is None:
            self.err("the arms of this switch give no value", n)
        if want is not None and any(val.t is not NEVER and self.can(val, t) is None for _, val, _ in arms):
            t = want
        ct = t.vtype()
        self.rt("cs_noarm")
        code = "(cs_noarm(), (%s)0)" % ct
        closed = False
        for test, val, e in reversed(arms):
            val = self.conv(val, t, e, what="the value of this arm")
            if test.const is not None and test.const:
                code, closed = "(%s)%s" % (ct, val.code), True
            elif test.const is not None:
                continue
            else:
                code = "(%s ? (%s)%s : %s)" % (test.code, ct, val.code, code)
        if fill is not None:
            code = "(%s, %s)" % (fill, code)
        return Val(code, t, pure=False)

    # ---- switch with patterns, or on something C++ cannot switch on ----
    def switch_general(self, n, v, ind):
        """Which section? Found by tests, one after the other; then an ordinary switch on its number."""
        fill, sv = self.subject(v)
        in2 = ind + "    "
        tests, scopes, default = [], [], None
        for k, (labels, stmts, line) in enumerate(n.sections):
            self.scopes.append({})
            for lab in labels:
                if lab is None:
                    default = k
                    continue
                if lab.kind == "pattern":
                    test = self.pattern_test(lab.p, sv, n)
                    if lab.when is not None:
                        c = self.value(lab.when)
                        if c.t is not BOOL:
                            self.err("when needs a bool, and this is %s %s" % (self.a(c.t), c.t), lab.when)
                        test = self.both("&&", test, c, lab.when)
                else:
                    test = self.pattern_test(Node("pconst", lab.line, e=lab), sv, n)
                if test.const is not None and not test.const:
                    continue
                tests.append("%s ? %d" % (test.code, k + 1))
            scopes.append(self.scopes.pop())
        head = " : ".join(tests + ["0"])
        if fill is not None:
            head = "%s, %s" % (fill, head)
        out = self.take_pre(ind)
        out.append("%sswitch (%s) {" % (ind, head))
        for k, (labels, stmts, line) in enumerate(n.sections):
            if default == k:
                out.append("%sdefault:" % ind)
            out.append("%scase %d: {" % (ind, k + 1))
            self.brk_depth += 1
            self.scopes.append(scopes[k])
            out += self.block_lines(stmts, in2)
            self.scopes.pop()
            self.brk_depth -= 1
            out.append(ind + "}")
        return out + [ind + "}"]
