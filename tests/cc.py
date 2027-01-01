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
LinCPC from the code disc (cpk -s /media/fd0 install cc) and compile the same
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


def big_source():
    """tests/cc has no program that is larger than a bank; this is one, 30K in parts: classes with virtual
    functions at its two ends, which each call the other's; objects and pointers outside functions with
    values; errno, which is the library's; 120 functions that call one another, some of them back and
    forth between the parts. Only 15 bits count, as in tests/sdk.py."""
    L = ["#include <stdio.h>", "#include <string.h>", "#include <unistd.h>", "#include <fcntl.h>", "#include <iostream>",
         "using namespace std;", "int g[16];", 'char *names[4] = { "nought", "one", "two", "three" };', "int start = 7;",
         "int down(int n, int s);", "int far_away(char *s);",
         "class Shape {", "public:", "    int w;", "    Shape(int a) { w = a; }", "    virtual int area() { return w; }",
         '    virtual void name() { printf("shape\\n"); }', "    void both() { name(); cout << area() << endl; }", "};",
         "class Square : public Shape {", "public:", "    Square(int a) : Shape(a) { }", "    int area();", "    void name();", "};",
         "Square glob(9);", "Shape *make(int a);", "", "int up(int n, int s) {",
         "    if (n == 0) return s;", "    return down(n - 1, (s * 3 + n) & 0x7fff);", "}", ""]
    n = 120
    for i in range(n):
        k1, k2, k3 = 3 + i % 5, 2 + i % 4, (i * 37) % 251
        L += ["int f%d(int a, int b) {" % i,
              "    int s = (a * %d + b) & 0x7fff;" % k1,
              "    int j;",
              "    for (j = 0; j < %d; j++) s = (s + (j ^ %d) + g[(j + a) & 15]) & 0x7fff;" % (k2, k3)]
        if i % 5:
            L.append("    if (s & 1) s = (s + f%d(b & 255, a & 7)) & 0x7fff;" % (i - 1))
        if i % 40 == 7:
            L.append('    printf("f%d: %%d %%s\\n", s, names[s & 3]);' % i)
        L += ["    g[a & 15] = s & 255;", "    return s;", "}", ""]
    L += ["class Round : public Shape {", "public:", "    Round(int a) : Shape(a) { }", "    int area() { return w * 3; }",
          '    void name() { cout << "round "; }', "};",
          "int Square::area() { return w * w; }", 'void Square::name() { cout << "square "; }',
          "Shape *make(int a) { return a & 1 ? (Shape *)new Square(a) : (Shape *)new Round(a); }",
          "int down(int n, int s) {", "    if (n == 0) return s;", "    return up(n - 1, (s + n * 5) & 0x7fff);", "}",
          "int far_away(char *s) { return strlen(s) + strcmp(names[1], s); }",
          "int main(int argc, char **argv) {", "    int t = 1, i;", "    Shape *a[3];"]
    for i in range(n):
        j = (i * 7) % n                      # not in the order they are stored in
        L.append("    t = (t + f%d(t & 255, %d)) & 0x7fff;" % (j, i % 9))
        if i % 60 == 59:
            L.append('    printf("%d: %%d\\n", t);' % i)
    L += ["    for (i = 0; i < 3; i++) a[i] = make(i + start);", "    for (i = 0; i < 3; i++) a[i]->both();", "    glob.both();",
          '    printf("%d %d\\n", up(40, 1), far_away("one"));', "    errno = 0;",
          '    i = open("/nothere", O_RDONLY, 0);', '    printf("%d %d\\n", i, errno);',
          "    return 0;", "}", ""]
    return "\n".join(L)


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
        for name, opt in (("libc.lib", []), ("libcp.lib", ["--parts"])):
            r = sh([sys.executable, os.path.join(ROOT, "tools", "mklib.py"), "-o", os.path.join(work, name)] + opt)
            if r.returncode:
                return r.stdout
    for n, args in (("0", [src, "-o", out] + list(options)), ("1", []), ("2", [])):
        r = sh([os.path.join(stages, "cc" + n)] + args, cwd=work)
        if r.returncode:
            return r.stdout
    return None


