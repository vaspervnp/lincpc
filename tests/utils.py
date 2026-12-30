#!/usr/bin/env python3
"""find, sort, diff and man (sdk/utils, sdk/man, plan item 230).

    python3 tests/utils.py          (make test-utils) on the PC, with the sanitizers, beside GNU's; then in LinCPC
"""
import os, random, re, shutil, subprocess, sys, tempfile, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
bad = 0
C = dict(os.environ, LC_ALL="C")


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what), flush=True)
    if not ok:
        bad += 1
        if show is not None:
            print("     ", str(show() if callable(show) else show)[:1500], flush=True)
    return ok


def build(work, name, src):
    exe = os.path.join(work, name)
    r = subprocess.run(["g++", "-std=c++11", "-funsigned-char", "-Wall", "-Wno-unused-function", "-g", "-fsanitize=address,undefined",
                        "-fno-sanitize-recover=undefined", "-o", exe, os.path.join(ROOT, "sdk", src)], capture_output=True, text=True)
    check("%s builds cleanly with g++" % name, r.returncode == 0 and not r.stderr, r.stderr[:3000])
    return exe


def run(*cmd, **k):
    r = subprocess.run([str(c) for c in cmd], capture_output=True, env=C, **k)
    if b"Sanitizer" in r.stderr or b"runtime error" in r.stderr:
        check("no word from the sanitizers: %s" % (cmd,), False, r.stderr.decode()[:1500])
    return r.returncode, r.stdout, r.stderr


def finds(find, work):
    top = os.path.join(work, "t")
    for p in ("a/b/c", "a/empty", "x"):
        os.makedirs(os.path.join(top, p))
    rnd = random.Random(1)
    for i, p in enumerate(("a/one.txt", "a/b/TWO.TXT", "a/b/c/three.c", "x/four.c", "x/it's five", "six")):
        open(os.path.join(top, p), "wb").write(bytes(rnd.randrange(1, 3 << i << 9)))
        os.utime(os.path.join(top, p), (1700000000 + i * 5000,) * 2)
    for p in ("t", "t/a", "t/a/b", "t/a/b/c", "t/a/empty", "t/x"):
        os.utime(os.path.join(work, p), (1700000000,) * 2)
    for args in ("t", "t -type f", "t -type d", "t -name *.c", "t -iname *.txt", "t -name ?i*", "t -name *", "t -maxdepth 1", "t -maxdepth 0", "t/a t/x -name *.c", "t -type f -size +9", "t -type f -size -3",
                 "t -newer t/x/four.c", "t -name b -type d", "t -name nothing", "t/a/", "t -name [a-z]"):
        gnu = [a + "k" if re.fullmatch(r"[+-]\d+", a) else a for a in args.split()]
        if "[" in args:                         # (a [ is a letter here)
            continue
        a, b = run(find, *args.split(), cwd=work), run("find", *gnu, cwd=work)
        check("find " + args, sorted(a[1].split(b"\n")) == sorted(l.rstrip(b"/") for l in b[1].split(b"\n")) and a[0] == 0, (a, b))
    check("find alone: from here", sorted(run(find, cwd=top)[1].split()) == sorted(run("find", cwd=top)[1].split()))
    r = run(find, "none", "t/six", cwd=work)
    check("find: a place that is not there is said, the others go on", r[0] == 1 and r[1] == b"t/six\n" and b"none: No such file" in r[2], r)
    r = run(find, "t", "-type", "f", "-exec", "echo =: {}", cwd=work)
    check("find -exec: a command for each, with odd names too", len(r[1].splitlines()) == 5 and b"=: t/six" in r[1] and r[0] == 1 and b"a quote in it" in r[2], r)
    check("find: what it does not know", run(find, "-mtime", "3")[0] == 2 and run(find, "-name")[0] == 2 and run(find, "-type", "x")[0] == 2)
    r = run(find, "t/a", "-delete", "-name", "*.txt", cwd=work)
    check("find -delete: those alone", r[0] == 0 and not os.path.exists(top + "/a/one.txt") and os.path.exists(top + "/a/b/TWO.TXT"), r)
    r = run(find, "t/a", "-delete", cwd=work)
    check("and a whole tree, but for its first directory", os.listdir(top + "/a") == [] and os.path.exists(top + "/six"), r)


