#!/usr/bin/env python3
"""Programs started from the SD card (plan item 144), in 1984 with its M4 Board.

    python3 tests/ldcard.py /path/to/1984     (the 1985 fork's Windows build; EMU1984=...)

A program on the card comes through the board's read. The code of a part is asked of the board
#800 bytes a command and goes out of the board's ROM straight into the program's pages (m4_code,
m4_pgput: src/k2/m4put.asm; plan items 144, 187); before, 128 bytes a command went into the
kernel's answer buffer, from there into the loader's buffer and from there into the page, and a
program took a third longer to start from the card than from RAM.

With 4MB of RAM: hello, sb (61K, one file), csc (106K, two files) and joe (42K) are started some
times from the card and from RAM by tests/ldcard/ldtime.cpp, which says how long that took;
programs of tests/sb run by the card's sb write what the RAM's sb writes, and the lines they
must. A start from the card must not take longer than one from RAM.
sb's code is kept in memory between its starts (plan item 198, src/k2/keep.asm): a copy of it
on the card under another name is started once, which reads the card, and four times more,
which must not.
Then a plain 6128, where m4_pgput is not (the read through the loader's buffer, as it was,
252 bytes a command): hello starts from the card.
"""
import os, shutil, subprocess, sys, tempfile, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tests"))
from ramusr import stop_1984
bad = 0


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        bad += 1
        if show is not None:
            print(show() if callable(show) else show)
    return ok


# (the script and what it writes are in RAM: the board holds few files open, and the programs
# it starts are files of the card)
RC = "mount /mnt\ncp /mnt/T.SH /tmp/t\nsh /tmp/t > /tmp/out\ncp /tmp/out /mnt/OUT.TXT\necho > /mnt/DONE.TXT\n"
BIG = (("HELLO", "hello", 10, ""), ("sb/SB", "sb", 5, " /none"), ("csc/CSC", "csc", 3, ""), ("joe/JOE", "joe", 5, " -?"))
SMALL = (("HELLO", "hello", 10, ""),)       # (its pool is 59 pages: no room for a larger one beside its copy in RAM)
SBS = ("loops", "procs", "strings", "fixed", "sieve")


