#!/usr/bin/env python3
"""if, while, until, for, break, continue and test in shell scripts (plan item 45; src/u1/sh.asm),
arithmetic, and loops at the prompt (plan item 214; src/u1/shx.asm, src/u1/shloop.asm).

    python3 tests/shscript.py            (or: make test-sh)

Each script below goes onto a copy of the boot disc, is copied into /tmp (the RAM file system: a
loop goes back in its file, which a floppy disc cannot do) and run there with "sh"; what it writes
must be what stands beside it. The last one runs from the floppy disc itself, where its loop must
stop with a message.
"""
import os, random, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
BUILD = os.path.join(ROOT, "build", "shscript")
bad = 0

SCRIPTS = [("glob.sh", r"""# the names that fit stand in order, whatever order the directory has
mkdir /tmp/g; cd /tmp/g
touch m2 b a10 a1 zz a2 M1 a b2 .dot a1b
echo *
echo a* : b? : ? : .d* : q*
echo /tmp/g/a* >o; cat o
rm a1*; echo [ab] a* z*
for f in *; do echo -$f; done
touch abcdefghijkl abcdefghijkm abcdefghijkn abcdefghijko abcdefghijkp
echo abc*; ls abc* >/dev/null; echo s=$?
echo /tmp/g/abc* /tmp/g/abc*; echo s=$?
for f in /tmp/g/* /tmp/g/*; do echo for-bad; done; echo end
cd /tmp; rm g/* g/.dot; echo g/*; rmdir g
""", """M1 a a1 a10 a1b a2 b b2 m2 zz
a a1 a10 a1b a2 : b2 : a b : .dot : q*
/tmp/g/a /tmp/g/a1 /tmp/g/a10 /tmp/g/a1b /tmp/g/a2
[ab] a a2 zz
-M1
-a
-a2
-b
-b2
-m2
-o
-zz
abcdefghijkl abcdefghijkm abcdefghijkn abcdefghijko abcdefghijkp
s=0
s=1
end
g/*"""), ("if.sh", r"""# if, elif, else; test and [
x=5
if test $x -eq 5; then
  echo if-ok
else
  echo if-bad
fi
if [ $x -lt 3 ]; then echo lt-bad; elif [ $x -ge 5 ]; then echo elif-ok; else echo else-bad; fi
if false; then echo f-bad; else echo else-ok; fi
if test -d /etc
then
  echo dir-ok
fi
if test -f /etc; then echo f-bad; fi
if test -f /etc/passwd && test -e /etc/passwd; then echo file-ok; fi
if [ "a b" = "a b" ]; then echo str-ok; fi    # a comment; with a ; in it
if [ ! -z "$x" ]; then echo not-ok; fi
if [ -n "" ]; then echo n-bad; else if [ -z "" ]; then echo z-ok; fi; fi
test 3 -gt -2; echo s=$?
[ a != a ]; echo s=$?
test 1 -eq x; echo s=$?
""", """if-ok
elif-ok
else-ok
dir-ok
file-ok
str-ok
not-ok
z-ok
s=0
s=1
s=2"""), ("loops.sh", r"""# for, while, until, break, continue
for w in one two three; do echo w-$w; done
touch /tmp/a1 /tmp/a2 /tmp/a3
for f in /tmp/a*
do
  echo has-$f
done
while test -f /tmp/a2; do
  echo while-once
  rm /tmp/a2
done
until test -f /tmp/a2; do echo until-once; touch /tmp/a2; done
for i in 1 2 3 4 5; do
  if test $i -eq 2; then continue; fi
  if test $i -eq 4; then
    break
  fi
  echo i-$i
done
for x in 1 2; do
  for y in a b; do
    if [ $y = b ]; then echo $x$y; else echo -; fi
  done
done
for e in; do echo e-bad; done
while true; do echo once; break; done; echo after
""", """w-one
w-two
w-three
has-/tmp/a1
has-/tmp/a2
has-/tmp/a3
while-once
until-once
i-1
i-3
-
1b
-
2b
once
after"""), ("arith.sh", r"""# whole numbers of 32 bits
x=7; y=-3; z=0x1F; t=none
echo $((1+2*3)) $(((1+2)*3)) $((x*y)) $((x/y)) $((x%y)) $((-x/3)) $((-x%3))
echo $((z)) $((0xff)) $((t+1)) $((nothing)) $((-5)) $((- - 5)) $((+4)) $(( x + 1 ))
echo $((x<y)) $((x>y)) $((x==7)) $((x!=7)) $((x<=7)) $((x>=8)) $((!x)) $((!0)) $((~5))
echo "$((x&&y))" "$((x&&0))" "$((0||0))" "$((0||y))" "$((6|9))" $((12&10)) $((12^10))
echo $((1<<30)) $((-64>>3)) $((1<<31)) $((2147483647)) $((2147483647+1))
echo $((123456*1000)) $((123456789/1000)) $((123456789%1000)) $((-2000000000/7))
echo $((-1<1)) $((-2147483647<2147483647)) $((2147483647>-5)) $((10-2-3)) $((100/5/2))
i=0; while [ $i -lt 5 ]; do i=$((i+1)); done; echo $i $((i*i)) $(($i+$x)) a$((i))b
false; echo $(($?+10)); echo "sum: $((2+2)), $x"; echo '$((1+1))' $( $(
for n in $((x+1)) $((x+2)); do echo n$n; done
""", r"""7 9 -21 -2 1 -2 -1
31 255 1 0 -5 5 4 8
0 1 1 0 1 0 0 1 -6
1 0 0 1 15 8 6
1073741824 -8 -2147483648 2147483647 -2147483648
123456000 123456 789 -285714285
1 1 1 5 10
5 25 12 a5b
11
sum: 4, 7
$((1+1)) $( $(
n8
n9""")]


