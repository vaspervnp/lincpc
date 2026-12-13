#!/usr/bin/env python3
"""Test cdb, the debugger (sdk/code/cdb.cpp), inside LinCPC in the headless emulator.

    python3 tests/cdb.py                (or: make test-cdb)

Three programs, each with its map, and a session of cdb for each, typed
command by command; what cdb answers must hold certain lines:

    demo        C++, one part (tools/lcc.py): breakpoints at a function and
                at a line, run, next, step into a recursion, finish, bt, up
                and down, print of a local, an argument, *p, p->y, a global
                array, info locals, list, cont to the end
    demop       the same source in three parts: breakpoints in two of them,
                globals in private memory, bt through the calls between parts
    shop        C# (tools/lcs.py): a breakpoint at a line of the .cs file, step
                into a method, the fields of an object, a C# int (32 bits),
                finish

It wants an emulator with a RAM expansion: CPCEMU_DIR=build/cpcemu576.
"""
import os, re, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
BUILD = os.path.join(ROOT, "build", "cdbtest")
bad = 0

DEMO = r"""#include <stdio.h>

struct Point { int x, y; };
int counter;
Point origin;
char name[8] = "abc";

int work(int n, Point *p)
{
    int doubled = n * 2;
    counter += doubled + p->x;
    return counter;
}

int depth(int n)
{
    if (n == 0)
        return 0;
    return depth(n - 1) + 1;
}

int main()
{
    int i;
    origin.x = 5;
    origin.y = 7;
    for (i = 1; i <= 3; i++)
        work(i, &origin);
    printf("counter %d depth %d\n", counter, depth(3));
    return 0;
}
"""

SHOP = r"""using System;

var cart = new Cart("Ann");
for (int i = 1; i <= 3; i++)
    cart.Add(i * 10);
Console.WriteLine($"{cart.Owner}: {cart.Total}");

class Cart
{
    public string Owner;
    public int Total;
    public Cart(string owner) { Owner = owner; }
    public void Add(int price)
    {
        int with = price + price / 10;
        Total += with;
    }
}
"""

# (command, lines its answer must hold)
DEMO_SESSION = [
    ("break work", ["Breakpoint 1 at demo.cpp:10"]),
    ("run", ["Breakpoint 1, work (n=1, p=0x", "int doubled = n * 2;"]),
    ("bt", ["#0  work (n=1, p=0x", "#1  main () at demo.cpp:28"]),
    ("next", ["counter += doubled + p->x;"]),
    ("print doubled", ["(int) 2"]),
    ("print *p", ["(Point) {x = 5, y = 7}"]),
    ("print p->y", ["(int) 7"]),
    ("print name", ["(char[8]) {97 'a', 98 'b', 99 'c', 0"]),
    ("info locals", ["n = 1", "doubled = 2"]),
    ("cont", ["Breakpoint 1, work (n=2"]),
    ("finish", ["main () at demo.cpp:28"]),
    ("print counter", ["(int) 16"]),
    ("delete 1", []),
    ("break depth", ["Breakpoint 2 at demo.cpp:17"]),
    ("cont", ["Breakpoint 2, depth (n=3) at demo.cpp:17"]),
    ("next", ["return depth(n - 1) + 1;"]),
    ("next", ["Breakpoint 2, depth (n=2) at demo.cpp:17"]),
    ("step", ["return depth(n - 1) + 1;"]),
    ("bt", ["#0  depth (n=2) at demo.cpp:19", "#1  depth (n=3) at demo.cpp:19", "#2  main () at demo.cpp:29"]),
    ("up", ["#1  depth (n=3) at demo.cpp:19"]),
    ("print n", ["(int) 3"]),
    ("down", ["#0  depth (n=2) at demo.cpp:19"]),
    ("delete 2", []),
    ("break 27", ["Breakpoint 3 at demo.cpp:27"]),
    ("info break", ["3  demo.cpp:27"]),
    ("delete 3", []),
    ("delete 3", ["cdb: no breakpoint 3"]),
    ("cont", ["counter 27 depth 3", "[demo ended with status 0]"]),
    ("list work", ["int work(int n, Point *p)", "int doubled = n * 2;"]),
    ("print n", ["The program is not running"]),
]

DEMOP_SESSION = [
    ("break depth", ["Breakpoint 1 at demo.cpp:17"]),
    ("break work", ["Breakpoint 2 at demo.cpp:10"]),
    ("run", ["Breakpoint 2, work (n=1, p=0x"]),
    ("info parts", ["3 parts", "part 2: 0x"]),
    ("print counter", ["(int) 0"]),
    ("print *p", ["(Point) {x = 5, y = 7}"]),
    ("bt", ["#0  work (n=1", "#1  main () at demo.cpp:28"]),
    ("delete 2", []),
    ("cont", ["Breakpoint 1, depth (n=3) at demo.cpp:17"]),
    ("bt", ["#0  depth (n=3) at demo.cpp:17", "#1  main () at demo.cpp:29"]),
    ("print counter", ["(int) 27"]),
    ("delete 1", []),
    ("cont", ["counter 27 depth 3", "[demop ended with status 0]"]),
]

