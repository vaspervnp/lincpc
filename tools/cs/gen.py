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

and for the collector, per class, cs_scan(), which gives cs_ref the fields that
are references, and cs_statics() for the static ones.
"""
import os, re

from .lex import CsError
from .parse import Node
from .types import (T, Val, Field, Method, Param, Prop, ClassInfo, EnumInfo, GMethod, BOOL, BYTE, CHAR, SHORT, USHORT,
                    INT, UINT, DECIMAL, STRING, OBJECT, VOID, NULL, SB, NEVER, TYPEOBJ, PRIMS, NOT_YET, array_of, list_of)
from .expr import Exprs
from .lib import Lib
from .nums import Nums
from .funcs import Funcs, Generic, LocalFn, ENUMERABLE, walk
from .more import More
from . import ranges
from .names import Names, BUILTIN_SPACES, BUILTIN_NS

# names a C# program may use that mean something else in the C++ it becomes
RESERVED = set("""auto register signed unsigned union typedef template typename friend inline delete asm mutable
export wchar_t NULL EOF errno cout cin endl main Object near far""".split())
TAKEN_TYPES = ("Object", "Console", "Math", "Environment", "GC", "List", "StringBuilder", "String")

# the errors the runtime finds itself (csrt.cpp: CS_K_...), and the exception each one is
KINDS = ["IndexOutOfRange", "InvalidCast", "Format", "Overflow", "OutOfMemory", "NullReference", "DivideByZero",
         "ArgumentOutOfRange", "ArgumentNull", "InvalidOperation", "Argument", "KeyNotFound", "IO", "FileNotFound",
         "NotSupported"]
KIND_NAMES = ["X_INDEX", "X_CAST", "X_FORMAT", "X_OVERFLOW", "X_MEMORY", "X_NULL", "X_ZERO", "X_ARGRANGE", "X_ARGNULL",
              "X_INVALID", "X_ARG", "X_KEY", "X_IO", "X_NOFILE", "X_NOTSUP"]


class Local:
    def __init__(self, name, t, cname, const=None):
        self.name, self.t, self.cname, self.const = name, t, cname, const
        self.rng = None                 # an int proven to stay in 16 bits (ranges.py): its range; a C++ int
        self.boxed = False              # a lambda uses it too: cname is a pointer to its box, the value is ->v
        self.func = None                # not a variable: a function declared inside the method (a LocalFn)
        self.param = False              # a parameter of the method
        self.ptr = False                # a ref or out parameter of a big type: cname is its address


class Region:
    """A try that the statements being compiled are inside of: leaving it (return, break, continue)
    takes its handler off the chain and runs its finally block."""
    def __init__(self, handler, final, brk, loop):
        self.handler, self.final, self.brk, self.loop = handler, final, brk, loop


class Gen(Exprs, Lib, Nums, Funcs, More, Names):
    def __init__(self, unit, path, reserve=512, stress=False, lib=None, lib_path=None, checks=True, more=(),
                 finder=None, libs=(), fileopts=None):
        """unit, path: the program's file (more: its other files, [(unit, path)]); lib, lib_path: the
        library that is built in; finder: what looks for the library a using line names (lcs.py).
        libs: files that are libraries from the start, [(unit, path)]: the projects a project refers to.
        fileopts: for the files of projects, path -> (the group of files a global using of it holds for,
        the namespaces it sees without a using line)."""
        self.libs, self.fileopts = list(libs), dict(fileopts or {})
        self.konsts = {}
        self.frames, self.lam, self.boxed, self.extra_binds = [], None, set(), {}
        self.generics, self.delegates, self.sigs, self.boxes = {}, {}, {}, {}
        self.nlam, self.lambda_decls, self.lambda_names = 0, [], []
        self.cnames, self.next_id, self.ext_classes, self.holes = set(), 0, {}, {}
        self.tasks = {}
        self.nfn = 0
        self.virtual_eq = True          # x.Equals(y) and x.GetHashCode() ask the object (its class may have its own)
        self.narrowing = True           # int variables proven to stay in 16 bits are kept in 16 (ranges.py)
        self.narrow = {}
        self.nullables = {}
        self.tuples = {}
        self.includes = []              # headers that extern methods ask for: [DllImport("name.h")]
        self.sources = [(unit, path)] + list(more)
        for u, p in self.sources:       # the statements outside a class are in one file: that is "the" file
            if u.stmts:
                if unit.stmts and u is not unit:
                    raise CsError("statements outside a class in two files (%s is the other): they are the "
                                  "program's Main, and there is one" % os.path.basename(path), u.stmts[0].line, p)
                unit, path = u, p
        self.unit, self.path, self.reserve, self.stress = unit, path, reserve, stress
        self.libunit, self.lib_path, self.user_path, self.checks = lib, lib_path, path, checks
        self.has_try = any("try" in getattr(u, "flags", ()) for u, _ in self.sources)
        self.finder = finder
        self.files, self.spaces = {}, set(BUILTIN_SPACES)
        self.pending, self.resolving, self.order, self.work = [], 0, [], 0
        self.regions, self.catching, self.loop_depth, self.brk_depth = [], [], 0, 0
        self.uses_tname = False
        self.far = 0                    # inside what a throw throws: its string constants stay in the code (lit)
        self.main_at = 0                # compiling Main: how deep its outermost block is among the scopes (forget)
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

    def lit(self, text, rare=False):
        """A string constant: the C++ for a reference to it.

        The constants of a program are in its private memory, where its heap is too, and that is the
        scarce thing. A constant that is seldom needed - the message of an exception, the name of a
        class - is left in the code instead, in the bank of the function that names it, and copied to
        the heap each time it is asked for (cs_far of the runtime; lcc.py: #pragma everypart)."""
        body = ""
        for ch in text:
            c = ord(ch)
            body += ch if 32 <= c < 127 and ch not in '"\\?' else "\\%03o" % c
        if len(text) >= self.FAR_MIN and (rare or self.rare()):
            return '%s("%s")' % (self.rt("cs_far"), body)
        if text not in self.lits:
            name = "cs_L%d" % (len(self.lits) + 1)
            self.lits[text] = name
            n = len(text)
            self.lit_lines.append('const char %s[] = "\\%03o\\%03o%s";' % (name, n & 255, n >> 8, body))
        return "((char *)%s + 2)" % self.lits[text]

    FAR_MIN = 8                         # a shorter one is not worth the call

    def rare(self):
        """Is what is being compiled seldom run: what a throw throws, or a member of an exception class?"""
        if self.far:
            return True
        c, exc = getattr(self, "cls", None), self.classes.get("Exception")
        return c is not None and exc is not None and c.node is not None and c.derives(exc)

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

    def need(self, m):
        """Method m is called from somewhere: it has to be compiled."""
        if m is not None and not m.needed:
            m.needed = True
            self.work += 1
        return m

    def need_impl(self, c, m):
        """Method m is what an interface of class c calls. That happens without the method being named, so
        it has to be compiled; in a library's class once an object of the class is made (compile_bodies):
        without one there is nothing to call it on."""
        if c.lazy:
            c.impls.append(m)
        else:
            self.need(m)

    def cls_type(self, c):
        """The type that class c is. Naming a class is what makes the compiler look at its members."""
        if c.t is None:
            c.t = T("iface" if c.iface else "class", c.name, info=c)
        if c.state == 0:
            c.state = 1
            self.pending.append(c)
            if not self.resolving:
                self.settle()
        return c.t

    def settle(self):
        """Look at the members of the classes that are waiting for it (and of those they name)."""
        self.resolving += 1
        saved = self.cls, self.fn, self.scopes, self.path
        try:
            while self.pending:
                self.resolve_class(self.pending.pop(0))
        finally:
            self.cls, self.fn, self.scopes, self.path = saved
            self.resolving -= 1

    def resolve_class(self, c):
        if c.state == 2:
            return
        c.state = 2
        self.path, self.cls = c.path, c
        if c.generic is not None and c.generic.name == "cs_Json":
            self.json_class(c)
        for k, tn in enumerate(c.node.bases if c.node is not None else []):
            t = self.type(tn)
            if t.kind == "iface":
                c.interfaces.append(t.info)
            elif t.kind == "list":      # IEnumerable<T>: what counts here is that it has GetEnumerator()
                pass
            elif t.kind == "class" and k == 0 and not c.iface:
                c.base = t.info
                b = c.base
                while b is not None:
                    if b is c:
                        self.err("%s extends itself" % c.name, c.node)
                    b = b.base
            elif t is OBJECT and k == 0 and not c.iface:
                pass
            elif c.iface:
                self.err("the interface %s can extend interfaces only, and %s is none" % (c.name, t), c.node)
            elif t.kind == "class":
                self.err("%s has one base class, and it comes first: %s is a second one" % (c.name, t), c.node)
            else:
                self.err("%s cannot extend %s: that is no class" % (c.name, t), c.node)
        if c.iface and c in c.all_interfaces():
            self.err("the interface %s extends itself" % c.name, c.node)
        if c.base is not None:
            self.resolve_class(c.base)
        for i in c.interfaces:
            self.resolve_class(i)
        self.path, self.cls = c.path, c
        self.members(c)
        if not c.iface:
            self.implement(c)
        self.order.append(c)
        self.work += 1

    def implement(self, c):
        """Class c names interfaces: each of their methods must be there, and gets a function of the
        interface's name that calls it (csrt.cpp: every object has a slot for every interface method)."""
        done = c.base.all_interfaces() if c.base is not None else []
        for i in c.all_interfaces():
            if i in done:
                continue
            for im in [m for group in i.methods.values() for m in group]:
                what = "%s.%s" % (i.name, im.name.replace("get_", "").replace("set_", ""))
                args = ", ".join(self.arg_names(im))
                if im.kind in ("get", "set"):
                    p = c.prop(im.name[4:])
                    f = c.field(im.name[4:]) if p is None else None
                    if p is None and (f is None or f.static):
                        self.err("%s names the interface %s and has no property %s" % (c.name, i.name, im.name[4:]), c.node)
                    t = p.t if p is not None else f.t
                    if t is not (im.ret if im.kind == "get" else im.params[0].t) or (p is not None and p.static):
                        self.err("%s.%s is not what %s asks for" % (c.name, im.name[4:], what), c.node)
                    place = f if f is not None else p.field
                    if place is not None and im.kind == "get":
                        body = "return %s;" % self.result(self.at("this->" + place.cname, t))
                    elif place is not None:
                        body = "%s;" % self.put("this->" + place.cname, self.at("(*cs_a_value)" if t.big else "value", t))
                    else:
                        acc = p.get if im.kind == "get" else p.set
                        if acc is None:
                            self.err("%s.%s has no %s, which %s asks for" % (c.name, im.name[4:], im.kind, what), c.node)
                        self.need_impl(c, acc)
                        body = "%sthis->%s(%s);" % ("return " if im.kind == "get" else "", acc.cname, args)
                else:
                    impl = next((m for m in c.method_group(im.name) if not m.static and m.sig() == im.sig()), None)
                    if impl is None:
                        self.err("%s names the interface %s and has no method %s(%s)"
                                 % (c.name, i.name, im.name, ", ".join(str(p.t) for p in im.params)), c.node)
                    if impl.ret is not im.ret:
                        self.err("%s.%s gives %s %s, and %s asks for %s %s"
                                 % (c.name, im.name, self.a(impl.ret), impl.ret, what, self.a(im.ret), im.ret), c.node)
                    self.need_impl(c, impl)
                    body = "%sthis->%s(%s);" % ("" if im.ret is VOID else "return ", impl.cname, args)
                c.thunks.append((im, body))

    def type(self, tn):
        name = tn.name
        binds = self.binds_now()
        qual = getattr(tn, "qual", None)
        other = self.alias(name) if not tn.args and not qual and name not in binds else None
        if other is not None and other[0] == "type":    # using Name = Type;
            t = other[1]
        elif name in binds and not tn.args and not qual:   # a type parameter that stands for something here
            t = binds[name]
        elif name in NOT_YET:
            self.err(NOT_YET[name], tn)
        elif name == "List":
            if len(tn.args) != 1:
                self.err("List<T> takes one type", tn)
            t = list_of(self.type(tn.args[0]))
        elif name in ENUMERABLE and len(tn.args) == 1:  # "something to go through": a List here
            t = list_of(self.type(tn.args[0]))
        elif name in ("Task", "ValueTask") and len(tn.args) <= 1:
            t = self.task_of(self.type(tn.args[0]) if tn.args else VOID)
        elif name == "Nullable" and len(tn.args) == 1:
            t = self.nullable_of(self.type(tn.args[0]), tn)
        elif (name, len(tn.args)) in self.generics:
            self.see(name, self.generics[(name, len(tn.args))].node.namespace, tn)
            t = self.instance(self.generics[(name, len(tn.args))], [self.type(a) for a in tn.args], tn)
            if getattr(tn, "names", None):      # (int x, int y): Item1 and Item2 under names of their own
                t = self.named_tuple(t, tn.names)
        elif tn.args:
            self.err("there is no %s<...> with %d type%s (or not yet)" % (name, len(tn.args), "" if len(tn.args) == 1 else "s"), tn)
        elif name in self.classes:
            self.see(name, self.classes[name].namespace, tn)
            t = self.cls_type(self.classes[name])
        elif name in self.enums:
            self.see(name, self.enums[name].namespace, tn)
            t = self.enums[name].t
        elif name in self.delegates:
            d = self.delegates[name]
            self.see(name, d[0].namespace, tn)
            if d[1] is None:
                d[1] = self.delegate_type(d[0], name, {}, d[2])
            t = d[1]
        elif name in PRIMS:
            if name in BUILTIN_NS:
                self.see(name, BUILTIN_NS[name], tn)
            t = PRIMS[name]
        elif name == "var":
            self.err("var needs a value to take its type from", tn)
        elif any(key[0] == name for key in self.generics):
            self.err("%s needs its type%s between < >" % (name, "" if len([k for k in self.generics if k[0] == name]) else "s"), tn)
        else:
            if qual:
                self.space_of(qual, tn)         # (says so if what is in front is no namespace at all)
            self.err("there is no type %s (or not yet)" % ".".join((qual or []) + [name]), tn)
        if getattr(tn, "nullable", False) and (not t.is_ref() or t.is_struct()) and t is not VOID:
            t = self.nullable_of(t, tn)     # int?: a number or null
        if tn.rank and t is VOID:
            self.err("an array of void", tn)
        for _ in range(tn.rank):
            t = array_of(t)
        return t

    def named_tuple(self, t, names):
        key = (t, tuple(names))
        if key not in self.tuples:
            self.tuples[key] = T("class", t.name, info=t.info)
            self.tuples[key].names = list(names)
        return self.tuples[key]

    def tuple_of(self, types, names, node):
        """The type of a tuple with parts of these types."""
        g = self.generics.get(("ValueTuple", len(types)))
        if g is None:
            self.err("a tuple of %d parts is not supported: 2 to 5 are" % len(types), node)
        t = self.instance(g, list(types), node)
        return self.named_tuple(t, names) if names and any(names) else t

    def box_type(self, t):
        """The class whose objects hold a value of type t where an object is asked for."""
        return self.instance(self.generics[("cs_Box", 1)], [t], None)

    def nullable_of(self, t, node=None):
        """t?: a t that may be missing. It is a reference to a box with the value, or null."""
        if t.kind == "nullable":
            return t
        if (t.is_ref() and not t.is_struct()) or t.kind == "task":
            self.err("%s? where %s is no number: a reference can be null as it is" % (t, t), node)
        if t not in self.nullables:
            box = self.box_type(t)
            self.nullables[t] = T("nullable", "%s?" % t, elem=t, info=box.info)
        return self.nullables[t]

    def task_of(self, t):
        """Task<T>: what an async method gives. Here such a method runs to its end when called, so the
        task is the value itself."""
        if t not in self.tasks:
            self.tasks[t] = T("task", "Task<%s>" % t if t is not VOID else "Task", elem=t, cpp=t.ctype(), big=t.big)
        return self.tasks[t]

    # ---- variables of a method ----
    def lookup(self, name):
        for scope in reversed(self.scopes):
            if name in scope:
                return scope[name]
        if self.lam is not None:        # a variable of the method the lambda was written in
            return self.outer_lookup(name)
        return None

    def declare(self, name, t, node, const=None):
        if any(name in sc for sc in self.scopes):       # (a lambda's own names may hide those around it)
            self.err("%s is declared already" % name, node)
        cname = self.cpp(name)
        if name in self.classes or name in self.enums:
            cname = name + "_"
        loc = Local(name, t, cname, const)
        loc.boxed = const is None and name in self.boxed
        if t is INT and const is None and not loc.boxed and (name, id(node)) in (self.narrow or {}):
            loc.rng = self.narrow[(name, id(node))]
        self.scopes[-1][name] = loc
        return loc

    def hoist(self, name, t, node):
        """A variable declared inside an expression (out int n, is Class c): declared in front of the statement."""
        old = self.scopes[-1].get(name)
        if old is not None and old.t is t and old.const is None and old.func is None:
            return old
        if old is not None:
            self.err("%s is declared already" % name, node)
        outer = self.lookup(name)
        if outer is not None and (self.lam is None or name in [n for sc in self.scopes for n in sc]):
            if outer.t is t and outer.const is None and outer.func is None:
                return outer            # (if (a is T x) ... else if (b is T x): one variable does for both)
            self.err("%s is declared already" % name, node)
        self.nhidden += 1
        loc = Local(name, t, "%s_%d" % (self.cpp(name), self.nhidden))
        loc.boxed = name in self.boxed
        self.scopes[-1][name] = loc
        self.pre += [line.strip() for line in self.decl_lines(loc, t, None, "")]
        return loc

    def var_place(self, loc):
        """The C++ for the variable loc itself: what can be assigned to."""
        if loc.boxed:
            return "%s->v" % loc.cname
        if loc.ptr:
            return "(*%s)" % loc.cname
        return loc.cname

    # ---- what the file declares ----
    def declare_types(self):
        for unit, _ in self.sources:
            for node in unit.types:
                if node.kind == "class" and (node.is_record or any(
                        m.kind == "method" and m.name in ("Equals", "GetHashCode") and "override" in m.mods
                        for m in node.members)):
                    self.virtual_eq = True
        if self.libunit is not None:
            self.add_file(self.libunit, self.lib_path, "prelude")
            self.declare_unit(self.libunit, "prelude", self.lib_path)
        for unit, path in self.sources:
            if path in self.files:
                raise CsError("the file is named twice", 0, path)
            self.add_file(unit, path, "program")
            self.declare_unit(unit, "program", path)
        for unit, path in self.libs:    # the projects the program's project refers to: libraries
            if path in self.files:
                raise CsError("the file is in the program and in a project it refers to", 0, path)
            if unit.stmts:
                raise CsError("a project that another one refers to is a library, and a library holds types: "
                              "statements outside a class belong to the program", unit.stmts[0].line, path)
            self.add_file(unit, path, "library")
            self.declare_unit(unit, "library", path)
            if "try" in getattr(unit, "flags", ()):
                self.has_try = True
        self.read_usings()              # (they may bring libraries in: more files, declared as they come)
        self.path = self.user_path
        if self.unit.stmts:
            if "Program" in self.classes and not self.classes["Program"].lib:
                self.err("statements outside a class are the Main of a class Program: there cannot be a second Program",
                         self.classes["Program"].node)
            self.classes["Program"] = ClassInfo("Program", None)
            self.classes["Program"].path = self.user_path
        for i, c in enumerate(self.classes.values()):
            c.id = i + 1
            c.cname = self.cpp(c.name)
            self.cnames.add(c.cname)
        self.next_id = len(self.classes)

    def declare_unit(self, unit, kind, path):
        """The types a file declares. kind: "prelude" (the library that is built in), "program", or
        "library" (a file a using line brought in). Of the last two a type may take the place of one of
        the prelude; among themselves they must differ."""
        lib = kind == "prelude"
        lazy = kind != "program"        # compiled when the program names it
        self.path = path
        for node in unit.types:
            name = node.name
            arity = len(getattr(node, "tparams", ()))
            if node.kind == "delegate" and not arity:
                self.drop(name, lib, node)
                self.delegates[name] = [node, None, path]
                self.delegates[name].append(lib)
                continue
            if arity:               # a generic class, interface or delegate: made when it is used
                old = self.generics.get((name, arity))
                if old is not None and (lib or not old.lib):
                    self.twice(name, node, old)
                g = self.generics[(name, arity)] = Generic(name, node, lib, path)
                g.lazy = lazy
                self.note_extensions(g, node)
                continue
            old = self.classes.get(name)
            if old is not None and node.kind == "class" and old.lib == lib and old.node is not None \
                    and "partial" in node.mods and "partial" in old.node.mods and old.lazy == lazy:
                for mem in node.members:                # partial class: its parts are one class, each
                    mem.srcpath = path                  # member read with its own file's using lines
                old.node.members += node.members
                old.node.bases += node.bases
                old.node.mods |= node.mods
                self.note_extensions(old, node)
                continue
            self.drop(name, lib, node)
            if name in TAKEN_TYPES or name in PRIMS:
                self.err("%s is the name of something the system has: call the class something else" % name, node)
            if node.kind == "enum":
                self.enums[name] = EnumInfo(name, node, node.namespace)
                self.enums[name].lib, self.enums[name].path = lib, path
            else:
                c = self.classes[name] = ClassInfo(name, node, node.namespace)
                c.lib, c.path, c.iface, c.struct, c.lazy = lib, path, node.iface, node.struct, lazy
                self.note_extensions(c, node)

    def twice(self, name, node, old):
        """Two types of one name, neither of them the prelude's. old: the first one (a ClassInfo, an
        EnumInfo, a Generic, or the list a delegate is kept as)."""
        other = old[2] if isinstance(old, list) else old.path
        if other and other != self.path:
            here, there = self.files.get(self.path), self.files.get(other)
            lib = "the library " if there is not None and there.kind == "library" else ""
            if here is not None and here.kind == "library" and there is not None and there.kind == "program":
                lib = "the library "        # said where the program has it: that is the file to change
                node = old[0] if isinstance(old, list) else old.node
                self.path, other = other, self.path
            self.err("%s is declared twice: here and in %s%s (the names of types are one space here, whatever "
                     "namespaces they are in)" % (name, lib, os.path.basename(other)), node)
        self.err("%s is declared twice" % name, node)

    def drop(self, name, lib, node):
        """A new type called name: it may take the place of one of the library, and of nothing else."""
        old = self.classes.get(name) or self.enums.get(name) or self.delegates.get(name)
        if old is None:
            return
        old_lib = old[3] if isinstance(old, list) else old.lib
        if lib or not old_lib:
            self.twice(name, node, old)
        self.classes.pop(name, None)        # the program's own class takes the place of the library's
        self.enums.pop(name, None)
        self.delegates.pop(name, None)

    def note_extensions(self, c, node):
        """Remember which classes hold methods written with "this" in front of their first parameter."""
        if node.kind != "class":
            return
        for n in node.members:
            if n.kind == "method" and n.params and n.params[0].is_this:
                if isinstance(c, Generic):
                    self.err("an extension method belongs in a static class that is not generic", n)
                self.ext_classes.setdefault(n.name, [])
                if c not in self.ext_classes[n.name]:
                    self.ext_classes[n.name].append(c)

    def resolve(self):
        for e in self.enums.values():
            self.path = e.path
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
        self.path = self.user_path
        self.cls = None
        for c in list(self.classes.values()):   # the program's own classes, all of them; a library's when named
            if not c.lazy:
                self.cls_type(c)
        for c in list(self.order):
            if not c.lazy:
                for f in c.fields.values():
                    if f.is_const:
                        self.const_value(f)

    # ---- what ranges.py asks: the types it cannot find in the method itself ----
    OTHER = object()                    # a declared type that is no number: not var, never an int

    def prim_type(self, tn):
        """The type a local is declared with, as far as ranges.py needs it: a number type, an array of
        them, OTHER, or None for var. Only names that mean the same everywhere are looked at."""
        if tn is None:
            return None
        if getattr(tn, "args", None) or getattr(tn, "qual", None) or tn.name not in PRIMS:
            return self.OTHER
        if tn.name in self.binds_now() or self.alias(tn.name) is not None:
            return self.OTHER
        t = PRIMS[tn.name]
        for _ in range(getattr(tn, "rank", 0) or 0):
            t = array_of(t)
        return t

    def ext_type(self, n):
        """(type, constant) of a name or member that is not a variable of the method: fields of this
        class (and constants of any), a cast; None when not known."""
        if n.kind == "cast":
            t = self.prim_type(n.type)
            return (t, None) if t is not self.OTHER else None
        f = None
        if n.kind == "name" and self.cls is not None:
            if self.lookup(n.name) is not None:
                return None             # (a parameter: the method's own)
            f = self.cls.field(n.name)
        elif n.kind == "member" and n.obj.kind == "this" and self.cls is not None:
            f = self.cls.field(n.name)
        elif n.kind == "member" and n.obj.kind == "name" and self.lookup(n.obj.name) is None \
                and (self.cls is None or self.cls.field(n.obj.name) is None):
            c = self.classes.get(n.obj.name)
            if c is not None and not getattr(c, "generic", False):
                f = c.field(n.name)
        if f is None or not isinstance(f.t, T):
            return None
        if getattr(f, "is_const", False):
            return (f.t, self.const_value(f) if f.t is not DECIMAL else None)
        return (f.t, None)

    def const_value(self, f):
        if f.const is None:
            if getattr(f, "busy", False):
                self.err("the constant %s is defined by itself" % f.name, f.init)
            f.busy = True
            saved = self.cls, self.fn, self.scopes, self.path
            self.cls, self.fn, self.scopes, self.path = f.cls, Method("const", f.cls, [], VOID, static=True), [{}], \
                getattr(f, "srcpath", None) or f.cls.path
            v = self.conv(self.value(f.init, f.t), f.t, f.init, what="the value of %s" % f.name)
            self.cls, self.fn, self.scopes, self.path = saved
            if v.const is None:
                self.err("the value of the constant %s must be known when the program is compiled" % f.name, f.init)
            f.const = v.const
        return f.const

    def params_of(self, nodes, what):
        """The parameters of a method as declared: [Param]"""
        out = []
        for p in nodes:
            q = Param(p.name, self.type(p.type), p.mode)
            q.cname = self.cpp(p.name)
            if q.t is VOID:
                self.err("a parameter of type void", p)
            q.default, q.is_params, q.is_this = p.default, p.is_params, p.is_this
            if q.is_params and q.t.kind != "array":
                self.err("params needs an array: params %s[] %s" % (q.t, p.name), p)
            if q.t.kind == "task":
                self.err("a parameter of type Task is not supported: await the call and hand over its result", p)
            out.append(q)
        return out

    def members(self, c):
        if c.node is None:              # the statements at the top of the file
            gives = []                  # "return 3;" among them: the program's status, and Main gives an int

            def see(x):
                if x.kind in ("lambda", "localfunc"):
                    return False
                if x.kind == "return" and x.e is not None:
                    gives.append(x)
            walk(self.unit.stmts, see)
            m = Method("Main", c, [Param("args", array_of(STRING))], INT if gives else VOID, static=True)
            m.body = Node("block", 1, stmts=self.unit.stmts + ([Node("return", self.unit.stmts[-1].line,
                                                                     e=Node("int", 1, value=0, suffix=""))]
                                                               if gives else []))
            m.cname = "Program__Main"
            m.line = 1
            m.toplevel = True
            c.methods["Main"] = [m]
            c.static = True
            return
        mods = c.node.mods
        c.abstract, c.static = "abstract" in mods or c.iface, "static" in mods
        c.record = bool(getattr(c.node, "is_record", False))
        self.synthesize(c)
        inits = False
        for n in c.node.members:
            self.path = getattr(n, "srcpath", None) or c.path
            static = "static" in n.mods or c.static
            virtual = bool(n.mods & {"virtual", "override", "abstract"})
            if c.iface:                 # what an interface holds: methods and properties without a body
                if n.kind not in ("method", "prop") or static:
                    self.err("an interface holds methods and properties, nothing static and no fields", n)
                if n.kind == "method" and (n.body is not None or n.expr is not None) or \
                        n.kind == "prop" and not n.auto:
                    self.err("a method with a body in an interface is not supported", n)
                n.mods = n.mods | {"abstract"}
                virtual = True
            indexer = n.kind == "prop" and n.index is not None
            if n.kind in ("field", "prop", "method") and not indexer and (
                    n.name in c.fields or n.name in c.props or (n.kind != "method" and n.name in c.methods)):
                self.err("%s.%s is declared twice" % (c.name, n.name), n)
            if n.kind == "field" or (n.kind == "prop" and n.auto and not virtual and not indexer):
                t = self.type(n.type)
                if t is VOID or t.kind == "task":
                    self.err("a field of type %s" % t, n)
                f = Field(n.name, t, c, static, init=n.init, line=n.line)
                f.srcpath = self.path
                f.is_const = n.kind == "field" and n.const and t is not DECIMAL     # (a const decimal: a static field)
                if f.is_const and not (t.kind in ("prim", "enum") or t is STRING):
                    self.err("a constant is a number, a character, a bool or a string", n)
                f.cname = "%s__%s" % (c.cname, n.name) if static else self.cpp(n.name)
                c.fields[n.name] = f
                inits = inits or ((n.init is not None or t.is_struct()) and not static)
            elif n.kind == "prop":
                t = self.type(n.type)
                p = Prop(n.name, t, c, static)
                index = self.params_of(n.index, n) if indexer else []
                backing = None
                if n.auto and indexer:
                    self.err("an indexer needs get and set written out", n)
                if n.auto and "abstract" not in n.mods:         # virtual and automatic: a field behind two methods
                    backing = Field("cs_" + n.name, t, c, static, init=n.init, line=n.line)
                    backing.srcpath = self.path
                    backing.cname = "cs_f_" + n.name
                    c.fields[backing.name] = backing
                    inits = inits or n.init is not None
                elif n.init is not None:
                    self.err("only a property with { get; set; } can have a value at its declaration", n)
                for which, acc in (("get", n.get), ("set", n.set)):
                    if acc is None:
                        continue
                    params = list(index) + ([] if which == "get" else [Param("value", t)])
                    m = Method("%s_%s" % (which, n.name), c, params, t if which == "get" else VOID, static, virtual,
                               "abstract" in n.mods, "override" in n.mods, node=acc, kind=which)
                    m.body, m.expr, m.backing = acc.body, acc.expr, backing
                    m.line = acc.line
                    c.methods.setdefault(m.name, []).append(m)
                    setattr(p, which, m)
                if indexer:
                    p.index = index
                    c.indexers.append(p)
                else:
                    c.props[n.name] = p
            elif n.kind == "method" and n.tparams:     # a generic method: made when it is called
                if virtual:
                    self.err("a generic method cannot be virtual here", n)
                stem = "%s__%s" % (c.cname, n.name) if static else self.cpp(n.name)
                c.gmethods.setdefault(n.name, []).append(GMethod(n.name, c, n, static, stem))
            elif n.kind == "method":
                m = Method(n.name, c, self.params_of(n.params, n), self.type(n.type), static, virtual,
                           "abstract" in n.mods, "override" in n.mods, node=n)
                m.body, m.expr = n.body, n.expr
                m.line = n.line
                m.ext = bool(n.params) and n.params[0].is_this
                m.is_async = "async" in n.mods
                if m.is_async and m.ret.kind != "task" and m.ret is not VOID:
                    self.err("an async method gives a Task, a Task<T> or nothing", n)
                if n.op is not None and not static:
                    self.err("an operator is static", n)
                if "extern" in n.mods:
                    m.extern = self.extern_of(n, m)
                elif m.abstract and not c.abstract:
                    self.err("%s is abstract, so the class %s must be abstract too" % (n.name, c.name), n)
                elif m.body is None and m.expr is None and not m.abstract:
                    self.err("%s needs a body" % n.name, n)
                if any(o.sig() == m.sig() and (n.op not in ("implicit", "explicit") or o.ret is m.ret)
                       for o in c.methods.get(n.name, [])):         # (conversions may differ in what they give)
                    self.err("%s.%s is declared twice with the same parameters" % (c.name, n.name), n)
                c.methods.setdefault(n.name, []).append(m)
            elif n.kind == "sctor":
                if n.params:
                    self.err("a static constructor takes no parameters", n)
                c.sctor = n
            elif n.kind == "ctor":
                m = Method(c.name, c, self.params_of(n.params, n), self.cls_type(c), node=n, kind="ctor")
                m.body, m.chain = n.body, n.chain
                m.cname = "cs_ctor_%s%s" % (c.cname, "_%d" % (len(c.ctors) + 1) if c.ctors else "")
                c.ctors.append(m)
        self.path = c.path
        for name, group in c.methods.items():
            for m in group:
                self.name_method(c, m)
        c.trivial = not c.ctors and not inits and (c.base is None or (c.base.trivial and not c.base.ctors))
        c.plain = not inits             # (a struct: new S is all there is to its zero value)
        c.implicit = None
        if (not c.ctors and not c.trivial) or (c.struct and inits and not any(not m.params for m in c.ctors)):
            m = Method(c.name, c, [], self.cls_type(c), kind="ctor")
            m.body = Node("block", c.node.line, stmts=[])
            m.cname = "cs_ctor_%s" % c.cname
            m.line = c.node.line
            c.implicit = m

    def extern_of(self, n, m):
        """[DllImport("libc")] static extern int open(string path, int flags): a routine of the C library.
        -> its name there."""
        entry = n.name
        found = False
        for name, args in n.attrs:
            if name in ("DllImport", "DllImportAttribute", "LibraryImport"):
                found = True
                for key, e in args:
                    if key == "EntryPoint" and e.kind == "str":
                        entry = e.value
                    elif key is None and e.kind == "str" and e.value.endswith(".h") and e.value not in self.includes:
                        self.includes.append(e.value)   # a header of the SDK (or one beside the program)
        for q in m.params:
            if q.t.big or q.t.is_cls() or q.t.kind in ("list", "delegate", "nullable"):
                self.err("an extern method takes numbers of up to 32 bits, strings and arrays of them: C knows nothing "
                         "of %s %s" % (self.a(q.t), q.t), n)
        if m.ret.big or m.ret.is_cls() or m.ret.kind in ("list", "delegate", "nullable") or \
                (m.ret.kind == "array" and not entry.startswith("cs_")):        # (the runtime's own make arrays)
            self.err("an extern method gives a number of up to 32 bits, a string or nothing", n)
        if not found:
            self.err("extern needs [DllImport(\"libc\")] in front: it names a routine of the C library", n)
        if not m.static:
            self.err("an extern method is static", n)
        return entry

    def default_ctor(self, c):
        return self.need(c.implicit).cname

    def name_method(self, c, m):
        """What the method is called in C++; an override takes the name of what it overrides."""
        name = m.name
        if c.iface:                     # a slot every object has
            before = len([o for o in c.methods[name] if o.cname is not None])
            m.cname = "cs_i%d_%s%s" % (c.id, name, "_%d" % (before + 1) if before else "")
            m.virtual = m.abstract = True
            return
        base_group = c.base.method_group(name) if c.base is not None else []
        if name == "ToString" and not m.params and not m.static and (m.override or not base_group):
            if not m.override:
                self.err("ToString() needs override in front: every class has one already", m.node)
            if m.ret is not STRING:
                self.err("ToString() gives a string", m.node)
            m.cname, m.virtual = "ToString", True
            c.has_tostring = True
            return
        if name == "GetHashCode" and m.override and not m.params and not m.static:
            if m.ret is not INT:
                self.err("GetHashCode() gives an int", m.node)
            m.cname, m.virtual = "GetHashCode", True
            return
        if name == "Equals" and m.override and not m.static and len(m.params) == 1 and m.params[0].t is OBJECT:
            if m.ret is not BOOL:
                self.err("Equals(object) gives a bool", m.node)
            m.cname, m.virtual = "Equals", True
            return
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
        plain = name
        if name.startswith("op_"):      # an operator: its sign spelled out
            words = {"+": "add", "-": "sub", "*": "mul", "/": "div", "%": "mod", "==": "eq", "!=": "ne", "<": "lt",
                     ">": "gt", "<=": "le", ">=": "ge", "!": "not", "~": "inv", "++": "inc", "--": "dec", "&": "and",
                     "|": "or", "^": "xor", "<<": "shl", ">>": "shr"}
            plain = "op_" + words.get(name[3:], name[3:])
        if getattr(m, "extern", None):
            m.cname = m.extern          # the C library's own routine
            m.compiled = m.needed = True
            return
        stem = "%s__%s" % (c.cname, plain) if m.static else self.cpp(plain)     # (Class_name is what the C++ compiler
                                                                                # calls a member function in assembler)
        m.cname = stem if not before else "%s_%d" % (stem, before + 1)

    # ---- statements ----
    def block_lines(self, stmts, ind):
        self.scopes.append({})
        for st in stmts:                # the functions declared in the block can be called from all of it
            if st.kind == "localfunc":
                if self.lookup(st.name) is not None:
                    self.err("%s is declared already" % st.name, st)
                loc = Local(st.name, VOID, st.name)
                loc.func = LocalFn(st)
                self.scopes[-1][st.name] = loc
        out = []
        for st in stmts:
            out += self.stmt(st, ind)
        out += self.forget(self.scopes[-1], ind, stmts)
        self.scopes.pop()
        return out

    def forget(self, scope, ind, stmts=()):
        """A block of Main ends: its variables that are references are set to null. Main's variables
        live as long as the program does, the collector takes what a variable holds for alive, and so
        what a block that is over still pointed at (an answer, an exception that was caught) would
        stay in a heap that has no room for it. Elsewhere a method returns, and its variables with it."""
        if not self.main_at or len(self.scopes) <= self.main_at or \
                (stmts and stmts[-1].kind in ("return", "throw", "break", "continue")):
            return []
        return ["%s%s = 0;" % (ind, loc.cname) for loc in scope.values()
                if loc.func is None and not loc.param and not loc.boxed and not loc.ptr and loc.const is None
                and loc.t.kind != "task" and loc.t.is_ref()]

    def stmt(self, n, ind):
        self.free = dict((k, list(v)) for k, v in self.temps.items())
        self.pre = []
        self.assigned = set()           # the variables of the method this statement assigns to
        out = getattr(self, "s_" + n.kind)(n, ind)
        return self.lined(out, n)

    def lined(self, out, n):
        """The C++ lines of the statement (or => expression) n, with its C# line for the map (lcc.py)."""
        if out and getattr(n, "line", 0) and self.path:
            out = ['#line %d "%s"' % (n.line, os.path.abspath(self.path))] + out + ["#line 0"]
        return out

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

    def loop_body(self, n, ind):
        """The body of a loop: break and continue inside it mean this loop."""
        self.loop_depth += 1
        self.brk_depth += 1
        out = self.body_of(n, ind)
        self.loop_depth -= 1
        self.brk_depth -= 1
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

    def s_uncheckedblock(self, n, ind):
        saved = getattr(self, "unchecked", False)
        self.unchecked = True
        out = self.s_block(n.body, ind)
        self.unchecked = saved
        return out

    def s_expr(self, n, ind):
        e = n.e
        while e.kind == "paren":
            e = e.e
        if e.kind not in ("call", "assign", "incdec", "newobj", "discard", "await", "nullcond"):
            self.err("only a call, an assignment, ++ and -- and new can stand as a statement", n)
        self.as_stmt = e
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
                out += self.decl_lines(loc, declared, None, ind)
                continue
            v = self.value(init, declared)
            t = declared
            if t is None:
                if v.t is NULL or v.t is VOID:
                    self.err("var %s: the value has no type to take" % name, n)
                t = v.t
            v = self.conv(v, t, init, what="the value of %s" % name)
            if n.const and t is not DECIMAL:        # (a const decimal is a variable nobody changes)
                if v.const is None:
                    self.err("the value of the constant %s must be known when the program is compiled" % name, init)
                self.declare(name, t, n, const=v.const)
                continue
            if t is VOID or t.kind == "task" and t.elem is VOID:
                self.err("%s: the value has no type a variable can have (await the call)" % name, n)
            out += self.take_pre(ind)
            loc = self.declare(name, t, n)
            out += self.decl_lines(loc, t, v, ind)
        return out

    def s_if(self, n, ind):
        c = self.cond(n.cond, "if")
        out = self.take_pre(ind) + ["%sif (%s) {" % (ind, c)] + self.body_of(n.then, ind)
        if n.other is not None:
            out += [ind + "} else {"] + self.body_of(n.other, ind)
        return out + [ind + "}"]

    def s_while(self, n, ind):
        c = self.cond(n.cond, "while")
        return self.take_pre(ind) + ["%swhile (%s) {" % (ind, c)] + self.loop_body(n.body, ind) + [ind + "}"]

    def s_do(self, n, ind):
        self.scopes.append({})
        body = self.loop_body(n.body, ind)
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
            self.as_stmt = e
            v = self.expr(e)
            steps.append(v.code)
        out += self.take_pre(in2)
        out.append("%sfor (; %s; %s) {" % (in2, c, ", ".join(steps)))
        out += self.loop_body(n.body, in2)
        out += [in2 + "}", ind + "}"]
        self.scopes.pop()
        return out

    def s_foreach(self, n, ind):
        v = self.value(n.e)
        t = v.t
        line = n.line
        if n.names is not None:         # foreach (var (key, value) in pairs): the parts of each element
            et = self.elem_of(t)
            if et is None or not et.is_cls():
                self.err("foreach (var (a, b) in ...) takes pairs apart, and these are no pairs", n)
            has = lambda name: et.info.prop(name) is not None or et.info.field(name) is not None
            if len(n.names) == 2 and has("Key") and has("Value"):
                parts = ["Key", "Value"]
            else:
                parts = ["Item%d" % (k + 1) for k in range(len(n.names))]
            self.nhidden += 1
            d = "cs_d%d" % self.nhidden
            decls = [Node("local", line, type=None, const=False,
                          decls=[(name, Node("member", line, obj=Node("name", line, name=d, targs=None), name=part, targs=None), line)])
                     for name, part in zip(n.names, parts) if name != "_"]
            return self.s_foreach(Node("foreach", line, type=None, name=d, names=None, e=Node("raw", line, val=v),
                                       body=Node("block", line, stmts=decls + [n.body])), ind)
        if t.is_cls():
            return self.foreach_class(n, v, ind)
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
        v = self.nn(v)
        out = self.take_pre(ind) + [ind + "{", "%s%s cs_a%d = %s;" % (in2, t.ctype(), k, v.code), "%sunsigned cs_i%d;" % (in2, k)]
        if t.kind == "list":
            limit = "cs_a%d->count" % k
            item = "(*(%s *)(cs_a%d->items + (cs_i%d << %d)))" % (elem.ctype(), k, k, elem.shift())
        else:
            out.append("%sunsigned cs_n%d = ((unsigned *)cs_a%d)[-1];" % (in2, k, k))
            limit = "cs_n%d" % k
            item = "cs_a%d[cs_i%d]" % (k, k)
        self.scopes.append({})
        loc = self.declare(n.name, vt, n)
        iv = self.conv(self.at(item, elem, lval=False), vt, n, explicit=True, what="the element")
        out.append("%sfor (cs_i%d = 0; cs_i%d < %s; cs_i%d++) {" % (in2, k, k, limit, k))
        out += self.decl_lines(loc, vt, iv, in3)
        out += self.loop_body(n.body, in2)
        self.scopes.pop()
        return out + [in2 + "}", ind + "}"]

    def s_switch(self, n, ind):
        v = self.value(n.e)
        t = v.t
        in2 = ind + "    "
        out = []
        plain = t is STRING or t.is_small() or t.kind == "enum" or t is BOOL
        if not plain or any(lab is not None and lab.kind == "pattern" for labels, stmts, line in n.sections for lab in labels):
            return self.switch_general(n, v, ind)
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
            if not (t.is_small() or t.kind == "enum" or t is BOOL):
                self.err("switch works on numbers of up to 32 bits, characters, enums and strings, not on %s %s"
                         % (self.a(t), t), n)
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
            self.brk_depth += 1
            out += self.block_lines(stmts, in2)
            self.brk_depth -= 1
            out.append(ind + "}")
        return out + [ind + "}"]

    def leave(self, regions, ind):
        """The lines that leave these trys, the innermost first: each handler comes off the chain,
        each finally block runs."""
        out = []
        saved = self.regions
        for r in reversed(regions):
            out.append("%scs_trys = %s.up;" % (ind, r.handler))
            if r.final is not None:
                self.regions = saved[:saved.index(r)]
                out += [ind + "{"] + self.block_lines(r.final.stmts, ind + "    ") + [ind + "}"]
        self.regions = saved
        return out

    def s_break(self, n, ind):
        inside = [r for r in self.regions if r.brk == self.brk_depth]
        if any(r.handler is None for r in inside):
            self.err("break cannot leave a finally block", n)
        return self.leave(inside, ind) + [ind + "break;"]

    def s_continue(self, n, ind):
        inside = [r for r in self.regions if r.loop == self.loop_depth]
        if any(r.handler is None for r in inside):
            self.err("continue cannot leave a finally block", n)
        return self.leave(inside, ind) + [ind + "continue;"]

    def s_return(self, n, ind):
        fn = self.fn
        if getattr(fn, "probing", False):       # a lambda that is looked at to see what it gives
            if n.e is not None:
                v = self.value(n.e)
                if fn.found is None and v.t is not NULL:
                    fn.found = v.t
            return []
        if any(r.handler is None for r in self.regions):
            self.err("return cannot leave a finally block", n)
        if fn.kind == "ctor":
            if n.e is not None:
                self.err("a constructor returns nothing", n)
            return self.leave(self.regions, ind) + [ind + "return this;"]
        ret = self.ret_type(fn)
        if n.e is None:
            if ret is not VOID:
                self.err("%s must return %s %s" % (fn.name, self.a(ret), ret), n)
            return self.leave(self.regions, ind) + [ind + "return;"]
        if ret is VOID:
            if fn.ret.kind == "task":           # return Task.CompletedTask; return OtherAsync();
                v = self.expr(n.e)
                if v.typeinfo is None and v.t.kind == "task" and v.t.elem is VOID:
                    return self.take_pre(ind) + [ind + v.code + ";"] + self.leave(self.regions, ind) + [ind + "return;"]
            self.err("%s returns nothing" % fn.name, n)
        v = self.conv(self.value(n.e, ret), ret, n, what="what is returned")
        if not self.regions:
            return self.take_pre(ind) + ["%sreturn %s;" % (ind, self.result(v))]
        self.nhidden += 1                # the value first, then out of the trys, then back
        r = "cs_r%d" % self.nhidden
        out = self.take_pre(ind) + [ind + "{"]
        if ret.big:
            out += ["%s    %s %s;" % (ind, ret.ctype(), r), "%s    %s;" % (ind, self.put(r, v))]
        else:
            out.append("%s    %s%s%s = %s;" % (ind, ret.ctype(), "" if ret.ctype().endswith("*") else " ", r, v.code))
        kept = self.at(r, ret, lval=False)
        return out + self.leave(self.regions, ind + "    ") + ["%s    return %s;" % (ind, self.result(kept)), ind + "}"]

    def result(self, v):
        """What a method hands back for the value v: a big one goes where the caller said, cs_out.
        A struct that stays behind (a field, a parameter) goes as a copy."""
        if v.t.big:
            return "%s(cs_out, %s)" % (self.mov(v.t), v.code)
        if v.t.is_struct() and not (getattr(v, "local", None) is not None and not getattr(v, "is_param", False)):
            v = self.own(v)
        return v.code

    # ---- try, catch, finally ----
    def exception_class(self, node):
        c = self.classes.get("Exception")
        if c is None:
            self.err("the class Exception is missing", node)
        self.cls_type(c)
        return c

    def s_try(self, n, ind):
        if n.final is not None and n.catches:   # try/catch/finally is try { try/catch } finally
            inner = Node("try", n.line, body=n.body, catches=n.catches, final=None)
            n = Node("try", n.line, body=Node("block", n.line, stmts=[inner]), catches=[], final=n.final)
        self.rt("cs_raise")
        self.nhidden += 1
        k = self.nhidden
        in2, in3, in4 = ind + "    ", ind + "        ", ind + "            "
        h, x = "cs_h%d" % k, "cs_x%d" % k
        out = [ind + "{", "%scs_Try %s;" % (in2, h)]
        if n.final is not None:
            out.append("%schar cs_p%d = 1;" % (in2, k))
            out.append("%sObject *%s;" % (in2, x))
        out.append("%sif (!setjmp(cs_tpush(&%s))) {" % (in2, h))
        self.regions.append(Region(h, n.final, self.brk_depth, self.loop_depth))
        out += self.block_lines(n.body.stmts, in3)
        self.regions.pop()
        out.append("%scs_trys = %s.up;" % (in3, h))
        if n.final is not None:                 # the block runs either way; an exception goes on afterwards
            out += ["%scs_p%d = 0;" % (in3, k), in2 + "}", "%s%s = cs_exc;" % (in2, x)]
            self.regions.append(Region(None, None, self.brk_depth, self.loop_depth))    # (inside a finally block)
            out += [in2 + "{"] + self.block_lines(n.final.stmts, in3) + [in2 + "}"]
            self.regions.pop()
            out += ["%sif (cs_p%d)" % (in2, k), "%scs_raise(%s);" % (in3, x), ind + "}"]
            return out
        exc = self.exception_class(n)
        out += [in2 + "} else {", "%sObject *%s = cs_exc;" % (in3, x)]
        filtered = any(when is not None for ty, name, when, block, line in n.catches)
        if filtered:
            out.append("%schar cs_d%d = 0;" % (in3, k))
        self.need_isa()
        self.catching.append(x)
        closed = False                          # a catch that takes everything: none can follow
        first = True
        for i, (ty, name, when, block, line) in enumerate(n.catches):
            if closed:
                self.err("this catch can never be reached: the one before it takes every exception", block)
            t = self.type(ty) if ty is not None else self.cls_type(exc)
            if t.kind != "class" or not t.info.derives(exc):
                self.err("catch takes a class of exceptions, and %s is none" % t, block)
            every = t.info is exc
            test = "1" if every else "%s->cs_isa(%d)" % (x, t.info.id)
            self.scopes.append({})
            lines = []
            if name is not None:
                if self.lookup(name) is not None:
                    self.err("%s is declared already" % name, block)
                loc = Local(name, t, "cs_c%d_%d" % (k, i))
                loc.boxed = name in self.boxed
                self.scopes[-1][name] = loc
                lines += self.decl_lines(loc, t, Val("(%s)%s" % (t.ctype(), x), t), in4)
            if when is not None:
                self.free = dict((key, list(v)) for key, v in self.temps.items())
                self.pre = []
                c = self.cond(when, "when")
                lines += self.take_pre(in4) + ["%sif (%s) {" % (in4, c), "%s    cs_d%d = 1;" % (in4, k)]
                lines += self.block_lines(block.stmts, in4 + "    ") + [in4 + "}"]
            else:
                if filtered:
                    lines.append("%scs_d%d = 1;" % (in4, k))
                lines += self.block_lines(block.stmts, in4)
                closed = every
            gone = self.forget(self.scopes[-1], in4, block.stmts)
            if self.main_at and (gone or name is None) and not (block.stmts and block.stmts[-1].kind in ("return", "throw", "break", "continue")):
                lines += gone + ["%s%s = 0;" % (in4, x), "%scs_exc = 0;" % in4]     # (what was caught is done with)
            self.scopes.pop()
            if filtered:
                out += ["%sif (!cs_d%d && %s) {" % (in3, k, test)] + lines + [in3 + "}"]
            else:
                out += ["%s%sif (%s) {" % (in3, "" if first else "} else ", test)] + lines
            first = False
        self.catching.pop()
        if filtered:
            out += ["%sif (!cs_d%d)" % (in3, k), "%scs_raise(%s);" % (in4, x)]
        elif closed:
            out.append(in3 + "}")
        else:
            out += [in3 + "} else", "%scs_raise(%s);" % (in4, x)]
        return out + [in2 + "}", ind + "}"]

    def s_using(self, n, ind):
        """using (var x = ...) body: the body, and x.Dispose() whichever way it is left."""
        line = n.line
        if n.decl is not None:
            names = [name for name, init, dline in n.decl.decls]
            first = [n.decl]
        else:
            self.nhidden += 1
            names = ["cs_using%d" % self.nhidden]
            first = [Node("local", line, type=None, decls=[(names[0], n.e, line)], const=False)]
        final = []
        for name in reversed(names):
            ref = Node("name", line, name=name, targs=None)
            call = Node("expr", line, e=Node("call", line, fn=Node("member", line, obj=ref, name="Dispose", targs=None),
                                             args=[]))
            final.append(Node("if", line, cond=Node("isnull", line, e=ref, negated=True), then=call, other=None))
        body = n.body if n.body.kind == "block" else Node("block", line, stmts=[n.body])
        tr = Node("try", line, body=body, catches=[], final=Node("block", line, stmts=final))
        return self.s_block(Node("block", line, stmts=first + [tr]), ind)

    def s_throw(self, n, ind):
        e = n.e
        if e is None:
            if not self.catching:
                self.err("throw; without an exception belongs in a catch block", n)
            return ["%s%s(%s);" % (ind, self.rt("cs_raise"), self.catching[-1])]
        short = e.kind == "newobj" and e.type is not None and not self.has_try and not e.type.args \
            and not e.type.rank and not e.init \
            and e.type.name in self.SHORT_THROW and self.classes.get(e.type.name) is not None \
            and self.classes[e.type.name].lib and len(e.args) <= 1 \
            and not (e.args and e.type.name in ("ArgumentNullException", "ArgumentOutOfRangeException"))
        if not short:
            v = self.thrown(e)
            return self.take_pre(ind) + ["%s%s;" % (ind, v.code)]
        # a program without a single try: the exception ends it, and no object is needed for that
        self.far += 1
        try:
            vals = self.ins(e.args, n, (0, 1), "new " + e.type.name)
            msg = self.conv(vals[0], STRING, n, what="the message").code if vals else "0"
        finally:
            self.far -= 1
        default = self.SHORT_THROW
        kind = self.classes[e.type.name].full_name()[len("System."):-len("Exception")]      # (IO.FileNotFound)
        return self.take_pre(ind) + ['%s%s("%s", %s);' % (ind, self.rt("cs_throw"), kind,
                                                             msg if vals else self.lit(default[e.type.name], True))]

    def thrown(self, e):
        """throw e as C++: a Val that gives nothing."""
        self.far += 1
        try:
            v = self.value(e)
        finally:
            self.far -= 1
        exc = self.exception_class(e)
        if v.t.kind != "class" or not v.t.info.derives(exc):
            self.err("throw takes an exception, and this is %s %s" % (self.a(v.t), v.t), e)
        return Val("%s((Object *)%s)" % (self.rt("cs_raise"), v.code), NEVER, pure=False)

    SHORT_THROW = {"Exception": "Exception of type 'System.Exception' was thrown.",
                   "InvalidOperationException": "Operation is not valid due to the current state of the object.",
                   "ArgumentException": "Value does not fall within the expected range.",
                   "NotImplementedException": "The method or operation is not implemented.",
                   "NotSupportedException": "Specified method is not supported.",
                   "ArgumentNullException": "Value cannot be null.",
                   "ArgumentOutOfRangeException": "Specified argument was out of the range of valid values.",
                   "IndexOutOfRangeException": "Index was outside the bounds of the array.",
                   "FormatException": "One of the identified items was in an invalid format.",
                   "KeyNotFoundException": "The given key was not present in the dictionary.",
                   "FileNotFoundException": "Unable to find the specified file.",
                   "DirectoryNotFoundException": "Attempted to access a path that is not on the disk.",
                   "IOException": "I/O error occurred.",
                   "UnauthorizedAccessException": "Attempted to perform an unauthorized operation."}

    # ---- methods ----
    def function(self, m, header, lines_fn, lam=None, body=None):
        """Compile one function: header, the variables it needs, what lines_fn(indent) gives.
        lam: it is the body of a lambda; body: the code, to see which variables its own lambdas use."""
        if lam is None:
            self.cls = m.cls
        self.push_frame(m, lam)
        try:
            if body is None:
                body = [getattr(m, "body", None), getattr(m, "expr", None)]
                if getattr(m, "chain", None):
                    body.append([e for mode, e in m.chain[1]])
            self.boxed = self.find_boxed(body)
            if self.narrowing:
                self.narrow = ranges.analyze(body, m.params, self.prim_type, self.ext_type)
            copies = []
            for p in m.params:
                loc = self.declare(p.name, p.t, m.node)
                loc.param = True
                p.cname = self.cpp(p.name)
                if loc.boxed:                   # a lambda uses the parameter: it moves into a box
                    if p.mode != "in":
                        self.err("a ref or out parameter cannot be used inside a lambda", m.node)
                    loc.cname = "cs_bx_" + p.name
                    src = self.at("(*cs_a_%s)" % p.cname if p.t.big else p.cname, p.t)
                    copies += self.decl_lines(loc, p.t, src, "    ")
                elif p.t.big and p.mode == "in":        # a big value came as an address: the method gets its own copy
                    loc.cname = p.cname
                    copies += ["    %s %s;" % (p.t.ctype(), p.cname),
                               "    %s(&%s, cs_a_%s);" % (self.mov(p.t), p.cname, p.cname)]
                else:
                    loc.cname = p.cname
                    loc.ptr = p.t.big
            lines = lines_fn("    ")
            out = [header, "{"]
            for ctype, names in self.temps.items():
                for name in names:
                    out.append("    %s%s%s;" % (ctype, "" if ctype.endswith("*") else " ", name))
            return out + copies + lines + ["}", ""]
        finally:
            self.pop_frame()

    def params_text(self, m):
        """The parameters of method m in C++. A big value is handed over as its address, and a big result
        is put where the first parameter, cs_out, says."""
        ps = ["%s *cs_out" % m.ret.ctype()] if m.ret.big and m.kind != "ctor" else []
        ps += ["%s *cs_c_%s" % (self.box_class(t), name) for name, t in getattr(m, "caps", ())]
        for p in m.params:
            if p.t.big:
                ps.append("%s *%s%s" % (p.t.ctype(), "cs_a_" if p.mode == "in" else "", p.cname))
            else:
                ps.append("%s %s%s" % (p.t.ctype(), "&" if p.mode != "in" else "", p.cname))
        return ", ".join(ps)

    def arg_names(self, m):
        """The parameters of m as its own code hands them on to another method of the same shape."""
        out = ["cs_out"] if m.ret.big and m.kind != "ctor" else []
        return out + [("cs_a_" if p.t.big and p.mode == "in" else "") + p.cname for p in m.params]

    def header(self, m, declaration=False):
        """The first line of method m in C++: as it is defined, or as the class declares it."""
        c = m.cls
        ret = c.cname + " *" if m.kind == "ctor" else m.ret.vtype()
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
            if m.kind == "get":
                return ["%sreturn %s;" % (ind, self.result(self.at(place, f.t)))]
            return ["%s%s;" % (ind, self.put(place, self.at("value", f.t)))]
        if m.expr is not None:
            self.free, self.pre = {}, []
            ret = self.ret_type(m)
            if ret is VOID:
                self.as_stmt = m.expr
                v = self.expr(m.expr)
                if v.typeinfo is not None:
                    self.err("%s is a type, not something to do" % self.type_name(v), m.expr)
                out += self.lined(self.take_pre(ind) + [ind + v.code + ";"], m.expr)
            else:
                v = self.conv(self.value(m.expr, ret), ret, m.expr, what="what is returned")
                out += self.lined(self.take_pre(ind) + ["%sreturn %s;" % (ind, self.result(v))], m.expr)
        elif m.body is not None:
            was = self.main_at
            self.main_at = len(self.scopes) + 1 if m.name == "Main" and m.static and not m.cls.lazy else 0
            out += self.block_lines(m.body.stmts, ind)
            self.main_at = was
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
                saved, self.path = self.path, getattr(f, "srcpath", None) or c.path
                v = self.conv(self.value(f.init, f.t), f.t, f.init, what="the value of %s" % f.name)
                self.path = saved
                out += self.take_pre(ind) + ["%s%s;" % (ind, self.put("this->" + f.cname, v))]
            elif f.t.is_struct() and not f.static:      # a struct in a field is there from the start
                out.append("%s%s;" % (ind, self.put("this->" + f.cname, self.zero(f.t))))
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
                    out.append("%sthis->%s();" % (ind, self.need(base.implicit).cname))
            else:
                v = self.call_method(self.pick(base.ctors, args, "base(...)", m.node), None, args, m.node)
                out += self.take_pre(ind) + [ind + v.code + ";"]
        elif base is not None and not (base.trivial and not base.ctors):
            if base.ctors:
                v = self.call_method(self.pick(base.ctors, [], "the constructor of %s (write : base(...))" % base.name,
                                               m.node or c.node), None, [], m.node)
                out.append(ind + v.code + ";")
            else:
                out.append("%sthis->%s();" % (ind, self.need(base.implicit).cname))
        return out

    def all_methods(self, c):
        return [m for group in c.methods.values() for m in group] + c.ctors + ([c.implicit] if c.implicit else []) + \
            c.ginst + c.localfns

    def compile_bodies(self):
        """Compile the methods: all of the program's own, and of the library's classes the ones that are
        called (which may call others, and name more classes: until nothing new turns up). A virtual
        method can be called without being named, so it is compiled too - once an object of its class is
        made somewhere: without one there is nothing to call it on."""
        again = True
        while again:
            again = False
            self.note_made(self.bodies)
            for c in list(self.order):
                if c.made and c.impls:          # what its interfaces call
                    for m in c.impls:
                        self.need(m)
                    c.impls = []
            for c in list(self.order):
                for m in sorted(self.all_methods(c), key=lambda m: m.line):
                    if m.abstract or m.compiled or (c.lazy and not (m.needed or (m.virtual and c.made))):
                        continue
                    if m in c.ginst and not m.needed:
                        continue
                    m.compiled = again = True
                    self.path = getattr(m.node, "srcpath", None) or c.path
                    self.bodies += self.function(m, self.header(m), lambda ind, m=m: self.method_lines(m, ind))
        self.path = self.user_path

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
        for m in self.all_methods(c):
            if not m.static and (m.compiled or m.abstract):
                out.append("    %s;" % self.header(m, True))
        refs = [f for f in c.fields.values() if not f.static and not f.is_const and f.t.is_ref()]
        extra = []
        if c.struct or c.record:        # another one with the same in it (a struct inside it copied too)
            out.append("    virtual Object *cs_copy();")
            lines = []
            for b in reversed(list(c.chain())):
                for f in b.fields.values():
                    if f.static or f.is_const:
                        continue
                    if f.t.big:
                        lines.append("%s(&n->%s, &this->%s);" % (self.mov(f.t), f.cname, f.cname))
                    elif f.t.is_struct():
                        lines.append("n->%s = (%s)this->%s->cs_copy();" % (f.cname, f.t.ctype(), f.cname))
                    else:
                        lines.append("n->%s = this->%s;" % (f.cname, f.cname))
            extra += ["Object *%s::cs_copy() { %s *n = new %s; %s return n; }" % (c.cname, c.cname, c.cname, " ".join(lines))]
        if refs:
            out.append("    virtual void cs_scan();")
            marks = " ".join("cs_ref((char **)&%s);" % f.cname for f in c.ref_fields())
            extra += ["void %s::cs_scan() { %s }" % (c.cname, marks)]
        if self.uses_isa:
            out.append("    virtual int cs_isa(int id);")
            ids = " || ".join("id == %d" % b.id for b in list(c.chain()) + c.all_interfaces())
            extra += ["int %s::cs_isa(int id) { return %s || id == 0; }" % (c.cname, ids)]
        for im, body in (c.thunks if c.made or not c.lazy else ()):
            ret = im.ret.vtype()
            sep = "" if ret.endswith("*") else " "
            out.append("    virtual %s%s%s(%s);" % (ret, sep, im.cname, self.params_text(im)))
            extra.append("%s%s%s::%s(%s) { %s }" % (ret, sep, c.cname, im.cname, self.params_text(im), body))
        if self.uses_tname:
            full = c.full_name()
            if c.generic is not None and c.generic.name == "cs_Box":       # a boxed int is an Int32 to GetType()
                full = self.type_full_name(c.targs[0])
            out.append("    virtual char *cs_tname();")
            extra += ["char *%s::cs_tname() { return %s; }" % (c.cname, self.lit(full, True))]
        elif not any(b.has_tostring for b in c.chain()):
            out.append("    virtual char *ToString();")
            extra += ["char *%s::ToString() { return %s; }" % (c.cname, self.lit(c.full_name(), True))]
        return out + ["};"], extra

    def note_made(self, lines):
        """Which classes the C++ written so far makes objects of ("new Name"): those, and the classes they
        inherit from. -> whether that is news."""
        if getattr(self, "seen_new", None) is None:
            self.seen_new, self.made_from = set(), 0
        if lines is self.bodies:        # (they only grow: what was looked at need not be again)
            lines, self.made_from = lines[self.made_from:], len(lines)
        names = set(re.findall(r"\bnew (\w+)", "\n".join(lines))) - self.seen_new
        if not names:
            return False
        self.seen_new |= names
        news = False
        for c in list(self.order):
            if c.cname in names:
                for b in c.chain():
                    news = news or not b.made
                    b.made = True
        if news:
            self.work += 1
        return news

    def dormant(self):
        """The classes of a library that the program has named and done nothing with: no object of it is
        made, none of its methods is called, none of its fields used. They need not be in the C++ at all
        (a type that is only named, in the parameters of a method nobody calls, say)."""
        def asleep(c):
            return c.lazy and not (c.made or c.touched or c.static or c.iface or c.node is None
                                   or getattr(c.node, "is_record", False)
                                   or any(m.needed or m.compiled for m in self.all_methods(c))
                                   or any(f.static and not f.is_const for f in c.fields.values()))
        out = {c for c in self.order if asleep(c)}
        for c in self.order:            # what a class that is there inherits from is there too
            if c not in out:
                out -= set(c.chain())
        return out

    def entry(self):
        mains = [m for c in self.classes.values() if not c.lazy for m in c.methods.get("Main", []) if m.static]
        if not mains:
            self.err("the program has no Main, and no statements at the top of the file")
        if len(mains) > 1:
            self.err("the program has more than one Main", mains[1].node)
        m = mains[0]
        ret = m.ret.elem if m.ret.kind == "task" else m.ret
        if len(m.params) > 1 or (m.params and m.params[0].t is not array_of(STRING)) or ret not in (VOID, INT):
            self.err("Main is static void Main() or static void Main(string[] args), or the same with int", m.node)
        return m

    def static_inits(self, ind):
        out = []
        for c in list(self.order):
            self.cls, self.path = c, c.path
            for f in c.fields.values():
                if f.static and not f.is_const and f.init is not None:
                    self.free, self.pre = dict((k, list(v)) for k, v in self.temps.items()), []
                    self.path = getattr(f, "srcpath", None) or c.path
                    v = self.conv(self.value(f.init, f.t), f.t, f.init, what="the value of %s" % f.name)
                    out += self.take_pre(ind) + ["%s%s;" % (ind, self.put(f.cname, v))]
                elif f.static and f.t.is_struct():
                    out.append("%s%s;" % (ind, self.put(f.cname, self.zero(f.t))))
            if c.sctor is not None:
                out += [ind + "{"] + self.block_lines(c.sctor.body.stmts, ind + "    ") + [ind + "}"]
        return out

    def makers(self, need):
        """cs_mkexc: the exception object for an error the runtime found, for a program that can catch it."""
        if "cs_raise" not in need:
            return []
        exc = self.exception_class(None)
        out = ["Object *cs_mkexc(char kind, char *text)", "{", "    %s *e = 0;" % exc.cname, "    switch (kind) {"]
        for k, (kind, name) in enumerate(zip(KIND_NAMES, KINDS)):
            if kind not in need and kind != "X_MEMORY":
                continue
            c = self.classes.get(name + "Exception")
            if c is None or not c.lib:
                continue
            self.cls_type(c)
            ctor = self.need(next(m for m in c.ctors if not m.params))
            out.append("    case %d: e = (%s *)(new %s)->%s(); break;" % (k, exc.cname, c.cname, ctor.cname))
        out += ["    }", "    if (text)", "        e->%s = text;" % exc.fields["cs_m"].cname, "    return e;", "}", ""]
        return out

    def run(self):
        self.declare_types()
        self.resolve()
        main = self.entry()
        while True:                     # (the static fields' values and the exceptions of the runtime may name
            work = self.work            # more of the library: round again until they do not)
            self.compile_bodies()
            sinit = self.function(Method("cs_sinit", None, [], VOID, static=True), "void cs_sinit()", self.static_inits)
            makers = self.makers(self.closure())
            self.note_made(sinit + makers)
            if self.work == work:
                break
        self.path = self.user_path
        self.bodies += sinit + makers
        asleep = self.dormant()
        while True:                     # a class that was left out and is named in what was written after all
            text = self.emit(main, asleep)          # (a variable of its type, say) is put back
            rest = re.sub(r"(?m)^class \w+;\n", "", text)
            woken = [c for c in asleep if re.search(r"\b%s\b" % re.escape(c.cname), rest)]
            if not woken:
                return text
            for c in woken:
                asleep -= set(c.chain())

    def emit(self, main, asleep):
        """The C++ of the program, without the classes in asleep (see dormant)."""
        statics = [f for c in self.order for f in c.fields.values() if f.static and not f.is_const and f.t.is_ref()]
        enum_fns = []
        for e in self.enums.values():
            if e.used_names:
                enum_fns += self.enum_fn(e)
        decls, extras = [], []
        named = [c for c in self.order if not c.static and not c.iface]
        real = [c for c in named if c not in asleep]
        for c in real:
            d, x = self.class_decl(c)
            decls += d + [""]
            extras += x
        slots = []                      # every object has a function for every method of every interface
        for c in self.order:
            for m in (self.all_methods(c) if c.iface else []):
                ret = m.ret.vtype()
                sep = "" if ret.endswith("*") else " "
                slots.append("virtual %s%s%s(%s);" % (ret, sep, m.cname, self.params_text(m)))
                extras.append("%s%sObject::%s(%s) { %s}" % (ret, sep, m.cname, self.params_text(m),
                                                             "" if m.ret is VOID else "return 0; "))
        sig_decls, box_decls = [], []
        for sig, cname in self.sigs.items():    # a delegate type: a class with one function, Invoke
            dm = Method("Invoke", None, [Param("cs_p%d" % i, t, mode) for i, (t, mode) in enumerate(sig[1:])], sig[0])
            r = sig[0].vtype()
            sig_decls += ["class %s : public Object {" % cname, "public:",
                          "    virtual %s%sInvoke(%s) = 0;" % (r, "" if r.endswith("*") else " ", self.params_text(dm)),
                          "};", ""]
        for t, cname in self.boxes.items():     # a variable that a lambda shares with its method
            ct = t.ctype()
            box_decls += ["class %s : public Object {" % cname, "public:", "    %s%sv;" % (ct, "" if ct.endswith("*") else " ")]
            if t.is_ref():
                box_decls.append("    virtual void cs_scan();")
                extras.append("void %s::cs_scan() { cs_ref((char **)&this->v); }" % cname)
            box_decls += ["};", ""]
        need = self.closure()
        out = ["// made by lcs from %s" % os.path.basename(self.path)]
        out += ["#define CS_%s 1" % name for name in sorted(need) if not name.startswith("X_")]
        out += ["#define CS_TRY 1"] if "cs_raise" in need else []
        out += ["#define CS_TNAME 1"] if self.uses_tname else []
        out += ["#define CS_STRESS 1"] if self.stress else []
        out += ["class %s;" % c.cname for c in named]
        out += ["class %s;" % name for name in list(self.sigs.values()) + list(self.boxes.values()) + self.lambda_names]
        out += ["#define CS_SLOTS " + " ".join(slots)] if slots else []
        out += ['#include "csrt.cpp"']
        out += ["#include <%s>" % h for h in self.includes] + [""]
        out += ["@lits@", ""]
        out += sig_decls + box_decls + decls + self.lambda_decls
        for c in self.order:
            if c.iface:
                continue
            for f in c.fields.values():
                if f.static and not f.is_const:
                    out.append("%s%s%s;" % (f.t.ctype(), "" if f.t.ctype().endswith("*") else " ", f.cname))
            for m in self.all_methods(c):
                if m.static and m.compiled and not getattr(m, "extern", None):
                    out.append(self.header(m) + ";")
        out += [""] + enum_fns + extras + [""] + self.bodies
        out += ["void cs_statics() { %s }" % " ".join("cs_ref((char **)&%s);" % f.cname for f in statics), ""]
        call = "%s(%s)" % (main.cname, "cs_args" if main.params else "")
        out += ["int main(int argc, char **argv)", "{", "    cs_init(argc, argv, %d);" % self.reserve, "    cs_sinit();"]
        main_ret = main.ret.elem if main.ret.kind == "task" else main.ret
        out += ["    return (int)%s;" % call] if main_ret is INT else ["    %s;" % call, "    return 0;"]
        out += ["}", ""]
        text = "\n".join(out)
        used = [line for line in self.lit_lines if re.search(r"\b%s\b" % line.split()[2][:-2], text)]
        return text.replace("@lits@", "\n".join(used + self.konst_lines(text)))

    def closure(self):
        """The routines of the runtime the program needs: the ones it names and the ones those call."""
        if getattr(self, "deps", None) is None:
            self.deps = {}
            here = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "sdk", "cs")
            for part in ("csrt.cpp", "csnum.cpp", "csdec.cpp"):
                for name, rest in re.findall(r"^//@ (\w+):(.*)$", open(os.path.join(here, part)).read(), re.M):
                    self.deps[name] = rest.split()
        need, todo = set(), list(self.used)
        while todo:
            name = todo.pop()
            if name in need:
                continue
            if name.startswith("X_"):   # not a routine: an exception the routine may throw
                need.add(name)
                continue
            if name not in self.deps:
                raise CsError("lcs: the runtime has no routine %s" % name, 0, self.path)
            need.add(name)
            todo += self.deps[name]
        return need
