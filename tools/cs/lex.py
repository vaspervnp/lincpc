"""lcs, the C# compiler for LinCPC: from source text to tokens.

A token is (kind, value, line). The kinds:

    id       a name                       kw      a C# keyword
    int      (value, "" or "u")           real    a number with a fraction (not compiled yet)
    char     the character's code         str     the text
    interp   an interpolated string: a list of ("text", str) and
             ("hole", tokens, alignment or None, format or None)
    op       an operator or punctuation   eof
"""
import re


class CsError(Exception):
    def __init__(self, msg, line=0, path=None):
        Exception.__init__(self, msg)
        self.msg, self.line, self.path = msg, line, path


KEYWORDS = set("""abstract as base bool break byte case catch char checked class const continue decimal default
delegate do double else enum event explicit extern false finally fixed float for foreach goto if implicit in int
interface internal is lock long namespace new null object operator out override params private protected public
readonly ref return sbyte sealed short sizeof stackalloc static string struct switch this throw true try typeof
uint ulong unchecked unsafe ushort using virtual void volatile while""".split())

OPS = ["<<=", ">>=", "??=", "...", "=>", "==", "!=", "<=", ">=", "&&", "||", "++", "--", "+=", "-=", "*=", "/=",
       "%=", "&=", "|=", "^=", "<<", ">>", "??", "?.", "::", "->",
       "+", "-", "*", "/", "%", "&", "|", "^", "~", "!", "<", ">", "=", "?", ":", ";", ",", ".", "(", ")",
       "[", "]", "{", "}"]

ESCAPES = {"n": 10, "t": 9, "r": 13, "0": 0, "\\": 92, "'": 39, '"': 34, "a": 7, "b": 8, "f": 12, "v": 11, "e": 27}

NUMBER = re.compile(r"0[xX][0-9a-fA-F_]+|0[bB][01_]+|\d[\d_]*")
REAL = re.compile(r"(\d[\d_]*)?\.\d[\d_]*([eE][+-]?\d+)?[fFdDmM]?|\d[\d_]*([eE][+-]?\d+[fFdDmM]?|[fFdDmM])")
NAME = re.compile(r"@?[A-Za-z_][A-Za-z_0-9]*")
DIRECTIVE = re.compile(r"#[ \t]*(\w+)[ \t]*([^\n]*)")


# The symbols that #if sees in every file. LINCPC is always there, so a source that is also built
# with .NET can tell where it is; a project adds its DefineConstants and lcs its -D (tools/lcs.py).
DEFINES = {"LINCPC"}


RAWHOLES = re.compile(r'(\$+)"""')


