#!/usr/bin/env python3
"""mkstory - text adventures for the Z-machine (plan item 250): a story written in a small language, made a story file.

    python3 tools/mkstory.py sdk/story/lost.story build/story/lost.z3

The file that comes out is played by `story` (sdk/story) and by any other interpreter of story files. The end of its name
says the version: .z3 (128K, 255 things), .z5 (256K), .z8 (512K).

The language has Python's form, since Python's own parser reads it, but its numbers are words of 16 bits:

    release = 1 ; serial = "270101"         what the header says
    score = 0                               a global; numbers, things, routines, strings
    buf = bytes(80) ; tab = words(20)       memory: buf[i] and tab[i] read and write it
    flags("light", "open")                  the names of flags (32 of them; 48 from version 5 on)
    thing(lamp, "brass lamp", hall, words="lamp brass", has="light", weight=3, desc="It is lit.")
                                            a thing: its name here, the one that is printed, what it is in (or 0),
                                            its words for the player, its flags, its properties (a number, a "text", a routine)
    def look(a, b): ...                     a routine: if, while, for i in range(n), return, break, continue, pass; a name
                                            that it gives a value to and that is no global is its own (15 at most)
    print("You see ", name(o), ".\\n")       texts, name(a thing), text(the address of one), chr(c); all else is a number
    W("north")                              the address of a word in the dictionary
    main()                                  is where it begins

and these: parent child sibling(thing), move(thing, to), remove(thing), has give lose(thing, flag), prop(thing, property),
setprop(thing, property, value), proplen(thing, property), propbyte propword(thing, property, which), random(n),
read(text, parse), getbyte(address), getword(address), save() restore() restart() quit(), call(routine, ...) for one that is in
a variable, showstatus(). In version 3 the first three globals are the status line's: where one is, and two numbers.
"""
import ast, collections, os, sys

A0 = "abcdefghijklmnopqrstuvwxyz"
A1 = A0.upper()
A2 = " \n0123456789.,!?_#'\"/\\-:()"
TWO = dict(je=1, jl=2, jg=3, dec_chk=4, inc_chk=5, jin=6, test=7, test_attr=10, set_attr=11, clear_attr=12, store=13, insert_obj=14, loadw=15, loadb=16,
           get_prop=17, get_prop_addr=18, get_next_prop=19, add=20, sub=21, mul=22, div=23, mod=24, call_2s=25, call_2n=26, throw=28)
TWO["or"], TWO["and"] = 8, 9
ONE = dict(jz=0, get_sibling=1, get_child=2, get_parent=3, get_prop_len=4, inc=5, dec=6, print_addr=7, call_1s=8, remove_obj=9, print_obj=10, ret=11, jump=12,
           print_paddr=13, load=14, call_1n=15)
NONE = dict(rtrue=0, rfalse=1, print=2, print_ret=3, nop=4, save=5, restore=6, restart=7, ret_popped=8, pop=9, catch=9, quit=10, new_line=11, show_status=12,
            verify=13, piracy=15)
LIST = dict(call_vs=0, storew=1, storeb=2, put_prop=3, read=4, print_char=5, print_num=6, random=7, push=8, pull=9, split_window=10, set_window=11, call_vs2=12,
            erase_window=13, erase_line=14, set_cursor=15, get_cursor=16, set_text_style=17, buffer_mode=18, output_stream=19, input_stream=20,
            sound_effect=21, read_char=22, scan_table=23, call_vn=25, call_vn2=26, tokenise=27, encode_text=28, copy_table=29, print_table=30,
            check_arg_count=31)
EXT = dict(log_shift=2, art_shift=3, set_font=4, save_undo=9, restore_undo=10, print_unicode=11, check_unicode=12)
LIST["not"], ONE["not"] = 24, 15


class Ref:                              # an address that is known when all is laid out
    def __init__(self, kind, name, add=0):
        self.kind, self.name, self.add = kind, name, add


class Var:                              # a variable: 0 the stack, 1-15 the routine's, 16-255 the globals
    def __init__(self, n):
        self.n = n


SP = Var(0)


