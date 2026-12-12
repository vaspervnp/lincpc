#!/usr/bin/env python3
"""lcs - a C# compiler for LinCPC programs.

    tools/lcs.py prog.cs [-o PROG] [--pages N] [--stack N] [--cpp FILE] [-S]

It runs on the PC and writes a LinCPC executable (format LX), as tools/lcc.py
does for C++: the C# source is checked and turned into C++ (tools/cs), and
lcc.py compiles that, together with the runtime in sdk/cs/csrt.cpp, to Z80
code. Nothing is interpreted on the CPC and there is no .NET there.

    --pages N   the program's private memory, in pages of 256 bytes: its heap
                and its stack (24 if nothing is said; all programs that run
                share 64)
    --stack N   bytes of that the heap leaves to the stack (512)
    --cpp FILE  keep the C++ that was made
    -S          keep the assembler as well (PROG.s)
    --gc-stress for the tests of lcs itself: the program collects its garbage
                before every allocation and spoils what it frees, so that a
                reference the collector does not see cannot go unnoticed

What it compiles of C# and of .NET's library, and what not yet, is in
docs/CSHARP.md.
"""
import argparse, os, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cs.lex import CsError
from cs.parse import parse
from cs.gen import Gen


PRELUDE = os.path.join(ROOT, "sdk", "cs", "prelude.cs")


def translate(path, reserve=512, stress=False, checks=True):
    """The C# file at path as C++ text."""
    try:
        text = open(path, encoding="utf-8-sig").read()
    except (OSError, UnicodeDecodeError) as e:
        raise CsError("cannot read the file: %s" % e, 0, path)
    lib = parse(open(PRELUDE, encoding="utf-8").read(), PRELUDE)        # the library's classes written in C#
    return Gen(parse(text, path), path, reserve, stress, lib=lib, lib_path=PRELUDE, checks=checks).run()


def main():
    ap = argparse.ArgumentParser(description="C# compiler for LinCPC")
    ap.add_argument("source")
    ap.add_argument("-o", dest="out")
    ap.add_argument("--pages", type=int, default=24)
    ap.add_argument("--stack", type=int, default=512)
    ap.add_argument("--cpp")
    ap.add_argument("-S", action="store_true")
    ap.add_argument("--unchecked", action="store_true")
    ap.add_argument("--gc-stress", action="store_true", help=argparse.SUPPRESS)
    a = ap.parse_args()
    out = a.out or os.path.splitext(os.path.basename(a.source))[0].upper()
    try:
        cpp = translate(a.source, a.stack, a.gc_stress, not a.unchecked)
    except CsError as e:
        where = "%s(%d)" % (os.path.basename(e.path or a.source), e.line) if e.line else os.path.basename(e.path or a.source)
        sys.exit("%s: error: %s" % (where, e.msg))
    with tempfile.TemporaryDirectory() as tmp:
        src = a.cpp or os.path.join(tmp, os.path.splitext(os.path.basename(a.source))[0] + ".cpp")
        open(src, "w").write(cpp)
        cmd = [sys.executable, os.path.join(ROOT, "tools", "lcc.py"), src, "-o", out, "--pages", str(a.pages),
               "-I", os.path.join(ROOT, "sdk", "cs")] + (["-S"] if a.S else [])
        r = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        if r.returncode:
            keep = os.path.splitext(out)[0] + ".lcs.cpp"
            open(keep, "w").write(cpp)
            sys.exit("lcs: the C++ compiler did not take what lcs made of %s. That is a fault of lcs, not of the "
                     "program;\nthe C++ is kept in %s. It said:\n%s" % (os.path.basename(a.source), keep, r.stdout.strip()))
        print(r.stdout.strip().split("\n")[-1])


if __name__ == "__main__":
    main()