class Lexer:
    def __init__(self, text, path, line=1, defines=None):
        self.s, self.path, self.i, self.line = text, path, 0, line
        self.toks = []
        self.defs = set(DEFINES if defines is None else defines)       # #define and #undef change them, for this file
        self.conds = []                 # the #if s that are open: the line each began on

    def err(self, msg):
        raise CsError(msg, self.line, self.path)

    def char_code(self, c):
        if ord(c) > 255:
            self.err("the character %r is not one the CPC has" % c)
        return ord(c)

    def escape(self):
        """The character after a backslash: its code."""
        s = self.s
        c = s[self.i]
        self.i += 1
        if c in ESCAPES:
            return ESCAPES[c]
        if c in "xu":
            m = re.compile(r"[0-9a-fA-F]{1,4}" if c == "x" else r"[0-9a-fA-F]{4}").match(s, self.i)
            if not m:
                self.err("bad \\%s escape" % c)
            self.i = m.end()
            v = int(m.group(0), 16)
            if v > 255:
                self.err("\\%s%s: a character of the CPC has 8 bits" % (c, m.group(0)))
            return v
        self.err("unknown escape \\%s" % c)

    def quoted(self, verbatim):
        """The text of a string literal; self.i is behind its opening quote."""
        s, out = self.s, []
        while True:
            if self.i >= len(s):
                self.err("the string does not end")
            c = s[self.i]
            self.i += 1
            if c == '"':
                if verbatim and s[self.i:self.i + 1] == '"':
                    self.i += 1
                    out.append('"')
                    continue
                return "".join(out)
            if c == "\n":
                if not verbatim:
                    self.err("the string does not end on its line")
                self.line += 1
            if c == "\\" and not verbatim:
                out.append(chr(self.escape()))
            else:
                out.append(chr(self.char_code(c)))

    def interpolated(self, verbatim):
        """$"text {hole,align:format} text": the parts. self.i is behind the opening quote."""
        s, parts, text = self.s, [], []
        while True:
            if self.i >= len(s):
                self.err("the string does not end")
            c = s[self.i]
            self.i += 1
            if c == '"':
                if verbatim and s[self.i:self.i + 1] == '"':
                    self.i += 1
                    text.append('"')
                    continue
                break
            if c in "{}" and s[self.i:self.i + 1] == c:         # {{ and }}: the brace itself
                self.i += 1
                text.append(c)
            elif c == "{":
                if text:
                    parts.append(("text", "".join(text)))
                    text = []
                parts.append(self.hole())
            elif c == "}":
                self.err("a single } in an interpolated string: write }}")
            elif c == "\\" and not verbatim:
                text.append(chr(self.escape()))
            else:
                if c == "\n":
                    self.line += 1
                text.append(chr(self.char_code(c)))
        if text:
            parts.append(("text", "".join(text)))
        return parts

    def raw(self, braces):
        """A string between three quotes or more, taken as it stands, on one line or on several; self.i is at the first
        quote. What stands in front of the closing quotes of several lines is taken off every line. braces:
        how many { begin a hole (the $ in front), 0 for a string without any. -> the text, or the parts."""
        s = self.s
        n = 0
        while s[self.i:self.i + 1] == '"':
            n += 1
            self.i += 1
        m = re.compile(r'(?<!")"{%d}(?!")' % n).search(s, self.i)
        if not m:
            self.err("the string does not end: it closes with %d quotes" % n)
        body, line = s[self.i:m.start()], self.line
        self.i = m.end()
        self.line += body.count("\n")
        if "\n" in body:
            lines = body.replace("\r", "").split("\n")
            indent = lines[-1]
            if lines[0].strip() or indent.strip():
                self.err("a string of several lines begins on the line after its quotes, and they close on a line of their own")
            for k, l in enumerate(lines[1:-1]):
                if l.strip() and not l.startswith(indent):
                    self.line = line + 1 + k
                    self.err("a line of this string begins further to the left than its closing quotes")
            body = "\n".join(l[len(indent):] for l in lines[1:-1])
            line += 1
        if not braces:
            for c in body:
                self.char_code(c)
            return body
        sub, parts, text = Lexer(body, self.path, line), [], []
        while sub.i < len(body):
            c = body[sub.i]
            if body.startswith("{" * braces, sub.i):
                sub.i += braces
                if text:
                    parts.append(("text", "".join(text)))
                    text = []
                parts.append(sub.hole())
                sub.i += braces - 1
                continue
            sub.i += 1
            sub.line += c == "\n"
            text.append(chr(sub.char_code(c)))
        if text:
            parts.append(("text", "".join(text)))
        return parts

    def hole(self):
        """{expression[,alignment][:format]}; self.i is behind the {."""
        s, start, depth, line = self.s, self.i, 0, self.line
        comma = colon = None
        while True:
            if self.i >= len(s):
                self.err("the { of the interpolated string is not closed")
            c = s[self.i]
            if c == '"':                # a string inside the hole
                verbatim = self.i > start and s[self.i - 1] == "@"
                self.i += 1
                self.quoted(verbatim)
                continue
            if c == "'":
                self.i += 1
                if s[self.i] == "\\":
                    self.i += 1
                    self.escape()
                else:
                    self.i += 1
                self.i += 1
                continue
            if c in "([{":
                depth += 1
            elif c in ")]":
                depth -= 1
            elif c == "}":
                if depth == 0:
                    break
                depth -= 1
            elif depth == 0 and c == "," and comma is None and colon is None:
                comma = self.i
            elif depth == 0 and c == ":" and colon is None and s[self.i + 1:self.i + 2] != ":":
                colon = self.i
            self.i += 1
        end = self.i
        self.i += 1
        expr_end = comma if comma is not None else colon if colon is not None else end
        align = s[comma + 1:colon if colon is not None else end].strip() if comma is not None else None
        fmt = s[colon + 1:end] if colon is not None else None
        toks = Lexer(s[start:expr_end], self.path, line).run()
        if len(toks) == 1:
            self.err("an empty { } in an interpolated string")
        return ("hole", toks, align, fmt)

    def run(self):
        s, n = self.s, len(self.s)
        add = lambda kind, value: self.toks.append((kind, value, self.line))
        while True:
            while self.i < n and s[self.i] in " \t\r\n\f﻿":
                if s[self.i] == "\n":
                    self.line += 1
                self.i += 1
            if self.i >= n:
                break
            c = s[self.i]
            two = s[self.i:self.i + 2]
            if two == "//":
                while self.i < n and s[self.i] != "\n":
                    self.i += 1
                continue
            if two == "/*":
                end = s.find("*/", self.i + 2)
                if end < 0:
                    self.err("the comment does not end")
                self.line += s.count("\n", self.i, end)
                self.i = end + 2
                continue
            if c == "#":                # #if and its kin; #region, #nullable ...: nothing to compile
                word = DIRECTIVE.match(s, self.i)
                while self.i < n and s[self.i] != "\n":
                    self.i += 1
                if word and word.group(1) in ("if", "elif", "else", "endif", "define", "undef"):
                    self.directive(word.group(1), word.group(2).split("//")[0].strip())
                continue
            if s.startswith('"""', self.i):
                add("str", self.raw(0))
                continue
            m = RAWHOLES.match(s, self.i) if c == "$" else None
            if m:
                self.i = m.end(1)
                add("interp", self.raw(len(m.group(1))))
                continue
            if c == '"':
                self.i += 1
                add("str", self.quoted(False))
                continue
            if two == '@"':
                self.i += 2
                add("str", self.quoted(True))
                continue
            if two == '$"':
                self.i += 2
                add("interp", self.interpolated(False))
                continue
            if s[self.i:self.i + 3] in ('$@"', '@$"'):
                self.i += 3
                add("interp", self.interpolated(True))
                continue
            if c == "'":
                self.i += 1
                if self.i < n and s[self.i] == "\\":
                    self.i += 1
                    v = self.escape()
                else:
                    v = self.char_code(s[self.i])
                    self.i += 1
                if s[self.i:self.i + 1] != "'":
                    self.err("a character constant holds one character")
                self.i += 1
                add("char", v)
                continue
            m = REAL.match(s, self.i) if (c.isdigit() or c == ".") else None
            if m and (c != "." or m.group(0) != "."):
                self.i = m.end()
                add("real", m.group(0))
                continue
            m = NUMBER.match(s, self.i) if c.isdigit() else None
            if m:
                self.i = m.end()
                text = m.group(0).replace("_", "")
                v = int(text[2:], 16) if text[:2] in ("0x", "0X") else int(text[2:], 2) if text[:2] in ("0b", "0B") \
                    else int(text)
                suffix = re.compile(r"[uUlL]{0,2}").match(s, self.i).group(0)
                self.i += len(suffix)
                add("int", (v, suffix.lower()))
                continue
            m = NAME.match(s, self.i)
            if m:
                self.i = m.end()
                word = m.group(0)
                if word[0] == "@":
                    add("id", word[1:])
                else:
                    add("kw" if word in KEYWORDS else "id", word)
                continue
            for op in OPS:
                if s.startswith(op, self.i):
                    self.i += len(op)
                    add("op", op)
                    break
            else:
                self.err("unexpected character %r" % c)
        if self.conds:
            self.line = self.conds[-1]
            self.err("this #if has no #endif")
        add("eof", None)
        return self.toks

    # ---- #if SYMBOL ... #elif ... #else ... #endif ----
    def directive(self, word, rest):
        if word in ("define", "undef"):
            if not re.fullmatch(r"[A-Za-z_]\w*", rest) or rest in ("true", "false"):
                self.err("#%s wants a name" % word)
            (self.defs.add if word == "define" else self.defs.discard)(rest)
        elif word == "if":
            self.conds.append(self.line)
            if not self.cond(rest):
                self.skip(False)
        elif not self.conds:
            self.err("#%s without an #if" % word)
        elif word == "endif":
            self.conds.pop()
        else:                           # #elif, #else behind a part that was compiled: the rest is left out
            self.skip(True)

    def skip(self, to_end):
        """Leave lines out, up to the #elif that holds, the #else or the #endif of the #if that is open
        (to_end: up to its #endif). What is left out is not looked at, except for the #if s inside it."""
        s, depth = self.s, 0
        while True:
            nl = s.find("\n", self.i)
            if nl < 0:
                self.line = self.conds[-1]
                self.err("this #if has no #endif")
            self.i = nl + 1
            self.line += 1
            m = re.compile(r"[ \t]*#[ \t]*(\w+)[ \t]*([^\n]*)").match(s, self.i)
            if not m:
                continue
            word, rest = m.group(1), m.group(2).split("//")[0].strip()
            if word == "if":
                depth += 1
            elif word == "endif":
                if depth == 0:
                    self.conds.pop()
                    self.i = m.end()
                    return
                depth -= 1
            elif depth == 0 and not to_end and (word == "else" or (word == "elif" and self.cond(rest))):
                self.i = m.end()
                return

    def cond(self, text):
        """The condition of an #if: names (is it defined?), true, false, ! && || == != and brackets."""
        toks = re.findall(r"\w+|&&|\|\||==|!=|\S", text)
        at = [0]

        def peek():
            return toks[at[0]] if at[0] < len(toks) else None

        def take():
            at[0] += 1
            return toks[at[0] - 1]

        def one():
            t = peek()
            if t is None:
                self.err("#if wants a condition: a name that is defined or not, with ! && || and brackets")
            take()
            if t == "!":
                return not one()
            if t == "(":
                v = either()
                if peek() != ")":
                    self.err("#if: a ) is missing")
                take()
                return v
            if t in ("true", "false"):
                return t == "true"
            if not re.fullmatch(r"[A-Za-z_]\w*", t):
                self.err("#if: %s is not understood here" % t)
            return t in self.defs

        def same():
            v = one()
            while peek() in ("==", "!="):
                op, w = take(), one()
                v = (v == w) if op == "==" else (v != w)
            return v

        def both():
            v = same()
            while peek() == "&&":
                take()
                w = same()
                v = v and w
            return v

        def either():
            v = both()
            while peek() == "||":
                take()
                w = both()
                v = v or w
            return v

        v = either()
        if peek() is not None:
            self.err("#if: %s is not understood here" % peek())
        return v


def tokens(text, path, defines=None):
    return Lexer(text, path, defines=defines).run()
