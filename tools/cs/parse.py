"""lcs, the C# compiler for LinCPC: from tokens to a tree.

Every node is a Node: its kind, the line it began on, and what belongs to
it as attributes. The kinds are listed where they are made.
"""
from .lex import CsError, Lexer, tokens

TYPE_KEYWORDS = ("bool", "byte", "sbyte", "short", "ushort", "int", "uint", "long", "ulong", "char", "float",
                 "double", "decimal", "string", "object", "void")
MODIFIERS = ("public", "private", "protected", "internal", "static", "virtual", "override", "abstract", "sealed",
             "readonly", "new", "extern", "unsafe", "volatile", "const")
SOFT_MODIFIERS = ("partial", "async", "required", "file")       # words that are modifiers only in front of a declaration
ASSIGN_OPS = ("=", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "<<=", ">>=", "??=")
OPERATORS = ("+", "-", "*", "/", "%", "==", "!=", "<", ">", "<=", ">=", "!", "~", "++", "--", "&", "|", "^", "<<", ">>")
BINARY = [("||",), ("&&",), ("|",), ("^",), ("&",), ("==", "!="), ("<", ">", "<=", ">=", "is", "as"),
          ("<<", ">>"), ("+", "-"), ("*", "/", "%")]
GENERICS = ("List", "Dictionary", "Stack", "Queue", "HashSet", "IEnumerable", "IList", "Func", "Action",
            "KeyValuePair", "Nullable", "Span", "Task")


class Node:
    def __init__(self, kind, line, **fields):
        self.kind, self.line = kind, line
        self.__dict__.update(fields)

    def __repr__(self):
        return "Node(%s)" % ", ".join("%s=%r" % kv for kv in self.__dict__.items() if kv[0] != "line")


