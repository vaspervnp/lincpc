#!/usr/bin/env python3
"""Test lcs, the C# compiler (tools/lcs.py): the same source through .NET and through LinCPC.

    python3 tests/cs.py [name ...]             (or: make test-cs)

Every program of tests/cs is run twice. Once by the real thing: "dotnet run
name.cs" on this PC, .NET 10, whose output is what is right (it is kept in
build/cs until the source changes). And once as lcs compiles it, inside
LinCPC in the headless emulator. The two must write the same, line for line.

A source may say, in comments:
    // input: text      a line typed while it runs (given to both)
    // pages: N         the private memory lcs gives the program

A program may write more than a screen holds: in LinCPC its output goes to a
file, "prog one two > /tmp/o", and a small C++ program made for this test,
pg, shows that file twenty lines at a time.

Five of them run a second time as lcs --gc-stress builds them (names ending
in "gc"): the program then collects its garbage before every single
allocation and spoils what it frees. A reference the collector fails to
see - a value that waits in a place it does not look at - would change
what the program writes.

Then come the things only LinCPC can be asked: programs that end with an
exception nobody catches (what .NET writes about it and how it ends differ
by system, so what is expected is written down here), one that calls the
system, one that reads keys as they are pressed and writes where it likes
on the screen, and sources lcs must refuse, with the line and the reason.

It wants an emulator with a RAM expansion: CPCEMU_DIR=build/cpcemu576.
Without dotnet on the PC the first part is left out, and the test says so.
"""
import glob, hashlib, os, re, shutil, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cpctest
import cc as cctest

BUILD = os.path.join(ROOT, "build", "cs")
LCS = [sys.executable, os.path.join(ROOT, "tools", "lcs.py")]
LCC = [sys.executable, os.path.join(ROOT, "tools", "lcc.py")]

# pg FILE N: ten lines of FILE from line N on (0 is the first), each behind a ">" (what does not fit
# in a row of the screen follows behind a "+"), then "=more" or "=end"
PG = r"""
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
char buf[128];
char out[240];
void show(int len)
{
    int at = 0, n;
    char first = '>';
    do {
        n = len - at > 78 ? 78 : len - at;
        write(1, &first, 1);
        write(1, out + at, n);
        write(1, "\n", 1);
        first = '+';
        at += n;
    } while (at < len);
}
int main(int argc, char **argv)
{
    int from = atoi(argv[2]);
    int line = 0, n, i, len = 0;
    int fd = open(argv[1], O_RDONLY, 0);
    char more = 0;
    if (fd < 0) {
        write(1, "=none\n", 6);
        return 1;
    }
    while (!more && (n = read(fd, buf, 128)) > 0) {
        for (i = 0; i < n; i++) {
            if (line >= from + 10) {
                more = 1;
                break;
            }
            if (buf[i] == '\n') {
                if (line >= from)
                    show(len);
                len = 0;
                line++;
            } else if (line >= from && len < 234)
                out[len++] = buf[i];
        }
    }
    if (!more && len > 0 && line >= from)
        show(len);
    if (more)
        write(1, "=more\n", 6);
    else
        write(1, "=end\n", 5);
    close(fd);
    return 0;
}
"""
ARGS = "one two"
STRESS = ("arrays", "classes", "lists", "shop", "strings")     # these run once more with the collector at every step
bad = 0

