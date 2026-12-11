#!/usr/bin/env python3
"""Get text files ready for a CP/M disc: tools/cpmtext.py FILE ... -d DIR

A CP/M file is a number of 128 byte records, so a text file's end is marked
with #1A characters up to the end of its last record. The copies in DIR get
names in capitals (what the disc has anyway). LinCPC's cc and sh take #1A as
a blank; a script should still end with "exit".
"""
import os, sys

args = sys.argv[1:]
dst = args[args.index("-d") + 1]
os.makedirs(dst, exist_ok=True)
for path in args[:args.index("-d")]:
    data = open(path, "rb").read().replace(b"\r", b"")
    data += b"\x1a" * (-len(data) % 128 or (128 if not data else 0))
    open(os.path.join(dst, os.path.basename(path).upper()), "wb").write(data)
