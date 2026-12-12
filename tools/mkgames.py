#!/usr/bin/env python3
"""Get the games ready for their disc and for the SD card (and, with --kit, another
set of programs for a disc of its own: the editor `code` and its helpers).

    tools/mkgames.py PROGRAM ... [--text FILE ...] --disc DIR --sd DIR [--kit NAME SCRIPT TEXT]

The PROGRAMs are games as tools/lcc.py or tools/lcs.py wrote them (a second
file PROGRAM.1 comes along if a program has one); the --text files are their
sources, to read. Next to them goes a script that installs the programs in
/usr/bin:

  --disc DIR   what iDSK puts on dist/lincpc-games.dsk: names in capitals,
               texts filled up to whole 128 byte records with #1A (see
               tools/cpmtext.py), and GAMEINST.SH
  --sd DIR     a directory to copy to the M4's SD card as /games: the files
               as they are, and gameinst.sh
  --kit NAME SCRIPT TEXT
               not the games: the directory on the card is /NAME, the script
               is SCRIPT, and it ends by saying TEXT
"""
import os, re, sys

args = sys.argv[1:]
kit = None
if "--kit" in args:
    i = args.index("--kit")
    kit = args[i + 1:i + 4]
    del args[i:i + 4]
disc = args[args.index("--disc") + 1]
sd = args[args.index("--sd") + 1]
progs, texts, libs, into = [], [], [], None
for i, a in enumerate(args):
    if a == "--text":
        into = texts
    elif a == "--lib":
        into = libs
    elif a in ("--disc", "--sd"):
        into = False
    elif into is False:
        into = None                     # (the directory that --disc or --sd named)
    else:
        (progs if into is None else into).append(a)
parts = []
for p in progs:
    parts.append(p)
    if os.path.exists(p + ".1"):
        parts.append(p + ".1")
names = [os.path.basename(f).lower() for f in parts + texts + libs]
for n in names:
    if not re.fullmatch(r"[a-z0-9_-]{1,8}(\.[a-z0-9]{1,3})?", n):
        sys.exit("mkgames: %s is not a name a floppy can hold (8.3)" % n)
if len(set(names)) != len(names):
    sys.exit("mkgames: two files have the same name")
games = [os.path.basename(p).lower() for p in progs]


def script(where, how):
    files = [os.path.basename(p).lower() for p in parts]
    lines = ["# Install %s. As root:" % (kit[0] if kit else "the games"),
             "#     " + how[0],
             "#     " + how[1],
             "# Then anyone " + ("uses it" if kit else "plays: " + ", ".join(games))]
    lines += ["cp %s/%s /usr/bin/%s" % (where, f, f) for f in files]
    for i in range(0, len(files), 3):
        lines.append("chmod 755 " + " ".join("/usr/bin/" + f for f in files[i:i + 3]))
    if libs:
        lines.append("mkdir /usr/lib")
    for f in libs:
        n = os.path.basename(f).lower()
        lines += ["cp %s/%s /usr/lib/%s" % (where, n, n), "chmod 644 /usr/lib/" + n]
    lines += ["echo " + (kit[2] if kit else "The games are installed: " + ", ".join(games)), "exit", ""]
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
    name = os.path.basename(f)
    open(os.path.join(disc, name.upper()), "wb").write(data)
    open(os.path.join(sd, name.lower()), "wb").write(data)
for f in texts + libs:
    data = open(f, "rb").read()
    name = os.path.basename(f)
    open(os.path.join(disc, name.upper()), "wb").write(record(data))
    open(os.path.join(sd, name.lower()), "wb").write(data)
inst, card = (kit[1], kit[0]) if kit else ("gameinst.sh", "games")
open(os.path.join(disc, inst.upper()), "wb").write(
    record(script("/media/fd0", ("mount /media/fd0", "sh /media/fd0/" + inst))))
open(os.path.join(sd, inst), "wb").write(script("/mnt/" + card, ("mount /mnt", "sh /mnt/%s/%s" % (card, inst))))
total = sum(os.path.getsize(os.path.join(disc, f)) for f in os.listdir(disc))
print("%s: %s (%d files, %d bytes)" % (card, ", ".join(games), len(os.listdir(disc)), total))
