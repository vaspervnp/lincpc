#!/usr/bin/env python3
"""lcc - a small C++ compiler for LinCPC programs.

    tools/lcc.py prog.cpp [-o prog] [--pages N] [-I dir ...] [-S] [--small | --fast]

It runs on the PC and writes a LinCPC executable (format LX, see
src/k1/exec.asm): the source is translated to Z80 assembler, which RASM
assembles together with the start-up code and the functions of the C
library that the program uses (sdk/lib). -S keeps the assembler as prog.s.

For size: functions that compile to the same bytes are kept once, and
lines that are repeated in many places become routines those places call
(outline). That is done outside loops; --small does it inside loops too
(the smallest program, somewhat slower), --fast not at all. A source can
name functions that are to be left alone: #pragma speed name ... (the
whole function), #pragma loops name ... (its loops); name* stands for
every function that starts so.

The language is the C core plus a good part of C++:

  types        void, char (8 bits, unsigned), int and short (16 bits), long
               (32 bits), float (32 bits, IEEE; double is the same), unsigned,
               bool, pointers, arrays, struct / class, references, typedef
  functions    prototypes, recursion, "..." for printf-like ones, several
               with one name (overloading), struct arguments and results
  statements   if else, while, do, for, switch case default, break,
               continue, return, blocks, declarations anywhere
  expressions  all C operators, with && || ?: and assignment forms
  classes      data members, member functions (inline or Name::f), this,
               constructors (with ": member(value)" lists) and destructors,
               one base class, virtual functions, operators (operator+ ...),
               new, new T[n], delete
  templates    template <class T> for functions and classes, <int N> too
  streams      cout << a << "text" << endl;   cin >> number;  cin >> buffer;
  the rest     // and /* */ comments, #include, #define NAME value,
               #ifdef #ifndef #else #endif, enum, true, false, sizeof, casts

Not there: several base classes, exceptions, namespaces (std:: is accepted
and ignored), function pointers, default arguments, static members,
lambdas, the standard containers, macros with parameters, goto.
"""
import argparse, math, os, re, struct, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


class CError(Exception):
    pass


# =============================================================================
# types and symbols
# =============================================================================
class Type:
    def __init__(self, kind, to=None, n=0, unsigned=False, st=None):
        self.kind, self.to, self.n, self.unsigned, self.st = kind, to, n, unsigned, st
        self.copy = False               # a reference made for a struct passed by value
        self.boolean = False            # a char that prints as a number

    def size(self):
        k = self.kind
        if k in ("char", "void"):
            return 1
        if k in ("int", "ptr", "ref", "ostream", "istream"):
            return 2
        if k in ("long", "float"):
            return 4
        if k == "arr":
            return self.n * self.to.size()
        if k == "struct":
            if not self.st.complete:
                raise CError("the size of %s is not known yet" % self.st.name)
            return self.st.size
        raise CError("this has no size")

    def ptrlike(self):
        return self.kind in ("ptr", "arr")

    def wide(self):                     # kept in DEHL
        return self.kind in ("long", "float")

    def arith(self):
        return self.kind in ("char", "int", "long", "float")

    def scalar(self):
        return self.kind in ("char", "int", "ptr", "long", "float")

    def tag(self):                      # for the names of template instances
        k = self.kind
        if k in ("ptr", "ref"):
            return self.to.tag() + "p"
        if k == "arr":
            return self.to.tag() + "a%d" % self.n
        if k == "struct":
            return self.st.tag
        return ("u" if self.unsigned and k in ("int", "long") else "") + k

    def __repr__(self):
        k = self.kind
        if k == "ptr":
            return "%r*" % self.to
        if k == "ref":
            return "%r&" % self.to
        if k == "arr":
            return "%r[%d]" % (self.to, self.n)
        if k == "struct":
            return self.st.name
        return ("unsigned " if self.unsigned else "") + k


INT, UINT, CHAR, VOID = Type("int"), Type("int", unsigned=True), Type("char"), Type("void")
LONG, ULONG, FLOAT = Type("long"), Type("long", unsigned=True), Type("float")
OSTREAM, ISTREAM, ENDL = Type("ostream"), Type("istream"), Type("endl")


def ptr(t):
    return Type("ptr", to=t)


def same(a, b):
    """The same type? (const is not kept, so it does not count)"""
    if a.kind != b.kind:
        return a.ptrlike() and b.ptrlike() and same(a.to, b.to)
    if a.kind in ("ptr", "ref", "arr"):
        return same(a.to, b.to)
    if a.kind == "struct":
        return a.st is b.st
    return a.unsigned == b.unsigned or a.kind not in ("int", "long")


class Var:
    def __init__(self, name, type, kind, label=None, off=0):
        self.name, self.type, self.kind, self.label, self.off = name, type, kind, label, off


class Func:
    def __init__(self, name, label, ret, params, varargs=False, cls=None):
        self.name, self.label, self.ret, self.params = name, label, ret, params
        self.varargs, self.cls, self.defined = varargs, cls, False
        self.vslot, self.pure = None, False     # its place in the class's table, if virtual
        self.sret = ret.kind == "struct"        # the caller says where the result goes


class Struct:
    def __init__(self, name, tag=None):
        self.name, self.tag = name, tag or name
        self.fields, self.methods = {}, {}
        self.size, self.complete = 0, False
        self.base = None
        self.vptr = None                # where an object keeps the address of its table
        self.vtable = []                # the virtual functions, base class first

    def field(self, name):
        st = self
        while st:
            if name in st.fields:
                return st.fields[name]
            st = st.base
        return None

    def find(self, name):
        """The member functions called name: those of the nearest class that has any."""
        st = self
        while st:
            if st.methods.get(name):
                return st.methods[name]
            st = st.base
        return []

    def derives(self, other):
        st = self
        while st:
            if st is other:
                return True
            st = st.base
        return False


class Template:
    def __init__(self, kind, name, params, start, patterns=None):
        self.kind, self.name, self.params, self.start, self.patterns = kind, name, params, start, patterns


# =============================================================================
# the preprocessor and the lexer
# =============================================================================
KEYWORDS = set("""void char int short unsigned signed bool const struct class if else while do for
switch case default break continue return sizeof new delete this true false enum extern static
public private protected using namespace typedef long float double operator virtual template
typename inline explicit nullptr override""".split())

PUNCT = ["<<=", ">>=", "...", "->", "++", "--", "<<", ">>", "<=", ">=", "==", "!=", "&&", "||",
         "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "::",
         "+", "-", "*", "/", "%", "&", "|", "^", "~", "!", "<", ">", "=", "?", ":", ";", ",",
         ".", "(", ")", "[", "]", "{", "}"]
TOKEN = re.compile(r"""\s*(?:(\d+\.\d*(?:[eE][-+]?\d+)?|\.\d+(?:[eE][-+]?\d+)?|\d+[eE][-+]?\d+)([fFlL]?)"""
                   r"""|(0[xX][0-9a-fA-F]+|\d+)([uUlL]*)|([A-Za-z_]\w*)|("(?:[^"\\]|\\.)*")|('(?:[^'\\]|\\.)+')|(%s))"""
                   % "|".join(re.escape(p) for p in PUNCT))
ESC = {"n": 10, "t": 9, "r": 13, "0": 0, "\\": 92, "'": 39, '"': 34, "a": 7, "b": 8, "e": 27}


def fbits(x):
    """The 32 bits of x as an IEEE single."""
    try:
        return struct.unpack("<I", struct.pack("<f", x))[0]
    except OverflowError:
        return 0x7F800000 if x > 0 else 0xFF800000


def fvalue(bits):
    return struct.unpack("<f", struct.pack("<I", bits & 0xFFFFFFFF))[0]


def unescape(body, where):
    out, i = [], 0
    while i < len(body):
        c = body[i]
        if c == "\\":
            i += 1
            c = body[i]
            if c == "x":
                m = re.match(r"[0-9a-fA-F]{1,2}", body[i + 1:])
                if not m:
                    raise CError("%s: bad \\x escape" % where)
                out.append(int(m.group(0), 16))
                i += len(m.group(0))
            elif c in "01234567":           # octal, up to three digits (\\0, \\033)
                m = re.match(r"[0-7]{1,3}", body[i:])
                out.append(int(m.group(0), 8) & 255)
                i += len(m.group(0)) - 1
            elif c in ESC:
                out.append(ESC[c])
            else:
                raise CError("%s: unknown escape \\%s" % (where, c))
        else:
            out.append(ord(c) & 255)
        i += 1
    return out


class Source:
    """Reads the files, obeys the # lines and hands out tokens."""

    def __init__(self, path, incdirs):
        self.incdirs, self.defines, self.tokens = incdirs, {"__LINCPC__": "1"}, []
        self.everypart = set()          # #pragma everypart: functions every part gets a copy of
        self.even = 0                   # #pragma evenlocals: every variable of a function begins at an even place of
                                        # its frame, so that every word on the stack does (sdk/cs/csrt.cpp)
        self.newfn = None               # #pragma new: the function "new Class" gets its memory from
        self.checks = {}                # #pragma nonzero: functions that are a test for zero, done in line
        self.elems = {}                 # #pragma element: functions f(p, long) done by a routine that takes p in BC
                                        # and the long in DEHL, or f(p) by one that takes p in HL: [the routine,
                                        # the function it calls (or none)]
        self.first = []                 # #pragma first: functions (name, or start*) that go to the front of part 0
        self.part = []                  # #pragma part: functions that begin a new part (tools/mklx.py)
        self.behind = {}                # #pragma behind function array: the array's room is behind it, in its bank
        self.last = {}                  # #pragma last function array: at the very end of its part, not in the file
        self.speed = set()              # #pragma speed, #pragma loops: functions (name, or start*) that stay as they are
                                        # compiled, or whose loops do: ("speed" or "loops", name)
        self.linedirs = {}              # #line: path -> [(the line it is on, the file and line of the next one)]
        self.read(path, 0)
        self.tokens.append(("eof", None, path, 0))

    def find(self, name, current, system):
        dirs = ([] if system else [os.path.dirname(current)]) + self.incdirs
        for d in dirs:
            p = os.path.join(d, name)
            if os.path.isfile(p):
                return p
        raise CError("%s: cannot find the include file %s" % (current, name))

    def read(self, path, depth):
        if depth > 8:
            raise CError("%s: includes nested too deep" % path)
        try:
            text = open(path, encoding="latin1").read()
        except OSError as e:
            raise CError("%s: %s" % (path, e.strerror))
        # /* */ goes, but not in a string or behind //, where it is no comment
        text = re.sub(r"""/\*.*?\*/|"(?:\\.|[^"\\\n])*"|'(?:\\.|[^'\\\n])*'|//[^\n]*""",
                      lambda m: "\n" * m.group(0).count("\n") if m.group(0)[:2] == "/*" else m.group(0),
                      text, flags=re.S)
        live = [True]                   # the #if stack
        for no, line in enumerate(text.split("\n"), 1):
            where = "%s:%d" % (os.path.basename(path), no)
            s = line.strip()
            if s.startswith("#"):
                m = re.match(r"#\s*(\w+)\s*(.*)", s)
                if not m:
                    continue
                cmd, rest = m.group(1), re.sub(r"//.*", "", m.group(2)).strip()
                if cmd in ("ifdef", "ifndef"):
                    live.append(live[-1] and ((rest in self.defines) == (cmd == "ifdef")))
                elif cmd == "if":
                    if live[-1] and not rest.isdigit():     # (anything else was taken for 1, defined(X) too)
                        raise CError("%s: #if takes a number: #ifdef NAME asks whether a name is defined" % where)
                    live.append(live[-1] and rest.isdigit() and int(rest) != 0)
                elif cmd == "else":
                    live[-1] = (not live[-1]) and all(live[:-1])
                elif cmd == "endif":
                    if len(live) == 1:
                        raise CError("%s: #endif without #if" % where)
                    live.pop()
                elif not live[-1]:
                    pass
                elif cmd == "include":
                    m = re.match(r'(["<])([^">]+)[">]', rest)
                    if not m:
                        raise CError("%s: bad #include" % where)
                    self.read(self.find(m.group(2), path, m.group(1) == "<"), depth + 1)
                elif cmd == "define":
                    m = re.match(r"(\w+)(\(?)\s*(.*)", rest)
                    if not m or m.group(2):
                        raise CError("%s: only #define NAME value is supported" % where)
                    self.defines[m.group(1)] = m.group(3)
                elif cmd == "undef":
                    self.defines.pop(rest, None)
                elif cmd == "line":         # #line N "file": what the lines after it are, for the map (see where);
                    m = re.match(r'(\d+)(?:\s+"([^"]*)")?$', rest)     # #line 0: the file's own lines again
                    if not m:
                        raise CError("%s: bad #line" % where)
                    dirs = self.linedirs.setdefault(path, [])
                    if m.group(1) == "0":
                        dirs.append((no, None, 0))
                    else:
                        dirs.append((no, m.group(2) if m.group(2) is not None else (dirs[-1][1] if dirs else path),
                                     int(m.group(1))))
                elif cmd == "pragma":
                    if rest.split()[:1] == ["everypart"]:
                        self.everypart.update(rest.split()[1:])
                    elif rest.split() == ["evenlocals"]:
                        self.even = 1
                    elif rest.split()[:1] == ["new"] and len(rest.split()) == 2:
                        self.newfn = rest.split()[1]
                    elif rest.split()[:1] == ["nonzero"] and len(rest.split()) == 3:
                        self.checks[rest.split()[1]] = rest.split()[2]
                    elif rest.split()[:1] == ["element"] and len(rest.split()) in (3, 4):
                        self.elems[rest.split()[1]] = rest.split()[2:]
                    elif rest.split()[:1] == ["first"]:
                        self.first += rest.split()[1:]
                    elif rest.split()[:1] == ["part"]:
                        self.part += rest.split()[1:]
                    elif rest.split()[:1] == ["behind"] and len(rest.split()) == 3:
                        self.behind[rest.split()[2]] = rest.split()[1]
                    elif rest.split()[:1] == ["last"] and len(rest.split()) == 3:
                        self.last[rest.split()[2]] = rest.split()[1]
                    elif rest.split()[:1] in (["speed"], ["loops"]):
                        self.speed.update((rest.split()[0], x) for x in rest.split()[1:])
                else:
                    raise CError("%s: unknown directive #%s" % (where, cmd))
                continue
            if live[-1]:
                self.lex(line, path, no, ())
        if len(live) != 1:
            raise CError("%s: #endif missing" % path)

    def where(self, path, no):
        """The file and line that line no of path stands for: itself, or what a #line before it says."""
        dirs = self.linedirs.get(path)
        if dirs:
            for at, f, n in reversed(dirs):
                if at < no:
                    return (f, n + no - at - 1) if f is not None else (path, no)
        return path, no

    def lex(self, line, path, no, expanding):
        pos = 0
        line = re.sub(r"//.*", "", line) if '"' not in line else self.strip_comment(line)
        while True:
            m = TOKEN.match(line, pos)
            if not m:
                if line[pos:].strip():
                    raise CError("%s:%d: cannot read '%s'" % (os.path.basename(path), no, line[pos:].strip()[:20]))
                return
            pos = m.end()
            real, rsuffix, num, suffix, ident, string, char, punct = m.groups()
            where = "%s:%d" % (os.path.basename(path), no)
            if real is not None:
                self.tokens.append(("fnum", fbits(float(real)), path, no))
            elif num is not None:
                if num[:2].lower() == "0x":
                    value = int(num, 16)
                elif len(num) > 1 and num[0] == "0":
                    value = int(num, 8)             # 0644
                else:
                    value = int(num)
                based = num[:2].lower() == "0x" or (len(num) > 1 and num[0] == "0")
                if value > 0x7FFFFFFF:
                    self.tokens.append(("ulnum", value & 0xFFFFFFFF, path, no))    # only as unsigned long
                elif "l" in suffix.lower() or value > (0xFFFF if based else 0x7FFF):
                    self.tokens.append(("lnum", value & 0xFFFFFFFF, path, no))     # too big for an int
                elif value > 0x7FFF:
                    self.tokens.append(("unum", value, path, no))       # 0x8000 to 0xFFFF: unsigned
                else:
                    self.tokens.append(("num", value, path, no))
            elif ident is not None:
                if ident in self.defines and ident not in expanding:
                    self.lex(self.defines[ident], path, no, expanding + (ident,))
                elif ident in KEYWORDS:
                    self.tokens.append((ident, ident, path, no))
                else:
                    self.tokens.append(("id", ident, path, no))
            elif string is not None:
                data = unescape(string[1:-1], where)
                if self.tokens and self.tokens[-1][0] == "str":     # "a" "b" is one string
                    self.tokens[-1] = ("str", self.tokens[-1][1] + data, path, no)
                else:
                    self.tokens.append(("str", data, path, no))
            elif char is not None:
                data = unescape(char[1:-1], where)
                if len(data) != 1:
                    raise CError("%s: a character constant holds one character" % where)
                self.tokens.append(("num", data[0], path, no))
            else:
                self.tokens.append((punct, punct, path, no))

    @staticmethod
    def strip_comment(line):
        out, quote, i = [], None, 0
        while i < len(line):
            c = line[i]
            if quote:
                out.append(c)
                if c == "\\" and i + 1 < len(line):
                    out.append(line[i + 1])
                    i += 1
                elif c == quote:
                    quote = None
            elif c in "\"'":
                quote = c
                out.append(c)
            elif c == "/" and line[i:i + 2] == "//":
                break
            else:
                out.append(c)
            i += 1
        return "".join(out)


# =============================================================================
# the compiler: declarations and statements are translated as they are read,
# expressions become small trees first
# =============================================================================
def s16(v):
    v &= 0xFFFF
    return v - 0x10000 if v & 0x8000 else v


def s32(v):
    v &= 0xFFFFFFFF
    return v - 0x100000000 if v & 0x80000000 else v


TYPEWORDS = ("void", "char", "int", "short", "unsigned", "signed", "bool", "const", "struct", "class",
             "long", "float", "double", "typename")
OPNAMES = {"+": "add", "-": "sub", "*": "mul", "/": "div", "%": "mod", "==": "eq", "!=": "ne", "<": "lt",
           ">": "gt", "<=": "le", ">=": "ge", "[]": "idx", "()": "call", "=": "set", "+=": "addset",
           "-=": "subset", "*=": "mulset", "/=": "divset", "%=": "modset", "<<": "shl", ">>": "shr",
           "!": "not", "~": "com", "++": "inc", "--": "dec", "&&": "and", "||": "or", "&": "band",
           "|": "bor", "^": "xor", "&=": "bandset", "|=": "borset", "^=": "xorset", "<<=": "shlset",
           ">>=": "shrset", "->": "arrow"}