# programs that end badly: (name, source, what the screen shows, exit status)
ENDINGS = [
    ("xindex", """int[] a = new int[3];
int i = 3;
Console.WriteLine("before");
a[i] = 1;
Console.WriteLine("after");
""", ["before", "Unhandled exception. System.IndexOutOfRangeException: Index was outside the bounds of the array."], 1),
    ("xthrow", """class Account
{
    int balance = 10;
    public void Take(int n)
    {
        if (n > balance) throw new InvalidOperationException("not enough: " + balance);
        balance -= n;
    }
}
class Program
{
    static void Main()
    {
        var a = new Account();
        a.Take(4);
        Console.WriteLine("took 4");
        a.Take(7);
        Console.WriteLine("took 7");
    }
}
""", ["took 4", "Unhandled exception. System.InvalidOperationException: not enough: 6"], 1),
    ("xparse", """Console.WriteLine(int.Parse("12") + 1);
Console.WriteLine(int.Parse("twelve"));
""", ["13", "Unhandled exception. System.FormatException: The input string was not in a correct format."], 1),
    ("xcast", """class Animal { }
class Dog : Animal { }
class Cat : Animal { }
class Program
{
    static void Main()
    {
        Animal a = new Dog();
        Dog d = (Dog)a;
        Console.WriteLine(d != null);
        Cat c = (Cat)a;
        Console.WriteLine("a cat?");
    }
}
""", ["True", "Unhandled exception. System.InvalidCastException: Unable to cast object to the type asked for."], 1),
    ("xmemory", """// pages: 8
var all = new List<int[]>();
Console.WriteLine("filling");
for (int i = 0; i < 1000; i++) all.Add(new int[50]);
Console.WriteLine("never");
""", ["filling", "Unhandled exception. System.OutOfMemoryException: Insufficient memory to continue the execution "
                  "of the program."], 1),
    ("xdeep", """class Deep
{
    static int Down(int n) => Down(n + 1) + 1;
    static void Main()
    {
        Console.WriteLine("going down");
        Console.WriteLine(Down(0));
    }
}
""", ["going down", "Stack overflow."], 1),
    ("xexit", """Console.WriteLine("leaving");
Environment.Exit(3);
Console.WriteLine("never");
""", ["leaving"], 3),
    ("xsys", """using System.Diagnostics;
using System.Runtime.InteropServices;
if (args[0] == "child")
{
    Console.WriteLine("the child, process " + (Environment.ProcessId > 1));
    Environment.Exit(3);
}
Console.WriteLine(Libc.getpid() == Environment.ProcessId);
Libc.write(1, "written by C\\n", 13);
short both = 0;
Libc.pipe(ref both);
var p = Process.Start("/usr/bin/xsys", "child");
p.WaitForExit();
Console.WriteLine("it ended with " + p.ExitCode + " " + p.HasExited + " " + (p.Id != Environment.ProcessId));
Console.Error.WriteLine("to the error output");
Console.Out.Write("and to the usual one\\n");
Console.WriteLine(Environment.GetCommandLineArgs().Length + " " + Environment.CurrentDirectory);

static class Libc
{
    [DllImport("libc")] public static extern short getpid();
    [DllImport("libc")] public static extern short write(short fd, string text, short count);
    [DllImport("libc")] public static extern short pipe(ref short fds);
}
""", ["True", "written by C", "the child, process True", "it ended with 3 True True", "to the error output",
      "and to the usual one", "3 /root"], 0),
    ("xmemtry", """// pages: 8
var all = new List<int[]>();
try { Console.WriteLine("filling"); } catch (Exception) { Console.WriteLine("caught"); }
for (int i = 0; i < 1000; i++) all.Add(new int[50]);
Console.WriteLine("never");
""", ["filling", "Unhandled exception. System.OutOfMemoryException: Insufficient memory to continue the execution "
                  "of the program."], 1),
    ("xnofile", """using System.IO;
Console.WriteLine("reading");
Console.WriteLine(File.ReadAllText("nothing.txt"));
""", ["reading", "Unhandled exception. System.IO.FileNotFoundException: Could not find file '/root/nothing.txt'."], 1),
    ("xreturn", """int Twice(int n) { return n * 2; }
Func<int, int> f = x => { return x + 1; };
Console.WriteLine(Twice(4) + f(1));
if (args.Length > 5)
    return 9;
Console.WriteLine("on");
if (args.Length == 2)
    return 7;
Console.WriteLine("never");
""", ["10", "on"], 7),
    ("xkeys", """Console.Clear();
Console.Write("cleared");
Console.SetCursorPosition(10, 9);
Console.Write("here");
Console.SetCursorPosition(0, 1);
Console.WriteLine($"waiting: {Console.KeyAvailable}");
int n = 0;
while (true)
{
    ConsoleKeyInfo k = Console.ReadKey(true);
    if (k.KeyChar == 'q')
        break;
    n++;
    Console.WriteLine($"{n}: {k.Key} {(int)k.KeyChar} {(k.KeyChar > ' ' ? k.KeyChar : '-')}");
}
Console.Write("echoed: ");
ConsoleKeyInfo last = Console.ReadKey();
Console.WriteLine($" {last.Key}, {n} keys before it");
Console.SetCursorPosition(0, 10);
""", ["cleared", "waiting: False", "1: A 97 a", "2: UpArrow 0 -", "3: LeftArrow 0 -", "4: Z 90 Z", "5: Enter 13 -", "6: D7 55 7",
      "echoed: x X, 6 keys before it", "          here"], 0),
]

