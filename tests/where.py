#!/usr/bin/env python3
"""Test the maps of programs and where: a program that fails says where, in its own lines.

    python3 tests/where.py              (or: make test-where)

One C++ program, built four ways, and one C# program, built two ways, run
in the headless emulator:

    lcc         tools/lcc.py, one part
    lcc parts   tools/lcc.py --split: the same program in two parts, so that
                the trace goes through a call from one part into another
    cc          the compiler of LinCPC (its three stages built for the PC)
    lcs         tools/lcs.py, C#
    csc         the C# compiler of LinCPC (built for the PC), then cc

The C++ program calls stacktrace() (from a function without arguments or
variables, which must be in the trace all the same) and then recurses until
"Stack overflow."; the C# program throws an exception that nobody catches. What
each writes after that ("   at 0:01A3 ...") is turned into lines by
tools/where.py with the map the compiler wrote beside the program, and they
must be the lines that the comments of the source name (// HERE ...). The
C# lines are lines of the .cs file, not of the C++ made of it.

sdk/code/where.cpp, the same tool for LinCPC, must say what tools/where.py
says: built with g++ on the PC for every map, and as LinCPC runs it, for one.

It wants an emulator with a RAM expansion: CPCEMU_DIR=build/cpcemu576.
"""
import os, re, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
BUILD = os.path.join(ROOT, "build", "where")
bad = 0

CPP = r"""#include <stdio.h>
#include <unistd.h>

int depth(int n)
{
    int pad[20];
    pad[0] = n;                     // FIRST
    if (n == 0)
        return 0;
    return depth(n + 1) + pad[0];   // RECURSE
}

void note()                         // (no arguments, no variables: it gets a frame all the same)
{
    stacktrace();                   // HERE
}

void show(int k)
{
    printf("k=%d\n", k);
    note();                         // NOTE
}

int main()
{
    int k = 3;
    stackguard();
    show(k);                        // CALL
    printf("%d\n", depth(1));       // DEEP
    return 0;
}
"""

CS = r"""using System;

var stock = new Stock();
stock.Take(3);
Console.WriteLine($"left: {stock.Count}");
stock.Take(10);                     // CALL
Console.WriteLine("not reached");

class Stock
{
    public int Count { get; private set; } = 5;
    public bool Enough(int n) => n <= Count;                                         // ARROW
    public void Take(int n)
    {
        if (!Enough(n))
            throw new InvalidOperationException($"only {Count} left, {n} wanted");     // THROW
        Count -= n;
    }
}
"""


def check(what, ok, show=None):
    global bad
    print("%s %s" % ("ok:  " if ok else "FAIL:", what))
    if not ok:
        bad += 1
        if show:
            print(show() if callable(show) else show)
    return ok


def line_of(text, mark):
    return next(i for i, l in enumerate(text.split("\n"), 1) if l.rstrip().endswith("// " + mark))


