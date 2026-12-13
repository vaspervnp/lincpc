#!/usr/bin/env python3
"""Test cc, the C compiler that runs inside LinCPC (sdk/cc).

    python3 tests/cc.py [name ...]             (or: make test-cc)

The three stages are C themselves, so they are first built with the PC's
gcc and run here: each program of tests/cc becomes an LX file that is then
run inside LinCPC in the headless emulator. What it prints is compared with
the same source compiled by g++ (or with its "// expect:" lines; "// input:"
lines are typed). This checks the compiler's logic, the library file and
the loader.

    python3 tests/cc.py --native [name ...]    (or: make test-cc-native)

does it for real: the stages cross-compiled by tools/lcc.py are installed in
LinCPC from the code disc (linpk -s /media/fd0 install cc) and compile the same
programs there.

A CPC 6128 by itself has too little memory for the compiler and even for
most of these programs, so both ways want an emulator with a RAM expansion:
CPCEMU_DIR=build/cpcemu576, which tools/cpcemu576.sh builds (make does both).
"""
import glob, os, re, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
BUILD = os.path.join(ROOT, "build", "cc")
SRC = os.path.join(ROOT, "sdk", "cc")
TESTS = os.path.join(ROOT, "tests", "cc")


def sh(cmd, **kw):
    return subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, **kw)


def typed(src):
    return re.findall(r"^// input: ?(.*)$", open(src).read(), re.M)


def expected(src, tmp):
    text = open(src).read()
    lines = re.findall(r"^// expect: ?(.*)$", text, re.M)
    if lines:
        return lines
    exe = os.path.join(tmp, "host")
    subprocess.run(["g++", "-w", "-x", "c++", "-o", exe, src], check=True)
    typed_in = "".join(l + "\n" for l in typed(src))
    return subprocess.run([exe], input=typed_in, stdout=subprocess.PIPE, text=True,
                          timeout=20).stdout.rstrip("\n").split("\n")


def host_stages():
    """The three stages as PC programs."""
    out = os.path.join(BUILD, "host")
    os.makedirs(out, exist_ok=True)
    for n in "012":
        r = sh(["gcc", "-w", "-o", os.path.join(out, "cc" + n), os.path.join(SRC, "cc%s.c" % n)])
        if r.returncode:
            sys.exit("cc%s.c does not compile on the PC:\n%s" % (n, r.stdout))
    return out


def host_compile(stages, src, out, work, options=()):
    """Compile src to the LX file out the way the CPC would: None, or what went wrong."""
    if not os.path.isdir(os.path.join(work, "include")):
        shutil.copytree(os.path.join(SRC, "include"), os.path.join(work, "include"))
        r = sh([sys.executable, os.path.join(ROOT, "tools", "mklib.py"), "-o", os.path.join(work, "libc.lib")])
        if r.returncode:
            return r.stdout
    for n, args in (("0", [src, "-o", out] + list(options)), ("1", []), ("2", [])):
        r = sh([os.path.join(stages, "cc" + n)] + args, cwd=work)
        if r.returncode:
            return r.stdout
    return None


def login(dsk):
    import cpctest
    s = cpctest.LinCPC(dsk=dsk)
    s.wait_for("Enter the current date"); s.line("11/12/2026")
    s.wait_for("current time"); s.line("13:37:05")
    s.wait_for("lincpc login:"); s.line("root"); s.frames(30); s.line("lincpc")
    s.wait_for("root@lincpc")
    s.line("mount /media/fd0"); s.frames(200)
    return s


def until(s, cmd, mark, frames=3000):
    """Run a command line and wait for "mark=status" at the start of a row: True when the status is 0."""
    s.line("clear; %s; echo %s=$?" % (cmd, mark), settle=0)
    n = 0
    while n < frames:
        s.frames(50)
        n += 50
        for r in s.screen():
            if r.startswith(mark + "="):
                s.frames(10)
                return r[len(mark) + 1:].strip() == "0"
    return False


def swap(s, disc):
    """Another disc into the drive: unmounted first, so that LinCPC reads its catalogue anew."""
    until(s, "umount /media/fd0", "umnt", 1500)
    s.cpc.insert_disc(disc)
    s.frames(100)
    until(s, "mount /media/fd0", "mnt", 1500)


