#!/usr/bin/env python3
"""The runtime of csc as it goes to the CPC (/usr/lib/csc.rt), made of
sdk/csc/csrt.c:

  - without what cc does not need: comments, the blanks in front of lines,
    empty lines;
  - with an index in front, so that csc need not read all of it: a line
    "//@index N", then for each of the N sections a line
        name offset length needs...
    (where the section's text is in the file, and the sections it needs),
    and then the sections themselves, one after the other.

csc goes through the index until it knows every section the program needs,
and then copies those, each with one seek and a few reads.

    tools/mkcscrt.py sdk/csc/csrt.c -o build/csc/csc.rt
"""
import re, sys

src = sys.argv[1]
out = sys.argv[sys.argv.index("-o") + 1]
sections = []                           # [name, needs, text]
for l in open(src).read().split("\n"):
    if l.startswith("//@"):
        words = l[3:].split()
        sections.append([words[0], words[1:], []])
        continue
    l = re.sub(r"/\*.*?\*/", "", l).strip()
    if not l or l.startswith("//"):
        continue
    sections[-1][2].append(l)
bodies = ["".join(x + "\n" for x in s[2]) for s in sections]


def index(start):
    lines, off = ["//@index %d" % len(sections)], start
    for s, b in zip(sections, bodies):
        lines.append("%s %05d %05d %s" % (s[0], off, len(b), " ".join(s[1])))
        off += len(b)
    return "".join(l.rstrip() + "\n" for l in lines)


head = index(0)
head = index(len(head))                 # (the offsets have five digits: the index does not change length)
data = head + "".join(bodies)
if len(data) > 65000:
    sys.exit("mkcscrt: the runtime is larger than a file of LinCPC")
open(out, "w").write(data)