def fuzz():
    """Lines of sums made at random, and bash's answers (numbers so small that 32 bits hold them)."""
    r = random.Random(214)

    def ex(d):
        if d == 0 or r.random() < 0.15:
            return str(r.randint(0, 99)) if r.random() < 0.8 else "%s%d" % (r.choice("-!~"), r.randint(1, 60))
        a, b, op = ex(d - 1), ex(d - 1), r.choice(["+", "-", "*", "/", "%", "<<", ">>", "<", ">", "<=", ">=", "==", "!=",
                                                   "&", "^", "|", "&&", "||", "+", "-", "*"])
        if op in ("<<", ">>"):
            b = str(r.randint(0, 5))
        if op in ("/", "%"):
            b = str(r.randint(1, 30))
        t = "%s%s%s" % (a, r.choice(["", " "]) + op + " ", b)
        return "(%s)" % t if r.random() < 0.4 else t
    lines, want = [], []
    while len(lines) < 20:
        e = [ex(2) for _ in range(3)]
        l = "echo " + " ".join('"$((%s))"' % x for x in e)
        w = subprocess.run(["bash", "-c", l], capture_output=True, text=True).stdout.strip()
        if len(l) < 97 and w and all(abs(int(v)) < 1 << 31 for v in w.split()):
            lines.append(l)
            want.append(w)
    return "\n".join(lines) + "\n", "\n".join(want)


SCRIPTS.append(("fuzz.sh",) + fuzz())

FLOPPY = ("fdloop.sh", "for w in a b; do echo fd-$w; done\necho fd-end\n",
          "fd-a\nsh: no loops on floppy")


def check(what, ok, show=None):
    global bad
    print("%s %s" % ("ok:  " if ok else "FAIL:", what))
    if not ok:
        bad += 1
        if show:
            print(show() if callable(show) else show)
    return ok


