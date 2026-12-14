#!/usr/bin/env python3
"""Test where the private memory of processes goes (the HIGH areas of src/low/page.asm).

    python3 tests/areas.py              (or: make test-areas)

All processes share 64 pages of 256 bytes, 127 with a RAM expansion (the
screen then lives in base RAM page 1, src/low/term.asm), and an area must be
in one piece.
At boot /etc/rc can start a service (HellenDB takes 32 pages) by way of a
shell and `service`, which end afterwards and leave their pages free below
it. A large area therefore comes from the top and a small one from the
bottom: what is left for a C# program (24 pages) stays in one piece.

The same order here, without a network: a script (a shell of 6 pages)
starts a program of 32 pages with `service` (6 pages more) and ends; a program of 24
pages must then start, and so must a second small one beside it. The pages
used are read from /proc/meminfo. With the 512K expansion of the test machine
there are 127 pages: a program of 64 starts beside the service too.

Then more than fits (src/k2/area.asm): with the service asleep at the top, a
program of 96 pages can only start over part of it, and one of 32 started
beside them only over the first. The pages of whoever does not run wait in
the pool. Both programs fill their memory (malloc) with a pattern and read it
back again and again while they take turns: every byte must still be there,
the two programs and the service must have tables meanwhile, and once the
service has stopped too, no table may be left and the pool must have its
pages back (but the one kept for swapping).
"""
import os, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
BUILD = os.path.join(ROOT, "build", "areas")
NPROC = 24
bad = 0

BIG = r"""#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    printf("%s up\n", NAME);
    if (argc > 1)
        sleep(atoi(argv[1]));
    return 0;
}
"""

FILL = r"""#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    unsigned n = atoi(argv[1]), i;
    int seed = atoi(argv[2]), rounds = atoi(argv[3]), r;
    unsigned char *p = (unsigned char *)malloc(n);
    if (!p) {
        printf("%s: no memory\n", NAME);
        return 2;
    }
    for (i = 0; i < n; i++)
        p[i] = (unsigned char)(i * 7 + seed);
    for (r = 0; r < rounds; r++)
        for (i = 0; i < n; i++)
            if (p[i] != (unsigned char)(i * 7 + seed)) {
                printf("%s: byte %u changed\n", NAME, i);
                return 1;
            }
    printf("%s kept %u bytes\n", NAME, n);
    return 0;
}
"""


def check(what, ok, show=None):
    global bad
    print("%s %s" % ("ok:  " if ok else "FAIL:", what))
    if not ok:
        bad += 1
        if show:
            print(show() if callable(show) else show)
    return ok