def linpk(s, pkgs, disc=None, back=None, frames=150000):
    """Install packages as a user does, with linpk from a disc that holds a repository (tools/mkrepo.py:
    the code disc, the csc disc ...). linpk itself comes from the boot disc the first time, so the disc
    in the drive then must be one with LINPK. disc: the disc to install from (none: the one in the
    drive); back: the disc to put in afterwards. True when linpk says it is done."""
    if not getattr(s, "has_linpk", False):
        s.has_linpk = until(s, "cp /media/fd0/linpk /usr/bin/linpk", "lpcp") and \
            until(s, "chmod 755 /usr/bin/linpk", "lpch")
    if disc:
        swap(s, disc)
    ok = until(s, "linpk -y -s /media/fd0 install " + pkgs, "lpok", frames)
    if back:
        swap(s, back)
    return ok


def check(s, n, want, keys, frames=3000):
    """Run program n (it is in /usr/bin), feed it keys and look for the lines of want."""
    s.line("clear; %s one two; echo rc=$?" % n)
    for text in keys:
        s.settle()                          # typed before it is asked for, a line lands in the output
        s.line(text)
    ok = s.wait_for("rc=", frames=frames)
    s.frames(20)
    screen = [l.rstrip() for l in s.text().split("\n")]
    missing = [l for l in want if l.rstrip() and l.rstrip() not in screen]
    if ok and not missing:
        print("ok:   %s (%d lines)" % (n, len(want)))
        return True
    print("FAIL: %s" % n)
    for l in missing:
        print("   missing: %r" % l)
    s.show("screen")
    return False


def main():
    args = sys.argv[1:]
    native = "--native" in args
    names = [a for a in args if not a.startswith("-")] or \
        sorted(os.path.splitext(os.path.basename(p))[0] for p in glob.glob(os.path.join(TESTS, "*.c")))
    os.makedirs(BUILD, exist_ok=True)
    dsk = os.path.join(BUILD, "cc-native.dsk" if native else "cc.dsk")      # (the two may run at once)
    shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
    import cpctest                              # room for the programs: what the test does not use goes
    cpctest.disc_remove(dsk, "FM", *(() if native else ("LINPK",)))
    def put(path, kind="2"):
        subprocess.run(["iDSK", dsk, "-i", path, "-t", kind], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                       check=True)
        if cpctest.disc_free(dsk)[0] < 0:   # (iDSK says nothing: the file just loses its end)
            sys.exit("FAIL: %s does not fit on the test disc any more" % os.path.basename(path))
    want, keys, bad = {}, {}, 0
    with tempfile.TemporaryDirectory() as tmp:
        for n in names:
            src = os.path.join(TESTS, n + ".c")
            want[n], keys[n] = expected(src, tmp), typed(src)
        if not native:
            stages = host_stages()
            for n in names:
                out = os.path.join(tmp, n.upper())
                err = host_compile(stages, os.path.join(TESTS, n + ".c"), out, tmp)
                if err is not None:
                    print("FAIL: %s does not compile\n%s" % (n, err))
                    return 1
                print("built %s: %d bytes" % (n, os.path.getsize(out)))
                put(out)
            s = login(dsk)
            for n in names:
                s.line("cp /media/fd0/%s /usr/bin/%s; chmod 755 /usr/bin/%s" % (n, n, n)); s.frames(250)
                bad += not check(s, n, want[n], keys[n])
                s.line("rm /usr/bin/%s" % n); s.frames(60)
            return 1 if bad else 0
        # the real thing: sources on the disc, compiled in LinCPC
        for n in names:
            sh([sys.executable, os.path.join(ROOT, "tools", "cpmtext.py"), os.path.join(TESTS, n + ".c"), "-d", tmp])
            put(os.path.join(tmp, n.upper() + ".C"))
    s = login(dsk)
    if not linpk(s, "cc", disc=os.path.join(ROOT, "dist", "lincpc-code.dsk"), back=dsk):
        print("FAIL: linpk does not install cc from the code disc")
        s.show("screen")
        return 1
    s.line("cd /tmp")
    for n in names:
        s.line("clear; cp /media/fd0/%s.c %s.c; cc %s.c -o /usr/bin/%s; echo cc=$?" % (n, n, n, n))
        if not s.wait_for("cc=0", frames=40000):
            bad += 1
            print("FAIL: %s does not compile in LinCPC" % n)
            s.show("screen")
            continue
        bad += not check(s, n, want[n], keys[n])
        s.line("rm /usr/bin/%s %s.c" % (n, n)); s.frames(60)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
