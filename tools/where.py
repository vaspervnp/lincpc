#!/usr/bin/env python3
"""where - the function and line of an address of a LinCPC program, from its map.

    tools/where.py PROG 0:01a3 1:0057 ...     those addresses
    tools/where.py PROG -f FILE               the addresses of the "at" lines in FILE (- : the input)

A program that stops with an error writes where it was, as part:offset
pairs, on a line of its own after the message:

    Stack overflow.
       at 0:0084 0:00b1 0:00b1

(stacktrace() in a program writes such a line too, and so does an exception
of C# that nobody catches). The compilers write PROG.map beside the program
(the format is in tools/lcc.py, write_map), and this tool reads it:

    t.cpp:8: in depth
    t.cpp:11: in depth
    in printf (0+0109)

The first address is where the program was, the others where the functions
that called it go on. An address in a source file of the SDK (the C#
runtime, say) is written as "in cs_raise, csrt.cpp line 1102", so that
the editor `code`, which goes to the first "file:line:" of what this writes,
goes to the program's own line. The same program for LinCPC is sdk/where.
"""
import os, re, sys

ADDR = re.compile(r"\b([0-9A-Fa-f]):([0-9A-Fa-f]{4})\b")


def read_map(path):
    """-> (files [(name, not the program's)], parts {part: [(offset, kind, value)]})"""
    files, parts, cur = [], {}, None
    with open(path, encoding="latin1") as f:
        if f.readline().split()[:2] != ["LXMAP", "1"]:
            sys.exit("where: %s is not the map of a program" % path)
        for line in f:
            w = line.rstrip("\n").split(" ", 1)
            if w[0] in ("F", "S"):
                files.append((w[1], w[0] == "S"))
            elif w[0] == "P":
                cur = parts.setdefault(int(w[1]), [])
            elif w[0] == "f" and cur is not None:
                off, name = w[1].split(" ", 1)
                cur.append((int(off, 16), "f", name))
            elif w[0] == "l" and cur is not None:
                off, fi, n = w[1].split()
                cur.append((int(off, 16), "l", (int(fi), int(n))))
            elif w[0] == "e" and cur is not None:
                cur.append((int(w[1], 16), "e", None))
    return files, parts


def resolve(files, parts, part, off):
    """-> a line of text for the address part:off. It is a return address, as a rule: off - 1 is the
    call. If that is no line of the function, off is (the first address of "Stack overflow.": the
    function's start, before its first line)."""
    rows = parts.get(part) or ()

    def look(at):                           # (the rows need not be in order: cc writes the functions last)
        fo, func, lo, line = -1, None, -1, None
        for o, kind, v in rows:
            if kind == "e" and at >= o:
                return None, None               # past the end of the part
            if o <= at and kind == "f" and o >= fo:
                fo, func = o, v
            elif o <= at and kind == "l" and o >= lo:
                lo, line = o, v
        return func, (line if lo >= fo else None)     # (a line of the function before is not this one's)
    func, line = look(max(off - 1, 0))
    if func is not None and line is None:
        func, line = look(off)
    if func is None:
        return "%X+%04X is not in the map" % (part, off)
    if line is None:
        return "in %s (%X+%04X)" % (func, part, off)
    name, sdk = files[line[0]]
    if sdk:
        return "in %s, %s line %d" % (func, name, line[1])
    return "%s:%d: in %s" % (name, line[1], func)


def find_map(prog):
    for p in (prog if prog.endswith(".map") else prog + ".map", os.path.splitext(prog)[0] + ".map"):
        if os.path.exists(p):
            return p
    sys.exit("where: there is no map %s.map (the compiler writes it beside the program)" % prog)


def main():
    args = sys.argv[1:]
    if not args or args[0] in ("-h", "--help"):
        sys.exit(__doc__.strip().split("\n\n")[1])
    files, parts = read_map(find_map(args[0]))
    if args[1:2] == ["-f"]:
        text = sys.stdin.read() if args[2:3] in ([], ["-"]) else open(args[2], encoding="latin1").read()
        addrs = [a for l in text.split("\n") if l.lstrip().startswith("at ") for a in ADDR.findall(l)]
    else:
        addrs = [ADDR.match(a.upper()).groups() for a in args[1:] if ADDR.match(a.upper())]
    for p, o in addrs:
        print(resolve(files, parts, int(p, 16), int(o, 16)))


if __name__ == "__main__":
    main()
