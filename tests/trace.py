#!/usr/bin/env python3
"""Test what the kernel gives a debugger: ptrace (src/k1/trace.asm) and the
breakpoint trap (trap_entry in src/low/core.asm).

    python3 tests/trace.py              (or: make test-trace)

Three C++ programs, built by tools/lcc.py, run in the headless emulator:

    tchild      calls work(n) three times, and says what it summed (and
                tchildp: the same in parts, with main in a part of its own)
    tspin       goes round a loop for ever
    tdbg        the debugger: starts tchild stopped (spawnfd), finds work in
                tchild.map, sets a breakpoint there, lets it run into it,
                reads and writes its registers and its memory, takes the
                breakpoint out and lets it end; then the same with the
                breakpoint left in and the debugger gone (SIGTRAP ends it);
                attaches to tspin; and what it must be refused

tdbg writes "ok:" or "FAIL:" for each thing it checks, and a last line with
how many; this script reads them off the screen with grep.

It wants an emulator with a RAM expansion: CPCEMU_DIR=build/cpcemu576.
"""
import os, re, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
BUILD = os.path.join(ROOT, "build", "trace")

CHILD = r"""#include <stdio.h>

int counter;

int work(int n)
{
    counter += n;
    return counter;
}

int main()
{
    int i;
    for (i = 1; i <= 3; i++)
        work(i);
    printf("child done %d\n", counter);
    return 0;
}
"""

SPIN = r"""int main()
{
    unsigned n = 0;
    for (;;)
        n++;
    return 0;
}
"""

