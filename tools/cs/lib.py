"""lcs, the C# compiler for LinCPC: the part of .NET's library it knows.

Console, string, int, char, Math, Environment, GC, List<T>, StringBuilder:
each member a program names becomes a call of a routine of sdk/cs/csrt.cpp
(or less: Length is the word in front of a string). What is not listed here
is "not there (or not yet)".
"""
import math

from .parse import Node
from .types import (Val, BOOL, BYTE, CHAR, SHORT, USHORT, INT, UINT, SBYTE, LONG, ULONG, FLOAT, DOUBLE, DECIMAL, STRING,
                    OBJECT, VOID, NULL, SB, TYPEOBJ, PRIMS, array_of, list_of)
from .nums import single

LIMITS = {"int": INT, "uint": UINT, "short": SHORT, "ushort": USHORT, "byte": BYTE, "sbyte": SBYTE, "long": LONG,
          "ulong": ULONG, "char": CHAR}
REALS = {"float": FLOAT, "double": DOUBLE}
CHAR_TESTS = {"IsDigit": "cs_isdigit", "IsLetter": "cs_isletter", "IsLetterOrDigit": "cs_isalnum",
              "IsWhiteSpace": "cs_isspace", "IsUpper": "cs_isupper", "IsLower": "cs_islower"}


