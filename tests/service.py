#!/usr/bin/env python3
"""Test service (sdk/examples/service.cpp) in the headless emulator.

    python3 tests/service.py [--cc]          (or: make test-service)

The SERVICE of the boot disc is installed and put through what it is for: it
lists the services of /etc/svctab, starts one without a terminal, finds it
again (from another login too), restarts and stops it, shows why one did not
start, refuses an ordinary user, and writes the table anew when there is
none. The program it starts and stops is /bin/sleep, under the name "nap";
a second one, written and compiled here, ignores SIGTERM, so that stopping it
takes SIGKILL.

--cc tests the source instead: the stages of cc, the compiler that runs on
the CPC, are built with the PC's gcc and compile service.cpp; that program
goes through the same and must say the same.

It wants an emulator with a RAM expansion: CPCEMU_DIR=build/cpcemu576. (The
program is 5K as a file and as much again when it runs: a 6128 without one
has no room for it.)
"""
import os, re, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cpctest
import cc as cctest

BUILD = os.path.join(ROOT, "build", "service")
bad = 0

STAY = """// a service that does not go when it is asked to
#include <unistd.h>
int main(void)
{
    signal(SIGTERM, 1);
    for (;;)
        sleep(60);
    return 0;
}
"""


def check(what, ok, s=None):
    global bad
    print("%s %s" % ("ok:  " if ok else "FAIL:", what))
    if not ok:
        bad += 1
        if s:
            s.show("screen")
    return ok


class Shell:
    """Command lines typed at the console; what each one wrote is kept."""

    def __init__(self, s):
        self.s = s
        self.said = []                      # (command, its lines, its exit status)

    def __call__(self, cmd, frames=3000):
        """Run a command line: (the lines it wrote, its exit status)."""
        s = self.s
        assert len(cmd) <= 48, cmd
        s.line("clear; %s; echo rc=$?" % cmd)
        n = 0
        while not any(l.startswith("rc=") for l in s.screen()) and n < frames:
            s.frames(10)
            n += 10
        s.frames(10)
        rows = [l.rstrip() for l in s.screen()]
        at = next((i for i, l in enumerate(rows) if l.startswith("rc=")), None)
        if at is None:
            self.said.append((cmd, rows, None))
            return rows, None
        out = [l for l in rows[1:at] if l]  # (row 0 is the status bar)
        rc = int(rows[at][3:] or -1)
        self.said.append((cmd, out, rc))
        return out, rc

    def told(self):
        """What service said, with the numbers of the processes left out."""
        return [(c, [re.sub(r"pid \d+", "pid N", l) for l in out], rc)
                for c, out, rc in self.said if "service" in c and not c.startswith("cp ")]


def pid(out, name="nap"):
    for l in out:
        m = re.match(r"%s: running, pid (\d+)$" % name, l)
        if m:
            return int(m.group(1))
    return None


def sleepers(sh, name="sleep"):
    """The processes of that name ps shows: (pid, parent, terminal)."""
    out, rc = sh("ps")
    return [(int(f[0]), int(f[1]), f[3]) for f in (l.split() for l in out) if f[-1:] == [name]]


