"""lcs, the C# compiler for LinCPC: declarations, statements, and the C++ file.

Gen takes the tree of a C# source (parse.py) and writes C++ for tools/lcc.py:

    a class             a C++ class that extends Object (csrt.cpp), or its base
    an instance method  a member function; virtual, override and abstract as in C++
    a static method     a function Class__Name; a static field: a variable Class__name
    a constructor       a member function cs_ctor_Class that returns this:
                        new C(a) is (new C)->cs_ctor_C(a). The memory of an
                        object is all zeroes before, as C# promises.
    statements at the   the method Main of a class Program
    top of the file

and for the collector, per class, cs_scan(), which marks the fields that
are references, and cs_statics() for the static ones.
"""
import os, re

from .lex import CsError
from .parse import Node
from .types import (T, Val, Field, Method, Param, Prop, ClassInfo, EnumInfo, BOOL, BYTE, CHAR, SHORT, USHORT, INT,
                    UINT, STRING, OBJECT, VOID, NULL, SB, PRIMS, NOT_YET, array_of, list_of)
from .expr import Exprs
from .lib import Lib

# names a C# program may use that mean something else in the C++ it becomes
RESERVED = set("""auto register signed unsigned union typedef template typename friend inline delete asm mutable
export wchar_t NULL EOF errno cout cin endl main Object near far""".split())
TAKEN_TYPES = ("Object", "Console", "Math", "Environment", "GC", "List", "StringBuilder", "String", "Exception")


class Local:
    def __init__(self, name, t, cname, const=None):
        self.name, self.t, self.cname, self.const = name, t, cname, const