DBG = r"""#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>

int bad, nchecks;

void check(const char *what, int ok)
{
    printf("%s %d %s\n", ok ? "ok:  " : "FAIL:", ++nchecks, what);
    if (!ok)
        bad++;
}

void checkv(const char *what, unsigned v, int ok)    // with what was seen
{
    printf("%s %d %s (%x)\n", ok ? "ok:  " : "FAIL:", ++nchecks, what, v);
    if (!ok)
        bad++;
}

unsigned hexv(const char *s)
{
    unsigned v = 0;
    for (; *s; s++) {
        int c = *s;
        if (c >= '0' && c <= '9')
            v = v * 16 + c - '0';
        else if (c >= 'A' && c <= 'F')
            v = v * 16 + c - 'A' + 10;
        else if (c >= 'a' && c <= 'f')
            v = v * 16 + c - 'a' + 10;
        else
            break;
    }
    return v;
}

int found_part, records;                // what offset_of saw too: the part, the R line

// the offset of function name in the map, or -1 (found_part: in which part)
int offset_of(const char *map, const char *name)
{
    char line[64], c;
    int fd = open(map, O_RDONLY, 0), n = 0, found = -1, part = -1;
    records = -1;
    if (fd < 0)
        return -1;
    while (read(fd, &c, 1) == 1) {
        if (c != '\n') {
            if (n < 63)
                line[n++] = c;
            continue;
        }
        line[n] = 0;
        n = 0;
        if (line[0] == 'P')
            part = atoi(line + 2);
        else if (line[0] == 'R')
            records = hexv(line + 2);
        else if (part >= 0 && line[0] == 'f' && !strcmp(line + 7, name)) {
            found = hexv(line + 2);
            found_part = part;
        }
    }
    close(fd);
    return found;
}

int start_stopped(const char *path)
{
    char fds[4];
    fds[0] = 0;
    fds[1] = 1;
    fds[2] = 2;
    fds[3] = 2;                         // traced by me, stopped before it starts
    return spawnfd(path, "", fds);
}

int main()
{
    struct regs r, r2;
    int pid, st, base, off, orig, bank, x, status, pid2;
    unsigned at;

    pid = start_stopped("/usr/bin/tchild");
    check("spawnfd starts a program traced", pid > 0);
    st = ptrace(PT_STATUS, pid, 0, 0);
    checkv("it is stopped before its first instruction", st, st == 1 + 256 * SIGTRAP);
    check("its registers can be read", ptrace(PT_GETREGS, pid, (unsigned)&r, 0) == 0);
    base = r.pc;                        // it starts at offset 0 of part 0
    bank = r.bank;
    off = offset_of("/usr/bin/tchild.map", "work");
    checkv("tchild.map says where work is", off, off > 0);
    at = base + off;
    orig = ptrace(PT_PEEK, pid, at, bank);
    check("the first byte of work can be read", orig >= 0);
    check("a breakpoint goes in", ptrace(PT_POKE, pid, at, 0xF7 + 256 * bank) == 0);
    check("and is there", ptrace(PT_PEEK, pid, at, bank) == 0xF7);
    check("it goes on", ptrace(PT_CONT, pid, 0, 0) == 0);
    st = ptrace(PT_WAIT, pid, 0, 0);
    checkv("and stops at the breakpoint", st, st == 1 + 256 * SIGTRAP);
    ptrace(PT_GETREGS, pid, (unsigned)&r, 0);
    checkv("its PC is on the breakpoint, in work", r.pc, r.pc == at && r.bank == bank);
    x = ptrace(PT_PEEK, pid, r.sp, 0) + 256 * ptrace(PT_PEEK, pid, r.sp + 1, 0);
    checkv("its stack holds the way back into main", x, x > base && x < at + 2000);
    x = ptrace(PT_PEEK, pid, r.sp + 2, 0);
    checkv("and the argument of work: 1", x, x == 1);
    r2 = r;
    r2.bc2 = 0x1234;
    r2.de = 0x4321;
    check("its registers can be written", ptrace(PT_SETREGS, pid, (unsigned)&r2, 0) == 0);
    ptrace(PT_GETREGS, pid, (unsigned)&r, 0);
    check("and read back so", r.bc2 == 0x1234 && r.de == 0x4321 && r.pc == at);
    check("the byte goes back", ptrace(PT_POKE, pid, at, orig + 256 * bank) == 0);
    check("a byte outside it is refused", ptrace(PT_PEEK, pid, 0x0100, 0) == -1);
    check("a byte of another bank too", ptrace(PT_PEEK, pid, at, bank ^ 1) == -1);
    check("it goes on to its end", ptrace(PT_CONT, pid, 0, 0) == 0);
    pid2 = wait(&status);
    checkv("and ends as it should", status, pid2 == pid && status == 0);
    check("then it is not there to trace", ptrace(PT_STATUS, pid, 0, 0) == -1);

    // a program in parts: the bank of a part, from its record (the R line of the map)
    pid = start_stopped("/usr/bin/tchildp");
    ptrace(PT_GETREGS, pid, (unsigned)&r, 0);
    x = offset_of("/usr/bin/tchildp.map", "__callmain");          // part 0, behind the copy of the data
    orig = ptrace(PT_PEEK, pid, r.pc + x, r.bank);
    ptrace(PT_POKE, pid, r.pc + x, 0xF7 + 256 * r.bank);
    ptrace(PT_CONT, pid, 0, 0);
    st = ptrace(PT_WAIT, pid, 0, 0);
    ptrace(PT_GETREGS, pid, (unsigned)&r2, 0);
    checkv("in parts: it stops where main is called, its data in place", r2.pc,
           st == 1 + 256 * SIGTRAP && r2.pc == r.pc + x && found_part == 0);
    ptrace(PT_POKE, pid, r.pc + x, orig + 256 * r.bank);
    x = offset_of("/usr/bin/tchildp.map", "main");
    checkv("the map says main is in a part of its own, and where the records are", found_part,
           x >= 0 && found_part > 0 && records >= 0);
    at = r2.iy + records + 4 * found_part;
    bank = ptrace(PT_PEEK, pid, at + 3, 0);
    at = ptrace(PT_PEEK, pid, at + 2, 0) * 256;
    orig = ptrace(PT_PEEK, pid, at + x, bank);                      // (two parts may share a bank,
    checkv("main, in a part loaded elsewhere, can be read", at, orig >= 0 && (at >> 8) != (r.pc >> 8));
    at = at + x;                                                    // at pages of their own)
    ptrace(PT_POKE, pid, at, 0xF7 + 256 * bank);
    ptrace(PT_CONT, pid, 0, 0);
    st = ptrace(PT_WAIT, pid, 0, 0);
    ptrace(PT_GETREGS, pid, (unsigned)&r2, 0);
    checkv("and it stops there", r2.pc, st == 1 + 256 * SIGTRAP && r2.pc == at);
    checkv("with that bank in the window", r2.bank * 256 + bank, r2.bank == bank);
    ptrace(PT_POKE, pid, at, orig + 256 * bank);
    ptrace(PT_CONT, pid, 0, 0);
    pid2 = wait(&status);
    checkv("then it ends as it should", status, pid2 == pid && status == 0);

    // a breakpoint left behind, and nobody to stop at it: SIGTRAP
    pid = start_stopped("/usr/bin/tchild");
    ptrace(PT_GETREGS, pid, (unsigned)&r, 0);
    ptrace(PT_POKE, pid, r.pc + off, 0xF7 + 256 * r.bank);
    check("let go with a breakpoint in it", ptrace(PT_DETACH, pid, 0, 0) == 0);
    pid2 = wait(&status);
    checkv("it ends with SIGTRAP there", status, pid2 == pid && status == 128 + SIGTRAP);

    // attach to a program that runs
    pid = spawn("/usr/bin/tspin", "");
    msleep(200);
    check("PT_ATTACH to a program that runs", ptrace(PT_ATTACH, pid, 0, 0) == 0);
    st = ptrace(PT_WAIT, pid, 0, 0);
    checkv("it stops, in its own code", st, st == 1 + 256 * SIGSTOP);
    check("its registers can be read", ptrace(PT_GETREGS, pid, (unsigned)&r, 0) == 0);
    check("a second debugger is refused", ptrace(PT_ATTACH, pid, 0, 0) == -1 && errno == EBUSY);
    check("let go, it runs on", ptrace(PT_DETACH, pid, 0, 0) == 0 && ptrace(PT_STATUS, pid, 0, 0) == -1);
    check("init is not to be traced", ptrace(PT_ATTACH, 1, 0, 0) == -1 && errno == EPERM);
    check("nor itself", ptrace(PT_ATTACH, getpid(), 0, 0) == -1 && errno == EPERM);
    kill(pid, SIGKILL);
    wait(&status);

    // A program whose code the kernel keeps in memory between its starts (plan item 198,
    // src/k2/keep.asm; tchildk is tchild built with lcc --keep). One that ended with a byte of
    // the debugger's in its code is not kept: the script looks, and starts it again.
    pid = spawn("/usr/bin/tchildk", "");
    pid2 = wait(&status);
    checkv("a program that may be kept runs to its end", status, pid2 == pid && status == 0);
    pid = start_stopped("/usr/bin/tchildk");                        // (from the code that was kept)
    ptrace(PT_GETREGS, pid, (unsigned)&r, 0);
    x = offset_of("/usr/bin/tchildk.map", "__callmain");
    orig = ptrace(PT_PEEK, pid, r.pc + x, r.bank);
    checkv("started again, traced: a breakpoint goes into its code", orig,
           orig >= 0 && orig != 0xF7 && ptrace(PT_POKE, pid, r.pc + x, 0xF7 + 256 * r.bank) == 0);
    ptrace(PT_DETACH, pid, 0, 0);
    pid2 = wait(&status);
    checkv("let go with the breakpoint in it, it ends with SIGTRAP", status, pid2 == pid && status == 128 + SIGTRAP);
    printf("tdbg: %s, %d checks\n", bad ? "FAILED" : "all ok", nchecks);
    return bad;
}
"""


