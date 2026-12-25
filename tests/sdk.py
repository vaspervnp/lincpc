#!/usr/bin/env python3
"""Test the SDK: compile the programs in tests/sdk with tools/lcc.py, run
them inside LinCPC in the headless emulator and compare what they print
with the same sources compiled by the PC's g++ (or, for programs that use
LinCPC itself, with the lines in their "// expect:" comments).

    python3 tests/sdk.py [name ...]        (or: make test-sdk)
    python3 tests/sdk.py --parts [name ...]   (or: make test-parts)

--parts builds every program in several parts (tools/mklx.py --split), as
many as it can be cut into up to the 8 a program may have: the same answers
must come out when its functions are in different banks and its data is in
private memory.
"""
import glob, os, re, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import cpctest

BUILD = os.path.join(ROOT, "build", "sdk")


def typed(src):
    return re.findall(r"^// input: ?(.*)$", open(src).read(), re.M)


def expected(src, tmp):
    text = open(src).read()
    lines = re.findall(r"^// expect: ?(.*)$", text, re.M)
    if lines:
        return lines
    exe = os.path.join(tmp, "host")
    subprocess.run(["g++", "-w", "-o", exe, src], check=True)
    typed_in = "".join(l + "\n" for l in typed(src))      # the same keys for the PC's version
    return subprocess.run([exe], input=typed_in, stdout=subprocess.PIPE, text=True,
                          timeout=20).stdout.rstrip("\n").split("\n")


def big_source(n=200):
    """A program that no bank can hold: n functions that call one another, so the
    linker has to make several parts of it by itself (and more than the 30000 bytes
    that big2's first file may have: the compiler makes 40K of them). Only the low 15 bits of
    anything count, which a 16 bit int and the PC's agree on."""
    L = ["#include <stdio.h>", "", "int g[16];", ""]
    for i in range(n):
        k1, k2, k3 = 3 + i % 5, 2 + i % 4, (i * 37) % 251
        L += ["int f%d(int a, int b) {" % i,
              "    int s = (a * %d + b) & 0x7fff;" % k1,
              "    int j;",
              "    for (j = 0; j < %d; j++) s = (s + (j ^ %d) + g[(j + a) & 15]) & 0x7fff;" % (k2, k3)]
        if i % 5:
            L.append("    if (s & 1) s = (s + f%d(b & 255, a & 7)) & 0x7fff;" % (i - 1))
        if i % 20 == 7:
            L.append('    printf("f%d: %%d\\n", s);' % i)
        L += ["    g[a & 15] = s & 255;", "    return s;", "}", ""]
    L += ["int main() {", "    int t = 1;"]
    for i in range(n):
        j = (i * 7) % n                      # not in the order they are stored in
        L.append("    t = (t + f%d(t & 255, %d)) & 0x7fff;" % (j, i % 9))
        if i % 30 == 29:
            L.append('    printf("%d: %%d\\n", t);' % i)
    L += ['    printf("end %d\\n", t);', "    return 0;", "}", ""]
    return "\n".join(L)


