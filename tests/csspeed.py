#!/usr/bin/env python3
"""How fast C# arrays and collections are on the CPC (plan item 43; docs/CSHARP.md, section 8).

    python3 tests/csspeed.py            (or: make test-csspeed)

Two C# programs (each with a heap of its own: 8 to 9K) do what item 43 is about: array elements written and read, a string's characters,
List<int> (Add, list[i], foreach, Sort), Array.Sort, Dictionary<int, int>, and LINQ (Where, Select,
Sum, OrderBy). It prints what it computed and how long each part took (Stopwatch). What it
computed must be what .NET computes on the PC (dotnet run, as tests/cs.py does); the times are
printed as a table, per operation, for the documentation.
"""
import os, re, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
BUILD = os.path.join(ROOT, "build", "csspeed")
DOTNET = os.path.expanduser("~/.dotnet/dotnet")
bad = 0

PROGS = [r"""
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Linq;

var watch = new Stopwatch();
var times = new List<string>();
void Took(string what, int n)
{
    watch.Stop();
    times.Add($"time {what} {watch.ElapsedMilliseconds} {n}");
    watch.Reset();
}

int seed = 12345;
int Next()                              // the same numbers on the CPC and on the PC
{
    seed = (seed * 1103 + 12345) % 30011;
    return seed;
}

var a = new int[500];
watch.Start();
for (int i = 0; i < a.Length; i++)
    a[i] = i * 3;
Took("a[i]=", 500);
watch.Start();
int sum = 0;
for (int i = 0; i < a.Length; i++)
    sum += a[i];
Took("+=a[i]", 500);
Console.WriteLine($"array {sum}");
a = null;                               // (a program has 8 to 9K of heap: each part lets go of its own)

string s = new string('x', 100) + "the quick brown fox jumps over the lazy dog" + new string('y', 157);
watch.Start();
int vowels = 0;
for (int i = 0; i < s.Length; i++)
    if (s[i] == 'o' || s[i] == 'u')
        vowels++;
Took("s[i]", 300);
Console.WriteLine($"string {vowels}");

var vals = new int[200];
for (int i = 0; i < vals.Length; i++)
    vals[i] = Next();
var list = new List<int>();
watch.Start();
for (int i = 0; i < 200; i++)
    list.Add(vals[i]);
Took("list.Add", 200);
vals = null;
watch.Start();
int ls = 0;
for (int i = 0; i < list.Count; i++)
    ls += list[i];
Took("list[i]", 200);
watch.Start();
foreach (int v in list)
    ls -= v;
Took("foreach", 200);
watch.Start();
list.Sort();
Took("list.Sort", 1);
Console.WriteLine($"list {ls} {list[0]} {list[100]} {list[199]}");

var arr = new int[200];
for (int i = 0; i < arr.Length; i++)
    arr[i] = Next();
watch.Start();
Array.Sort(arr);
Took("Array.Sort", 1);
Console.WriteLine($"sorted {arr[0]} {arr[50]} {arr[199]}");
arr = null;

foreach (string t in times)
    Console.WriteLine(t);
""", r"""
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Linq;

var watch = new Stopwatch();
var times = new List<string>();
void Took(string what, int n)
{
    watch.Stop();
    times.Add($"time {what} {watch.ElapsedMilliseconds} {n}");
    watch.Reset();
}

int seed = 12345;
int Next()                              // the same numbers on the CPC and on the PC
{
    seed = (seed * 1103 + 12345) % 30011;
    return seed;
}

var list = new List<int>();             // the list of the first program, made again
for (int i = 0; i < 400; i++)
    Next();                             // (past the numbers the first program used before it)
for (int i = 0; i < 200; i++)
    list.Add(Next());
watch.Start();
int linq = list.Where(x => x % 3 == 0).Select(x => x / 3).Sum();
Took("Where.Select.Sum", 1);
var few = list.Take(100).Select(x => x % 977).ToList();
watch.Start();
var ordered = few.OrderBy(x => x).ToList();
Took("OrderBy", 1);
Console.WriteLine($"linq {linq} {ordered[0]} {ordered[50]} {ordered[99]}");

var d = new Dictionary<int, int>();
var keys = new int[100];
for (int i = 0; i < 100; i++)
    keys[i] = Next();
watch.Start();
for (int i = 0; i < 100; i++)
    d[keys[i]] = i;
Took("dict.add", 100);
int found = 0;
watch.Start();
for (int i = 0; i < 100; i++)
    if (d.ContainsKey(keys[99 - i]))
        found++;
Took("dict.find", 100);
Console.WriteLine($"dict {d.Count} {found}");


foreach (string t in times)
    Console.WriteLine(t);
"""]