def tab(s, cpctest):
    """TAB at the prompt completes names as bash does (plan item 151)."""
    def rows():
        s.frames(120)
        return [r.rstrip() for r in s.screen()[1:] if r.strip()]

    def fresh(keys):
        s.ctrl("u")
        s.line("clear", settle=60)
        s.type(keys)
        return rows()

    s.line("mkdir /tmp/dir1; echo one > /tmp/dir1/alpha; echo two > /tmp/dir1/alto")
    s.line("echo b > /tmp/beta; cd /etc")
    r = fresh("cat pas\t")
    check("TAB: a file's name in the current directory, a space behind it", r == ["root@lincpc:/etc# cat passwd"], r)
    s.type("x\n")
    r = rows()
    check("the space is in the line: cat passwd x", any("x: No such file" in l for l in r), r)
    r = fresh("ls /tmp/d\t")
    check("a directory's name, a slash behind it", r == ["root@lincpc:/etc# ls /tmp/dir1/"], r)
    s.type("\t")
    r = rows()
    check("on into it: what its names share", r == ["root@lincpc:/etc# ls /tmp/dir1/al"], r)
    s.type("\t\t")
    r = rows()
    check("nothing to add: the second TAB lists them, and the line again",
          r == ["root@lincpc:/etc# ls /tmp/dir1/al", "alpha  alto", "root@lincpc:/etc# ls /tmp/dir1/al"], r)
    s.type("p\t\n")
    r = rows()
    check("a letter more and TAB: the one name, and the command runs",
          r[2:] == ["root@lincpc:/etc# ls /tmp/dir1/alpha", "/tmp/dir1/alpha", "root@lincpc:/etc#"], r)
    r = fresh("una\t-r\n")
    check("the line's first word: a command's name", r[0] == "root@lincpc:/etc# uname -r" and r[1].startswith("0.9."), r)
    r = fresh("cat /tmp/b\t")
    check("a file: a space, not a slash", r == ["root@lincpc:/etc# cat /tmp/beta"], r)
    r = fresh("cat ../tmp/dir1/alt x")
    for _ in range(2):
        s.press(cpctest.K_LEFT)
    s.type("\t\n")
    r = rows()
    check("in the middle of a line, a relative path: the rest goes in at the cursor",
          r[:2] == ["root@lincpc:/etc# cat ../tmp/dir1/alto  x", "two"], r)
    r = fresh("ls /tmp/zz\t\t")
    check("no such name: nothing happens", r == ["root@lincpc:/etc# ls /tmp/zz"], r)
    r = fresh("\t\tid\n")
    check("TAB on an empty line: nothing", r[:2] == ["root@lincpc:/etc# id", "uid=0(root) gid=0(root) groups=0(root)"], r)
    s.line("cd /")


def amp(s):
    """a & b: a runs in the background, b at once (plan item 223)."""
    import re

    def run(text, frames=60):
        s.line("clear", settle=60)
        s.line(text)
        s.frames(frames)
        r = [re.sub(r"^(\[\d\]) \d+$", r"\1 N", r.rstrip()) for r in s.screen()[1:] if r.strip()]
        return r[[text in l for l in r].index(True) + 1:]       # (above it: a job that ended)
    P = "root@lincpc:/#"
    s.line("cd /")
    r = run("sleep 1 & echo first; echo second")
    check("sleep & echo: the second does not wait", r == ["[1] N", "first", "second", P], r)
    r = run("sleep 1 >/tmp/n1& sleep 1 >/tmp/n2 & jobs; ls /tmp/n?", 90)
    check("two in the background, no spaces", r[:2] == ["[1] N", "[2] N"] and sum("Running  sleep 1" in l for l in r) == 2
          and r[-3:] == ["/tmp/n1", "/tmp/n2", P], r)
    s.frames(120)
    r = run("sleep 0 & false || echo fourth")
    check("|| looks at what is left of it", r[:2] == ["[1] N", "fourth"] and r[-1] == P, r)
    r = run("echo two 2>&1; cat '&1'; rm '&1'")
    check("2>&1 is not cut (nor is it done: the file is called &1)", r == ["two 2", P], r)
    r = run("echo \"a & b\" 'c;d' $((7 & 3)) $((4|1)) $(((1+2)*(6&3))) && echo e")
    check("quotes and $((...)) keep their & and |", r == ["a & b c;d 3 5 6", "e", P], r)
    r = run("id | cat >/tmp/n1 & sleep 1; cat /tmp/n1", 160)
    check("a pipeline in the background", r[0] == "[1] N" and r[-2:] == ["uid=0(root) gid=0(root) groups=0(root)", P], r)
    s.line("rm /tmp/n1 /tmp/n2")


