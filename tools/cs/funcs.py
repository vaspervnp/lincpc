"""lcs, the C# compiler for LinCPC: generics, delegates, lambdas, functions inside functions.

A generic class is made anew for every set of type arguments it is used with:
Stack<int> and Stack<string> are two classes, each compiled with its T known.
A generic method likewise, with its type arguments taken from the call.

A delegate type is, in C++, a class with one virtual function, Invoke. A
lambda is a class of its own that extends it; its object holds what the
lambda uses of the method it was written in. C# lets the lambda and the
method share such a variable, so the variable cannot live on the stack: it
is "boxed", a small object of its own that both point at.

    int total = 0;                      cs_B1 *total = new cs_B1;   // a box: total->v
    list.ForEach(x => total += x);      ... (new cs_L1)->cs_init(total) ...
                                        void cs_L1::Invoke(long x) { this->cs_c_total->v += x; }

Which variables need a box is found before the method is compiled, by looking
for their names inside the lambdas of its body.
"""
import re
from .lex import CsError
from .parse import Node
from .types import (T, Val, Field, Method, Param, Prop, ClassInfo, BOOL, INT, STRING, OBJECT, VOID, NULL, NEVER, GROUP,
                    array_of, list_of)

STATE = ("fn", "scopes", "temps", "free", "ntemp", "pre", "assigned", "regions", "catching", "loop_depth",
         "brk_depth", "lam", "boxed", "as_stmt", "narrow")
ENUMERABLE = ("IEnumerable", "ICollection", "IList", "IReadOnlyList", "IReadOnlyCollection")


class Generic:
    """A generic class, interface or delegate as it is declared."""
    def __init__(self, name, node, lib, path):
        self.name, self.node, self.lib, self.path = name, node, lib, path
        self.lazy = lib                 # of the prelude or of a library: compiled when the program names it
        self.instances = {}


class DelegateInfo:
    """A delegate type: its parameters, what it gives, and its class in C++."""
    def __init__(self, name, params, ret, cname):
        self.name, self.params, self.ret, self.cname = name, params, ret, cname
        self.invoke = Method("Invoke", None, params, ret, virtual=True)
        self.invoke.cname = "Invoke"
        self.invoke.needed = self.invoke.compiled = True


class Lambda:
    """A lambda being compiled or compiled: its class in C++ and what it holds of the method around it."""
    def __init__(self, cname, dt, cls):
        self.cname, self.dt, self.cls = cname, dt, cls
        self.captures = {}              # name -> (the variable where it is declared, the field that points at its box)
        self.uses_this = False
        self.locals = {}                # name -> the Local the body sees
        self.byparam = False            # a function inside a method: the boxes come as parameters, and
        self.caps = ()                  # these are they: (name, type)


class LocalFn:
    """A function declared inside a method. It becomes a method of the class; the variables it shares
    with the code around it are handed to it with every call, as their boxes."""
    def __init__(self, node):
        self.node = node
        self.m = None                   # its Method, once it has been called or reached


class Arg:
    """An argument of a call. val is None while it waits for the parameter's type: a lambda, out var x, out _."""
    def __init__(self, mode, name, node, val=None):
        self.mode, self.name, self.node, self.val = mode, name, node, val


def walk(n, fn):
    """fn(node) for n and every node inside it; fn says False to stay out of a node."""
    if isinstance(n, Node):
        if fn(n) is False:
            return
        for v in n.__dict__.values():
            walk(v, fn)
    elif isinstance(n, (list, tuple)):
        for v in n:
            walk(v, fn)


def declared_in(n):
    """The names a piece of code declares: variables, parameters of lambdas, functions."""
    out = set()

    def see(x):
        k = x.kind
        if k == "local":
            out.update(name for name, init, line in x.decls)
        elif k in ("foreach",):
            if x.name:
                out.add(x.name)
            out.update(x.names or ())
        elif k in ("outvar", "pvar", "localfunc", "param"):
            out.add(x.name)
        elif k == "ptype" and x.name:
            out.add(x.name)
        elif k == "try":
            out.update(name for ty, name, when, block, line in x.catches if name)
    walk(n, see)
    return out


def used_in(n):
    out = set()

    def see(x):
        if x.kind == "name":
            out.add(x.name)
    walk(n, see)
    return out


