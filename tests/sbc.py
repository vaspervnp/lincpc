#!/usr/bin/env python3
"""The SuperBASIC compiler (plan item 240): sdk/sb/sbc.cpp, and what its programs run on, sdk/sb/sbrun.cpp.

    python3 tests/sbc.py [NAME ...]         (or: make test-sbc)

  1. the compiler on the PC, with the sanitizers, compiles SuperBASIC's test programs, the examples of the help and some of
     its own; the machine code runs in the headless emulator and must print what the interpreter prints;
  2. the compiler in LinCPC makes the same bytes, and says where a mistake is;
  3. how much faster it is.
"""
import os, random, re, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
from sb import BUILD, PROGS, programs
bad = 0


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what), flush=True)
    if not ok:
        bad += 1
        if show is not None:
            print("     ", str(show() if callable(show) else show)[:1800], flush=True)
    return ok


# ---- a mistake is found where it is: when the program is compiled, or by the machine code
WRONG = [("the words", "a = 1\nprnt a\n", "Syntax error in line 2"), ("a sum", "a = 1\nif a then\n  b = (a + 2\nendif\n", "Syntax error in line 3"),
         ("a string for a number", 'a = 1 + "x"\n', "Type mismatch in line 1"), ("a label", "goto nowhere\n", "Unknown label: nowhere\nUnknown label in line 1"),
         ("fixed point where it is not taken", "x! = 1.5\na = x! and 1\n", "Type mismatch in line 2"),
         ("a constant subscript", "dim a(3)\na(4) = 1\n", "Subscript out of range in line 2"), ("arguments", "plot 1, 2\n", "Wrong number of arguments in line 1"),
         ("too few for a procedure", "p 1\nend\nproc p(a, b)\nendproc\n", "Syntax error in line 1")]
LATE = [("a subscript", 'dim a(3)\ni = 4\nprint "before"\n\na(i) = 1\nprint "after"\n', ["before", "Subscript out of range in line 5"]),
        ("the second subscript", 'dim a(3, 2)\nfor i = 0 to 3\n  a(1, i) = i\nnext\n', ["Subscript out of range in line 3"]),
        ("a division", 'a = 5\nb = 0\nprint "x"\nc = a / b\n', ["x", "Division by zero in line 4"]),
        ("a fixed one", 'a! = 5\nb! = 0\nc! = a! / b!\n', ["Division by zero in line 3"]),
        ("a mod in a subroutine", 'gosub s\nend\n:s\nprint 1\na = 7 mod z\nreturn\n', ["1", "Division by zero in line 5"]),
        ("a poke", 'print 2\npoke 3, 1\n', ["2", "Subscript out of range in line 2"]),
        ("a return too many", 'print 3\nreturn\n', ["3", "No block to end here in line 2"]),
        ("in the interpreter's part", 'dim s$(2)\ni = 9\n\ns$(i) = "x"\n', ["Subscript out of range in line 4"]),
        ("gosubs without an end", 'print 5\n:r\nn = n + 1\ngosub r\n', ["5", "Stack full in line 4"]),
        ("a procedure that calls itself", 'down 200\nprint "200 deep"\ndown -1\nend\nproc down(n)\n  if n <> 0 then down n - 1\nendproc\n',
         ["200 deep", "Stack full in line 6"]),
        ("a step of zero", 'z = 0\nfor i = 1 to 3 step z\nnext\n', ["Step is zero in line 2"]),
        ("out of data", 'read a\nprint a\nread a\ndata 4\n', ["4", "Out of data in line 3"])]