# the keys pressed one at a time while a program of ENDINGS runs (Console.ReadKey)
PRESSES = {"xkeys": [ord("a"), cpctest.K_UP, cpctest.K_LEFT, ord("Z"), 13, ord("7"), ord("q"), ord("x")]}

# sources lcs must refuse: (source, the line, a part of what it says)
REFUSED = [
    ("int x = \"text\";\n", 1, "is a string, and an int is needed"),
    ("int x = 5;\nint x = 6;\n", 2, "x is declared already"),
    ("Console.WriteLine(y);\n", 1, "the name y does not exist here"),
    ("string s = \"a\";\ns.Frobnicate();\n", 2, "has no method Frobnicate"),
    ("decimal d = 1.5m + 2.5;\n", 1, "on a decimal and a double: C# wants a cast"),
    ("int big = 5000000000;\n", 1, "is a long, and an int is needed"),
    ("double d = 1.5;\nint n = d;\n", 2, "a cast would do it"),
    ("double e = 1e30;\nlong l = (long)1e30;\n", 2, "does not fit in a long"),
    ("byte b = 300;\n", 1, "is an int, and a byte is needed"),
    ("int i = 5;\nbyte b = i;\n", 2, "a cast would do it"),
    ("ulong u = 5;\nint i = -1;\nConsole.WriteLine(u + i);\n", 3, "has no type to give its result"),
    ("class A { }\nclass B { }\nclass P { static void Main() { A a = new A(); B b = (B)a; } }\n", 3, "can never be"),
    ("class A { public abstract void F(); }\n", 1, "must be abstract too"),
    ("abstract class A { }\nclass P { static void Main() { var a = new A(); } }\n", 2, "is abstract"),
    ("class A { public void F(int n) { } }\nclass P { static void Main() { new A().F(\"x\"); } }\n", 2, "does not take (string)"),
    ("class A { public override void G() { } }\n", 1, "overrides nothing"),
    ("try { } catch (string s) { }\n", 1, "catch takes a class of exceptions"),
    ("throw new object();\n", 1, "throw takes an exception"),
    ("interface I { void F(); }\nclass A : I { }\nclass P { static void Main() { } }\n", 2, "has no method F"),
    ("interface I { }\nclass P { static void Main() { var i = new I(); } }\n", 2, "is an interface"),
    ("var f = (int x) => x + 1;\n", 1, "a lambda needs to know what it is to be"),
    ("var p = new P();\nbool b = p == p;\nstruct P { public int X; }\n", 2, "needs an operator == of its own"),
    ("Point p = null;\nstruct Point { }\n", 1, "the value of p is a null, and a Point is needed"),
    ("Action a = () => { };\na += () => { };\n", 2, "+= on a delegate"),
    ("var t = (1, 2, 3, 4, 5, 6);\n", 1, "a tuple of 6 parts is not supported"),
    ("static IEnumerable<int> F() { yield return 1; }\nF();\n", 1, "yield is not supported"),
    ("int x = 1;\nswitch (x) { case 1: goto done; }\ndone: x = 2;\n", 2, "goto is not supported"),
    ("using System.Runtime.InteropServices;\nC.f(new List<int>());\n"
     "static class C { [DllImport(\"libc\")] public static extern short f(List<int> l); }\n", 3,
     "an extern method takes numbers of up to 32 bits"),
    ("int[,] grid = new int[2, 2];\n", 1, "several dimensions"),
    ("if (1) { }\n", 1, "must be a bool"),
    ("int x = 10 / 0;\n", 1, "division by the constant zero"),
    ("string s = null;\nint n = s;\n", 2, "is a string, and an int is needed"),
    ("Console.WriteLine(\"unfinished);\n", 1, "does not end on its line"),
    ("class P { static void Main() { } }\nclass Q { static void Main() { } }\n", 2, "more than one Main"),
    ("class A { }\n", 0, "no Main"),
    ("int? n = 5;\nint m = n;\n", 2, "the value of m is an int?, and an int is needed"),
    ("foreach (var x in 5) { }\n", 1, "foreach goes through"),
    ("int a = 1;\na.b = 2;\n", 2, "has no member b"),
    ("void F<T>(T x) { }\nF(1);\n", 1, "a generic function inside a method is not supported"),
    ("byte b = (byte)300;\n", 1, "does not fit in a byte"),
]


