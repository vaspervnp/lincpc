#!/usr/bin/env python3
"""mksbrt.py - the runtime of compiled SuperBASIC programs as its compiler wants it (plan item 240)

    python3 tools/mksbrt.py build/sb/SBRUN build/sb/sbrt

sbrt is the program SBRUN (an LX file: src/k1/exec.asm) behind a head of 16 bytes: "SBR1"; where the pool, g_prog, is in the
program's memory; how long everything before the last two parts is; and for each of those two where the last word of its first
and of its second relocation table ends, since sdk/sb/sbc.cpp adds words behind them.
"""
import re, sys


def ends(table):
    at = end = 0
    for b in table:
        at += b
        if b != 255:
            at += 2
            end = at
    return end


def main():
    lx = open(sys.argv[1], "rb").read()
    pool = int(re.search(r"^g D:([0-9A-F]+) g_prog ", open(sys.argv[1] + ".map").read(), re.M).group(1), 16)
    w = lambda n: bytes((n & 255, n >> 8))
    at, parts = 16, []
    for _ in range(lx[4]):
        size, _, n1, n2 = (lx[at + i] | lx[at + i + 1] << 8 for i in (0, 2, 4, 6))
        t = at + 8 + size
        parts.append((at, ends(lx[t:t + n1]), ends(lx[t + n1:t + n1 + n2])))
        at = t + n1 + n2
    assert at == len(lx)
    head = b"SBR1" + w(pool) + w(parts[-2][0]) + b"".join(w(x) for p in parts[-2:] for x in p[1:])
    open(sys.argv[2], "wb").write(head + lx)
    print("%s: %d bytes" % (sys.argv[2], len(head + lx)))


if __name__ == "__main__":
    main()