def check(what, ok, show=None):
    global bad
    print("%s %s" % ("ok:  " if ok else "FAIL:", what))
    if not ok:
        bad += 1
        if show:
            print(show() if callable(show) else show)
    return ok


def run():
    import cpctest
    import cc as cctest
    work = tempfile.mkdtemp(prefix="csspeed")
    try:
        dsk = os.path.join(BUILD, "speed.dsk")
        shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
        cpctest.disc_remove(dsk, "FM", "NEOFETCH", "SERVICE", "LINPK")
        wants = []
        for n, prog in enumerate(PROGS):
            d = os.path.join(work, "p%d" % n)
            os.makedirs(d)
            open(os.path.join(d, "speed.cs"), "w").write(prog)
            r = subprocess.run([sys.executable, os.path.join(ROOT, "tools", "lcs.py"), "speed.cs", "-o", "SPEED%d" % n,
                                "--pages", "48"] + (["--fast"] if "--fast" in sys.argv[1:] else []),
                               cwd=d, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            print(r.stdout.strip().splitlines()[-1])
            if r.returncode:
                check("lcs compiles it", False, r.stdout)
                return
            want = None
            if os.path.exists(DOTNET):
                o = subprocess.run([DOTNET, "run", "speed.cs"], cwd=d, stdout=subprocess.PIPE,
                                   stderr=subprocess.STDOUT, text=True)
                want = [l for l in o.stdout.splitlines() if l and not l.startswith("time ")]
            wants.append(want)
            subprocess.run(["iDSK", dsk, "-i", os.path.join(d, "SPEED%d" % n), "-t", "2"], check=True,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        s = cctest.login(dsk)
        print("times on the CPC (%s):" % ("--fast" if "--fast" in sys.argv[1:] else "as lcs builds it"))
        for n in range(len(PROGS)):
            cctest.until(s, "cp /media/fd0/speed%d /usr/bin/speed%d; chmod 755 /usr/bin/speed%d" % (n, n, n), "cp%d" % n)
            s.line("clear; speed%d > /tmp/s.out; echo mark_%d=$?" % (n, n), settle=0)
            ok = s.wait_for("mark_%d=0" % n, frames=60000, step=200)
            s.line("clear; cat /tmp/s.out", settle=0)
            s.frames(300)
            lines = [l.strip() for l in s.text().splitlines()]
            got = [l for l in lines if re.match(r"(array|string|list|sorted|dict|linq) ", l)]
            check("program %d ran" % (n + 1), ok, s.text)
            if wants[n] is not None:
                check("what it computed is what .NET computes", got == wants[n],
                      lambda: "got  %s\nwant %s" % (got, wants[n]))
            for l in lines:
                w = l.split()
                if len(w) == 4 and w[0] == "time":
                    ms, k = int(w[2]), int(w[3])
                    print("  %-17s %7d ms for %3d: %8.2f ms each" % (w[1], ms, k, ms / k))
            s.line("clear; rm /usr/bin/speed%d" % n, settle=0)
            s.frames(100)
    finally:
        shutil.rmtree(work, ignore_errors=True)


def main():
    os.makedirs(BUILD, exist_ok=True)
    run()
    print("csspeed: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