class Routine:
    def __init__(self, story, name, nlocals=0, values=()):
        self.story, self.name, self.nlocals, self.values, self.items, self.labels = story, name, nlocals, values, [], 0

    def label(self):
        self.labels += 1
        return self.labels

    def at(self, label):
        self.items.append(("label", label))

    def op(self, name, *args, to=None, yes=None, no=None, text=None):
        """to: the variable its value goes to; yes, no: a label (or True, False: the routine returns that) to go to"""
        self.items.append(["op", name, args, to, yes, no, text, 2])

    def encode(self, sizes_only=False):
        s, v = self.story, self.story.version
        while True:                     # until no branch becomes shorter
            out, where, fix = bytearray([self.nlocals]), {}, []
            if v < 5:
                for k in range(self.nlocals):
                    out += s.value(self.values[k] if k < len(self.values) else 0).to_bytes(2, "big")
            for it in self.items:
                if it[0] == "label":
                    where[it[1]] = len(out)
                    continue
                _, name, args, to, yes, no, text, room = it
                out += self.code(name, args)
                if text is not None:
                    out += s.ztext(text)
                if name == "jump":
                    fix.append((len(out) - 2, it, args[0], "jump"))
                if to is not None:
                    out.append(to.n)
                if yes is not None or no is not None:
                    goal = yes if yes is not None else no
                    fix.append((len(out), it, goal, 128 if yes is not None else 0))
                    out += bytes(room)
            again = False
            for at, it, goal, how in fix:
                if how == "jump":
                    out[at:at + 2] = ((where[goal] - at) & 0xFFFF).to_bytes(2, "big")
                    continue
                room = it[7]
                d = int(goal) if isinstance(goal, bool) else where[goal] - (at + room) + 2
                if room == 2 and (isinstance(goal, bool) or 2 <= d - 1 < 62 and 2 <= d < 64):
                    it[7] = 1
                    again = True
                elif room == 1:
                    if not 0 <= d < 64:
                        raise ValueError("a branch that grew")
                    out[at] = how | 64 | d
                else:
                    if not -8192 <= d < 8192:
                        raise ValueError("%s: a branch that is too long" % self.name)
                    out[at:at + 2] = ((how << 8) | d & 0x3FFF).to_bytes(2, "big")
            if not again:
                return bytes(out)

    def code(self, name, args):
        v = self.story.version
        ops = []
        for a in args:
            if name == "jump":
                ops.append((0, 0))
            elif isinstance(a, Var):
                ops.append((2, a.n))
            elif isinstance(a, Ref) or not 0 <= a < 256:
                ops.append((0, self.story.value(a)))
            else:
                ops.append((1, a))
        body = b"".join(x.to_bytes(1 if k else 2, "big") for k, x in ops)
        types = lambda o: sum((o[k][0] if k < len(o) else 3) << (6 - 2 * k) for k in range(4))
        if name in EXT:
            return bytes([190, EXT[name], types(ops)]) + body
        if name == "not" and v >= 5:
            return bytes([224 + 24, types(ops)]) + body
        if name in NONE and not ops:
            return bytes([176 + NONE[name]])
        if name in ONE and len(ops) == 1:
            return bytes([128 | ops[0][0] << 4 | ONE[name]]) + body
        if name in TWO:
            if len(ops) == 2 and all(k for k, _ in ops):
                return bytes([(64 if ops[0][0] == 2 else 0) | (32 if ops[1][0] == 2 else 0) | TWO[name]]) + body
            return bytes([192 | TWO[name], types(ops)]) + body
        if name in ("call_vs2", "call_vn2"):
            return bytes([224 + LIST[name], types(ops[:4]), types(ops[4:])]) + body
        return bytes([224 + LIST[name], types(ops)]) + body