def compile_one(src, out, parts):
    """-> the compiler's last line, or None with its complaints printed"""
    lcc = [sys.executable, os.path.join(ROOT, "tools", "lcc.py"), src, "-o", out]
    tries = [[]]
    if os.path.basename(src) == "big.cpp":  # the linker divides it by itself; its data needs room
        tries = [["--pages", "8"]]
    elif os.path.basename(src) == "big2.cpp":       # and so that one file does not hold it
        tries = [["--pages", "8", "--file-max", "30000"]]
    elif parts:
        tries = [["--split", str(n), "--pages", "16"] for n in (150, 300, 600, 1200, 2400, 4800)]
    for extra in tries:
        r = subprocess.run(lcc + extra, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        if r.returncode == 0:
            return r.stdout.strip().split("/")[-1]
        if "choose a larger --split" not in r.stdout:
            break
    print("FAIL: %s does not compile\n%s" % (os.path.basename(src), r.stdout))
    return None


disc_free = cpctest.disc_free


def run_disc(dsk, names, want, keys):
    """Boot LinCPC with the disc and run the programs on it. -> how many went wrong"""
    s = cpctest.LinCPC(dsk=dsk)
    s.wait_for("Enter the current date"); s.line("11/12/2026")
    s.wait_for("current time"); s.line("13:37:05")
    s.wait_for("lincpc login:"); s.line("root"); s.frames(30); s.line("lincpc")
    s.wait_for("root@lincpc")
    s.line("mount /media/fd0"); s.frames(200)
    bad = 0
    for n in names:
        s.line("cp /media/fd0/%s /usr/bin/%s; chmod 755 /usr/bin/%s" % (n, n, n)); s.frames(250)
        if n == "big2":                     # its last parts are in a second file: without it, nothing starts
            s.line("clear; %s; echo rc=$?" % n)
            s.wait_for("rc=", frames=3000)
            s.frames(20)
            if "Exec format error" not in s.text() or "end " in s.text():
                bad += 1
                print("FAIL: big2 without its second file")
                s.show("screen")
            s.line("cp /media/fd0/big2.1 /usr/bin/big2.1"); s.frames(250)
            s.line("chmod 755 /usr/bin/big2.1"); s.frames(60)
        s.line("clear; %s one two; echo rc=$?" % n)      # (clear: the line typed must not be taken for the answer)
        for text in keys[n]:
            s.settle()                      # typed before it is asked for, a line lands in the output
            s.line(text)
        ok = s.wait_for("rc=", frames=3000)
        s.frames(20)
        screen = [l.rstrip() for l in s.text().split("\n")]
        missing = [l for l in want[n] if l.rstrip() and l.rstrip() not in screen]
        if not ok or missing:
            bad += 1
            print("FAIL: %s" % n)
            for l in missing:
                print("   missing: %r" % l)
            s.show("screen")
        else:
            print("ok:   %s (%d lines)" % (n, len(want[n])))
        s.line("rm /usr/bin/%s" % n); s.frames(60)
        if n == "big2":
            s.line("rm /usr/bin/big2.1"); s.frames(60)
    return bad


def main():
    args = sys.argv[1:]
    parts = "--parts" in args
    args = [a for a in args if a != "--parts"]
    names = args or sorted(os.path.splitext(os.path.basename(p))[0]
                                   for p in glob.glob(os.path.join(ROOT, "tests", "sdk", "*.cpp")))
    os.makedirs(BUILD, exist_ok=True)
    want, keys, discs = {}, {}, []
    if parts and not args:                  # and one that needs several parts whatever is asked,
        names += ["big", "big2"]            # and the same in two files, as a program of more than 64K is
        open(os.path.join(BUILD, "big.cpp"), "w").write(big_source())
        open(os.path.join(BUILD, "big2.cpp"), "w").write(big_source())
    with tempfile.TemporaryDirectory() as tmp:
        for n in names:
            src = os.path.join(ROOT, "tests", "sdk", n + ".cpp")
            if n in ("big", "big2"):
                src = os.path.join(BUILD, n + ".cpp")
            exe = os.path.join(tmp, n.upper())
            said = compile_one(src, exe, parts)
            if said is None:
                return 1
            if n in ("big", "big2") and " parts " not in said:
                print("FAIL: %s was not divided: %s" % (n, said))
                return 1
            if n == "big2" and not os.path.exists(exe + ".1"):
                print("FAIL: big2 is in one file: %s" % said)
                return 1
            print("built %s" % said)
            size = os.path.getsize(exe) + (os.path.getsize(exe + ".1") if os.path.exists(exe + ".1") else 0)
            room = disc_free(discs[-1][0]) if discs else (0, 0)
            if size > room[0] or (size + 16383) // 16384 > room[1]:     # the disc is full: another one
                dsk = os.path.join(BUILD, "sdk%d.dsk" % (len(discs) + 1))
                shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
                cpctest.disc_remove(dsk, "FM", "CC", "CC1", "CC2", "MORE",  # not used here; MORE: a test is "more"
                                    "CPK", "NEOFETCH", "SERVICE")   # (and big wants 42K of the disc)
                discs.append((dsk, []))
            dsk = discs[-1][0]
            for f in [exe] + ([exe + ".1"] if os.path.exists(exe + ".1") else []):
                subprocess.run(["iDSK", dsk, "-i", f, "-t", "2"],
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
            if disc_free(dsk)[0] < 0:
                print("FAIL: %s does not fit on a disc" % n)
                return 1
            discs[-1][1].append(n)
            want[n] = expected(src, tmp)
            keys[n] = typed(src)
    bad = sum(run_disc(dsk, on_it, want, keys) for dsk, on_it in discs)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