def wait_row(s, mark, frames=6000):
    """Until a row of the screen starts with mark (the command line that was typed holds it too)."""
    for _ in range(0, frames, 10):
        if any(l.startswith(mark) for l in s.screen()[1:]):
            s.frames(20)
            return True
        s.frames(10)
    return False


def main():
    import cpctest
    import cc as cctest
    os.makedirs(BUILD, exist_ok=True)
    work = tempfile.mkdtemp(prefix="tracetest")
    bad = 0
    try:
        for name, src, extra in (("TCHILD", CHILD, []), ("TSPIN", SPIN, []), ("TDBG", DBG, ["--pages", "8"])):
            open(os.path.join(work, name.lower() + ".cpp"), "w").write(src)
            r = subprocess.run([sys.executable, os.path.join(ROOT, "tools", "lcc.py"), name.lower() + ".cpp",
                                "-o", name] + extra, cwd=work, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                               text=True)
            if r.returncode:
                sys.exit("FAIL: %s does not compile:\n%s" % (name, r.stdout))
        dsk = os.path.join(BUILD, "trace.dsk")
        shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
        cpctest.disc_remove(dsk, "FM", "CC", "CC1", "CC2", "LIBC.LIB")
        r = subprocess.run([sys.executable, os.path.join(ROOT, "tools", "lcc.py"), "tchild.cpp", "-o", "TCHILDP",
                            "--split", "40", "--pages", "8"], cwd=work, stdout=subprocess.PIPE,
                           stderr=subprocess.STDOUT, text=True)
        if r.returncode:
            sys.exit("FAIL: TCHILDP does not compile:\n%s" % r.stdout)
        r = subprocess.run([sys.executable, os.path.join(ROOT, "tools", "lcc.py"), "tchild.cpp", "-o", "TCHILDK",
                            "--keep", "--pages", "8"], cwd=work, stdout=subprocess.PIPE,
                           stderr=subprocess.STDOUT, text=True)
        if r.returncode:
            sys.exit("FAIL: TCHILDK does not compile:\n%s" % r.stdout)
        for f in ("TCHILD", "TCHILD.map", "TCHILDP", "TCHILDP.map", "TCHILDK", "TCHILDK.map", "TSPIN", "TDBG"):
            subprocess.run(["iDSK", dsk, "-i", os.path.join(work, f), "-t", "2"], check=True,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        s = cctest.login(dsk)
        for f in ("tchild", "tchildp", "tchildk", "tspin", "tdbg"):
            s.line("cp /media/fd0/%s /usr/bin/%s; chmod 755 /usr/bin/%s" % (f, f, f))
            s.settle()
        s.line("cp /media/fd0/tchild.map /usr/bin/tchild.map"); s.settle()
        s.line("cp /media/fd0/tchildp.map /usr/bin/tchildp.map"); s.settle()
        s.line("cp /media/fd0/tchildk.map /usr/bin/tchildk.map"); s.settle()
        s.frames(150)                           # (tchildk is not kept if it runs the moment it was written)
        s.line("clear; tdbg > /tmp/t; echo mark_$?", settle=0)
        ok = wait_row(s, "mark_", frames=9000)
        s.frames(50)
        # the summary and what failed first, then the "ok" lines in two halves (more than a screen;
        # the programs that tdbg runs write into the same file, so only these lines are looked at)
        s.line("clear; grep FAIL /tmp/t; grep tdbg: /tmp/t; echo mark_s_$?", settle=0)
        wait_row(s, "mark_s_", frames=900)
        rows = [l.rstrip() for l in s.text().split("\n")]
        fails = [l for l in rows if l.startswith("FAIL:")]
        want = next((int(m.group(1)) for l in rows for m in [re.search(r"^tdbg: .*, (\d+) checks", l)] if m), 0)
        seen = {}
        cmds = ["grep ok: /tmp/t | head -%d | tail -12" % n for n in range(12, want + 10, 10)]
        for k, cmd in enumerate(cmds):          # (12 lines at a time, overlapping: a long one takes two rows)
            s.line("clear; %s; echo mark_w%d_$?" % (cmd, k), settle=0)     # (a marker each: the last screen
            wait_row(s, "mark_w%d_" % k, frames=900)                        # is there until clear has run)
            for l in s.text().split("\n"):
                m = re.match(r"(ok:|FAIL:) +(\d+) ", l.rstrip())
                if m:
                    seen[int(m.group(2))] = l.rstrip()
        for l in fails:
            m = re.match(r"FAIL: +(\d+) ", l)
            if m:
                seen[int(m.group(1))] = l
        got = [seen[k] for k in sorted(seen)]
        for l in got:
            print(l)
        bad = sum(l.startswith("FAIL:") for l in got)
        if not ok or want < 30 or len(got) != want:
            print("FAIL: tdbg did not get to its end (%d of %d checks seen)" % (len(got), want))
            print("\n".join(rows))
            bad += 1
        # the program that may be kept ended with the debugger's breakpoint in its code: it is not
        # kept (ld_tab: no runs that are nobody's), and a start loads it from its file again
        tab = s.cpc.read_ram(s.sym["LD_TAB"], 48 * 4)
        kept = [k for k in range(0, 192, 4) if tab[k] == 0xFE]
        s.line("clear; tchildk; echo mark_k_$?", settle=0)
        wait_row(s, "mark_k_", frames=1500)
        rows = [l.rstrip() for l in s.text().split("\n")]
        fine = "mark_k_0" in rows and not kept
        print("%s: the code with the breakpoint in it was not kept, and the program runs from its file again"
              % ("ok" if fine else "FAIL"))
        if not fine:
            print(kept, rows)
            bad += 1
        s.line("clear; tchildk; echo mark_l_$?", settle=0)
        wait_row(s, "mark_l_", frames=1500)
        tab = s.cpc.read_ram(s.sym["LD_TAB"], 48 * 4)
        fine = "mark_l_0" in [l.rstrip() for l in s.text().split("\n")] and any(tab[k] == 0xFE for k in range(0, 192, 4))
        print("%s: and then from its code in memory, which is kept" % ("ok" if fine else "FAIL"))
        bad += not fine
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print("trace: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
