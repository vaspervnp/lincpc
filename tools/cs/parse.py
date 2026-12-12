"""lcs, the C# compiler for LinCPC: from tokens to a tree.

Every node is a Node: its kind, the line it began on, and what belongs to
it as attributes. The kinds are listed where they are made.
"""
from .lex import CsError, Lexer, tokens

TYPE_KEYWORDS = ("bool", "byte", "sbyte", "short", "ushort", "int", "uint", "long", "ulong", "char", "float",
                 "double", "decimal", "string", "object", "void")
MODIFIERS = ("public", "private", "protected", "internal", "static", "virtual", "override", "abstract", "sealed",
             "readonly", "new", "extern", "unsafe", "volatile", "const")
ASSIGN_OPS = ("=", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "<<=", ">>=", "??=")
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
    def __init__(self, toks, path):
        self.toks, self.path, self.pos = toks, path, 0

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
        t = self.toks[min(i, len(self.toks) - 1)]
        if t[0] == "kw" and t[1] in TYPE_KEYWORDS:
            i += 1
        elif t[0] == "id":
            i += 1
            while self.toks[i][:2] == ("op", ".") and self.toks[i + 1][0] == "id":
                i += 2
            if self.toks[i][:2] == ("op", "<"):
                i += 1
                while True:
                    i = self.type_ahead(i)
                    if i is None:
                        return None
                    if self.toks[i][:2] == ("op", ","):
                        i += 1
                        continue
                    if self.toks[i][:2] == ("op", ">"):
                        i += 1
                        break
                    if self.toks[i][:2] == ("op", ">>"):        # List<List<int>>: the two > are one token
                        i += 1
                        break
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
                return i

    def type(self, question=True):
        """A type: Node type(name, args, rank, line). rank: how many [] follow.
        question: a ? behind it belongs to it (string? s), which after "is" it does not (x is T ? a : b)."""
        line = self.line()
        t = self.tok()
        if t[0] == "kw" and t[1] in TYPE_KEYWORDS:
            self.pos += 1
            name, args = t[1], []
        else:
            name = self.ident("a type")
            while self.at(".") and self.tok(1)[0] == "id":      # System.Text.StringBuilder: the last part counts
                self.pos += 1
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
        while True:
            if self.at("?") and question:   # string? x: a reference that may be null, as all of them here
                self.pos += 1
            elif self.at("[") and self.at("]", 1):
                self.pos += 2
                rank += 1
            elif self.at("[") and self.at(",", 1):
                self.err("arrays of several dimensions are not supported: use an array of arrays")
            else:
                break
        return Node("type", line, name=name, args=args, rank=rank)

    # ---- the file ----
    def unit(self):
        """-> Node unit(types, statements, namespace)"""
        types, stmts, namespace = [], [], None
        while self.tok()[0] != "eof":
            if self.at("using") and not self.at("(", 1) and not (self.tok(1)[0] == "id" and self.tok(1)[1] == "var"):
                self.pos += 1
                if self.at("static") or (self.tok()[0] == "id" and self.at("=", 1)):
                    self.err("using static and using aliases are not supported")
                self.ident()
                while self.accept("."):
                    self.ident()
                self.expect(";")
            elif self.at("namespace"):
                self.pos += 1
                name = self.ident()
                while self.accept("."):
                    name += "." + self.ident()
                namespace = name
                if self.accept(";"):
                    continue
                self.expect("{")
                while not self.accept("}"):
                    if self.tok()[0] == "eof":
                        self.err("} missing at the end of the namespace")
                    types.append(self.type_decl(namespace))
                namespace = None
            elif self.type_decl_ahead():
                types.append(self.type_decl(namespace))
            else:
                if types and not stmts:
                    self.err("statements outside a class must come before the classes of the file")
                stmts.append(self.statement())
        return Node("unit", 1, types=types, stmts=stmts)

    def type_decl_ahead(self):
        i = self.pos
        while self.toks[i][0] == "kw" and self.toks[i][1] in MODIFIERS or self.toks[i][:2] == ("id", "partial"):
            i += 1
        t = self.toks[i]
        return (t[0] == "kw" and t[1] in ("class", "struct", "interface", "enum", "delegate")) or t[:2] == ("id", "record")

    def modifiers(self):
        mods = set()
        while True:
            t = self.tok()
            if t[0] == "kw" and t[1] in MODIFIERS and not (t[1] == "new" and self.tok(1)[0] != "kw" and
                                                           not self.type_ahead(self.pos + 1)):
                mods.add(t[1])
                self.pos += 1
            elif t[:2] == ("id", "partial"):
                self.err("partial classes are not supported")
            elif t[:2] == ("id", "required") and self.tok(1)[0] in ("kw", "id"):
                self.pos += 1
            else:
                return mods

    def type_decl(self, namespace):
        line = self.line()
        if self.at("["):
            self.err("attributes are not supported")
        mods = self.modifiers()
        t = self.tok()
        self.pos += 1
        if t[:2] == ("kw", "enum"):
            name = self.ident()
            if self.accept(":"):
                self.type()
            self.expect("{")
            members = []
            while not self.accept("}"):
                mline = self.line()
                mname = self.ident()
                value = self.expr() if self.accept("=") else None
                members.append((mname, value, mline))
                if not self.accept(","):
                    self.expect("}")
                    break
            self.accept(";")
            return Node("enum", line, name=name, members=members, namespace=namespace)
        if t[:2] != ("kw", "class"):
            what = {"struct": "structs are", "interface": "interfaces are", "delegate": "delegates are",
                    "record": "records are"}.get(t[1], "this is")
            self.err("%s not supported yet" % what, line)
        name = self.ident()
        if self.at("<"):
            self.err("generic classes of your own are not supported yet (List<T> is there)", line)
        base = None
        if self.accept(":"):
            base = self.type()
            if self.at(","):
                self.err("interfaces are not supported yet: a class has one base class", line)
        if self.at_id("where"):
            self.err("generic classes of your own are not supported yet", line)
        self.expect("{")
        members = []
        while not self.accept("}"):
            if self.tok()[0] == "eof":
                self.err("} missing at the end of class %s" % name)
            members += self.member(name)
        self.accept(";")
        return Node("class", line, name=name, base=base, mods=mods, members=members, namespace=namespace)

    def params(self):
        self.expect("(")
        ps = []
        while not self.accept(")"):
            line = self.line()
            mode = "in"
            if self.at("ref") or self.at("out"):
                mode = self.tok()[1]
                self.pos += 1
            elif self.at("params"):
                self.err("params is not supported")
            elif self.at("this"):
                self.err("extension methods are not supported")
            elif self.at("in"):
                self.pos += 1
            t = self.type()
            n = self.ident()
            if self.at("="):
                self.err("default values of parameters are not supported")
            ps.append(Node("param", line, name=n, type=t, mode=mode))
            if not self.accept(","):
                self.expect(")")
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

    def member(self, cls):
        """One member of a class -> a list of nodes (a field declaration may make several)."""
        line = self.line()
        if self.at("["):
            self.err("attributes are not supported")
        mods = self.modifiers()
        if self.type_decl_ahead():
            self.err("a class inside a class is not supported: put it beside it")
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
            return [Node("ctor", line, params=ps, chain=chain, body=block, mods=mods)]
        if self.at("implicit") or self.at("explicit") or self.at("event") or self.at("delegate"):
            self.err("%s members are not supported" % self.tok()[1])
        t = self.type()
        if self.at("operator"):
            self.err("operators of your own are not supported yet")
        if self.at("this"):
            self.err("indexers of your own are not supported yet")
        name = self.ident("the name of a member")
        if self.at("<"):
            self.err("generic methods are not supported yet")
        if self.at("("):
            ps = self.params()
            if self.at_id("where"):
                self.err("generic methods are not supported yet")
            block, e = self.body()
            return [Node("method", line, name=name, type=t, params=ps, body=block, expr=e, mods=mods)]
        if self.at("{") or self.at("=>"):               # a property
            get = set_ = None
            auto = False
            if self.accept("=>"):
                get = Node("accessor", line, body=None, expr=self.expr())
                self.expect(";")
            else:
                self.expect("{")
                while not self.accept("}"):
                    aline = self.line()
                    while self.tok()[0] == "kw" and self.tok()[1] in ("private", "protected", "internal", "public"):
                        self.pos += 1
                    which = self.ident("get or set")
                    if which not in ("get", "set", "init"):
                        self.err("get or set expected, not %r" % which)
                    block, e = self.body()
                    acc = Node("accessor", aline, body=block, expr=e)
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
            return [Node("prop", line, name=name, type=t, get=get, set=set_, auto=auto, init=init, mods=mods)]
        out = []
        while True:                                     # fields
            init = None
            if self.accept("="):
                init = self.array_init() if self.at("{") else self.expr()
            out.append(Node("field", line, name=name, type=t, mods=mods, init=init, const=False))
            if not self.accept(","):
                break
            name = self.ident()
        self.expect(";")
        return out

    # ---- statements ----
    def block(self):
        line = self.line()
        self.expect("{")
        stmts = []
        while not self.accept("}"):
            if self.tok()[0] == "eof":
                self.err("} missing", line)
            stmts.append(self.statement())
        return Node("block", line, stmts=stmts)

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
                vt = None
                if self.at_id("var") and self.tok(1)[0] == "id":
                    self.pos += 1
                else:
                    vt = self.type()
                name = self.ident()
                self.expect("in")
                e = self.expr()
                self.expect(")")
                return Node("foreach", line, type=vt, name=name, e=e, body=self.statement())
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
                            labels.append(self.expr())
                            if self.at_id("when"):
                                self.err("case ... when is not supported")
                        self.expect(":")
                    if not labels:
                        self.err("case or default expected")
                    stmts = []
                    while not (self.at("case") or self.at("default") or self.at("}")):
                        stmts.append(self.statement())
                    sections.append((labels, stmts, line))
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
            if k in ("try", "lock", "using", "goto", "checked", "unchecked", "fixed", "unsafe"):
                what = {"try": "try and catch are", "using": "using statements are", "goto": "goto is"}.get(k, k + " is")
                self.err("%s not supported yet" % what)
        if t[:2] == ("id", "yield") and (self.at("return", 1) or self.at("break", 1)):
            self.err("yield is not supported")
        if t[:2] == ("id", "await"):
            self.err("await is not supported")
        if self.decl_ahead():
            s = self.local()
            self.expect(";")
            return s
        if t[0] in ("id", "kw") and self.type_ahead(self.pos) is not None and \
                self.toks[self.type_ahead(self.pos)][0] == "id" and self.toks[self.type_ahead(self.pos) + 1][:2] == ("op", "("):
            self.err("functions inside a method are not supported: make it a method of the class")
        e = self.expr()
        self.expect(";")
        return Node("expr", line, e=e)

    # ---- expressions ----
    def args(self):
        """( a, ref b, out var c ) -> a list of (mode, expression)"""
        self.expect("(")
        out = []
        while not self.accept(")"):
            line = self.line()
            mode = "in"
            if self.at("ref") or self.at("out"):
                mode = self.tok()[1]
                self.pos += 1
            if self.tok()[0] == "id" and self.at(":", 1):
                self.err("named arguments are not supported")
            if mode == "out" and (self.at_id("var") and self.tok(1)[0] == "id" or
                                  (self.type_ahead(self.pos) is not None and
                                   self.toks[self.type_ahead(self.pos)][0] == "id" and
                                   self.toks[self.type_ahead(self.pos) + 1][:2] in (("op", ")"), ("op", ",")))):
                vt = None                               # out int n: a variable declared on the spot
                if self.at_id("var"):
                    self.pos += 1
                else:
                    vt = self.type()
                out.append((mode, Node("outvar", line, type=vt, name=self.ident())))
            else:
                out.append((mode, self.expr()))
            if not self.accept(","):
                self.expect(")")
                break
        return out

    def expr(self):
        line = self.line()
        if (self.tok()[0] == "id" and self.at("=>", 1)) or (self.at("(") and self.lambda_ahead()):
            self.err("lambdas are not supported yet")
        left = self.conditional()
        t = self.tok()
        if t[0] == "op" and t[1] in ASSIGN_OPS:
            self.pos += 1
            if t[1] == "??=":
                self.err("??= is not supported")
            right = self.array_init() if self.at("{") else self.expr()
            return Node("assign", line, op=t[1], target=left, value=right)
        return left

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
                negated = False
                if self.at_id("not"):
                    self.pos += 1
                    negated = True
                if self.accept("null"):
                    left = Node("isnull", line, e=left, negated=negated)
                    continue
                ty = self.type(question=False)
                name = None
                if self.tok()[0] == "id" and not self.at_id("and") and not self.at_id("or"):
                    name = self.ident()
                left = Node("is", line, e=left, type=ty, name=name, negated=negated)
            elif t[1] == "as":
                left = Node("as", line, e=left, type=self.type(question=False))
            else:
                left = Node("binary", line, op=t[1], a=left, b=self.binary(level + 1))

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
        if t[:2] == ("id", "await") and self.tok(1)[0] in ("id", "kw"):
            self.err("await is not supported")
        return self.postfix(self.primary())

    def postfix(self, e):
        while True:
            line = self.line()
            if self.accept("."):
                e = Node("member", line, obj=e, name=self.ident("the name of a member"))
                if self.at("<") and self.generic_call_ahead():
                    self.err("generic methods are not supported yet")
            elif self.at("?."):
                self.err("?. is not supported yet: compare with null")
            elif self.at("("):
                e = Node("call", line, fn=e, args=self.args())
            elif self.at("[") and not self.at("]", 1):
                self.pos += 1
                idx = [self.expr()]
                if self.at(","):
                    self.err("arrays of several dimensions are not supported")
                if self.at_id("..") or self.at("^"):
                    self.err("ranges are not supported")
                self.expect("]")
                e = Node("index", line, obj=e, i=idx[0])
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
        i = self.type_ahead(self.pos + 1)
        return i is not None and self.toks[i][:2] == ("op", ">") and self.toks[i + 1][:2] == ("op", "(")

    def primary(self):
        line = self.line()
        t = self.tok()
        k, v = t[0], t[1]
        self.pos += 1
        if k == "int":
            return Node("int", line, value=v[0], unsigned=v[1] == "u")
        if k == "real":
            self.err("numbers with a fraction (float, double, decimal) are not supported yet", line)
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
                    sub = Parser(p[1], self.path)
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
            if v in GENERICS and self.at("<") and self.type_ahead(self.pos - 1) is not None:
                self.pos -= 1
                return Node("typeref", line, type=self.type())
            return Node("name", line, name=v)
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
                self.err("typeof is not supported")
            if v in ("checked", "unchecked"):
                self.err("%s is not supported" % v)
            if v == "stackalloc":
                self.err("stackalloc is not supported")
            if v == "throw":
                self.err("throw as an expression is not supported: make it a statement")
        if k == "op" and v == "(":
            e = self.expr()
            if self.at(","):
                self.err("tuples are not supported")
            self.expect(")")
            return Node("paren", line, e=e)
        self.pos -= 1
        self.err("an expression expected, not %s" % ("the end of the file" if k == "eof" else repr(self.show(t))))

    def new(self, line):
        if self.at("[") and self.at("]", 1):            # new[] { a, b }
            self.pos += 2
            return Node("newarr", line, type=None, size=None, init=self.array_init())
        if self.at("("):
            self.err("new() without a type is not supported: name the class")
        if self.at("{"):
            self.err("anonymous types are not supported")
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
                ty = Node("type", line, name=ty.name, args=ty.args, rank=ty.rank + 1)
            init = self.array_init() if self.at("{") else None
            if size is None and init is None:
                self.err("new T[] needs a size or { values }")
            return Node("newarr", line, type=ty, size=size, init=init)
        args = self.args() if self.at("(") else []
        init = None
        if self.at("{"):                                # { X = 1, Y = 2 } or { 1, 2, 3 }
            self.pos += 1
            init = []
            while not self.accept("}"):
                iline = self.line()
                if self.tok()[0] == "id" and self.at("=", 1):
                    name = self.ident()
                    self.pos += 1
                    init.append(("member", name, self.expr(), iline))
                elif self.at("[") or self.at("{"):
                    self.err("this kind of initializer is not supported")
                else:
                    init.append(("item", None, self.expr(), iline))
                if not self.accept(","):
                    self.expect("}")
                    break
        return Node("newobj", line, type=ty, args=args, init=init)

    def type_no_rank(self):
        """A type name with its <arguments>, and no [] behind it."""
        line = self.line()
        name = self.ident("a type")
        while self.at(".") and self.tok(1)[0] == "id":
            self.pos += 1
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
        return Node("type", line, name=name, args=args, rank=0)


def parse(text, path):
    return Parser(tokens(text, path), path).unit()