def run(cmd, cwd=None):
    r = subprocess.run(cmd, cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if r.returncode:
        sys.exit("FAIL: %s:\n%s" % (" ".join(cmd), r.stdout))
    return r.stdout


def where(prog, trace):
    """tools/where.py and where.cpp (built with g++) on the "at" lines: their lines (the same, or None)."""
    a = subprocess.run([sys.executable, os.path.join(ROOT, "tools", "where.py"), prog, "-f", "-"],
                       input=trace, stdout=subprocess.PIPE, text=True).stdout
    b = subprocess.run([os.path.join(BUILD, "where"), os.path.basename(prog), "-f", "-"], input=trace,
                       cwd=os.path.dirname(prog), stdout=subprocess.PIPE, text=True).stdout
    return a.split("\n")[:-1], b.split("\n")[:-1]


def wait_row(s, mark, frames=6000):
    """Until a row of the screen starts with mark (the command line that was typed holds it too)."""
    for _ in range(0, frames, 10):
        if any(l.startswith(mark) for l in s.screen()[1:]):
            break
        s.frames(10)
    s.frames(20)


def main():
    import cpctest
    import cc as cctest
    os.makedirs(BUILD, exist_ok=True)
    work = tempfile.mkdtemp(prefix="wheretest")
    try:
        run(["g++", "-funsigned-char", "-w", "-o", os.path.join(BUILD, "where"), os.path.join(ROOT, "sdk", "code", "where.cpp")])
        open(os.path.join(work, "t.cpp"), "w").write(CPP)
        open(os.path.join(work, "throws.cs"), "w").write(CS)
        progs = {}                          # name on the disc -> (what, kind)
        run([sys.executable, os.path.join(ROOT, "tools", "lcc.py"), "t.cpp", "-o", "TL"], cwd=work)
        progs["TL"] = ("lcc", "cpp")
        run([sys.executable, os.path.join(ROOT, "tools", "lcc.py"), "t.cpp", "-o", "TP", "--split", "120"], cwd=work)
        progs["TP"] = ("lcc in parts", "cpp")
        check("lcc --split made two parts", "P 1" in open(os.path.join(work, "TP.map")).read())
        stages = cctest.host_stages()
        err = cctest.host_compile(stages, "t.cpp", "TC", work)     # (by the name the editor gives it)
        if err:
            sys.exit("FAIL: cc:\n" + err)
        progs["TC"] = ("cc", "cpp")
        run([sys.executable, os.path.join(ROOT, "tools", "lcs.py"), "throws.cs", "-o", "TS"], cwd=work)
        progs["TS"] = ("lcs", "cs")
        csc = os.path.join(BUILD, "csc")
        run(["g++", "-funsigned-char", "-w", "-o", csc, os.path.join(ROOT, "sdk", "csc", "csc.cpp")])
        run([sys.executable, os.path.join(ROOT, "tools", "mkcscrt.py"), os.path.join(ROOT, "sdk", "csc", "csrt.c"),
             "-o", os.path.join(work, "csc.rt")])
        run([csc, "throws.cs", "-c", os.path.join(work, "csc.cpp"), "-r", "csc.rt"], cwd=work)
        err = cctest.host_compile(stages, os.path.join(work, "csc.cpp"), "TK", work, ["-m", "24"])
        if err:
            sys.exit("FAIL: csc's C++ through cc:\n" + err)
        progs["TK"] = ("csc and cc", "cs")
        for n in progs:
            check("%s writes a map beside the program" % progs[n][0], os.path.exists(os.path.join(work, n + ".map")))
        for n in ("TS", "TK"):                  # a method that is "=> expression": its line is in the map too
            rows = open(os.path.join(work, n + ".map")).read().split("\n")
            names = [r[2:] for r in rows if r[:2] in ("F ", "S ")]
            mine = [str(i) for i, f in enumerate(names) if f == "throws.cs"]
            check("%s: the line of a => method is in the map" % progs[n][0],
                  any(r.split()[2:] in ([f, str(line_of(CS, "ARROW"))] for f in mine) for r in rows if r.startswith("l ")))

        # in LinCPC
        dsk = os.path.join(BUILD, "where.dsk")
        shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
        cpctest.disc_remove(dsk, "FM", "NEOFETCH", "SERVICE", "HELLO", "CC", "CC1", "CC2", "LIBC.LIB")
        files = list(progs) + ["TL.map"]
        shutil.copy(os.path.join(ROOT, "build", "code", "WHERE"), os.path.join(work, "WHERE"))
        files.append("WHERE")
        for f in files:
            run(["iDSK", dsk, "-i", os.path.join(work, f), "-t", "2"])
        s = cctest.login(dsk)
        got = {}
        for n in progs:
            lo = n.lower()
            s.line("clear; cp /media/fd0/%s /usr/bin/%s; chmod 755 /usr/bin/%s; %s; echo mark_%s_$?" % (lo, lo, lo, lo, lo),
                   settle=0)
            wait_row(s, "mark_%s_" % lo)
            rows = [l.rstrip() for l in s.screen()[1:]]
            # the "at" line may go on in the next row of the screen (80 columns)
            text, cont = [], False
            for r in rows:
                if cont and re.match(r"^[0-9a-fA-F]:[0-9a-fA-F]{4}|^[0-9a-fA-F]{1,3}\b", r) and not r.startswith("mark_"):
                    text[-1] += r
                    continue
                text.append(r)
                cont = r.lstrip().startswith("at ") and len(r) >= 79
            got[n] = (text, rows)
        # where, as LinCPC runs it, on the map of TL and the trace TL wrote
        s.line("cp /media/fd0/tl.map /usr/bin/tl.map; cp /media/fd0/where /usr/bin/where")    # (short lines)
        s.settle()
        s.line("chmod 755 /usr/bin/where; echo mark_c_$?", settle=0)
        wait_row(s, "mark_c_")
        # the addresses of TL's two "at" lines, the first few of each (the shell has no 2>)
        ats = [re.findall(r"[0-9a-fA-F]:[0-9a-fA-F]{4}", l) for l in got["TL"][0] if l.lstrip().startswith("at ")]
        addrs = [x for a in ats for x in a[:3]]
        s.line("clear; where tl %s; echo mark_w_$?" % " ".join(addrs), settle=0)
        wait_row(s, "mark_w_")
        wrows = [l.rstrip() for l in s.screen()[1:]]

        src = {"cpp": CPP, "cs": CS}
        for n, (what, kind) in progs.items():
            text, rows = got[n]
            ats = [l for l in text if l.lstrip().startswith("at ")]
            if kind == "cpp":
                check("%s: stacktrace() and Stack overflow. each write an \"at\" line" % what,
                      len(ats) == 2 and "Stack overflow." in text, lambda: "\n".join(rows))
                if len(ats) != 2:
                    continue
                a, b = where(os.path.join(work, n), ats[0] + "\n")
                want = ["t.cpp:%d: in note" % line_of(CPP, "HERE"), "t.cpp:%d: in show" % line_of(CPP, "NOTE"),
                        "t.cpp:%d: in main" % line_of(CPP, "CALL")]
                check("%s: stacktrace() is %s" % (what, ", ".join(want)), a == want, lambda: "\n".join(a))
                check("%s: where.cpp says the same" % what, a == b, lambda: "\n".join(b))
                a, b = where(os.path.join(work, n), ats[1] + "\n")
                first, rec = "t.cpp:%d: in depth" % line_of(CPP, "FIRST"), "t.cpp:%d: in depth" % line_of(CPP, "RECURSE")
                deep = "t.cpp:%d: in main" % line_of(CPP, "DEEP")
                n = len(a) - 1 - (a[-1:] == [deep])     # (the stack may be over before 16 frames: then main too)
                ok = n >= 2 and a[0] == first and all(x == rec for x in a[1:1 + n])
                check("%s: Stack overflow. at the start of depth, called from line %d %d times%s"
                      % (what, line_of(CPP, "RECURSE"), n, ", from main" if a[-1:] == [deep] else ""), ok,
                      lambda: "\n".join(a))
                check("%s: where.cpp says the same" % what, a == b, lambda: "\n".join(b))
            else:
                ok = len(ats) == 1 and any(l.startswith("Unhandled exception. System.InvalidOperationException") for l in text)
                check("%s: the exception, and an \"at\" line" % what, ok, lambda: "\n".join(rows))
                if not ok:
                    continue
                a, b = where(os.path.join(work, n), ats[0] + "\n")
                own = [l for l in a if l.startswith("throws.cs:")]
                want = ["throws.cs:%d: in" % line_of(CS, "THROW"), "throws.cs:%d: in" % line_of(CS, "CALL")]
                check("%s: the C# lines: %s" % (what, "; ".join(own)),
                      len(own) >= 2 and own[0].startswith(want[0]) and own[1].startswith(want[1]), lambda: "\n".join(a))
                check("%s: where.cpp says the same" % what, a == b, lambda: "\n".join(b))
        a, _ = where(os.path.join(work, "TL"), "   at " + " ".join(addrs) + "\n")
        i = next((k for k, l in enumerate(wrows) if l.startswith("t.cpp:")), None)
        mine = wrows[i:i + len(a)] if i is not None else []
        check("where in LinCPC: what tools/where.py says (%d lines)" % len(a), mine == a,
              lambda: "\n".join(["wanted:"] + a + ["got:"] + wrows))
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print("where: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