class Story:
    def __init__(self, version, release=1, serial="270101"):
        self.version, self.release, self.serial = version, release, serial
        self.globals, self.things, self.props, self.arrays, self.words = [], [], {}, collections.OrderedDict(), {}
        self.routines, self.strings, self.defaults, self.abbrev, self.place = [], collections.OrderedDict(), {}, [], {}
        self.names = {}                 # a thing's name: its number
        self.time = False
        self.separators = ".,\""

    # ---- texts
    def zchars(self, t, short=True):
        out, k = [], 0
        while k < len(t):
            if short:
                hit = next((n for n, w in self.sorted_abbrev if t.startswith(w, k)), None)
                if hit is not None:
                    out += [1 + hit // 32, hit % 32]
                    k += len(self.abbrev[hit])
                    continue
            c = t[k]
            k += 1
            if c == " ":
                out.append(0)
            elif c in A0:
                out.append(6 + A0.index(c))
            elif c in A1:
                out += [4, 6 + A1.index(c)]
            elif c in A2[1:]:
                out += [5, 6 + A2.index(c)]
            else:
                out += [5, 6, ord(c) >> 5, ord(c) & 31]
        return out

    @property
    def sorted_abbrev(self):
        if getattr(self, "_sa", None) is None or len(self._sa) != len(self.abbrev):
            self._sa = sorted(enumerate(self.abbrev), key=lambda x: -len(x[1]))
        return self._sa

    def ztext(self, t, short=True):
        z = self.zchars(t, short)
        z += [5] * (-len(z) % 3) or ([5] * 3 if not z else [])
        out = bytearray()
        for k in range(0, len(z), 3):
            w = z[k] << 10 | z[k + 1] << 5 | z[k + 2] | (0x8000 if k + 3 == len(z) else 0)
            out += w.to_bytes(2, "big")
        return bytes(out)

    def zword(self, w):
        n = 6 if self.version < 4 else 9
        z = (self.zchars(w.lower(), False) + [5] * n)[:n]
        out = bytearray()
        for k in range(0, n, 3):
            out += (z[k] << 10 | z[k + 1] << 5 | z[k + 2] | (0x8000 if k + 3 == n else 0)).to_bytes(2, "big")
        return bytes(out)

    def choose_abbrev(self, texts):
        """up to 96 words that come often, by what they save"""
        count = collections.Counter()
        for t in texts:
            ws = t.split(" ")
            for k, w in enumerate(ws):
                for x in (w, w + " ", " " + w + " "):
                    if len(x) > 2 and "\n" not in x:
                        count[x] += 1
        gain = sorted(((c * (len(self.zchars(w, False)) - 2) - len(w), w) for w, c in count.items() if c > 2), reverse=True)
        seen, out = set(), []
        for g, w in gain:
            if g > 4 and w.strip() not in seen and len(out) < 96:
                seen.add(w.strip())
                out.append(w)
        self.abbrev = out

    # ---- numbers
    def value(self, x):
        if isinstance(x, Ref):
            if x.kind == "thing":
                return self.names[x.name]
            return (self.place.get((x.kind, x.name), 0x4000) + x.add) & 0xFFFF
        return int(x) & 0xFFFF

    def word(self, w):
        z = self.zword(w)
        self.words.setdefault(z, w)
        return Ref("word", z)

    def string(self, t):
        self.strings.setdefault(t, None)
        return Ref("string", t)

    def array(self, name, data):
        self.arrays[name] = bytes(data) if not isinstance(data, list) else data
        return Ref("array", name)

    def thing(self, name, short, parent=None, flags=(), props=None):
        self.names[name] = len(self.things) + 1
        self.things.append([name, short, parent, list(flags), props or {}])
        return Ref("thing", name)

    # ---- the file
    def build(self):
        v = self.version
        scale = {3: 2, 4: 4, 5: 4, 7: 4, 8: 8}[v]
        for _ in range(3):              # (addresses change nothing of the sizes, but of the branches' maybe: until they stay)
            old = dict(self.place)
            out = bytearray(64)
            ab = []
            for w in self.abbrev:
                ab.append(len(out))
                out += self.ztext(w, False)
            h_abbr = len(out)
            out += b"".join((x // 2).to_bytes(2, "big") for x in ab) + bytes(2 * (96 - len(ab)))
            h_glob = len(out)
            for k in range(240):
                out += self.value(self.globals[k] if k < len(self.globals) else 0).to_bytes(2, "big")
            h_obj = len(out)
            ndef, size, nfl = (31, 9, 4) if v < 4 else (63, 14, 6)
            for k in range(1, ndef + 1):
                out += self.value(self.defaults.get(k, 0)).to_bytes(2, "big")
            tree = len(out)
            out += bytes(size * len(self.things))
            kids = collections.defaultdict(list)
            for t in self.things:
                if t[2]:
                    kids[t[2]].append(t[0])
            for k, (name, short, parent, flags, props) in enumerate(self.things):
                at = tree + k * size
                for f in flags:
                    out[at + f // 8] |= 128 >> (f % 8)
                sib = kids[parent] if parent else []
                nxt = sib[sib.index(name) + 1] if parent and sib.index(name) + 1 < len(sib) else None
                links = [self.names.get(x, 0) for x in (parent, nxt, (kids[name] or [None])[0])]
                if v < 4:
                    out[at + 4:at + 7] = bytes(links)
                else:
                    out[at + 6:at + 12] = b"".join(x.to_bytes(2, "big") for x in links)
                out[at + size - 2:at + size] = len(out).to_bytes(2, "big")
                t = self.ztext(short) if short else b""
                out.append(len(t) // 2)
                out += t
                for p in sorted(props, reverse=True):
                    val = props[p]
                    b = bytes(val) if isinstance(val, (bytes, bytearray)) else b"".join(self.value(x).to_bytes(2, "big") for x in (val if isinstance(val, (list, tuple)) else [val]))
                    if v < 4:
                        assert 1 <= len(b) <= 8, (name, p)
                        out.append((len(b) - 1) << 5 | p)
                    elif len(b) in (1, 2):
                        out.append((64 if len(b) == 2 else 0) | p)
                    else:
                        out += bytes([128 | p, 128 | len(b) & 63])
                    out += b
                out.append(0)
            for name, data in self.arrays.items():
                self.place["array", name] = len(out)
                out += data if isinstance(data, bytes) else b"".join(self.value(x).to_bytes(2, "big") for x in data)
            if len(out) & 1:
                out.append(0)
            h_static = len(out)
            h_dict = len(out)
            each = (4 if v < 4 else 6) + 1
            out += bytes([len(self.separators)]) + self.separators.encode() + bytes([each]) + len(self.words).to_bytes(2, "big")
            for z in sorted(self.words):
                self.place["word", z] = len(out)
                out += z + bytes(1)
            out += bytes(-len(out) % scale)
            h_high = len(out)
            for r in self.routines:
                out += bytes(-len(out) % scale)
                self.place["routine", r.name] = len(out) // scale
                r.place = len(out)
                out += r.encode()
            for t in self.strings:
                out += bytes(-len(out) % scale)
                self.place["string", t] = len(out) // scale
                out += self.ztext(t)
            out += bytes(-len(out) % scale)
            if self.place == old:
                break
        main = next(r for r in self.routines if r.name == "main")
        assert not main.nlocals, "main has no variables of its own"
        size = len(out)
        out += bytes(-len(out) % 512)
        h = out
        h[0] = v
        h[1] = 2 if self.time and v == 3 else 0
        for at, x in ((2, self.release), (4, min(h_high, 0xFFFF)), (6, main.place + 1), (8, h_dict), (10, h_obj), (12, h_glob), (14, h_static), (0x18, h_abbr),
                      (0x10, 16 if v >= 5 else 0), (0x1A, size // {3: 2, 4: 4, 5: 4, 7: 8, 8: 8}[v])):
            h[at:at + 2] = x.to_bytes(2, "big")
        h[0x12:0x18] = self.serial.encode()
        h[0x1C:0x1E] = (sum(h[64:size]) & 0xFFFF).to_bytes(2, "big")
        assert size <= {3: 1 << 17, 4: 1 << 18, 5: 1 << 18, 7: 320 << 10, 8: 1 << 19}[v], "the story is too long for its version"
        assert main.place < 65536, "main is beyond 64K"
        return bytes(out)


# ---- the small language ------------------------------------------------------------------------------
class Oops(Exception):
    pass


BIN = {ast.Add: "add", ast.Sub: "sub", ast.Mult: "mul", ast.FloorDiv: "div", ast.Div: "div", ast.Mod: "mod", ast.BitAnd: "and", ast.BitOr: "or"}


class Compiler:
    def __init__(self, src, version, path="story"):
        self.s = Story(version)
        self.path, self.flags, self.gl, self.ar, self.defs, self.texts = path, {}, {}, {}, {}, []
        self.tree = ast.parse(src, path)
        self.v = version

    def no(self, node, why):
        raise Oops("%s:%d: %s" % (self.path, getattr(node, "lineno", 0), why))

    def const(self, e):                 # what can stand as a first value
        if isinstance(e, ast.Constant) and isinstance(e.value, int):
            return int(e.value)
        if isinstance(e, ast.Constant) and isinstance(e.value, str):
            return self.s.string(e.value)
        if isinstance(e, ast.UnaryOp) and isinstance(e.op, ast.USub):
            return -self.const(e.operand)
        if isinstance(e, ast.Name):
            if e.id in self.s.names:
                return Ref("thing", e.id)
            if e.id in self.defs:
                return Ref("routine", e.id)
            if e.id in self.ar:
                return Ref("array", e.id)
        if isinstance(e, ast.Call) and isinstance(e.func, ast.Name) and e.func.id == "W":
            return self.s.word(e.args[0].value)
        if isinstance(e, (ast.List, ast.Tuple)):
            return [self.const(x) for x in e.elts]
        self.no(e, "a value that is not known here")

    def propno(self, name):
        if name not in self.s.props:
            self.s.props[name] = len(self.s.props) + 1
            if len(self.s.props) > (31 if self.v < 4 else 63):
                raise Oops("too many properties")
        return self.s.props[name]

    def compile(self):
        s, late = self.s, []
        calls = lambda n, f: isinstance(n, ast.Expr) and isinstance(n.value, ast.Call) and isinstance(n.value.func, ast.Name) and n.value.func.id == f
        for n in self.tree.body:        # the names first
            if isinstance(n, ast.FunctionDef):
                self.defs[n.name] = n
            elif calls(n, "thing"):
                c = n.value
                s.names[c.args[0].id] = len(s.names) + 1
            elif calls(n, "flags"):
                for a in n.value.args:
                    for w in a.value.split():
                        self.flags[w] = len(self.flags)
            elif isinstance(n, ast.Assign):
                t, e = n.targets[0], n.value
                if t.id in ("release", "serial"):
                    setattr(s, t.id, e.value)
                elif isinstance(e, ast.Call) and e.func.id in ("bytes", "words"):
                    self.ar[t.id] = e.func.id
                    late.append((t.id, e))
                else:
                    self.gl[t.id] = 16 + len(s.globals)
                    s.globals.append(e)
            elif not (isinstance(n, ast.Expr) and isinstance(n.value, ast.Constant)):
                self.no(n, "what is this?")
        if len(self.flags) > (32 if self.v < 4 else 48):
            raise Oops("too many flags")
        for name, e in late:
            a = e.args[0]
            if isinstance(a, ast.Constant) and isinstance(a.value, int):
                s.array(name, bytes(a.value * (2 if e.func.id == "words" else 1)))
            else:
                s.array(name, self.const(a) if e.func.id == "words" else bytes(self.const(a)))
        s.globals = [self.const(e) for e in s.globals]
        for n in self.tree.body:
            if calls(n, "thing"):
                c, props, fl, at = n.value, {}, [], None
                if len(c.args) > 2 and isinstance(c.args[2], ast.Name):
                    at = c.args[2].id
                for k in c.keywords:
                    if k.arg == "words":
                        props[self.propno("words")] = [s.word(w) for w in k.value.value.split()]
                    elif k.arg == "has":
                        for w in k.value.value.split():
                            if w not in self.flags:
                                self.no(n, "no flag %s" % w)
                            fl.append(self.flags[w])
                    else:
                        props[self.propno(k.arg)] = self.const(k.value)
                s.things.append([c.args[0].id, c.args[1].value, at, fl, props])
                self.texts.append(c.args[1].value)
        for n in self.tree.body:
            if isinstance(n, ast.FunctionDef):
                self.routine(n)
        s.choose_abbrev(self.texts + list(s.strings))
        return s.build()

    # ---- a routine
    def routine(self, n):
        self.r = r = Routine(self.s, n.name)
        self.lo = {a.arg: k + 1 for k, a in enumerate(n.args.args)}
        for x in ast.walk(n):
            t = x.targets[0] if isinstance(x, ast.Assign) else x.target if isinstance(x, (ast.AugAssign, ast.For)) else None
            if isinstance(t, ast.Name) and t.id not in self.gl and t.id not in self.lo:
                self.lo[t.id] = len(self.lo) + 1
        if n.name == "main":
            if self.lo:
                self.no(n, "main has no variables of its own")
        if len(self.lo) > 15:
            self.no(n, "more than 15 variables")
        r.nlocals = len(self.lo)
        self.loops = []
        self.block(n.body)
        r.op("quit" if n.name == "main" else "rfalse")
        self.s.routines.append(r)

    def block(self, body):
        for n in body:
            self.stmt(n)

    def var(self, name, node):
        if name in self.lo:
            return Var(self.lo[name])
        if name in self.gl:
            return Var(self.gl[name])
        self.no(node, "no such name: " + name)

    def stmt(self, n):
        r = self.r
        if isinstance(n, ast.Pass):
            return
        if isinstance(n, ast.Return):
            if n.value is None:
                r.op("rfalse")
            elif isinstance(n.value, ast.Constant) and n.value.value in (0, 1):
                r.op("rtrue" if n.value.value else "rfalse")
            else:
                r.op("ret", self.expr(n.value))
        elif isinstance(n, ast.If):
            no, end = r.label(), r.label()
            self.cond(n.test, no, False)
            self.block(n.body)
            if n.orelse:
                if not isinstance(n.body[-1], (ast.Return, ast.Break, ast.Continue)):
                    r.op("jump", end)
                r.at(no)
                self.block(n.orelse)
            else:
                r.at(no)
            r.at(end)
        elif isinstance(n, ast.While):
            top, end = r.label(), r.label()
            r.at(top)
            if not (isinstance(n.test, ast.Constant) and n.test.value):
                self.cond(n.test, end, False)
            self.loops.append((top, end))
            self.block(n.body)
            self.loops.pop()
            r.op("jump", top)
            r.at(end)
        elif isinstance(n, ast.For):    # for i in range(n)
            v, top, go, end = self.var(n.target.id, n), r.label(), r.label(), r.label()
            lim = n.iter.args
            r.op("store", v.n, self.expr(lim[0]) if len(lim) > 1 else 0)
            r.at(top)
            e = self.expr(lim[-1])
            r.op("jl", v, e, no=end)
            self.loops.append((go, end))
            self.block(n.body)
            self.loops.pop()
            r.at(go)
            r.op("inc", v.n)
            r.op("jump", top)
            r.at(end)
        elif isinstance(n, (ast.Break, ast.Continue)):
            r.op("jump", self.loops[-1][isinstance(n, ast.Break)])
        elif isinstance(n, ast.Assign):
            t = n.targets[0]
            if isinstance(t, ast.Subscript):
                self.element(t, n.value)
            else:
                self.expr(n.value, self.var(t.id, n))
        elif isinstance(n, ast.AugAssign):
            if isinstance(n.target, ast.Subscript):
                self.element(n.target, ast.BinOp(n.target, n.op, n.value, lineno=n.lineno))
                return
            v = self.var(n.target.id, n)
            if isinstance(n.value, ast.Constant) and n.value.value == 1 and isinstance(n.op, (ast.Add, ast.Sub)):
                r.op("inc" if isinstance(n.op, ast.Add) else "dec", v.n)
            else:
                r.op(BIN[type(n.op)], *self.pair(ast.Name(n.target.id, lineno=n.lineno), n.value), to=v)
        elif isinstance(n, ast.Expr):
            if isinstance(n.value, ast.Constant):
                return                  # (a remark)
            self.expr(n.value, None, True)
        else:
            self.no(n, "a statement that there is not")

    def element(self, t, value):
        kind = self.ar.get(getattr(t.value, "id", None), "words")
        b, i, v = self.several([t.value, t.slice, value])
        self.r.op("storew" if kind == "words" else "storeb", b, i, v)

    def simple(self, e):                # needs no code: its operand
        if isinstance(e, ast.Name) and (e.id in self.lo or e.id in self.gl):
            return self.var(e.id, e)
        if isinstance(e, ast.Constant) and isinstance(e.value, str):
            self.texts.append(e.value)
        try:
            return self.const(e)
        except Oops:
            return None

    def several(self, es):
        """operands, worked out from the left; those that need code go through the stack, and come off it backwards"""
        got = [self.simple(e) for e in es]
        hard = [k for k, g in enumerate(got) if g is None]
        for k in reversed(hard):        # (pushed from the right, so that the first operand is on the top)
            self.expr(es[k], SP)
            got[k] = SP
        return got

    def pair(self, a, b):
        return self.several([a, b])

    def expr(self, e, to=SP, drop=False):
        """e's value into `to`; drop: nobody wants it. What it is as an operand"""
        r = self.r
        g = self.simple(e)
        if g is not None:
            if to is SP:
                r.op("push", g)
            elif to is not None:
                r.op("store", to.n, g)
            return to
        if isinstance(e, ast.BinOp):
            a, b = self.pair(e.left, e.right)
            r.op(BIN[type(e.op)], a, b, to=to or SP)
        elif isinstance(e, ast.UnaryOp) and isinstance(e.op, ast.USub):
            r.op("sub", 0, self.several([e.operand])[0], to=to or SP)
        elif isinstance(e, ast.UnaryOp) and isinstance(e.op, ast.Invert):
            r.op("not", self.several([e.operand])[0], to=to or SP)
        elif isinstance(e, ast.Subscript):
            kind = self.ar.get(getattr(e.value, "id", None), "words")
            b, i = self.pair(e.value, e.slice)
            r.op("loadw" if kind == "words" else "loadb", b, i, to=to or SP)
        elif isinstance(e, ast.Call):
            self.callit(e, to, drop)
        elif isinstance(e, ast.Name):
            self.no(e, "no such name: " + e.id)
        elif not isinstance(e, (ast.BoolOp, ast.Compare, ast.UnaryOp)):
            self.no(e, "what is this?")
        else:                           # a condition as a value
            no, end = r.label(), r.label()
            self.cond(e, no, False)
            self.put(to or SP, 1)
            r.op("jump", end)
            r.at(no)
            self.put(to or SP, 0)
            r.at(end)
        return to

    def callit(self, e, to, drop):
        r, f, a, v = self.r, e.func.id, e.args, self.v
        out = to or SP
        if f == "print":
            for x in a:
                if isinstance(x, ast.Constant) and isinstance(x.value, str):
                    t = x.value
                    self.texts.append(t)
                    if t == "\n":
                        r.op("new_line")
                    else:
                        r.op("print", text=t)
                elif isinstance(x, ast.Call) and x.func.id in ("name", "text", "chr", "at"):
                    o = self.several(x.args)[0]
                    r.op({"name": "print_obj", "text": "print_paddr", "chr": "print_char", "at": "print_addr"}[x.func.id], o)
                else:
                    r.op("print_num", self.several([x])[0])
            return
        if f in ("has", "give", "lose", "prop", "setprop", "proplen", "propbyte", "propword"):
            self.named(e, f, to)
            return
        if f in ("save", "restore"):
            if v < 4:
                yes, end = r.label(), r.label()
                r.op(f, yes=yes)
                self.put(out, 0)
                r.op("jump", end)
                r.at(yes)
                self.put(out, 1)
                r.at(end)
            else:
                r.op(f, to=out)
            return self.dropped(to, drop)
        if f in self.defs or f == "call":
            o = self.several(a)
            o = o if f == "call" else [Ref("routine", f)] + o
            if len(o) > 4:
                self.no(e, "three numbers at most")
            r.op("call_vs", *o, to=out)
            return self.dropped(to, drop)
        o = self.several(a)
        if f in ("child", "sibling"):
            on = r.label()
            r.op("get_" + f, *o, to=out, yes=on)
            r.at(on)
        elif f == "parent":
            r.op("get_parent", *o, to=out)
        elif f == "move":
            return r.op("insert_obj", *o)
        elif f == "remove":
            return r.op("remove_obj", *o)
        elif f == "random":
            r.op("random", *o, to=out)
        elif f == "read":
            if v < 5:
                return r.op("read", *o)
            r.op("storeb", o[0], 1, 0)  # (what is there would be taken for the beginning of the line)
            r.op("read", *o, to=SP)
            return self.dropped(None, True)
        elif f in ("getbyte", "getword"):
            r.op("loadb" if f == "getbyte" else "loadw", *o, 0, to=out)
        elif f in ("restart", "quit"):
            return r.op(f)
        elif f == "showstatus":
            return r.op("show_status") if v == 3 else None
        else:
            self.no(e, "no such routine: " + f)
        self.dropped(to, drop)

    def put(self, to, x):
        self.r.op("push", x) if to is SP else self.r.op("store", to.n, x)

    def dropped(self, to, drop):        # a value on the stack that nobody wants
        if drop and (to is None or to is SP):
            if self.v < 5:
                self.r.op("pop")
            else:
                self.r.op("pull", 255)  # (the last global: nobody's)

    def named(self, e, f, to):          # those whose second thing is a flag's or a property's name
        r, a, out = self.r, e.args, to or SP
        w = a[1].id
        if f in ("has", "give", "lose"):
            if w not in self.flags:
                self.no(e, "no flag " + w)
            o = self.several([a[0]])[0]
            if f == "has":
                no, end = r.label(), r.label()
                r.op("test_attr", o, self.flags[w], no=no)
                self.put(out, 1)
                r.op("jump", end)
                r.at(no)
                self.put(out, 0)
                r.at(end)
            else:
                r.op("set_attr" if f == "give" else "clear_attr", o, self.flags[w])
            return
        p = self.propno(w)
        if f == "prop":
            r.op("get_prop", self.several([a[0]])[0], p, to=out)
        elif f == "setprop":
            o, x = self.several([a[0], a[2]])
            r.op("put_prop", o, p, x)
        elif f == "proplen":
            r.op("get_prop_addr", self.several([a[0]])[0], p, to=SP)
            r.op("get_prop_len", SP, to=out)
        else:
            i = self.several([a[2], a[0]])
            r.op("get_prop_addr", i[1], p, to=SP) if i[1] is not SP or i[0] is not SP else self.no(e, "too much at once")
            r.op("loadb" if f == "propbyte" else "loadw", SP, i[0], to=out)

    def cond(self, e, goal, want):      # to goal if e is as wanted
        r = self.r
        way = {"yes" if want else "no": goal}
        if isinstance(e, ast.UnaryOp) and isinstance(e.op, ast.Not):
            self.cond(e.operand, goal, not want)
        elif isinstance(e, ast.BoolOp):
            if isinstance(e.op, ast.And) != want:       # any of them settles it
                for x in e.values:
                    self.cond(x, goal, want)
            else:
                past = r.label()
                for x in e.values[:-1]:
                    self.cond(x, past, not want)
                self.cond(e.values[-1], goal, want)
                r.at(past)
        elif isinstance(e, ast.Compare):
            o = e.ops[0]
            if isinstance(o, (ast.In, ast.NotIn)):      # x in (a, b, c)
                vals = [self.simple(x) for x in e.comparators[0].elts]
                x = self.several([e.left])[0]
                if None in vals or len(vals) > 3:
                    self.no(e, "up to three plain values")
                r.op("je", x, *vals, **(way if isinstance(o, ast.In) else {"no" if want else "yes": goal}))
                return
            a, b = self.pair(e.left, e.comparators[0])
            turn = isinstance(o, (ast.NotEq, ast.LtE, ast.GtE))
            if turn:
                way = {"no" if want else "yes": goal}
            if isinstance(o, (ast.Eq, ast.NotEq)):
                if b == 0 and isinstance(b, int):
                    r.op("jz", a, **way)
                else:
                    r.op("je", a, b, **way)
            else:
                r.op("jl" if isinstance(o, (ast.Lt, ast.GtE)) else "jg", a, b, **way)
        elif isinstance(e, ast.Call) and e.func.id == "has":
            if e.args[1].id not in self.flags:
                self.no(e, "no flag " + e.args[1].id)
            r.op("test_attr", self.several([e.args[0]])[0], self.flags[e.args[1].id], **way)
        elif isinstance(e, ast.Constant) and isinstance(e.value, int):
            if bool(e.value) == want:
                r.op("jump", goal)
        else:
            x = self.several([e])[0]
            r.op("jz", x, **({"no": goal} if want else {"yes": goal}))


def main():
    src, out = sys.argv[1:3]
    version = int(out[-1])
    try:
        b = Compiler(open(src, encoding="utf-8").read(), version, src).compile()
    except (Oops, SyntaxError) as e:
        sys.exit("mkstory: %s" % e)
    os.makedirs(os.path.dirname(out) or ".", exist_ok=True)
    open(out, "wb").write(b)
    print("mkstory: %s, version %d, %d bytes" % (out, version, len(b)))


if __name__ == "__main__":
    main()