CONSTS = ("num", "lnum", "fnum")
COMPARE = ("==", "!=", "<", ">", "<=", ">=")


class Compiler:
    frames = False                      # a frame (IX) for every function, so that a trace sees them all

    def __init__(self, source):
        self.toks, self.pos = source.tokens, 0
        self.globals, self.funcs, self.structs, self.consts = {}, {}, {}, {}
        self.templates, self.inst = {}, {}
        self.aliases = [{"ostream": OSTREAM, "istream": ISTREAM}]   # typedef names; template arguments on top
        self.code, self.data, self.strs, self.bss = [], [], {}, []
        self.strdata = {}
        self.fnstrs = []                # strings that stay with the function being compiled
        self.everypart = source.everypart
        self.newfn = source.newfn
        self.even = source.even
        self.checks = source.checks
        self.elems = source.elems
        self.speed = source.speed
        self.first = source.first
        self.behind = source.behind
        self.last = source.last
        self.ends = []                  # (label, function, size)
        self.rooms = {}                 # (function: the arrays behind it)
        self.cleans = set()             # labels of the functions that take their arguments off the stack themselves
        self.share = 1                  # see compile_file
        self.nlabel = self.nstr = self.ntemp = 0
        self.fn = None                  # function being compiled
        self.out = self.code
        self.global_ctors = []
        self.in_targs, self.split_gt = 0, False
        self.source = source
        self.files = []                 # for the map: the source files, in the order the line marks name them
        self.fnames = {}                # and a label of a function -> its name in C++
        self.fvars = {}                 # and its variables, for a debugger: [(name, type, IX offset, line)]
        self.lastmark = None
        self.scopes, self.cleanup, self.frame, self.loops = None, None, 0, None
        self.ret_label, self.this_off = None, 4
        for name, t in (("cout", OSTREAM), ("cin", ISTREAM), ("endl", ENDL)):
            self.globals[name] = Var(name, t, "stream")
        self.extern("errno", INT)

    # ---- small things ------------------------------------------------------
    def extern(self, name, t):
        self.globals[name] = Var(name, t, "global", "_" + name)

    def where(self):
        t = self.toks[min(self.pos, len(self.toks) - 1)]
        return "%s:%d" % (os.path.basename(t[2]), t[3])

    def err(self, msg):
        raise CError("%s: %s" % (self.where(), msg))

    def tok(self, ahead=0):
        return self.toks[min(self.pos + ahead, len(self.toks) - 1)]

    def peek(self, ahead=0):
        return self.tok(ahead)[0]

    def value(self):
        return self.toks[self.pos][1]

    def next(self):
        t = self.toks[self.pos]
        self.pos += 1
        return t

    def accept(self, kind):
        if self.peek() == kind:
            self.pos += 1
            return True
        return False

    def expect(self, kind):
        if self.peek() != kind:
            t = self.toks[self.pos]
            self.err("'%s' expected, not '%s'" % (kind, t[1] if t[0] in ("id", "num") else t[0]))
        return self.next()

    def ident(self):
        return self.expect("id")[1]

    def label(self):
        self.nlabel += 1
        return "LL%d" % self.nlabel

    def emit(self, line):
        self.out.append("        " + line)

    def lab(self, name):
        self.out.append(name + ":")

    def jump(self, label, cond=None):
        """A jump inside the function: written short, see relax()."""
        self.emit("jr %s%s" % (cond + "," if cond else "", label))

    def skip_braces(self):
        """Over { ... }, which starts at the token."""
        depth = 0
        while True:
            k = self.next()[0]
            if k == "{":
                depth += 1
            elif k == "}":
                depth -= 1
                if depth == 0:
                    return
            elif k == "eof":
                self.err("} missing")

    @staticmethod
    def lname(name):
        if name.startswith("operator"):
            return "op_" + OPNAMES.get(name[8:], "x")
        return name.strip("_")

    # ---- types ---------------------------------------------------------------
    def alias(self, name):
        for d in reversed(self.aliases):
            if name in d:
                return d[name]
        return None

    def is_type(self, ahead=0):
        k = self.peek(ahead)
        if k in TYPEWORDS:
            return True
        if k != "id":
            return False
        name = self.tok(ahead)[1]
        tpl = self.templates.get(name)
        if tpl and tpl.kind == "class" and self.peek(ahead + 1) == "<":
            return True
        a = self.alias(name)
        if a is not None:
            return isinstance(a, Type)
        if name in self.structs:
            return self.peek(ahead + 1) in ("id", "*", ")", "&", "operator")    # Name x, Name *p, (Name)
        return False

    def base_type(self):
        unsigned, kind, seen, boolean = False, None, False, False
        while True:
            k = self.peek()
            if k in ("const", "typename"):
                self.next()
            elif k in ("unsigned", "signed"):
                self.next()
                unsigned, seen = (k == "unsigned"), True
            elif k in ("void", "char", "int", "short", "bool"):
                self.next()
                if not (k == "int" and kind == "long"):
                    kind = {"short": "int", "bool": "char"}.get(k, k)
                boolean = k == "bool"
                if k == "short":
                    self.accept("int")
            elif k == "long":
                self.next()
                kind = "long"
            elif k in ("float", "double"):
                self.next()
                kind = "float"
            elif k in ("struct", "class"):
                self.next()
                return Type("struct", st=self.struct_ref(self.ident()))
            elif k == "id" and kind is None and not seen:
                name = self.value()
                tpl = self.templates.get(name)
                if tpl and tpl.kind == "class" and self.peek(1) == "<":
                    self.next()
                    return Type("struct", st=self.instantiate_class(tpl, self.template_args(tpl)))
                a = self.alias(name)
                if isinstance(a, Type):
                    self.next()
                    return a
                if name in self.structs:
                    self.next()
                    return Type("struct", st=self.structs[name])
                break
            else:
                break
        if kind is None:
            if not seen:
                self.err("a type is expected here")
            kind = "int"
        if kind == "void":
            return VOID
        if kind == "float":
            return FLOAT
        t = Type(kind, unsigned=unsigned and kind != "char")
        t.boolean = boolean
        return t

    def struct_ref(self, name):
        if name not in self.structs:
            self.structs[name] = Struct(name)
        return self.structs[name]

    def pointers(self, t):
        while True:
            if self.accept("*"):
                t = ptr(t)
                self.accept("const")
            elif self.peek() == "&":
                self.next()
                return Type("ref", to=t)
            elif self.peek() == "&&":
                self.err("&& references are not supported")
            else:
                return t

    def array_dims(self, t, allow_open=False):
        dims = []
        while self.accept("["):
            if self.peek() == "]":
                if not allow_open or dims:
                    self.err("the array needs a size")
                dims.append(None)
            else:
                dims.append(self.const_expr())
            self.expect("]")
        for n in reversed(dims):
            t = Type("arr", to=t, n=n if n is not None else 0)
        return t, (dims and dims[0] is None)

    @staticmethod
    def hexnum(e):
        """The number in a constant like 0xFF00, which is kept as an unsigned one; or None."""
        return e[2] if e[0] == "cast" and e[1] is UINT and e[2][0] == "num" else None

    def const_expr(self):
        e = self.assign_expr()
        e = self.hexnum(e) or e
        if e[0] == "lnum":
            return s32(e[1])
        if e[0] != "num":
            self.err("a constant is needed here")
        return s16(e[1])

    def const_as(self, e, t):
        """The constant e as one of type t (a num, lnum or fnum), or None."""
        if self.hexnum(e):
            e = ("lnum", self.hexnum(e)[1])
        big = e[0] == "cast" and e[1] is ULONG and e[2][0] == "lnum"    # 3000000000: not negative
        if big:
            e = e[2]
        k = e[0]
        if k not in CONSTS or not t.scalar():
            return None
        x = fvalue(e[1]) if k == "fnum" else s32(e[1]) if k == "lnum" else s16(e[1])
        if big:
            x = e[1]
        if t.kind == "float":
            return ("fnum", fbits(float(x)))
        x = int(x)
        if t.kind == "long":
            return ("lnum", x & 0xFFFFFFFF)
        return ("num", x & 0xFFFF)

    # ---- the program ---------------------------------------------------------
    def program(self):
        while self.peek() != "eof":
            if self.accept(";"):
                continue
            k = self.peek()
            if k == "using":
                self.using()
            elif k == "typedef":
                self.typedef()
            elif k == "enum":
                self.enum()
            elif k == "template":
                self.template_def()
            elif k in ("struct", "class") and self.peek(1) == "id" and self.peek(2) in ("{", ";", ":"):
                self.struct_def()
            else:
                self.declaration()
        main = self.funcs.get("main")
        if not main or not main[0].defined:
            raise CError("the program has no main()")

    def using(self):
        self.next()
        if self.peek() == "id" and self.peek(1) == "=":         # using Name = type;
            name = self.next()[1]
            self.next()
            t, _ = self.array_dims(self.pointers(self.base_type()))
            self.aliases[0][name] = t
            self.expect(";")
            return
        while self.next()[0] != ";":
            pass

    def typedef(self):
        self.next()
        t = self.pointers(self.base_type())
        name = self.ident()
        t, _ = self.array_dims(t)
        self.aliases[0][name] = t
        self.expect(";")

    def enum(self):
        self.next()
        self.accept("class")
        if self.peek() == "id":
            self.aliases[0][self.next()[1]] = INT
        self.expect("{")
        v = 0
        while not self.accept("}"):
            name = self.ident()
            if self.accept("="):
                v = self.const_expr()
            self.consts[name] = v
            v += 1
            if not self.accept(","):
                self.expect("}")
                break
        self.expect(";")

    # ---- templates: the text is kept and compiled once for every set of arguments ----
    def template_def(self):
        self.next()
        self.expect("<")
        params = []
        while not self.accept(">"):
            if self.peek() in ("class", "typename"):
                self.next()
                params.append(("type", self.ident()))
            else:
                self.base_type()
                params.append(("int", self.ident()))
            if not self.accept(","):
                self.expect(">")
                break
        start = self.pos
        if self.peek() in ("class", "struct") and self.peek(1) == "id" and self.peek(2) in ("{", ":"):
            name = self.tok(1)[1]
            self.templates[name] = Template("class", name, params, start)
            while self.peek() != "{":
                self.next()
            self.skip_braces()
            self.expect(";")
            return
        while self.peek() not in ("(", "eof"):                  # a function: its name is before the (
            self.next()
        name = self.tok(-1)[1]
        if self.tok(-1)[0] != "id":
            self.err("a function or a class is expected after template <...>")
        types = [n for k, n in params if k == "type"]
        self.next()
        patterns, cur, depth = [], [], 0                        # which parameter gives away which type
        while not (self.peek() == ")" and depth == 0):
            t = self.next()
            if t[0] == "eof":
                self.err(") missing")
            depth += (t[0] == "(") - (t[0] == ")")
            if t[0] == "," and depth == 0:
                patterns.append(cur)
                cur = []
            else:
                cur.append(t)
        self.next()
        if cur:
            patterns.append(cur)
        found = []
        for toks in patterns:
            tn, stars = None, 0
            for t in toks:
                if t[0] == "id" and t[1] in types and tn is None:
                    tn = t[1]
                elif tn and t[0] == "*":
                    stars += 1
            found.append((tn, stars))
        self.templates[name] = Template("func", name, params, start, found)
        while self.peek() not in ("{", ";", "eof"):
            self.next()
        if self.peek() == "{":
            self.skip_braces()
        else:
            self.next()

    def template_args(self, tpl):
        self.expect("<")
        args = []
        self.in_targs += 1
        for kind, _ in tpl.params:
            if kind == "type":
                args.append(self.pointers(self.base_type()))
            else:
                args.append(self.const_expr())
            if not self.accept(","):
                break
        self.in_targs -= 1
        if self.peek() == ">>":         # two lists end here: the token counts for both
            if self.split_gt:
                self.next()
            self.split_gt = not self.split_gt
        else:
            self.expect(">")
        if len(args) != len(tpl.params):
            self.err("%s takes %d template argument%s" % (tpl.name, len(tpl.params), "" if len(tpl.params) == 1 else "s"))
        return args

    def targs_key(self, tpl, args):
        return (tpl.name,) + tuple(a.tag() if isinstance(a, Type) else str(a) for a in args)

    def bound(self, tpl, args):
        return dict((n, a) for (k, n), a in zip(tpl.params, args))

    def instantiate_class(self, tpl, args):
        key = self.targs_key(tpl, args)
        if key in self.inst:
            return self.inst[key]
        shown = ", ".join(repr(a) if isinstance(a, Type) else str(a) for a in args)
        st = self.inst[key] = Struct("%s<%s>" % (tpl.name, shown), "_".join(key).replace("-", "m"))
        names = self.bound(tpl, args)
        names[tpl.name] = Type("struct", st=st)         # inside, the plain name is this one
        saved = self.pos, self.aliases, self.in_targs, self.split_gt
        self.pos, self.aliases, self.in_targs, self.split_gt = tpl.start, [self.aliases[0], names], 0, False
        self.struct_def(st)
        self.pos, self.aliases, self.in_targs, self.split_gt = saved
        return st

    def instantiate_func(self, tpl, args):
        key = self.targs_key(tpl, args)
        if key in self.inst:
            return self.inst[key]
        saved = self.pos, self.aliases, self.in_targs, self.split_gt
        self.pos, self.aliases, self.in_targs, self.split_gt = tpl.start, [self.aliases[0], self.bound(tpl, args)], 0, False
        self.declaration(inst=("_" + "__".join(key).replace("-", "m"), key))
        self.pos, self.aliases, self.in_targs, self.split_gt = saved
        return self.inst[key]

    def template_call(self, tpl):
        """name<types>(args) or name(args): the function made for those types, and the arguments."""
        given = []
        if self.peek() == "<":
            self.next()
            self.in_targs += 1
            while self.peek() not in (">", ">>"):
                kind = tpl.params[len(given)][0] if len(given) < len(tpl.params) else "type"
                given.append(self.pointers(self.base_type()) if kind == "type" else self.const_expr())
                if not self.accept(","):
                    break
            self.in_targs -= 1
            self.expect(">")
        args = self.call_args()
        types = dict((n, a) for (k, n), a in zip(tpl.params, given))
        for (tn, stars), a in zip(tpl.patterns, args):
            if tn and tn not in types:
                t = self.etype(a)
                if t.kind == "arr":
                    t = ptr(t.to)
                for _ in range(stars):
                    if t.kind != "ptr":
                        self.err("%s cannot be worked out from this argument" % tn)
                    t = t.to
                types[tn] = t
        for kind, n in tpl.params:
            if n not in types:
                self.err("the arguments do not say what %s is: write %s<...>(...)" % (n, tpl.name))
        return self.instantiate_func(tpl, [types[n] for k, n in tpl.params]), args

    # ---- classes ---------------------------------------------------------------
    def has_virtual(self):
        """Is there a virtual function in the class body that starts here?"""
        i, depth = self.pos, 1
        while depth:
            k = self.toks[i][0]
            if k == "eof":
                break
            depth += (k == "{") - (k == "}")
            if k == "virtual" and depth == 1:
                return True
            i += 1
        return False

    def struct_def(self, st=None):
        self.next()
        name = self.ident()
        if st is None:
            st = self.struct_ref(name)
        if self.accept(";"):
            return
        if st.complete:
            self.err("%s is defined twice" % st.name)
        if self.accept(":"):
            while self.peek() in ("public", "private", "protected", "virtual"):
                self.next()
            bt = self.base_type()
            if bt.kind != "struct" or not bt.st.complete:
                self.err("the base class must be a class that is complete")
            if self.peek() == ",":
                self.err("only one base class is supported")
            st.base, st.size, st.vptr, st.vtable = bt.st, bt.st.size, bt.st.vptr, list(bt.st.vtable)
        self.expect("{")
        if st.vptr is None and self.has_virtual():
            st.vptr = st.size           # every object starts (after its base) with its table's address
            st.size += 2
        later = []
        while not self.accept("}"):
            if self.peek() in ("public", "private", "protected"):
                self.next()
                self.expect(":")
                continue
            virtual = False
            while self.peek() in ("virtual", "inline", "explicit", "static"):
                if self.peek() == "static":
                    self.err("static members are not supported")
                virtual |= self.next()[0] == "virtual"
            if self.accept("~"):
                if self.ident() != name:
                    self.err("the destructor is called ~%s" % name)
                self.method(st, "__dtor", VOID, later, virtual)
                continue
            if self.peek() == "id" and self.value() == name and self.peek(1) == "(":
                self.next()             # a constructor
                self.method(st, "__ctor", VOID, later, False)
                continue
            base = self.base_type()
            while True:
                t = self.pointers(base)
                mname = self.member_name()
                if self.peek() == "(":
                    self.method(st, mname, t, later, virtual)
                    break
                t, _ = self.array_dims(t)
                if mname in st.fields:
                    self.err("member %s is declared twice" % mname)
                if t.kind == "ref":
                    self.err("a reference cannot be a member: use a pointer")
                st.fields[mname] = (t, st.size)
                st.size += t.size()
                if not self.accept(","):
                    self.expect(";")
                    break
        self.expect(";")
        st.complete = True
        if st.size == 0:
            st.size = 1
        if st.vptr is not None:
            self.data.append("__vt_%s:" % st.tag)
            for f in st.vtable:
                self.data.append("        dw %s ;;far" % ("__pure" if f.pure else f.label))
        if not st.methods.get("__ctor") and (st.vptr is not None or (st.base and st.base.methods.get("__ctor"))
                                             or any(self.has_ctor(t) for t, _ in st.fields.values())):
            f = Func("__ctor", "_%s_ctor" % st.tag, VOID, [], False, st)       # the one nobody wrote
            st.methods["__ctor"] = [f]
            self.function_body(f, True)
        for f, start in later:          # bodies see the whole class
            end = self.pos
            self.pos = start
            if st.tag == st.name:
                self.function_body(f)
            else:                       # of a template: one that cannot be compiled for these
                try:                    # types is only wrong if somebody calls it
                    self.function_body(f)
                except CError as e:
                    f.broken = str(e)
            self.pos = end

    def has_ctor(self, t):
        while t.kind == "arr":
            t = t.to
        return t.kind == "struct" and bool(t.st.methods.get("__ctor"))

    def member_name(self):
        if self.accept("operator"):
            k = self.next()[0]
            if k == "(":
                self.expect(")")
                k = "()"
            elif k == "[":
                self.expect("]")
                k = "[]"
            elif k not in OPNAMES:
                self.err("this operator cannot be defined")
            return "operator" + k
        return self.ident()

    def same_sig(self, funcs, params):
        for f in funcs:
            if len(f.params) == len(params) and all(same(a[1], b[1]) for a, b in zip(f.params, params)):
                return f
        return None

    def method(self, st, name, ret, later, virtual):
        params, varargs = self.params()
        while self.peek() in ("const", "override"):
            self.next()
        pure = False
        if self.peek() == "=" and self.peek(1) == "num":         # = 0
            self.next()
            self.next()
            pure = True
        own = st.methods.setdefault(name, [])
        f = self.same_sig(own, params)
        if f is None:
            label = "_%s_%s%s" % (st.tag, self.lname(name), "_%d" % (len(own) + 1) if own else "")
            f = Func(name, label, ret, params, varargs, st)
            own.append(f)
            old = self.same_sig([g for g in st.vtable if g.name == name], params)
            if old:                     # it takes the place of a base class's virtual function
                f.vslot = old.vslot
                st.vtable[f.vslot] = f
            elif virtual:
                f.vslot = len(st.vtable)
                st.vtable.append(f)
        f.pure = pure
        if self.peek() in ("{", ":"):
            later.append((f, self.pos))
            while self.peek() != "{":
                if self.next()[0] == "eof":
                    self.err("{ missing")
            self.skip_braces()
            self.accept(";")
        else:
            self.expect(";")

    def params(self):
        self.expect("(")
        params, varargs = [], False
        if self.peek() == "void" and self.peek(1) == ")":
            self.next()
        while not self.accept(")"):
            if self.accept("..."):
                varargs = True
                self.expect(")")
                break
            t = self.pointers(self.base_type())
            name = self.ident() if self.peek() == "id" else None
            t, _ = self.array_dims(t, True)
            if t.kind == "arr":
                t = ptr(t.to)
            if t.kind == "struct":      # by value: the caller hands over a copy of its own
                t = Type("ref", to=t)
                t.copy = True
            if self.peek() == "=":
                self.err("default values for arguments are not supported")
            params.append((name, t))
            if not self.accept(","):
                self.expect(")")
                break
        return params, varargs

    # ---- declarations outside functions -----------------------------------------
    def declaration(self, inst=None):
        extern = False
        while self.peek() in ("extern", "static", "inline", "virtual", "explicit"):
            extern |= self.next()[0] == "extern"
        is_const = self.peek() == "const"
        if self.peek() == "id" and self.value() in self.structs and self.peek(1) == "::":
            st = self.structs[self.next()[1]]      # Name::Name(...) { }   Name::~Name() { }
            self.next()
            if self.accept("~"):
                self.ident()
                return self.method_def(st, "__dtor", VOID)
            if self.ident() != st.name:
                self.err("a return type is missing")
            return self.method_def(st, "__ctor", VOID)
        base = self.base_type()
        while True:
            t = self.pointers(base)
            name = self.member_name()
            if self.peek() == "::":
                self.next()
                if name not in self.structs:
                    self.err("%s is not a class" % name)
                return self.method_def(self.structs[name], self.member_name(), t)
            if self.peek() == "(" and not (t.kind == "struct" and self.peek(1) != ")" and not self.is_type(1)):
                return self.function(name, t, inst)
            self.global_var(name, t, extern, is_const)
            if not self.accept(","):
                self.expect(";")
                return

    def function(self, name, t, inst):
        params, varargs = self.params()
        self.accept("const")
        if inst:                        # made from a template: it has a name of its own
            f = self.inst[inst[1]] = Func(name, inst[0], t, params, varargs)
        else:
            same_name = self.funcs.setdefault(name, [])
            f = self.same_sig(same_name, params)
            if f is None and len(same_name) == 1 and not same_name[0].defined and name == "main":
                f = same_name[0]
            if f is None:
                label = "_" + (self.lname(name) if name.startswith("operator") else name)
                f = Func(name, label + ("__%d" % (len(same_name) + 1) if same_name else ""), t, params, varargs)
                same_name.append(f)
            else:
                f.params = params
        if self.peek() == "{":
            if f.defined:
                self.err("%s is defined twice" % name)
            self.function_body(f)
        else:
            self.expect(";")

    def method_def(self, st, name, ret):
        params, _ = self.params()
        self.accept("const")
        f = self.same_sig(st.methods.get(name, []), params)
        if f is None:
            self.err("%s has no member function %s with these arguments" % (st.name, name))
        f.params = params
        if f.defined:
            self.err("%s::%s is defined twice" % (st.name, name))
        self.function_body(f)

    def global_var(self, name, t, extern, is_const):
        t, open_dim = self.array_dims(t, True)
        if name in self.globals and self.globals[name].kind != "global":
            self.err("%s cannot be used as a name" % name)
        if t.kind == "ref":
            self.err("a global cannot be a reference")
        v = Var(name, t, "global", "_" + name)
        if extern:
            self.globals[name] = v
            return
        if name in self.globals and getattr(self.globals[name], "stored", False):
            self.err("%s is defined twice" % name)
        v.stored = True
        self.globals[name] = v
        if t.kind == "struct" and self.peek() == "(":
            self.global_ctors.append((v, self.call_args()))
            self.bss.append("%s: ds %d" % (v.label, t.size()))
            return
        if not self.accept("="):
            if open_dim:
                self.err("the array needs a size")
            if self.has_ctor(t):
                self.global_ctors.append((v, []))
            if name in self.last:
                self.ends.append((v.label, "_" + self.last[name], t.size()))
            elif name in self.behind:
                self.rooms.setdefault(self.behind[name], []).append("%s: ds %d" % (v.label, t.size()))
            else:
                self.bss.append("%s: ds %d" % (v.label, t.size()))
            return
        if is_const and t.arith() and not t.ptrlike():
            e = self.const_as(self.assign_expr(), t)
            if e is None:
                self.err("a constant is needed here")
            if e[0] == "num":
                self.consts[name] = s16(e[1])
            else:
                self.consts[name] = e           # a long or a float: the node itself
            del self.globals[name]
            return
        if name in self.behind:
            data, self.data = self.data, self.rooms.setdefault(self.behind[name], [])
            self.data.append("%s:" % v.label)
            self.initializer(t, open_dim)
            self.data = data
            return
        self.data.append("%s:" % v.label)
        self.initializer(t, open_dim)

    def initializer(self, t, open_dim=False):
        """Constant data for a global of type t."""
        if t.kind == "arr":
            if self.peek() == "str" and t.to.kind == "char":
                data = self.next()[1] + [0]
                if open_dim:
                    t.n = len(data)
                if len(data) > t.n:
                    self.err("the string is longer than the array")
                self.data.append("        db " + ",".join(str(b) for b in data + [0] * (t.n - len(data))))
                return
            self.expect("{")
            n = 0
            while not self.accept("}"):
                self.initializer(t.to)
                n += 1
                if not self.accept(","):
                    self.expect("}")
                    break
            if open_dim:
                t.n = n
            if n > t.n:
                self.err("too many values for the array")
            if n < t.n:
                self.data.append("        ds %d" % ((t.n - n) * t.to.size()))
            return
        if t.kind == "struct":
            self.err("a struct cannot be given values here")
        if self.peek() == "str":
            self.data.append("        dw %s" % self.string(self.next()[1]))
            return
        e = self.assign_expr()
        c = self.const_as(e, t)
        if c and t.wide():
            self.data.append("        dw %d,%d" % (c[1] & 0xFFFF, c[1] >> 16))
        elif c:
            self.data.append("        %s %d" % ("db" if t.kind == "char" else "dw", c[1] & (255 if t.kind == "char" else 0xFFFF)))
        elif e[0] == "str":
            self.data.append("        dw %s" % e[1])
        elif e[0] == "addr" and e[1][0] == "gvar":
            self.data.append("        dw %s" % e[1][1].label)
        elif e[0] == "gvar" and e[1].type.kind == "arr":
            self.data.append("        dw %s" % e[1].label)
        else:
            self.err("a global needs a constant value")

    def string(self, data):
        self.nstr += 1
        name = "__s%d" % self.nstr
        self.strs[name] = "%s: db %s" % (name, ",".join(str(b) for b in data + [0]))
        self.strdata[name] = data
        return name

    # A program in several parts has its data in private memory, where every
    # part sees it, and private memory is scarce (all processes share 16K). A
    # string that is only handed to a routine of the same part, which uses it
    # and keeps nothing of it, need not be there: it can stay in the bank,
    # behind the function that names it. Such routines are those of the
    # library (every part has its own copies) and the functions of the program
    # that "#pragma everypart" names, of which the linker makes copies too.
    LOCAL_OK = {"puts", "printf", "sprintf", "strcmp", "strncmp", "strcpy", "strncpy", "strcat", "strlen",
                "memcpy", "memmove", "memcmp", "atoi", "write", "open", "stat", "mkdir", "rmdir", "unlink",
                "chdir", "rename", "chmod", "opendir", "perror", "spawn", "exec"}

    def stays(self, f):
        """May a string given to function f stay in the bank of the caller?"""
        if f.cls:
            return False
        return f.name in self.everypart or (not f.defined and f.name in self.LOCAL_OK)

    def keep_local(self, e):
        while e[0] == "cast":
            e = e[2]
        if e[0] == "str" and e[1] in self.strs:
            self.fnstrs.append(self.strs.pop(e[1]))

    # ---- functions -----------------------------------------------------------
    def function_body(self, f, synth=False):
        """The code of f, whose body starts at the token (synth: there is no text, see ctor_start)."""
        saved = (self.fn, self.scopes, self.cleanup, self.frame, self.loops, self.ret_label, self.out, self.this_off)
        saved_strs, self.fnstrs = self.fnstrs, []
        try:
            f.defined = True
            self.fn = f
            self.fnames[f.label] = (f.cls.name + "::" + ("~" + f.cls.name if f.name == "__dtor" else f.cls.name
                                    if f.name == "__ctor" else f.name)) if f.cls else f.name
            self.lastmark = None
            self.scopes, self.cleanup = [{}], [[]]
            self.frame, self.loops = 0, []
            self.ret_label = self.label()
            off = 4
            if f.sret:                      # where the caller wants the struct that is returned
                self.scopes[0]["?ret"] = Var("?ret", ptr(f.ret), "local", off=off)
                off += 2
            if f.cls:
                self.this_off = off
                self.fvar("this", ptr(Type("struct", st=f.cls)), off)
                off += 2
            for name, t in f.params:
                if name:
                    self.scopes[0][name] = Var(name, t, "local", off=off)
                    self.fvar(name, t, off)
                off += 4 if t.wide() else 2
            words = (off - 4) // 2          # of arguments: the function takes them off the stack itself, unless
            if f.varargs or (f.name == "main" and not f.cls):   # it cannot know how many there are, or is called
                words = 0                   # by the start-up code
            if words:
                self.cleans.add(f.label)
            body = self.out = []
            if f.name == "main" and not f.cls:
                for v, args in self.global_ctors:
                    self.construct(("gvar", v), v.type, args)
            if f.cls and f.name == "__ctor":
                self.ctor_start(f.cls, synth)
            if not synth:
                self.expect("{")
                while not self.accept("}"):
                    self.statement()
                self.unwind(0)
            self.out = self.code
            # for the linker: what follows stays in one piece (each: a copy for every part that calls it)
            self.code.append(";;each" if not f.cls and f.name in self.everypart else ";;unit")
            self.lab(f.label)
            if not f.cls:                   # (for outline: time counts in this one, or in its loops)
                kinds = {k for k, x in self.speed if f.name == x or (x.endswith("*") and f.name.startswith(x[:-1]))}
                if kinds:
                    self.emit(";;speed" if "speed" in kinds else ";;loops")
            bare = not f.params and not self.frame and not f.cls and not f.sret and not self.frames
                                            # (IX is not needed)
            if bare:
                leave = "        jr " + self.ret_label
                body = ["        ret" if l == leave else l for l in body]
            else:
                if self.frame:
                    self.emit("call __enter")
                    self.emit("dw %d" % (-self.frame & 0xFFFF))
                else:
                    self.emit("call __enter0")
            self.code.extend(body)
            if f.name == "main" and not f.cls:
                self.emit("ld hl,0")
            self.lab(self.ret_label)
            if f.cls and f.name == "__dtor" and f.cls.base and f.cls.base.find("__dtor"):
                self.emit("ld l,(ix%+d)" % self.this_off)           # then the base class's destructor
                self.emit("ld h,(ix%+d)" % (self.this_off + 1))
                self.emit("push hl")
                self.emit("call " + f.cls.base.find("__dtor")[0].label)
                self.clean(f.cls.base.find("__dtor")[0].label, 1)
            if words > 4:
                self.emit("ld a,%d" % words)
            self.emit("ret" if bare else "jp __leave" + ("" if not words else str(words) if words <= 4 else "n"))
            self.code.extend(self.fnstrs)
            if not f.cls:
                self.code.extend(self.rooms.pop(f.name, ()))
        finally:
            self.fn, self.scopes, self.cleanup, self.frame, self.loops, self.ret_label, self.out, self.this_off = saved
            self.fnstrs = saved_strs

    def ctor_start(self, st, synth):
        """What a constructor does before its body: the base class, the table of
        virtual functions, the members. Reads the ": name(args), ..." list."""
        inits = {}
        if not synth and self.accept(":"):
            while True:
                name = self.ident()
                if name in inits:
                    self.err("%s is given a value twice" % name)
                inits[name] = self.call_args()
                if not self.accept(","):
                    break
        this = ("deref", ("this",))
        if st.base and (st.base.methods.get("__ctor") or st.base.name in inits):
            self.construct(this, Type("struct", st=st.base), inits.pop(st.base.name, []))
        if st.vptr is not None:
            self.gen(("this",))
            self.add_const(st.vptr)
            self.emit("ld de,__vt_%s" % st.tag)
            self.emit("ld (hl),e")
            self.emit("inc hl")
            self.emit("ld (hl),d")
        for name, (t, off) in st.fields.items():
            member = ("mem", ("this",), (t, off), True)
            if name in inits:
                args = inits.pop(name)
                if t.kind == "struct":
                    self.construct(member, t, args)
                elif len(args) != 1:
                    self.err("%s takes one value" % name)
                else:
                    self.gen(("assign", member, args[0]), False)
            elif self.has_ctor(t):
                self.construct(member, t, [])
        if inits:
            self.err("%s is not a member or the base class of %s" % (list(inits)[0], st.name))

    def fvar(self, name, t, off):
        """For the map: a variable of the function being compiled, at IX + off."""
        if self.fn is None or name.startswith("?"):
            return
        tk = self.tok()
        self.fvars.setdefault(self.fn.label, []).append((name, t, off, self.source.where(tk[2], tk[3])[1]))

    def local(self, name, t, named=True):
        if name in self.scopes[-1]:
            self.err("%s is declared twice" % name)
        self.frame += t.size()
        if self.even:
            self.frame += self.frame & 1
        if named:
            self.fvar(name, t, -self.frame)
        v = Var(name, t, "local", off=-self.frame)
        self.scopes[-1][name] = v
        if named and t.kind == "struct" and t.st.find("__dtor"):
            self.cleanup[-1].append(v)
        return v

    def temp(self, t):
        """A nameless local, for a value that needs a place."""
        if not self.fn:
            self.err("this is not possible outside a function")
        self.ntemp += 1
        return self.local("?t%d" % self.ntemp, t, False)

    def lookup(self, name):
        for scope in reversed(self.scopes if self.fn else []):
            if name in scope:
                return scope[name]
        return None

    def unwind(self, depth, keep=None):
        """Destructors of the locals of the blocks from depth on. keep: the type of a
        value that is in the registers and has to survive."""
        todo = [v for vars in self.cleanup[depth:] for v in vars]
        if not todo:
            return
        held = keep is not None and keep.kind != "void"
        if held:
            if keep.wide():
                self.emit("push de")
            self.emit("push hl")
        for v in reversed(todo):
            self.gen(("mcall", ("lvar", v), v.type.st.find("__dtor")[0], [], False, True), False)
        if held:
            self.emit("pop hl")
            if keep.wide():
                self.emit("pop de")

    def end_scope(self):
        self.unwind(len(self.scopes) - 1)
        self.scopes.pop()
        self.cleanup.pop()

    # ---- statements ----------------------------------------------------------
    def mark(self):
        """A line mark ";@L file line" where the code of a statement starts: assembled, it becomes a
        label, and the map beside the program says where each one is (see write_map)."""
        t = self.tok()
        f, n = self.source.where(t[2], t[3])
        if f not in self.files:
            self.files.append(f)
        m = ";@L %d %d" % (self.files.index(f), n)
        if m != self.lastmark:
            self.out.append(m)
            self.lastmark = m

    def statement(self):
        self.mark()
        k = self.peek()
        if k == "{":
            self.next()
            self.scopes.append({})
            self.cleanup.append([])
            while not self.accept("}"):
                self.statement()
            self.end_scope()
        elif k == ";":
            self.next()
        elif k == "if":
            self.next()
            self.expect("(")
            l_else, l_end = self.label(), self.label()
            self.branch_false(self.expr(), l_else)
            self.expect(")")
            self.statement()
            if self.accept("else"):
                self.jump(l_end)
                self.lab(l_else)
                self.statement()
                self.lab(l_end)
            else:
                self.lab(l_else)
        elif k == "while":
            self.next()
            l_top, l_end = self.label(), self.label()
            self.lab(l_top)
            self.expect("(")
            self.branch_false(self.expr(), l_end)
            self.expect(")")
            self.loops.append((l_end, l_top, len(self.scopes)))
            self.statement()
            self.loops.pop()
            self.jump(l_top)
            self.lab(l_end)
        elif k == "do":
            self.next()
            l_top, l_cont, l_end = self.label(), self.label(), self.label()
            self.lab(l_top)
            self.loops.append((l_end, l_cont, len(self.scopes)))
            self.statement()
            self.loops.pop()
            self.expect("while")
            self.expect("(")
            self.lab(l_cont)
            self.branch_true(self.expr(), l_top)
            self.expect(")")
            self.expect(";")
            self.lab(l_end)
        elif k == "for":
            self.next()
            self.expect("(")
            self.scopes.append({})
            self.cleanup.append([])
            if not self.accept(";"):
                if self.is_type():
                    self.local_decl()
                else:
                    self.gen(self.expr(), False)
                    self.expect(";")
            l_top, l_cont, l_end = self.label(), self.label(), self.label()
            self.lab(l_top)
            if not self.accept(";"):
                self.branch_false(self.expr(), l_end)
                self.expect(";")
            step = None
            if self.peek() != ")":
                step = self.expr()
            self.expect(")")
            self.loops.append((l_end, l_cont, len(self.scopes)))
            self.statement()
            self.loops.pop()
            self.lab(l_cont)
            if step:
                self.gen(step, False)
            self.jump(l_top)
            self.lab(l_end)
            self.end_scope()
        elif k == "switch":
            self.switch()
        elif k in ("break", "continue"):
            self.next()
            target = None
            for l_end, l_cont, depth in reversed(self.loops):
                target = l_end if k == "break" else l_cont
                if target:
                    break
            if not target:
                self.err("%s outside a loop" % k)
            self.unwind(depth)
            self.jump(target)
            self.expect(";")
        elif k == "return":
            self.next()
            rt = self.fn.ret
            if self.peek() != ";":
                e = self.expr()
                if rt.kind == "ref":
                    self.addr(e)
                elif rt.kind == "struct":
                    ret = ("lvar", self.scopes[0]["?ret"])
                    self.copy_struct(("deref", ret), e)
                    self.gen(ret)
                elif rt.kind == "void":
                    self.gen(e, False)
                else:
                    self.gen_as(e, rt)
            self.expect(";")
            self.unwind(0, rt)
            self.jump(self.ret_label)
        elif k == "delete":
            self.next()
            if self.accept("["):
                self.expect("]")
            e = self.expr()
            t = self.etype(e)
            self.gen(e)
            if t.kind == "ptr" and t.to.kind == "struct" and t.to.st.find("__dtor"):
                self.emit("push hl")
                self.call(t.to.st.find("__dtor")[0], [], ("hl",), True, False)
                self.emit("pop hl")
            self.emit("push hl")
            self.emit("call _free")
            self.emit("pop bc")
            self.expect(";")
        elif k in ("case", "default"):
            self.err("%s outside a switch" % k)
        elif k == "typedef":
            self.typedef()
        elif k == "using":
            self.using()
        elif k == "static":
            self.err("static locals are not supported")
        elif self.is_type() and not (self.peek(1) == "(" and self.peek() in ("int", "long", "float", "char", "double")):
            self.local_decl()
        else:
            e = self.expr()
            self.gen(e, False)
            if self.etype(e).kind in ("ostream", "istream") or e[0] == "printx":
                self.emit("call __flush")
            self.expect(";")

    def switch(self):
        self.next()
        self.expect("(")
        self.gen_as(self.expr(), INT)
        self.expect(")")
        l_table, l_end = self.label(), self.label()
        self.jump(l_table)
        cases, default = [], None
        self.loops.append((l_end, None, len(self.scopes)))
        self.expect("{")
        self.scopes.append({})
        self.cleanup.append([])
        while not self.accept("}"):
            if self.accept("case"):
                value = self.const_expr()
                self.expect(":")
                l = self.label()
                self.lab(l)
                cases.append((value, l))
            elif self.accept("default"):
                self.expect(":")
                default = self.label()
                self.lab(default)
            else:
                self.statement()
        self.end_scope()
        self.loops.pop()
        self.jump(l_end)
        self.lab(l_table)
        for value, l in cases:
            self.emit("ld de,%d" % (value & 0xFFFF))
            self.emit("or a")
            self.emit("sbc hl,de")
            self.emit("add hl,de")          # HL is back, Z stays
            self.jump(l, "z")
        if default:
            self.jump(default)
        self.lab(l_end)

    def local_decl(self):
        base = self.base_type()
        while True:
            t = self.pointers(base)
            name = self.ident()
            t, open_dim = self.array_dims(t, True)
            if t.kind == "ref":
                self.expect("=")
                e = self.assign_expr()
                v = self.local(name, t)
                self.bind(Var(name, ptr(t.to), "local", off=v.off), e)
            elif t.kind == "struct" and self.peek() == "(":
                args = self.call_args()
                self.construct(("lvar", self.local(name, t)), t, args)
            elif self.accept("="):
                if t.kind == "arr":
                    self.local_array(name, t, open_dim)
                elif t.kind == "struct":
                    e = self.assign_expr()
                    self.construct(("lvar", self.local(name, t)), t, [e])
                else:
                    e = self.assign_expr()
                    v = self.local(name, t)
                    self.gen(("assign", ("lvar", v), e), False)
            else:
                if open_dim:
                    self.err("the array needs a size")
                self.construct(("lvar", self.local(name, t)), t, [])
            if not self.accept(","):
                self.expect(";")
                return

    def bind(self, pv, e):
        """The reference kept in pv (seen as a pointer) is to stand for e."""
        self.ref_to(pv.type.to, e)
        self.store_var(pv)

    def ref_to(self, target, e):
        """HL = the address of e for a reference to target; a value gets a place first."""
        t = self.etype(e)
        if self.is_lvalue(e) and (t.kind == "struct" or t.kind == target.kind or (t.ptrlike() and target.ptrlike())):
            self.addr(e)
            return
        if target.kind == "struct":
            self.err("a reference to %s needs an object" % target.st.name)
        tmp = self.temp(target)
        self.gen(("assign", ("lvar", tmp), e), False)
        self.var_addr(tmp)

    def local_array(self, name, t, open_dim):
        if self.peek() == "str" and t.to.kind == "char":
            data = self.next()[1]
            if open_dim:
                t.n = len(data) + 1
            if len(data) + 1 > t.n:
                self.err("the string is longer than the array")
            v = self.local(name, t)
            self.gen(("call", self.need("strcpy"), [("lvar", v), ("str", self.string(data))]), False)
            return
        self.expect("{")
        values = []
        while not self.accept("}"):
            values.append(self.assign_expr())
            if not self.accept(","):
                self.expect("}")
                break
        if open_dim:
            t.n = len(values)
        if len(values) > t.n:
            self.err("too many values for the array")
        v = self.local(name, t)
        for i, e in enumerate(values):
            self.gen(("assign", ("idx", ("lvar", v), ("num", i)), e), False)

    def need(self, name):
        if name not in self.funcs:
            self.funcs[name] = [Func(name, "_" + name, INT, [], True)]
        return self.funcs[name][0]

    def construct(self, obj, t, args):
        """Make the object obj of type t (a class, or an array of them)."""
        if t.kind == "arr":
            if self.has_ctor(t.to) and t.to.kind == "struct" and t.n:
                f = self.pick(t.to.st.methods["__ctor"], [], "constructor of " + t.to.st.name)
                self.addr(obj)
                self.emit("ld bc,%d" % t.n)
                self.ctor_loop(t.to.st, f)
            return
        if t.kind != "struct":
            return
        st = t.st
        ctors = st.methods.get("__ctor", [])
        if len(args) == 1 and not self.viable(ctors, args):
            ta = self.etype(args[0])
            if ta.kind == "struct" and ta.st.derives(st):
                self.copy_struct(obj, args[0])      # a copy of another one
                return
        if not ctors:
            if args:
                self.err("%s has no constructor" % st.name)
            return
        f = self.pick(ctors, args, "constructor of " + st.name)
        self.gen(("mcall", obj, f, args, False, True), False)

    def ctor_loop(self, st, f):
        """Construct the BC objects from HL on (BC is not 0)."""
        l = self.label()
        self.lab(l)
        self.emit("push bc")
        self.emit("push hl")
        self.emit("push hl")
        self.emit("call " + f.label)
        self.clean(f.label, 1)
        self.emit("pop hl")
        self.emit("ld de,%d" % st.size)
        self.emit("add hl,de")
        self.emit("pop bc")
        self.emit("dec bc")
        self.emit("ld a,b")
        self.emit("or c")
        self.jump(l, "nz")

    # ---- expressions: reading ---------------------------------------------------
    def call_args(self):
        self.expect("(")
        args, saved, self.in_targs = [], self.in_targs, 0
        while not self.accept(")"):
            args.append(self.assign_expr())
            if not self.accept(","):
                self.expect(")")
                break
        self.in_targs = saved
        return args

    def expr(self):
        e = self.assign_expr()
        while self.accept(","):
            e = ("comma", e, self.assign_expr())
        return e

    def assign_expr(self):
        left = self.ternary()
        k = self.peek()
        if k == "=" or k in ("+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "<<=", ">>="):
            self.next()
            right = self.assign_expr()
            if self.etype(left).kind == "struct":
                node = self.operator(k, left, [right])
                if node:
                    return node
                if k != "=":
                    self.err("%s has no operator%s" % (self.etype(left).st.name, k))
            return ("assign", left, right) if k == "=" else ("opassign", k[:-1], left, right)
        return left

    def ternary(self):
        c = self.binary(0)
        if self.accept("?"):
            a = self.expr()
            self.expect(":")
            return ("cond", c, a, self.ternary())
        return c

    LEVELS = [["||"], ["&&"], ["|"], ["^"], ["&"], ["==", "!="], ["<", ">", "<=", ">="],
              ["<<", ">>"], ["+", "-"], ["*", "/", "%"]]

    def binary(self, level):
        if level == len(self.LEVELS):
            return self.unary()
        left = self.binary(level + 1)
        while self.peek() in self.LEVELS[level] and not (self.in_targs and self.peek() in (">", ">>")):
            op = self.next()[0]
            right = self.binary(level + 1)
            left = self.fold(op, left, right)
        return left

    def operator(self, op, a, args):
        """The call of an operator function for the object a, if one fits."""
        ta, name = self.etype(a), "operator" + op
        if ta.kind == "struct":
            own = ta.st.find(name)
            if self.viable(own, args):
                f = self.pick(own, args, name)
                return self.call_node(("mcall", a, f, args, False, a[0] in ("lvar", "gvar")), f)
        free = self.funcs.get(name, [])
        if self.viable(free, [a] + args):
            f = self.pick(free, [a] + args, name)
            return self.call_node(("call", f, [a] + args), f)
        return None

    def fold(self, op, a, b):
        if self.etype(a).kind == "struct" or self.etype(b).kind == "struct":
            node = self.operator(op, a, [b])
            if node is None:
                self.err("there is no operator%s for these" % op)
            return node
        if op == "||":
            return ("lor", a, b)
        if op == "&&":
            return ("land", a, b)
        ha, hb = self.hexnum(a), self.hexnum(b)
        if (ha or a[0] in CONSTS) and (hb or b[0] in CONSTS):
            wide = a[0] in ("lnum", "fnum") or b[0] in ("lnum", "fnum")
            if ha:
                a = ("lnum", ha[1]) if wide else ha
            if hb:
                b = ("lnum", hb[1]) if wide else hb
            return self.fold_const(op, a, b)
        return ("bin", op, a, b)

    def fold_const(self, op, a, b):
        if "fnum" in (a[0], b[0]):
            x, y = fvalue(self.const_as(a, FLOAT)[1]), fvalue(self.const_as(b, FLOAT)[1])
            if op in ("%", "&", "|", "^", "<<", ">>"):
                self.err("%s does not work on float" % op)
            wide = "fnum"
        else:
            wide = "lnum" if "lnum" in (a[0], b[0]) else "num"
            x, y = (s32(a[1]), s32(b[1])) if wide == "lnum" else (s16(a[1]), s16(b[1]))
            if wide == "lnum" and a[0] == "num":
                x = s16(a[1])
            if wide == "lnum" and b[0] == "num":
                y = s16(b[1])
        if op in ("/", "%") and y == 0:
            self.err("division by zero")
        if op in COMPARE:
            return ("num", int({"==": x == y, "!=": x != y, "<": x < y, ">": x > y, "<=": x <= y, ">=": x >= y}[op]))
        if wide == "fnum":
            return ("fnum", fbits({"+": lambda: x + y, "-": lambda: x - y, "*": lambda: x * y, "/": lambda: x / y}[op]()))
        bits = 31 if wide == "lnum" else 15
        v = {"+": lambda: x + y, "-": lambda: x - y, "*": lambda: x * y,
             "/": lambda: int(x / y), "%": lambda: x - int(x / y) * y,
             "&": lambda: x & y, "|": lambda: x | y, "^": lambda: x ^ y,
             "<<": lambda: x << (y & bits), ">>": lambda: x >> (y & bits)}[op]()
        return (wide, int(v) & (0xFFFFFFFF if wide == "lnum" else 0xFFFF))

    def cast(self, t, e):
        if t.kind in ("int", "long", "float") and not (t.kind == "long" and t.unsigned):
            c = self.const_as(e, t)
            if c:
                return c
        return ("cast", t, e)

    def unary(self):
        k = self.peek()
        if k in ("-", "!", "~"):
            self.next()
            e = self.unary()
            if self.etype(e).kind == "struct":
                node = self.operator(k, e, [])
                if node is None:
                    self.err("there is no operator%s for this" % k)
                return node
            e = self.hexnum(e) or e
            if e[0] == "num":
                return ("num", {"-": -e[1], "!": int(not e[1]), "~": ~e[1]}[k] & 0xFFFF)
            if e[0] == "lnum" and k != "!":
                return ("lnum", (-e[1] if k == "-" else ~e[1]) & 0xFFFFFFFF)
            if e[0] == "fnum" and k == "-":
                return ("fnum", e[1] ^ 0x80000000)
            return ("un", k, e)
        if k == "+":
            self.next()
            return self.unary()
        if k == "*":
            self.next()
            e = self.unary()
            if self.etype(e).kind == "struct":
                node = self.operator("*", e, [])
                if node:
                    return node
            if not self.etype(e).ptrlike():
                self.err("* needs a pointer")
            return ("deref", e)
        if k == "&":
            self.next()
            return ("addr", self.unary())
        if k in ("++", "--"):
            self.next()
            e = self.unary()
            if self.etype(e).kind == "struct":
                node = self.operator(k, e, [])
                if node is None:
                    self.err("there is no operator%s for this" % k)
                return node
            return ("pre", k[0], e)
        if k == "sizeof":
            self.next()
            if self.peek() == "(" and self.is_type(1):
                self.next()
                t = self.pointers(self.base_type())
                t, _ = self.array_dims(t)
                self.expect(")")
            else:
                t = self.etype(self.unary())
            if t.kind == "ref":
                t = t.to
            return ("num", t.size())
        if k == "new":
            self.next()
            t = self.pointers(self.base_type())
            if self.accept("["):
                count = self.expr()
                self.expect("]")
                return ("new", t, None, count)
            args = self.call_args() if self.peek() == "(" else []
            return ("new", t, args, None)
        if k == "(" and self.is_type(1):
            self.next()
            t = self.pointers(self.base_type())
            self.expect(")")
            return self.cast(t, self.unary())
        if k in ("int", "long", "float", "double", "char", "unsigned", "short", "bool") and self.peek(1) == "(":
            t = self.base_type()            # float(x): a cast written like a call
            self.expect("(")
            e = self.expr()
            self.expect(")")
            return self.cast(t, e)
        return self.postfix()

    def postfix(self):
        e = self.primary()
        while True:
            k = self.peek()
            if k == "[":
                self.next()
                saved, self.in_targs = self.in_targs, 0
                i = self.expr()
                self.in_targs = saved
                self.expect("]")
                t = self.etype(e)
                if t.kind == "struct":
                    e = self.operator("[]", e, [i])
                    if e is None:
                        self.err("%s has no operator[]" % t.st.name)
                elif not t.ptrlike():
                    self.err("[] needs an array or a pointer")
                else:
                    e = ("idx", e, i)
            elif k in (".", "->"):
                self.next()
                t = self.etype(e)
                if k == "->":
                    if t.kind != "ptr" or t.to.kind != "struct":
                        self.err("-> needs a pointer to a struct")
                    st = t.to.st
                else:
                    if t.kind != "struct":
                        self.err(". needs a struct")
                    st = t.st
                name = self.member_name()
                if self.peek() == "(":
                    if not st.find(name):
                        self.err("%s has no member function %s" % (st.name, name))
                    args = self.call_args()
                    f = self.pick(st.find(name), args, "%s::%s" % (st.name, name))
                    e = self.call_node(("mcall", e, f, args, k == "->", k == "." and e[0] in ("lvar", "gvar")), f)
                else:
                    if st.field(name) is None:
                        self.err("%s has no member %s" % (st.name, name))
                    e = ("mem", e, st.field(name), k == "->")
            elif k == "(" and self.etype(e).kind == "struct":
                args = self.call_args()
                e = self.operator("()", e, args)
                if e is None:
                    self.err("this object cannot be called: it has no operator()")
            elif k in ("++", "--"):
                self.next()
                if self.etype(e).kind == "struct":
                    node = self.operator(k, e, [("num", 0)]) or self.operator(k, e, [])
                    if node is None:
                        self.err("there is no operator%s for this" % k)
                    e = node
                else:
                    e = ("post", k[0], e)
            else:
                return e

    def primary(self):
        t = self.next()
        k = t[0]
        if k == "num":
            return ("num", t[1] & 0xFFFF)
        if k == "unum":
            return ("cast", UINT, ("num", t[1]))
        if k == "ulnum":
            return ("cast", ULONG, ("lnum", t[1]))
        if k in ("lnum", "fnum"):
            return (k, t[1])
        if k == "str":
            return ("str", self.string(t[1]))
        if k in ("true", "false"):
            return ("num", int(k == "true"))
        if k == "nullptr":
            return ("num", 0)
        if k == "(":
            saved, self.in_targs = self.in_targs, 0
            e = self.expr()
            self.in_targs = saved
            self.expect(")")
            return e
        if k == "this":
            if not (self.fn and self.fn.cls):
                self.err("this outside a member function")
            return ("this",)
        if k != "id":
            self.pos -= 1
            self.err("an expression is expected, not '%s'" % k)
        name = t[1]
        if name == "std" and self.peek() == "::":
            self.next()
            name = self.ident()
        v = self.lookup(name)
        if v:
            return ("deref", ("rawvar", v)) if v.type.kind == "ref" else ("lvar", v)
        cls = self.fn.cls if self.fn else None
        if cls and self.peek() != "(" and cls.field(name):
            return ("mem", ("this",), cls.field(name), True)
        if cls and self.peek() == "(" and cls.find(name):
            args = self.call_args()
            f = self.pick(cls.find(name), args, name)
            return self.call_node(("mcall", ("this",), f, args, True, False), f)
        if name in self.structs and self.peek() == "::":        # Base::f(...): that one, whatever the object is
            st = self.structs[name]
            self.next()
            mname = self.member_name()
            if not cls or not cls.derives(st) or not st.find(mname):
                self.err("%s::%s cannot be called here" % (name, mname))
            args = self.call_args()
            f = self.pick(st.find(mname), args, "%s::%s" % (name, mname))
            return self.call_node(("mcall", ("this",), f, args, True, True), f)
        tpl = self.templates.get(name)
        if tpl and tpl.kind == "func" and self.peek() in ("(", "<"):
            f, args = self.template_call(tpl)
            return self.call_node(("call", f, args), f)
        made = None                     # Name(args): an object without a name, or a cast
        if tpl and tpl.kind == "class" and self.peek() == "<":
            self.pos -= 1
            made = self.base_type()
        elif self.peek() == "(" and isinstance(self.alias(name), Type):
            made = self.alias(name)
        elif self.peek() == "(" and name in self.structs and name not in self.funcs:
            made = Type("struct", st=self.structs[name])
        if made is not None:
            if made.kind == "struct":
                return ("deref", ("ctmp", self.temp(made), self.call_args()))
            self.expect("(")
            e = self.expr()
            self.expect(")")
            return self.cast(made, e)
        if self.peek() == "(":
            if name not in self.funcs:
                self.pos -= 1
                self.err("the function %s is not declared" % name)
            args = self.call_args()
            f = self.pick(self.funcs[name], args, name)
            return self.call_node(self.printf_node(f, args), f)
        if name in self.consts:
            c = self.consts[name]
            return c if isinstance(c, tuple) else ("num", c & 0xFFFF)
        if isinstance(self.alias(name), int):
            return ("num", self.alias(name) & 0xFFFF)
        if name in self.globals:
            v = self.globals[name]
            return ("stream", v) if v.kind == "stream" else ("gvar", v)
        self.pos -= 1
        self.err("%s is not declared" % name)

    def call_node(self, node, f):
        """What a call is worth: a reference stands for the thing itself, and a
        struct that comes back by value needs a place."""
        if node[0] == "printx":
            return node
        if f.ret.kind == "ref":
            return ("deref", ("refcall", node))
        if f.sret:
            return ("deref", ("sretcall", node, self.temp(f.ret)))
        return node

    def printf_node(self, f, args):
        """printf with long or float values: the format is taken apart here, so that
        the library's printf stays small."""
        node = ("call", f, args)
        if f.name != "printf" or f.cls or not args or args[0][0] != "str":
            return node
        fmt, parts, text, rest, i = self.strdata[args[0][1]], [], [], list(args[1:]), 0
        wide = any(self.etype(a).wide() for a in rest)
        while i < len(fmt):
            c = fmt[i]
            i += 1
            if c != 37 or i >= len(fmt):
                text.append(c)
                continue
            if fmt[i] == 37:
                text.append(37)
                i += 1
                continue
            spec = ""
            while i < len(fmt) and chr(fmt[i]) in "0123456789.l":
                spec += chr(fmt[i])
                i += 1
            if i >= len(fmt) or not rest:
                return node
            conv = chr(fmt[i])
            i += 1
            a = rest.pop(0)
            if text:
                parts.append(("text", text))
                text = []
            if conv in "fge":
                digits = spec.split(".")[1].rstrip("l") if "." in spec else ""
                parts.append(("f" if conv == "f" else "g", a, int(digits) if digits else 6))
                wide = True
            elif "l" in spec and conv in "dux":
                parts.append(("l" + conv, a))
                wide = True
            elif conv in "duxcs" and spec in ("", "l"):
                parts.append((conv, a))
            else:
                return node             # something for the library's printf to sort out
        if not wide:
            return node
        if text:
            parts.append(("text", text))
        self.strs.pop(args[0][1], None)         # the format itself is not needed any more
        return ("printx", [("text", self.string(p[1])) if p[0] == "text" else p for p in parts])

    # ---- which function is meant ----------------------------------------------------
    def match(self, pt, a):
        """How well the argument a fits a parameter of type pt: 0 exactly, more for a
        conversion, None if not at all."""
        at = self.etype(a)
        if pt.kind == "ref":
            pt = pt.to
            if pt.kind == "struct":
                if at.kind != "struct" or not at.st.derives(pt.st):
                    return None
                return 0 if at.st is pt.st else 1
            if pt.kind in ("ostream", "istream"):
                return 0 if at.kind == pt.kind else None
        if at.kind == "struct" or pt.kind == "struct" or at.kind in ("ostream", "istream", "endl", "void"):
            return None
        if pt.arith():
            if at.arith():
                if at.kind == pt.kind:
                    return 0
                return 1 if "float" not in (at.kind, pt.kind) else 2
            return 3                    # a pointer where a number is wanted: C lets it pass
        if pt.ptrlike():
            if at.ptrlike():
                if same(at.to, pt.to):
                    return 0
                if at.to.kind == "struct" and pt.to.kind == "struct":
                    return 1 if at.to.st.derives(pt.to.st) else None
                return 1 if "void" in (at.to.kind, pt.to.kind) else 2
            if a[0] == "num" and a[1] == 0:
                return 1
            return 3 if at.kind in ("int", "char") else None
        return 3

    def score(self, f, args):
        n = len(f.params)
        if len(args) < n or (len(args) > n and not f.varargs):
            return None
        total = 0
        for (_, pt), a in zip(f.params, args):
            s = self.match(pt, a)
            if s is None:
                return None
            total += s
        return total

    def viable(self, cands, args):
        return any(self.score(f, args) is not None for f in cands)

    def pick(self, cands, args, what):
        f = self.choose(cands, args, what)
        if getattr(f, "broken", None):
            raise CError(f.broken)
        return f

    def choose(self, cands, args, what):
        if len(cands) == 1:             # no choice: as lenient as C
            f = cands[0]
            if len(args) < len(f.params) or (len(args) > len(f.params) and not f.varargs):
                self.err("%s takes %d argument%s" % (what, len(f.params), "" if len(f.params) == 1 else "s"))
            return f
        best, least = None, None
        for f in cands:
            s = self.score(f, args)
            if s is not None and (least is None or s < least):
                best, least = f, s
        if best is None:
            self.err("no %s takes these arguments" % what)
        return best

    # ---- expressions: their types -------------------------------------------------
    @staticmethod
    def arith_type(a, b):
        if "float" in (a.kind, b.kind):
            return FLOAT
        if "long" in (a.kind, b.kind):
            return ULONG if (a.kind == "long" and a.unsigned) or (b.kind == "long" and b.unsigned) else LONG
        return UINT if (a.unsigned and a.kind == "int") or (b.unsigned and b.kind == "int") else INT

    def etype(self, e):
        k = e[0]
        if k == "num":
            return INT
        if k == "lnum":
            return LONG
        if k == "fnum":
            return FLOAT
        if k == "str":
            return ptr(CHAR)
        if k in ("lvar", "gvar", "stream"):
            return e[1].type
        if k == "rawvar":
            return ptr(e[1].type.to)
        if k == "this":
            return ptr(Type("struct", st=self.fn.cls))
        if k in ("deref", "idx"):
            return self.etype(e[1]).to
        if k == "addr":
            return ptr(self.etype(e[1]))
        if k == "mem":
            return e[2][0]
        if k == "call":
            return e[1].ret
        if k == "mcall":
            return e[2].ret
        if k == "refcall":
            return ptr(self.etype(e[1]).to)
        if k == "sretcall":
            return ptr(self.etype(e[1]))
        if k == "ctmp":
            return ptr(e[1].type)
        if k in ("land", "lor", "printx", "hl"):
            return INT
        if k == "un":
            t = self.etype(e[2])
            return t if t.wide() and e[1] != "!" else INT
        if k == "bin":
            op, a, b = e[1], self.etype(e[2]), self.etype(e[3])
            if a.kind in ("ostream", "istream"):
                return a
            if op in COMPARE:
                return INT
            if op in ("<<", ">>"):
                return a if a.wide() else UINT if a.unsigned else INT
            if a.arith() and b.arith() and (a.wide() or b.wide()):
                return self.arith_type(a, b)
            if op in ("+", "-"):
                if a.ptrlike() and b.ptrlike():
                    return INT
                if a.ptrlike():
                    return ptr(a.to)
                if b.ptrlike():
                    return ptr(b.to)
            return self.arith_type(a, b)
        if k == "assign":
            return self.etype(e[1])
        if k == "opassign":
            return self.etype(e[2])
        if k in ("pre", "post"):
            return self.etype(e[2])
        if k == "cond":
            a, b = self.etype(e[2]), self.etype(e[3])
            return self.arith_type(a, b) if a.arith() and b.arith() and (a.wide() or b.wide()) else a
        if k == "comma":
            return self.etype(e[2])
        if k == "cast":
            return e[1]
        if k == "new":
            return ptr(e[1])
        raise CError("internal: type of %s" % k)

    @staticmethod
    def is_lvalue(e):
        if e[0] == "cond":              # a ? x : y is one if both are
            return Compiler.is_lvalue(e[2]) and Compiler.is_lvalue(e[3])
        return e[0] in ("lvar", "gvar", "deref", "idx", "mem")

    # ---- expressions: code. The value is left in HL, a long or float in DEHL ----------
    def load(self, t):
        """HL = address of a t -> its value."""
        if t.wide():
            self.emit("call __lload")
        elif t.kind == "char":
            self.emit("ld l,(hl)")
            self.emit("ld h,0")
        elif t.kind in ("int", "ptr"):
            self.emit("ld a,(hl)")
            self.emit("inc hl")
            self.emit("ld h,(hl)")
            self.emit("ld l,a")
        elif t.kind not in ("arr", "struct"):
            self.err("this has no value")

    def store(self, t):
        """DE = address, HL = value (16 bits): store it. HL keeps the value."""
        if t.kind == "char":
            self.emit("ld a,l")
            self.emit("ld (de),a")
        elif t.kind in ("int", "ptr"):
            self.emit("ex de,hl")
            self.emit("ld (hl),e")
            self.emit("inc hl")
            self.emit("ld (hl),d")
            self.emit("ex de,hl")
        else:
            self.err("this cannot be assigned as a whole")

    def near(self, v):
        return v.kind == "local" and -128 <= v.off and v.off + (3 if v.type.wide() else 1) <= 127

    def var_addr(self, v):
        if v.kind == "global":
            self.emit("ld hl,%s" % v.label)
        elif v.kind == "local":
            self.emit("push ix")
            self.emit("pop hl")
            self.emit("ld de,%d" % (v.off & 0xFFFF))
            self.emit("add hl,de")
        else:
            self.err("%s cannot be used like this" % v.name)

    def load_var(self, v):
        t = v.type
        if t.kind in ("arr", "struct"):
            self.var_addr(v)
        elif v.kind == "global":
            if t.kind == "char":
                self.emit("ld a,(%s)" % v.label)
                self.emit("ld l,a")
                self.emit("ld h,0")
            else:
                self.emit("ld hl,(%s)" % v.label)
                if t.wide():
                    self.emit("ld de,(%s+2)" % v.label)
        elif self.near(v):
            self.emit("ld l,(ix%+d)" % v.off)
            if t.kind == "char":
                self.emit("ld h,0")
            else:
                self.emit("ld h,(ix%+d)" % (v.off + 1))
            if t.wide():
                self.emit("ld e,(ix%+d)" % (v.off + 2))
                self.emit("ld d,(ix%+d)" % (v.off + 3))
        else:
            self.var_addr(v)
            self.load(t)

    def store_var(self, v):
        t = v.type
        if not t.scalar():
            self.err("%s cannot be assigned as a whole" % v.name)
        if v.kind == "global":
            if t.kind == "char":
                self.emit("ld a,l")
                self.emit("ld (%s),a" % v.label)
            else:
                self.emit("ld (%s),hl" % v.label)
                if t.wide():
                    self.emit("ld (%s+2),de" % v.label)
        elif self.near(v):
            self.emit("ld (ix%+d),l" % v.off)
            if t.kind != "char":
                self.emit("ld (ix%+d),h" % (v.off + 1))
            if t.wide():
                self.emit("ld (ix%+d),e" % (v.off + 2))
                self.emit("ld (ix%+d),d" % (v.off + 3))
        elif t.wide():
            self.emit("push de")
            self.emit("push hl")
            self.var_addr(v)
            self.emit("ld b,h")
            self.emit("ld c,l")
            self.emit("pop hl")
            self.emit("pop de")
            self.emit("call __lstore")
        else:
            self.emit("push hl")
            self.var_addr(v)
            self.emit("ex de,hl")
            self.emit("pop hl")
            self.store(t)

    def add_const(self, n):
        n &= 0xFFFF
        if n == 0:
            return
        if n <= 3:
            for _ in range(n):
                self.emit("inc hl")
        elif n >= 0xFFFD:
            for _ in range(0x10000 - n):
                self.emit("dec hl")
        else:
            self.emit("ld de,%d" % n)
            self.emit("add hl,de")

    def scale(self, size):
        """HL = HL * size (keeps DE when size is 1, 2 or 4)."""
        if size == 1:
            return
        if size & (size - 1) == 0:      # a power of two: shifts (keep DE)
            k = size.bit_length() - 1
            if k >= 8:
                self.emit("ld h,l")
                self.emit("ld l,0")
                k -= 8
            for _ in range(k):
                self.emit("add hl,hl")
            return
        self.emit("push de")
        if not self.mul_const(size):    # (doubling and adding where that is shorter)
            self.emit("ld de,%d" % size)
            self.emit("call __mul")
        self.emit("pop de")

    def wconst(self, v):
        self.emit("ld hl,%d" % (v & 0xFFFF))
        if (v >> 16) & 0xFFFF == v & 0xFFFF:    # (0 and -1: a byte less)
            self.emit("ld d,h")
            self.emit("ld e,l")
        else:
            self.emit("ld de,%d" % ((v >> 16) & 0xFFFF))

    def push(self, t):
        if t.wide():
            self.emit("push de")
        self.emit("push hl")
        return 2 if t.wide() else 1

    def convert(self, ft, tt):
        """The value of type ft that is in the registers becomes one of type tt."""
        fk, tk = ft.kind, tt.kind
        if tk == "float":
            if fk == "long":
                self.emit("call __ultof" if ft.unsigned else "call __ltof")
            elif fk == "int" and not ft.unsigned:
                self.emit("call __itof")
            elif fk != "float":
                self.emit("ld de,0")
                self.emit("call __ltof")
        elif tk == "long":
            if fk == "float":
                self.emit("call __ftol")
            elif fk == "int" and not ft.unsigned:
                self.emit("ld a,h")             # the sign goes on into DE
                self.emit("rla")
                self.emit("sbc a,a")
                self.emit("ld e,a")
                self.emit("ld d,a")
            elif fk != "long":
                self.emit("ld de,0")
        else:
            if fk == "float":
                self.emit("call __ftol")
            if tk == "char" and fk != "char":
                self.emit("ld h,0")

    def gen_as(self, e, t):
        """Code for e, its value as one of type t (which matters for long and float)."""
        te = self.etype(e)
        if not (t.wide() or te.wide()):
            self.gen(e)
            return
        c = self.const_as(e, t)
        if c:
            self.gen(c)
        else:
            self.gen(e)
            self.convert(te, t)

    def addr(self, e):
        """HL = the address of the object e names."""
        k = e[0]
        if k in ("lvar", "gvar"):
            self.var_addr(e[1])
        elif k == "deref":
            self.gen(e[1])
        elif k == "idx":
            t = self.etype(e[1])
            size = t.to.size()
            base = e[1]
            fixed = base[0] in ("gvar", "lvar") and base[1].type.kind == "arr" and e[2][0] != "num"
            if fixed and base[0] == "gvar":
                self.gen_as(e[2], INT)
                self.scale(size)
                self.emit("ld de,%s" % base[1].label)
                self.emit("add hl,de")
                return
            if fixed and base[1].kind == "local":
                self.gen_as(e[2], INT)
                self.scale(size)
                self.emit("ld de,%d" % (base[1].off & 0xFFFF))
                self.emit("add hl,de")
                self.emit("push ix")
                self.emit("pop de")
                self.emit("add hl,de")
                return
            self.gen(e[1])
            if e[2][0] == "num":
                self.add_const(s16(e[2][1]) * size)
            else:
                self.emit("push hl")
                self.gen_as(e[2], INT)
                self.scale(size)
                self.emit("pop de")
                self.emit("add hl,de")
        elif k == "mem":
            if e[3]:
                self.gen(e[1])
            else:
                self.addr(e[1])
            self.add_const(e[2][1])
        elif k == "str":
            self.emit("ld hl,%s" % e[1])
        elif k == "cond":
            l_else, l_end = self.label(), self.label()
            self.branch_false(e[1], l_else)
            self.addr(e[2])
            self.jump(l_end)
            self.lab(l_else)
            self.addr(e[3])
            self.lab(l_end)
        else:
            self.err("this is not something that can be assigned or pointed at")

    def simple(self, e):
        return e[0] in ("lvar", "gvar") and e[1].type.scalar()

    def copy_struct(self, dst, src):
        t = self.etype(dst)
        if self.etype(src).kind != "struct" or not self.is_lvalue(src) or not self.is_lvalue(dst):
            self.err("%s needs another %s here" % (t.st.name, t.st.name))
        self.addr(src)
        self.emit("push hl")
        self.addr(dst)
        self.emit("ex de,hl")
        self.emit("pop hl")
        self.emit("ld bc,%d" % t.size())
        self.emit("ldir")

    def truth(self, t):
        """Flags: NZ when the long or float in DEHL is not 0."""
        if t.kind == "float":
            self.emit("ld a,d")
            self.emit("add a,a")
            self.emit("or e")
        else:
            self.emit("ld a,d")
            self.emit("or e")
        self.emit("or h")
        self.emit("or l")

    def step(self, t, sign):
        """DEHL (a long or a float) + 1 or - 1."""
        if t.kind == "float":
            self.push(t)
            self.wconst(0x3F800000)
            self.emit("call __fadd" if sign == "+" else "call __fsub")
            return
        l = self.label()
        if sign == "+":
            self.emit("inc hl")
            self.emit("ld a,h")
            self.emit("or l")
            self.jump(l, "nz")
            self.emit("inc de")
        else:
            self.emit("ld a,h")
            self.emit("or l")
            self.jump(l, "nz")
            self.emit("dec de")
        self.lab(l)
        if sign == "-":
            self.emit("dec hl")

    def gen(self, e, need=True):
        """Code for e; with need, its value ends up in HL (DEHL)."""
        k = e[0]
        if k == "num":
            self.emit("ld hl,%d" % (e[1] & 0xFFFF))
        elif k in ("lnum", "fnum"):
            self.wconst(e[1])
        elif k == "str":
            self.emit("ld hl,%s" % e[1])
        elif k in ("lvar", "gvar"):
            self.load_var(e[1])
        elif k == "rawvar":
            self.load_var(Var(e[1].name, ptr(e[1].type.to), e[1].kind, e[1].label, e[1].off))
        elif k == "stream":
            if e[1].type.kind == "endl":
                self.err("endl belongs behind cout <<")
        elif k == "hl":
            pass
        elif k == "this":
            self.emit("ld l,(ix%+d)" % self.this_off)
            self.emit("ld h,(ix%+d)" % (self.this_off + 1))
        elif k in ("deref", "idx", "mem"):
            t = self.etype(e)
            if t.kind in ("ostream", "istream"):
                self.gen(e[1], False)       # a reference to cout: only what it costs to get there
            else:
                self.addr(e)
                self.load(t)
        elif k == "addr":
            self.addr(e[1])
        elif k == "un":
            t = self.etype(e[2])
            self.gen(e[2])
            if t.wide():
                if e[1] == "!":
                    self.truth(t)
                    self.emit("call __bz")
                elif e[1] == "~":
                    if t.kind == "float":
                        self.err("~ does not work on float")
                    self.emit("call __lcom")
                elif t.kind == "float":
                    self.emit("ld a,d")
                    self.emit("xor 128")
                    self.emit("ld d,a")
                else:
                    self.emit("call __lneg")
            elif e[1] == "-":
                self.emit("call __neg")
            elif e[1] == "!":
                self.emit("call __not")
            else:
                self.emit("ld a,h")
                self.emit("cpl")
                self.emit("ld h,a")
                self.emit("ld a,l")
                self.emit("cpl")
                self.emit("ld l,a")
        elif k == "bin":
            self.binop(e)
        elif k in ("land", "lor"):
            l_out, l_end = self.label(), self.label()
            for part in (e[1], e[2]):
                if k == "land":
                    self.branch_false(part, l_out)
                else:
                    self.branch_true(part, l_out)
            self.emit("ld hl,%d" % (1 if k == "land" else 0))
            self.jump(l_end)
            self.lab(l_out)
            self.emit("ld hl,%d" % (0 if k == "land" else 1))
            self.lab(l_end)
        elif k == "assign":
            self.assign(e, need)
        elif k == "opassign":
            self.opassign(e, need)
        elif k in ("pre", "post"):
            self.incdec(e, need)
        elif k == "cond":
            t = self.etype(e)
            l_else, l_end = self.label(), self.label()
            self.branch_false(e[1], l_else)
            self.gen_as(e[2], t)
            self.jump(l_end)
            self.lab(l_else)
            self.gen_as(e[3], t)
            self.lab(l_end)
        elif k == "comma":
            self.gen(e[1], False)
            self.gen(e[2], need)
        elif k == "cast":
            if e[1].kind == "void":
                self.gen(e[2], False)
            else:
                self.gen(e[2])
                self.convert(self.etype(e[2]), e[1])
        elif k == "call":
            self.call(e[1], e[2])
        elif k == "mcall":
            self.call(e[2], e[3], e[1], e[4], e[5])
        elif k == "refcall":
            self.gen(e[1])
        elif k == "sretcall":
            c = e[1]
            if c[0] == "call":
                self.call(c[1], c[2], sret=e[2])
            else:
                self.call(c[2], c[3], c[1], c[4], c[5], sret=e[2])
        elif k == "ctmp":
            self.construct(("lvar", e[1]), e[1].type, e[2])
            self.var_addr(e[1])
        elif k == "new":
            self.new(e)
        elif k == "printx":
            for p in e[1]:
                if p[0] == "text":
                    self.keep_local(("str", p[1]))
                    self.emit("ld hl,%s" % p[1])
                    self.emit("call __pstr")
                elif p[0] in ("d", "u", "x", "c"):
                    self.gen_as(p[1], INT)
                    if p[0] == "c":
                        self.emit("ld a,l")
                    self.emit("call " + {"d": "__pint", "u": "__puns", "x": "__phex", "c": "__putc"}[p[0]])
                elif p[0] == "s":
                    self.gen(p[1])
                    self.emit("call __pstr")
                elif p[0] in ("ld", "lu", "lx"):
                    self.gen_as(p[1], LONG)
                    self.emit("call " + {"ld": "__plong", "lu": "__pulong", "lx": "__plhex"}[p[0]])
                else:
                    self.gen_as(p[1], FLOAT)
                    if p[0] == "f":
                        self.emit("ld a,%d" % p[2])
                    self.emit("call __pfix" if p[0] == "f" else "call __pfloat")
        else:
            raise CError("internal: code for %s" % k)

    def assign(self, e, need):
        t = self.etype(e[1])
        if t.kind == "struct":
            self.copy_struct(e[1], e[2])
            return
        if not t.scalar():
            self.err("this cannot be given a value")
        if t.kind == "char" and e[2][0] == "num":
            e = (e[0], e[1], ("num", e[2][1] & 255))
        if t.wide():
            if t.kind == "long" and e[2][0] == "num" and not need and self.simple(e[1]) and e[1][1].kind == "local" \
                    and self.near(e[1][1]):
                zero = False                # a constant, a byte at a time: the registers are not needed
                value, tv = e[2][1], self.etype(e[2])
                if not tv.wide():           # (a short constant: widened as a conversion would)
                    value &= 0xFFFF
                    if value & 0x8000 and not tv.unsigned and tv.kind == "int":
                        value -= 0x10000
                for i in range(4):
                    byte = (value >> (8 * i)) & 255
                    if byte:
                        self.emit("ld (ix%+d),%d" % (e[1][1].off + i, byte))
                    else:
                        if not zero:
                            self.emit("xor a")
                            zero = True
                        self.emit("ld (ix%+d),a" % (e[1][1].off + i))
            elif self.simple(e[1]):
                self.gen_as(e[2], t)
                self.store_var(e[1][1])
            else:
                self.addr(e[1])
                self.emit("push hl")
                self.gen_as(e[2], t)
                self.emit("pop bc")
                self.emit("call __lstore")
        elif e[2][0] == "num" and not need and self.store_const(e[1], t, e[2][1] & 0xFFFF):
            pass
        elif self.simple(e[1]):
            self.gen_as(e[2], t)
            self.store_var(e[1][1])
        else:
            self.addr(e[1])
            self.emit("push hl")
            self.gen_as(e[2], t)
            self.emit("pop de")
            self.store(t)

    def opassign(self, e, need=True):
        op, t, tr = e[1], self.etype(e[2]), self.etype(e[3])
        if not (t.wide() or (tr.wide() and op not in ("<<", ">>"))):
            if self.simple(e[2]):
                self.binop(("bin", op, e[2], e[3]))
                self.store_var(e[2][1])
            else:
                self.addr(e[2])
                self.emit("push hl")
                self.load(t)
                self.emit("push hl")
                self.gen(e[3])
                self.operate(op, t, tr, True)
                self.emit("pop de")
                self.store(t)
            if need and t.kind == "char":
                self.emit("ld h,0")         # (c += 10 is the char stored: 250 + 10 is 4)
            return
        ct = t if op in ("<<", ">>") else self.arith_type(t, tr)
        if self.simple(e[2]):
            self.gen_as(e[2], ct)
            self.wide_op(op, e[3], ct)
            self.convert(ct, t)
            self.store_var(e[2][1])
            return
        self.addr(e[2])
        self.emit("push hl")
        self.load(t)
        self.convert(t, ct)
        self.wide_op(op, e[3], ct)
        self.convert(ct, t)
        if t.wide():
            self.emit("pop bc")
            self.emit("call __lstore")
        else:
            self.emit("pop de")
            self.store(t)

    def incdec(self, e, need):
        k, t = e[0], self.etype(e[2])
        if not need and self.simple(e[2]) and self.near(e[2][1]) and e[2][1].kind == "local":
            # a variable of the function counted up or down where it stands, when its value is not
            # wanted here: shorter than fetching, counting and putting back, and quicker
            off = e[2][1].off
            if t.kind == "char":
                self.emit("%s (ix%+d)" % ("inc" if e[1] == "+" else "dec", off))
                return
            if e[1] == "+" and (t.kind == "long" or (t.kind == "int") or (t.ptrlike() and t.to.size() == 1)):
                l = self.label()
                for i in range(4 if t.kind == "long" else 2):
                    if i:
                        self.jump(l, "nz")
                    self.emit("inc (ix%+d)" % (off + i))
                self.lab(l)
                return
        if t.wide():
            back = "-" if e[1] == "+" else "+"
            if self.simple(e[2]):
                self.load_var(e[2][1])
                self.step(t, e[1])
                self.store_var(e[2][1])
            else:
                self.addr(e[2])
                self.emit("push hl")
                self.load(t)
                self.step(t, e[1])
                self.emit("pop bc")
                self.emit("call __lstore")
            if k == "post" and need:
                self.step(t, back)
            return
        step = t.to.size() if t.ptrlike() else 1
        if e[1] == "-":
            step = -step
        if self.simple(e[2]):
            self.load_var(e[2][1])
            self.add_const(step)
            self.store_var(e[2][1])
        else:
            self.addr(e[2])
            self.emit("push hl")
            self.load(t)
            self.add_const(step)
            self.emit("pop de")
            self.store(t)
        if k == "post" and need:
            self.add_const(-step)
            if t.kind == "char":
                self.emit("ld h,0")
        elif need and t.kind == "char":
            # ++c is the char that was stored: 255 + 1 is 0, not 256 (sshd's nonce counted with
            # if (++iv[i]) break, and its carry never went on)
            self.emit("ld h,0")

    def store_const(self, target, t, n):
        """target = n when the value is not needed afterwards: True if done here."""
        wide = t.kind != "char"
        if self.simple(target):
            v = target[1]
            if v.kind == "global":
                if wide:
                    return False
                self.emit("ld a,%d" % (n & 255))
                self.emit("ld (%s),a" % v.label)
            elif self.near(v):
                self.emit("ld (ix%+d),%d" % (v.off, n & 255))
                if wide:
                    self.emit("ld (ix%+d),%d" % (v.off + 1, n >> 8))
            else:
                return False
            return True
        self.addr(target)
        self.emit("ld (hl),%d" % (n & 255))
        if wide:
            self.emit("inc hl")
            self.emit("ld (hl),%d" % (n >> 8))
        return True

    def call(self, f, args, obj=None, arrow=False, static=True, sret=None):
        n = 0
        if obj is None and f.name in self.checks and len(f.params) == 1 and len(args) == 1:
            # #pragma nonzero NAME OTHER: NAME(x) is x itself, and OTHER() is called when x is zero
            pt = f.params[0][1]
            self.gen_as(args[0], pt)
            self.emit("ld a,h")
            self.emit("or l")
            if pt.wide():
                self.emit("or d")
                self.emit("or e")
            self.emit("call z,_" + self.checks[f.name])
            return
        if obj is None and f.name in self.elems and len(f.params) == 1 and len(args) == 1 \
                and not f.params[0][1].wide():
            # #pragma element NAME ROUTINE [FUNCTION] of a function of one argument: it is in HL
            self.gen_as(args[0], f.params[0][1])
            routine = self.elems[f.name]
            self.emit("call " + routine[0])
            if len(routine) > 1 and self.fn:
                need = "%s__n%s equ _%s" % (self.fn.label, routine[0], routine[1])
                if need not in self.fnstrs:
                    self.fnstrs.append(need)
            return
        if obj is None and f.name in self.elems and len(f.params) == 2 and len(args) == 2 \
                and f.params[1][1].wide() and not f.params[0][1].wide():
            # #pragma element NAME ROUTINE [FUNCTION]: NAME(p, i) is ROUTINE, with p in BC and the long i in DEHL
            # (and the routine calls FUNCTION)
            p = args[0]
            while p[0] == "cast" and self.etype(p).kind == "ptr":
                p = p[2]
            simple = p[0] == "lvar" and self.near(p[1]) and self.etype(p).kind == "ptr"
            if not simple:
                self.gen_as(args[0], f.params[0][1])
                self.emit("push hl")
            self.gen_as(args[1], f.params[1][1])
            if simple:
                self.emit("ld c,(ix%+d)" % p[1].off)
                self.emit("ld b,(ix%+d)" % (p[1].off + 1))
            else:
                self.emit("pop bc")
            routine = self.elems[f.name]
            self.emit("call " + routine[0])
            if len(routine) > 1 and self.fn:    # (for the linker: a part that has this function has what the routine calls)
                need = "%s__n%s equ _%s" % (self.fn.label, routine[0], routine[1])
                if need not in self.fnstrs:
                    self.fnstrs.append(need)
            return
        if obj is None and self.stays(f):
            for a in args:
                self.keep_local(a)
        for a in reversed(args[len(f.params):]):        # what "..." takes
            t = self.etype(a)
            if t.kind == "struct":
                self.err("a struct cannot be passed here: pass a pointer")
            self.gen(a)
            n += self.push(t)
        for (_, pt), a in reversed(list(zip(f.params, args))):
            if pt.kind != "ref":
                self.gen_as(a, pt)
                n += self.push(pt)
                continue
            if pt.to.kind in ("ostream", "istream"):
                self.gen(a, False)
                self.emit("ld hl,0")
            elif pt.copy:                               # a struct by value: a copy of it
                tmp = self.temp(pt.to)
                self.copy_struct(("lvar", tmp), a)
                self.var_addr(tmp)
            else:
                self.ref_to(pt.to, a)
            self.emit("push hl")
            n += 1
        if obj is not None:
            if obj[0] == "sp":                          # the object's address was pushed before the arguments
                self.emit("ld hl,%d" % (2 * n))
                self.emit("add hl,sp")
                self.load(INT)
            elif arrow:
                self.gen(obj)
            else:
                self.addr(obj)
            self.emit("push hl")
            n += 1
        virtual = obj is not None and f.vslot is not None and not static
        if sret is not None:
            self.var_addr(sret)
            self.emit("push hl")
            n += 1
            if virtual:
                self.emit("ld hl,2")
                self.emit("add hl,sp")
                self.load(INT)
        if virtual:                                     # through the object's table
            self.add_const(f.cls.vptr)
            self.load(INT)
            self.add_const(2 * f.vslot)
            self.load(INT)
            self.emit("call __jphl")
        else:
            self.emit("call " + f.label)
        self.clean("*" if virtual else f.label, n, f.ret.wide())

    def clean(self, label, n, wide=False):
        """The n words of arguments are to come off the stack after a call of label ("*": through a
        table of virtual functions). Who does that is known when the whole program has been read: a
        function that is compiled here takes its arguments off itself, on its way out (its callers are
        many, it is one); for one of the library, and one with "...", the caller does it. See settle()."""
        if n:
            self.emit(";;drop %s %d %d" % (label, n, wide))

    @staticmethod
    def drop(n, wide=False):
        """The lines that take n words off the stack; HL (and DE, for a long or float result) is kept."""
        if n <= 4 or wide:
            return ["        pop bc"] * n
        return ["        ex de,hl", "        ld hl,%d" % (2 * n), "        add hl,sp", "        ld sp,hl", "        ex de,hl"]

    def settle(self, lines):
        """Who cleans up after each call, now that it is known which functions have a body here."""
        out = []
        for l in lines:
            m = re.match(r"\s+;;drop (\S+) (\d+) (\d)$", l)
            if not m:
                out.append(l)
            elif m.group(1) != "*" and m.group(1) not in self.cleans:
                out += self.drop(int(m.group(2)), m.group(3) == "1")
        return out

    def new(self, e):
        t = e[1]
        if e[3] is not None:                            # new T[n]
            objects = t.kind == "struct" and self.has_ctor(t)
            self.gen_as(e[3], INT)
            if objects:
                self.emit("push hl")
            self.scale(t.size())
            self.emit("push hl")
            self.emit("call _malloc")
            self.emit("pop bc")
            self.need("malloc")
            if objects:
                f = self.pick(t.st.methods["__ctor"], [], "constructor of " + t.st.name)
                l = self.label()
                self.emit("pop bc")
                self.emit("push hl")
                self.emit("ld a,b")
                self.emit("or c")
                self.jump(l, "z")
                self.ctor_loop(t.st, f)
                self.lab(l)
                self.emit("pop hl")
            return
        self.emit("ld hl,%d" % t.size())
        self.emit("push hl")
        if self.newfn and t.kind == "struct":           # (#pragma new: an allocator of the program's own)
            if self.newfn not in self.funcs:
                self.err("#pragma new names %s, which is not declared" % self.newfn)
            self.emit("call _" + self.newfn)
            self.clean("_" + self.newfn, 1)
        else:
            self.emit("call _malloc")
            self.need("malloc")
            self.emit("pop bc")
        args = e[2] or []
        if t.kind != "struct":
            if args:
                self.err("%r has no constructor" % t)
            return
        ctors = t.st.methods.get("__ctor", [])
        if len(args) == 1 and not self.viable(ctors, args) and self.etype(args[0]).kind == "struct":
            self.emit("push hl")                        # new T(another one): a copy
            self.addr(args[0])
            self.emit("pop de")
            self.emit("push de")
            self.emit("ld bc,%d" % t.size())
            self.emit("ldir")
            self.emit("pop hl")
        elif ctors:
            self.emit("push hl")
            self.call(self.pick(ctors, args, "constructor of " + t.st.name), args, ("sp",))
            self.emit("pop hl")
        elif args:
            self.err("%s has no constructor" % t.st.name)

    WIDE = {"+": "add", "-": "sub", "*": "mul", "&": "and", "|": "or", "^": "xor", "<<": "shl"}

    def wide_op(self, op, b, ct):
        """DEHL (the left operand, of type ct) op b: the result in DEHL."""
        self.push(ct)
        if op in ("<<", ">>"):
            self.gen_as(b, INT)
        else:
            self.gen_as(b, ct)
        if ct.kind == "float":
            if op not in ("+", "-", "*", "/"):
                self.err("%s does not work on float" % op)
            self.emit("call __f" + {"+": "add", "-": "sub", "*": "mul", "/": "div"}[op])
        elif op in self.WIDE:
            self.emit("call __l" + self.WIDE[op])
        elif op == ">>":
            self.emit("call __lshr" if ct.unsigned else "call __lsar")
        else:
            self.emit("call __l%s%s" % ("u" if ct.unsigned else "", "div" if op == "/" else "mod"))

    def wide_compare(self, op, a, b):
        """Compare two numbers of which one is a long or a float: the condition
        (z, nz, c, nc) under which a op b is true."""
        ct = self.arith_type(self.etype(a), self.etype(b))
        if ct.kind == "long":           # against 0: its bytes, or its sign, say it all
            if op in ("==", "!=") and (a[0] == "num" and a[1] == 0 or b[0] == "num" and b[1] == 0):
                self.gen_as(b if a[0] == "num" and a[1] == 0 else a, ct)
                self.emit("ld a,h")
                self.emit("or l")
                self.emit("or e")
                self.emit("or d")
                return "z" if op == "==" else "nz"
            if op in ("<", ">=") and b[0] == "num" and b[1] == 0 and not ct.unsigned:
                self.gen_as(a, ct)
                self.emit("bit 7,d")
                return "nz" if op == "<" else "z"
        if op in (">", "<="):           # a > b is b < a
            a, b, op = b, a, {">": "<", "<=": ">="}[op]
        self.gen_as(a, ct)
        if ct.kind == "float":
            self.emit("call __fkey")
        self.push(ct)
        self.gen_as(b, ct)
        if ct.kind == "float":
            self.emit("call __fkey")
        self.emit("call __lucmp" if ct.kind == "long" and ct.unsigned else "call __lcmp")
        return {"==": "z", "!=": "nz", "<": "c", ">=": "nc"}[op]

    def binop(self, e):
        op, a, b = e[1], e[2], e[3]
        ta, tb = self.etype(a), self.etype(b)
        if ta.kind == "ostream" and op == "<<":
            return self.cout(a, b, tb)
        if ta.kind == "istream" and op == ">>":
            return self.cin(a, b, tb)
        if ta.kind in ("ostream", "istream"):
            self.err("cout takes << and cin takes >>")
        if ta.arith() and tb.arith() and (ta.wide() or (tb.wide() and op not in ("<<", ">>"))):
            if op in COMPARE:
                self.emit("call __b" + self.wide_compare(op, a, b))
                return
            ct = ta if op in ("<<", ">>") else self.arith_type(ta, tb)
            self.gen_as(a, ct)
            return self.wide_op(op, b, ct)
        if op == "*" and a[0] == "num" and b[0] != "num" and not ta.ptrlike() and not tb.ptrlike():
            a, b, ta, tb = b, a, tb, ta     # (a constant on the left: the same product)
        self.gen(a)
        if b[0] == "num":
            n = b[1]
            if op in ("+", "-") and ta.ptrlike():
                n *= ta.to.size()
            if op == "+":
                return self.add_const(n)
            if op == "-" and not tb.ptrlike():
                return self.add_const(-n)
            if op == "*" and not ta.ptrlike() and self.mul_const(n & 0xFFFF):
                return
            self.emit("ld de,%d" % (n & 0xFFFF))
            return self.operate(op, ta, tb, False, True)
        self.emit("push hl")
        self.gen(b)
        self.operate(op, ta, tb, True)

    def mul_const(self, n):
        """HL *= n (16 bits) by doubling and adding, where that is shorter than __mul: True if done."""
        if n == 0:
            self.emit("ld hl,0")
            return True
        if n == 1:
            return True
        bits = bin(n)[3:]               # the bits after the highest
        if len(bits) + bits.count("1") > 12:
            return False
        if "1" in bits:
            self.emit("ld d,h")
            self.emit("ld e,l")
        for bit in bits:
            self.emit("add hl,hl")
            if bit == "1":
                self.emit("add hl,de")
        return True

    def operate(self, op, ta, tb, stacked, scaled=False):
        """stacked: left is on the stack and right in HL; else HL = left, DE = right.
        Leaves HL = left op right."""
        if stacked:
            if op in ("+", "-") and ta.ptrlike() and not tb.ptrlike():
                self.scale(ta.to.size())
            self.emit("ex de,hl")
            self.emit("pop hl")
        if op == "+":
            if tb.ptrlike() and not ta.ptrlike():
                self.scale(tb.to.size())
            self.emit("add hl,de")
        elif op == "-":
            self.emit("or a")
            self.emit("sbc hl,de")
            if ta.ptrlike() and tb.ptrlike():
                size = ta.to.size()
                if size == 2:
                    self.emit("sra h")
                    self.emit("rr l")
                elif size != 1:
                    self.emit("ld de,%d" % size)
                    self.emit("call __sdiv")
        elif op == "*":
            self.emit("call __mul")
        elif op in ("/", "%"):
            self.emit("call __div" if ta.unsigned or tb.unsigned else "call __sdiv")
            if op == "%":
                self.emit("ex de,hl")
        elif op in ("&", "|", "^"):
            ins = {"&": "and", "|": "or", "^": "xor"}[op]
            self.emit("ld a,h")
            self.emit("%s d" % ins)
            self.emit("ld h,a")
            self.emit("ld a,l")
            self.emit("%s e" % ins)
            self.emit("ld l,a")
        elif op == "<<":
            self.emit("call __shl")
        elif op == ">>":
            self.emit("call __shr" if ta.unsigned else "call __sar")
        else:
            name = {"==": "eq", "!=": "ne", "<": "lt", ">": "gt", "<=": "le", ">=": "ge"}[op]
            if self.is_unsigned(ta, tb) and name not in ("eq", "ne"):
                name = "u" + name
            self.emit("call __" + name)

    def cout(self, a, b, tb):
        self.gen(a, False)
        if tb.kind == "endl":
            self.emit("ld a,10")
            self.emit("call __putc")
            return
        self.gen(b)
        if tb.kind == "char" and not tb.boolean:
            self.emit("ld a,l")
            self.emit("call __putc")
        elif tb.ptrlike() and tb.to.kind == "char":
            self.emit("call __pstr")
        elif tb.kind == "float":
            self.emit("call __pfloat")
        elif tb.kind == "long":
            self.emit("call __pulong" if tb.unsigned else "call __plong")
        elif tb.kind == "int" and tb.unsigned:
            self.emit("call __puns")
        elif tb.kind in ("int", "char"):
            self.emit("call __pint")
        elif tb.ptrlike():
            self.emit("call __phex")
        else:
            self.err("cout cannot print this")

    def cin(self, a, b, tb):
        self.gen(a, False)
        self.emit("call __flush")
        if tb.ptrlike() and tb.to.kind == "char":
            self.gen(b)
            self.emit("call __cin_s")
        elif tb.wide():
            reader = "call __cin_f" if tb.kind == "float" else "call __cin_l"
            if self.simple(b):
                self.emit(reader)
                self.store_var(b[1])
            else:
                self.addr(b)
                self.emit("push hl")
                self.emit(reader)
                self.emit("pop bc")
                self.emit("call __lstore")
        elif tb.kind == "int":
            self.need("atoi")
            if self.simple(b):
                self.emit("call __cin_i")
                self.store_var(b[1])
            else:
                self.addr(b)
                self.emit("push hl")
                self.emit("call __cin_i")
                self.emit("pop de")
                self.store(tb)
        else:
            self.err("cin reads into a number or a char array")

    def branch_false(self, e, label):
        if e[0] == "land":
            self.branch_false(e[1], label)
            self.branch_false(e[2], label)
        elif e[0] == "lor":
            l_ok = self.label()
            self.branch_true(e[1], l_ok)
            self.branch_false(e[2], label)
            self.lab(l_ok)
        elif e[0] == "un" and e[1] == "!":
            self.branch_true(e[2], label)
        elif e[0] in CONSTS:
            if not e[1] & 0x7FFFFFFF:
                self.jump(label)
        else:
            self.jump(label, self.INV[self.flags(e)])

    def branch_true(self, e, label):
        if e[0] == "lor":
            self.branch_true(e[1], label)
            self.branch_true(e[2], label)
        elif e[0] == "land":
            l_no = self.label()
            self.branch_false(e[1], l_no)
            self.branch_true(e[2], label)
            self.lab(l_no)
        elif e[0] == "un" and e[1] == "!":
            self.branch_false(e[2], label)
        elif e[0] in CONSTS:
            if e[1] & 0x7FFFFFFF:
                self.jump(label)
        else:
            self.jump(label, self.flags(e))

    INV = {"z": "nz", "nz": "z", "c": "nc", "nc": "c"}

    def signed_compare(self, op, a, b):
        """a op b for two signed 16-bit numbers (< > <= >=), in line: the condition under which it is
        true. With the sign bits turned round, signed order is unsigned order (as __lt does it)."""
        if a[0] == "num" and b[0] != "num":
            a, b, op = b, a, {"<": ">", ">": "<", "<=": ">=", ">=": "<="}[op]
        if b[0] == "num":
            n = b[1] & 0xFFFF
            n = n - 0x10000 if n >= 0x8000 else n
            if op in (">", "<="):       # a > n is a >= n+1
                if n == 32767:
                    self.gen(a)
                    self.emit("or a" if op == ">" else "scf")
                    return "c"          # (never, always)
                n, op = n + 1, {">": ">=", "<=": "<"}[op]
            self.gen(a)
            if n == 0:
                self.emit("bit 7,h")
                return "nz" if op == "<" else "z"
            self.emit("ld a,h")
            self.emit("xor #80")
            self.emit("ld h,a")
            self.emit("ld de,%d" % ((n ^ 0x8000) & 0xFFFF))
            self.emit("or a")
            self.emit("sbc hl,de")
            return "c" if op == "<" else "nc"
        if op in (">", "<="):           # a > b is b < a
            a, b, op = b, a, {">": "<", "<=": ">="}[op]
        self.gen(a)
        self.emit("ld a,h")
        self.emit("xor #80")
        self.emit("ld h,a")
        self.emit("push hl")
        self.gen(b)
        self.emit("ld a,h")
        self.emit("xor #80")
        self.emit("ld d,a")
        self.emit("ld e,l")
        self.emit("pop hl")
        self.emit("or a")
        self.emit("sbc hl,de")
        return "c" if op == "<" else "nc"

    def is_unsigned(self, ta, tb):
        return ta.ptrlike() or tb.ptrlike() or (ta.unsigned and ta.kind == "int") \
            or (tb.unsigned and tb.kind == "int")

    def flags(self, e):
        """Code that leaves the truth of e in the flags: returns the condition
        (z, nz, c, nc) under which e is true."""
        if e[0] == "bin" and e[1] in COMPARE:
            op, a, b = e[1], e[2], e[3]
            ta, tb = self.etype(a), self.etype(b)
            if ta.kind in ("ostream", "istream"):
                self.err("cout takes << and cin takes >>")
            if ta.arith() and tb.arith() and (ta.wide() or tb.wide()):
                return self.wide_compare(op, a, b)
            if op in ("==", "!="):
                if a[0] == "num":
                    a, b = b, a
                self.gen(a)
                if b[0] == "num":
                    n = b[1] & 0xFFFF
                    if n == 0:
                        self.emit("ld a,h")
                        self.emit("or l")
                    elif n < 256:
                        self.emit("ld a,l")
                        self.emit("sub %d" % n)
                        self.emit("or h")
                    else:
                        self.emit("ld de,%d" % n)
                        self.emit("or a")
                        self.emit("sbc hl,de")
                else:
                    self.emit("push hl")
                    self.gen(b)
                    self.emit("pop de")
                    self.emit("or a")
                    self.emit("sbc hl,de")
                return "z" if op == "==" else "nz"
            if self.is_unsigned(ta, tb):
                if op in (">", "<="):       # a > b is b < a
                    a, b, op = b, a, {">": "<", "<=": ">="}[op]
                self.gen(a)
                if b[0] == "num":
                    self.emit("ld de,%d" % (b[1] & 0xFFFF))
                else:
                    self.emit("push hl")
                    self.gen(b)
                    self.emit("ex de,hl")
                    self.emit("pop hl")
                self.emit("or a")
                self.emit("sbc hl,de")
                return "c" if op == "<" else "nc"
            return self.signed_compare(op, a, b)
        t = self.etype(e)
        self.gen(e)
        if t.wide():
            self.truth(t)
        else:
            self.emit("ld a,h")
            self.emit("or l")
        return "nz"

    # ---- the result ------------------------------------------------------------------
    @staticmethod
    def peephole(lines):
        out, marks = [], []             # (line marks wait for the next line that stays, so that they see past them)
        for l in lines:
            if l.startswith(";@"):
                marks.append(l)
                continue
            s = l.strip()
            if out:
                p = out[-1].strip()
                m = re.match(r"ld \((\w+)\),hl$", p)
                if m and s == "ld hl,(%s)" % m.group(1):
                    continue                # HL still holds it
                if p.startswith("jr ") and "," not in p and s == p[3:] + ":":
                    out.pop()               # a jump to the next line
                if s == "pop de" and len(out) >= 2:
                    # push hl / load HL / pop de: the stack is not needed
                    if p.startswith("ld hl,") and out[-2].strip() == "push hl":
                        out[-2] = "        ex de,hl"
                        continue
                    if len(out) >= 3 and p.startswith("ld h,(ix") and out[-2].strip().startswith("ld l,(ix") \
                            and out[-3].strip() == "push hl":
                        out[-3] = "        ex de,hl"
                        continue
            out += marks
            marks = []
            out.append(l)
        return out + marks

    @staticmethod
    def reload(lines):
        """A variable of the function that is fetched right after it was stored: the registers still
        hold it (a long, a word, or the low word of a long), so the fetching goes. (Line marks are
        not lines here: each waits for the next line that stays.)"""
        all_, lines, marks, pend = lines, [], [], []
        for l in all_:
            if l.startswith(";@"):
                pend.append(l)
            else:
                lines.append(l)
                marks.append(pend)
                pend = []
        out, i, carry = [], 0, []

        def keep(i):
            out.extend(carry + marks[i])
            carry.clear()
            out.append(lines[i])
        while i < len(lines):
            keep(i)
            m = re.match(r"\s+ld \(ix([+-]\d+)\),l$", lines[i])
            i += 1
            if not m:
                continue
            o = int(m.group(1))
            n = 1
            while n < 4 and i < len(lines) and lines[i].strip() == "ld (ix%+d),%s" % (o + n, "lhed"[n]):
                keep(i)
                i, n = i + 1, n + 1
            if n == 3:
                continue
            k = 0
            while k < n and i + k < len(lines) and lines[i + k].strip() == "ld %s,(ix%+d)" % ("lhed"[k], o + k):
                k += 1
            if k == n or (k == 2 and n == 4) or (k == 1 and n == 1):
                for j in range(i, i + k):
                    carry.extend(marks[j])
                i += k
        return out + carry + pend

    @staticmethod
    def weight(line):
        """About how many bytes an instruction is (it only decides what is worth sharing)."""
        l = line.strip()
        op, _, a = l.partition(" ")
        if l.endswith(":") or not l or l.startswith(";"):
            return 0
        if op in ("call", "jp"):
            return 4                        # (with the byte of its relocation)
        if op in ("jr", "djnz"):
            return 2
        if op in ("push", "pop"):
            return 2 if a in ("ix", "iy") else 1
        if op in ("ret", "ex", "rla", "rra", "cpl", "ccf", "scf", "exx", "nop", "rlca", "rrca"):
            return 1
        ix = "(ix" in a
        if op == "ld":
            d, _, src = a.partition(",")
            if ix:
                return 4 if src[:1].isdigit() or src[:1] == "-" else 3
            if d in ("hl", "de", "bc"):
                if src.startswith("("):
                    return 4 if d == "hl" else 5        # an address: its relocation too, usually
                return 3 if not src[:1].isdigit() and src[:1] != "-" and src not in ("hl", "de", "bc") else 3
            if d.startswith("(") and d not in ("(hl)", "(de)", "(bc)"):
                return 4 if src in ("hl", "a") else 5
            if src.startswith("(") and src not in ("(hl)", "(de)", "(bc)"):
                return 4
            if len(src) == 1 or src in ("(hl)", "(de)", "(bc)"):
                return 1
            return 2
        if op in ("inc", "dec"):
            return 3 if ix else 1
        if op in ("add", "adc", "sbc", "sub", "and", "or", "xor", "cp"):
            if ix:
                return 3
            if a.startswith("hl,"):
                return 1 if op == "add" else 2
            last = a.rpartition(",")[2]
            return 1 if len(last) == 1 or last == "(hl)" else 2
        if op in ("bit", "set", "res", "rl", "rr", "sla", "sra", "srl", "rlc", "rrc"):
            return 4 if ix else 2
        return 2

    # calls that a shared piece of code may hold anywhere: these routines take nothing from the stack
    FREE = {"__lload", "__lstore", "__lneg", "__lnot", "__neg", "__not"}
    FIXED = re.compile(r"(pop|ret|jr|jp|djnz|rst|dw|db|ds|ex \(sp\)|ld sp|inc sp|dec sp|add hl,sp|add ix,sp|add iy,sp|push bc)\b")
    USES_BC = re.compile(r"\w+ (.*,)?\(?(bc|b|c)\)?(,.*)?$")

    def outline(self, code, small):
        """Lines that stand in many places, one after the other and the same, become a routine of
        their own that those places call: the long of a variable fetched (12 bytes, a call is 3), a
        field of this fetched, an argument pushed, and whatever else a program repeats. A call costs
        27 clock cycles, so where time is spent - inside loops - nothing is touched, unless small
        says size is all that counts. What can go into such a routine: no jumps, no labels, nothing
        that reaches into the stack. It may push (the way back waits in BC meanwhile, so nothing in
        it may use BC), and it may end in a call, which becomes a jump: the stack is then as the
        function called expects it. Done twice: the second time a call of such a routine is a line
        like any other, and routines are made of routines."""
        kinds = {}                          # a routine made here: "plain", "plain bc" (it uses BC), "tail", "push"
        for _ in range(2):
            code = self.outline_once(code, small, kinds)
        return code

    def outline_once(self, code, small, kinds):
        least = 6 if small else 8           # bytes: below that a call saves too little for what it costs
        units, cur = [], None               # [marker, lines]; what comes before the first one stays in head
        head = []
        for l in code:
            if l in (";;unit", ";;each"):
                cur = [l, []]
                units.append(cur)
            elif cur is None:
                head.append(l)
            else:
                cur[1].append(l)
        total = sum(self.weight(l) for u in units for l in u[1])
        parts = total // 14000 + 1          # every part that uses a routine gets a copy of it
        checks = set("_" + x for x in self.checks.values())
        found = {}                          # the lines -> [(unit, first, behind, bytes, it pushes), ...]
        for ui, (_, lines) in enumerate(units):
            if lines and (lines[0][:3] == "__o" or "        ;;speed" in lines[:2]):
                continue                    # (a routine made the time before; a function that is to be quick)
            at = {l[:-1]: i for i, l in enumerate(lines) if l.endswith(":") and l[:1] != " "}
            loop = [False] * len(lines)
            if not small or "        ;;loops" in lines[:2]:
                for i, l in enumerate(lines):
                    m = re.match(r"\s+(?:jr|jp) (?:\w+,)?(LL\d+)$", l)
                    if m and at.get(m.group(1), i) < i:
                        loop[at[m.group(1)]:i + 1] = [True] * (i + 1 - at[m.group(1)])
            text = [l.strip() for l in lines]
            sizes = [self.weight(l) for l in lines]
            aims = {}                       # a label of the function -> how many jumps go there
            for t in text:
                m = re.match(r"(?:jr|jp) (?:\w+,)?(LL\d+)$", t)
                if m:
                    aims[m.group(1)] = aims.get(m.group(1), 0) + 1
            for i in range(len(lines)):
                n, size = 0, 0
                pushes = bc = False         # it pushes (then BC holds the way back meanwhile); it uses BC
                ahead, jumps, seq = None, 0, []     # jumps forward to one label, where the piece then ends
                while i + n < len(lines) and n < 14:
                    t = text[i + n]
                    m = re.match(r"jr (\w+,)?(LL\d+)$", t)
                    if m and not loop[i + n] and not pushes and ahead in (None, m.group(2)) and at.get(m.group(2), 0) > i + n:
                        ahead, jumps = m.group(2), jumps + 1        # (in the routine: a return)
                        seq.append("ret " + m.group(1)[:-1] if m.group(1) else "ret")
                        size += 1
                        n += 1
                        continue
                    if ahead:
                        if t == ahead + ":":            # all the jumps to it are in the piece: it is whole
                            if aims[ahead] == jumps and size >= least:
                                found.setdefault(tuple(seq), []).append((ui, i, i + n + 1, size, False, bc))
                            break
                        if lines[i + n][:1] != " " or t.startswith(("push ", "call ")):
                            break
                    if lines[i + n][:1] != " " or t[:1] == ";" or loop[i + n] or self.FIXED.match(t):
                        break
                    seq.append(t)
                    last = False
                    if t.startswith("call "):
                        name = t[5:].rpartition(",")[2]
                        kind = kinds.get(name)
                        if name in ("__enter", "__enter0") or kind == "push":   # (they take their way back off the stack)
                            break
                        last = kind == "tail" if kind else name not in checks and name not in self.FREE
                        if last and "," in t:
                            break
                        if not last and name != "__lload" and name not in checks and kind != "plain":
                            bc = True               # (the routine may use BC)
                    elif t.startswith("push "):
                        pushes = True
                    elif self.USES_BC.match(t):
                        bc = True
                    if pushes and bc:
                        break
                    size += sizes[i + n]
                    n += 1
                    if size >= least and not ahead:
                        found.setdefault(tuple(seq), []).append((ui, i, i + n, size, pushes, bc))
                    if last:
                        break

        def tail_of(seq):
            if not seq[-1].startswith("call ") or "," in seq[-1]:
                return False
            name = seq[-1][5:]
            return kinds[name] == "tail" if name in kinds else name not in self.FREE

        def gain(seq, places, n):           # bytes saved by n calls of a routine made of seq
            size, pushes = places[0][3], places[0][4]
            return n * (size - 4) - min(parts, n) * (size + (0 if tail_of(seq) else 1) + (2 if pushes else 0))
        taken, made = set(), []
        often = [kv for kv in found.items() if len(kv[1]) > 1 and gain(kv[0], kv[1], len(kv[1])) >= 4]
        # the longest first: where a long piece is taken, a short one inside it would have saved less
        for seq, places in sorted(often, key=lambda kv: (-kv[1][0][3], -len(kv[1]), kv[0])):
            free = []
            for ui, a, b, _, _, _ in places:
                if not any((ui, k) in taken for k in range(a, b)) and not (free and free[-1][0] == ui and free[-1][2] > a):
                    free.append((ui, a, b))
            if len(free) < 2 or gain(seq, places, len(free)) < 4:
                continue
            name = "__o%d" % len(kinds)
            kinds[name] = "tail" if tail_of(seq) else "push" if places[0][4] else "plain bc" if places[0][5] else "plain"
            made.append((name, seq, tail_of(seq), places[0][4]))
            for ui, a, b in free:
                taken.update((ui, k) for k in range(a, b))
                units[ui][1][a] = "        call " + name
                for k in range(a + 1, b):
                    units[ui][1][k] = None
        if not made:
            return code
        out = list(head)
        for marker, lines in units:
            out.append(marker)
            out += [l for l in lines if l is not None]
        for name, seq, tail, pushes in made:
            out += [";;each", name + ":"] + (["        pop bc"] if pushes else [])
            out += ["        " + l for l in (seq[:-1] if tail else seq)] + (["        push bc"] if pushes else [])
            out.append("        jp " + seq[-1][5:] if tail else "        ret")
        return out

    def hoist(self, code):
        """#pragma first: the named functions before all others. The linker fills the parts in the
        order of the source, so these share part 0 with the library and with each other, and calls
        among them are near calls (a call into another part goes through the kernel: ~0.2 ms)."""
        def wanted(label):
            name = self.fnames.get(label, label.lstrip("_"))
            return any(name == x or (x.endswith("*") and name.startswith(x[:-1])) for x in self.first)
        head, units = [], []
        for l in code:
            if l in (";;unit", ";;each"):
                units.append([l])
            elif units:
                units[-1].append(l)
            else:
                head.append(l)
        def label(u):
            for l in u[1:]:
                m = re.match(r"^([A-Za-z_]\w*):", l)
                if m:
                    return m.group(1)
            return ""
        front = [u for u in units if u[0] == ";;unit" and wanted(label(u))]
        rest = [u for u in units if not (u[0] == ";;unit" and wanted(label(u)))]
        return head + [l for u in front + rest for l in u]

    @staticmethod
    def merge(code, data):
        """Functions that came out the same to the last byte are one function. Templates make such:
        a list of this and a list of that are the same code when this and that are both pointers,
        and so are their callers once the two have one name. -> the code and the data without the
        copies, every mention of a copy turned into the one that stays."""
        head, units, cur = [], [], None
        for l in code:
            if l in (";;unit", ";;each"):
                cur = [l, None, []]
                units.append(cur)
            elif cur is None:
                head.append(l)
            else:
                if cur[1] is None:
                    m = re.match(r"(_\w+):$", l)
                    cur[1] = m.group(1) if m else ""
                cur[2].append(l)
        word, label = re.compile(r"[A-Za-z_]\w*"), re.compile(r"([A-Za-z_]\w*):")
        same = {}                           # a copy -> the function it is a copy of

        def text(u):                        # the unit with its own labels numbered and the copies renamed
            own = {u[1]: "@"}
            for l in u[2]:
                m = label.match(l)
                if m and m.group(1) not in own:
                    own[m.group(1)] = "@%d" % len(own)
            return u[0] + "\n" + "\n".join(word.sub(lambda m: own.get(m.group(0)) or same.get(m.group(0), m.group(0)), l)
                                           for l in u[2][1:])
        while True:
            seen, found = {}, False
            for u in units:
                if not u[1] or u[1] == "_main" or u[1] in same:
                    continue
                key = text(u)
                if key in seen:
                    same[u[1]], found = seen[key], True
                else:
                    seen[key] = u[1]
            if not found:
                break
        if not same:
            return code, data
        for name in same:                   # (a copy of a copy)
            while same[name] in same:
                same[name] = same[same[name]]
        rename = lambda l: word.sub(lambda m: same.get(m.group(0), m.group(0)), l)
        out = list(head)
        for u in units:
            if u[1] not in same:
                out.append(u[0])
                out += [rename(l) for l in u[2]]
        return out, [rename(l) for l in data]

    def assembler(self):
        # the ;; lines tell tools/mklx.py what it may move if the program needs several parts
        code, data = self.merge(self.reload(self.peephole(self.settle(self.code))), self.data)
        if self.share:
            code = self.outline(code, self.share > 1)
        if self.first:
            code = self.hoist(code)
        lines = ['        include "crt0.asm"', ""] + code + [";;data"] + data + list(self.strs.values()) + \
                [";;libs", '        include "libx.asm"', '        include "libc.asm"', ";;bss"] + self.bss + [""]
        return "\n".join(lines)


def compile_file(path, incdirs, share=1, lines=True, info=None):
    """share: 0 leaves every function as it was compiled, 1 makes routines of what is repeated
    outside loops, 2 of what is repeated anywhere (the smallest program, and a slower one).
    lines: line marks for the map (see marks_to_labels). info: a dict that gets what the map needs."""
    src = Source(path, list(incdirs) + [os.path.join(ROOT, "sdk", "include")])
    c = Compiler(src)
    c.share = share
    if not lines:
        c.mark = lambda: None
    c.frames = lines
    c.program()
    if info is not None:
        info["files"], info["fnames"], info["fvars"] = c.files, c.fnames, c.fvars
        info["part"] = src.part
        info["last"] = c.ends
        info["globals"] = [(v.name, v.label, v.type) for v in c.globals.values() if v.kind == "global" and v.label]
    return c.assembler()


def marks_to_labels(asm):
    """The line marks ";@L file line" of the assembler become labels __L1, __L2 ... -> the new text,
    and a list: label number -> (file, line)."""
    out, lines = [], [None]
    for l in asm.split("\n"):
        if l.startswith(";@L "):
            f, n = l.split()[1:3]
            lines.append((int(f), int(n)))
            out.append("__L%d:" % (len(lines) - 1))
        else:
            out.append(l)
    return "\n".join(out), lines


LIBLABEL = re.compile(r"^(_[A-Za-z_]\w*):?(?:\s|$)")


def write_map(path, info, symbols, lines, base, asm, sizes):
    """PROG.map, beside the program: for every part its functions and the lines of the source
    where code starts, by offset into the part (what __trace in libc.asm writes). Text:
        LXMAP 1
        F name              the source files, numbered from 0 in this order, by their names
                            from the program's directory (--map-base); S name: a file from
                            elsewhere, the SDK's headers or the runtime of C# (no path)
        P part              then for that part, by offset:
        f offset name       a function (or a routine of the library) starts
        l offset file line  the code of that line starts
        e offset            the end of the part
        R offset            (a program in parts) where the records of its parts are, from the
                            start of its private memory (IY): 4 bytes each, RST #20, 0, the
                            high byte of the address the part was loaded at, its bank - for a
                            debugger, which needs the bank of a part to reach its code
    and for a debugger (cdb), the variables:
        g part:offset name type     a global variable in the code of a part (a program in one part)
        g D:offset name type        one in private memory, from IY (a program in parts)
        s name size                 a struct or class, then its fields (those of its base first):
        m offset name type
        v ixoffset line name type   after the f line of its function: an argument (IX+4 and up) or a
                                    variable (below IX), declared at that line
    A type is written as C++ writes it: int, unsigned int, char*, int[10], Point, Point*, int&.
    Offsets are 4 hexadecimal digits. tools/where.py and where on the CPC read it."""
    names = {}                              # NAME -> name, for the labels RASM wrote in capitals
    texts = [asm] + [open(os.path.join(ROOT, "sdk", "lib", f), encoding="latin1").read()
                     for f in ("crt0.asm", "libc.asm", "libx.asm")]
    for t in texts:
        for l in t.split("\n"):
            m = LIBLABEL.match(l)
            if m:
                names.setdefault(m.group(1).upper(), m.group(1))
    pretty = {k.upper(): v for k, v in info["fnames"].items()}
    out = ["LXMAP 1"]
    for f in info["files"]:                 # (S: not a file of the program, which are those in its directory)
        r = os.path.relpath(os.path.abspath(f), base)
        out.append("S " + os.path.basename(f) if r.startswith("..") else "F " + r)
    if "__PREC" in symbols[0] and "__DATA" in symbols[0]:       # (one part can have such memory, too)
        out.append("R %04X" % (symbols[0]["__PREC"] - symbols[0]["__DATA"]))
    structs = {}                            # the structs the variables need, by name

    def tname(t):
        u = t
        while u.kind in ("ptr", "ref", "arr"):
            u = u.to
        if u.kind == "struct" and u.st.complete and u.st.name not in structs:
            structs[u.st.name] = u.st
            st = u.st
            while st:
                for ft, _ in st.fields.values():
                    tname(ft)
                st = st.base
        return repr(t)
    data = symbols[0].get("__DATA") if len(symbols) > 1 or "__PREC" in symbols[0] else None
    for name, label, t in sorted(info.get("globals", []), key=lambda g: g[0]):
        at = symbols[0].get(label.upper())
        if at is None or (name in ("errno",)):
            continue
        if data is not None and at >= data:
            out.append("g D:%04X %s %s" % (at - data, name, tname(t)))
        elif at < 0x4000:
            out.append("g 0:%04X %s %s" % (at, name, tname(t)))
    fvars = {k.upper(): v for k, v in info.get("fvars", {}).items()}
    vlines = {k: ["v %+d %d %s %s" % (off, line, name, tname(t)) for name, t, off, line in vs]
              for k, vs in fvars.items()}
    for sname in list(structs):
        st, chain = structs[sname], []
        while st:
            chain.insert(0, st)
            st = st.base
        out.append("s %s %d" % (sname, structs[sname].size))
        for st in chain:
            for fname, (ft, foff) in sorted(st.fields.items(), key=lambda f: f[1][1]):
                out.append("m %d %s %s" % (foff, fname, tname(ft)))
    for k, syms in enumerate(symbols):
        out.append("P %d" % k)
        funcs, marks, flabels = {}, {}, {}  # offset -> name; offset -> (label number, file, line); -> label
        for name, off in syms.items():
            m = re.match(r"__L(\d+)$", name)
            if m:
                n = int(m.group(1))
                if n < len(lines) and (off not in marks or marks[off][0] < n):
                    marks[off] = (n,) + lines[n]        # (of marks at one place the last is the code's)
                continue
            if "." in name or off >= 0x4000:
                continue
            if name in pretty:
                funcs[off] = pretty[name]
                flabels[off] = name
            elif re.match(r"__O\d+$", name):
                funcs.setdefault(off, "(shared code)")
            elif name in names and not re.match(r"__(U\d+|UEND|T_|CEND|DIMG|INFO|DATA|DZERO|DEND|FSTK|PREC)", name):
                funcs.setdefault(off, names[name][1:] if re.match(r"_[A-Za-z]", names[name]) else names[name])
        for off in sorted(set(funcs) | set(marks)):
            if off in funcs:
                out.append("f %04X %s" % (off, funcs[off]))
                out += vlines.get(flabels.get(off), [])
            if off in marks:
                out.append("l %04X %d %d" % (off, marks[off][1], marks[off][2]))
        out.append("e %04X" % sizes[k])
    open(path, "w").write("\n".join(out) + "\n")


def relax(asm, incs, ends=()):
    """The compiler writes every jump inside a function as a short one (jr).
    Assemble, and turn those that RASM finds too far into jp, until none is left.
    A program of more than 64K cannot be assembled in one piece: its functions
    are taken a few thousand lines at a time, with the names of the others
    given some value (how far a jump reaches depends on its own function only)."""
    ansi = re.compile(r"\x1b\[[0-9;]*m")
    incs = list(incs) + [os.path.join(ROOT, "sdk", "lib"), os.path.join(ROOT, "sdk", "include")]
    lines = open(asm).read().split("\n")
    marks = [i for i, l in enumerate(lines) if l.startswith(";;")]
    units = [i for i in marks if lines[i].startswith((";;unit", ";;each"))]
    pieces = [(0, len(lines))]
    if units and len(lines) > 14000:
        end = min(i for i in marks if i > units[-1])
        pieces, start = [], units[0]
        for i in units[1:] + [end]:
            if i - start > 8000:
                pieces.append((start, i))
                start = i
        if start < end:
            pieces.append((start, end))
    label = re.compile(r"^(_[A-Za-z0-9_]*):")
    for first, last in pieces:
        whole = (first, last) == (0, len(lines))
        for _ in range(60):
            if whole:
                text, at = lines, lambda n: n - 1
            else:                           # the lines before the functions, these functions, the lines behind them
                others = [m.group(1) for i, l in enumerate(lines[units[0]:end], units[0])
                          if not first <= i < last for m in [label.match(l)] if m]
                head = lines[:units[0]] + ["%s equ 0" % x for x in others]
                text = head + lines[first:last] + lines[end:]
                at = lambda n, h=len(head): first + n - 1 - h
            with tempfile.TemporaryDirectory() as tmp:
                src = os.path.join(tmp, os.path.basename(asm))
                open(src, "w").write("\n".join(list(text) + ["%s equ 0" % e[0] for e in ends]))
                r = subprocess.run(["rasm", src, "-DLX_ORG=0", "-o", os.path.join(tmp, "x")]
                                   + ["-I" + d + os.sep for d in [os.path.dirname(os.path.abspath(asm))] + incs],
                                   stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            found = re.findall(r"\[([^\]:]+):(\d+)\] relative offset -?\d+ too far", ansi.sub("", r.stdout))
            far = [at(int(n)) for f, n in found if os.path.basename(f) == os.path.basename(asm)]
            if not far:
                break
            for n in far:
                lines[n] = lines[n].replace("jr ", "jp ", 1)
    open(asm, "w").write("\n".join(lines))


def main():
    ap = argparse.ArgumentParser(description="compile a C++ program for LinCPC")
    ap.add_argument("source")
    ap.add_argument("-o", "--output")
    ap.add_argument("--pages", type=int, default=4, help="private memory in 256 byte pages (stack and malloc)")
    ap.add_argument("-I", dest="incs", action="append", default=[])
    ap.add_argument("--small", action="store_true",
                    help="the smallest program: repeated code is shared inside loops too (slower)")
    ap.add_argument("--fast", action="store_true", help="no repeated code is shared (larger, somewhat faster)")
    ap.add_argument("-S", action="store_true",
                    help="keep the assembler as <output>.s (a program in parts: also what the linker "
                         "made of it, <output>.part0 ...)")
    ap.add_argument("--split", type=int, default=0,
                    help="make a program in several parts: a new one every N bytes of functions")
    ap.add_argument("--far-stack", type=int, default=64, help="how deep calls between parts nest")
    ap.add_argument("--keep", action="store_true",
                    help="the kernel may start the program again from its code in memory (tools/mklx.py)")
    ap.add_argument("--lib-define", action="append", default=[], metavar="NAME",
                    help="a name the library asks for with ifdef (LX_CMP1: the short memcmp)")
    ap.add_argument("--file-max", type=int, default=0,
                    help="bytes a file holds: what is more goes to a second file (for testing)")
    ap.add_argument("--no-map", action="store_true", help="no line marks, and no PROG.map beside the program")
    ap.add_argument("--map-base", help="the directory the map names the source files from (that of the source)")
    args = ap.parse_args()
    out = args.output or os.path.splitext(args.source)[0]
    minfo = {}
    try:
        text = compile_file(args.source, args.incs, 2 if args.small else 0 if args.fast else 1,
                            not args.no_map, minfo)
    except CError as e:
        sys.exit("lcc: %s" % e)
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    import mklx
    if args.file_max:
        mklx.FILE_MAX = args.file_max
    mklx.STARTS = minfo.get("part", [])
    mklx.LASTS = minfo.get("last", [])
    mklx.LIBDEFS = {name: 1 for name in args.lib_define}
    with tempfile.TemporaryDirectory() as tmp:
        asm = (out + ".s") if args.S else os.path.join(tmp, "prog.s")
        open(asm, "w").write(text)
        relax(asm, args.incs, mklx.LASTS)
        text, lines = marks_to_labels(open(asm).read())
        open(asm, "w").write(text)
        data, info = mklx.build(asm, args.pages, args.incs, args.split, args.far_stack,
                                out if args.S else None, keep=args.keep)
    mklx.write(out, data, info)
    if not args.no_map:
        write_map(out + ".map", minfo, info["symbols"], lines,
                  args.map_base or os.path.dirname(os.path.abspath(args.source)), text, info["parts"])
    elif os.path.exists(out + ".map"):
        os.remove(out + ".map")
    print(mklx.describe(out, data, info, args.pages))


if __name__ == "__main__":
    main()