def sorts(sort, work):
    rnd = random.Random(2)
    words = [bytes(rnd.choice(b"abcABC xyz019.-") for _ in range(rnd.randrange(0, 30))) for _ in range(3000)]
    numbers = [b"%s%d%s x%d" % (rnd.choice([b"", b" ", b"-"]), rnd.randrange(10 ** rnd.randrange(1, 9)), rnd.choice([b"", b".5", b".25", b".50"]), rnd.randrange(9)) for _ in range(2000)]
    files = {"words": words, "numbers": numbers, "few": words[:9], "empty": [], "one": [b"alone"], "same": [b"x"] * 5000, "sorted": sorted(words), "long": [bytes([97 + i % 7]) * (i * 37 % 505) for i in range(400)]}
    for n, l in files.items():
        open(os.path.join(work, n), "wb").write(b"".join(x + b"\n" for x in l))
    open(os.path.join(work, "noend"), "wb").write(b"b\nc\na")
    left = lambda: [f for f in os.listdir("/tmp") if re.fullmatch(r"sort\d+\.\d+", f)]
    for n in list(files) + ["noend"]:
        for o in ("", "-r", "-n", "-u", "-f", "-rn", "-nu", "-k 2", "-t . -k 2", "-k 2 -n", "-fu"):
            if o == "-k 2 -n" and n != "numbers":       # (GNU's own order of lines without a second field is odd)
                continue
            a = run(sort, *o.split(), n, cwd=work)
            b = run("sort", *(["-b"] if "-k" in o and "-t" not in o else []), *o.split(), n, cwd=work)      # (ours: a field begins with its first letter)
            if "u" in o:                        # (which of the equal ones stays is each one's own affair)
                ok = len(a[1].splitlines()) == len(b[1].splitlines())
                if o == "-u":
                    ok = a[1] == b[1]
            else:
                ok = a[1] == b[1]
            if not ok or a[0]:
                check("sort %s %s" % (o, n), False, lambda: next(((x, y) for x, y in zip(a[1].splitlines(), b[1].splitlines()) if x != y), a[2]))
                break
        else:
            check("sort: %s, eleven ways" % n, True)
    check("sort: several files, one of them what comes in", run(sort, "few", "-", "one", cwd=work, input=b"zz\n")[1] == run("sort", "few", "-", "one", cwd=work, input=b"zz\n")[1])
    check("sort -o into the file it reads", run(sort, "-o", "words", "words", cwd=work)[0] == 0 and open(work + "/words", "rb").read() == b"".join(x + b"\n" for x in sorted(words)))
    r = run(sort, "none", "one", cwd=work)
    check("sort: a file that is not there", r[0] == 2 and r[1] == b"alone\n" and b"none" in r[2], r)
    check("sort: a line that is too long, an option that is none", run(sort, input=b"x" * 600 + b"\n")[0] == 2 and run(sort, "-z")[0] == 2)
    check("nothing is left in /tmp", not left(), left())


