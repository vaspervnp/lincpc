#!/usr/bin/env python3
"""Test fm, the file manager (sdk/examples/fm.cpp), in the headless emulator.

    python3 tests/fm.py [--cc]         (or: make test-fm)

The FM of the boot disc is installed and driven by its keys: moving the bar,
the other panel, into a directory, a new directory, copy, view, move, delete
with and without an error, the frames in ASCII, and back to the shell with
the terminal as it was.

--cc tests the source instead: the stages of cc, the compiler that runs on
the CPC, are built with the PC's gcc and compile fm.cpp to the program that
is then put through the same keys.

It wants an emulator with a RAM expansion: CPCEMU_DIR=build/cpcemu576.
"""
import os, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cpctest
from cpctest import K_DOWN, K_LEFT
import cc as cctest

BUILD = os.path.join(ROOT, "build", "fm")
MOTD = str(os.path.getsize(os.path.join(ROOT, "rootfs", "etc", "motd")))      # (its size, as fm shows it)
INFO, MESSAGE = 22, 23              # the rows of the screen under the panels
bad = 0


def check(s, what, test, frames=1500):
    """Run until test(screen rows) holds."""
    global bad
    for _ in range(0, frames, 10):
        if test(s.screen()):
            print("ok:   %s" % what)
            return True
        s.frames(10)
    bad += 1
    print("FAIL: %s" % what)
    s.show("screen")
    return False


def key(s, k, times=1):
    for _ in range(times):
        if isinstance(k, str):
            s.type(k)
        else:
            s.press(k)
        s.frames(15)