# what a game does in a turn: two sprites moved, two keys asked, four sums, sprites; and then what a player sees
TURNS = """mode 1
x = 40 : y = 40 : dx = 4 : dy = 2
for i = 1 to 100
  sprites
  if key(KEY_O) then x = x - 8
  if key(KEY_P) then x = x + 8
  x = x + dx : y = y + dy
  if x < 4 or x > 300 then dx = -dx
  if y < 20 or y > 176 then dy = -dy
  sprite 0, @ball, x, y
  sprite 1, @ball, 100, 186
next
sprites
print "turns"; i; x; y
fill 100, 100, 8, 8, 1
end
:ball bytes 2, 8
pixelsm 1, "..3333..", ".333333.", "33313333", "33133333", "33333333", "33333333", ".333333.", "..3333.."
"""
FAST = """dim n(20)
t = time : for i = 1 to 20000 : next : print "an empty loop "; time - t
t = time : for i = 1 to 20000 : a = i : next : print "a = i "; time - t
t = time : a = 0 : for i = 1 to 20000 : a = a + i : next : print "a = a + i "; time - t
t = time : for i = 1 to 20000 : if i > 30000 then a = 1
next : print "if "; time - t
t = time : for i = 1 to 20000 : gosub r : next : print "gosub "; time - t
t = time : for i = 1 to 20000 : n(5) = 1 : next : print "n(5) = 1 "; time - t
t = time : j = 5 : for i = 1 to 20000 : n(j) = i : next : print "n(j) = i "; time - t
t = time : for i = 1 to 20000 : a = abs(i) : next : print "abs "; time - t
t = time : for i = 1 to 20000 : a = i * j : next : print "i * j "; time - t
t = time : for i = 1 to 20000 : a = i / 7 : next : print "i / 7 "; time - t
t = time : for i = 1 to 20000 : p i : next : print "p i "; time - t
t = time : for i = 1 to 2000 : a = rnd(9) : next : print "rnd "; time - t
end
:r
return
proc p(q)
endproc
"""