def prompt(s, cpctest):
    """Blocks at the prompt and in sh -c (plan item 214)."""
    def rows():
        s.frames(120)
        return [r.rstrip() for r in s.screen()[1:] if r.strip()]

    def fresh(text, frames=0):
        s.line("clear", settle=60)
        s.line(text)
        s.frames(frames)
        return rows()
    P = "root@lincpc:/#"
    r = fresh("for i in a b c; do echo $i-$((1+1)); done")
    check("for on one line at the prompt", r[1:] == ["a-2", "b-2", "c-2", P], r)
    s.press(cpctest.K_UP)
    s.type("\n")
    r = rows()
    check("cursor up brings it back: the history is there", r[-5:] == [P + " for i in a b c; do echo $i-$((1+1)); done",
                                                                      "a-2", "b-2", "c-2", P], r)
    s.line("clear", settle=60)
    for l in ("n=3", "while [ $n -gt 0 ]", "do", "if [ $n = 2 ]; then", "echo two", "else echo n$n", "fi", "n=$((n-1))", "done"):
        s.line(l)
    r = rows()
    check("a while over nine lines, asked for with >", r == [P + " n=3", P + " while [ $n -gt 0 ]", "> do",
          "> if [ $n = 2 ]; then", "> echo two", "> else echo n$n", "> fi", "> n=$((n-1))", "> done", "n3", "two", "n1", P], r)
    r = fresh("echo $n; if [ $n = 0 ]; then echo zero; fi; echo end")
    check("the variables are the shell's; if behind another command", r[1:] == ["0", "zero", "end", P], r)
    s.line("clear", settle=60)
    s.line("for i in 1 2")
    s.ctrl("c")
    s.line("echo $?")
    r = rows()
    check("Ctrl+C at the > gives it up", r == [P + " for i in 1 2", "> ^C", P + " echo $?", "1", P], r)
    s.line("clear", settle=60)
    s.line("if true; then")
    s.ctrl("d")
    r = rows()
    check("and so does Ctrl+D, with a word", r[-2:] == ["sh: no fi or done", P] or r[-2:] == ["> sh: no fi or done", P], r)
    s.line("clear", settle=60)
    s.line("while true; do sleep 1; echo tick; done")
    s.frames(200)
    s.ctrl("c")
    s.frames(100)
    r = rows()
    n = len(r)
    s.frames(200)
    check("Ctrl+C ends a loop of programs", r[-1] == P and "tick" in r and rows() == r, (n, r))
    s.line("clear", settle=60)
    s.line("k=0; while true; do k=$((k+1)); done")
    s.frames(200)
    s.ctrl("c")
    s.frames(60)
    r = fresh("echo k $((k>5)) $?")
    check("Ctrl+C ends a loop that runs no program", r[1:] == ["k 1 0", P], r)
    r = fresh("ls -a /tmp")
    check("nothing of it is left in /tmp", not any(".sh0" in l for l in r), r)
    # (a bracket that is not closed takes the rest of the line with it)
    for e, m in (("1/0", "division by 0"), ("7%x", "division by 0"), ("1+", "$((...)) is wrong"), ("2 3", "$((...)) is wrong"),
                 ("(1", "$((...)) is wrong")):
        r = fresh("x=0; echo a$((%s)); echo s=$?" % e)
        check("$((%s)): said, and the command does not run" % e, r[1:] == ["sh: " + m] + ["s=1"] * (e != "(1") + [P], r)
    r = fresh("sh -c 'for i in 1 2; do echo c$i; done; echo x'; sh -c 'if true'; echo s=$?")
    check("sh -c with a loop; one that is not closed", r[-6:] == ["c1", "c2", "x", "sh: no fi or done", "s=1", P], r)
    r = fresh("if [ 1 = 1 ]; then echo a; fi; done")
    check("a done too many: said", r[1:] == ["a", "sh: if or loop wrong", P], r)
    r = fresh("done")
    check("a done alone is a command that is not there", r[1:] == ["sh: done: command not found", P], r)
    s.line("clear", settle=60)
    for i in range(4):
        s.line("sleep 2%d &" % i)
    s.line("jobs")
    r = rows()
    check("four jobs, each with its name (the fourth lay over the scripts' counters)",
          [l.split() for l in r[-5:-1]] == [["[%d]" % (i + 1), "Running", "sleep", "2%d" % i] for i in range(4)], r)
    s.frames(1300)
    s.line("")
    r = fresh("jobs")
    check("they end", r[1:] == [P], r)
    for i in range(3):
        s.line("sleep 60 &")
    r = fresh("for j in %1 %2 %3; do kill $j; done", 200)
    check("a loop kills three of them", "Done" in " ".join(r) and fresh("jobs")[-2:] == [P + " jobs", P], r)


