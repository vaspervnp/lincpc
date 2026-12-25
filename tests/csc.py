#!/usr/bin/env python3
"""Test csc, the C# compiler that runs in LinCPC (sdk/csc).

    python3 tests/csc.py [names]        (or: make test-csc)

Every program of tests/csc is run twice. Once by the real thing, "dotnet run"
(what it writes is remembered in build/csc until the source changes), and
once as csc and cc make it, in the headless emulator with a RAM expansion:
csc and cc's three stages built for the PC with g++ and gcc translate and
compile it the way they do on the CPC. The two must write the same lines. A
line "// input: text" of a test is typed into it. throws.cs ends with an
exception nobody catches: its message must be there and the status 1 (.NET: 134).

Then the programs of tests/csc/refused, which csc must refuse: the first
line of each says how ("// error: text").

Last, csc itself: built for LinCPC with tools/lcc.py, installed in the
emulator with cc and the runtime, it compiles two of the programs there and
they run (--native only: it takes a quarter of an hour).

It wants an emulator with a RAM expansion: CPCEMU_DIR=build/cpcemu576.
"""
import hashlib, os, re, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
TESTS = os.path.join(ROOT, "tests", "csc")
BUILD = os.path.join(ROOT, "build", "csc")
RUNTIME = os.path.join(ROOT, "sdk", "csc", "csrt.c")
bad = 0


def check(what, ok, show=None):
    global bad
    print("%s %s" % ("ok:  " if ok else "FAIL:", what))
    if not ok:
        bad += 1
        if show:
            print(show() if callable(show) else show)
    return ok


def dotnet():
    for exe in (shutil.which("dotnet"), os.path.expanduser("~/.dotnet/dotnet")):
        if exe and os.path.exists(exe):
            return exe
    return None


def typed(text):
    return re.findall(r"^// input: ?(.*)$", text, re.M)


def expected(exe, src):
    """What .NET writes (stdout) and its status, remembered until the source changes."""
    text = open(src).read()
    name = os.path.splitext(os.path.basename(src))[0]
    cache = os.path.join(BUILD, name + ".dotnet")
    stamp = hashlib.sha1(text.encode()).hexdigest()
    if os.path.exists(cache):
        lines = open(cache).read().split("\n")
        if lines[0] == stamp:
            return lines[2:], int(lines[1])
    work = os.path.join(BUILD, "dotnet", name)
    os.makedirs(work, exist_ok=True)
    shutil.copy(src, os.path.join(work, name + ".cs"))
    env = dict(os.environ, DOTNET_CLI_TELEMETRY_OPTOUT="1", DOTNET_NOLOGO="1")
    r = subprocess.run([exe, "run", name + ".cs"], cwd=work, env=env, text=True,
                       input="".join(l + "\n" for l in typed(text)), stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                       timeout=600)
    if "warning CS" in r.stdout or "error CS" in r.stdout:
        sys.exit("FAIL: dotnet does not take tests/csc/%s.cs as it is:\n%s%s" % (name, r.stdout, r.stderr))
    lines = r.stdout.rstrip("\n").split("\n")
    open(cache, "w").write("\n".join([stamp, str(r.returncode)] + lines))
    return lines, r.returncode