# what must be refused, and how: checked with the stages on the PC
MISTAKES = [
    ("void f(int &a) { }\nint main() { f(3); }", "a reference needs a variable of its type"),
    ("void f(int &a) { }\nint main() { char c; f(c); }", "a reference needs a variable of its type"),
    ("int main() { int &r; }", "this is not expected here"),
    ("int g;\nint &r = g;\nint main() { }", "a reference outside functions is not supported"),
    ("struct P { int x; };\nvoid f(P p) { }\nint main() { }", "an object cannot be an argument: pass a reference or a pointer to it"),
    ("struct P { int x; };\nstruct Q { int x; };\nvoid f(const P &p) { }\nint main() { Q q; f(q); }", "a reference needs an object of its class"),
    ("void f(int a) { }\nvoid f(char *s) { }\nstruct P { int x; };\nint main() { P p; f(p); }", "no function of this name takes these arguments: f"),
    ("void f(int a) { }\nvoid f(char *s) { }\nint main() { f(1, 2); }", "no function of this name takes these arguments: f"),
    ("void f(int a, char b) { }\nvoid f(char a, int b) { }\nint main() { f('a', 'b'); }", "more than one function takes these arguments: f"),
    ("void f(int a) { }\nvoid f(int b) { }\nint main() { }", "defined twice: f"),
    ("class C { public: int g(int a) { return a; } int g(int b) { return 1; } };\nint main() { }", "a member is declared twice"),
    ("class C { public: int g(int a); };\nint C::g(char *s) { return 1; }\nint main() { }", "the class has no such member function"),
    ("class C { public: C(int a) { } C(char *s) { } };\nint main() { C c; }", "no constructor, or more than one, takes these arguments"),
    ("int &f() { return 5; }\nint main() { }", "a reference needs a variable of its type"),
    ("int main() { undefined = 5; }", "not declared: undefined"),
]


def mistakes(stages, tmp):
    wrong = 0
    os.makedirs(os.path.join(tmp, "src"), exist_ok=True)
    for text, want in MISTAKES:
        src = os.path.join(tmp, "src", "no.cpp")
        open(src, "w").write(text + "\n")
        said = host_compile(stages, src, os.path.join(tmp, "no"), tmp)
        if said is None or want not in said:
            wrong += 1
            print("   %r\n   should give: %s\n   and gave:    %s" % (text, want, said))
    print("%s: %d mistakes are refused, each with its reason" % ("FAIL" if wrong else "ok  ", len(MISTAKES)))
    return wrong == 0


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
                s.frames(10)            # (the number may not have been there yet: the row again)
                r = next((x for x in s.screen() if x.startswith(mark + "=")), r)
                return r[len(mark) + 1:].strip() == "0"
    return False


def swap(s, disc):
    """Another disc into the drive: unmounted first, so that LinCPC reads its catalogue anew."""
    until(s, "umount /media/fd0", "umnt", 1500)
    s.cpc.insert_disc(disc)
    s.frames(100)
    until(s, "mount /media/fd0", "mnt", 1500)