class Parser:
    def __init__(self, toks, path, flags=None):
        self.toks, self.path, self.pos = toks, path, 0
        self.flags = flags if flags is not None else set()      # what the source uses: "try" ...
        self.nested = []                # classes declared inside classes: they join the others

    # ---- tokens ----
    def err(self, msg, line=None):
        raise CsError(msg, line if line is not None else self.toks[self.pos][2], self.path)

    def tok(self, ahead=0):
        return self.toks[min(self.pos + ahead, len(self.toks) - 1)]

    def line(self):
        return self.toks[self.pos][2]

    def at(self, value, ahead=0):
        """Is the token an operator or keyword with this text?"""
        t = self.tok(ahead)
        return t[0] in ("op", "kw") and t[1] == value

    def at_id(self, value=None, ahead=0):
        t = self.tok(ahead)
        return t[0] == "id" and (value is None or t[1] == value)

    def accept(self, value):
        if self.at(value):
            self.pos += 1
            return True
        return False

    def expect(self, value):
        if not self.accept(value):
            t = self.tok()
            self.err("%s expected, not %s" % (value, "the end of the file" if t[0] == "eof" else repr(self.show(t))))

    @staticmethod
    def show(t):
        return t[1] if t[0] in ("op", "kw", "id") else {"str": "a string", "interp": "a string", "int": "a number",
                                                         "real": "a number", "char": "a character"}.get(t[0], t[0])

    def ident(self, what="a name"):
        t = self.tok()
        if t[0] != "id":
            self.err("%s expected, not %r" % (what, self.show(t)))
        self.pos += 1
        return t[1]

    # ---- types ----
    def type_ahead(self, i):
        """Is there a type at token i? -> the index behind it, or None."""
        r = self.type_ahead2(i)
        return None if r is None or r[1] else r[0]

    def type_ahead2(self, i):
        """-> (the index behind the type, owed), or None. owed: the type ended at a >> whose second half
        belongs to the type around it (List<List<int>>); the index is that of the >> then."""
        t = self.toks[min(i, len(self.toks) - 1)]
        if t[0] == "kw" and t[1] in TYPE_KEYWORDS:
            i += 1
        elif t[:2] == ("op", "("):                      # (int, string name): a tuple
            i += 1
            count = 0
            while True:
                r = self.type_ahead2(i)
                if r is None or r[1]:
                    return None
                i = r[0]
                count += 1
                if self.toks[i][0] == "id":
                    i += 1
                if self.toks[i][:2] == ("op", ","):
                    i += 1
                    continue
                if self.toks[i][:2] == ("op", ")") and count > 1:
                    i += 1
                    break
                return None
        elif t[0] == "id":
            i += 1
            while self.toks[i][:2] == ("op", ".") and self.toks[i + 1][0] == "id":
                i += 2
            if self.toks[i][:2] == ("op", "<"):
                i += 1
                while True:
                    r = self.type_ahead2(i)
                    if r is None:
                        return None
                    i, owed = r
                    if owed:                    # the >> closed the type inside and closes this one
                        i += 1
                        break
                    if self.toks[i][:2] == ("op", ","):
                        i += 1
                        continue
                    if self.toks[i][:2] == ("op", ">"):
                        i += 1
                        break
                    if self.toks[i][:2] == ("op", ">>"):
                        return i, True
                    return None
        else:
            return None
        while True:
            t = self.toks[i]
            if t[:2] == ("op", "?") and self.toks[i + 1][0] in ("id",) or \
                    (t[:2] == ("op", "?") and self.toks[i + 1][:2] in (("op", "["), ("op", ")"), ("op", ">"), ("op", ","))):
                i += 1
            elif t[:2] == ("op", "[") and self.toks[i + 1][:2] == ("op", "]"):
                i += 2
            elif t[:2] == ("op", "[") and self.toks[i + 1][:2] == ("op", ","):
                self.err("arrays of several dimensions are not supported: use an array of arrays", t[2])
            else:
                return i, False

    def type(self, question=True):
        """A type: Node type(name, args, rank, line). rank: how many [] follow.
        question: a ? behind it belongs to it (string? s), which after "is" it does not (x is T ? a : b)."""
        line = self.line()
        t = self.tok()
        names = qual = None
        if t[0] == "kw" and t[1] in TYPE_KEYWORDS:
            self.pos += 1
            name, args = t[1], []
        elif t[:2] == ("op", "("):                      # (int, string name): a tuple
            self.pos += 1
            name, args, names = "ValueTuple", [], []
            while True:
                args.append(self.type())
                names.append(self.ident() if self.tok()[0] == "id" else None)
                if not self.accept(","):
                    break
            self.expect(")")
            if len(args) < 2:
                self.err("a tuple has two parts or more")
            if not any(names):
                names = None
        else:
            name = self.ident("a type")
            while self.at(".") and self.tok(1)[0] == "id":      # System.Text.StringBuilder: the last part is the type,
                self.pos += 1                                   # what is in front its namespace (or the class it is in)
                qual = (qual or []) + [name]
                name = self.ident()
            args = []
            if self.at("<"):
                self.pos += 1
                while True:
                    args.append(self.type())
                    if self.accept(","):
                        continue
                    if self.at(">>"):   # the first of two > that came as one
                        self.toks[self.pos] = ("op", ">", self.toks[self.pos][2])
                        break
                    self.expect(">")
                    break
        rank = 0
        nullable = False
        while True:
            if self.at("?") and question:   # string? x: a reference that may be null, as all of them here;
                self.pos += 1               # int? x: a number that may be missing
                nullable = nullable or rank == 0
            elif self.at("[") and self.at("]", 1):
                self.pos += 2
                rank += 1
            elif self.at("[") and self.at(",", 1):
                self.err("arrays of several dimensions are not supported: use an array of arrays")
            else:
                break
        return Node("type", line, name=name, args=args, rank=rank, nullable=nullable, names=names, qual=qual)

    # ---- the file ----
    def unit(self):
        """-> Node unit(types, statements, flags, usings)
        usings: what the file's using lines say, each (kind, line, is global, ...):
            ("ns", line, g, "System.Text")                  using System.Text;
            ("static", line, g, type)                       using static System.Math;
            ("alias", line, g, name, type, dotted or None)  using Map = System.Collections.Generic.Dictionary<string, int>;
                                                            (dotted: what it says if that is a plain name, which may
                                                            be a namespace: using IO = System.IO;)"""
        types, stmts, self.usings = [], [], []
        namespace = None
        while self.tok()[0] != "eof":
            if self.using_ahead():
                if types or stmts:
                    self.err("a using line belongs at the top of the file, before the classes and the statements")
                self.using_directive()
            elif self.at("namespace"):
                self.pos += 1
                name = self.dotted()
                if self.accept(";"):            # namespace Name;  the rest of the file is in it
                    if namespace is not None or types:
                        self.err("namespace %s; must come before the types of the file, and only once" % name)
                    namespace = name
                    continue
                self.namespace_block(name, types)
            elif self.type_decl_ahead():
                types.append(self.type_decl(namespace))
            else:
                if types and not stmts:
                    self.err("statements outside a class must come before the classes of the file")
                stmts.append(self.statement())
        return Node("unit", 1, types=types + self.nested, stmts=self.fold_using(stmts), flags=self.flags,
                    usings=self.usings)

    def dotted(self):
        name = self.ident()
        while self.accept("."):
            name += "." + self.ident()
        return name

    def namespace_block(self, name, types):
        """namespace Name { types, and namespaces inside it }"""
        self.expect("{")
        while not self.accept("}"):
            if self.tok()[0] == "eof":
                self.err("} missing at the end of the namespace")
            if self.at("namespace"):
                self.pos += 1
                self.namespace_block(name + "." + self.dotted(), types)
            elif self.using_ahead():
                self.err("a using line belongs at the top of the file, not inside a namespace")
            else:
                types.append(self.type_decl(name))

    def using_ahead(self):
        return (self.at("using") and self.using_directive_ahead()) or (self.at_id("global") and self.at("using", 1))

    def using_directive(self):
        line = self.line()
        glob = self.at_id("global")
        if glob:
            self.pos += 1
        self.pos += 1                           # using
        if self.accept("static"):
            self.usings.append(("static", line, glob, self.type()))
        elif self.tok()[0] == "id" and self.at("=", 1):
            name = self.ident()
            self.pos += 1
            start = self.pos
            t = self.type()
            plain = all(tk[0] == "id" or tk[:2] == ("op", ".") for tk in self.toks[start:self.pos])
            said = "".join(tk[1] for tk in self.toks[start:self.pos]) if plain else None
            if any(u[0] == "alias" and u[3] == name for u in self.usings):
                self.err("%s is given a meaning twice" % name, line)
            self.usings.append(("alias", line, glob, name, t, said))
        else:
            self.usings.append(("ns", line, glob, self.dotted()))
        self.expect(";")

    def using_directive_ahead(self):
        """using System.Text;  (and not: using var f = ...;  using (f) ...;  using Type f = ...;)"""
        i = self.pos + 1
        if self.toks[i][:2] == ("kw", "static"):
            return True
        if self.toks[i][0] != "id":
            return False
        i += 1
        if self.toks[i][:2] == ("op", "="):
            return True
        while self.toks[i][:2] == ("op", ".") and self.toks[i + 1][0] == "id":
            i += 2
        return self.toks[i][:2] == ("op", ";")

    @staticmethod
    def fold_using(stmts):
        """using var x = ...;  holds for the rest of its block: those statements become its body."""
        for i, st in enumerate(stmts):
            if st.kind == "using" and st.body is None:
                st.body = Node("block", st.line, stmts=Parser.fold_using(stmts[i + 1:]))
                return stmts[:i + 1]
        return stmts

    def type_decl_ahead(self):
        i = self.pos
        while self.toks[i][:2] == ("op", "["):          # [attributes]
            depth = 0
            while True:
                if self.toks[i][:2] == ("op", "["):
                    depth += 1
                elif self.toks[i][:2] == ("op", "]"):
                    depth -= 1
                    if depth == 0:
                        i += 1
                        break
                elif self.toks[i][0] == "eof":
                    return False
                i += 1
        while self.toks[i][0] == "kw" and self.toks[i][1] in MODIFIERS or \
                (self.toks[i][0] == "id" and self.toks[i][1] in SOFT_MODIFIERS and self.toks[i + 1][0] in ("kw", "id")) or \
                (self.toks[i][:2] == ("kw", "ref") and self.toks[i + 1][:2] == ("kw", "struct")):
            i += 1
        t = self.toks[i]
        if t[0] == "kw" and t[1] in ("class", "struct", "interface", "enum"):
            return True
        if t[:2] == ("kw", "delegate"):
            return self.toks[i + 1][:2] != ("op", "(") and self.toks[i + 1][:2] != ("op", "{")
        return t[:2] == ("id", "record") and self.toks[i + 1][0] in ("id", "kw") and \
            (self.toks[i + 2][:2] in (("op", "("), ("op", "{"), ("op", "<"), ("op", ":"), ("op", ";")) or
             self.toks[i + 1][0] == "kw")

    def attributes(self):
        """[Name(args)] [Other] ... in front of a declaration: -> [(name, the arguments' expressions)]"""
        out = []
        while self.at("["):
            self.pos += 1
            while True:
                if self.tok()[0] == "id" and self.at(":", 1):   # [return: ...], [assembly: ...]
                    self.pos += 2
                name = self.ident("the name of an attribute")
                while self.accept("."):
                    name = self.ident()
                args = []
                if self.accept("("):
                    while not self.accept(")"):
                        if self.tok()[0] == "id" and self.at("=", 1):
                            key = self.ident()
                            self.pos += 1
                            args.append((key, self.expr()))
                        else:
                            args.append((None, self.expr()))
                        if not self.accept(","):
                            self.expect(")")
                            break
                out.append((name, args))
                if not self.accept(","):
                    break
            self.expect("]")
        return out

    def modifiers(self):
        mods = set()
        while True:
            t = self.tok()
            if t[0] == "kw" and t[1] in MODIFIERS and not (t[1] == "new" and self.tok(1)[0] != "kw" and
                                                           not self.type_ahead(self.pos + 1)):
                mods.add(t[1])
                self.pos += 1
            elif t[0] == "id" and t[1] in SOFT_MODIFIERS and self.tok(1)[0] in ("kw", "id"):
                mods.add(t[1])
                self.pos += 1
            else:
                return mods

    def type_params(self):
        """<T, U> behind the name of a generic class or method -> the names"""
        names = []
        if self.accept("<"):
            while True:
                if self.at("in") or self.at("out"):     # (which way it varies: no difference here)
                    self.pos += 1
                names.append(self.ident("the name of a type parameter"))
                if not self.accept(","):
                    self.expect(">")
                    break
        return names

    def where_clauses(self):
        """where T : class, IComparable<T>  ... : read and left at that (a type that does not fit shows when
        the class or method is made for it)"""
        while self.at_id("where"):
            self.pos += 1
            self.ident()
            self.expect(":")
            while True:
                if self.at("class") or self.at("struct") or self.at("new") or self.at_id("notnull") or self.at_id("unmanaged"):
                    self.pos += 1
                    if self.accept("("):
                        self.expect(")")
                    self.accept("?")
                else:
                    self.type()
                if not self.accept(","):
                    break

    def type_decl(self, namespace, outer=None):
        line = self.line()
        attrs = self.attributes()
        mods = self.modifiers()
        if self.at("ref") and self.at("struct", 1):
            self.pos += 1
        t = self.tok()
        self.pos += 1
        if t[:2] == ("kw", "enum"):
            name = self.ident()
            if self.accept(":"):
                self.type()
            self.expect("{")
            members = []
            while not self.accept("}"):
                self.attributes()
                mline = self.line()
                mname = self.ident()
                value = self.expr() if self.accept("=") else None
                members.append((mname, value, mline))
                if not self.accept(","):
                    self.expect("}")
                    break
            self.accept(";")
            return Node("enum", line, name=name, members=members, namespace=namespace, flags="Flags" in [a for a, _ in attrs],
                        outer=outer)
        if t[:2] == ("kw", "delegate"):                 # delegate R Name<T>(parameters);
            ret = self.type()
            name = self.ident()
            tparams = self.type_params()
            ps = self.params()
            self.where_clauses()
            self.expect(";")
            return Node("delegate", line, name=name, tparams=tparams, type=ret, params=ps, namespace=namespace)
        kind = t[1]
        if kind == "record":
            if self.at("class") or self.at("struct"):
                kind = "record struct" if self.tok()[1] == "struct" else "record"
                self.pos += 1
        elif kind not in ("class", "interface", "struct"):
            self.err("a class, an interface, a struct, an enum or a delegate expected, not %r" % self.show(t), line)
        name = self.ident()
        tparams = self.type_params()
        record = None
        if kind.startswith("record") and self.at("("):  # record Point(int X, int Y)
            record = self.params()
        bases = []
        base_args = None
        if self.accept(":"):
            bases.append(self.type())
            if self.at("("):                            # record Derived(...) : Base(arguments)
                base_args = self.args()
            while self.accept(","):
                bases.append(self.type())
        self.where_clauses()
        members = []
        if self.accept(";"):
            pass
        else:
            self.expect("{")
            while not self.accept("}"):
                if self.tok()[0] == "eof":
                    self.err("} missing at the end of %s %s" % (kind, name))
                members += self.member(name, namespace)
            self.accept(";")
        return Node("class", line, name=name, bases=bases, mods=mods, members=members, namespace=namespace,
                    iface=kind == "interface", struct=kind in ("struct", "record struct"), record=record,
                    is_record=kind.startswith("record"), base_args=base_args, tparams=tparams, attrs=attrs, outer=outer)

    def params(self, close=")"):
        if close == ")":
            self.expect("(")
        ps = []
        while not self.accept(close):
            line = self.line()
            self.attributes()
            mode, is_params, is_this = "in", False, False
            while True:
                if self.at("ref") or self.at("out"):
                    mode = self.tok()[1]
                    self.pos += 1
                elif self.at("params"):
                    is_params = True
                    self.pos += 1
                elif self.at("this"):
                    is_this = True
                    self.pos += 1
                elif self.at("in") or (self.at_id("scoped") and self.tok(1)[0] in ("kw", "id")):
                    self.pos += 1
                else:
                    break
            t = self.type()
            n = self.ident()
            default = self.expr() if self.accept("=") else None
            ps.append(Node("param", line, name=n, type=t, mode=mode, default=default, is_params=is_params, is_this=is_this))
            if not self.accept(","):
                self.expect(close)
                break
        return ps

    def body(self):
        """A method's body: a block, => expression;  or ; -> (block or None, expression or None)"""
        if self.accept(";"):
            return None, None
        if self.accept("=>"):
            e = self.expr()
            self.expect(";")
            return None, e
        return self.block(), None

    def member(self, cls, namespace=None):
        """One member of a class -> a list of nodes (a field declaration may make several)."""
        line = self.line()
        if self.type_decl_ahead():                      # a class inside a class: it joins the others
            self.nested.append(self.type_decl(namespace, outer=cls))
            return []
        attrs = self.attributes()
        mods = self.modifiers()
        if self.at("~"):
            self.err("finalizers are not supported")
        if "const" in mods:
            t = self.type()
            out = []
            while True:
                name = self.ident()
                self.expect("=")
                out.append(Node("field", line, name=name, type=t, mods=mods | {"static"}, init=self.expr(), const=True))
                if not self.accept(","):
                    break
            self.expect(";")
            return out
        if self.at_id(cls) and self.at("(", 1):         # a constructor
            self.pos += 1
            ps = self.params()
            chain = None
            if self.accept(":"):
                which = self.tok()[1]
                if not (self.at("base") or self.at("this")):
                    self.err("base(...) or this(...) expected")
                self.pos += 1
                chain = (which, self.args())
            block, e = self.body()
            if block is None:
                if e is None:
                    self.err("a constructor needs a body")
                block = Node("block", line, stmts=[Node("expr", line, e=e)])
            return [Node("sctor" if "static" in mods else "ctor", line, params=ps, chain=chain, body=block, mods=mods)]
        if self.at("event"):
            self.err("events are not supported: keep a delegate in a field and call it")
        if self.at("implicit") or self.at("explicit"):  # a conversion of the class's own
            how = self.tok()[1]
            self.pos += 1
            self.expect("operator")
            t = self.type()
            ps = self.params()
            block, e = self.body()
            return [Node("method", line, name="op_" + how, type=t, params=ps, body=block, expr=e, mods=mods,
                         tparams=[], attrs=attrs, op=how)]
        t = self.type()
        if self.at("operator"):                         # an operator of the class's own
            self.pos += 1
            op = self.tok()
            if op[0] == "kw" and op[1] in ("true", "false"):
                self.err("operator true and operator false are not supported")
            if op[0] != "op" or op[1] not in OPERATORS:
                self.err("this operator cannot be defined")
            self.pos += 1
            if op[1] == ">" and self.at(">"):
                self.pos += 1
                op = ("op", ">>", op[2])
            ps = self.params()
            block, e = self.body()
            return [Node("method", line, name="op_" + op[1], type=t, params=ps, body=block, expr=e, mods=mods,
                         tparams=[], attrs=attrs, op=op[1])]
        if self.at("this"):                             # T this[int i] { get; set; }
            self.pos += 1
            self.expect("[")
            index = self.params("]")
            name = "Item"
        else:
            index = None
            name = self.ident("the name of a member")
            if self.at(".") and self.tok(1)[0] in ("id", "kw"):
                self.err("a member written as Interface.Name is not supported: give the method the interface's name alone")
        if index is None and (self.at("(") or (self.at("<") and self.method_tparams_ahead())):
            tparams = self.type_params()
            ps = self.params()
            self.where_clauses()
            block, e = self.body()
            return [Node("method", line, name=name, type=t, params=ps, body=block, expr=e, mods=mods, tparams=tparams,
                         attrs=attrs, op=None)]
        if self.at("{") or self.at("=>"):               # a property
            get = set_ = None
            auto = False
            if self.accept("=>"):
                get = Node("accessor", line, body=None, expr=self.expr(), hidden=False)
                self.expect(";")
            else:
                self.expect("{")
                while not self.accept("}"):
                    aline = self.line()
                    self.attributes()
                    hidden = False      # { get; private set; }
                    while self.tok()[0] == "kw" and self.tok()[1] in ("private", "protected", "internal", "public", "readonly"):
                        hidden = hidden or self.tok()[1] != "readonly"
                        self.pos += 1
                    which = self.ident("get or set")
                    if which not in ("get", "set", "init"):
                        self.err("get or set expected, not %r" % which)
                    block, e = self.body()
                    acc = Node("accessor", aline, body=block, expr=e, hidden=hidden)
                    if block is None and e is None:
                        auto = True
                    if which == "get":
                        get = acc
                    else:
                        set_ = acc
            init = None
            if self.accept("="):
                init = self.expr()
                self.expect(";")
            return [Node("prop", line, name=name, type=t, get=get, set=set_, auto=auto, init=init, mods=mods, index=index,
                         attrs=attrs)]
        if index is not None:
            self.err("an indexer needs { get; } and perhaps set")
        out = []
        while True:                                     # fields
            init = None
            if self.accept("="):
                init = self.array_init() if self.at("{") else self.expr()
            out.append(Node("field", line, name=name, type=t, mods=mods, init=init, const=False, attrs=attrs))
            if not self.accept(","):
                break
            name = self.ident()
        self.expect(";")
        return out

    def method_tparams_ahead(self):
        """At a "<" behind a member's name: <T, U> and then "(" ?"""
        i = self.pos + 1
        while self.toks[i][0] == "id" or self.toks[i][:2] == ("op", ","):
            i += 1
        return self.toks[i][:2] == ("op", ">") and self.toks[i + 1][:2] == ("op", "(")

    # ---- statements ----
    def block(self):
        line = self.line()
        self.expect("{")
        stmts = []
        while not self.accept("}"):
            if self.tok()[0] == "eof":
                self.err("} missing", line)
            stmts.append(self.statement())
        return Node("block", line, stmts=self.fold_using(stmts))

    def decl_ahead(self):
        """Does a declaration of local variables start here?"""
        t = self.tok()
        if t[:2] == ("id", "var") and self.tok(1)[0] == "id":
            return True
        i = self.type_ahead(self.pos)
        if i is None or self.toks[i][0] != "id":
            return False
        return self.toks[i + 1][:2] in (("op", "="), ("op", ";"), ("op", ","), ("kw", "in"))

    def local(self, const=False):
        """Type name [= value] [, name ...]  (without the ; )"""
        line = self.line()
        t = None
        if self.at_id("var") and self.tok(1)[0] == "id":
            self.pos += 1
        else:
            t = self.type()
        decls = []
        while True:
            dline = self.line()
            name = self.ident()
            init = None
            if self.accept("="):
                init = self.array_init() if self.at("{") else self.expr()
            decls.append((name, init, dline))
            if not self.accept(","):
                break
        return Node("local", line, type=t, decls=decls, const=const)

    def array_init(self):
        """{ a, b, c }"""
        line = self.line()
        self.expect("{")
        items = []
        while not self.accept("}"):
            items.append(self.array_init() if self.at("{") else self.expr())
            if not self.accept(","):
                self.expect("}")
                break
        return Node("arrinit", line, items=items)

    def statement(self):
        line = self.line()
        if self.at_id("await") and self.at("using", 1):         # await using: a using (nothing runs meanwhile here)
            self.pos += 1
        t = self.tok()
        if self.at("{"):
            return self.block()
        if self.accept(";"):
            return Node("empty", line)
        if t[0] == "kw":
            k = t[1]
            if k == "if":
                self.pos += 1
                self.expect("(")
                c = self.expr()
                self.expect(")")
                a = self.statement()
                b = self.statement() if self.accept("else") else None
                return Node("if", line, cond=c, then=a, other=b)
            if k == "while":
                self.pos += 1
                self.expect("(")
                c = self.expr()
                self.expect(")")
                return Node("while", line, cond=c, body=self.statement())
            if k == "do":
                self.pos += 1
                body = self.statement()
                self.expect("while")
                self.expect("(")
                c = self.expr()
                self.expect(")")
                self.expect(";")
                return Node("do", line, cond=c, body=body)
            if k == "for":
                self.pos += 1
                self.expect("(")
                init = []
                if not self.at(";"):
                    if self.decl_ahead():
                        init.append(self.local())
                    else:
                        init.append(Node("expr", line, e=self.expr()))
                        while self.accept(","):
                            init.append(Node("expr", line, e=self.expr()))
                self.expect(";")
                cond = None if self.at(";") else self.expr()
                self.expect(";")
                step = []
                if not self.at(")"):
                    step.append(self.expr())
                    while self.accept(","):
                        step.append(self.expr())
                self.expect(")")
                return Node("for", line, init=init, cond=cond, step=step, body=self.statement())
            if k == "foreach":
                self.pos += 1
                self.expect("(")
                vt, names = None, None
                if self.at_id("var") and self.at("(", 1):       # foreach (var (key, value) in ...)
                    self.pos += 2
                    names = [self.ident()]
                    while self.accept(","):
                        names.append(self.ident())
                    self.expect(")")
                    name = None
                else:
                    if self.at_id("var") and self.tok(1)[0] == "id":
                        self.pos += 1
                    else:
                        vt = self.type()
                    name = self.ident()
                self.expect("in")
                e = self.expr()
                self.expect(")")
                return Node("foreach", line, type=vt, name=name, names=names, e=e, body=self.statement())
            if k == "switch":
                self.pos += 1
                self.expect("(")
                e = self.expr()
                self.expect(")")
                self.expect("{")
                sections = []
                while not self.accept("}"):
                    labels = []
                    while self.at("case") or self.at("default"):
                        if self.accept("default"):
                            labels.append(None)
                        else:
                            self.pos += 1
                            pline = self.line()
                            pat = self.pattern()
                            when = None
                            if self.at_id("when"):
                                self.pos += 1
                                when = self.expr()
                            if pat.kind == "pconst" and when is None:
                                labels.append(pat.e)    # an ordinary case
                            else:
                                labels.append(Node("pattern", pline, p=pat, when=when))
                        self.expect(":")
                    if not labels:
                        self.err("case or default expected")
                    stmts = []
                    while not (self.at("case") or self.at("default") or self.at("}")):
                        stmts.append(self.statement())
                    sections.append((labels, self.fold_using(stmts), line))
                return Node("switch", line, e=e, sections=sections)
            if k in ("break", "continue"):
                self.pos += 1
                self.expect(";")
                return Node(k, line)
            if k == "return":
                self.pos += 1
                e = None if self.at(";") else self.expr()
                self.expect(";")
                return Node("return", line, e=e)
            if k == "throw":
                self.pos += 1
                e = None if self.at(";") else self.expr()
                self.expect(";")
                return Node("throw", line, e=e)
            if k == "const":
                self.pos += 1
                s = self.local(const=True)
                self.expect(";")
                return s
            if k == "try":
                self.pos += 1
                body = self.block()
                catches = []
                while self.at("catch"):
                    cline = self.line()
                    self.pos += 1
                    ty = name = when = None
                    if self.accept("("):
                        ty = self.type()
                        if self.tok()[0] == "id":
                            name = self.ident()
                        self.expect(")")
                    if self.at_id("when"):
                        self.pos += 1
                        self.expect("(")
                        when = self.expr()
                        self.expect(")")
                    catches.append((ty, name, when, self.block(), cline))
                final = self.block() if self.accept("finally") else None
                if not catches and final is None:
                    self.err("try needs a catch or a finally")
                self.flags.add("try")
                return Node("try", line, body=body, catches=catches, final=final)
            if k == "using":
                self.pos += 1
                self.flags.add("try")
                if self.accept("("):
                    decl = e = None
                    if self.decl_ahead():
                        decl = self.local()
                    else:
                        e = self.expr()
                    self.expect(")")
                    return Node("using", line, decl=decl, e=e, body=self.statement())
                decl = self.local()             # using var x = ...;  (its body: see fold_using)
                self.expect(";")
                return Node("using", line, decl=decl, e=None, body=None)
            if k == "lock":                     # one thread: nothing to keep out
                self.pos += 1
                self.expect("(")
                e = self.expr()
                self.expect(")")
                return Node("block", line, stmts=[Node("expr", line, e=Node("discard", line, e=e)), self.statement()])
            if k == "unchecked" and self.at("{", 1):
                self.pos += 1
                return Node("uncheckedblock", line, body=self.block())
            if k in ("goto", "checked", "unchecked", "fixed", "unsafe"):
                what = {"goto": "goto is"}.get(k, k + " is")
                self.err("%s not supported" % what)
        if t[:2] == ("id", "yield") and (self.at("return", 1) or self.at("break", 1)):
            self.err("yield is not supported: fill a List and return it")
        if t[:2] == ("id", "var") and self.at("(", 1):  # var (a, b) = pair;
            self.pos += 2
            items = []
            while True:
                dline = self.line()
                items.append(Node("declexpr", dline, type=None, name=self.ident()))
                if not self.accept(","):
                    break
            self.expect(")")
            self.expect("=")
            value = self.expr()
            self.expect(";")
            return Node("expr", line, e=Node("assign", line, op="=", target=Node("tuple", line, items=items, names=None),
                                             value=value))
        waits = t[:2] == ("id", "await")                # await Something(...): no declaration
        if not waits and self.decl_ahead():
            s = self.local()
            self.expect(";")
            return s
        if not waits and self.localfunc_ahead():        # a function inside a method
            mods = set()
            while self.tok()[:2] in (("kw", "static"), ("id", "async"), ("kw", "unsafe"), ("kw", "extern")):
                mods.add(self.tok()[1])
                self.pos += 1
            ty = self.type()
            name = self.ident()
            tparams = self.type_params()
            ps = self.params()
            self.where_clauses()
            block, e = self.body()
            return Node("localfunc", line, name=name, type=ty, params=ps, tparams=tparams, body=block, expr=e, mods=mods)
        e = self.expr()
        self.expect(";")
        return Node("expr", line, e=e)

    def localfunc_ahead(self):
        """Type Name(  or  Type Name<T>(  where a statement begins: a function inside a method"""
        i = self.pos
        while self.toks[i][:2] in (("kw", "static"), ("id", "async"), ("kw", "unsafe"), ("kw", "extern")):
            i += 1
        j = self.type_ahead(i)
        if j is None or self.toks[j][0] != "id":
            return False
        k = j + 1
        if self.toks[k][:2] == ("op", "<"):
            while self.toks[k][:2] != ("op", ">"):
                if self.toks[k][0] == "eof" or self.toks[k][:2] in (("op", ";"), ("op", "(")):
                    return False
                k += 1
            k += 1
        return self.toks[k][:2] == ("op", "(")

    # ---- expressions ----
    def args(self):
        """( a, ref b, out var c, name: d ) -> a list of (mode, expression)"""
        self.expect("(")
        out = []
        while not self.accept(")"):
            line = self.line()
            mode = "in"
            name = None
            if self.tok()[0] == "id" and self.at(":", 1):       # name: value
                name = self.ident()
                self.pos += 1
            if self.at("ref") or self.at("out"):
                mode = self.tok()[1]
                self.pos += 1
            elif self.at("in") and self.tok(1)[0] == "id":
                self.pos += 1
            if mode == "out" and (self.at_id("var") and self.tok(1)[0] == "id" or
                                  (self.type_ahead(self.pos) is not None and
                                   self.toks[self.type_ahead(self.pos)][0] == "id" and
                                   self.toks[self.type_ahead(self.pos) + 1][:2] in (("op", ")"), ("op", ",")))):
                vt = None                               # out int n: a variable declared on the spot
                if self.at_id("var"):
                    self.pos += 1
                else:
                    vt = self.type()
                e = Node("outvar", line, type=vt, name=self.ident())
            else:
                e = self.expr()
            out.append((mode, Node("named", line, name=name, e=e) if name is not None else e))
            if not self.accept(","):
                self.expect(")")
                break
        return out

    def expr(self):
        line = self.line()
        lam = self.lambda_here()
        if lam is not None:
            return lam
        left = self.conditional()
        t = self.tok()
        if t[0] == "op" and t[1] in ASSIGN_OPS:
            self.pos += 1
            right = self.array_init() if self.at("{") else self.expr()
            return Node("assign", line, op=t[1], target=left, value=right)
        return left

    def lambda_here(self):
        """x => ...   (x, y) => ...   (int x) => { ... }   () => ...  -> the lambda, or None if none starts here"""
        line = self.line()
        start = self.pos
        while self.tok()[:2] in (("id", "async"), ("kw", "static")) and \
                (self.tok(1)[0] == "id" or self.tok(1)[:2] in (("op", "("), ("id", "async"), ("kw", "static"))):
            self.pos += 1
        if self.tok()[0] == "id" and self.at("=>", 1):
            params = [Node("param", line, name=self.ident(), type=None, mode="in")]
        elif self.at("(") and self.lambda_ahead():
            self.pos += 1
            params = []
            while not self.accept(")"):
                pline = self.line()
                mode = "in"
                if self.at("ref") or self.at("out"):
                    mode = self.tok()[1]
                    self.pos += 1
                ty = None
                if not (self.tok()[0] == "id" and self.tok(1)[:2] in (("op", ","), ("op", ")"))):
                    ty = self.type()
                params.append(Node("param", pline, name=self.ident(), type=ty, mode=mode))
                if not self.accept(","):
                    self.expect(")")
                    break
        else:
            self.pos = start
            return None
        self.expect("=>")
        if self.at("{"):
            return Node("lambda", line, params=params, body=self.block(), expr=None)
        return Node("lambda", line, params=params, body=None, expr=self.expr())

    def lambda_ahead(self):
        i, depth = self.pos, 0
        while True:
            t = self.toks[i]
            if t[0] == "eof":
                return False
            if t[:2] == ("op", "("):
                depth += 1
            elif t[:2] == ("op", ")"):
                depth -= 1
                if depth == 0:
                    return self.toks[i + 1][:2] == ("op", "=>")
            i += 1

    def conditional(self):
        line = self.line()
        c = self.coalesce()
        if self.at("?") and not self.at("[", 1):
            self.pos += 1
            a = self.expr()
            self.expect(":")
            b = self.expr()
            return Node("cond", line, cond=c, a=a, b=b)
        return c

    def coalesce(self):
        line = self.line()
        a = self.binary(0)
        if self.accept("??"):
            return Node("coalesce", line, a=a, b=self.coalesce())
        return a

    def binary(self, level):
        if level == len(BINARY):
            return self.unary()
        left = self.binary(level + 1)
        while True:
            t = self.tok()
            if t[0] not in ("op", "kw") or t[1] not in BINARY[level]:
                return left
            line = t[2]
            self.pos += 1
            if t[1] == "is":
                left = Node("ispat", line, e=left, p=self.pattern())
            elif t[1] == "as":
                left = Node("as", line, e=left, type=self.type(question=False))
            else:
                left = Node("binary", line, op=t[1], a=left, b=self.binary(level + 1))

    # ---- patterns: what stands behind "is", "case" and in a switch expression ----
    def pattern(self):
        line = self.line()
        p = self.pattern_and()
        while self.at_id("or"):
            self.pos += 1
            p = Node("por", line, a=p, b=self.pattern_and())
        return p

    def pattern_and(self):
        line = self.line()
        p = self.pattern_not()
        while self.at_id("and"):
            self.pos += 1
            p = Node("pand", line, a=p, b=self.pattern_not())
        return p

    def pattern_not(self):
        line = self.line()
        if self.at_id("not"):
            self.pos += 1
            return Node("pnot", line, p=self.pattern_not())
        return self.pattern_primary()

    PATTERN_END = (")", ";", ",", "&&", "||", "?", ":", "=>", "{", "]", "}", "==", "!=", "??")

    def pattern_primary(self):
        line = self.line()
        t = self.tok()
        if t[:2] == ("kw", "null"):
            self.pos += 1
            return Node("pconst", line, e=Node("null", line))
        if t[0] == "op" and t[1] in ("<", ">", "<=", ">="):
            self.pos += 1
            return Node("prel", line, op=t[1], e=self.binary(7))
        if t[:2] == ("id", "var") and self.tok(1)[0] == "id":
            self.pos += 1
            return Node("pvar", line, name=self.ident())
        if t[:2] == ("id", "_") and not self.at(".", 1):
            self.pos += 1
            return Node("pany", line)
        if self.at("{"):
            props = self.prop_patterns()
            name = self.ident() if self.tok()[0] == "id" and self.tok()[1] not in ("and", "or", "when") else None
            return Node("ptype", line, type=None, name=name, props=props, toks=None)
        if self.at("("):                                # ( pattern )
            self.pos += 1
            p = self.pattern()
            self.expect(")")
            return p
        start = self.pos
        j = self.type_ahead(self.pos)
        if j is not None:
            after = self.toks[j]
            names_it = after[0] == "id" and after[1] not in ("and", "or", "when")
            ends = (after[0] in ("op", "kw") and after[1] in self.PATTERN_END) or \
                (after[0] == "id" and after[1] in ("and", "or", "when")) or after[0] == "eof"
            if names_it or ends:
                ty = self.type(question=False)
                toks = self.toks[start:self.pos] + [("eof", None, line)]
                props = self.prop_patterns() if self.at("{") and (names_it or self.prop_pattern_ahead()) else None
                name = self.ident() if self.tok()[0] == "id" and self.tok()[1] not in ("and", "or", "when") else None
                return Node("ptype", line, type=ty, name=name, props=props, toks=toks)
        return Node("pconst", line, e=self.binary(7))

    def prop_pattern_ahead(self):
        """At a "{" behind a type in a pattern: { Name: ...  or { }"""
        return self.at("}", 1) or (self.tok(1)[0] == "id" and self.at(":", 2))

    def prop_patterns(self):
        """{ Name: pattern, Other: pattern }"""
        self.expect("{")
        out = []
        while not self.accept("}"):
            name = self.ident("the name of a property")
            self.expect(":")
            out.append((name, self.pattern()))
            if not self.accept(","):
                self.expect("}")
                break
        return out

    def cast_ahead(self):
        """At a "(": is it (Type) in front of something that is cast?"""
        i = self.type_ahead(self.pos + 1)
        if i is None or self.toks[i][:2] != ("op", ")"):
            return False
        first, after = self.toks[self.pos + 1], self.toks[i + 1]
        if first[0] == "kw":            # (int) ...: a type word can be nothing else
            return True
        if after[0] in ("id", "str", "interp", "int", "real", "char"):
            return True
        if after[0] == "kw":
            return after[1] not in ("is", "as")
        return after[:2] in (("op", "("), ("op", "!"), ("op", "~"))

    def unary(self):
        line = self.line()
        t = self.tok()
        if t[0] == "op":
            if t[1] in ("-", "+", "!", "~"):
                self.pos += 1
                return Node("unary", line, op=t[1], e=self.unary())
            if t[1] in ("++", "--"):
                self.pos += 1
                return Node("incdec", line, op=t[1], e=self.unary(), prefix=True)
            if t[1] == "(" and self.cast_ahead():
                self.pos += 1
                ty = self.type()
                self.expect(")")
                return Node("cast", line, type=ty, e=self.unary())
            if t[1] in ("&", "*"):
                self.err("pointers are not supported")
        return self.postfix(self.primary())

    def postfix(self, e):
        while True:
            line = self.line()
            if self.accept("."):
                e = Node("member", line, obj=e, name=self.ident("the name of a member"), targs=None)
                if self.at("<") and self.generic_call_ahead():
                    e.targs = self.type_args()
            elif self.at("?."):                         # a?.b...: the rest of the chain only if a is not null
                self.pos += 1
                hole = Node("hole", line)
                rest = Node("member", line, obj=hole, name=self.ident("the name of a member"), targs=None)
                if self.at("<") and self.generic_call_ahead():
                    rest.targs = self.type_args()
                return Node("nullcond", line, obj=e, hole=hole, rest=self.postfix(rest))
            elif self.at("switch") and self.at("{", 1):  # x switch { pattern => value, ... }
                self.pos += 2
                arms = []
                while not self.accept("}"):
                    aline = self.line()
                    pat = self.pattern()
                    when = None
                    if self.at_id("when"):
                        self.pos += 1
                        when = self.expr()
                    self.expect("=>")
                    arms.append((pat, when, self.expr(), aline))
                    if not self.accept(","):
                        self.expect("}")
                        break
                e = Node("switchx", line, e=e, arms=arms)
            elif self.at_id("with") and self.at("{", 1): # record with { X = 1 }
                self.pos += 2
                sets = []
                while not self.accept("}"):
                    name = self.ident()
                    self.expect("=")
                    sets.append((name, self.expr()))
                    if not self.accept(","):
                        self.expect("}")
                        break
                e = Node("with", line, e=e, sets=sets)
            elif self.at("("):
                e = Node("call", line, fn=e, args=self.args())
            elif self.at("[") and not self.at("]", 1):
                self.pos += 1
                idx = [self.expr()]
                while self.accept(","):                 # x[a, b]: an indexer with several parameters
                    idx.append(self.expr())
                if self.at_id("..") or self.at("^"):
                    self.err("ranges are not supported")
                self.expect("]")
                e = Node("index", line, obj=e, i=idx[0], rest=idx[1:])
            elif self.at("++") or self.at("--"):
                op = self.tok()[1]
                self.pos += 1
                e = Node("incdec", line, op=op, e=e, prefix=False)
            elif self.at("!") and not self.at("=", 1) and self.tok(1)[0] not in ("id", "int", "str", "char", "kw", "interp") \
                    and not self.at("(", 1):
                self.pos += 1               # x! : "trust me, it is not null"
            elif self.at("->"):
                self.err("pointers are not supported")
            else:
                return e

    def generic_call_ahead(self):
        """At a "<" behind a name: <Type, Type>( ?"""
        i = self.pos + 1
        while True:
            r = self.type_ahead2(i)
            if r is None:
                return False
            i, owed = r
            if owed:                    # F<List<int>>(...): the >> closes both
                return self.toks[i + 1][:2] == ("op", "(")
            if self.toks[i][:2] == ("op", ","):
                i += 1
                continue
            return self.toks[i][:2] == ("op", ">") and self.toks[i + 1][:2] == ("op", "(")

    def type_args(self):
        """<Type, Type> behind the name of a generic method that is called"""
        self.expect("<")
        out = []
        while True:
            out.append(self.type())
            if self.accept(","):
                continue
            if self.at(">>"):
                self.toks[self.pos] = ("op", ">", self.toks[self.pos][2])
                break
            self.expect(">")
            break
        return out

    def primary(self):
        line = self.line()
        t = self.tok()
        k, v = t[0], t[1]
        self.pos += 1
        if k == "int":
            return Node("int", line, value=v[0], suffix=v[1])
        if k == "real":
            return Node("real", line, text=v)
        if k == "char":
            return Node("char", line, value=v)
        if k == "str":
            return Node("str", line, value=v)
        if k == "interp":
            parts = []
            for p in v:
                if p[0] == "text":
                    parts.append(p)
                else:
                    sub = Parser(p[1], self.path, self.flags)
                    e = sub.expr()
                    if sub.tok()[0] != "eof":
                        sub.err("the { } of the string holds more than an expression")
                    parts.append(("hole", e, p[2], p[3]))
            return Node("interp", line, parts=parts)
        if k == "id":
            if v == "nameof" and self.at("("):
                self.pos += 1
                e = self.expr()
                self.expect(")")
                return Node("str", line, value=e.name)
            if self.at("<"):
                if self.generic_call_ahead():           # Name<T>(...)
                    return Node("name", line, name=v, targs=self.type_args())
                j = self.type_ahead(self.pos - 1)       # Name<T>.Member
                if j is not None and (v in GENERICS or self.toks[j][:2] == ("op", ".")) and self.toks[j - 1][:2] in (
                        ("op", ">"), ("op", ">>")):
                    self.pos -= 1
                    return Node("typeref", line, type=self.type())
            if v == "await" and self.tok()[0] in ("id", "kw", "str", "int") and not self.at("is") and not self.at("as"):
                return Node("await", line, e=self.unary())
            return Node("name", line, name=v, targs=None)
        if k == "kw":
            if v in ("true", "false"):
                return Node("bool", line, value=v == "true")
            if v == "null":
                return Node("null", line)
            if v == "this":
                return Node("this", line)
            if v == "base":
                return Node("base", line)
            if v in TYPE_KEYWORDS:      # int.Parse, string.Join ...
                return Node("typeref", line, type=Node("type", line, name=v, args=[], rank=0))
            if v == "new":
                return self.new(line)
            if v == "default":
                if self.accept("("):
                    ty = self.type()
                    self.expect(")")
                    return Node("default", line, type=ty)
                return Node("default", line, type=None)
            if v == "typeof":
                self.expect("(")
                ty = self.type()
                self.expect(")")
                return Node("typeof", line, type=ty)
            if v == "unchecked" and self.at("("):
                self.pos += 1
                e = self.expr()
                self.expect(")")
                return Node("unchecked", line, e=e)
            if v in ("checked", "unchecked"):
                self.err("%s is not supported" % v)
            if v == "stackalloc":
                self.err("stackalloc is not supported")
            if v == "throw":
                return Node("throwx", line, e=self.expr())
        if k == "op" and v == "(":
            e, name = self.tuple_part()
            if self.at(","):                            # (a, b): a tuple
                items, names = [e], [name]
                while self.accept(","):
                    e, name = self.tuple_part()
                    items.append(e)
                    names.append(name)
                self.expect(")")
                return Node("tuple", line, items=items, names=names if any(names) else None)
            self.expect(")")
            return Node("paren", line, e=e)
        if k == "op" and v == "[":                      # [a, b, c]: the values of a collection
            items = []
            while not self.accept("]"):
                if self.at_id(".."):
                    self.err("a .. spread inside [ ] is not supported")
                items.append(self.expr())
                if not self.accept(","):
                    self.expect("]")
                    break
            return Node("collexpr", line, items=items)
        self.pos -= 1
        self.err("an expression expected, not %s" % ("the end of the file" if k == "eof" else repr(self.show(t))))

    def tuple_part(self):
        """One part of (a, b): a value, name: value, or a variable declared on the spot (int x, var y)
        when the tuple is being assigned to. -> (node, name or None)"""
        line = self.line()
        if self.tok()[0] == "id" and self.at(":", 1):
            name = self.ident()
            self.pos += 1
            return self.expr(), name
        if self.at_id("var") and self.tok(1)[0] == "id" and self.tok(2)[:2] in (("op", ","), ("op", ")")):
            self.pos += 1
            return Node("declexpr", line, type=None, name=self.ident()), None
        j = self.type_ahead(self.pos)
        if j is not None and self.toks[j][0] == "id" and self.toks[j + 1][:2] in (("op", ","), ("op", ")")):
            ty = self.type()
            return Node("declexpr", line, type=ty, name=self.ident()), None
        return self.expr(), None

    def new(self, line):
        if self.at("[") and self.at("]", 1):            # new[] { a, b }
            self.pos += 2
            return Node("newarr", line, type=None, size=None, init=self.array_init())
        if self.at("("):                                # new(...): the type is what is expected there
            args = self.args()
            return Node("newobj", line, type=None, args=args, init=self.initializer() if self.at("{") else None)
        if self.at("{"):
            self.err("anonymous types are not supported: write a class or a record")
        # the element type of an array is read without its [..]: new int[n], new int[n][], new int[] {..}
        start = self.pos
        t = self.tok()
        if t[0] == "kw" and t[1] in TYPE_KEYWORDS:
            self.pos += 1
            ty = Node("type", line, name=t[1], args=[], rank=0)
        else:
            ty = self.type_no_rank()
        if self.at("["):
            self.pos += 1
            size = None if self.at("]") else self.expr()
            if self.at(","):
                self.err("arrays of several dimensions are not supported: use an array of arrays")
            self.expect("]")
            while self.at("[") and self.at("]", 1):     # new int[3][]: an array of arrays
                self.pos += 2
                ty = Node("type", line, name=ty.name, args=ty.args, rank=ty.rank + 1, qual=getattr(ty, "qual", None))
            init = self.array_init() if self.at("{") else None
            if size is None and init is None:
                self.err("new T[] needs a size or { values }")
            return Node("newarr", line, type=ty, size=size, init=init)
        args = self.args() if self.at("(") else []
        return Node("newobj", line, type=ty, args=args, init=self.initializer() if self.at("{") else None)

    def initializer(self):
        """{ X = 1, Y = 2 }   { 1, 2, 3 }   { ["a"] = 1 }   { { "a", 1 }, { "b", 2 } }
        -> a list of (kind, name or key, value, line)"""
        self.expect("{")
        init = []
        while not self.accept("}"):
            iline = self.line()
            if self.tok()[0] == "id" and self.at("=", 1):
                name = self.ident()
                self.pos += 1
                init.append(("member", name, self.array_init() if self.at("{") else self.expr(), iline))
            elif self.at("["):                          # [key] = value
                self.pos += 1
                key = self.expr()
                self.expect("]")
                self.expect("=")
                init.append(("index", key, self.expr(), iline))
            elif self.at("{"):                          # { key, value }
                self.pos += 1
                parts = []
                while not self.accept("}"):
                    parts.append(self.expr())
                    if not self.accept(","):
                        self.expect("}")
                        break
                init.append(("pair", None, parts, iline))
            else:
                init.append(("item", None, self.expr(), iline))
            if not self.accept(","):
                self.expect("}")
                break
        return init

    def type_no_rank(self):
        """A type name with its <arguments>, and no [] behind it."""
        line = self.line()
        name = self.ident("a type")
        qual = None
        while self.at(".") and self.tok(1)[0] == "id":
            self.pos += 1
            qual = (qual or []) + [name]
            name = self.ident()
        args = []
        if self.at("<"):
            self.pos += 1
            while True:
                args.append(self.type())
                if self.accept(","):
                    continue
                if self.at(">>"):
                    self.toks[self.pos] = ("op", ">", self.toks[self.pos][2])
                    break
                self.expect(">")
                break
        return Node("type", line, name=name, args=args, rank=0, qual=qual)


def parse(text, path, defines=None):
    """defines: the symbols #if sees in this file (the ones every file sees if nothing is said: lex.DEFINES)."""
    return Parser(tokens(text, path, defines), path).unit()
