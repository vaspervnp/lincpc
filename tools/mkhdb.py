#!/usr/bin/env python3
"""Get HellenDB ready for its disc and for the SD card.

    tools/mkhdb.py HELLENDB FILE.sql ... [--with PROGRAM] --disc DIR --sd DIR

HELLENDB is the program as tools/lcc.py wrote it; if it is larger than a
file of LinCPC holds, its second file HELLENDB.1 is beside it and comes
along. The .sql files are examples to put to it. --with names another
program to install beside it (SERVICE, which starts it as a service). Next
to them goes a script that installs the programs in /usr/bin:

  --disc DIR   what iDSK puts on dist/lincpc-hdb.dsk: names in capitals,
               texts filled up to whole 128 byte records with #1A (see
               tools/cpmtext.py), and HDBINST.SH
  --sd DIR     a directory to copy to the M4's SD card as /hdb: the files
               as they are, and hdbinst.sh
"""
import os, re, sys

args = sys.argv[1:]
disc = args[args.index("--disc") + 1]
sd = args[args.index("--sd") + 1]
extra = args[args.index("--with") + 1] if "--with" in args else None
files = [a for i, a in enumerate(args) if not a.startswith("--") and (i == 0 or not args[i - 1].startswith("--"))]
prog, texts = files[0], files[1:]
parts = [prog] + ([prog + ".1"] if os.path.exists(prog + ".1") else [])
names = [os.path.basename(f).lower() for f in texts]
for n in names:
    if not re.fullmatch(r"[a-z0-9_-]{1,8}(\.[a-z0-9]{1,3})?", n):
        sys.exit("mkhdb: %s is not a name a floppy can hold (8.3)" % n)


def script(where, how):
    progs = ["hellendb"] + (["hellendb.1"] if len(parts) == 2 else []) + \
            ([os.path.basename(extra).lower()] if extra else [])
    lines = ["# Install HellenDB, the database. As root:",
             "#     " + how[0],
             "#     " + how[1],
             "# Then: hellendb (statements at the keyboard), or",
             "# service hellendb start (answers clients on port 3306)."]
    lines += ["cp %s/%s /usr/bin/%s" % (where, p, p) for p in progs]
    lines += ["chmod 755 " + " ".join("/usr/bin/" + p for p in progs),
              "echo HellenDB is installed: hellendb, or service hellendb start", "exit", ""]
    return "\n".join(lines).encode()


def record(data):                       # a CP/M text: whole records, #1A to the end
    data = data.replace(b"\r", b"")
    return data + b"\x1a" * (-len(data) % 128 or (128 if not data else 0))


for d in (disc, sd):
    os.makedirs(d, exist_ok=True)
    for old in os.listdir(d):
        os.remove(os.path.join(d, old))
for f in parts:
    data = open(f, "rb").read()
    name = "hellendb" + (".1" if f.endswith(".1") else "")
    open(os.path.join(disc, name.upper()), "wb").write(data)
    open(os.path.join(sd, name), "wb").write(data)
if extra:
    data = open(extra, "rb").read()
    open(os.path.join(disc, os.path.basename(extra).upper()), "wb").write(data)
    open(os.path.join(sd, os.path.basename(extra).lower()), "wb").write(data)
for f, n in zip(texts, names):
    data = open(f, "rb").read()
    open(os.path.join(disc, n.upper()), "wb").write(record(data))
    open(os.path.join(sd, n), "wb").write(data.replace(b"\r", b""))
open(os.path.join(disc, "HDBINST.SH"), "wb").write(
    record(script("/media/fd0", ("mount /media/fd0", "sh /media/fd0/hdbinst.sh"))))
open(os.path.join(sd, "hdbinst.sh"), "wb").write(
    script("/mnt/hdb", ("mount /mnt", "sh /mnt/hdb/hdbinst.sh")))
print("HellenDB: %d bytes in %d file%s, %d example%s"
      % (sum(os.path.getsize(f) for f in parts), len(parts), "" if len(parts) == 1 else "s",
         len(texts), "" if len(texts) == 1 else "s"))
