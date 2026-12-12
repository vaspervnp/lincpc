"""lcs, the C# compiler for LinCPC: namespaces, the using lines of a file, and
the libraries those bring in.

A type has a namespace (or none). A file sees it by its plain name where that
namespace is in reach:

    - the file says "using Name;" (or a file of the program says
      "global using Name;"),
    - it is one of the namespaces every file of a .NET program sees without
      a word (IMPLICIT below: what "dotnet run file.cs" gives),
    - the code is in that namespace itself, or in one inside it.

Anywhere, the type can be named in full: Name.Type.

    using static Name.Type;     the static members of Type by their names
    using Short = Name.Type;    another name for a type (or for a namespace)

"using Name;" for a namespace that nothing has declared sends lcs to look
for a library: a file Name.cs, or a directory Name with .cs files in it,
beside the file that asks, in the directories given with -L, and among the
SDK's own (sdk/cs/lib); for Name.More also Name.cs. A library is compiled as
the library lcs has built in: of its classes the ones that are named, of
their methods the ones that are called. It costs what is used of it.

The names of the types themselves are still one space: a program and the
libraries it uses cannot hold two types of one name, whatever namespaces
they are in.
"""
import re
from .lex import CsError
from .parse import Node

# what every file sees: the "implicit usings" of a .NET program
IMPLICIT = ("System", "System.Collections.Generic", "System.IO", "System.Linq", "System.Net.Http",
            "System.Threading", "System.Threading.Tasks")
# Of those, the ones whose types are in a library (sdk/cs/lib): no file has a using line for them, so the
# library comes in when a file of the program, or of a library it uses, names one of these types.
IMPLICIT_LIBS = {"System.Net.Http": ("HttpClient", "HttpRequestMessage", "HttpResponseMessage", "HttpContent", "HttpMethod",
                                     "HttpRequestException", "HttpCompletionOption", "StringContent", "ByteArrayContent",
                                     "StreamContent", "FormUrlEncodedContent")}
# the namespaces of what the compiler knows by itself (the rest come from the files)
BUILTIN_SPACES = ("System", "System.Text", "System.Threading", "System.Threading.Tasks", "System.Collections",
                  "System.Collections.Generic", "System.Runtime.InteropServices")
# the namespaces of the classes the compiler knows by itself. (All but the first are in namespaces a
# file sees without a word, unless it belongs to a project that has its implicit usings switched off.)
BUILTIN_NS = {"StringBuilder": "System.Text", "Console": "System", "Math": "System", "MathF": "System",
              "Environment": "System", "GC": "System", "BitConverter": "System",
              "Task": "System.Threading.Tasks", "Thread": "System.Threading"}
MATH_NAMES = ("Abs", "Min", "Max", "Sign", "Round", "Floor", "Ceiling", "Truncate", "Sqrt", "Sin", "Cos", "Tan", "Atan",
              "Exp", "Log", "Log10", "Log2", "Asin", "Acos", "Cbrt", "Pow", "Atan2")


class FileInfo:
    """A source file, and what its using lines say."""
    def __init__(self, path, unit, kind, group=None, spaces=None):
        self.path, self.unit, self.kind = path, unit, kind      # kind: "prelude", "program", "library"
        self.group = group or kind      # the files a "global using" of this one holds for: the program's, or
                                        # those of the library (of the project) it belongs to
        # the namespaces whose types it sees by their plain names: at first the ones every file sees (a
        # project says which those are: its ImplicitUsings)
        self.spaces = set(IMPLICIT if spaces is None else spaces)
        self.statics = []               # using static: [type, line, what that is (once it was looked at)]
        self.aliases = {}               # using Name = ...: name -> [type, its text if a plain name, line, meaning]