class Lib:
    BUILTIN_CLASSES = ("Console", "Math", "MathF", "Environment", "GC", "BitConverter", "Task", "Thread")

    def type_by_name(self, name):
        return PRIMS.get(name)

    def ins(self, args, node, count=None, what="", wants=()):
        """The arguments of a library call as Vals (none of them ref or out). wants: the types they are
        going to be given to, where that helps (a lambda, new(), null)."""
        out = []
        for k, (mode, e) in enumerate(args):
            if mode != "in":
                self.err("%s takes no %s argument" % (what, mode), node)
            if e.kind == "named":
                e = e.e
            out.append(self.value(e, wants[k] if k < len(wants) else None))
        if count is not None and len(out) not in (count if isinstance(count, tuple) else (count,)):
            self.err("%s takes %s argument%s, not %d" % (what, " or ".join(str(c) for c in (
                count if isinstance(count, tuple) else (count,))), "" if count == 1 else "s", len(out)), node)
        return out

    GROUP = {"cs_lremoveat": "cs_List", "cs_lfind": "cs_List", "cs_lfindo": "cs_List"}  # routines that come with a class of the runtime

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
        if tname in REALS:
            t = REALS[tname]
            big = 3.4028234663852886e38 if t is FLOAT else 1.7976931348623157e308
            tiny = 1.401298464324817e-45 if t is FLOAT else 5e-324
            values = {"MaxValue": big, "MinValue": -big, "Epsilon": tiny, "NaN": math.nan,
                      "PositiveInfinity": math.inf, "NegativeInfinity": -math.inf}
            if name in values:
                return self.const(values[name], t)
        if tname == "decimal":
            values = {"Zero": 0, "One": 1, "MinusOne": -1, "MaxValue": (1 << 96) - 1, "MinValue": -((1 << 96) - 1)}
            if name in values:
                return Val(self.number(values[name], DECIMAL), DECIMAL)
        if tname == "Math" and name in ("PI", "E"):
            return self.const(math.pi if name == "PI" else math.e, DOUBLE)
        if tname == "string" and name == "Empty":
            return self.const("", STRING)
        if tname == "Environment" and name == "NewLine":
            return self.const("\n", STRING)
        if tname == "Task" and name == "CompletedTask":
            return Val("0", self.task_of(VOID))
        return None

    def write(self, args, nl, node):
        """Console.Write and Console.WriteLine"""
        if not args:
            if not nl:
                self.err("Console.Write needs something to write", node)
            return Val("%s()" % self.rt("cs_nl"), VOID, pure=False)
        if len(args) > 1:               # Console.WriteLine("{0} and {1}", a, b)
            args = [self.composite(args, node, "Console.Write%s" % ("Line" if nl else ""))]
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

    def composite(self, vals, node, what):
        """A format with {0}, {1,5}, {2:X4} and the values for it: the string."""
        fmt = vals[0].const
        if not isinstance(fmt, str):
            self.err("%s with several arguments takes a format first, written out as a constant: \"{0} and {1}\"" % what, node)
        parts, text, i = [], "", 0
        while i < len(fmt):
            ch = fmt[i]
            if ch in "{}" and fmt[i + 1:i + 2] == ch:
                text += ch
                i += 2
            elif ch == "{":
                j = fmt.find("}", i)
                if j < 0:
                    self.err("the format %r has a { without its }" % fmt, node)
                item, _, how = fmt[i + 1:j].partition(":")
                num, _, align = item.partition(",")
                if not num.strip().isdigit() or int(num) + 1 >= len(vals):
                    self.err("the format %r asks for a value that is not there: {%s}" % (fmt, item), node)
                if text:
                    parts.append((self.const(text, STRING), None, None))
                    text = ""
                parts.append((vals[int(num) + 1], align.strip() or None, how or None))
                i = j + 1
            elif ch == "}":
                self.err("the format %r has a } without its {" % fmt, node)
            else:
                text += ch
                i += 1
        if text:
            parts.append((self.const(text, STRING), None, None))
        return self.build(parts, node)

    def enumerable_call(self, name, vals, node):
        """Enumerable.Name(values...): a method of the prelude called by the compiler itself."""
        line = getattr(node, "line", 0)
        fn = Node("member", line, obj=Node("name", line, name="Enumerable", targs=None), name=name, targs=None)
        return self.expr(Node("call", line, fn=fn, args=[("in", Node("raw", line, val=v)) for v in vals]))

    def lib_static_call(self, tname, name, args, node):
        what = "%s.%s" % (tname, name)
        if tname == "Task":
            return self.task_static(name, args, node)
        if tname == "Thread" and name == "Sleep":
            v = self.conv(self.ins(args, node, 1, what)[0], INT, node, what="the milliseconds")
            return Val("%s(%s)" % (self.rt("cs_sleep"), v.code), VOID, pure=False)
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
                vals = self.ins(args, node, what=what)
                if not vals:
                    self.err("string.Join takes a separator and what to join", node)
                sep = self.conv(vals[0], STRING if vals[0].t is not CHAR else CHAR, node, what="the separator")
                if sep.t is CHAR:
                    sep = self.as_string(sep, node)
                if len(vals) == 2 and vals[1].t is array_of(STRING):
                    return self.call("cs_join", [sep, vals[1]], STRING)
                if len(vals) == 2 and vals[1].t is list_of(STRING):
                    self.rt("cs_List")
                    return self.call("cs_join", [sep, vals[1]], STRING, fmt="cs_join(%s, (char **)cs_ltoarray(%s))")
                if len(vals) == 2 and self.elem_of(vals[1].t) is not None and vals[1].t is not STRING:
                    return self.enumerable_call("cs_join", [sep, vals[1]], node)
                parts = []                  # string.Join(", ", a, b, c)
                for k, v in enumerate(vals[1:]):
                    parts += ([(sep, None, None)] if k else []) + [(v, None, None)]
                return self.build(parts, node)
            if name == "Format":
                return self.composite(self.ins(args, node, what=what), node, what)
            if name == "IsNullOrWhiteSpace":
                return self.call("cs_strblank", self.strs(args, node, 1, what), BOOL)
            if name == "Concat":
                return self.build([(v, None, None) for v in self.ins(args, node, what=what)], node)
            if name == "CompareOrdinal":
                return self.call("cs_strcmp", self.strs(args, node, 2, what), INT)
            if name == "Compare":           # by the order of .NET's invariant culture, or by the codes
                vals = self.ins(args, node, (2, 3), what)
                a, b = [self.conv(v, STRING, node, what="the argument of %s" % what) for v in vals[:2]]
                how = 0
                if len(vals) == 3:
                    c = vals[2].const
                    if vals[2].t is BOOL and c is not None:
                        how = 1 if c else 0
                    elif vals[2].t.kind == "enum" and vals[2].t.name == "StringComparison" and c is not None:
                        how = {4: 2, 5: 3}.get(c, c & 1)
                    else:
                        self.err("the third argument of string.Compare is true, false or a StringComparison", node)
                if how == 2:
                    return self.call("cs_strcmp", [a, b], INT)
                if how == 3:
                    return self.call("cs_stricmp", [a, b], INT)
                return self.call("cs_strcoll", [a, b], INT, fmt="cs_strcoll(%%s, %%s, %d)" % how)
            if name == "Equals":
                vals = self.ins(args, node, (2, 3), what)
                return self.str_equals(vals[0], vals[1], vals[2] if len(vals) == 3 else None, node)
            return None
        if tname == "decimal":
            if name == "Parse":
                v = self.strs(args, node, 1, what)[0]
                return Val("%s(%s, %s)" % (self.rt("cs_tom"), self.place_for(DECIMAL), v.code), DECIMAL, pure=False)
            if name == "TryParse":
                if len(args) != 2 or args[0][0] != "in" or args[1][0] != "out":
                    self.err("decimal.TryParse(text, out number)", node)
                v = self.conv(self.value(args[0][1]), STRING, node, what="the text")
                e = args[1][1]
                if e.kind == "name" and e.name == "_" and self.lookup("_") is None:
                    out = self.temp(DECIMAL.ctype())
                elif e.kind == "outvar":
                    out = self.var_place(self.hoist(e.name, DECIMAL, e))
                else:
                    target = self.value(e)
                    if target.t is not DECIMAL or not target.lval:
                        self.err("decimal.TryParse needs a decimal variable after out", node)
                    out = target.place
                return Val("%s(%s, &%s)" % (self.rt("cs_mparse"), v.code, out), BOOL, pure=False)
            if name in ("Round", "Floor", "Ceiling", "Truncate", "Abs", "Max", "Min"):
                return self.math(name, self.ins(args, node, what=what), node, what, False)
            return None
        if tname in LIMITS or tname in REALS:
            t = LIMITS.get(tname) or REALS[tname]
            if name == "Parse" and t is not CHAR:
                s = self.strs(args, node, 1, what)[0]
                if t is INT:
                    return self.call("cs_toint", [s], INT)
                if t in (LONG, ULONG):
                    return Val("%s(%s, %s, %d)" % (self.rt("cs_toq"), self.place_for(t), s.code, t is LONG), t, pure=False)
                if t is DOUBLE:
                    return Val("%s(%s, %s)" % (self.rt("cs_tod"), self.place_for(t), s.code), t, pure=False)
                if t is FLOAT:
                    return Val("%s(%s)" % (self.rt("cs_tof"), s.code), t, pure=False)
                lo, hi = t.range()      # the small ones: read as an int that must be in range
                return Val("((%s)%s(%s, %s, %s))" % (t.ctype(), self.rt("cs_tosmall"), s.code, self.number(lo, INT),
                                                     self.number(hi, INT)), t, pure=False)
            if name == "TryParse" and t is not CHAR:
                if len(args) != 2 or args[0][0] != "in" or args[1][0] != "out":
                    self.err("%s.TryParse(text, out number)" % tname, node)
                s = self.conv(self.value(args[0][1]), STRING, node, what="the text")
                e = args[1][1]
                if e.kind == "name" and e.name == "_" and self.lookup("_") is None:
                    out = self.temp(t.ctype())
                elif e.kind == "outvar":
                    if e.type is not None and self.type(e.type) is not t:
                        self.err("%s.TryParse gives %s %s" % (tname, self.a(t), t), node)
                    out = self.hoist(e.name, t, e).cname
                else:
                    v = self.value(e)
                    if v.t is not t or not v.lval:
                        self.err("%s.TryParse needs %s %s variable after out" % (tname, self.a(t), t), node)
                    out = v.place
                    if getattr(v, "local", None):
                        self.assigned.add(v.local)
                if t is INT:
                    return Val("%s(%s, &%s)" % (self.rt("cs_parse"), s.code, out), BOOL, pure=False)
                if t in (LONG, ULONG):
                    return Val("%s(%s, &%s, %d)" % (self.rt("cs_qparse"), s.code, out, t is LONG), BOOL, pure=False)
                if t is DOUBLE:
                    return Val("%s(%s, &%s)" % (self.rt("cs_dparse"), s.code, out), BOOL, pure=False)
                if t is FLOAT:
                    return Val("%s(%s, &%s)" % (self.rt("cs_fparse"), s.code, out), BOOL, pure=False)
                lo, hi = t.range()
                tmp = self.temp("long")
                return Val("(%s(%s, &%s) && %s >= %s && %s <= %s ? (%s = (%s)%s, 1) : (%s = 0, 0))"
                           % (self.rt("cs_parse"), s.code, tmp, tmp, self.number(lo, INT), tmp, self.number(hi, INT),
                              out, t.ctype(), tmp, out), BOOL, pure=False)
            if t.real and name in ("IsNaN", "IsInfinity", "IsFinite", "IsPositiveInfinity", "IsNegativeInfinity"):
                v = self.conv(self.ins(args, node, 1, what)[0], DOUBLE, node, what="the number")
                which = {"IsNaN": 1, "IsInfinity": 6, "IsFinite": 8, "IsPositiveInfinity": 2, "IsNegativeInfinity": 4}[name]
                return Val("%s(%s, %d)" % (self.rt("cs_dclass"), v.code, which), BOOL, pure=v.pure, simple=False)
            if tname != "char":
                return None
        if tname == "char":
            vals = self.ins(args, node, 1, what)
            c = self.conv(vals[0], CHAR, node, what="the character")
            if name in CHAR_TESTS:
                return self.call(CHAR_TESTS[name], [c], BOOL)
            if name in ("ToUpper", "ToLower", "ToUpperInvariant", "ToLowerInvariant"):
                return self.call("cs_toupper" if "Upper" in name else "cs_tolower", [c], CHAR)
            return None
        if tname in ("Math", "MathF"):
            return self.math(name, self.ins(args, node, what=what), node, what, tname == "MathF")
        if tname == "BitConverter":     # the bits of a number as another kind of number
            v = self.ins(args, node, 1, what)[0]
            if name in ("DoubleToInt64Bits", "DoubleToUInt64Bits") and v.t is DOUBLE:
                return Val(v.code, LONG if "Int64" in name and "U" not in name else ULONG, pure=v.pure, simple=v.simple)
            if name in ("Int64BitsToDouble", "UInt64BitsToDouble"):
                v = self.conv(v, LONG if name[0] == "I" else ULONG, node, what="the bits")
                return Val(v.code, DOUBLE, pure=v.pure, simple=v.simple)
            if name in ("SingleToInt32Bits", "SingleToUInt32Bits") and v.t is FLOAT:
                fill, x = self.keep(v)
                t = INT if name == "SingleToInt32Bits" else UINT
                return Val("(%s, *(%s *)&%s)" % (fill, t.ctype(), x.code), t, pure=v.pure, simple=False)
            if name in ("Int32BitsToSingle", "UInt32BitsToSingle"):
                fill, x = self.keep(self.conv(v, INT if name[0] == "I" else UINT, node, what="the bits"))
                return Val("(%s, *(float *)&%s)" % (fill, x.code), FLOAT, pure=v.pure, simple=False)
            return None
        if tname == "Environment" and name == "GetCommandLineArgs":
            self.ins(args, node, 0, what)
            return Val("%s()" % self.rt("cs_cmdline"), array_of(STRING), pure=False)
        if tname == "Environment" and name == "Exit":
            vals = self.ins(args, node, 1, what)
            return Val("exit((int)%s)" % self.conv(vals[0], INT, node).code, VOID, pure=False)
        if tname == "GC":
            if name == "Collect":
                return Val("%s()" % self.rt("cs_gc"), VOID, pure=False)
            if name == "CollectionCount":
                self.ins(args, node, 1, what)
                return Val("((long)cs_gcs)", INT)
            if name == "GetTotalMemory":
                self.ins(args, node, 1, what)
                return Val("((long)(unsigned)(cs_top - cs_heap))", INT)
            return None
        if tname == "object" and name == "Equals":
            vals = [self.conv(v, OBJECT, node) for v in self.ins(args, node, 2, what)]
            return self.call("cs_oeq", vals, BOOL, fmt="cs_oeq((Object *)%s, (Object *)%s)")
        if tname == "object" and name == "ReferenceEquals":
            vals = self.ins(args, node, 2, what)
            return Val("((char *)%s == (char *)%s)" % (vals[0].code, vals[1].code), BOOL,
                       pure=vals[0].pure and vals[1].pure)
        return None

    def str_equals(self, a, b, how, node):
        """a.Equals(b), a.Equals(b, StringComparison.OrdinalIgnoreCase)"""
        a = self.conv(a, STRING, node, what="the first string")
        b = self.conv(b, STRING, node, what="the string to compare with")
        if how is None:
            return self.call("cs_streq", [a, b], BOOL)
        if how.t.kind != "enum" or how.t.name != "StringComparison" or how.const is None:
            self.err("Equals takes a StringComparison as its last argument", node)
        if how.const & 1:
            return self.call("cs_stricmp", [a, b], BOOL, fmt="(cs_stricmp(%s, %s) == 0)")
        return self.call("cs_streq", [a, b], BOOL)

    def strs(self, args, node, count, what):
        return [self.conv(v, STRING, node, what="the argument of %s" % what) for v in self.ins(args, node, count, what)]

    # ---- value.Member ----
    def lib_get(self, ov, name, node):
        t = ov.t
        if name == "Length" and (t is STRING or t.kind == "array"):
            if ov.const is not None:
                return self.const(len(ov.const), INT)
            return self.length(self.nn(ov))
        if name == "Count" and t.kind == "list":
            self.rt("cs_List")
            ov = self.nn(ov)
            return Val("((long)%s->count)" % ov.code, INT, pure=ov.pure, simple=ov.simple)
        if name == "Length" and t is SB:
            self.rt("cs_Sb")
            ov = self.nn(ov)
            return Val("((long)%s->n)" % ov.code, INT, pure=ov.pure, simple=ov.simple)
        if t is TYPEOBJ:
            if name == "FullName":
                return Val(ov.code, STRING, const=ov.const, pure=ov.pure, simple=ov.simple)
            if name == "Name":
                if ov.const is not None:
                    return self.const(ov.const.split(".")[-1], STRING)
                return Val("%s(%s)" % (self.rt("cs_tshort"), ov.code), STRING, pure=ov.pure, simple=False)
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
            if t.is_obj() or t.kind == "class":
                return Val("%s->ToString()" % self.nn(ov).code, STRING, pure=False)
            return self.as_string(ov, node)
        if name == "Equals":
            if t is STRING:
                vals = self.ins(args, node, (1, 2), what)
                return self.str_equals(ov, vals[0], vals[1] if len(vals) == 2 else None, node)
            vals = self.ins(args, node, 1, what)
            if t.kind in ("class", "iface", "object", "nullable"):
                pre, (a, b) = self.ordered([self.nn(ov), self.conv(vals[0], OBJECT, node)])
                return Val(self.seq(pre, "%s->Equals((Object *)%s)" % (a, b)), BOOL, pure=False)
            return self.equal("==", ov, vals[0], node)
        if name == "GetType":
            self.ins(args, node, 0, what)
            if not (t.is_obj() or t.kind == "class"):
                return Val(self.lit(self.type_full_name(t)), TYPEOBJ, const=self.type_full_name(t))
            self.uses_tname = True
            ov = self.nn(ov)
            return Val("%s->cs_tname()" % ov.code, TYPEOBJ, pure=ov.pure, simple=False)
        if name == "GetHashCode":
            self.ins(args, node, 0, what)
            if t is STRING:
                return self.call("cs_shash", [self.nn(ov)], INT)
            if t.is_small() or t is BOOL or t.kind == "enum":
                return Val("((long)%s)" % ov.code, INT, pure=ov.pure, simple=ov.simple)
            if t is DECIMAL:
                return Val("%s(%s)" % (self.rt("cs_mhash"), ov.code), INT, pure=ov.pure, simple=False)
            if t.big:
                fill, x = self.keep(ov)
                return Val("(%s, (long)(%s.lo ^ %s.hi))" % (fill, x.place or x.code[2:-1], x.place or x.code[2:-1]), INT,
                           pure=ov.pure, simple=False)
            if t is FLOAT:
                fill, x = self.keep(ov)
                return Val("(%s, *(long *)&%s)" % (fill, x.code), INT, pure=ov.pure, simple=False)
            if t.kind in ("class", "iface", "object", "nullable"):
                return Val("%s->GetHashCode()" % self.nn(ov).code, INT, pure=False)
            return Val("((long)(unsigned)%s)" % self.nn(ov).code, INT, pure=ov.pure, simple=False)
        if t is STRING:
            return self.string_call(self.nn(ov), name, args, node, what)
        if t.kind == "list":
            return self.list_call(self.nn(ov), name, args, node, what)
        if t is SB:
            return self.sb_call(self.nn(ov), name, args, node, what)
        if name == "CompareTo" and (t.kind == "enum" or t is BOOL):
            vals = self.ins(args, node, 1, what)
            if vals[0].t is not t:
                self.err("CompareTo compares with another %s" % t, node)
            return self.call("cs_cmp", [ov, vals[0]], INT, fmt="cs_cmp((long)%s, (long)%s)")
        if name == "CompareTo" and t.is_num():
            vals = self.ins(args, node, 1, what)
            other = self.conv(vals[0], t, node, what="the number to compare with")
            if t.big or t.real or t is UINT:    # -1, 0 or 1 from two comparisons
                pre, (a, b) = self.ordered([ov, other])
                x, y = Val(a, t), Val(b, t)
                less, more = self.compare_big("<", x, y, t) if t is not UINT else Val("(%s < %s)" % (a, b), BOOL), \
                    self.compare_big(">", x, y, t) if t is not UINT else Val("(%s > %s)" % (a, b), BOOL)
                if not (ov.simple and other.simple):
                    (f1, x), (f2, y) = self.keep(Val(a, t)), self.keep(Val(b, t))
                    pre += [f1, f2]
                    less = self.compare_big("<", x, y, t) if t is not UINT else Val("(%s < %s)" % (x.code, y.code), BOOL)
                    more = self.compare_big(">", x, y, t) if t is not UINT else Val("(%s > %s)" % (x.code, y.code), BOOL)
                return Val(self.seq(pre, "(%s ? (long)(-1) : %s ? (long)1 : (long)0)" % (less.code, more.code)), INT,
                           pure=ov.pure and other.pure, simple=False)
            return self.call("cs_cmp", [self.conv(ov, INT, node), self.conv(other, INT, node)], INT)
        return None

    def math(self, name, vals, node, what, single_only):
        """Math.Name(...)"""
        n = len(vals)
        if not all(v.t.is_num() for v in vals):
            self.err("%s works on numbers" % what, node)
        if name in ("Abs", "Min", "Max") and n == (1 if name == "Abs" else 2):
            t = vals[0].t if n == 1 else self.promote(vals[0], vals[1], node, what)
            if t.is_small() and t not in (UINT,):
                t = INT
            vals = [self.conv(v, t, node, what="the number") for v in vals]
            if all(v.const is not None for v in vals):
                c = abs(vals[0].const) if n == 1 else (min if name == "Min" else max)(vals[0].const, vals[1].const)
                return self.const(c, t)
            if t is INT:
                return self.call({"Abs": "cs_abs", "Min": "cs_min", "Max": "cs_max"}[name], vals, INT)
            if name == "Abs":
                if t in (UINT, ULONG):
                    return vals[0]
                if t is DECIMAL:
                    return Val("%s(%s, %s)" % (self.rt("cs_mabs"), self.place_for(t), vals[0].code), t, pure=vals[0].pure,
                               simple=False)
                if t is LONG:
                    return Val("%s(%s, %s)" % (self.rt("cs_qabs"), self.place_for(t), vals[0].code), t, pure=vals[0].pure, simple=False)
                if t is DOUBLE:
                    return Val("%s(%s, %s)" % (self.rt("cs_dabs"), self.place_for(t), vals[0].code), t, pure=vals[0].pure, simple=False)
                fill, x = self.keep(vals[0])
                return Val("(%s, %s < 0.0 ? -%s : %s)" % (fill, x.code, x.code, x.code), t, pure=vals[0].pure, simple=False)
            pre, codes = self.ordered(vals)     # Min, Max: the two are kept and compared
            (f1, x), (f2, y) = self.keep(Val(codes[0], t)), self.keep(Val(codes[1], t))
            if t.big or t.real:
                test = self.compare_big("<" if name == "Min" else ">", x, y, t).code
            else:
                test = "(%s %s %s)" % (x.code, "<" if name == "Min" else ">", y.code)
            return Val(self.seq(pre + [f1, f2], "(%s ? %s : %s)" % (test, x.code, y.code)), t,
                       pure=all(v.pure for v in vals), simple=False)
        if name == "Sign" and n == 1:
            v = vals[0]
            zero = self.const(0.0 if v.t.real else 0, v.t if (v.t.big or v.t.real or v.t is UINT) else INT)
            fill, x = self.keep(self.conv(v, zero.t, node))
            less, more = self.binop("<", x, zero, node), self.binop(">", x, zero, node)
            return Val("(%s, %s ? (long)(-1) : %s ? (long)1 : (long)0)" % (fill, less.code, more.code), INT,
                       pure=v.pure, simple=False)
        if vals and vals[0].t is DECIMAL and name in ("Round", "Floor", "Ceiling", "Truncate") and n in (1, 2):
            places = "0"
            if n == 2:
                if name != "Round":
                    return None
                places = "(int)%s" % self.conv(vals[1], INT, node, what="the number of digits").code
            how = {"Round": 0, "Floor": 2, "Ceiling": 3, "Truncate": 4}[name]
            return Val("%s(%s, %s, %s, %d)" % (self.rt("cs_mround"), self.place_for(DECIMAL), vals[0].code, places, how),
                       DECIMAL, pure=vals[0].pure, simple=False)
        # what is left works on double (Math) or float (MathF)
        real = FLOAT if single_only else DOUBLE
        one = {"Sqrt": "cs_dsqrt", "Floor": "cs_dfloor", "Ceiling": "cs_dceil", "Truncate": "cs_dtrunc",
               "Sin": "cs_dsin", "Cos": "cs_dcos", "Tan": "cs_dtan", "Atan": "cs_datan", "Exp": "cs_dexp",
               "Log": "cs_dlog", "Log10": "cs_dlog10", "Log2": "cs_dlog2", "Asin": "cs_dasin", "Acos": "cs_dacos",
               "Cbrt": "cs_dcbrt"}
        two = {"Pow": "cs_dpow", "Atan2": "cs_datan2"}
        ds = [self.conv(v, DOUBLE, node, what="the number") for v in vals]
        if name in one and n == 1:
            r = Val("%s(%s, %s)" % (self.rt(one[name]), self.place_for(DOUBLE), ds[0].code), DOUBLE, pure=ds[0].pure, simple=False)
        elif name in two and n == 2:
            pre, codes = self.ordered(ds)
            r = Val(self.seq(pre, "%s(%s, %s, %s)" % (self.rt(two[name]), self.place_for(DOUBLE), codes[0], codes[1])),
                    DOUBLE, pure=all(v.pure for v in ds), simple=False)
        elif name == "Round" and n in (1, 2):
            places = self.conv(vals[1], INT, node, what="the number of digits") if n == 2 else self.const(0, INT)
            pre, codes = self.ordered([ds[0], places])
            r = Val(self.seq(pre, "%s(%s, %s, (int)%s)" % (self.rt("cs_dround"), self.place_for(DOUBLE), codes[0], codes[1])),
                    DOUBLE, pure=ds[0].pure, simple=False)
        else:
            return None
        return self.conv(r, FLOAT, node, explicit=True) if single_only else r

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
            vals = self.ins(args, node, 1, what)
            return self.call("cs_strcoll", [s, S(vals[0])], INT, fmt="cs_strcoll(%s, %s, 0)")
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
            last = Val(codes[-1], e)
            if not v.simple or "->" in codes[-1]:       # (a field may be the list's own: list.Add(list.Count))
                fill, last = self.keep(last)
                pre.append(fill)
            return Val(self.seq(pre, self.put("(*(%s *)%s(%s))" % (ct, place, ", ".join(codes[:-1])), last)), VOID, pure=False)

        def find(v):
            if e is STRING:
                return self.call("cs_lfinds", [l, v], INT)
            if e.kind in ("class", "iface", "object", "nullable"):
                return self.call("cs_lfindo", [l, v], INT, fmt="cs_lfindo(%s, (Object *)%s)")
            if e is DECIMAL:
                self.err("looking for a decimal in a List is not supported: go through it", node)
            if e.big:
                return self.call("cs_lfindq", [l, v], INT)
            if e is FLOAT:
                self.err("looking for a float in a List is not supported", node)
            key = "(long)(unsigned)%s" if e.is_ref() else "(long)%s"
            return self.call("cs_lfind", [l, v], INT, fmt="cs_lfind(%s, " + key + ")")

        if name == "Add":
            vals = self.ins(args, node, 1, what, [e])
            return store("cs_ladd", [l], E(vals[0]))
        if name == "Insert":
            vals = self.ins(args, node, 2, what, [None, e])
            return store("cs_linsert", [l, I(vals[0])], E(vals[1]))
        if name == "Clear":
            self.ins(args, node, 0, what)
            return Val("cs_lclear(%s)" % l.code, VOID, pure=False)
        if name == "RemoveAt":
            vals = self.ins(args, node, 1, what)
            v = self.call("cs_lremoveat", [l, I(vals[0])], VOID, pure=False)
            return v
        if name in ("IndexOf", "Contains", "Remove"):
            vals = self.ins(args, node, 1, what, [e])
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
                elif v.t.is_small() and v.t is not UINT:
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
                    fill, v = self.keep(v)
                    seq.append(fill)
                seq.append(self.put("(*(%s *)cs_ladd(%s))" % (e.ctype(), tmp), v))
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