class Machine:
    """LinCPC with the runtime on it: a compiled program is that and its last two parts"""

    def __init__(self, work, files):
        import cpctest, cc as cctest
        self.cc, self.work = cctest, work
        self.base = open(os.path.join(BUILD, "sbrt"), "rb").read()
        self.nbase = (self.base[6] | self.base[7] << 8) & ~127  # (a disc's files are whole records of 128 bytes)
        self.discs, self.where = [], {}
        room = 0
        for name, data in [("BASE", self.base[16:16 + self.nbase])] + files:
            need = -(-(len(data) + 128) // 1024) + 1
            if need > room:
                self.discs.append(os.path.join(work, "d%d.dsk" % len(self.discs)))
                subprocess.run(["iDSK", self.discs[-1], "-n"], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                room = 170
            room -= need
            if len([1 for d in self.where.values() if d == len(self.discs) - 1]) >= 60:
                room = 0
            p = os.path.join(work, name)
            open(p, "wb").write(data)
            subprocess.run(["iDSK", self.discs[-1], "-i", p, "-t", "2"], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            self.where[name] = len(self.discs) - 1
        boot = os.path.join(work, "boot.dsk")
        shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), boot)
        self.s = cctest.login(boot)
        self.at = None
        self.fetch("BASE", "/tmp/base")
        self.do("cd /tmp")

    def do(self, line, frames=4000):
        return self.cc.until(self.s, line, "mx", frames=frames)

    def fetch(self, name, to):
        d = self.where[name]
        if d != self.at:
            self.cc.swap(self.s, self.discs[d])
            self.at = d
        return self.do("cp /media/fd0/%s %s" % (name.lower(), to))

    def shown(self):
        got = [r.rstrip() for r in self.s.screen()[1:] if not r.startswith("root@")]
        while got and got[-1] == "":
            got.pop()
        return got

    def program(self, name):
        """what the compiled program prints, and how long it took"""
        self.fetch(name, "/tmp/tail")
        self.do("cat base tail >p; chmod 755 p; rm tail")
        t = self.s.word(self.s.sym["JIFFIES"])
        self.do("/tmp/p >/tmp/out", 12000)
        t = (self.s.word(self.s.sym["JIFFIES"]) - t & 0xFFFF) / 50
        self.s.line("clear; cat /tmp/out; echo", settle=0)       # (what it writes may end within a line)
        self.s.frames(150)
        return self.shown(), t


def compiler():
    out = os.path.join(BUILD, "sbcpc")
    r = subprocess.run(["g++", "-DPC", "-funsigned-char", "-fpermissive", "-w", "-g", "-fsanitize=address,undefined", "-fno-sanitize=alignment,shift",
                        "-I", BUILD, "-o", out, os.path.join(ROOT, "sdk", "sb", "sbc.cpp")], capture_output=True, text=True)
    if r.returncode:
        sys.exit(r.stderr[:3000])
    pc = os.path.join(BUILD, "sbpc")
    subprocess.run(["g++", "-DPC", "-funsigned-char", "-fpermissive", "-w", "-o", pc, os.path.join(ROOT, "sdk", "sb", "sb.cpp")], check=True)
    return out, pc


def compiled(exe, path, cwd):
    """(the program, what the compiler said)"""
    with tempfile.TemporaryDirectory() as t:
        r = subprocess.run([exe, path, t + "/p"], cwd=cwd, capture_output=True, text=True, env=dict(os.environ, SBRT=os.path.join(BUILD, "sbrt")))
        if r.stderr:
            check("no word from the sanitizers: " + path, False, r.stderr)
        return (open(t + "/p", "rb").read() if r.returncode == 0 else None), r.stdout.strip()


class Sums:
    """programs of random sums: whole numbers, bytes, fixed point, arrays, conditions, loops"""

    def __init__(self, seed):
        self.r = random.Random(seed)

    def whole(self, d):
        r = self.r
        if d <= 0 or r.random() < .2:
            return r.choice(["a", "b", "c", "k", "7", "-3", "256", "&7FFF", "&8001", "t(2)", "u(a and 3)", "g(b and 3, 2)", "w", "len(s$)", "true"])
        e = lambda: self.whole(d - 1)
        k = r.randrange(17)
        if k < 5:
            return "(%s %s %s)" % (e(), r.choice(["+", "-", "*", "+", "-"]), e())
        if k == 5:
            return "(%s / ((%s) or 1))" % (e(), e())
        if k == 6:
            return "(%s mod ((%s) or 1))" % (e(), e())
        if k == 7:
            return "(%s %s %s)" % (e(), r.choice(["<<", ">>"]), r.choice(["1", "3", "4", "9", "c"]))
        if k < 10:
            return "(%s %s %s)" % (e(), r.choice(["and", "or", "xor", "and"]), r.choice([e(), "15", "&FF00", "1"]))
        if k < 12:
            return "(%s %s %s)" % (e(), r.choice(["<", ">", "<=", ">=", "=", "<>"]), r.choice([e(), "0", "5"]))
        if k == 12:
            return "(not %s)" % e()
        if k == 13:
            return "(-%s)" % e()
        if k == 14:
            return "%s(%s)" % (r.choice(["abs", "sgn", "int"]), e())
        if k == 15:
            return "%s(%s, %s)" % (r.choice(["min", "max"]), e(), e())
        return r.choice(["int(%s)" % self.fixed(d - 1), "(%s < %s)" % (self.fixed(d - 1), self.fixed(d - 1)), "peek(@u(%s and 3))" % e(), "dpeek(@t(%s and 3))" % e(),
                         "(s$ = \"abc\")", "asc(mid$(s$, %d, 1))" % r.randrange(1, 4), "val(\"12\")"])

    def fixed(self, d):
        r = self.r
        if d <= 0 or r.random() < .2:
            return r.choice(["x!", "y!", "1.5", "0.0625", "x!", "f!(1)", "f!(a and 1)"])
        e = lambda: self.fixed(d - 1)
        k = r.randrange(9)
        if k < 3:
            return "(%s %s %s)" % (e(), r.choice(["+", "-"]), r.choice([e(), self.whole(0), "3"]))
        if k == 3:
            return "(%s * %s)" % (e(), r.choice([e(), "2", "a", "-3"]))
        if k == 4:
            return "(%s / %s)" % (e(), r.choice(["2", "3.5", "((b and 7) or 1)"]))
        if k == 5:
            return "(-%s)" % e()
        if k == 6:
            return "abs(%s)" % e()
        if k == 7:
            return "%s(%s, %s)" % (r.choice(["min", "max"]), e(), r.choice([e(), "a", "2"]))
        return r.choice(["sin(%s)" % self.whole(0), "cos(a, y!)"])

    def program(self, n):
        r = self.r
        l = ["const k = 12", "byte c", "dim t(3), byte u(3), g(3, 2), f!(1)", 's$ = "abc"', "a = 5 : b = -7 : c = 200 : x! = 2.75 : y! = -0.5 : w = 1234",
             "for i = 0 to 3 : t(i) = i * 1000 - 1500 : u(i) = i * 70 : g(i, 2) = i - 2 : next", "f!(0) = 3.25 : f!(1) = -8"]
        for i in range(n):
            k = r.randrange(12)
            if k < 5:
                l.append("%s = %s" % (r.choice(["a", "b", "w", "c", "t(%s and 3)" % self.whole(1), "u(2)", "g(1, a and 2)"]), self.whole(3)))
            elif k < 7:
                l.append("%s = %s" % (r.choice(["x!", "y!", "f!(b and 1)", "x!"]), r.choice([self.fixed(3), self.whole(1)])))
            elif k == 7:
                l.append("if %s then a = a + 1 else b = b - 1" % self.whole(2))
            elif k == 8:
                l.append("n = 0 : while n < %d and %s : n = n + 1 : b = b xor n : wend" % (r.randrange(1, 9), self.whole(1)))
            elif k == 9:
                l.append("for j = %s to %s step %s : w = w + j : next" % (r.choice(["1", "c and 7", "-3"]), r.choice(["9", "a and 15"]), r.choice(["1", "2", "3", "(b and 1) + 1"])))
            elif k == 10:
                l.append("n = 0 : repeat : n = n + 1 : until n > 5 or %s" % self.whole(1))
            else:
                l.append("on (%s and 3) gosub one, two, three" % self.whole(1))
            if i % 4 == 3:
                l.append("print a; \" \"; b; \" \"; c; \" \"; w; \" \"; x!; \" \"; y!; \" \"; t(1); \" \"; u(2); \" \"; n")
        l += ["end", ":one", "a = a + 100 : return", ":two", "bump 3, x!", "return", ":three", "w = w - 1 : return", "proc bump(q, z!)", "local h", "h = q * 2 : b = b + h : y! = z! / 2", "endproc"]
        return "\n".join(l) + "\n"


def main():
    names = sys.argv[1:]
    part = lambda n: not names or n in names
    exe, pc = compiler()
    work = tempfile.mkdtemp(prefix="sbctest")

    def source(name, text):
        p = os.path.join(work, name + ".sb")
        open(p, "w").write(text)
        return p
    try:
        nbase = (lambda b: b[6] | b[7] << 8)(open(os.path.join(BUILD, "sbrt"), "rb").read()) & ~127
        todo, files = [], []
        for k, (f, want) in enumerate(programs()):
            if names and f[:-3] not in names:
                continue
            code, said = compiled(exe, f, PROGS)
            if check("%s: %s" % (f, said.split(": ")[-1]), code is not None, said):
                todo.append((f, "T%02d" % k, code[nbase:], want))
        for k in range(int(os.environ.get("SUMS", "8")) if part("sums") else 0):
            p = source("sums%d" % k, Sums(k).program(60))
            r = subprocess.run([pc, p], capture_output=True, text=True, timeout=30)
            code, said = compiled(exe, p, work)
            if check("random sums %d: %s" % (k, said.split(": ")[-1]), code is not None and r.returncode == 0, (said, r.stdout[-300:])):
                todo.append(("sums%d" % k, "S%02d" % k, code[nbase:], r.stdout.rstrip("\n").split("\n")))
        if part("help"):                # the examples of the help: all are compiled; those that only write are run
            ex = os.path.join(work, "helpex")
            subprocess.run([sys.executable, os.path.join(ROOT, "tools", "mksbhelp.py"), os.path.join(ROOT, "sdk", "sb", "help.src"), "--txt",
                            os.path.join(work, "help.txt"), "--book", os.path.join(work, "HELP.HLP"), "--examples", ex], check=True, stdout=subprocess.DEVNULL)
            wrong = []
            for k, f in enumerate(sorted(os.listdir(ex))):
                code, said = compiled(exe, f, ex)
                text = open(os.path.join(ex, f)).read().lower()
                if code is None:
                    wrong.append((f, said))
                elif not re.search(r"\b(mode|window|inkey|key|joy|rnd|time|frame|pause|every|after|load|save|plot|event|evtext|desk|msgbox|sound|music|sfx|cls|locate|pen|paper|input|getkey|randomize|say|ask)\b", text):
                    r = subprocess.run([pc, f], cwd=ex, capture_output=True, text=True, timeout=20)
                    if r.returncode == 0 and r.stdout.strip():
                        todo.append(("help's " + f, "H%02d" % k, code[nbase:], r.stdout.rstrip("\n").split("\n")))
            check("all %d examples of the help are compiled" % (k + 1), not wrong, wrong)
        if part("wrong"):
            for what, text, want in WRONG:
                code, said = compiled(exe, source("wrong", text), work)
                check("a mistake: %s" % what, code is None and said == want, said)
            for k, (what, text, want) in enumerate(LATE):
                code, said = compiled(exe, source("late%d" % k, text), work)
                if check("compiled: %s" % what, code is not None, said):
                    todo.append(("a mistake while it runs: " + what, "L%02d" % k, code[nbase:], want))
        if part("fast"):
            code, said = compiled(exe, source("fast", FAST), work)
            files += [("FAST", code[nbase:]), ("FAST.SB", FAST.encode() + b"\x1a" * (-len(FAST) % 128))]
        if part("screen"):
            code, said = compiled(exe, source("turns", TURNS), work)
            files += [("TURNS", code[nbase:]), ("TURNS.SB", TURNS.encode() + b"\x1a" * (-len(TURNS) % 128))]
            b = open(os.path.join(ROOT, "sdk", "sb", "examples", "ball.sb"), "rb").read()
            files += [("BALL", compiled(exe, source("ball", b.decode()), work)[0][nbase:])]
        native = [f for f in ("procs.sb", "loops.sb", "fixed.sb") if part("native")]
        if part("screen") or part("fast"):
            files += [("SB", open(os.path.join(BUILD, "SB"), "rb").read())]
        if native:
            subprocess.run([sys.executable, os.path.join(ROOT, "tools", "lcc.py"), os.path.join(ROOT, "tests", "sbc", "same.c"), "-o", os.path.join(work, "SAME")],
                           check=True, stdout=subprocess.DEVNULL)
            files += [("SAME", open(os.path.join(work, "SAME"), "rb").read()), ("SBC", open(os.path.join(BUILD, "SBC"), "rb").read()),
                      ("SBRT", open(os.path.join(BUILD, "sbrt"), "rb").read())]
            for k, f in enumerate(native):
                b = open(os.path.join(PROGS, f), "rb").read()
                files += [("N%d.SB" % k, b + b"\x1a" * (-len(b) % 128)), ("N%d" % k, compiled(exe, f, PROGS)[0][nbase:])]
            b = b"a = 1\nif a then\nprint (1\n"
            files += [("NB.SB", b + b"\x1a" * (-len(b) % 128))]
        m = Machine(work, [(n, t) for _, n, t, _ in todo] + files)
        for f, n, t, want in todo:
            got, took = m.program(n)
            if f == "timers.sb":
                ok = len(got) >= 6 and got[-1].startswith("done ") and got[-1].endswith(" 1") and sum(1 for l in got if l.startswith("boom ")) == 1 \
                    and all(l.startswith("tick ") for l in got[:-1] if not l.startswith("boom "))
            else:
                ok = got == want
            check("LinCPC: %s (%.1f s)" % (f, took), ok, lambda: "got  %s\n      want %s" % (got, want))
        if part("screen"):
            s, seen, took = m.s, [], []
            letter = lambda: bytes(s.screen_ram()[(100 & 7) * 2048 + (100 >> 3) * 80 + 25:][:2])
            m.fetch("TURNS", "/tmp/tail")
            m.do("cat base tail >p; rm base tail; chmod 755 p")
            m.fetch("SB", "/tmp/sb")
            m.fetch("TURNS.SB", "/tmp/t.sb")
            m.do("chmod 755 sb")
            for c in ("/tmp/p", "/tmp/sb t.sb"):
                t = s.word(s.sym["JIFFIES"])
                s.line("clear; %s" % c, settle=0)
                begun = 0
                for _ in range(3000):
                    s.frames(1)
                    if s.cpc.mode == 1 and not begun:
                        begun = s.word(s.sym["JIFFIES"])
                    if begun and letter() == b"\xf0\xf0":
                        break
                took.append((s.word(s.sym["JIFFIES"]) - begun & 0xFFFF) / 100)
                s.frames(60)
                seen.append((s.cpc.mode, bytes(s.screen_ram())))
                s.press(32)
                s.frames(200)
                seen.append(s.cpc.mode)
            check("a picture of the compiled program: every dot as sb leaves it, in Mode 1; a key, and the console is back",
                  seen[0][0] == 1 and any(seen[0][1]) and seen[0] == seen[2] and seen[1] == seen[3] == 2,
                  lambda: ([x if isinstance(x, int) else x[0] for x in seen], sum(a != b for a, b in zip(seen[0][1], seen[2][1]))))
            check("a turn of a game: %.2f frames compiled, %.2f with sb" % tuple(took), took[0] < took[1] * .8, took)
            m.fetch("BASE", "/tmp/base")
            m.fetch("BALL", "/tmp/tail")
            m.do("rm sb; cat base tail >p; rm tail; chmod 755 p")
            s.line("clear; /tmp/p", settle=0)
            s.frames(300)
            bat = lambda: [x for x in range(80) if s.screen_ram()[(187 & 7) * 2048 + (187 >> 3) * 80 + x]]
            a = bat()
            check("ball.sb compiled runs: the bat is drawn (%s)" % (a[:1] + a[-1:]), s.cpc.mode == 1 and len(a) == 8, (a, s.cpc.mode))
            s.ctrl("c")
            s.frames(200)
            check("  and CTRL+C ends it", s.cpc.mode == 2, s.cpc.mode)
        if native:
            m.do("mkdir /usr; mkdir /usr/share; mkdir /usr/share/sb")
            for n, to in (("SBC", "/tmp/sbc"), ("SBRT", "/usr/share/sb/sbrt"), ("SAME", "/tmp/same")):
                m.fetch(n, to)
            m.do("chmod 755 sbc same; rm base")
            for k, f in enumerate(native):
                m.fetch("N%d.SB" % k, "/tmp/n.sb")
                m.fetch("N%d" % k, "/tmp/tail")
                t = m.s.word(m.s.sym["JIFFIES"])
                m.do("clear; /tmp/sbc n.sb", 6000)
                t = (m.s.word(m.s.sym["JIFFIES"]) - t & 0xFFFF) / 50
                said = m.shown()
                m.do("clear; /tmp/same n tail %d" % nbase)
                got = m.shown()
                check("the compiler in LinCPC makes the same of %s (%.1f s)" % (f, t), got[:1] == ["the same"] and "bytes of machine code" in " ".join(said), (said, got))
            m.fetch("NB.SB", "/tmp/n.sb")
            m.do("rm n; clear; /tmp/sbc n.sb", 6000)
            got = m.shown()
            m.do("clear; ls -a")
            check("  and says where a mistake is; it leaves nothing in /tmp", got[:1] == ["Block not closed in line 2"] and not any(".sbc" in l or "n" in l.split() for l in m.shown()),
                  (got, m.shown()))
        if part("fast"):
            m.fetch("FAST", "/tmp/tail")
            m.do("rm sbc")
            if native:
                m.fetch("BASE", "/tmp/base")
            m.do("cat base tail >p; chmod 755 p; /tmp/p >out", 6000)
            m.do("clear; cat out")
            ours = m.shown()
            m.fetch("FAST.SB", "/tmp/f.sb")
            m.do("rm p base tail")
            m.fetch("SB", "/tmp/sb")
            m.do("chmod 755 sb; /tmp/sb f.sb >out", 30000)
            m.do("clear; cat out")
            theirs = m.shown()
            print("      %-16s %9s %9s" % ("20000 times (s)", "sb", "compiled"))
            theirs, ours = [[l for l in x if not l.startswith("mx=")] for x in (theirs, ours)]
            for a, b in zip(theirs, ours):
                print("      %-16s %9.2f %9.2f   %4.0f times" % (a.rsplit(" ", 1)[0], int(a.split()[-1]) / 50, int(b.split()[-1]) / 50, int(a.split()[-1]) / max(1, int(b.split()[-1]))))
            check("whole numbers: at least eight times as fast", len(ours) == len(theirs) == 12 and all(int(a.split()[-1]) > 8 * int(b.split()[-1]) for a, b in zip(theirs[:4], ours[:4])),
                  (theirs, ours))
    finally:
        shutil.rmtree(work)
    print("sbc: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