def session(s):
    left = lambda r, i: r[i][:40]
    right = lambda r, i: r[i][40:]
    s.line("cd /etc; fm")
    check(s, "two panels", lambda r: " /etc " in left(r, 1) and " / " in right(r, 1) and "0Quit" in r[24]
          and r[INFO].startswith(" .. "))
    key(s, K_DOWN, 8)
    check(s, "the bar moves, the line below follows", lambda r: " motd " in r[INFO] and MOTD + " bytes" in r[INFO]
          and "-rw-r--r--" in r[INFO] and "/2026" in r[INFO])
    key(s, 9)
    check(s, "TAB: the other panel", lambda r: r[INFO].startswith(" bin "))
    key(s, K_DOWN, 9)
    check(s, "down to tmp", lambda r: r[INFO].startswith(" tmp "))
    key(s, 13)
    check(s, "ENTER: into the directory", lambda r: " /tmp " in right(r, 1) and "/.." in right(r, 2))
    key(s, "7")
    check(s, "7 asks for a name", lambda r: "new directory:" in r[MESSAGE])
    s.line("work")
    check(s, "the directory is made, the bar is on it", lambda r: "/work" in right(r, 3)
          and r[INFO].startswith(" work ") and "drwxr-xr-x" in r[INFO])
    key(s, 9)
    key(s, "5")
    check(s, "5 asks first", lambda r: "copy motd? (y/n)" in r[MESSAGE])
    key(s, "y")
    check(s, "the copy is in the other panel", lambda r: " motd " in right(r, 4) and MOTD in right(r, 4)
          and not r[MESSAGE].strip())
    key(s, "3")
    check(s, "3 shows the file", lambda r: " /etc/motd " in r[1] and "Welcome to LinCPC" in r[2] and "the end" in r[24])
    key(s, "0")
    check(s, "and 0 comes back", lambda r: "0Quit" in r[24] and " /tmp " in right(r, 1))
    key(s, 9)
    check(s, "the bar is on the copy", lambda r: r[INFO].startswith(" motd "))
    key(s, "6")
    check(s, "6 asks first, and says that there is one already", lambda r:
          "move over the one that is there: motd? (y/n)" in r[MESSAGE])
    key(s, "y")
    check(s, "moved: it has left /tmp", lambda r: " motd " not in right(r, 4) and " motd " in left(r, 10)
          and r[INFO].startswith(" work "))
    key(s, "8")
    check(s, "8 asks first", lambda r: "delete work? (y/n)" in r[MESSAGE])
    key(s, "n")
    check(s, "n: nothing happens", lambda r: "/work" in right(r, 3) and not r[MESSAGE].strip())
    key(s, "8")
    key(s, "y")
    check(s, "y: the directory is gone", lambda r: "/work" not in right(r, 3) and r[INFO].startswith(" .. "))
    key(s, 9)
    key(s, K_LEFT)
    key(s, K_DOWN)
    check(s, "a page up and one down", lambda r: r[INFO].startswith(" skel "))
    key(s, "8")
    key(s, "y")
    check(s, "what the system refuses is said", lambda r: "skel: Directory not empty" in r[MESSAGE])
    key(s, "7")
    s.line("a_name_that_is_too_long_for_a_directory")
    check(s, "a name that is too long is refused whole", lambda r: "too long a name: a_name" in r[MESSAGE]
          and " /etc " in left(r, 1) and r[INFO].startswith(" skel "))
    key(s, 13)
    check(s, "into skel", lambda r: " /etc/skel " in left(r, 1))
    key(s, 13)
    check(s, "and out by ..: the bar is where we came from", lambda r: " /etc " in left(r, 1)
          and r[INFO].startswith(" skel "))
    key(s, K_LEFT)
    key(s, 13)
    check(s, "up to /", lambda r: " / " in left(r, 1) and r[INFO].startswith(" etc "))
    key(s, K_LEFT)
    key(s, 13)
    check(s, "into /bin", lambda r: " /bin " in left(r, 1))
    for _ in range(70):                 # down to a program that runs until it is stopped
        s.settle(quiet=20)              # (a new page takes its time: no keys typed ahead)
        if s.screen()[INFO].startswith(" top "):
            break
        key(s, K_DOWN)
    key(s, 13)
    check(s, "ENTER runs a program", lambda r: r[1].startswith("top - up") and "PID USER" in r[3])
    s.ctrl("c")
    check(s, "CTRL+C ends the program, not fm", lambda r: any("-- a key to go back --" in l for l in r))
    key(s, " ")
    check(s, "and a key brings the panels back", lambda r: " /bin " in left(r, 1) and r[INFO].startswith(" top ")
          and "0Quit" in r[24])
    key(s, "0")
    check(s, "0: the shell again", lambda r: r[1].startswith("root@lincpc:/etc#") and not "".join(r[2:]).strip())
    s.line("echo typed in")
    check(s, "with its line editing", lambda r: r[2].startswith("typed in"))
    s.line("fm -a")
    check(s, "fm -a: frames of + - |", lambda r: r[1].startswith("+- /etc -") and r[2].startswith("|/.."))
    key(s, "q")
    check(s, "q leaves too", lambda r: r[1].startswith("root@lincpc:/etc#"))


def main():
    os.makedirs(BUILD, exist_ok=True)
    dsk = os.path.join(BUILD, "fm.dsk")
    shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
    name = "fm"
    if "--cc" in sys.argv[1:]:          # the program that cc makes of the source
        name = "fmcc"
        with tempfile.TemporaryDirectory() as tmp:
            out = os.path.join(tmp, "FMCC")
            err = cctest.host_compile(cctest.host_stages(), os.path.join(ROOT, "sdk", "examples", "fm.cpp"), out, tmp,
                                      ["-m", "24"])
            if err is not None:
                print("FAIL: fm.cpp does not compile with cc\n%s" % err)
                return 1
            print("cc built fm: %d bytes" % os.path.getsize(out))
            cpctest.disc_remove(dsk, "FM", "NEOFETCH", "SERVICE")       # (room for it: the boot disc is nearly full)
            subprocess.run(["iDSK", dsk, "-i", out, "-t", "2"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                           check=True)
        if cpctest.disc_free(dsk)[0] < 0:
            print("FAIL: no room on the test disc")
            return 1
    s = cctest.login(dsk)
    s.line("cp /media/fd0/%s /usr/bin/fm; chmod 755 /usr/bin/fm; echo rc=$?" % name)
    if not s.wait_for("rc=0", frames=1500):
        print("FAIL: fm is not on the disc")
        s.show("screen")
        return 1
    s.line("clear")
    session(s)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
