#!/usr/bin/env python3
"""Get the sample sources ready for the source disc and for the SD card.

    tools/mksrc.py FILE ... --disc DIR --sd DIR

The same files go to two places, with a script next to them that copies
them to /usr/src inside LinCPC:

  --disc DIR   what tools/iDSK puts on dist/lincpc-src.dsk: names in
               capitals, texts filled up to whole 128 byte records with #1A
               (see tools/cpmtext.py), and SRCINST.SH
  --sd DIR     a directory to copy to the M4's SD card as /src: the files
               as they are, and srcinst.sh

A floppy name is 8 characters, a dot and 3: anything else is refused here
rather than cut short on the disc.
"""
import os, re, sys

args = sys.argv[1:]
disc = args[args.index("--disc") + 1]
sd = args[args.index("--sd") + 1]
files = [a for i, a in enumerate(args) if not a.startswith("--") and (i == 0 or not args[i - 1].startswith("--"))]
names = [os.path.basename(f).lower() for f in files]
for n in names:
    if not re.fullmatch(r"[a-z0-9_-]{1,8}(\.[a-z0-9]{1,3})?", n):
        sys.exit("mksrc: %s is not a name a floppy can hold (8.3)" % n)
if len(set(names)) != len(names):
    sys.exit("mksrc: two files have the same name")


def script(where, how):
    lines = ["# Copy the sample sources to /usr/src. As root:",
             "#     " + how[0],
             "#     " + how[1],
             "# Anyone can also take a single file: cp %s/hello.cpp ." % where,
             "mkdir /usr/src"]
    lines += ["cp %s/%s /usr/src/%s" % (where, n, n) for n in names]
    for i in range(0, len(names), 3):
        lines.append("chmod 644 " + " ".join("/usr/src/" + n for n in names[i:i + 3]))
    lines += ["echo the sources are in /usr/src", "exit", ""]
    return "\n".join(lines).encode()


def record(data):                       # a CP/M text: whole records, #1A to the end
    data = data.replace(b"\r", b"")
    return data + b"\x1a" * (-len(data) % 128 or (128 if not data else 0))


for d in (disc, sd):
    os.makedirs(d, exist_ok=True)
    for old in os.listdir(d):
        os.remove(os.path.join(d, old))
for f, n in zip(files, names):
    data = open(f, "rb").read()
    open(os.path.join(disc, n.upper()), "wb").write(record(data))
    open(os.path.join(sd, n), "wb").write(data.replace(b"\r", b""))
open(os.path.join(disc, "SRCINST.SH"), "wb").write(
    record(script("/media/fd0", ("mount /media/fd0", "sh /media/fd0/srcinst.sh"))))
open(os.path.join(sd, "srcinst.sh"), "wb").write(
    script("/mnt/src", ("mount /mnt", "sh /mnt/src/srcinst.sh")))
print("%d sources, %d bytes" % (len(files), sum(os.path.getsize(f) for f in files)))