def host_csc():
    global RUNTIME
    RUNTIME = os.path.join(BUILD, "csc.rt")     # the runtime as csc has it on the CPC: with its index
    r = subprocess.run([sys.executable, os.path.join(ROOT, "tools", "mkcscrt.py"), os.path.join(ROOT, "sdk", "csc", "csrt.c"),
                        "-o", RUNTIME], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if r.returncode:
        sys.exit("FAIL: tools/mkcscrt.py:\n" + r.stdout)
    out = os.path.join(BUILD, "csc")
    r = subprocess.run(["g++", "-funsigned-char", "-w", "-o", out, os.path.join(ROOT, "sdk", "csc", "csc.cpp")],
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if r.returncode:
        sys.exit("FAIL: csc does not compile with g++:\n" + r.stdout)
    return out


def translate(csc, src, work):
    """csc on the PC: the C++ of the program in work, or what csc said."""
    base = os.path.splitext(os.path.basename(src))[0]
    r = subprocess.run([csc, src, "-c", base + ".cpp", "-r", RUNTIME], cwd=work, stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, text=True)
    return (base + ".cpp", None) if r.returncode == 0 else (None, r.stdout.strip())


def drop_trace(rows):
    """The rows without the line "   at 0:01a3 ..." written after an exception (tests/where.py looks at what it
    says; a line longer than the screen goes on in the next row), and whether there was one."""
    out, traced, more = [], False, False
    for r in rows:
        if more and re.match(r"^[0-9a-fA-F:]+( [0-9a-fA-F]:[0-9a-fA-F]{4})*$", r):
            more = len(r) >= 80
            continue
        more = False
        if re.match(r"^   at [0-9a-fA-F]:[0-9a-fA-F]{4}", r):
            traced, more = True, len(r) >= 80
            continue
        out.append(r)
    return out, traced


def main():
    import cpctest
    import cc as cctest
    args = [a for a in sys.argv[1:] if not a.startswith("-")]
    native = "--native" in sys.argv[1:]
    os.makedirs(BUILD, exist_ok=True)
    exe = dotnet()
    names = args or sorted(os.path.splitext(f)[0] for f in os.listdir(TESTS) if f.endswith(".cs"))
    csc = host_csc()
    stages = cctest.host_stages()
    work = tempfile.mkdtemp(prefix="csctest")
    want, built = {}, []
    try:
        for n in names:
            src = os.path.join(TESTS, n + ".cs")
            if exe:
                want[n] = expected(exe, src)
            cpp, err = translate(csc, src, work)
            if not check("csc translates %s" % n, cpp is not None, err):
                continue
            err = cctest.host_compile(stages, cpp, n.upper(), work, ["-m", "24"])
            if not check("cc compiles what csc made of %s (%s)" % (n, "%d bytes" % os.path.getsize(os.path.join(work, n.upper()))
                                                                if err is None else "no"), err is None, err):
                continue
            built.append(n)
        # the refusals
        refused = sorted(f for f in os.listdir(os.path.join(TESTS, "refused")) if f.endswith(".cs"))
        ok = 0
        for f in refused:
            text = open(os.path.join(TESTS, "refused", f)).read()
            msg = re.match(r"// error: (.*)", text).group(1)
            shutil.copy(os.path.join(TESTS, "refused", f), os.path.join(work, f))
            cpp, err = translate(csc, f, work)
            if cpp is None and err and msg in err and err.startswith(f.replace(".cs", ".cs(")):
                ok += 1
            else:
                check("csc refuses refused/%s with \"%s\"" % (f, msg), False, err or "it was translated")
        check("csc refuses %d programs it cannot translate, with the reason and the line" % len(refused), ok == len(refused))
        # the programs in LinCPC
        dsk = os.path.join(BUILD, "csc.dsk")
        shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
        cpctest.disc_remove(dsk, "FM", "NEOFETCH", "SERVICE", "HELLO", "CPK")
        dsk2 = dsk.replace(".dsk", "2.dsk")             # (the large one on a disc of its own)
        subprocess.run(["iDSK", dsk2, "-n"], stdout=subprocess.DEVNULL, check=True)
        built.sort(key=lambda n: n == "large")
        for n in built:
            subprocess.run(["iDSK", dsk2 if n == "large" else dsk, "-i", os.path.join(work, n.upper()), "-t", "2"],
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
        if cpctest.disc_free(dsk)[0] < 0:
            sys.exit("FAIL: the test programs do not fit on a disc any more")
        s = cctest.login(dsk)
        for n in built:
            if n == "large":
                cctest.swap(s, dsk2)
            s.line("clear; cp /media/fd0/%s /usr/bin/%s; chmod 755 /usr/bin/%s" % (n, n, n))
            s.settle()
            keys = typed(open(os.path.join(TESTS, n + ".cs")).read())
            s.line("clear; %s; echo rc=$?" % n, settle=0)
            for k in keys:
                s.frames(150)
                s.line(k, settle=20)
            if keys:
                s.ctrl("d")                             # CTRL+D: the end of the input
            for i in range(4000):
                s.frames(10)
                if any(l.startswith("rc=") for l in s.screen()[1:]):
                    break
            s.frames(10)
            rows = [l.rstrip() for l in s.screen()[1:]]
            k = next((i for i, l in enumerate(rows) if l.startswith("rc=")), len(rows))
            got = rows[len(keys):k]                     # (the lines typed are on the screen first)
            got, traced = drop_trace(got)
            status = int(rows[k][3:]) if k < len(rows) and rows[k][3:].isdigit() else -1
            if n in want:
                lines, code = want[n]
                if code == 134:                         # the exception's message is on the screen too
                    msg = next((l for l in got if l.startswith("Unhandled exception.")), None)
                    got = [l for l in got if l != msg]
                    ok = got == lines and status == 1 and msg is not None and traced
                    check("%s ends with an exception as in .NET, and where it was: %s" % (n, msg), ok,
                          lambda: "\n".join(rows))
                else:
                    check("%s writes what .NET writes (%d lines)" % (n, len(lines)), got == lines and status == code,
                          lambda: "\n".join(["wanted:"] + lines + ["got (status %d):" % status] + got))
            else:
                check("%s runs (%d lines; no dotnet to compare with)" % (n, len(got)), status == 0, lambda: "\n".join(rows))
            s.line("rm /usr/bin/%s" % n)
            s.settle()
        if native:
            native_test()
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print("csc: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


def native_test():
    """csc itself in LinCPC: cc from the code disc, csc and its runtime from the csc disc (dist/lincpc-csc.dsk),
    both with cpk."""
    import cpctest
    import cc as cctest
    dsk = os.path.join(ROOT, "dist", "lincpc-csc.dsk")
    if not os.path.exists(dsk):
        sys.exit("FAIL: dist/lincpc-csc.dsk is missing: run make first")
    mine = os.path.join(BUILD, "native.dsk")
    shutil.copy(dsk, mine)
    for n in ("hello", "classes"):
        data = open(os.path.join(TESTS, n + ".cs"), "rb").read()
        path = os.path.join(BUILD, n.upper() + ".CS")
        open(path, "wb").write(data + b"\x1a" * (-len(data) % 128))
        subprocess.run(["iDSK", mine, "-i", path, "-t", "2"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                       check=True)
    s = cctest.login(os.path.join(ROOT, "dist", "lincpc.dsk"))
    ok = cctest.cpk(s, "cc", disc=os.path.join(ROOT, "dist", "lincpc-code.dsk"))
    check("cpk installs cc from the code disc", ok, lambda: "\n".join(s.screen()))
    ok = cctest.cpk(s, "csc", disc=mine)
    check("cpk installs csc from its disc", ok, lambda: "\n".join(s.screen()))
    s.line("clear; mkdir /root/w; cp /media/fd0/hello.cs /root/w; cp /media/fd0/classes.cs /root/w; cd /root/w; echo ok")
    s.wait_for("ok", 3000)
    want = {n: expected(dotnet(), os.path.join(TESTS, n + ".cs"))[0] for n in ("hello", "classes")} if dotnet() else {}
    for n in ("hello", "classes"):
        s.line("clear; csc %s.cs; echo csc_%s=$?" % (n, n), settle=0)
        frames = 0
        mark = "csc_%s=" % n
        while frames < 150000 and not any(l.startswith(mark) for l in s.screen()[1:]):
            s.frames(100)
            frames += 100
        ok = any(l.startswith(mark + "0") for l in s.screen()[1:])
        check("csc compiles %s.cs inside LinCPC in %d seconds" % (n, frames // 50), ok, lambda: "\n".join(s.screen()))
        if not ok:
            continue
        s.line("clear; ./%s; echo run_%s=$?" % (n, n), settle=0)
        mark = "run_%s=" % n
        for i in range(3000):
            s.frames(10)
            if any(l.startswith(mark) for l in s.screen()[1:]):
                break
        rows = [l.rstrip() for l in s.screen()[1:]]
        k = next(i for i, l in enumerate(rows) if l.startswith(mark))
        got = rows[:k]
        if n in want:
            check("%s, compiled in LinCPC, writes what .NET writes" % n, got == want[n],
                  lambda: "\n".join(["wanted:"] + want[n] + ["got:"] + got))


if __name__ == "__main__":
    sys.exit(main())
