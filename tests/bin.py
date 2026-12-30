#!/usr/bin/env python3
"""The bin of Files (plan item 232): what is deleted can come back.

    python3 tests/bin.py                    (make test-bin; the 1MB emulator)
    python3 tests/bin.py /path/to/1984      its part on the SD card too, in 1984 with the M4 Board (EMU1984=...)

sdk/desk/bin.h by words first (tests/bin/bin.cpp), then the window with the mouse, then the card.
"""
import os, re, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tests"))
sys.path.insert(0, os.path.join(ROOT, "tools"))
from rig1984 import check, done
BUILD = os.path.join(ROOT, "build", "bintest")

CARD = """cd /mnt
mkdir bt
mkdir bt/deep
mkdir bt/deep/more
echo one >bt/one.txt
echo two >bt/deep/more/two.txt
echo long name >bt/averylongname1
echo == put
/mnt/bin put /mnt/bt/one.txt
/mnt/bin put /mnt/bt/deep
/mnt/bin put /mnt/bt/averylongname1
/mnt/bin put /mnt
/mnt/bin put /mnt/.trash
/mnt/bin put /mnt/nothing
echo ram >/root/r.txt
/mnt/bin put /root/r.txt
/mnt/bin list
ls /mnt/bt
echo == back
rmdir /mnt/bt
/mnt/bin back %d 2
cat /mnt/bt/deep/more/two.txt
echo three >/mnt/bt/one.txt
/mnt/bin back %d 1
/mnt/bin list
echo == end
/mnt/bin drop %d 1
/mnt/bin drop %d 3
ls /mnt/.trash
/mnt/bin list
/mnt/bin wipe /mnt/bt
ls /mnt/bt
echo == done
"""


def words(rig):
    """bin.h in memory"""
    s = rig.s

    def run(cmd):
        s.line("clear; %s; echo rc$?" % cmd, settle=0)
        for _ in range(150):
            s.frames(20)
            if re.search(r"^rc\d", s.text(), re.M):
                break
        t = [l.strip() for l in s.screen() if l.strip()]
        k = next(k for k, l in enumerate(t) if re.match(r"rc\d", l))
        return [l for l in t[:k + 1] if "[tty" not in l]
    open(os.path.join(BUILD, "mounts.txt"), "w").write("\n".join(l for l in run("cat /proc/mounts") if len(l.split()) == 4) + "\n")
    for c in ("mkdir /root/d; mkdir /root/d/e; mkdir /root/w", "echo one >/root/d/one; echo two >/root/d/e/two", "echo x >/root/w/x; echo f >/tmp/f"):
        run(c)
    check("a file, a directory with what is in it, one from elsewhere", [run("bin put " + p) for p in ("/root/d/one", "/root/d/e", "/tmp/f")] == [["put ok", "rc0"]] * 3)
    check("the list: which bin, the number, where it was", run("bin list") == ["0 1 /root/d/one", "0 2 /root/d/e", "0 3 /tmp/f", "rc0"], lambda: run("bin list"))
    check("they are away", run("ls /root/d; ls /tmp/f") [-2:] != [] and "one" not in run("ls /root/d"), lambda: run("ls /root/d"))
    check("not the bin, not what it lies in, not what is not there, no device, no top of a file system",
          [run("bin put " + p)[0] for p in ("/root/.trash", "/root", "/", "/root/none", "/dev/null", "/proc", "/media/fd0")] ==
          ["put Invalid argument"] * 3 + ["put No such file or directory", "put Invalid cross-device link", "put Invalid argument", "put Invalid argument"],
          lambda: [run("bin put " + p)[0] for p in ("/root/.trash", "/root", "/", "/root/none", "/dev/null", "/proc", "/media/fd0")])
    check("nothing of that left a line", len(run("bin list")) == 4, lambda: run("bin list"))
    run("rmdir /root/d")
    check("back, and its directory with it", run("bin back 0 2") == ["/root/d/e back ok", "rc0"] and run("cat /root/d/e/two") == ["two", "rc0"], lambda: run("ls /root/d/e"))
    run("echo new >/root/d/one")
    check("another of its name is there: refused, both stay", run("bin back 0 1") == ["/root/d/one back File exists", "rc1"] and run("cat /root/d/one") == ["new", "rc0"]
          and run("cat /root/.trash/1") == ["one", "rc0"], lambda: run("bin back 0 1"))
    check("the next number is a new one", run("bin put /root/d/one") == ["put ok", "rc0"] and run("bin list") == ["0 1 /root/d/one", "0 3 /tmp/f", "0 4 /root/d/one", "rc0"], lambda: run("bin list"))
    for k in (1, 3, 4):
        run("bin drop 0 %d" % k)
    check("the last one takes the bin along", run("ls /root/.trash")[-1] == "rc1" and run("bin list") == ["rc0"], lambda: run("ls /root/.trash"))
    check("a tree for good", run("bin wipe /root/d") == ["wipe ok", "rc0"] and run("ls /root/d")[-1] == "rc1")
    # (not the bin's, but found on the way: until base 0.9.12 a file in memory began anew after 64K, over itself, and nobody was told)
    run("echo FIRST >/tmp/a; cp /usr/bin/deskfiles /tmp/f")      # (a command line has room for 98 characters)
    r = run("cat /tmp/a /tmp/f /tmp/f /tmp/f /tmp/f >/tmp/d")
    check("a file in memory ends at 65,535 bytes, with an error", "No space left" in " ".join(r) and r[-1] == "rc1" and " 65535 " in run("ls -l /tmp/d")[0] and run("head -1 /tmp/d")[0] == "FIRST",
          lambda: (r, run("ls -l /tmp/d"), run("head -1 /tmp/d")))
    run("rm /tmp/a; rm /tmp/d; rm /tmp/f")
    # somebody else's: cpc may not take root's
    run("chmod 755 /root")
    s.line("su cpc")
    s.frames(200)
    check("somebody else may not", run("bin put /root/w")[0].startswith("put ") and "ok" not in run("bin put /root/w")[0], lambda: run("bin put /root/w"))
    s.line("exit")
    s.frames(100)
    check("and it is there still", run("cat /root/w/x") == ["x", "rc0"])