def diffs(diff, work):
    rnd = random.Random(3)

    def edit(l, n):
        l = list(l)
        for _ in range(n):
            k = rnd.randrange(3)
            at = rnd.randrange(len(l) + 1)
            if k == 0:
                l[at:at] = [b"new %d" % rnd.randrange(9) for _ in range(rnd.randrange(1, 4))]
            elif k == 1:
                del l[at:at + rnd.randrange(1, 4)]
            elif at < len(l):
                l[at] = b"other %d" % rnd.randrange(99)
        return l
    worst, wrong = 0, []
    for turn in range(120):
        n = rnd.choice([0, 1, 3, 10, 60, 300, 700])
        old = [b"line %d" % rnd.randrange(max(2, n // rnd.choice([1, 3, 20]))) for _ in range(n)]
        new = edit(old, rnd.choice([0, 1, 2, 5, 40, 150]))
        a, b = os.path.join(work, "old"), os.path.join(work, "new")
        open(a, "wb").write(b"\n".join(old) + (b"\n" if old and rnd.randrange(5) else b""))
        open(b, "wb").write(b"\n".join(new) + (b"\n" if new and rnd.randrange(5) else b""))
        same = open(a, "rb").read() == open(b, "rb").read()
        for how in ("", "-u"):
            r = run(diff, *how.split(), "old", "new", cwd=work)
            if r[0] != (0 if same else 1) or bool(r[1]) == same or r[2]:
                wrong.append((turn, how, r[0], r[2]))
                continue
            if same:
                continue
            shutil.copy(a, work + "/patched")
            p = subprocess.run(["patch", "-s", "-f", "patched"] + (["-u"] if how else ["-n"]), input=r[1], cwd=work, capture_output=True)
            if open(work + "/patched", "rb").read() != open(b, "rb").read():
                wrong.append((turn, how, "patch", p.stdout[:300], r[1][:300]))
        count = lambda t: sum(l[:2] in (b"< ", b"> ") for l in t.splitlines())
        m = count(run(diff, "old", "new", cwd=work)[1]), count(run("diff", "-d", "old", "new", cwd=work)[1])
        worst = max(worst, m[0] - m[1])
    check("diff: 120 pairs of files, normal and -u: patch makes the new file of the old one with them", not wrong, wrong[:3])
    check("and no more lines than GNU's shortest", worst == 0, worst)
    w = lambda n, b: open(os.path.join(work, n), "wb").write(b)
    w("p", b"One  two\nsame\nTHREE\n"), w("q", b"One two \nsame\nthree\n")
    check("diff -i, -b", [run(diff, *o, "p", "q", cwd=work)[0] for o in ([], ["-i"], ["-b"], ["-ib"])] == [1, 1, 1, 0])
    check("diff -q", run(diff, "-q", "p", "q", cwd=work)[1] == b"Files p and q differ\n" and run(diff, "-q", "p", "p", cwd=work) == (0, b"", b""))
    w("p", b"a\n" * 1300), w("q", b"b\n" * 1200)
    check("diff: files that are too long, that are not there, that have no line in common", run(diff, "p", "q", cwd=work)[0] == 2 and run(diff, "p", "none", cwd=work)[0] == 2)
    w("p", b"".join(b"%d\n" % i for i in range(1100))), w("q", b"".join(b"%d\n" % (i * 7919 % 100003) for i in range(1100)))
    r = run(diff, "p", "q", cwd=work)
    shutil.copy(work + "/p", work + "/patched")
    subprocess.run(["patch", "-s", "-f", "-n", "patched"], input=r[1], cwd=work, capture_output=True)
    check("(but it tells the whole of it)", r[0] == 1 and open(work + "/patched", "rb").read() == open(work + "/q", "rb").read())
    w("p", b"x" * 1000 + b"1\n" + b"y" * 400 + b"\nz\n"), w("q", b"x" * 1000 + b"2\n" + b"y" * 400 + b"\nz\n")
    check("diff: lines of any length", run(diff, "p", "q", cwd=work)[1] == run("diff", "p", "q", cwd=work)[1])


def manual(man, work):
    db = os.path.join(work, "man.db")
    r = subprocess.run([sys.executable, os.path.join(ROOT, "tools", "mkman.py"), db], capture_output=True, text=True)
    if not check("the pages are as man wants them", r.returncode == 0, r.stderr):
        return
    print("      " + r.stdout.strip())
    import mkman
    C["MANDB"] = db
    all_ = mkman.pages()
    names = [n for p in all_ for n in p[0].split(",")]
    progs = re.findall(r'PROG "([^"]+)"', open(os.path.join(ROOT, "src", "k1", "progs.asm")).read())
    check("every command of the system has its page, and those of this item", set(progs) | {"find", "sort", "diff", "man", "sh", "cpk"} <= set(names), set(progs) - set(names))
    words = lambda t: re.sub(rb"\s+", b" ", re.sub(rb"\x1b\[\dm", b"", t)).strip()
    wrong = []
    for p in all_:
        for n in p[0].split(","):
            r = run(man, n, cwd=work)
            if r[0] or words(r[1]) != words(("%s - %s\n%s" % (n, p[2], p[3])).encode()) or max(len(l) for l in r[1].split(b"\n")) > 79:
                wrong.append((n, r[1][:300]))
    check("each of them, whole, in lines of less than 80 (%d names)" % len(names), not wrong, wrong[:2])
    C["WIDTH"] = "38"
    r = run(man, "ls", cwd=work, input=b" " * 99)
    r2 = run(man, "sh", cwd=work, input=b"\r\rq")
    shown = re.sub(rb"\r *\r", b"", re.sub(rb"-- SPACE, RETURN or q --", b"", r[1]))
    check("in a window of 38 columns: a screen at a time, nothing lost", r[1].count(b"-- SPACE") == 1 and words(shown) == words(("ls - " + next(p for p in all_ if p[0] == "ls")[2] + "\n" + next(p for p in all_ if p[0] == "ls")[3]).encode()), r[1])
    check("RETURN a line, q leaves", r2[1].count(b"-- SPACE") == 3 and r2[1].count(b"\n") == 12, (r2[1].count(b"-- SPACE"), r2[1].count(b"\n")))
    del C["WIDTH"]
    r = run(man, cwd=work)
    check("man alone: all of them, by groups", set(",".join(r[1].decode().split()).split(",")) == set(names) | set(mkman.GROUPS), r[1])
    r = run(man, "-k", "DIRECTOR", cwd=work)
    check("man -k", r[0] == 0 and b"mkdir" in r[1] and b"sort" not in r[1], r)
    check("one that is not there", run(man, "nothing", cwd=work)[0] == 1 and run(man, "-k", "qqqq", cwd=work)[0] == 1 and run(man, "-z", cwd=work)[0] == 2)
    os.makedirs(work + "/man", exist_ok=True)
    open(work + "/man/mine", "w").write(" mine [-x]\n\nIt does something.\n-x\tmore of it\n")
    r = run(man, "mine", cwd=work)
    check("a page that a package brings", r[0] == 0 and b"-x              more of it" in r[1], r)


# ---- in LinCPC: 576K, the files from a disc, what is written goes back to it -------------------------
T_SH = """cp /media/fd0/find /usr/bin
cp /media/fd0/sort /usr/bin
cp /media/fd0/diff /usr/bin
cp /media/fd0/man /usr/bin
chmod 755 /usr/bin/find /usr/bin/sort /usr/bin/diff /usr/bin/man
mkdir /usr/share
mkdir /usr/share/man
cp /media/fd0/man.db /usr/share/man/man.db
cp /media/fd0/words.txt /tmp/words
cp /media/fd0/old.txt /tmp/old
cp /media/fd0/new.txt /tmp/new
cd /tmp
echo == sort
sort words > s1
echo sort=$?
echo == numbers
sort -r -n -u words > s2
echo == diff
diff old new > d1
echo diff=$?
diff -u old new > d2
ls /tmp > left
mkdir tree
mkdir tree/sub
echo 1 > tree/one.c
echo 2 > tree/sub/two.c
cp tree/one.c 'tree/sub/and 3'
echo == find
find tree -name '*.c' -exec 'cat {}' > f1
find tree -type f -exec 'echo {}' >> f1
find tree/sub -delete
find tree >> f1
find / -maxdepth 1 -type d | sort >> f1
echo == man
man sort > m1
man -k 'manual' >> m1
for f in s1 s2 d1 d2 f1 m1 left; do cp /tmp/$f /media/fd0/$f.out; done
echo == end
"""


def in_lincpc(work):
    import cc, cpctest
    from mcp import disc_file
    rnd = random.Random(5)
    words = b"".join(b"%d %s\n" % (rnd.randrange(500), bytes(rnd.choice(b"abcdefgh  AB") for _ in range(rnd.randrange(2, 24)))) for _ in range(1500))
    old = [b"line %d of the old file" % (i % 90) for i in range(600)]
    new = old[:100] + [b"put in"] * 3 + old[100:300] + old[320:500] + [b"another"] + old[501:] + [b"at the end"]
    files = {"words.txt": words, "old.txt": b"\n".join(old) + b"\n", "new.txt": b"\n".join(new) + b"\n", "t.sh": T_SH.encode()}
    for n, b in files.items():
        open(os.path.join(work, n), "wb").write(b)
    dsk = os.path.join(work, "u.dsk")
    shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
    idsk = "iDSK"
    data = os.path.join(work, "data.dsk")
    q = dict(check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    subprocess.run([idsk, data, "-n"], **q)
    b = os.path.join(ROOT, "build", "utils")
    for src, n in [(os.path.join(b, p), p) for p in ("FIND", "SORT", "DIFF", "MAN")] + [(os.path.join(b, "man.db"), "MAN.DB")] + [(os.path.join(work, n), n.upper()) for n in files]:
        d = open(src, "rb").read()
        to = os.path.join(work, "disc", n)
        os.makedirs(os.path.dirname(to), exist_ok=True)
        open(to, "wb").write(d + (b"\x1a" * (-len(d) % 128) if n.endswith((".TXT", ".SH")) else b""))
        subprocess.run([idsk, data, "-i", to, "-t", "2"], **q)
    if cpctest.disc_free(data)[0] < 0:
        sys.exit("FAIL: the test disc is full")
    s = cc.login(dsk)
    cc.swap(s, data)
    s.line("cp /media/fd0/t.sh /tmp/t.sh", 300)
    s.line("clear; sh /tmp/t.sh", 100)
    at, now, seen = {}, 0, ""
    while "== end" not in s.text() and now < 60000:
        s.frames(25)
        now += 25
        for m in re.findall(r"== (\w+)", s.text()):
            at.setdefault(m, now)
    s.frames(100)
    if not check("LinCPC: the script ran to its end", "== end" in s.text() and "sort=0" in s.text() and "diff=1" in s.text(), s.text()):
        return
    print("      sort 23K: %.0f s, by numbers %.0f s, diff of 600 lines twice: %.0f s, find: %.0f s" % ((at["numbers"] - at["sort"]) / 50, (at["diff"] - at["numbers"]) / 50, (at["find"] - at["diff"]) / 50, (at["man"] - at["find"]) / 50))
    got = lambda n: disc_file(s.cpc, n + ".OUT").rstrip(b"\x1a")
    gnu = lambda *a: subprocess.run(a, cwd=work, env=C, capture_output=True).stdout
    check("LinCPC: sort, in pieces", got("S1") == gnu("sort", "words.txt"), lambda: got("S1")[:200])
    check("LinCPC: sort -r -n -u", [l.split()[0] for l in got("S2").splitlines()] == [l.split()[0] for l in gnu("sort", "-rnu", "words.txt").splitlines()], lambda: got("S2")[:200])
    for n, how in (("D1", "-n"), ("D2", "-u")):
        shutil.copy(work + "/old.txt", work + "/patched")
        subprocess.run(["patch", "-s", "-f", how, "patched"], input=got(n), cwd=work, capture_output=True)
        check("LinCPC: diff %s: patch makes the new file with it" % (how if n == "D2" else ""), open(work + "/patched", "rb").read() == files["new.txt"], lambda: got(n)[:300])
    f = got("F1").decode().split("\n")
    check("LinCPC: find: names, -exec, -delete, and by a pipe into sort", sorted(f[:2]) == ["1", "2"] and sorted(f[2:5]) == sorted(["tree/one.c", "tree/sub/two.c", "tree/sub/and 3"])
          and sorted(f[5:8]) == ["tree", "tree/one.c", "tree/sub"] and f[8] == "/" and "/etc" in f and f[8:-1] == sorted(f[8:-1]), f)
    m = got("M1").decode()
    check("LinCPC: man", m.startswith(" sort - ") and "\n -t C " not in m and "-t C            fields" in m and "man             Read the manual" in m, m[:600])
    check("LinCPC: nothing is left of sort's pieces", b"sort" not in got("LEFT"), got("LEFT"))


def main():
    work = tempfile.mkdtemp(prefix="utils")
    finds(build(work, "find", "utils/find.cpp"), work)
    sorts(build(work, "sort", "utils/sort.cpp"), work)
    diffs(build(work, "diff", "utils/diff.cpp"), work)
    manual(build(work, "manexe", "man/man.cpp"), work)
    if os.environ.get("CPCEMU_DIR"):
        in_lincpc(work)
    if not bad:
        shutil.rmtree(work)
    print("utils: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