class Names:
    # ---- the files and their using lines ----
    def add_file(self, unit, path, kind, group=None):
        said = getattr(self, "fileopts", {}).get(path)          # (lcs.py, for the files of a project)
        f = self.files[path] = FileInfo(path, unit, kind, said[0] if said else group, said[1] if said else None)
        for node in unit.types:
            if getattr(node, "namespace", None):
                self.add_space(node.namespace)
        return f

    def add_space(self, ns):
        parts = ns.split(".")
        for k in range(1, len(parts) + 1):
            self.spaces.add(".".join(parts[:k]))

    def read_usings(self):
        """What the using lines of every file say. A namespace that nothing declares is looked for as a
        library, whose files are declared in turn and their own using lines read."""
        todo = [f for f in self.files.values() if f.kind != "prelude"]
        shared = {}                     # global using: for every file of the program (of that library, that project)
        while todo:
            f = todo.pop(0)
            self.path = f.path
            for ns, names in IMPLICIT_LIBS.items():
                if ns not in self.spaces and not any(n in self.classes for n in names) \
                        and re.search(r"\b(%s)\b" % "|".join(names), self.source_text(f.path)):
                    todo += self.library(ns, f, Node("using", 1), must=False)
            for u in getattr(f.unit, "usings", ()):
                kind, line, glob = u[:3]
                at = Node("using", line)
                if kind == "ns":
                    if u[3] not in self.spaces:
                        todo += self.library(u[3], f, at)
                    f.spaces.add(u[3])
                elif kind == "static":
                    todo += self.library_for(u[3], f, at)
                    f.statics.append([u[3], line, None])
                else:
                    name, t, said = u[3:]
                    if said is not None and said not in self.spaces:
                        todo += self.library(said, f, at, must=False)   # (a namespace, or a type named in full)
                    if said is None or said not in self.spaces:
                        todo += self.library_for(t, f, at)
                    f.aliases[name] = [t, said, line, None]
                if glob:
                    shared.setdefault(f.group, []).append(u)
        for f in self.files.values():
            for u in shared.get(f.group, ()) if f.kind != "prelude" else ():
                if u[0] == "ns":
                    f.spaces.add(u[3])
                elif u[0] == "static" and not any(s[0] is u[3] for s in f.statics):
                    f.statics.append([u[3], u[1], None])
                elif u[0] == "alias":
                    f.aliases.setdefault(u[3], [u[4], u[5], u[1], None])
        self.path = self.user_path

    def source_text(self, path):
        try:
            return open(path, encoding="latin-1").read()
        except OSError:
            return ""

    def library_for(self, tn, f, at):
        """A type named in full in a using line: the library of its namespace, if nothing has that yet."""
        qual = getattr(tn, "qual", None)
        if not qual:
            return []
        for k in range(len(qual), 0, -1):       # (Name.Space.Outer.Inner: the longest front part that is one)
            ns = ".".join(qual[:k])
            if ns in self.spaces:
                return []
        return self.library(".".join(qual), f, at, must=False)

    def library(self, ns, f, at, must=True):
        """The namespace ns, which nothing has declared yet: the library of that name.
        -> the files that came in with it (their using lines are still to be read)."""
        got = self.finder.find(ns, f.path) if self.finder is not None else None
        new = []
        if got is not None:
            where, units = got
            for unit, path in units:
                if unit.stmts:
                    raise CsError("a library holds types: statements outside a class belong to a program",
                                  unit.stmts[0].line, path)
                new.append(self.add_file(unit, path, "library", where))
                self.declare_unit(unit, "library", path)
                if "try" in getattr(unit, "flags", ()):
                    self.has_try = True
            self.path = f.path
            if ns not in self.spaces and must:
                self.err("the library %s has no namespace %s" % (where, ns), at)
        elif not must:
            pass                        # (named in full in a using line: said where it is used, if it is not there)
        elif ns == "System" or ns.startswith(("System.", "Microsoft.")):
            self.add_space(ns)          # a namespace of .NET that holds nothing here
        else:
            looked = self.finder.looked(ns, f.path) if self.finder is not None else ""
            self.err("there is no namespace %s: nothing in the program is in it, and there is no library of that "
                     "name (%s.cs%s)" % (ns, ns, looked), at)
        return new

    # ---- which namespaces the code being compiled sees ----
    def this_file(self):
        return self.files.get(self.path)

    def reach(self, ns):
        """Are the types of namespace ns seen by their plain names where the compiler is now?"""
        f = self.this_file()
        if not ns or f is None or f.kind == "prelude" or ns in f.spaces:
            return True
        here = self.cls.namespace if self.cls is not None else None
        return bool(here) and (here == ns or here.startswith(ns + "."))

    def see(self, name, ns, node):
        """The type called name, of namespace ns, is named at node: by its plain name where that namespace
        is in reach, or with the namespace in front."""
        qual = getattr(node, "qual", None)
        if qual:
            q = self.space_of(qual, node)
            if q is not None and q != (ns or ""):
                self.err("there is no %s.%s%s" % (q, name, " (%s is in %s)" % (name, ns) if ns else ""), node)
        elif not self.reach(ns):
            self.err("%s is in the namespace %s: write \"using %s;\" at the top of the file, or %s.%s"
                     % (name, ns, ns, ns, name), node)

    def space_of(self, qual, node):
        """What stands in front of a type's name -> the namespace it spells; None: a class the type is
        declared inside of (those are not told apart here)."""
        words = list(qual)
        a = self.alias(words[0])
        if a is not None and a[0] == "space":
            words[:1] = a[1].split(".")
        q = ".".join(words)
        if q in self.spaces:
            return q
        last = words[-1]
        if last in self.classes or last in self.enums or any(k[0] == last for k in self.generics) \
                or (a is not None and a[0] == "type"):
            return None
        self.err("there is no namespace %s here%s" % (q, self.hint(q)), node)

    def hint(self, ns):
        return ": a library comes in with a using line (using %s;)" % ns if not ns.startswith("System") else ""

    # ---- using Name = ... ----
    def alias(self, name):
        """What the file being compiled calls name with a using line -> ("type", T), ("space", "A.B"), or None."""
        f = self.this_file()
        a = f.aliases.get(name) if f is not None else None
        if a is None:
            return None
        if a[3] is None:
            tn, said, line = a[:3]
            if said is not None and said in self.spaces:
                a[3] = ("space", said)
            else:
                a[3] = ("busy",)
                a[3] = ("type", self.type(tn))
        if a[3][0] == "busy":
            self.err("%s is explained by itself" % name, Node("using", a[2]))
        return a[3]

    # ---- using static Type; ----
    def static_types(self):
        """The types whose static members the file being compiled sees by their names: Vals as a type's
        name gives them."""
        f = self.this_file()
        out = []
        for s in (f.statics if f is not None else ()):
            if s[2] is None:
                tn = s[0]
                if tn.rank or getattr(tn, "nullable", False):
                    self.err("using static takes a class, a struct or an enum", tn)
                s[2] = self.type_ref(Node("name", tn.line, name=tn.name, targs=tn.args or None, qual=tn.qual))
            out.append(s[2])
        return out

    def static_find(self, name, call, node):
        """using static: the type with a static member called name (a method, if call) -> a tree that
        stands for the type, or None."""
        for v in self.static_types():
            kind, what = v.typeinfo
            if kind == "class":
                f = what.field(name) or what.prop(name)
                ok = any(m.static for m in self.methods_of(what, name))
                if not ok and f is not None and (f.static or getattr(f, "is_const", False)):
                    ok = not call or f.t.kind == "delegate"
            elif kind == "enum":
                ok = not call and name in what.members
            else:
                ok = self.builtin_has(what if kind == "builtin" else what.name, name, call, node)
            if ok:
                return Node("raw", node.line, val=v)
        return None

    def builtin_has(self, tname, name, call, node):
        """Does a class the compiler knows by itself (Console, Math ...) have a static member of that name?"""
        more = self.classes.get("cs_" + tname)          # the part of it that is C# in the prelude
        if more is not None and more.lib:
            self.cls_type(more)
            if call and any(m.static for m in self.methods_of(more, name)):
                return True
            if not call and (more.field(name) is not None or more.prop(name) is not None):
                return True
        if tname in ("Math", "MathF") and call:
            return name in MATH_NAMES
        try:                            # (asked without arguments: an answer or a complaint both say it is there)
            v = self.lib_static_call(tname, name, [], node) if call else self.lib_static_get(tname, name, node)
        except CsError:
            return True
        return v is not None

    # ---- Name.Space.Type in an expression ----
    def space_chain(self, n):
        """The namespace that a name, or names with dots between them, spell where the compiler is now
        (System.IO, or IO after "using IO = System.IO;") -> its name, or None: they mean something else."""
        if n.kind == "name":
            if getattr(n, "targs", None) or self.lookup(n.name) is not None:
                return None
            c = self.cls
            if c is not None and (c.field(n.name) or c.prop(n.name) or self.methods_of(c, n.name)):
                return None
            a = self.alias(n.name)
            if a is not None:
                return a[1] if a[0] == "space" else None
            if n.name in self.classes or n.name in self.enums or n.name in self.BUILTIN_CLASSES:
                return None
            return n.name if n.name in self.spaces else None
        if n.kind == "member" and not getattr(n, "targs", None):
            front = self.space_chain(n.obj)
            if front is not None and front + "." + n.name in self.spaces:
                return front + "." + n.name
        return None