class Gen(Exprs, Lib):
    def __init__(self, unit, path, reserve=512, stress=False):
        self.unit, self.path, self.reserve, self.stress = unit, path, reserve, stress
        self.classes, self.enums = {}, {}
        self.lits, self.lit_lines = {}, []
        self.used = set()
        self.cls = self.fn = None
        self.scopes, self.pre = [], []
        self.temps, self.free, self.ntemp, self.nhidden = {}, {}, 0, 0
        self.assigned = set()
        self.uses_isa = False
        self.bodies = []

    # ---- small things ----
    def err(self, msg, node=None):
        raise CsError(msg, getattr(node, "line", 0) if node is not None else 0, self.path)

    def rt(self, name):
        self.used.add(name)
        return name

    def need_isa(self):
        self.uses_isa = True

    def lit(self, text):
        """A string constant: the C++ for a reference to it."""
        if text not in self.lits:
            name = "cs_L%d" % (len(self.lits) + 1)
            self.lits[text] = name
            n = len(text)
            body = "\\%03o\\%03o" % (n & 255, n >> 8)
            for ch in text:
                c = ord(ch)
                body += ch if 32 <= c < 127 and ch not in '"\\?' else "\\%03o" % c
            self.lit_lines.append('const char %s[] = "%s";' % (name, body))
        return "((char *)%s + 2)" % self.lits[text]

    def temp(self, ctype):
        """A variable of the function for a value that has to wait; free again at the next statement."""
        if self.free.get(ctype):
            return self.free[ctype].pop()
        self.ntemp += 1
        name = "cs_t%d" % self.ntemp
        self.temps.setdefault(ctype, []).append(name)
        return name

    def cpp(self, name):
        return name + "_" if name in RESERVED or name.startswith("cs_") else name

    def cls_type(self, c):
        if getattr(c, "t", None) is None:
            c.t = T("class", c.name, info=c)
        return c.t

    def type(self, tn):
        name = tn.name
        if name in NOT_YET:
            self.err(NOT_YET[name], tn)
        if name == "List":
            if len(tn.args) != 1:
                self.err("List<T> takes one type", tn)
            t = list_of(self.type(tn.args[0]))
        elif tn.args:
            self.err("%s<...> is not there (or not yet): List<T> is" % name, tn)
        elif name in self.classes:
            t = self.cls_type(self.classes[name])
        elif name in self.enums:
            t = self.enums[name].t
        elif name in PRIMS:
            t = PRIMS[name]
        elif name == "var":
            self.err("var needs a value to take its type from", tn)
        else:
            self.err("there is no type %s (or not yet)" % name, tn)
        if tn.rank and t is VOID:
            self.err("an array of void", tn)
        for _ in range(tn.rank):
            t = array_of(t)
        return t

    # ---- variables of a method ----
    def lookup(self, name):
        for scope in reversed(self.scopes):
            if name in scope:
                return scope[name]
        return None

    def declare(self, name, t, node, const=None):
        if self.lookup(name) is not None:
            self.err("%s is declared already" % name, node)
        cname = self.cpp(name)
        if name in self.classes or name in self.enums:
            cname = name + "_"
        loc = Local(name, t, cname, const)
        self.scopes[-1][name] = loc
        return loc

    def hoist(self, name, t, node):
        """A variable declared inside an expression (out int n, is Class c): declared in front of the statement."""
        old = self.scopes[-1].get(name)
        if old is not None and old.t is t and old.const is None:
            return old
        loc = self.declare(name, t, node)
        self.pre.append("%s %s;" % (t.ctype(), loc.cname))
        return loc

    # ---- what the file declares ----
    def declare_types(self):
        for node in self.unit.types:
            name = node.name
            if name in self.classes or name in self.enums:
                self.err("%s is declared twice" % name, node)
            if name in TAKEN_TYPES or name in PRIMS:
                self.err("%s is the name of something the system has: call the class something else" % name, node)
            if node.kind == "enum":
                self.enums[name] = EnumInfo(name, node, node.namespace)
            else:
                self.classes[name] = ClassInfo(name, node, node.namespace)
        if self.unit.stmts:
            if "Program" in self.classes:
                self.err("statements outside a class are the Main of a class Program: there cannot be a second Program",
                         self.classes["Program"].node)
            self.classes["Program"] = ClassInfo("Program", None)
        for i, c in enumerate(self.classes.values()):
            c.id = i + 1
            c.cname = self.cpp(c.name)

    def resolve(self):
        for e in self.enums.values():
            self.cls, self.fn, self.scopes = None, Method("enum", None, [], VOID, static=True), [{}]
            next_value = 0
            for name, expr, line in e.node.members:
                if name in e.members:
                    self.err("%s.%s is declared twice" % (e.name, name), e.node)
                if expr is not None:
                    v = self.value(expr)
                    if v.const is None or isinstance(v.const, (str, bool)):
                        self.err("the value of %s.%s must be a constant number" % (e.name, name), expr)
                    next_value = int(v.const)
                if not -32768 <= next_value <= 32767:
                    self.err("%s.%s = %d: an enum has 16 bits here" % (e.name, name, next_value), e.node)
                e.members[name] = next_value
                self.scopes[0][name] = Local(name, INT, name, const=next_value)
                next_value += 1
        for c in self.classes.values():
            if c.node is not None and c.node.base is not None:
                t = self.type(c.node.base)
                if t.kind != "class":
                    if t is OBJECT:
                        continue
                    self.err("%s cannot extend %s: that is no class" % (c.name, t), c.node)
                c.base = t.info
        order = []
        for c in self.classes.values():
            seen = []
            for b in c.chain():
                if b in seen:
                    self.err("%s extends itself" % c.name, c.node)
                seen.append(b)
            for b in reversed(seen):
                if b not in order:
                    order.append(b)
        self.order = order
        for c in order:
            self.members(c)
        for c in order:
            for f in c.fields.values():
                if f.is_const:
                    self.const_value(f)

    def const_value(self, f):
        if f.const is None:
            if getattr(f, "busy", False):
                self.err("the constant %s is defined by itself" % f.name, f.init)
            f.busy = True
            saved = self.cls, self.fn, self.scopes
            self.cls, self.fn, self.scopes = f.cls, Method("const", f.cls, [], VOID, static=True), [{}]
            v = self.conv(self.value(f.init, f.t), f.t, f.init, what="the value of %s" % f.name)
            self.cls, self.fn, self.scopes = saved
            if v.const is None:
                self.err("the value of the constant %s must be known when the program is compiled" % f.name, f.init)
            f.const = v.const
        return f.const

    def members(self, c):
        if c.node is None:              # the statements at the top of the file
            m = Method("Main", c, [Param("args", array_of(STRING))], VOID, static=True)
            m.body = Node("block", 1, stmts=self.unit.stmts)
            m.cname = "Program__Main"
            m.line = 1
            m.toplevel = True
            c.methods["Main"] = [m]
            c.static = True
            return
        mods = c.node.mods
        c.abstract, c.static = "abstract" in mods, "static" in mods
        inits = False
        for n in c.node.members:
            static = "static" in n.mods or c.static
            virtual = bool(n.mods & {"virtual", "override", "abstract"})
            if n.kind in ("field", "prop", "method") and (n.name in c.fields or n.name in c.props or
                                                          (n.kind != "method" and n.name in c.methods)):
                self.err("%s.%s is declared twice" % (c.name, n.name), n)
            if n.kind == "field" or (n.kind == "prop" and n.auto and not virtual):
                t = self.type(n.type)
                if t is VOID:
                    self.err("a field of type void", n)
                f = Field(n.name, t, c, static, init=n.init, line=n.line)
                f.is_const = n.kind == "field" and n.const
                if f.is_const and not (t.kind in ("prim", "enum") or t is STRING):
                    self.err("a constant is a number, a character, a bool or a string", n)
                f.cname = "%s__%s" % (c.cname, n.name) if static else self.cpp(n.name)
                c.fields[n.name] = f
                inits = inits or (n.init is not None and not static)
            elif n.kind == "prop":
                t = self.type(n.type)
                p = Prop(n.name, t, c, static)
                backing = None
                if n.auto:              # virtual and automatic: a field behind two methods
                    backing = Field("cs_" + n.name, t, c, static, init=n.init, line=n.line)
                    backing.cname = "cs_f_" + n.name
                    c.fields[backing.name] = backing
                    inits = inits or n.init is not None
                elif n.init is not None:
                    self.err("only a property with { get; set; } can have a value at its declaration", n)
                for which, acc in (("get", n.get), ("set", n.set)):
                    if acc is None:
                        continue
                    params = [] if which == "get" else [Param("value", t)]
                    m = Method("%s_%s" % (which, n.name), c, params, t if which == "get" else VOID, static, virtual,
                               "abstract" in n.mods, "override" in n.mods, node=acc, kind=which)
                    m.body, m.expr, m.backing = acc.body, acc.expr, backing
                    m.line = acc.line
                    c.methods.setdefault(m.name, []).append(m)
                    setattr(p, which, m)
                c.props[n.name] = p
            elif n.kind == "method":
                params = [Param(p.name, self.type(p.type), p.mode) for p in n.params]
                for p in params:
                    if p.t is VOID:
                        self.err("a parameter of type void", n)
                m = Method(n.name, c, params, self.type(n.type), static, virtual, "abstract" in n.mods,
                           "override" in n.mods, node=n)
                m.body, m.expr = n.body, n.expr
                if m.abstract and not c.abstract:
                    self.err("%s is abstract, so the class %s must be abstract too" % (n.name, c.name), n)
                if m.body is None and m.expr is None and not m.abstract:
                    self.err("%s needs a body" % n.name, n)
                if any(o.sig() == m.sig() for o in c.methods.get(n.name, [])):
                    self.err("%s.%s is declared twice with the same parameters" % (c.name, n.name), n)
                c.methods.setdefault(n.name, []).append(m)
            elif n.kind == "ctor":
                if "static" in n.mods:
                    self.err("static constructors are not supported: give the static fields their values where they are declared", n)
                params = [Param(p.name, self.type(p.type), p.mode) for p in n.params]
                m = Method(c.name, c, params, self.cls_type(c), node=n, kind="ctor")
                m.body, m.chain = n.body, n.chain
                m.cname = "cs_ctor_%s%s" % (c.cname, "_%d" % (len(c.ctors) + 1) if c.ctors else "")
                c.ctors.append(m)
        for name, group in c.methods.items():
            for m in group:
                self.name_method(c, m)
        c.trivial = not c.ctors and not inits and (c.base is None or (c.base.trivial and not c.base.ctors))
        c.implicit = None
        if not c.ctors and not c.trivial:
            m = Method(c.name, c, [], self.cls_type(c), kind="ctor")
            m.body = Node("block", c.node.line, stmts=[])
            m.cname = "cs_ctor_%s" % c.cname
            m.line = c.node.line
            c.implicit = m

    def default_ctor(self, c):
        return c.implicit.cname

    def name_method(self, c, m):
        """What the method is called in C++; an override takes the name of what it overrides."""
        name = m.name
        base_group = c.base.method_group(name) if c.base is not None else []
        if name == "ToString" and not m.params and not m.static and (m.override or not base_group):
            if not m.override:
                self.err("ToString() needs override in front: every class has one already", m.node)
            if m.ret is not STRING:
                self.err("ToString() gives a string", m.node)
            m.cname, m.virtual = "ToString", True
            c.has_tostring = True
            return
        if name in ("Equals", "GetHashCode") and m.override:
            self.err("override %s is not supported" % name, m.node)
        if m.override:
            old = next((o for o in base_group if o.sig() == m.sig() and o.virtual and not o.static), None)
            if old is None:
                self.err("%s.%s overrides nothing: no base class has a virtual %s with these parameters"
                         % (c.name, name.replace("get_", "").replace("set_", ""), name), m.node)
            if old.ret is not m.ret:
                self.err("%s.%s gives %s %s, and what it overrides gives %s %s"
                         % (c.name, name, self.a(m.ret), m.ret, self.a(old.ret), old.ret), m.node)
            m.cname, m.virtual = old.cname, True
            return
        before = len([o for o in base_group if o.static == m.static]) + \
            len([o for o in c.methods[name] if o.cname is not None and o.static == m.static])
        stem = "%s__%s" % (c.cname, name) if m.static else self.cpp(name)       # (Class_name is what the C++ compiler
                                                                                # calls a member function in assembler)
        m.cname = stem if not before else "%s_%d" % (stem, before + 1)

    # ---- statements ----
    def block_lines(self, stmts, ind):
        self.scopes.append({})
        out = []
        for s in stmts:
            out += self.stmt(s, ind)
        self.scopes.pop()
        return out

    def stmt(self, n, ind):
        self.free = dict((k, list(v)) for k, v in self.temps.items())
        self.pre = []
        self.assigned = set()           # the variables of the method this statement assigns to
        return getattr(self, "s_" + n.kind)(n, ind)

    def take_pre(self, ind):
        out = [ind + line for line in self.pre]
        self.pre = []
        return out

    def body_of(self, n, ind):
        """The statement n as the body of an if or a loop: its lines, one level in."""
        if n.kind == "block":
            return self.block_lines(n.stmts, ind + "    ")
        self.scopes.append({})
        out = self.stmt(n, ind + "    ")
        self.scopes.pop()
        return out

    def cond(self, e, what):
        v = self.value(e)
        if v.t is not BOOL:
            self.err("the condition of %s must be a bool, and this is %s %s" % (what, self.a(v.t), v.t), e)
        return v.code

    def s_block(self, n, ind):
        return [ind + "{"] + self.block_lines(n.stmts, ind + "    ") + [ind + "}"]

    def s_empty(self, n, ind):
        return []

    def s_expr(self, n, ind):
        e = n.e
        while e.kind == "paren":
            e = e.e
        if e.kind not in ("call", "assign", "incdec", "newobj"):
            self.err("only a call, an assignment, ++ and -- and new can stand as a statement", n)
        v = self.expr(e)
        if v.typeinfo is not None:
            self.err("%s is a type, not a statement" % self.type_name(v), n)
        return self.take_pre(ind) + [ind + v.code + ";"]

    def s_local(self, n, ind):
        out = []
        declared = self.type(n.type) if n.type is not None else None
        if declared is VOID:
            self.err("a variable of type void", n)
        for name, init, line in n.decls:
            if init is None:
                if declared is None:
                    self.err("var %s needs a value to take its type from" % name, n)
                if n.const:
                    self.err("the constant %s needs a value" % name, n)
                loc = self.declare(name, declared, n)
                out.append("%s%s %s;" % (ind, declared.ctype(), loc.cname))
                continue
            v = self.value(init, declared)
            t = declared
            if t is None:
                if v.t is NULL or v.t is VOID:
                    self.err("var %s: the value has no type to take" % name, n)
                t = v.t
            v = self.conv(v, t, init, what="the value of %s" % name)
            if n.const:
                if v.const is None:
                    self.err("the value of the constant %s must be known when the program is compiled" % name, init)
                self.declare(name, t, n, const=v.const)
                continue
            out += self.take_pre(ind)
            loc = self.declare(name, t, n)
            out.append("%s%s %s = %s;" % (ind, t.ctype(), loc.cname, v.code))
        return out

    def s_if(self, n, ind):
        c = self.cond(n.cond, "if")
        out = self.take_pre(ind) + ["%sif (%s) {" % (ind, c)] + self.body_of(n.then, ind)
        if n.other is not None:
            out += [ind + "} else {"] + self.body_of(n.other, ind)
        return out + [ind + "}"]

    def s_while(self, n, ind):
        c = self.cond(n.cond, "while")
        return self.take_pre(ind) + ["%swhile (%s) {" % (ind, c)] + self.body_of(n.body, ind) + [ind + "}"]

    def s_do(self, n, ind):
        self.scopes.append({})
        body = self.body_of(n.body, ind)
        self.scopes.pop()
        self.free = dict((k, list(v)) for k, v in self.temps.items())
        c = self.cond(n.cond, "do ... while")
        return self.take_pre(ind) + [ind + "do {"] + body + ["%s} while (%s);" % (ind, c)]

    def s_for(self, n, ind):
        self.scopes.append({})
        in2 = ind + "    "
        out = [ind + "{"]
        for s in n.init:
            out += self.stmt(s, in2)
        self.free = dict((k, list(v)) for k, v in self.temps.items())
        c = self.cond(n.cond, "for") if n.cond is not None else ""
        steps = []
        for e in n.step:
            v = self.expr(e)
            steps.append(v.code)
        out += self.take_pre(in2)
        out.append("%sfor (; %s; %s) {" % (in2, c, ", ".join(steps)))
        out += self.body_of(n.body, in2)
        out += [in2 + "}", ind + "}"]
        self.scopes.pop()
        return out

    def s_foreach(self, n, ind):
        v = self.value(n.e)
        t = v.t
        if t.kind == "array":
            elem = t.elem
        elif t.kind == "list":
            elem = t.elem
            self.rt("cs_List")
        elif t is STRING:
            elem = CHAR
        else:
            self.err("foreach goes through an array, a List or a string, not %s %s" % (self.a(t), t), n)
        self.nhidden += 1
        k = self.nhidden
        in2, in3 = ind + "    ", ind + "        "
        vt = self.type(n.type) if n.type is not None else elem
        out = self.take_pre(ind) + [ind + "{", "%s%s cs_a%d = %s;" % (in2, t.ctype(), k, v.code), "%sunsigned cs_i%d;" % (in2, k)]
        if t.kind == "list":
            limit = "cs_a%d->count" % k
            item = "(*(%s *)(cs_a%d->items + (cs_i%d << %d)))" % (elem.ctype(), k, k, elem.shift())
        else:
            out.append("%sunsigned cs_n%d = cs_a%d ? ((unsigned *)cs_a%d)[-1] : 0;" % (in2, k, k, k))
            limit = "cs_n%d" % k
            item = "cs_a%d[cs_i%d]" % (k, k)
        self.scopes.append({})
        loc = self.declare(n.name, vt, n)
        iv = self.conv(Val(item, elem), vt, n, explicit=True, what="the element")
        out.append("%sfor (cs_i%d = 0; cs_i%d < %s; cs_i%d++) {" % (in2, k, k, limit, k))
        out.append("%s%s %s = %s;" % (in3, vt.ctype(), loc.cname, iv.code))
        out += self.body_of(n.body, in2)
        self.scopes.pop()
        return out + [in2 + "}", ind + "}"]

    def s_switch(self, n, ind):
        v = self.value(n.e)
        t = v.t
        in2 = ind + "    "
        out = []
        if t is STRING:                 # which section? found by comparing, then an ordinary switch on its number
            tmp = self.temp("char *")
            tests = []
            for k, (labels, stmts, line) in enumerate(n.sections):
                for lab in labels:
                    if lab is None:
                        continue
                    lv = self.value(lab)
                    if lv.t is NULL:
                        tests.append("%s == 0 ? %d" % (tmp, k + 1))
                        continue
                    if lv.t is not STRING or lv.const is None:
                        self.err("a case of this switch must be a constant string", lab)
                    tests.append("%s(%s, %s) ? %d" % (self.rt("cs_streq"), tmp, lv.code, k + 1))
            head = "(%s = %s, %s)" % (tmp, v.code, " : ".join(tests + ["0"]))
            cases = [["default" if lab is None else "case %d" % (k + 1) for lab in labels if lab is None] or
                     ["case %d" % (k + 1)] for k, (labels, stmts, line) in enumerate(n.sections)]
            for k, (labels, stmts, line) in enumerate(n.sections):
                if any(lab is None for lab in labels) and any(lab is not None for lab in labels):
                    cases[k] = ["case %d" % (k + 1), "default"]
        else:
            if not t.is_int_like() and t is not BOOL:
                self.err("switch works on numbers, characters, enums and strings, not on %s %s" % (self.a(t), t), n)
            head = v.code
            cases, seen = [], set()
            for labels, stmts, line in n.sections:
                names = []
                for lab in labels:
                    if lab is None:
                        names.append("default")
                        continue
                    lv = self.conv(self.value(lab, t), t, lab, what="the case")
                    if lv.const is None:
                        self.err("a case must be a constant", lab)
                    if lv.const in seen:
                        self.err("this case is there twice", lab)
                    seen.add(lv.const)
                    names.append("case %s" % self.number(lv.const, t))
                cases.append(names)
        out += self.take_pre(ind)
        out.append("%sswitch (%s) {" % (ind, head))
        for names, (labels, stmts, line) in zip(cases, n.sections):
            for name in names[:-1]:
                out.append("%s%s:" % (ind, name))
            out.append("%s%s: {" % (ind, names[-1]))
            out += self.block_lines(stmts, in2)
            out.append(ind + "}")
        return out + [ind + "}"]

    def s_break(self, n, ind):
        return [ind + "break;"]

    def s_continue(self, n, ind):
        return [ind + "continue;"]

    def s_return(self, n, ind):
        fn = self.fn
        if fn.kind == "ctor":
            if n.e is not None:
                self.err("a constructor returns nothing", n)
            return [ind + "return this;"]
        if n.e is None:
            if fn.ret is not VOID:
                self.err("%s must return %s %s" % (fn.name, self.a(fn.ret), fn.ret), n)
            return [ind + "return;"]
        if fn.ret is VOID:
            if getattr(fn, "toplevel", False):
                self.err("return with a value at the top of the file is not supported: use Environment.Exit", n)
            self.err("%s returns nothing" % fn.name, n)
        v = self.conv(self.value(n.e, fn.ret), fn.ret, n, what="what is returned")
        return self.take_pre(ind) + ["%sreturn %s;" % (ind, v.code)]

    def s_throw(self, n, ind):
        e = n.e
        if e is None:
            self.err("throw; without an exception is for catch, which is not supported yet", n)
        if e.kind != "newobj" or not e.type.name.endswith("Exception") or e.type.args or e.type.rank:
            self.err("throw takes new SomethingException(\"text\") here: nothing catches exceptions yet", n)
        vals = self.ins(e.args, n, (0, 1), "new " + e.type.name)
        msg = self.conv(vals[0], STRING, n, what="the message").code if vals else "0"
        default = {"Exception": "Exception of type 'System.Exception' was thrown.",
                   "InvalidOperationException": "Operation is not valid due to the current state of the object.",
                   "ArgumentException": "Value does not fall within the expected range.",
                   "NotImplementedException": "The method or operation is not implemented.",
                   "NotSupportedException": "Specified method is not supported.",
                   "ArgumentNullException": "Value cannot be null.",
                   "ArgumentOutOfRangeException": "Specified argument was out of the range of valid values.",
                   "IndexOutOfRangeException": "Index was outside the bounds of the array.",
                   "FormatException": "One of the identified items was in an invalid format."}
        if e.type.name not in default:
            self.err("%s is not an exception this compiler knows (classes of your own cannot be thrown yet)" % e.type.name, n)
        if not vals:
            msg = self.lit(default[e.type.name])
        return self.take_pre(ind) + ['%s%s("%s", %s);' % (ind, self.rt("cs_throw"), e.type.name, msg)]

    # ---- methods ----
    def function(self, m, header, lines_fn):
        """Compile one function: header, the variables it needs, what lines_fn(indent) gives."""
        self.cls, self.fn = m.cls, m
        self.scopes = [{}]
        self.temps, self.free, self.ntemp, self.pre = {}, {}, 0, []
        self.assigned = set()
        for p in m.params:
            loc = self.declare(p.name, p.t, m.node)
            p.cname = loc.cname
        lines = lines_fn("    ")
        out = [header, "{"]
        for ctype, names in self.temps.items():
            for name in names:
                out.append("    %s %s;" % (ctype, name))
        self.bodies += out + lines + ["}", ""]

    def params_text(self, m):
        return ", ".join("%s %s%s" % (p.t.ctype(), "&" if p.mode != "in" else "", p.cname) for p in m.params)

    def header(self, m, declaration=False):
        """The first line of method m in C++: as it is defined, or as the class declares it."""
        c = m.cls
        ret = c.cname + " *" if m.kind == "ctor" else m.ret.ctype()
        sep = "" if ret.endswith("*") else " "
        if m.static:
            return "%s%s%s(%s)" % (ret, sep, m.cname, self.params_text(m))
        if declaration:
            return "%s%s%s%s(%s)%s" % ("virtual " if m.virtual else "", ret, sep, m.cname, self.params_text(m),
                                       " = 0" if m.abstract else "")
        return "%s%s%s::%s(%s)" % (ret, sep, c.cname, m.cname, self.params_text(m))

    def method_lines(self, m, ind):
        out = []
        if m.kind == "ctor":
            out += self.ctor_start(m, ind)
        if getattr(m, "backing", None) is not None:     # an automatic property behind methods
            f = m.backing
            place = f.cname if f.static else "this->" + f.cname
            return [ind + ("return %s;" % place if m.kind == "get" else "%s = value;" % place)]
        if m.expr is not None:
            self.free, self.pre = {}, []
            if m.ret is VOID:
                v = self.expr(m.expr)
                out += self.take_pre(ind) + [ind + v.code + ";"]
            else:
                v = self.conv(self.value(m.expr, m.ret), m.ret, m.expr, what="what is returned")
                out += self.take_pre(ind) + ["%sreturn %s;" % (ind, v.code)]
        elif m.body is not None:
            out += self.block_lines(m.body.stmts, ind)
        if m.kind == "ctor":
            out.append(ind + "return this;")
        return out

    def ctor_start(self, m, ind):
        """What a constructor does before its own statements: the fields' values, then the base class's constructor."""
        c = m.cls
        out = []
        chain = m.chain
        if chain is not None and chain[0] == "this":
            args = self.arg_vals(chain[1])
            other = self.pick([o for o in c.ctors if o is not m], args, "this(...)", m.node)
            v = self.call_method(other, None, args, m.node)
            return self.take_pre(ind) + [ind + v.code + ";"]
        for f in c.fields.values():
            if f.init is not None and not f.static and not f.is_const:
                self.free, self.pre = dict((k, list(v)) for k, v in self.temps.items()), []
                v = self.conv(self.value(f.init, f.t), f.t, f.init, what="the value of %s" % f.name)
                out += self.take_pre(ind) + ["%sthis->%s = %s;" % (ind, f.cname, v.code)]
        base = c.base
        self.free, self.pre = dict((k, list(v)) for k, v in self.temps.items()), []
        if chain is not None:
            if base is None:
                self.err("%s has no base class to call" % c.name, m.node)
            args = self.arg_vals(chain[1])
            if not base.ctors:
                if args:
                    self.err("%s has no constructor that takes arguments" % base.name, m.node)
                if not base.trivial:
                    out.append("%sthis->%s();" % (ind, base.implicit.cname))
            else:
                v = self.call_method(self.pick(base.ctors, args, "base(...)", m.node), None, args, m.node)
                out += self.take_pre(ind) + [ind + v.code + ";"]
        elif base is not None and not (base.trivial and not base.ctors):
            if base.ctors:
                v = self.call_method(self.pick(base.ctors, [], "the constructor of %s (write : base(...))" % base.name,
                                               m.node or c.node), None, [], m.node)
                out.append(ind + v.code + ";")
            else:
                out.append("%sthis->%s();" % (ind, base.implicit.cname))
        return out

    def compile_bodies(self):
        for c in self.order:
            methods = [m for group in c.methods.values() for m in group] + c.ctors + ([c.implicit] if c.implicit else [])
            for m in sorted(methods, key=lambda m: m.line):
                if m.abstract:
                    continue
                self.function(m, self.header(m), lambda ind, m=m: self.method_lines(m, ind))

    # ---- the file ----
    def enum_fn(self, e):
        out = ["char *cs_en_%s(int v)" % e.name, "{", "    switch (v) {"]
        seen = set()
        for name, value in e.members.items():
            if value not in seen:
                seen.add(value)
                out.append("    case %s: return %s;" % (self.number(value, e.t), self.lit(name)))
        return out + ["    }", "    return %s((long)v);" % self.rt("cs_itos"), "}", ""]

    def enum_names(self, e):
        e.used_names = True
        return "cs_en_" + e.name

    def class_decl(self, c):
        out = ["class %s : public %s {" % (c.cname, c.base.cname if c.base else "Object"), "public:"]
        for f in c.fields.values():
            if not f.static and not f.is_const:
                out.append("    %s%s%s;" % (f.t.ctype(), "" if f.t.ctype().endswith("*") else " ", f.cname))
        for m in [m for group in c.methods.values() for m in group] + c.ctors + ([c.implicit] if c.implicit else []):
            if not m.static:
                out.append("    %s;" % self.header(m, True))
        refs = [f for f in c.fields.values() if not f.static and not f.is_const and f.t.is_ref()]
        extra = []
        if refs:
            out.append("    virtual void cs_scan();")
            marks = " ".join("cs_mark((char *)%s);" % f.cname for f in c.ref_fields())
            extra += ["void %s::cs_scan() { %s }" % (c.cname, marks)]
        if self.uses_isa:
            out.append("    virtual int cs_isa(int id);")
            ids = " || ".join("id == %d" % b.id for b in c.chain())
            extra += ["int %s::cs_isa(int id) { return %s || id == 0; }" % (c.cname, ids)]
        if not any(b.has_tostring for b in c.chain()):
            out.append("    virtual char *ToString();")
            extra += ["char *%s::ToString() { return %s; }" % (c.cname, self.lit(c.full_name()))]
        return out + ["};"], extra

    def entry(self):
        mains = [m for c in self.classes.values() for m in c.methods.get("Main", []) if m.static]
        if not mains:
            self.err("the program has no Main, and no statements at the top of the file")
        if len(mains) > 1:
            self.err("the program has more than one Main", mains[1].node)
        m = mains[0]
        if len(m.params) > 1 or (m.params and m.params[0].t is not array_of(STRING)) or m.ret not in (VOID, INT):
            self.err("Main is static void Main() or static void Main(string[] args), or the same with int", m.node)
        return m

    def static_inits(self, ind):
        out = []
        for c in self.order:
            self.cls = c
            for f in c.fields.values():
                if f.static and not f.is_const and f.init is not None:
                    self.free, self.pre = dict((k, list(v)) for k, v in self.temps.items()), []
                    v = self.conv(self.value(f.init, f.t), f.t, f.init, what="the value of %s" % f.name)
                    out += self.take_pre(ind) + ["%s%s = %s;" % (ind, f.cname, v.code)]
        return out

    def run(self):
        self.declare_types()
        self.resolve()
        main = self.entry()
        self.compile_bodies()
        self.function(Method("cs_sinit", None, [], VOID, static=True), "void cs_sinit()", self.static_inits)
        statics = [f for c in self.order for f in c.fields.values() if f.static and not f.is_const and f.t.is_ref()]
        enum_fns = []
        for e in self.enums.values():
            if e.used_names:
                enum_fns += self.enum_fn(e)
        decls, extras = [], []
        for c in self.order:
            if c.static:
                continue
            d, x = self.class_decl(c)
            decls += d + [""]
            extras += x
        out = ["// made by lcs from %s" % os.path.basename(self.path)]
        out += ["#define CS_%s 1" % name for name in sorted(self.closure())]
        out += ["#define CS_STRESS 1"] if self.stress else []
        out += ['#include "csrt.cpp"', ""]
        out += ["@lits@", ""]
        out += ["class %s;" % c.cname for c in self.order if not c.static] + [""]
        out += decls
        for c in self.order:
            for f in c.fields.values():
                if f.static and not f.is_const:
                    out.append("%s%s%s;" % (f.t.ctype(), "" if f.t.ctype().endswith("*") else " ", f.cname))
            for group in c.methods.values():
                for m in group:
                    if m.static:
                        out.append(self.header(m) + ";")
        out += [""] + enum_fns + extras + [""] + self.bodies
        out += ["void cs_statics() { %s }" % " ".join("cs_mark((char *)%s);" % f.cname for f in statics), ""]
        call = "%s(%s)" % (main.cname, "cs_args" if main.params else "")
        out += ["int main(int argc, char **argv)", "{", "    cs_init(argc, argv, %d);" % self.reserve, "    cs_sinit();"]
        out += ["    return (int)%s;" % call] if main.ret is INT else ["    %s;" % call, "    return 0;"]
        out += ["}", ""]
        text = "\n".join(out)
        used = [line for line in self.lit_lines if re.search(r"\b%s\b" % line.split()[2][:-2], text)]
        return text.replace("@lits@", "\n".join(used))

    def closure(self):
        """The routines of the runtime the program needs: the ones it names and the ones those call."""
        deps = {}
        text = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "sdk", "cs", "csrt.cpp")).read()
        for name, rest in re.findall(r"^//@ (\w+):(.*)$", text, re.M):
            deps[name] = rest.split()
        need, todo = set(), list(self.used)
        while todo:
            name = todo.pop()
            if name in need:
                continue
            if name not in deps:
                raise CsError("lcs: the runtime has no routine %s" % name, 0, self.path)
            need.add(name)
            todo += deps[name]
        return need
