#!/usr/bin/env python3
"""if, while, until, for, break, continue and test in shell scripts (plan item 45; src/u1/sh.asm).

    python3 tests/shscript.py            (or: make test-sh)

Each script below goes onto a copy of the boot disc, is copied into /tmp (the RAM file system: a
loop goes back in its file, which a floppy disc cannot do) and run there with "sh"; what it writes
must be what stands beside it. The last one runs from the floppy disc itself, where its loop must
stop with a message.
"""
import os, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
BUILD = os.path.join(ROOT, "build", "shscript")
bad = 0

SCRIPTS = [("if.sh", r"""# if, elif, else; test and [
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
after""")]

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


def main():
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
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print("shscript: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