def cpk(s, pkgs, disc=None, back=None, frames=150000):
    """Install packages as a user does, with cpk from a disc that holds a repository (tools/mkrepo.py:
    the code disc, the csc disc ...). cpk itself comes from the boot disc the first time, so the disc
    in the drive then must be one with CPK. disc: the disc to install from (none: the one in the
    drive); back: the disc to put in afterwards. True when cpk says it is done."""
    if not getattr(s, "has_cpk", False):
        s.has_cpk = until(s, "cp /media/fd0/cpk /usr/bin/cpk", "lpcp") and \
            until(s, "chmod 755 /usr/bin/cpk", "lpch")
    if disc:
        swap(s, disc)
    ok = until(s, "cpk -y -s /media/fd0 install " + pkgs, "lpok", frames)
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
    names = [a for a in args if not a.startswith("-") and a != "mistakes"] or \
        sorted(os.path.splitext(os.path.basename(p))[0] for p in glob.glob(os.path.join(TESTS, "*.c"))) + ["big"]
    os.makedirs(BUILD, exist_ok=True)
    dsk = os.path.join(BUILD, "cc-native.dsk" if native else "cc.dsk")      # (the two may run at once)
    shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
    import cpctest                              # room for the programs: what the test does not use goes
    cpctest.disc_remove(dsk, "FM", *(() if native else ("CPK",)))
    dsk2 = dsk.replace(".dsk", "2.dsk")         # the large program and its source are on a disc of their own
    subprocess.run(["iDSK", dsk2, "-n"], stdout=subprocess.DEVNULL, check=True)
    def put(path, kind="2"):
        d = dsk2 if os.path.basename(path).split(".")[0] in ("BIG", "FM") else dsk
        subprocess.run(["iDSK", d, "-i", path, "-t", kind], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                       check=True)
        if cpctest.disc_free(d)[0] < 0:     # (iDSK says nothing: the file just loses its end)
            sys.exit("FAIL: %s does not fit on the test disc any more" % os.path.basename(path))
    want, keys, bad = {}, {}, 0
    with tempfile.TemporaryDirectory() as tmp:
        srcdir = os.path.join(tmp, "src")       # (a directory of sources: tests/cc, and the large one)
        os.mkdir(srcdir)
        for p in glob.glob(os.path.join(TESTS, "*")):
            shutil.copy(p, srcdir)
        open(os.path.join(srcdir, "big.c"), "w").write(big_source())
        for n in names:
            src = os.path.join(srcdir, n + ".c")
            want[n], keys[n] = expected(src, tmp), typed(src)
        if not native:
            stages = host_stages()
            for n in names:
                out = os.path.join(tmp, n.upper())
                err = host_compile(stages, os.path.join(srcdir, n + ".c"), out, tmp)
                if err is not None:
                    print("FAIL: %s does not compile\n%s" % (n, err))
                    return 1
                print("built %s: %d bytes" % (n, os.path.getsize(out)))
                put(out)
            if len(sys.argv) < 2 or "mistakes" in sys.argv:
                bad += not mistakes(stages, tmp)
            s = login(dsk)
            for n in names:
                if n == "big":
                    swap(s, dsk2)
                until(s, "cp /media/fd0/%s /usr/bin/%s; chmod 755 /usr/bin/%s" % (n, n, n), "cp")
                bad += not check(s, n, want[n], keys[n])
                s.line("rm /usr/bin/%s" % n); s.frames(60)
            return 1 if bad else 0
        # the real thing: sources on the disc, compiled in LinCPC
        for n in names:
            sh([sys.executable, os.path.join(ROOT, "tools", "cpmtext.py"), os.path.join(srcdir, n + ".c"), "-d", tmp])
            put(os.path.join(tmp, n.upper() + ".C"))
        if "big" in names:                  # and a program of real size, as it is
            shutil.copy(os.path.join(ROOT, "sdk", "examples", "fm.cpp"), os.path.join(srcdir, "fm.c"))
            sh([sys.executable, os.path.join(ROOT, "tools", "cpmtext.py"), os.path.join(srcdir, "fm.c"), "-d", tmp])
            put(os.path.join(tmp, "FM.C"))
            host_compile(host_stages(), os.path.join(srcdir, "fm.c"), "FMPC", tmp, ["-m", "24"])
            fmsize = os.path.getsize(os.path.join(tmp, "FMPC"))
    s = login(dsk)
    if not cpk(s, "cc", disc=os.path.join(ROOT, "dist", "lincpc-code.dsk"), back=dsk):
        print("FAIL: cpk does not install cc from the code disc")
        s.show("screen")
        return 1
    s.line("cd /tmp")
    for n in names:
        if n == "big":
            swap(s, dsk2)
            s.line("cd /tmp; cp /media/fd0/fm.c fm.c")
            done = until(s, "cc fm.c -o fm -m 24", "cc", 40000) and until(s, "ls -l fm", "ls") and \
                any(" %d " % fmsize in r for r in s.screen())
            print("%s cc in LinCPC makes the fm that it makes on the PC: %d bytes" % ("ok:  " if done else "FAIL:", fmsize))
            bad += not done
            if not done:
                s.show("screen")
            until(s, "rm fm fm.c fm.map", "rm")
        s.line("clear; cp /media/fd0/%s.c %s.c; cc %s.c -o /usr/bin/%s; echo cc=$?" % (n, n, n, n))
        if not s.wait_for("cc=0", frames=60000):
            bad += 1
            print("FAIL: %s does not compile in LinCPC" % n)
            s.show("screen")
            continue
        bad += not check(s, n, want[n], keys[n])
        s.line("rm /usr/bin/%s %s.c" % (n, n)); s.frames(60)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
