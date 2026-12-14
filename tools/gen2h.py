#!/usr/bin/env python3
"""The numbers of Let's Go for Vrouves' data files for C++: sdk/vrouves/Gen.cs (made by tools/vrouves.py)
as #defines, Class_Name for each const of a static class (vrouves2, the C++ version: plan item 66).

    tools/gen2h.py sdk/vrouves/Gen.cs -o build/vrouves2/gen.h
"""
import re, sys


def main():
    src, out = sys.argv[1], sys.argv[sys.argv.index("-o") + 1]
    lines = ["/* made by tools/gen2h.py from %s: do not edit */" % src.split("/")[-1]]
    cls = None
    for l in open(src):
        m = re.match(r"\s*static class (\w+)", l)
        if m:
            cls = m.group(1)
            continue
        m = re.match(r"\s*public const int (\w+) = (-?\d+);", l)
        if m and cls:
            lines.append("#define %s_%s %s" % (cls, m.group(1), m.group(2)))
    open(out, "w").write("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
