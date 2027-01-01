#!/usr/bin/env python3
"""mklpfont - the letters a printer lacks, for lpr (plan item 233).

    python3 tools/mklpfont.py build/print/glyphs build/lang/greek.lp build/lang/latin1.lp build/lang/latin2.lp

From the packs of the console's languages (tools/mkfont.py). The file: how many (2 bytes), their
Unicode numbers in order (2 each), the 8x8 letters in the same order (8 each, the top row first).
"""
import struct, sys

got = {}
for path in sys.argv[2:]:
    d = open(path, "rb").read()
    n = struct.unpack_from("<H", d, 5)[0]
    for i in range(n):
        cp = struct.unpack_from("<H", d, 7 + 10 * i)[0]
        got.setdefault(cp, d[9 + 10 * i:17 + 10 * i])
cps = sorted(got)
with open(sys.argv[1], "wb") as f:
    f.write(struct.pack("<H", len(cps)) + b"".join(struct.pack("<H", c) for c in cps) + b"".join(got[c] for c in cps))
print("mklpfont: %d letters" % len(cps))
