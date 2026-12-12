"""lcs, the C# compiler for LinCPC: the part of .NET's library it knows.

Console, string, int, char, Math, Environment, GC, List<T>, StringBuilder:
each member a program names becomes a call of a routine of sdk/cs/csrt.cpp
(or less: Length is the word in front of a string). What is not listed here
is "not there (or not yet)".
"""
from .types import (Val, BOOL, BYTE, CHAR, SHORT, USHORT, INT, UINT, STRING, OBJECT, VOID, NULL, SB, PRIMS,
                    array_of, list_of)

LIMITS = {"int": INT, "uint": UINT, "short": SHORT, "ushort": USHORT, "byte": BYTE}
CHAR_TESTS = {"IsDigit": "cs_isdigit", "IsLetter": "cs_isletter", "IsLetterOrDigit": "cs_isalnum",
              "IsWhiteSpace": "cs_isspace", "IsUpper": "cs_isupper", "IsLower": "cs_islower"}


class Lib:
    BUILTIN_CLASSES = ("Console", "Math", "Environment", "GC")

    def type_by_name(self, name):
        return PRIMS.get(name)

    def ins(self, args, node, count=None, what=""):
        """The arguments of a library call as Vals (none of them ref or out)."""
        out = []
        for mode, e in args:
            if mode != "in":
                self.err("%s takes no %s argument" % (what, mode), node)
            out.append(self.value(e))
        if count is not None and len(out) not in (count if isinstance(count, tuple) else (count,)):
            self.err("%s takes %s argument%s, not %d" % (what, " or ".join(str(c) for c in (
                count if isinstance(count, tuple) else (count,))), "" if count == 1 else "s", len(out)), node)
        return out

    GROUP = {"cs_lremoveat": "cs_List", "cs_lfind": "cs_List"}      # routines that come with a class of the runtime

    def call(self, fn, vals, t, pure=True, fmt=None):
        """A call of a routine of the runtime with these Vals."""
        pre, codes = self.ordered(vals)
        code = (fmt % tuple(codes)) if fmt else "%s(%s)" % (fn, ", ".join(codes))
        self.rt(self.GROUP.get(fn, fn))
        return Val(self.seq(pre, code), t, pure=pure and all(v.pure for v in vals), simple=False)

    def length(self, v):
        return Val("((long)((unsigned *)%s)[-1])" % v.code, INT, pure=v.pure, simple=v.simple)

    # ---- Type.Member ----
    def lib_static_get(self, tname, name, node):
        if tname in LIMITS and name in ("MaxValue", "MinValue"):
            t = LIMITS[tname]
            return self.const(t.range()[name == "MaxValue"], t)
        if tname == "string" and name == "Empty":
            return self.const("", STRING)
        if tname == "Environment" and name == "NewLine":
            return self.const("\n", STRING)
        return None

    def write(self, args, nl, node):
        """Console.Write and Console.WriteLine"""
        if not args:
            if not nl:
                self.err("Console.Write needs something to write", node)
            return Val("%s()" % self.rt("cs_nl"), VOID, pure=False)
        if len(args) > 1:
            self.err("Console.Write%s(\"{0}\", ...) is not supported: write $\"...{value}...\"" % ("Line" if nl else ""), node)
        v = args[0]
        text = self.text_of(v)
        if text is not None:
            text += "\n" if nl else ""
            if not text:
                return Val("(0)", VOID)
            return Val("%s(%s)" % (self.rt("cs_w"), self.lit(text)), VOID, pure=False)
        if v.pieces is None and v.t is STRING:
            return Val("%s(%s)" % (self.rt("cs_wl" if nl else "cs_w"), v.code), VOID, pure=False)
        if v.pieces is None:
            v = self.build([(v, None, None)], node)
        pre, calls = v.pieces
        return Val(self.seq(pre + ["%s()" % self.rt("cs_b0")] + calls, "%s(%d)" % (self.rt("cs_bw"), nl)), VOID, pure=False)

    def lib_static_call(self, tname, name, args, node):
        what = "%s.%s" % (tname, name)
        if tname == "Console":
            if name in ("Write", "WriteLine"):
                return self.write(self.ins(args, node, what=what), name == "WriteLine", node)
            if name == "ReadLine":
                self.ins(args, node, 0, what)
                return Val("%s()" % self.rt("cs_readline"), STRING, pure=False)
            return None
        if tname == "string":
            if name == "IsNullOrEmpty":
                return self.call("cs_strnone", self.strs(args, node, 1, what), BOOL)
            if name == "Join":
                vals = self.ins(args, node, 2, what)
                sep = self.conv(vals[0], STRING, node, what="the separator")
                if vals[1].t is array_of(STRING):
                    return self.call("cs_join", [sep, vals[1]], STRING)
                if vals[1].t is list_of(STRING):
                    self.rt("cs_List")
                    return self.call("cs_join", [sep, vals[1]], STRING, fmt="cs_join(%s, (char **)cs_ltoarray(%s))")
                self.err("string.Join joins a string[] or a List<string> here, not %s %s" % (self.a(vals[1].t), vals[1].t), node)
            if name == "Concat":
                return self.build([(v, None, None) for v in self.ins(args, node, what=what)], node)
            if name == "CompareOrdinal":
                return self.call("cs_strcmp", self.strs(args, node, 2, what), INT)
            if name == "Compare":
                self.err("string.Compare goes by the rules of a language, which are not here: "
                         "string.CompareOrdinal compares the characters", node)
            if name == "Equals":
                return self.call("cs_streq", self.strs(args, node, 2, what), BOOL)
            return None
        if tname == "int":
            if name == "Parse":
                return self.call("cs_toint", self.strs(args, node, 1, what), INT)
            if name == "TryParse":
                if len(args) != 2 or args[0][0] != "in" or args[1][0] != "out":
                    self.err("int.TryParse(text, out number)", node)
                s = self.conv(self.value(args[0][1]), STRING, node, what="the text")
                e = args[1][1]
                if e.kind == "name" and e.name == "_" and self.lookup("_") is None:
                    out = self.temp("long")
                elif e.kind == "outvar":
                    if e.type is not None and self.type(e.type) is not INT:
                        self.err("int.TryParse gives an int", node)
                    out = self.hoist(e.name, INT, e).cname
                else:
                    v = self.value(e)
                    if v.t is not INT or not v.lval:
                        self.err("int.TryParse needs an int variable after out", node)
                    out = v.code
                return Val("%s(%s, &%s)" % (self.rt("cs_parse"), s.code, out), BOOL, pure=False)
            return None
        if tname == "char":
            vals = self.ins(args, node, 1, what)
            c = self.conv(vals[0], CHAR, node, what="the character")
            if name in CHAR_TESTS:
                return self.call(CHAR_TESTS[name], [c], BOOL)
            if name in ("ToUpper", "ToLower", "ToUpperInvariant", "ToLowerInvariant"):
                return self.call("cs_toupper" if "Upper" in name else "cs_tolower", [c], CHAR)
            return None
        if tname == "Math":
            if name == "Abs":
                vals = self.ins(args, node, 1, what)
                return self.call("cs_abs", [self.conv(vals[0], INT, node, what="the number")], INT)
            if name in ("Min", "Max"):
                vals = self.ins(args, node, 2, what)
                if vals[0].const is not None and vals[1].const is not None:
                    return self.const((min if name == "Min" else max)(vals[0].const, vals[1].const), INT)
                return self.call("cs_min" if name == "Min" else "cs_max",
                                 [self.conv(v, INT, node, what="the number") for v in vals], INT)
            return None
        if tname == "Environment" and name == "Exit":
            vals = self.ins(args, node, 1, what)
            return Val("exit((int)%s)" % self.conv(vals[0], INT, node).code, VOID, pure=False)
        if tname == "GC":
            if name == "Collect":
                return Val("cs_collect()", VOID, pure=False)
            if name == "CollectionCount":
                self.ins(args, node, 1, what)
                return Val("((long)cs_gcs)", INT)
            if name == "GetTotalMemory":
                self.ins(args, node, 1, what)
                return Val("((long)(unsigned)(cs_top - cs_heap))", INT)
            return None
        if tname == "object" and name == "ReferenceEquals":
            vals = self.ins(args, node, 2, what)
            return Val("((char *)%s == (char *)%s)" % (vals[0].code, vals[1].code), BOOL,
                       pure=vals[0].pure and vals[1].pure)
        return None

    def strs(self, args, node, count, what):
        return [self.conv(v, STRING, node, what="the argument of %s" % what) for v in self.ins(args, node, count, what)]

    # ---- value.Member ----
    def lib_get(self, ov, name, node):
        t = ov.t
        if name == "Length" and (t is STRING or t.kind == "array"):
            if ov.const is not None:
                return self.const(len(ov.const), INT)
            return self.length(ov)
        if name == "Count" and t.kind == "list":
            self.rt("cs_List")
            return Val("((long)%s->count)" % ov.code, INT, pure=ov.pure, simple=ov.simple)
        if name == "Length" and t is SB:
            self.rt("cs_Sb")
            return Val("((long)%s->n)" % ov.code, INT, pure=ov.pure, simple=ov.simple)
        return None

    def lib_call(self, ov, name, args, node):
        t = ov.t
        what = "%s.%s" % (t, name)
        if name == "ToString" and t is not SB:
            vals = self.ins(args, node, (0, 1), what)
            if vals:
                if vals[0].const is None or not isinstance(vals[0].const, str):
                    self.err("ToString(format) needs the format as a constant", node)
                return self.build([(ov, None, vals[0].const)], node)
            if t.is_obj():
                return Val("%s->ToString()" % ov.code, STRING, pure=False)
            return self.as_string(ov, node)
        if name == "Equals":
            vals = self.ins(args, node, 1, what)
            return self.equal("==", ov, vals[0], node)
        if name == "GetHashCode" or name == "GetType":
            self.err("%s is not supported" % name, node)
        if t is STRING:
            return self.string_call(ov, name, args, node, what)
        if t.kind == "list":
            return self.list_call(ov, name, args, node, what)
        if t is SB:
            return self.sb_call(ov, name, args, node, what)
        if name == "CompareTo" and t.is_num():
            vals = self.ins(args, node, 1, what)
            return self.call("cs_cmp", [self.conv(ov, INT, node), self.conv(vals[0], INT, node)], INT)
        return None

    def string_call(self, s, name, args, node, what):
        I = lambda v, w="the number": self.conv(v, INT, node, what=w)
        S = lambda v: self.conv(v, STRING, node, what="the argument of %s" % what)
        C = lambda v: self.conv(v, CHAR, node, what="the character")
        minus1, zero = Val("(-1)", INT, const=-1), Val("0", INT, const=0)
        if name == "Substring":
            vals = self.ins(args, node, (1, 2), what)
            return self.call("cs_substr", [s, I(vals[0]), I(vals[1]) if len(vals) == 2 else minus1], STRING)
        if name in ("IndexOf", "Contains"):
            vals = self.ins(args, node, (1, 2) if name == "IndexOf" else 1, what)
            start = I(vals[1]) if len(vals) == 2 else zero
            if vals[0].t is CHAR:
                v = self.call("cs_indexofc", [s, vals[0], start], INT)
            else:
                v = self.call("cs_indexof", [s, S(vals[0]), start], INT)
            if name == "Contains":
                return Val("(%s >= 0)" % v.code, BOOL, pure=v.pure, simple=False)
            return v
        if name == "LastIndexOf":
            vals = self.ins(args, node, 1, what)
            return self.call("cs_lastindexofc", [s, C(vals[0])], INT)
        if name in ("StartsWith", "EndsWith"):
            vals = self.ins(args, node, 1, what)
            return self.call("cs_starts" if name == "StartsWith" else "cs_ends", [s, S(vals[0])], BOOL)
        if name in ("ToUpper", "ToLower", "ToUpperInvariant", "ToLowerInvariant"):
            self.ins(args, node, 0, what)
            return self.call("cs_case", [s], STRING, fmt="cs_case(%%s, %d)" % ("Upper" in name))
        if name in ("Trim", "TrimStart", "TrimEnd"):
            self.ins(args, node, 0, what)
            return self.call("cs_trim", [s], STRING, fmt="cs_trim(%%s, %d)" % {"Trim": 3, "TrimStart": 1, "TrimEnd": 2}[name])
        if name in ("PadLeft", "PadRight"):
            vals = self.ins(args, node, (1, 2), what)
            fill = C(vals[1]) if len(vals) == 2 else Val("32", CHAR, const=32)
            return self.call("cs_pad", [s, I(vals[0], "the width"), fill], STRING,
                             fmt="cs_pad(%%s, %%s, %%s, %d)" % (name == "PadLeft"))
        if name == "Replace":
            vals = self.ins(args, node, 2, what)
            if vals[0].t is CHAR:
                return self.call("cs_replacec", [s, vals[0], C(vals[1])], STRING)
            return self.call("cs_replace", [s, S(vals[0]), S(vals[1])], STRING)
        if name == "Split":
            vals = self.ins(args, node, 1, what)
            return self.call("cs_split", [s, C(vals[0])], array_of(STRING))
        if name == "ToCharArray":
            self.ins(args, node, 0, what)
            return self.call("cs_tochars", [s], array_of(CHAR))
        if name == "CompareTo":
            self.err("CompareTo on strings goes by the rules of a language, which are not here: "
                     "string.CompareOrdinal(a, b) compares the characters", node)
        return None

    def list_call(self, l, name, args, node, what):
        self.rt("cs_List")
        e = l.t.elem
        ct = e.ctype()
        E = lambda v: self.conv(v, e, node, what="the element")
        I = lambda v: self.conv(v, INT, node, what="the index")

        def store(place, vals, v):
            """*(T *)place(...) = v: the value is worked out first, the place after (the list may grow)."""
            pre, codes = self.ordered(vals + [v])
            if not v.simple:
                t = self.temp(ct)
                pre.append("%s = %s" % (t, codes[-1]))
                codes[-1] = t
            return Val(self.seq(pre, "(*(%s *)%s(%s) = %s)" % (ct, place, ", ".join(codes[:-1]), codes[-1])), VOID, pure=False)

        def find(v):
            if e is STRING:
                return self.call("cs_lfinds", [l, v], INT)
            key = "(long)(unsigned)%s" if e.is_ref() else "(long)%s"
            return self.call("cs_lfind", [l, v], INT, fmt="cs_lfind(%s, " + key + ")")

        if name == "Add":
            vals = self.ins(args, node, 1, what)
            return store("cs_ladd", [l], E(vals[0]))
        if name == "Insert":
            vals = self.ins(args, node, 2, what)
            return store("cs_linsert", [l, I(vals[0])], E(vals[1]))
        if name == "Clear":
            self.ins(args, node, 0, what)
            return Val("cs_lclear(%s)" % l.code, VOID, pure=False)
        if name == "RemoveAt":
            vals = self.ins(args, node, 1, what)
            v = self.call("cs_lremoveat", [l, I(vals[0])], VOID, pure=False)
            return v
        if name in ("IndexOf", "Contains", "Remove"):
            vals = self.ins(args, node, 1, what)
            v = find(E(vals[0]))
            if name == "IndexOf":
                return v
            if name == "Contains":
                return Val("(%s >= 0)" % v.code, BOOL, pure=v.pure, simple=False)
            t = self.temp("cs_List *")
            return Val("(%s = %s, cs_lrem(%s, %s))" % (t, l.code, t, v.code.replace(l.code, t, 1)), BOOL, pure=False)
        if name == "ToArray":
            self.ins(args, node, 0, what)
            return Val("((%s *)cs_ltoarray(%s))" % (ct, l.code), array_of(e), pure=l.pure, simple=False)
        return None

    def sb_call(self, b, name, args, node, what):
        self.rt("cs_Sb")
        if name in ("Append", "AppendLine"):
            vals = self.ins(args, node, (0, 1) if name == "AppendLine" else 1, what)
            out = b
            if vals:
                v = vals[0]
                if v.t is CHAR:
                    out = self.call("cs_Sb", [b, v], SB, pure=False, fmt="cs_sbc(%s, %s)")
                elif v.t.is_num():
                    out = self.call("cs_sbi", [b, v], SB, pure=False, fmt="cs_sbi(%s, (long)%s)")
                else:
                    out = self.call("cs_Sb", [b, self.as_string(v, node)], SB, pure=False, fmt="cs_sbs(%s, %s)")
            if name == "AppendLine":
                out = Val("cs_sbc(%s, 10)" % out.code, SB, pure=False)
            return out
        if name == "ToString":
            self.ins(args, node, 0, what)
            return Val("%s->ToString()" % b.code, STRING, pure=b.pure, simple=False)
        if name == "Clear":
            self.ins(args, node, 0, what)
            return Val("cs_sbclear(%s)" % b.code, SB, pure=False)
        return None

    # ---- new ----
    def lib_new(self, t, n):
        what = "new %s" % t
        if t.kind == "list":
            self.rt("cs_List")
            e = t.elem
            vals = self.ins(n.args, n, (0, 1), what)
            room = self.conv(vals[0], INT, n, what="the capacity").code if vals else "0"
            code = "cs_lnew(%d, %s, %s)" % (e.shift(), e.refs(), room)
            if not n.init:
                return Val(code, t, pure=True, simple=False)
            tmp = self.temp("cs_List *")
            seq = ["%s = %s" % (tmp, code)]
            for kind, name, item, line in n.init:
                if kind != "item":
                    self.err("a List takes a list of values between { }", n)
                v = self.conv(self.value(item, e), e, item, what="the element")
                if not v.simple:
                    tv = self.temp(e.ctype())
                    seq.append("%s = %s" % (tv, v.code))
                    v = Val(tv, e)
                seq.append("*(%s *)cs_ladd(%s) = %s" % (e.ctype(), tmp, v.code))
            return Val(self.seq(seq, tmp), t, pure=False)
        if n.init:
            self.err("{ ... } after %s is not supported" % what, n)
        if t is SB:
            self.rt("cs_Sb")
            vals = self.ins(n.args, n, (0, 1), what)
            if vals and vals[0].t is STRING:
                return Val("cs_sbs(cs_sbnew(), %s)" % vals[0].code, SB, pure=vals[0].pure, simple=False)
            return Val("cs_sbnew()", SB, simple=False)
        if t is STRING:
            vals = self.ins(n.args, n, (1, 2), what)
            if len(vals) == 2:
                return self.call("cs_repeat", [self.conv(vals[0], CHAR, n, what="the character"),
                                               self.conv(vals[1], INT, n, what="the count")], STRING)
            if vals[0].t is array_of(CHAR):
                return self.call("cs_fromchars", vals, STRING)
            self.err("new string takes (char, count) or (char[])", n)
        if t is OBJECT:
            self.ins(n.args, n, 0, what)
            return Val("(new Object)", OBJECT, simple=False)
        return None