def free_names(lam):
    """The names a lambda (or a function inside a method) uses and does not declare itself."""
    return used_in([lam.body, lam.expr]) - declared_in([lam.params, lam.body, lam.expr])


def lambdas_in(n):
    """The lambdas and inner functions of a piece of code, not those inside another one."""
    out = []

    def see(x):
        if x.kind in ("lambda", "localfunc"):
            out.append(x)
            return False
    walk(n, see)
    return out


class Funcs:
    # ---- one function inside another: what is being compiled is set aside and taken up again ----
    def push_frame(self, fn, lam=None):
        self.frames.append(dict((k, getattr(self, k, None)) for k in STATE))
        self.fn, self.lam = fn, lam
        self.scopes = [{}]
        self.temps, self.free, self.ntemp, self.pre = {}, {}, 0, []
        self.assigned = set()
        self.regions, self.catching, self.loop_depth, self.brk_depth = [], [], 0, 0
        self.boxed = set()
        self.narrow = {}                # the int variables kept in 16 bits (ranges.py): name -> (lo, hi)

    def pop_frame(self):
        for k, v in self.frames.pop().items():
            setattr(self, k, v)

    def find_boxed(self, body):
        """The names of this function's variables that a lambda or a function inside it uses."""
        out = set()
        for lam in lambdas_in(body):
            out |= free_names(lam)
        return out

    def this_code(self, node=None):
        """What "this" is in the C++ being written: in a lambda, the object of the method it was written in."""
        if self.fn is None or self.fn.static:
            self.err("this (or a member of the object) in a static method", node)
        if self.lam is None:
            return "this"
        self.lam.uses_this = True
        for f in self.frames:           # (and the lambdas this one is inside of pass it on)
            if f["lam"] is not None:
                f["lam"].uses_this = True
        return "this->cs_this"

    def box_class(self, t):
        """The class of the box for a variable of type t."""
        if t not in self.boxes:
            self.boxes[t] = "cs_B%d" % (len(self.boxes) + 1)
        return self.boxes[t]

    def outer_lookup(self, name):
        """A name that is not the lambda's own: a variable of the method (or lambda) around it?"""
        if name in self.lam.locals:
            return self.lam.locals[name]
        chain = [self.lam]              # the lambdas between here and where the variable is, innermost first
        for f in reversed(self.frames):
            for scope in reversed(f["scopes"] or []):
                if name in scope:
                    loc = scope[name]
                    if loc.const is not None or getattr(loc, "func", None) is not None:
                        return loc
                    if not getattr(loc, "boxed", False):
                        self.err("%s is declared already, in the code around this" % name)
                    field = "cs_c_" + name
                    for lam in chain:
                        if lam.byparam:
                            if name not in [c[0] for c in lam.caps]:
                                self.err("the variable %s has no value yet where this function is first called: "
                                         "declare it before that call" % name)
                        else:
                            lam.captures.setdefault(name, (loc, field))
                    mine = type(loc)(name, loc.t, field if self.lam.byparam else "this->" + field)
                    mine.boxed = True
                    self.lam.locals[name] = mine
                    return mine
            if f["lam"] is None:
                return None
            chain.append(f["lam"])
        return None

    ALLOCS = re.compile(r"\bnew \w|\b(?!cs_nn\b|cs_ns\b|cs_far\b)\w+\(")      # code that may make something

    def decl_lines(self, loc, t, v, ind):
        """The lines that declare the variable loc of type t and give it the value v (a Val, or None)."""
        if v is None and t.is_struct():         # a struct is there from the start, all zeroes
            v = self.zero(t)
        if getattr(loc, "boxed", False):
            box = self.box_class(t)
            out = ["%s%s *%s = new %s;" % (ind, box, loc.cname, box)]
            if v is not None:
                out.append("%s%s;" % (ind, self.put("%s->v" % loc.cname, v)))
            return out
        star = "" if t.ctype().endswith("*") else " "
        ctype = "int" if getattr(loc, "rng", None) is not None else t.ctype()
        if v is None:
            return ["%s%s%s%s;" % (ind, ctype, star, loc.cname)]
        if t.big:
            return ["%s%s %s;" % (ind, t.ctype(), loc.cname), "%s%s;" % (ind, self.put(loc.cname, v))]
        code = self.own(v).code
        if t.is_ref() and self.ALLOCS.search(code):
            # while the value is made the variable's place on the stack still holds what lay there: the
            # array of the last round, or of the last call of this method. The collector would keep it
            return ["%s%s%s%s = 0;" % (ind, ctype, star, loc.cname), "%s%s = %s;" % (ind, loc.cname, code)]
        return ["%s%s%s%s = %s;" % (ind, ctype, star, loc.cname, code)]

    # ---- generic classes, interfaces and delegates ----
    def binds_now(self):
        """The type parameters that have a meaning where the compiler is: T -> the type."""
        out = {}
        if self.cls is not None:
            out.update(self.cls.binds)
        fn = self.fn
        if fn is not None and getattr(fn, "binds", None):
            out.update(fn.binds)
        for f in self.frames:
            if f["fn"] is not None and getattr(f["fn"], "binds", None):
                out.update(f["fn"].binds)
        out.update(self.extra_binds)
        return out

    def mangle(self, t):
        """A type as part of a name in C++."""
        if t.kind == "array":
            return self.mangle(t.elem) + "A"
        if t.kind == "list":
            return "List" + self.mangle(t.elem)
        if t.is_cls():
            return t.info.cname
        if t.kind == "delegate":
            return t.info.cname
        return "".join(ch if ch.isalnum() else "_" for ch in t.name)

    def instance(self, g, args, node):
        """The class (interface, delegate) that the generic g is for these type arguments: its type."""
        key = tuple(args)
        if key in g.instances:
            return g.instances[key]
        tparams = g.node.tparams
        if len(tparams) != len(args):
            self.err("%s takes %d type%s between < >, not %d" % (g.name, len(tparams), "" if len(tparams) == 1 else "s",
                                                                  len(args)), node)
        if any(a is VOID for a in args):
            self.err("void cannot be a type argument", node)
        name = "%s<%s>" % (g.name, ", ".join(str(a) for a in args))
        binds = dict(zip(tparams, args))
        if g.node.kind == "delegate":
            t = g.instances[key] = self.delegate_type(g.node, name, binds, g.path)
            t.generic = (g, key)
            return t
        c = ClassInfo(name, g.node, g.node.namespace)
        c.lib, c.path, c.iface, c.struct, c.lazy = g.lib, g.path, g.node.iface, g.node.struct, g.lazy
        c.binds, c.generic, c.targs = binds, g, key
        c.cname = self.unique("%s_%s" % (self.cpp(g.name), "_".join(self.mangle(a) for a in args)))
        self.next_id += 1
        c.id = self.next_id
        c.t = T("iface" if c.iface else "class", name, info=c)
        g.instances[key] = c.t
        self.cls_type(c)
        return c.t

    def unique(self, name):
        n, k = name, 1
        while n in self.cnames:
            k += 1
            n = "%s_%d" % (name, k)
        self.cnames.add(n)
        return n

    def delegate_type(self, node, name, binds, path):
        """The type of a delegate declaration, its type parameters filled in."""
        saved = self.extra_binds, self.path
        self.extra_binds, self.path = dict(self.extra_binds, **binds), path
        try:
            params = [Param(p.name, self.type(p.type), p.mode) for p in node.params]
            ret = self.type(node.type)
        finally:
            self.extra_binds, self.path = saved
        return self.delegate_of(name, params, ret)

    def delegate_of(self, name, params, ret):
        sig = (ret,) + tuple((p.t, p.mode) for p in params)
        if sig not in self.sigs:        # one class in C++ for all delegates of the same shape
            self.sigs[sig] = "cs_F%d" % (len(self.sigs) + 1)
        t = T("delegate", name, info=DelegateInfo(name, params, ret, self.sigs[sig]))
        t.sig = sig
        return t

    # ---- lambdas ----
    def lambda_val(self, n, dt, node):
        """The lambda n as a value of the delegate type dt."""
        d = dt.info
        if len(n.params) != len(d.params):
            self.err("the lambda takes %d parameter%s, and %s takes %d"
                     % (len(n.params), "" if len(n.params) == 1 else "s", dt, len(d.params)), n)
        self.nlam += 1
        lam = Lambda("cs_Lm%d" % self.nlam, dt, self.cls)
        fn = Method("lambda", self.cls, [Param(p.name, dp.t, dp.mode) for p, dp in zip(n.params, d.params)], d.ret,
                    static=self.fn.static if self.fn is not None else True, kind="lambda")
        for q in fn.params:
            q.cname = self.cpp(q.name)
        fn.line = n.line
        fn.binds = {}
        extra = getattr(n, "extra", [])
        for p, dp in zip(n.params, d.params):
            if p.type is not None and self.type(p.type) is not dp.t:
                self.err("the lambda's parameter %s is %s %s, and %s hands it %s %s"
                         % (p.name, self.a(self.type(p.type)), self.type(p.type), dt, self.a(dp.t), dp.t), n)
        header = "%s%s%s::Invoke(%s)" % (d.ret.vtype(), "" if d.ret.vtype().endswith("*") else " ", lam.cname,
                                         self.params_text(fn))
        body = n.body if n.body is not None else None

        def lines(ind):
            if body is not None:
                return self.block_lines(body.stmts, ind)
            self.free, self.pre = {}, []
            if d.ret is VOID:
                self.as_stmt = n.expr
                v = self.expr(n.expr)
                if v.typeinfo is not None:
                    self.err("%s is a type, not something to do" % self.type_name(v), n)
                return self.lined(self.take_pre(ind) + [ind + v.code + ";"], n.expr)
            v = self.conv(self.value(n.expr, d.ret), d.ret, n.expr, what="what the lambda gives")
            return self.lined(self.take_pre(ind) + ["%sreturn %s;" % (ind, self.result(v))], n.expr)

        code = self.function(fn, header, lines, lam=lam, body=[n.body, n.expr])
        self.bodies += code
        # the object: what it needs of the method around it is handed to cs_init
        fields, args, sets = [], [], []
        for name, (loc, field) in lam.captures.items():
            box = self.box_class(loc.t)
            mine = self.lookup(name)    # here, where the lambda is made: the box itself
            fields.append("    %s *%s;" % (box, field))
            args.append(mine.cname)
            sets.append("this->%s = %s;" % (field, field))
        if lam.uses_this:
            fields.append("    %s *cs_this;" % self.cls.cname)
            args.append(self.this_code(n))
            sets.append("this->cs_this = cs_this;")
        params = ["%s *%s" % (self.box_class(loc.t), field) for name, (loc, field) in lam.captures.items()]
        if lam.uses_this:
            params.append("%s *cs_this" % self.cls.cname)
        refs = [f.split("*")[-1].rstrip(";") for f in fields]
        for field, t, code in extra:    # values taken when the delegate is made (the object of obj.Method)
            star = "" if t.ctype().endswith("*") else " "
            fields.append("    %s%s%s;" % (t.ctype(), star, field))
            params.append("%s%s%s" % (t.ctype(), star, field))
            args.append(code)
            sets.append("this->%s = %s;" % (field, field))
            if t.is_ref():
                refs.append(field)
        decl = ["class %s : public %s {" % (lam.cname, d.cname), "public:"] + fields
        decl.append("    virtual %s%sInvoke(%s);" % (d.ret.vtype(), "" if d.ret.vtype().endswith("*") else " ",
                                                    self.params_text(fn)))
        if fields:
            decl += ["    %s *cs_init(%s);" % (lam.cname, ", ".join(params)), "    virtual void cs_scan();"]
            marks = " ".join("cs_ref((char **)&%s);" % f for f in refs)
            self.bodies += ["%s *%s::cs_init(%s) { %s return this; }" % (lam.cname, lam.cname, ", ".join(params), " ".join(sets)),
                            "void %s::cs_scan() { %s }" % (lam.cname, marks), ""]
        self.lambda_decls += decl + ["};", ""]
        self.lambda_names.append(lam.cname)
        code = "(new %s)->cs_init(%s)" % (lam.cname, ", ".join(args)) if fields else "(new %s)" % lam.cname
        v = Val("((%s)%s)" % (dt.ctype(), code), dt, pure=True, simple=False)
        v.nonnull = True
        return v

    def group_node(self, v, modes, node):
        """The name of a method as a lambda that calls it: (a, b) => Name(a, b). The object of obj.Name
        is taken now, as C# does, and the lambda holds it."""
        line = getattr(node, "line", 0)
        fn = v.group
        extra = []
        recv = getattr(v, "recv", None)
        if recv is not None:
            if recv.t.big:
                self.err("the name of a method of a %s as a delegate is not supported: write a lambda" % recv.t, node)
            inner = Val("this->cs_v0", recv.t)
            inner.nonnull = True
            fn = Node("member", line, obj=Node("raw", line, val=inner), name=fn.name, targs=fn.targs)
            extra = [("cs_v0", recv.t, self.nn(recv).code)]
        params = [Node("param", line, name="cs_p%d" % i, type=None, mode=mode) for i, mode in enumerate(modes)]
        args = [(mode, Node("name", line, name="cs_p%d" % i, targs=None)) for i, mode in enumerate(modes)]
        lam = Node("lambda", line, params=params, body=None, expr=Node("call", line, fn=fn, args=args))
        lam.extra = extra
        return lam

    def group_val(self, v, dt, node):
        """The name of a method where a delegate is wanted: a lambda that calls it."""
        return self.lambda_val(self.group_node(v, [p.mode for p in dt.info.params], node), dt, node)

    def invoke(self, fv, args, node):
        """Call the delegate fv."""
        return self.call_method(fv.t.info.invoke, fv, args, node)

    # ---- the arguments of a call and the method they mean ----
    def arg_vals(self, args):
        """The arguments of a call: an Arg each."""
        out = []
        for mode, e in args:
            name = None
            if e.kind == "named":
                name, e = e.name, e.e
            if e.kind == "outvar" or (mode == "out" and e.kind == "name" and e.name == "_" and self.lookup("_") is None):
                out.append(Arg(mode, name, e))  # declared when the method is known (its type may come from there)
            elif e.kind == "lambda":
                out.append(Arg(mode, name, e))  # compiled when the delegate it must be is known
            else:
                v = self.value(e, GROUP if mode == "in" else None)
                if mode != "in" and not v.lval:
                    self.err("%s needs a variable" % mode, e)
                out.append(Arg(mode, name, e, v))
        return out

    def bind(self, params, args):
        """Which argument goes to which parameter. -> one entry per parameter: an Arg, ("default", p),
        ("params", [Arg ...]); or None if the arguments do not fit the parameters at all."""
        out = [None] * len(params)
        names = [p.name for p in params]
        pos = 0
        rest = None
        for a in args:
            if a.name is not None:
                if a.name not in names or out[names.index(a.name)] is not None:
                    return None
                out[names.index(a.name)] = a
                continue
            if pos < len(params) and getattr(params[pos], "is_params", False):
                rest = rest if rest is not None else []
                rest.append(a)
                continue
            if pos >= len(params):
                return None
            out[pos] = a
            pos += 1
        for i, p in enumerate(params):
            if getattr(p, "is_params", False) and out[i] is None:
                out[i] = ("params", rest or [])
            elif out[i] is None:
                if getattr(p, "default", None) is None:
                    return None
                out[i] = ("default", p)
        return out

    def arg_cost(self, entry, p):
        """How well an argument suits the parameter p: 0 exactly, more for conversions, None not at all."""
        if isinstance(entry, tuple):
            if entry[0] == "default":
                return 1
            elem = p.t.elem if p.t.kind == "array" else None
            if elem is None:
                return None
            if len(entry[1]) == 1 and entry[1][0].val is not None and entry[1][0].val.t is p.t:
                return 0                # an array for the params parameter itself
            cost = 2
            for a in entry[1]:
                if a.val is None or a.mode != "in":
                    return None
                c = self.can(a.val, elem)
                if c is None:
                    return None
                cost += c
            return cost
        a = entry
        if a.mode != p.mode:
            return None
        if a.val is not None:
            if a.mode != "in":
                return 0 if a.val.t is p.t else None
            return self.can(a.val, p.t)
        if a.node.kind == "lambda":
            return 0 if p.t.kind == "delegate" and len(p.t.info.params) == len(a.node.params) else None
        # out var x / out int x / out _
        return 0 if (a.node.kind == "name" or a.node.type is None or self.type(a.node.type) is p.t) else None

    def pick(self, methods, args, what, node, targs=None, value=False):
        """The method the arguments mean, by C#'s rules made simple: the one they fit with the fewest
        conversions. A generic method is made for the types the arguments have first.
        value: only a method that gives something will do, and None comes back if there is none."""
        best, best_cost = None, None
        for m in methods:
            if getattr(m, "tparams", None):
                m = self.infer(m, args, targs, node)
                if m is None:
                    continue
            elif targs:
                continue
            if value and m.ret is VOID:
                continue
            bound = self.bind(m.params, args)
            if bound is None:
                continue
            cost = 0
            for entry, p in zip(bound, m.params):
                c = self.arg_cost(entry, p)
                if c is None:
                    cost = None
                    break
                cost += c
            if cost is not None and (best_cost is None or cost < best_cost):
                best, best_cost = m, cost
        if best is None and value:
            return None
        if best is None:
            given = ", ".join(("%s " % a.mode if a.mode != "in" else "") +
                              (str(a.val.t) if a.val is not None else "a lambda" if a.node.kind == "lambda" else "var")
                              for a in args)
            have = "; ".join("(%s)" % ", ".join(("%s " % p.mode if p.mode != "in" else "") + str(getattr(p, "t", "?"))
                                                for p in m.params) for m in methods if not getattr(m, "tparams", None))
            if not have and methods:
                have = "types that these arguments do not give"
            self.err("%s does not take (%s); it takes %s" % (what, given, have or "nothing by that name"), node)
        return best

    def default_val(self, p):
        """The value a parameter has when the call leaves it out."""
        saved = self.frames, self.fn, self.scopes, self.lam
        self.frames, self.scopes, self.lam = [], [{}], None
        try:
            v = self.value(p.default, p.t)
        finally:
            self.frames, self.fn, self.scopes, self.lam = saved
        if v.const is None and v.t is not NULL:
            self.err("the value of the parameter %s when it is left out must be a constant" % p.name, p.default)
        return self.conv(v, p.t, p.default, what="the value of %s" % p.name)

    # ---- generic methods ----
    def elem_of(self, t):
        """What foreach gives for a value of type t, or None if it cannot be gone through."""
        if t.kind in ("array", "list"):
            return t.elem
        if t is STRING:
            from .types import CHAR
            return CHAR
        if t.kind == "class":
            for c in t.info.chain():            # the library's own collections: cs_next(i), cs_item(i)
                for m in c.methods.get("cs_item", []):
                    return m.ret
            for c in t.info.chain():
                group = c.methods.get("GetEnumerator", [])
                for m in group:
                    if not m.params and m.ret.is_cls():
                        cur = m.ret.info.prop("Current")
                        f = m.ret.info.field("Current") if cur is None else None
                        if cur is not None or f is not None:
                            return cur.t if cur is not None else f.t
        return None

    def unify(self, tn, t, tparams, binds, duck=None):
        """The type node tn of a generic method's parameter against the type t an argument has:
        what its type parameters must be goes into binds."""
        if t is NULL or t is None:
            return
        if not tn.args and tn.name in tparams:
            for _ in range(tn.rank):
                if t.kind != "array":
                    return
                t = t.elem
            binds.setdefault(tn.name, t)
            return
        if tn.rank:
            if t.kind == "array":
                self.unify(Node("type", tn.line, name=tn.name, args=tn.args, rank=tn.rank - 1, qual=getattr(tn, "qual", None)),
                           t.elem, tparams, binds)
            return
        if not tn.args:
            return
        if tn.name in ENUMERABLE and len(tn.args) == 1:
            e = self.elem_of(t)
            if e is not None:
                self.unify(tn.args[0], e, tparams, binds)
                if duck is not None:
                    binds[duck] = t
            return
        if tn.name == "List" and t.kind == "list":
            self.unify(tn.args[0], t.elem, tparams, binds)
            return
        if t.kind == "delegate":
            g = getattr(t, "generic", None)
            if g is not None and g[0].name == tn.name and len(g[1]) == len(tn.args):
                for a, b in zip(tn.args, g[1]):
                    self.unify(a, b, tparams, binds)
            return
        if t.is_cls():
            todo = list(t.info.chain()) + t.info.all_interfaces() if t.kind == "class" else [t.info] + t.info.all_interfaces()
            for c in todo:
                if c.generic is not None and c.generic.name == tn.name and len(c.targs) == len(tn.args):
                    for a, b in zip(tn.args, c.targs):
                        self.unify(a, b, tparams, binds)
                    return

    def infer(self, gm, args, targs, node):
        """The method that the generic method gm is for these arguments (or for the types written between
        < >): made on the spot if it is not there yet. None if the arguments do not say what its types are."""
        tparams = gm.tparams
        binds = {}
        pnodes = gm.node.params
        saved_cls, saved_path = self.cls, self.path
        if targs is not None:
            if len(targs) != len(tparams):
                return None
            binds = dict(zip(tparams, [self.type(a) for a in targs]))
        bound = self.bind(pnodes, args)
        if bound is None:
            return None
        lambdas = []
        for i, (entry, pn) in enumerate(zip(bound, pnodes)):
            items = entry[1] if isinstance(entry, tuple) and entry[0] == "params" else [entry]
            if isinstance(entry, tuple) and entry[0] == "default":
                continue
            for a in items:
                tn = pn.type
                if isinstance(entry, tuple):            # an element of the params array
                    tn = Node("type", tn.line, name=tn.name, args=tn.args, rank=tn.rank - 1, qual=getattr(tn, "qual", None))
                if a.val is not None and a.val.t is GROUP:      # the name of a method: as a lambda that calls it
                    g = self.generics.get((tn.name, len(tn.args)))
                    if g is not None and g.node.kind == "delegate":
                        lambdas.append((tn, self.group_node(a.val, [dp.mode for dp in g.node.params], a.node)))
                elif a.val is not None:
                    duck = "#%d" % i if gm.cls.lib and tn.name in ENUMERABLE else None
                    self.unify(tn, a.val.t, tparams, binds, duck)
                elif a.node.kind == "lambda":
                    lambdas.append((tn, a.node))
                elif a.node.kind == "outvar" and a.node.type is not None:
                    self.unify(tn, self.type(a.node.type), tparams, binds)
        for tn, lam in lambdas:         # what a lambda gives says what the delegate's result type is
            self.lambda_result(gm, tn, lam, tparams, binds)
        if any(tp not in binds for tp in tparams):
            return None
        key = tuple(binds[tp] for tp in tparams) + tuple(sorted((k, v) for k, v in binds.items() if k[0] == "#"))
        if key in gm.instances:
            return gm.instances[key]
        c = gm.cls
        self.cls, self.path = c, c.path
        saved = self.extra_binds
        self.extra_binds = dict(binds)
        try:
            params = []
            for i, p in enumerate(pnodes):
                t = binds.get("#%d" % i) or self.type(p.type)
                q = Param(p.name, t, p.mode)
                q.cname = self.cpp(p.name)
                q.default, q.is_params, q.is_this = p.default, p.is_params, p.is_this
                params.append(q)
            ret = self.type(gm.node.type)
        finally:
            self.extra_binds = saved
            self.cls, self.path = saved_cls, saved_path
        n = gm.node
        m = Method(gm.name, c, params, ret, gm.static, node=n)
        m.body, m.expr = n.body, n.expr
        m.line = n.line
        m.binds = dict((k, v) for k, v in binds.items() if k[0] != "#")
        m.ext = gm.ext
        m.is_async = "async" in n.mods
        m.cname = self.unique("%s_%s" % (gm.cname, "_".join(self.mangle(binds[tp]) for tp in tparams)))
        gm.instances[key] = m
        c.ginst.append(m)
        self.work += 1
        return m

    def lambda_result(self, gm, tn, lam, tparams, binds):
        """A lambda handed to a generic method whose parameter is Func<T, R>: with T known, what the lambda
        gives is R. The lambda is compiled for that and the result thrown away."""
        g = self.generics.get((tn.name, len(tn.args)))
        if g is None or g.node.kind != "delegate":
            return
        dn = g.node
        if dn.type.name == "void" or len(dn.params) != len(lam.params):
            return
        own = dict(zip(dn.tparams, tn.args))            # the delegate's type parameters -> type nodes of the method
        saved = self.extra_binds, self.cls, self.path
        self.extra_binds = dict(binds)
        self.cls, self.path = gm.cls, gm.cls.path
        try:
            ptypes = []
            for dp in dn.params:
                src = own.get(dp.type.name) if not dp.type.args and not dp.type.rank else None
                if src is None:
                    return
                if any(x in tparams and x not in binds for x in self.names_of(src)):
                    return
                ptypes.append(self.type(src))
        finally:
            self.extra_binds, self.cls, self.path = saved
        ret_node = own.get(dn.type.name) if not dn.type.args and not dn.type.rank else None
        if ret_node is None:
            return
        t = self.probe(lam, ptypes)
        if t is not None and t is not VOID and t is not NULL:
            self.unify(ret_node, t, tparams, binds)

    def names_of(self, tn):
        out = [tn.name]
        for a in tn.args:
            out += self.names_of(a)
        return out

    def probe(self, lam, ptypes):
        """The type of what the lambda gives when its parameters have these types; nothing is kept of the
        compilation."""
        snap = (len(self.bodies), self.nlam, len(self.lambda_decls), len(self.lambda_names), self.work,
                dict(self.boxes), dict(self.lits), list(self.lit_lines), self.nhidden, set(self.used))
        self.push_frame(Method("lambda", self.cls, [], None, static=self.fn.static if self.fn else True, kind="lambda"),
                        lam=Lambda("cs_probe", None, self.cls))
        self.fn.binds = {}
        self.fn.probing = True
        self.boxed = self.find_boxed([lam.body, lam.expr])
        t = None
        try:
            for p, pt in zip(lam.params, ptypes):
                loc = self.declare(p.name, pt, lam)
                loc.boxed = p.name in self.boxed
            if lam.expr is not None:
                v = self.expr(lam.expr)
                t = v.t if v.typeinfo is None else None
            else:
                self.fn.ret = None
                self.fn.found = None
                self.block_lines(lam.body.stmts, "")
                t = self.fn.found or VOID
        except CsError:
            t = None
        finally:
            self.pop_frame()
            del self.bodies[snap[0]:]
            self.nlam = snap[1]
            del self.lambda_decls[snap[2]:]
            del self.lambda_names[snap[3]:]
            self.work = snap[4]
            self.boxes, self.lits, self.lit_lines, self.nhidden, self.used = snap[5], snap[6], snap[7], snap[8], snap[9]
        return t

    # ---- functions inside a method ----
    def local_fn(self, lf, node):
        """The method that a function inside a method is. What it shares with the code around it is found
        by its names: its own, and those of the other such functions it calls."""
        if lf.m is not None:
            return lf.m
        n = lf.node
        if n.tparams:
            self.err("a generic function inside a method is not supported: make it a method of the class", n)
        seen, names, todo = {id(lf)}, [], [lf]
        while todo:
            f = todo.pop()
            for name in sorted(free_names(f.node)):
                loc = self.lookup(name)
                if loc is None:
                    continue
                g = getattr(loc, "func", None)
                if g is not None:
                    if id(g) not in seen:
                        seen.add(id(g))
                        todo.append(g)
                elif loc.const is None and name not in names:
                    names.append(name)
        static = self.fn.static
        m = Method(n.name, self.cls, self.params_of(n.params, n), self.type(n.type), static=static, node=n, kind="localfn")
        m.body, m.expr, m.line = n.body, n.expr, n.line
        m.is_async = "async" in n.mods
        m.binds = dict(self.binds_now())
        m.caps = [(name, self.lookup(name).t) for name in sorted(names)]
        self.nfn += 1
        stem = "cs_f%d_%s" % (self.nfn, n.name)
        m.cname = "%s__%s" % (self.cls.cname, stem) if static else stem
        m.needed = m.compiled = True
        self.cls.localfns.append(m)
        lf.m = m
        return m

    def call_local(self, lf, n):
        m = self.local_fn(lf, n)
        args = self.arg_vals(n.args)
        self.pick([m], args, m.name, n)
        return self.call_method(m, None, args, n)

    def s_localfunc(self, n, ind):
        """The declaration itself: here the function is compiled, where the names it uses mean what they
        should."""
        m = self.local_fn(self.lookup(n.name).func, n)
        lam = Lambda(m.cname, None, self.cls)
        lam.byparam, lam.caps = True, m.caps
        self.bodies += self.function(m, self.header(m), lambda ind2: self.method_lines(m, ind2), lam=lam)
        return []

    # ---- extension methods ----
    def extensions(self, name):
        """The methods called name that are written with "this" in front of their first parameter."""
        out = []
        for c in self.ext_classes.get(name, []):
            if not self.reach(c.node.namespace):    # (the methods of a namespace the file has no using line for)
                continue
            self.cls_type(c)
            out += [m for m in c.method_group(name) + c.gmethods.get(name, []) if getattr(m, "ext", False)]
        return out