def disc(name, service=None):
    """A copy of the boot disc with STAY on it, and with another SERVICE if one is given."""
    src = os.path.join(BUILD, "stay.cpp")
    open(src, "w").write(STAY)
    subprocess.run([sys.executable, os.path.join(ROOT, "tools", "lcc.py"), src, "-o", os.path.join(BUILD, "STAY"),
                    "--pages", "4"], stdout=subprocess.DEVNULL, check=True)
    dsk = os.path.join(BUILD, name)
    shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
    cpctest.disc_remove(dsk, "FM", *(["SERVICE"] if service else []))
    for f in [os.path.join(BUILD, "STAY")] + ([service] if service else []):
        subprocess.run(["iDSK", dsk, "-i", f, "-t", "2"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
    if cpctest.disc_free(dsk)[0] < 0:
        sys.exit("FAIL: the test disc is full")
    return dsk


def session(s, first):
    sh = Shell(s)
    if first:
        out, rc = sh("service")
        check("it is a program like any other now: before it is installed there is none", rc == 127, s)
    sh("cp /media/fd0/service /usr/bin/service", 6000)
    sh("chmod 755 /usr/bin/service")
    out, rc = sh("service")
    check("it lists the services of /etc/svctab, none of them up",
          out == ["telnetd: stopped", "hellendb: stopped"] and rc == 0, s)
    out, rc = sh("service nosuch status")
    check("a name that is not in the table", out == ["service: nosuch: no such service in /etc/svctab"] and rc == 1, s)
    usage = ["usage: service [name start|stop|restart|status]"]
    one = sh("service telnetd")
    two = sh("service telnetd bounce")
    check("how it is used, for half a command and for a word it does not know", one == (usage, 2) and two == (usage, 2), s)

    sh("echo nap:/bin/sleep 300 >>/etc/svctab")
    out, rc = sh("service nap status")
    check("the status of one that is stopped says so with 3", out == ["nap: stopped"] and rc == 3, s)
    out, rc = sh("service nap start")
    n = pid(out)
    ps = sleepers(sh)
    check("start: it runs (pid %s), without a terminal, a child of init" % n,
          rc == 0 and n is not None and ps == [(n, 1, "?")], s)
    out, rc = sh("service nap status")
    check("the status of one that is up", pid(out) == n and rc == 0, s)
    out, rc = sh("service nap start")
    check("started again, it is the same one and the only one", rc == 0 and pid(out) == n and sleepers(sh) == [(n, 1, "?")], s)

    s.line("exit")                          # the session ends; the service does not
    s.wait_for("lincpc login:")
    s.line("root")
    s.frames(30)
    s.line("lincpc")
    s.wait_for("root@lincpc")
    out, rc = sh("service nap status")
    check("after logout and a new login it is still there", pid(out) == n and rc == 0, s)

    out, rc = sh("service nap restart")
    m = pid(out)
    check("restart: another process (pid %s), and still one" % m,
          rc == 0 and m not in (None, n) and sleepers(sh) == [(m, 1, "?")], s)
    out, rc = sh("service")
    check("the list shows it up", out == ["telnetd: stopped", "hellendb: stopped", "nap: running, pid %s" % m] and rc == 0, s)

    s.line("su cpc")
    s.frames(100)
    out, rc = sh("service")
    listed = rc == 0 and len(out) == 3
    out, rc = sh("service nap status")
    listed = listed and pid(out) == m and rc == 0
    stop = sh("service nap stop")
    start = sh("service telnetd start")
    no = (["service: Operation not permitted"], 1)
    check("an ordinary user may look, not start or stop", listed and stop == no and start == no and sleepers(sh) == [(m, 1, "?")], s)
    s.line("exit")
    s.frames(60)

    out, rc = sh("service nap stop")
    check("stop: it says stopped, and the process is gone", out == ["nap: stopped"] and rc == 0 and sleepers(sh) == [], s)
    out, rc = sh("service nap stop")
    check("stopping what is stopped is no error", out == ["nap: stopped"] and rc == 0, s)

    sh("cp /media/fd0/stay /usr/bin/stay", 6000)   # one that ignores SIGTERM
    sh("chmod 755 /usr/bin/stay")
    sh("echo stay:/usr/bin/stay >>/etc/svctab")
    out, rc = sh("service stay start")
    n = pid(out, "stay")
    sh("kill %s" % n)
    s.frames(50)
    out, rc = sh("service stay status")
    deaf = n is not None and pid(out, "stay") == n and rc == 0
    out, rc = sh("service stay stop")
    check("one that ignores SIGTERM (kill leaves it there) is stopped all the same: SIGKILL",
          deaf and out == ["stay: stopped"] and rc == 0 and sleepers(sh, "stay") == [], s)

    out, rc = sh("service telnetd start")           # (this machine has no network board)
    check("one that cannot stay: did not start, and what it wrote into its log",
          out == ["telnetd: did not start", "telnetd: No such device"] and rc == 1, s)
    log, rc2 = sh("cat /var/log/telnetd.log")
    check("that is in /var/log/telnetd.log", log == ["telnetd: No such device"], s)
    out, rc = sh("service hellendb start")          # (and no HellenDB)
    check("one whose program is not there", out == ["hellendb: No such file or directory"] and rc == 1, s)

    sh("rm /etc/svctab")
    s.line("su cpc")
    s.frames(100)
    out, rc = sh("service")
    check("no table, and an ordinary user: it says so", out == ["/etc/svctab: No such file or directory"] and rc == 1, s)
    s.line("exit")
    s.frames(60)
    out, rc = sh("service")
    table, rc2 = sh("cat /etc/svctab")
    standard = open(os.path.join(ROOT, "rootfs", "etc", "svctab")).read().split("\n")
    check("no table, and root: the one LinCPC comes with is written again",
          out == ["telnetd: stopped", "hellendb: stopped"] and rc == 0 and table == [l for l in standard if l], s)
    return sh.told()


def main():
    os.makedirs(BUILD, exist_ok=True)
    told = session(cctest.login(disc("t.dsk")), True)
    if "--cc" in sys.argv[1:] and not bad:
        print("---- the same, as cc builds it ----")
        stages = cctest.host_stages()
        with tempfile.TemporaryDirectory() as work:
            shutil.copy(os.path.join(ROOT, "sdk", "examples", "service.cpp"), os.path.join(work, "service.cpp"))
            err = cctest.host_compile(stages, "service.cpp", "SERVICE", work, ["-m", "6"])
            if not check("cc compiles service.cpp" + (":\n" + err if err else ""), err is None):
                return 1
            dsk = disc("cc.dsk", os.path.join(work, "SERVICE"))
            size = os.path.getsize(os.path.join(work, "SERVICE"))
        got = session(cctest.login(dsk), False)
        check("what cc makes of the source (%d bytes) says what the disc's program says" % size, got == told[1:])
        if got != told[1:]:
            for a, b in zip(told[1:], got):
                if a != b:
                    print("      the disc's: %r\n      cc's:       %r" % (a, b))
                    break
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
