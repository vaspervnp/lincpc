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

Five of them run a second time as lcs --gc-stress builds them (names ending
in "gc"): the program then collects its garbage before every single
allocation and spoils what it frees. A reference the collector fails to
see - a value that waits in a place it does not look at - would change
what the program writes.

Then come the things only LinCPC can be asked: programs that end with an
exception nobody catches (what .NET writes about it and how it ends differ
by system, so what is expected is written down here), and sources lcs must
refuse, with the line and the reason.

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
]

# sources lcs must refuse: (source, the line, a part of what it says)
REFUSED = [
    ("int x = \"text\";\n", 1, "is a string, and an int is needed"),
    ("int x = 5;\nint x = 6;\n", 2, "x is declared already"),
    ("Console.WriteLine(y);\n", 1, "the name y does not exist here"),
    ("string s = \"a\";\ns.Frobnicate();\n", 2, "has no method Frobnicate"),
    ("long big = 1;\n", 1, "long is 64 bits"),
    ("double d = 1.5;\n", 1, "numbers with a fraction"),
    ("byte b = 300;\n", 1, "is an int, and a byte is needed"),
    ("int i = 5;\nbyte b = i;\n", 2, "a cast would do it"),
    ("uint u = 5;\nint i = -1;\nConsole.WriteLine(u + i);\n", 3, "would give a long"),
    ("class A { }\nclass B { }\nclass P { static void Main() { A a = new A(); B b = (B)a; } }\n", 3, "can never be"),
    ("class A { public abstract void F(); }\n", 1, "must be abstract too"),
    ("abstract class A { }\nclass P { static void Main() { var a = new A(); } }\n", 2, "is abstract"),
    ("class A { public void F(int n) { } }\nclass P { static void Main() { new A().F(\"x\"); } }\n", 2, "does not take (string)"),
    ("class A { public override void G() { } }\n", 1, "overrides nothing"),
    ("try { } catch { }\n", 1, "try and catch are not supported yet"),
    ("var f = (int x) => x + 1;\n", 1, "lambdas are not supported yet"),
    ("interface I { }\n", 1, "interfaces are not supported yet"),
    ("struct S { }\n", 1, "structs are not supported yet"),
    ("int[,] grid = new int[2, 2];\n", 1, "several dimensions"),
    ("if (1) { }\n", 1, "must be a bool"),
    ("int x = 10 / 0;\n", 1, "division by the constant zero"),
    ("string s = null;\nint n = s;\n", 2, "is a string, and an int is needed"),
    ("Console.WriteLine(\"unfinished);\n", 1, "does not end on its line"),
    ("class P { static void Main() { } }\nclass Q { static void Main() { } }\n", 2, "more than one Main"),
    ("class A { }\n", 0, "no Main"),
    ("object o = 5;\n", 1, "boxing"),
    ("foreach (var x in 5) { }\n", 1, "foreach goes through"),
    ("int a = 1;\na.b = 2;\n", 2, "has no member b"),
    ("void F() { }\n", 1, "functions inside a method are not supported"),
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


def discs(files):
    """Copies of the boot disc with the programs on them, as many as it takes: [(disc, [names])]"""
    out, n = [], 0
    todo = list(files)
    while todo:
        n += 1
        dsk = os.path.join(BUILD, "cs%d.dsk" % n)
        shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
        cpctest.disc_remove(dsk, "FM", "NEOFETCH", "SERVICE", "HELLO", "CC", "CC1", "CC2")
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


def run(dsk, names, keys):
    """Run the programs of a disc inside LinCPC: {name: (the lines it wrote, exit status, seconds)}"""
    s = cctest.login(dsk)
    out = {}
    for n in names:
        s.line("cp /media/fd0/%s /usr/bin/%s; chmod 755 /usr/bin/%s" % (n, n, n))
        s.frames(300)
        if os.path.exists(os.path.join(BUILD, n.upper() + ".1")):
            s.line("cp /media/fd0/%s.1 /usr/bin/%s.1; chmod 755 /usr/bin/%s.1" % (n, n, n))
            s.frames(300)
        s.line("clear; %s %s; echo rc=$?" % (n, ARGS))
        for text in keys.get(n, []):
            s.settle()
            s.line(text)
        t = 0
        while not any(l.startswith("rc=") for l in s.screen()) and t < 15000:
            s.frames(10)
            t += 10
        s.frames(10)
        rows = [l.rstrip() for l in s.screen()]
        at = next((i for i, l in enumerate(rows) if l.startswith("rc=")), None)
        if at is None:
            out[n] = (rows[1:], None, t / 50.0)
        else:
            out[n] = (rows[1:at], int(rows[at][3:] or -1), t / 50.0)
        s.line("rm /usr/bin/%s /usr/bin/%s.1" % (n, n))
        s.frames(80)
    return out


def main():
    os.makedirs(BUILD, exist_ok=True)
    only = sys.argv[1:]
    exe = dotnet()
    want, keys, files, status = {}, {}, [], {}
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
        if exe:
            lines = expected(exe, src)
            if len(lines) + len(keys[name]) > 21 or any(len(l) > 79 for l in lines):
                sys.exit("FAIL: tests/cs/%s.cs writes more than a screen shows (21 lines of 79): make it less" % name)
            want[name] = keys[name] + [l.rstrip() for l in lines]   # (what is typed is seen on the screen, in front)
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
        got = run(dsk, names, keys)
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
