#!/usr/bin/env python3
"""Test neofetch (sdk/examples/neofetch.cpp) in the headless emulator.

    python3 tests/neofetch.py [--cc]         (or: make test-neofetch)

The NEOFETCH of the boot disc is installed and run where its output differs:
on the console (the picture in the CPC's characters, the terminal named),
into a file (the picture in + - | #, no terminal), as an ordinary user, and
in a window, which is too narrow for the picture. What it says is checked
against what ls and free say.

--cc tests the source instead: the stages of cc, the compiler that runs on
the CPC, are built with the PC's gcc and compile neofetch.cpp; what that
program writes into a file must be what the disc's program writes.

It wants an emulator with a RAM expansion: CPCEMU_DIR=build/cpcemu576. (The
program is 7K: a 6128 without one has no room to load it.)
"""
import os, re, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cpctest
import cc as cctest

BUILD = os.path.join(ROOT, "build", "neofetch")
bad = 0


def check(what, ok, s=None):
    global bad
    print("%s %s" % ("ok:  " if ok else "FAIL:", what))
    if not ok:
        bad += 1
        if s:
            s.show("screen")
    return ok


def sh(s, cmd, frames=3000):
    """A command line, and the screen when it is through."""
    assert len(cmd) <= 48, cmd
    s.line("clear; %s; echo rc=$?" % cmd)
    n = 0
    while not any(l.startswith("rc=") for l in s.screen()) and n < frames:
        s.frames(10)
        n += 10
    s.frames(10)
    return [l.rstrip() for l in s.screen()]


def number(rows, pattern):
    for l in rows:
        m = re.search(pattern, l)
        if m:
            return int(m.group(1))
    return None


def install(s):
    sh(s, "cp /media/fd0/neofetch /usr/bin/neofetch", 6000)
    sh(s, "chmod 755 /usr/bin/neofetch")


def to_file(s):
    """What neofetch writes into a file, without the lines that change by themselves."""
    rows = sh(s, "neofetch > /tmp/n; cat /tmp/n")
    return [l for l in rows[1:] if l and not l.startswith("rc=") and "Uptime:" not in l and "Memory:" not in l]


def session(s):
    install(s)
    bin_ = number(sh(s, "ls /bin | wc -l"), r"^\s*(\d+)\s*$")
    sbin = number(sh(s, "ls /sbin | wc -l"), r"^\s*(\d+)\s*$")
    rows = sh(s, "free")
    pool = next((l.split() for l in rows if l.startswith("Pool (K)")), None)
    rows = sh(s, "neofetch")
    text = "\n".join(rows)
    fact = lambda r: r[31:]                 # the facts begin behind the picture
    check("on the console: who and where, with a rule as long",
          fact(rows[1]) == "root@lincpc" and fact(rows[2]) == "-" * 11, s)
    check("system, machine and kernel",
          re.search(r"OS: LinCPC 0\.9\.\d+ z80", text) and "Host: Amstrad CPC 6128, 576K" in text
          and re.search(r"Kernel: 0\.9\.\d+ #1 PREEMPT Z80 Mode-2", text), s)
    check("the programs it counts are the ones ls shows (%s, %s and itself)" % (bin_, sbin),
          bin_ and sbin and "Packages: %d (/bin), %d (/sbin), 1 (/usr/bin)" % (bin_, sbin) in text, s)
    check("uptime, terminal, processor",
          re.search(r"Uptime: \d+ (sec|min)s?$", text, re.M) is not None and "Terminal: tty1" in text
          and "CPU: Zilog Z80A @ 4MHz" in text, s)
    total = number(rows, r"Memory: \d+K / (\d+)K")
    check("the memory is free's (%s K)" % (pool[2] if pool else "?"), pool is not None and total == int(pool[2]), s)
    check("no boards, no address: nothing is said about them, and nothing is left blank",
          "Boards" not in text and "Local IP" not in text and fact(rows[13]).startswith("Memory:")
          and fact(rows[14]) == "" and fact(rows[15]) != "", s)
    check("the picture: a screen that says LinCPC 0.9 and Ready, a keyboard under it",
          "LinCPC 0.9" in rows[4][:31] and "Ready" in rows[5][:31] and rows[13][:31].strip() != "", s)
    plain = to_file(s)
    text = "\n".join(plain)
    check("into a file: the picture in plain characters, and no terminal",
          plain[0].startswith("  +----------------------+     root@lincpc") and " | _ _ _ _ _ _ _ _ +----+ |" in text
          and "Terminal:" not in text and "%%%###" in text, s)
    s.line("su cpc")
    s.frames(100)
    rows = sh(s, "neofetch | head -n 2")
    check("an ordinary user gets his own name", any("cpc@lincpc" in l for l in rows)
          and any(l.endswith("----------") and not l.endswith("-----------") for l in rows), s)
    s.line("exit")
    s.frames(60)
    s.line("clear; xterm")
    s.frames(100)
    s.fkey(7)                               # desktop 1, where the window is
    s.frames(100)
    s.line("root")
    s.frames(40)
    s.line("lincpc")
    s.frames(150)
    s.line("clear; neofetch")
    for _ in range(100):
        if any("Memory:" in l for l in s.screen()):
            break
        s.frames(10)
    s.frames(60)
    rows = [l.rstrip() for l in s.screen()]
    text = "\n".join(rows)
    check("in a window: the facts alone, from its left edge, and the desktop",     # (it has ten rows: the top has scrolled away)
          "Terminal: pts/0, desktop 1" in text and "Ready" not in text
          and any(l[1:].startswith("Shell: sh") for l in rows), s)
    return plain


def main():
    os.makedirs(BUILD, exist_ok=True)
    boot = os.path.join(ROOT, "dist", "lincpc.dsk")
    plain = session(cctest.login(boot))
    if "--cc" in sys.argv[1:]:
        stages = cctest.host_stages()
        with tempfile.TemporaryDirectory() as work:
            shutil.copy(os.path.join(ROOT, "sdk", "examples", "neofetch.cpp"), os.path.join(work, "neofetch.cpp"))
            err = cctest.host_compile(stages, "neofetch.cpp", "NEOFETCH", work, ["-m", "6"])
            if not check("cc compiles neofetch.cpp" + (":\n" + err if err else ""), err is None):
                return 1
            dsk = os.path.join(BUILD, "cc.dsk")
            shutil.copy(boot, dsk)
            cpctest.disc_remove(dsk, "NEOFETCH", "FM")
            subprocess.run(["iDSK", dsk, "-i", os.path.join(work, "NEOFETCH"), "-t", "2"],
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
            size = os.path.getsize(os.path.join(work, "NEOFETCH"))
        if cpctest.disc_free(dsk)[0] < 0:
            sys.exit("FAIL: the test disc is full")
        s = cctest.login(dsk)
        install(s)
        got = to_file(s)
        check("what cc makes of the source (%d bytes) writes what the disc's program writes" % size, got == plain, s)
        if got != plain:
            for a, b in zip(plain, got):
                if a != b:
                    print("      the disc's: %r\n      cc's:       %r" % (a, b))
                    break
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