def check(what, ok):
    global bad
    print("%s %s" % ("ok:  " if ok else "FAIL:", what))
    if not ok:
        bad += 1
    return ok


def dotnet():
    for exe in (shutil.which("dotnet"), os.path.expanduser("~/.dotnet/dotnet")):
        if exe and os.path.exists(exe):
            return exe
    return None


def typed(text):
    return re.findall(r"^// input: ?(.*)$", text, re.M)


def pages(text):
    m = re.search(r"^// pages: (\d+)", text, re.M)
    return ["--pages", m.group(1)] if m else []


def expected(exe, src):
    """What .NET writes for the program (remembered until the source changes)."""
    text = open(src).read()
    name = os.path.splitext(os.path.basename(src))[0]
    cache = os.path.join(BUILD, name + ".dotnet")
    stamp = hashlib.sha1((text + ARGS).encode()).hexdigest()
    if os.path.exists(cache):
        lines = open(cache).read().split("\n")
        if lines[0] == stamp:
            return lines[1:]
    work = os.path.join(BUILD, "dotnet", name)
    os.makedirs(work, exist_ok=True)
    shutil.copy(src, os.path.join(work, name + ".cs"))
    env = dict(os.environ, DOTNET_CLI_TELEMETRY_OPTOUT="1", DOTNET_NOLOGO="1")
    r = subprocess.run([exe, "run", name + ".cs", "--"] + ARGS.split(), cwd=work, env=env, text=True,
                       input="".join(l + "\n" for l in typed(text)), stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                       timeout=600)
    if r.returncode or "warning CS" in r.stdout:
        sys.exit("FAIL: dotnet does not take tests/cs/%s.cs as it is:\n%s%s" % (name, r.stdout, r.stderr))
    lines = r.stdout.rstrip("\n").split("\n")
    open(cache, "w").write("\n".join([stamp] + lines))
    return lines


def compile_one(src, out, text, more=()):
    r = subprocess.run(LCS + [src, "-o", out] + pages(text) + list(more), stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, text=True)
    if r.returncode:
        print("FAIL: lcs does not compile %s\n%s" % (os.path.basename(src), r.stdout))
        return None
    return r.stdout.strip().split("/")[-1]