def plain():
    """A plain 6128 has no memory for either: said, and nothing breaks."""
    import cpctest
    import cc as cctest
    s = cctest.login(os.path.join(ROOT, "dist", "lincpc.dsk"))

    def rows(text):
        s.line("clear", settle=60)
        s.line(text)
        s.frames(150)
        return [r.rstrip() for r in s.screen()[1:] if r.strip()]
    P = "root@lincpc:/root#"
    r = rows("for i in 1; do echo $i; done")
    check("128K: for at the prompt is not there", r[1] == "sh: for: command not found", r)
    r = rows("echo $((1+2)) x")
    check("128K: $((1+2)) stays as it is", r[1:] == ["$((1+2)) x", P], r)
    r = rows("free")
    print("  " + " | ".join(r[1:4]))


def main():
    if "--plain" in sys.argv:
        plain()
        print("shscript: %s" % ("all ok" if not bad else "%d FAILED" % bad))
        return 1 if bad else 0
    import cpctest
    import cc as cctest
    os.makedirs(BUILD, exist_ok=True)
    work = tempfile.mkdtemp(prefix="shscript")
    try:
        dsk = os.path.join(BUILD, "sh.dsk")
        shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
        for name, text, _ in SCRIPTS + [FLOPPY]:
            path = os.path.join(work, name.upper())
            open(path, "w").write(text)
            subprocess.run(["iDSK", dsk, "-i", path, "-t", "2"], check=True, stdout=subprocess.DEVNULL,
                           stderr=subprocess.DEVNULL)
        s = cctest.login(dsk)
        for name, _, want in SCRIPTS:
            cctest.until(s, "cp /media/fd0/%s /tmp/%s" % (name, name), "cp")
            s.line("clear; sh /tmp/%s > /tmp/out 2>&1; echo mark_x=$?" % name, settle=0)
            s.wait_for("mark_x=0", frames=6000, step=50)
            s.line("clear; cat /tmp/out", settle=0)
            s.frames(150)
            got = [r.rstrip() for r in s.screen()[1:] if r.strip() and not r.startswith("root@")]
            check(name, got == want.split("\n"), lambda: "got  %s\nwant %s" % (got, want.split("\n")))
        name, _, want = FLOPPY
        s.line("clear; sh /media/fd0/%s; echo mark_x" % name, settle=0)
        s.frames(600)
        got = [r.rstrip() for r in s.screen()[1:] if r.strip() and not r.startswith(("root@", "mark_x"))]
        check(name + " (on the floppy disc)", got == want.split("\n"),
              lambda: "got  %s\nwant %s" % (got, want.split("\n")))
        tab(s, cpctest)
        prompt(s, cpctest)
        amp(s)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print("shscript: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