SHOP_SESSION = [
    ("break 5", ["Breakpoint 1 at shop.cs:5"]),
    ("run", ["Breakpoint 1, Program__Main", "cart.Add(i * 10);"]),
    ("step", ["Cart::Add (price=10) at shop.cs:15"]),
    ("next", ["Total += with;"]),
    ("print with", ["(long) 11"]),
    ("print *this", ["(Cart) {Owner = 0x", '"Ann", Total = 0}']),
    ("bt", ["#0  Cart::Add (price=10) at shop.cs:16", "#1  Program__Main"]),
    ("finish", ["Program__Main", "at shop.cs:5"]),
    ("delete 1", []),
    ("cont", ["Ann: 66", "[shop ended with status 0]"]),
]


def check(what, ok, show=None):
    global bad
    print("%s %s" % ("ok:  " if ok else "FAIL:", what))
    if not ok:
        bad += 1
        if show:
            print(show() if callable(show) else show)
    return ok


def answer(s, cmd, frames=8000):
    """Type cmd and wait for the next prompt: the rows between the command and that prompt."""
    s.line(cmd, settle=0)
    echo = "(cdb) " + cmd
    rows = []
    for _ in range(0, frames, 10):
        s.frames(10)
        rows = [r.rstrip() for r in s.screen()]
        ends = [i for i, r in enumerate(rows) if r == "(cdb)"]
        starts = [i for i, r in enumerate(rows) if r == echo]
        if ends and starts and ends[-1] > starts[-1]:
            s.frames(20)
            rows = [r.rstrip() for r in s.screen()]
            ends = [i for i, r in enumerate(rows) if r == "(cdb)"]
            starts = [i for i, r in enumerate(rows) if r == echo]
            if ends and starts and ends[-1] > starts[-1]:
                return rows[starts[-1] + 1:ends[-1]]
    return rows


def session(s, prog, steps):
    s.line("clear; cdb %s" % prog, settle=0)
    s.wait_for("(cdb)", frames=3000)
    s.frames(20)
    for cmd, want in steps:
        got = answer(s, cmd)
        text = "\n".join(got)
        missing = [w for w in want if w not in text]
        check("%s: %s%s" % (prog, cmd, (" -> " + want[0]) if want else ""), not missing,
              lambda: "missing %r in:\n%s" % (missing, text))
    s.line("quit", settle=0)
    s.wait_for("root@lincpc", frames=1500)
    s.frames(30)


def main():
    import cpctest
    import cc as cctest
    os.makedirs(BUILD, exist_ok=True)
    work = tempfile.mkdtemp(prefix="cdbtest")
    try:
        open(os.path.join(work, "demo.cpp"), "w").write(DEMO)
        open(os.path.join(work, "shop.cs"), "w").write(SHOP)
        for cmd in (["lcc.py", "demo.cpp", "-o", "DEMO"], ["lcc.py", "demo.cpp", "-o", "DEMOP", "--split", "60",
                    "--pages", "8"], ["lcs.py", "shop.cs", "-o", "SHOP"]):
            r = subprocess.run([sys.executable, os.path.join(ROOT, "tools", cmd[0])] + cmd[1:], cwd=work,
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            if r.returncode:
                sys.exit("FAIL: %s:\n%s" % (" ".join(cmd), r.stdout))
        check("demop is in three parts", "P 2" in open(os.path.join(work, "DEMOP.map")).read())
        for f in ("demo.cpp", "shop.cs"):
            subprocess.run([sys.executable, os.path.join(ROOT, "tools", "cpmtext.py"), os.path.join(work, f),
                            "-d", work], check=True, stdout=subprocess.DEVNULL)
        shutil.copy(os.path.join(ROOT, "build", "code", "CDB"), os.path.join(work, "CDB"))
        dsk = os.path.join(BUILD, "cdb.dsk")
        shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
        cpctest.disc_remove(dsk, "FM", "CC", "CC1", "CC2", "LIBC.LIB", "NEOFETCH", "SERVICE")
        for f in ("DEMO", "DEMO.map", "DEMOP", "DEMOP.map", "SHOP", "SHOP.map", "DEMO.CPP", "SHOP.CS", "CDB"):
            subprocess.run(["iDSK", dsk, "-i", os.path.join(work, f), "-t", "2"], check=True,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        if cpctest.disc_free(dsk)[0] < 0:
            sys.exit("FAIL: the test disc is full")
        s = cctest.login(dsk)
        s.line("mkdir /root/d; cd /root/d; cp /media/fd0/cdb /usr/bin/cdb"); s.settle()
        for f in ("demo", "demop", "shop"):
            s.line("cp /media/fd0/%s %s; cp /media/fd0/%s.map %s.map" % (f, f, f, f)); s.settle()
        s.line("cp /media/fd0/demo.cpp demo.cpp; cp /media/fd0/shop.cs shop.cs"); s.settle()
        s.line("chmod 755 /usr/bin/cdb demo demop shop"); s.settle()
        session(s, "demo", DEMO_SESSION)
        session(s, "demop", DEMOP_SESSION)
        session(s, "shop", SHOP_SESSION)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print("cdb: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