def run(emu, dsk, memory, progs, sbs):
    """boots, runs the script; returns (its output, {program: [card jiffies, RAM jiffies, starts, failed]}, the sb files)"""
    work = tempfile.mkdtemp(prefix="ldcard", dir=os.environ.get("TMPDIR"))
    try:
        shutil.copy(dsk, os.path.join(work, "LD.DSK"))
        for f in os.listdir(emu):
            p = os.path.join(emu, f)
            (shutil.copytree if os.path.isdir(p) else shutil.copy)(p, os.path.join(work, f))
        exe = os.path.join(work, "1984.exe")
        os.chmod(exe, 0o755)
        sd = os.path.join(work, "sd")
        os.makedirs(sd)
        subprocess.run([sys.executable, os.path.join(ROOT, "tools", "lcc.py"), os.path.join(ROOT, "tests", "ldcard", "ldtime.cpp"),
                        "-o", os.path.join(sd, "ldtime")], check=True, cwd=ROOT, stdout=subprocess.DEVNULL)
        sh = "cp /mnt/ldtime /tmp/ldtime\nchmod 755 /tmp/ldtime\n"
        for src, name, n, args in progs:
            shutil.copy(os.path.join(ROOT, "build", src), os.path.join(sd, name))
            sh += "cp /mnt/%s /tmp/%s\n" % (name, name)
            if os.path.exists(os.path.join(ROOT, "build", src + ".1")):     # its second file
                shutil.copy(os.path.join(ROOT, "build", src + ".1"), os.path.join(sd, name + ".1"))
                sh += "cp /mnt/%s.1 /tmp/%s.1\nchmod 755 /mnt/%s.1 /tmp/%s.1\n" % (name, name, name, name)
            sh += "chmod 755 /mnt/%s /tmp/%s\n" % (name, name)
            sh += "/tmp/ldtime %d /mnt/%s%s\n/tmp/ldtime %d /tmp/%s%s\n" % (n, name, args, n, name, args)
        if any(name == "sb" for _, name, _, _ in progs):    # the kept code: once from the card, then not
            shutil.copy(os.path.join(ROOT, "build", "sb", "SB"), os.path.join(sd, "sbk"))
            sh += "chmod 755 /mnt/sbk\n/tmp/ldtime 1 /mnt/sbk /none\n/tmp/ldtime 4 /mnt/sbk /none\n"
        for i, name in enumerate(sbs):
            shutil.copy(os.path.join(ROOT, "tests", "sb", name + ".sb"), os.path.join(sd, name + ".sb"))
            sh += ("cp /mnt/%s.sb /tmp/%s.sb\n/mnt/sb /tmp/%s.sb > /tmp/c%d\n/tmp/sb /tmp/%s.sb > /tmp/r%d\n"
                   "cp /tmp/c%d /mnt/C%d.TXT\ncp /tmp/r%d /mnt/R%d.TXT\n" % (name, name, name, i, name, i, i, i, i, i))
        open(os.path.join(sd, "T.SH"), "w").write(sh + "echo == done\n")
        win = subprocess.run(["wslpath", "-w", work], capture_output=True, text=True).stdout.strip()
        open(os.path.join(work, "t.conf"), "w").write(
            "[machine]\nmodel=6128\nmemory=%d\n[hardware]\nmx4=true\nm4=true\nm4_path=%s\\sd\nrtc=true\n" % (memory, win))
        t0 = time.time()
        p = subprocess.Popen([exe, "--config=%s\\t.conf" % win, "--headless", "--disk-a=%s\\LD.DSK" % win,
                              "--paste=|disc\\nrun\"lincpc\\n", "--exit-after=30000"],
                             cwd=work, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            while time.time() - t0 < 560 and not os.path.exists(os.path.join(sd, "DONE.TXT")):
                time.sleep(2)
            time.sleep(2)
        finally:
            stop_1984(work)             # (only the 1984.exe of this folder)
            p.kill()
            p.wait()

        def read(name):
            f = os.path.join(sd, name)
            return open(f, errors="replace").read().replace("\x1a", "") if os.path.exists(f) else None

        text = read("OUT.TXT") or ""
        times = {}
        for line in text.split("\n"):
            w = line.split()
            if line.startswith("@ ") and len(w) == 8:
                where, name = w[1].split("/")[1:3]
                times.setdefault(name, {})[where] = (int(w[2]), int(w[4]), int(w[6]))
                times[name]["%s:%s" % (where, w[4])] = (int(w[2]), int(w[4]), int(w[6]))
        return text, times, [(read("C%d.TXT" % i), read("R%d.TXT" % i)) for i in range(len(sbs))]
    finally:
        time.sleep(1)
        shutil.rmtree(work, ignore_errors=True)


def main():
    emu = sys.argv[1] if len(sys.argv) > 1 else os.environ.get("EMU1984")
    if not emu or not os.path.isfile(os.path.join(emu, "1984.exe")):
        sys.exit("usage: tests/ldcard.py /path/to/1984 (a folder with 1984.exe of the 1985 fork)")
    rc = os.path.join(ROOT, "rootfs", "etc", "rc")
    saved = open(rc, "rb").read()
    dsk = os.path.join(tempfile.mkdtemp(prefix="lddsk", dir=os.environ.get("TMPDIR")), "LD.DSK")
    try:                                # the boot disc, with an /etc/rc of the test's
        open(rc, "w").write(RC)
        subprocess.run(["make", "dsk"], cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
        shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
    finally:
        open(rc, "wb").write(saved)
        subprocess.run(["make", "dsk"], cwd=ROOT, stdout=subprocess.DEVNULL)
    try:
        print("booting in 1984, 4MB of RAM (some 2 minutes)...")
        text, times, outs = run(emu, dsk, 4160, BIG, SBS)
        check("the script ran", "== done" in text, text[-1200:])
        for src, name, n, args in BIG:
            t = times.get(name, {})
            card, ram = t.get("mnt"), t.get("tmp")
            if not check("%s starts from the card and from RAM, %d times each" % (name, n),
                         card is not None and ram is not None and card[1:] == (n, 0) and ram[1:] == (n, 0), t):
                continue
            print("  %-6s %6d bytes: %.2f s a start from the card, %.2f s from RAM"
                  % (name, sum(os.path.getsize(os.path.join(ROOT, "build", src + e)) for e in ("", ".1")
                               if os.path.exists(os.path.join(ROOT, "build", src + e))), card[0] / 50 / n, ram[0] / 50 / n))
            if name != "hello":         # (a program of a page or two: its file is opened, and little more)
                check("%s: a start from the card takes no longer than one from RAM" % name, card[0] <= ram[0] * 1.05, t)
        t = times.get("sbk", {})
        once, more = t.get("mnt:1"), t.get("mnt:4")
        if check("a copy of sb on the card starts once, and four times more", once is not None and more is not None
                 and once[2] == 0 and more[2] == 0, t):
            check("the first start reads the card (%.2f s), the others take the code that was kept (%.2f s each)"
                  % (once[0] / 50, more[0] / 50 / 4), more[0] / 4 <= once[0] * 0.6, t)
        for (c, r), name in zip(outs, SBS):
            want = [l[3:].strip() for l in open(os.path.join(ROOT, "tests", "sb", name + ".sb"), errors="replace").read().split("\n")
                    if l.startswith("'= ")]
            got = [l.strip() for l in (c or "").split("\n")]
            check("%s.sb run by the card's sb: what the RAM's sb writes, and the %d lines it must" % (name, len(want)),
                  c is not None and c == r and len(want) > 0 and all(w in got for w in want), (c, r, want))
        print("booting in 1984, a plain 6128 (a minute)...")
        text, times, outs = run(emu, dsk, 128, SMALL, ())
        check("the script ran", "== done" in text, text[-1200:])
        for src, name, n, args in SMALL:
            t = times.get(name, {})
            card = t.get("mnt")
            check("%s starts from the card, %d times" % (name, n), card is not None and card[1:] == (n, 0), (t, text[-600:]))
        check("hello wrote its line each time", text.count("Hello from C++ on LinCPC!") == 20, text[:600])
    finally:
        shutil.rmtree(os.path.dirname(dsk), ignore_errors=True)
    print("%d failed" % bad if bad else "all passed")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