def window(rig):
    s, T, P = rig.s, "Files", "deskfile"
    for c in ("mkdir /root/doc; mkdir /root/doc/old; echo old >/root/doc/old/letter.txt", "echo a >/root/doc/a.txt; echo b >/root/doc/b.txt", "echo disc >/media/fd0/gone.txt"):
        rig.until(c, "w")
    rig.startx("1 0 2 1")
    check("Files", rig.start(T) and rig.wait(lambda: rig.win(T)), rig.windows)
    rig.idle(P)
    rig.brim(P, "DESKFILE")

    def rows():
        return [r[3:].split()[0] for r in rig.text(T) if r.strip()]

    def info():
        return rig.label(T, 1).strip()

    def pick(n, twice=False):
        rig.cell(T, rows().index(n), 5)
        if twice:
            rig.cell(T, rows().index(n), 5)
        rig.idle(P)

    def push(b):
        r = rig.push(T, b)
        rig.idle(P)
        return r
    push("Delete")
    check("nothing chosen: said", info() == "Choose what to delete", info)
    pick("doc/", True)
    check("the directory", rows() == ["old/", "a.txt", "b.txt"], rows)
    rig.shot("files")
    pick("a.txt")
    push("Delete")
    check("a file into the bin", rows() == ["old/", "b.txt"] and info() == "It is in the bin", lambda: (rows(), info()))
    pick("old/")
    push("Delete")
    check("a directory", rows() == ["b.txt"], rows)
    push("Bin")
    check("the bin: the last one first", rows() == ["old/", "a.txt"] and rig.label(T) == "What was deleted", lambda: (rows(), rig.label(T)))
    pick("old/")
    check("where it was", info() == "was /root/doc/old", info)
    rig.shot("bin")
    push("Restore")
    check("back", rows() == ["a.txt"], rows)
    push("Parent")
    check("Parent: where I was; it is there again", rows() == ["old/", "b.txt"] and rig.label(T) == "/root/doc", lambda: (rows(), rig.label(T)))
    pick("old/", True)
    check("with what is in it", rows() == ["letter.txt"], rows)
    push("Parent")
    pick("b.txt")
    push("Delete")
    push("Bin")
    pick("b.txt")
    push("Delete")
    ok = rig.wait(lambda: rig.shown("Delete"), 60)
    rig.shot("sure")
    check("for good: asked first", ok and rig.label("Delete") == "b.txt", rig.windows)
    rig.push("Delete", "Keep")
    rig.idle(P)
    check("Keep: it stays", rows() == ["b.txt", "a.txt"], rows)
    pick("b.txt")
    push("Delete")
    rig.wait(lambda: rig.shown("Delete"), 60)
    rig.push("Delete", "Delete")
    rig.idle(P)
    check("Delete: that one is gone", rig.wait(lambda: rows() == ["a.txt"], 60), rows)
    push("Empty")
    rig.wait(lambda: rig.shown("Delete"), 60)
    rig.push("Delete", "Delete")
    rig.idle(P)
    check("Empty: all", rig.wait(lambda: rows() == [], 60), rows)
    push("Home")
    check("and the bin itself, until there is something in it", ".trash/" not in rows() and "doc/" in rows(), rows)
    left = rig.margin(P, "DESKFILE", 17)
    check("its stack never came near its data: %d bytes untouched" % left, left > 150)
    # ---- a floppy: no bin there
    rig.close(T, 100)
    rig.shell("deskfiles /media/fd0 &", 300)
    check("a floppy in Files", rig.wait(lambda: rig.win(T) and "GONE.TXT" in rows(), 80), rows)
    rig.idle(P)
    pick("GONE.TXT")
    push("Delete")
    ok = rig.wait(lambda: rig.shown("Delete"), 60)
    check("from a floppy: for good, so it asks", ok and "GONE.TXT" in rows(), rows)
    rig.push("Delete", "Delete")
    check("gone", rig.wait(lambda: rig.win("Delete") is None and "GONE.TXT" not in rows(), 400), rows)
    rig.close(T, 100)
    # ---- a narrow desktop
    k = rig.col()
    rig.click((320 // k - 15 + 2 + 1) * k, 194, 300)
    rig.start(T)
    rig.wait(lambda: rig.win(T))
    rig.idle(P)
    c = [c for c in rig.controls(T) if c[0] == 2]
    check("in Mode 0, 40 columns: the six buttons side by side", s.cpc.mode == 0 and c[-1][2] + c[-1][4] <= rig.win(T)[2] and all(a[2] + a[4] <= b[2] for a, b in zip(c, c[1:])), lambda: (rig.win(T), c))
    push("Bin")
    rig.shot("mode0")
    c = [c for c in rig.controls(T) if c[0] == 2 and c[2] < 100]
    check("and those of the bin", [x[7] for x in c] == ["Parent", "Home", "Restore", "Delete", "Empty"] and c[-1][2] + c[-1][4] <= rig.win(T)[2]
          and all(a[2] + a[4] <= b[2] for a, b in zip(c, c[1:])), lambda: c)


def card():
    """the same words on the SD card: in 1984"""
    from rig1984 import Rig, emulator
    emu = emulator("bin")
    with Rig(emu, "bin", "mount /mnt\nHOME=/root\nchmod 755 /mnt/bin\nsh /mnt/T.SH >/tmp/out\ncp /tmp/out /mnt/OUT.TXT\n") as rig:
        rig.put("bin", open(os.path.join(BUILD, "BIN"), "rb").read())
        mounts = [l.split()[1] for l in open(os.path.join(ROOT, "build", "bintest", "mounts.txt")) if l.strip()]
        k = mounts.index("/media/fd0") + 1      # (/proc/mounts as the headless machine has it: /mnt comes where the floppy is there)
        rig.put("T.SH", CARD.replace("%d", str(k)))
        rig.boot()
        if not check("the script ran on the card", rig.wait("OUT", 300), os.listdir(rig.sd)):
            return
        out = rig.read("OUT")
        part = lambda w: [l.strip() for l in out.split("== " + w)[-1].split("==")[0].split("\n") if l.strip()]
        check("into the card's own bin, what lies in memory into the home's", part("put") == ["put ok"] * 3 + ["put Invalid argument"] * 2 + ["put No such file or directory", "put ok",
              "0 1 /root/r.txt", "%d 1 /mnt/bt/one.txt" % k, "%d 2 /mnt/bt/deep" % k, "%d 3 /mnt/bt/averylongname1" % k], out)
        check("a directory comes back with its own above it; not over another file", part("back") == ["/mnt/bt/deep back ok", "two", "/mnt/bt/one.txt back File exists",
              "0 1 /root/r.txt", "%d 1 /mnt/bt/one.txt" % k, "%d 3 /mnt/bt/averylongname1" % k], out)
        # (1984 on Windows cannot delete a folder of the card: an empty .trash and bt/deep/more stay there, and say so)
        left = [os.path.join(d, f)[len(rig.sd):] for d, _, fs in os.walk(rig.sd) for f in fs]
        check("and for good: no file is left", part("end")[:2] == ["drop ok"] * 2 and not [f for f in left if "/bt/" in f and "PERM.SAV" not in f or "/.trash/" in f and "PERM.SAV" not in f],
              lambda: (out, left))


def main():
    import deskrig
    os.makedirs(BUILD, exist_ok=True)
    subprocess.run([sys.executable, "tools/lcc.py", "tests/bin/bin.cpp", "-o", os.path.join(BUILD, "BIN"), "--pages", "12"], cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
    emu = len(sys.argv) > 1 or os.environ.get("EMU1984")
    if not os.environ.get("BOARD_ONLY"):
        rig = deskrig.Desk("bin", [("build/desk/DESKFILE", "/usr/bin/deskfiles"), (os.path.join(BUILD, "BIN"), "/usr/bin/bin")],
                           apps=[("sdk/desk/apps/files", "files")], shots=os.path.join(BUILD, "shot"))
        check("installed", not rig.failed, rig.failed)
        words(rig)
        window(rig)
    if emu:
        card()
    return done("bin")


if __name__ == "__main__":
    sys.exit(main())