def pager():
    src = os.path.join(BUILD, "pg.cpp")
    open(src, "w").write(PG)
    r = subprocess.run(LCC + [src, "-o", os.path.join(BUILD, "PG")], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if r.returncode:
        sys.exit("FAIL: the test's own pg.cpp does not compile:\n" + r.stdout)
    return os.path.join(BUILD, "PG")


def discs(files):
    """Copies of the boot disc with the programs on them, as many as it takes: [(disc, [names])]"""
    out, n = [], 0
    todo = list(files)
    pg = pager()
    while todo:
        n += 1
        dsk = os.path.join(BUILD, "cs%d.dsk" % n)
        shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
        cpctest.disc_remove(dsk, "FM", "NEOFETCH", "SERVICE", "HELLO", "CC", "CC1", "CC2", "CCINST.SH", "LIBC.LIB",
                            "IOSTREAM", "ERRNO.H", "FCNTL.H", "STDIO.H", "STDLIB.H", "STRING.H", "UNISTD.H")
        subprocess.run(["iDSK", dsk, "-i", pg, "-t", "2"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
        names = []
        while todo:
            size = sum(os.path.getsize(f) for f in todo[0])
            if cpctest.disc_free(dsk)[0] < size + 4096:
                break
            for f in todo[0]:
                subprocess.run(["iDSK", dsk, "-i", f, "-t", "2"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                               check=True)
            names.append(os.path.basename(todo.pop(0)[0]).lower())
        if not names:
            sys.exit("FAIL: %s does not fit on a disc" % todo[0][0])
        out.append((dsk, names))
    return out


def run(dsk, names, keys, filed=()):
    """Run the programs of a disc inside LinCPC: {name: (the lines it wrote, exit status, seconds)}
    filed: the ones whose output goes to a file, which is then read a page at a time."""
    s = cctest.login(dsk)
    out = {}
    if any(n in filed for n in names):
        s.line("cp /media/fd0/pg /usr/bin/pg; chmod 755 /usr/bin/pg")
        s.frames(300)
    for n in names:
        s.line("cp /media/fd0/%s /usr/bin/%s; chmod 755 /usr/bin/%s" % (n, n, n))
        s.frames(300)
        if os.path.exists(os.path.join(BUILD, n.upper() + ".1")):
            s.line("cp /media/fd0/%s.1 /usr/bin/%s.1; chmod 755 /usr/bin/%s.1" % (n, n, n))
            s.frames(300)
        s.line("clear; %s %s%s; echo rc=$?" % (n, ARGS, " > /tmp/o" if n in filed else ""))
        for text in keys.get(n, []):
            s.settle()
            s.line(text)
        for code in PRESSES.get(n, []):
            s.settle()
            s.press(code)
        t = 0
        while not any(l.startswith("rc=") for l in s.screen()) and t < 15000:
            s.frames(10)
            t += 10
        s.frames(10)
        rows = [l.rstrip() for l in s.screen()]
        at = next((i for i, l in enumerate(rows) if l.startswith("rc=")), None)
        rc = None if at is None else int(rows[at][3:] or -1)
        lines = rows[1:] if at is None else rows[1:at]
        if n in filed and at is not None:
            lines, said = [], rows[1 + len(keys.get(n, [])):at]    # (what it wrote beside its output: errors)
            while len(lines) < 2000:
                s.line("clear; pg /tmp/o %d" % len(lines))
                w = 0
                while not any(l.startswith("=") for l in s.screen()) and w < 3000:
                    s.frames(10)
                    w += 10
                s.frames(10)
                page = [l.rstrip("\n") for l in s.screen()]
                for l in page:
                    if l.startswith(">"):
                        lines.append(l[1:79])
                    elif l.startswith("+") and lines:   # (the piece before filled its row: blanks at its end count)
                        lines[-1] += " " * (-len(lines[-1]) % 78) + l[1:79]
                lines = [l.rstrip() for l in lines[:-1]] + lines[-1:]
                if not any(l.startswith("=more") for l in page):
                    break
            lines = [l.rstrip() for l in lines] + said
            s.line("rm /tmp/o")
            s.frames(60)
        out[n] = (lines, rc, t / 50.0)
        s.line("rm /usr/bin/%s /usr/bin/%s.1" % (n, n))
        s.frames(80)
    return out


def main():
    os.makedirs(BUILD, exist_ok=True)
    only = sys.argv[1:]
    exe = dotnet()
    want, keys, files, status, filed = {}, {}, [], {}, set()
    for src in sorted(glob.glob(os.path.join(ROOT, "tests", "cs", "*.cs"))):
        name = os.path.splitext(os.path.basename(src))[0]
        if only and name not in only:
            continue
        text = open(src).read()
        out = os.path.join(BUILD, name.upper())
        for old in (out, out + ".1"):
            if os.path.exists(old):
                os.remove(old)
        said = compile_one(src, out, text)
        if said is None:
            global bad
            bad += 1
            continue
        print("built %s" % said)
        keys[name] = typed(text)
        long = "// long output" in text or not exe
        if exe:
            lines = expected(exe, src)
            long = long or len(lines) + len(keys[name]) > 21 or any(len(l) > 78 for l in lines)
            if any(len(l) > (230 if long else 78) for l in lines):
                sys.exit("FAIL: tests/cs/%s.cs writes a line that is too long for this test: make it shorter" % name)
            # (on the screen what is typed is seen too, in front; in a file it is not)
            want[name] = ([] if long else keys[name]) + [l.rstrip() for l in lines]
        if long:
            filed.add(name)
        status[name] = 0
        files.append([out] + ([out + ".1"] if os.path.exists(out + ".1") else []))
        if name in STRESS:              # the same program, collecting before every allocation
            twin = name[:6] + "gc"
            out = os.path.join(BUILD, twin.upper())
            if compile_one(src, out, text, ["--gc-stress"]) is None:
                bad += 1
                continue
            if name in want:
                want[twin] = want[name]
            if long:
                filed.add(twin)
            keys[twin], status[twin] = keys[name], 0
            files.append([out] + ([out + ".1"] if os.path.exists(out + ".1") else []))
    if not exe:
        print("no dotnet on this PC: the programs are compiled and run, and what they write is not compared")
    for name, source, lines, rc in ENDINGS:
        if only and name not in only:
            continue
        src = os.path.join(BUILD, name + ".cs")
        open(src, "w").write(source)
        out = os.path.join(BUILD, name.upper())
        if compile_one(src, out, source) is None:
            bad += 1
            continue
        want[name], status[name], keys[name] = [l[i:i + 80] for l in lines for i in range(0, len(l), 80)], rc, []
        files.append([out])
    for dsk, names in discs(files):
        got = run(dsk, names, keys, filed)
        for n in names:
            lines, rc, secs = got[n]
            ok = rc == status[n] and (n not in want or lines == want[n])
            check("%s%s (%d lines, %.1f s on the CPC)" % (n, "" if n in want else ", not compared", len(lines), secs), ok)
            if not ok:
                print("      ended with %s, expected %s" % (rc, status[n]))
                for a, b in zip(want.get(n, lines) + [None] * 30, lines + [None] * 30):
                    if a != b:
                        print("      expected: %r\n      LinCPC:   %r" % (a, b))
                        break
                for l in lines:
                    print("      | " + l)
    if not only:
        wrong = []
        for k, (source, line, part) in enumerate(REFUSED):
            src = os.path.join(BUILD, "refused.cs")
            open(src, "w").write(source)
            r = subprocess.run(LCS + [src, "-o", os.path.join(BUILD, "REFUSED")], stdout=subprocess.PIPE,
                               stderr=subprocess.STDOUT, text=True)
            where = "refused.cs(%d): error: " % line if line else "refused.cs: error: "
            if r.returncode != 1 or not r.stdout.startswith(where) or part not in r.stdout:
                wrong.append("      %r\n      expected %s...%s...\n      lcs said: %s" % (source, where, part, r.stdout.strip()))
        check("lcs refuses %d wrong or unsupported sources, with the line and the reason" % len(REFUSED), not wrong)
        for w in wrong:
            print(w)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