def main():
    import cpctest
    import cc as cctest
    os.makedirs(BUILD, exist_ok=True)
    work = tempfile.mkdtemp(prefix="areastest")
    try:
        for name, pages in (("BIGA", 32), ("BIGB", 24), ("BIGC", 64)):
            open(os.path.join(work, "big.cpp"), "w").write('#define NAME "%s"\n' % name.lower() + BIG)
            subprocess.run([sys.executable, os.path.join(ROOT, "tools", "lcc.py"), "big.cpp", "-o", name,
                            "--pages", str(pages), "--no-map"], cwd=work, check=True, stdout=subprocess.DEVNULL)
        for name, pages in (("FILLA", 96), ("FILLB", 32)):
            open(os.path.join(work, "fill.cpp"), "w").write('#define NAME "%s"\n' % name.lower() + FILL)
            subprocess.run([sys.executable, os.path.join(ROOT, "tools", "lcc.py"), "fill.cpp", "-o", name,
                            "--pages", str(pages), "--no-map"], cwd=work, check=True, stdout=subprocess.DEVNULL)
        open(os.path.join(work, "S.SH"), "w").write("service big start\n")
        dsk = os.path.join(BUILD, "areas.dsk")
        shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
        cpctest.disc_remove(dsk, "FM", "LINPK")
        for f in ("BIGA", "BIGB", "BIGC", "FILLA", "FILLB", "S.SH"):
            subprocess.run(["iDSK", dsk, "-i", os.path.join(work, f), "-t", "2"], check=True,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        s = cctest.login(dsk)
        s.line("cp /media/fd0/biga /usr/bin/biga; cp /media/fd0/bigb /usr/bin/bigb")
        s.settle()
        s.line("cp /media/fd0/bigc /usr/bin/bigc; chmod 755 /usr/bin/bigc"); s.settle()
        s.line("cp /media/fd0/service /usr/bin/service; cp /media/fd0/s.sh /tmp/s.sh"); s.settle()
        s.line("chmod 755 /usr/bin/biga /usr/bin/bigb /usr/bin/service"); s.settle()
        s.line("clear; service > /dev/null; echo big:/usr/bin/biga 300 >> /etc/svctab"); s.settle()
        s.line("clear; sh /tmp/s.sh; echo mark_s_$?", settle=0)
        ok = s.wait_for("mark_s_0", frames=3000) and "big: running" in s.text()
        s.frames(100)
        s.line("clear; grep ProcPages /proc/meminfo; ps", settle=0)
        s.wait_for("PID", frames=1500); s.frames(100)
        before = s.text()
        check("a script starts a service of 32 pages with `service`, as /etc/rc does, and ends", ok and " biga" in before,
              lambda: before)
        check("/proc/meminfo counts 127 pages of process memory", " of 127 used" in before, lambda: before)
        s.line("clear; bigb; echo mark_b_$?", settle=0)
        ok = s.wait_for("mark_b_0", frames=3000) and "bigb up" in s.text()
        s.frames(20)
        check("then one of 24 pages starts beside it", ok, lambda: before + "\n" + s.text())
        s.line("clear; bigb 3 & ls / > /dev/null; echo mark_c_$?", settle=0)
        ok = s.wait_for("mark_c_0", frames=3000)
        s.frames(300)
        check("and a small one beside those two", ok and "Cannot allocate" not in s.text(), s.text)
        s.line("clear; bigc; echo mark_d_$?", settle=0)
        ok = s.wait_for("mark_d_0", frames=3000) and "bigc up" in s.text()
        s.frames(20)
        check("a program of 64 pages starts beside the service of 32", ok, s.text)

        # ---- more than fits: areas over others, whose pages wait in the pool ----
        word = lambda a: s.byte(a) | s.byte(a + 1) << 8
        tables = lambda: sum(1 for i in range(NPROC) if word(s.sym["AS_TAB"] + 2 * i))
        s.line("cp /media/fd0/filla /usr/bin/filla; cp /media/fd0/fillb /usr/bin/fillb"); s.settle()
        s.line("clear; chmod 755 /usr/bin/filla /usr/bin/fillb"); s.settle()
        free0 = word(s.sym["PAGES_FREE"])
        s.line("clear; filla 20000 3 6 &", settle=50)          # (& only ends a line)
        s.line("fillb 6000 5 40; echo mark_f_$?", settle=0)
        most = 0
        for _ in range(0, 60000, 100):
            s.frames(100)
            most = max(most, tables())
            if "filla kept" in s.text() and "mark_f_" in s.text().replace("mark_f_$?", ""):
                break
        s.frames(50)
        out = s.text()
        check("a program of 96 pages starts over part of the sleeping service, and one of 32 over it",
              "Cannot allocate" not in out and "no memory" not in out and "mark_f_0" in out, lambda: out)
        check("both find every byte they wrote while they take turns in the same pages",
              "filla kept 20000 bytes" in out and "fillb kept 6000 bytes" in out and "changed" not in out,
              lambda: out)
        check("meanwhile the three have tables of their pages in the pool (%d)" % most, most >= 3)
        s.line("clear; service big stop; echo mark_g_$?", settle=0)
        s.wait_for("mark_g_0", frames=3000)
        s.frames(200)
        s.line("clear"); s.settle()
        free1 = word(s.sym["PAGES_FREE"])
        check("once all have ended no table is left", tables() == 0, lambda: "%d tables" % tables())
        check("and the pool has its pages back, but the spare (%d before, %d after)" % (free0, free1),
              free1 >= free0 - 1, s.text)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print("areas: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
