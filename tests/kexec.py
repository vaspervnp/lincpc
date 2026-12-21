#!/usr/bin/env python3
"""The system upgraded by cpk (plan item 149: package base, kexec), in 1984 with its M4 Board.

    python3 tests/kexec.py /path/to/1984     (the 1985 fork's Windows build; EMU1984=...)

Two systems are built: B, whose kernel says release 0.9.T, goes into a repository on the SD card
(package base); A, as the sources are, onto the boot disc. Both have the test's /etc/rc.

  1. the disc's system A boots, and `cpk install base` from the card's repository puts B's six
     files into /mnt/boot, kexec into /usr/bin and its line into /etc/rc;
  2. after a power cut the disc boots A again, kexec starts B from the card, and B's own boot
     finds itself there and goes on: uname says 0.9.T;
  3. with /mnt/boot/TRYING left behind (a system that did not come up), A stays, and says so;
     kexec -r takes the mark away;
  4. booted from A's ROMs (a ROM board, |LINCPC) instead of the disc: B starts as well.
"""
import os, shutil, subprocess, sys, tempfile, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
bad = 0


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        bad += 1
        if show is not None:
            print(show() if callable(show) else show)
    return ok


RC = ("mount /mnt\nmount /usr\nchmod 755 /usr/bin/cpk\nuname -r >> /mnt/U.TXT\nsh /mnt/T.SH\n")
# (kexec -i changes /etc/rc while the shell is reading it, in this test only: the shell goes on from
# its place in the longer file, and the script's last line runs a second time. So: appended, and the
# checks look for what the first run wrote.)
T1 = ("cpk -y -s /mnt/repo/0.9.0 install base >> /mnt/I.TXT\nkexec > /mnt/K1.TXT\ncat /etc/rc > /mnt/RC.TXT\n"
      "sync\necho > /mnt/A1.TXT\n")
T2 = "kexec > /mnt/K2.TXT\necho > /mnt/A2.TXT\n"
T3 = "kexec > /mnt/K3.TXT\nkexec -r > /mnt/R3.TXT\necho > /mnt/A3.TXT\n"


def stop_1984(work):
    tag = os.path.basename(work)
    r = subprocess.run(["powershell.exe", "-NoProfile", "-Command",
                        "Get-CimInstance Win32_Process -Filter \"Name='1984.exe'\" | "
                        "? { $_.CommandLine -like '*%s*' } | %% { $_.ProcessId }" % tag],
                       capture_output=True, text=True)
    for pid in r.stdout.split():
        subprocess.run(["taskkill.exe", "/PID", pid, "/F"], capture_output=True)


def quiet(cmd):
    r = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
    if r.returncode:
        sys.exit("kexec test: %s failed:\n%s" % (" ".join(cmd), (r.stdout + r.stderr)[-800:]))


def build_id():
    return subprocess.run([sys.executable, os.path.join(ROOT, "tools", "kstamp.py"), "--build"],
                          capture_output=True, text=True).stdout.strip()


def main():
    emu = sys.argv[1] if len(sys.argv) > 1 else os.environ.get("EMU1984")
    if not emu or not os.path.isfile(os.path.join(emu, "1984.exe")):
        sys.exit("usage: tests/kexec.py /path/to/1984 (a folder with 1984.exe of the 1985 fork)")
    work = tempfile.mkdtemp(prefix="kx1984", dir=os.environ.get("TMPDIR"))
    sd = os.path.join(work, "sd")
    rc = os.path.join(ROOT, "rootfs", "etc", "rc")
    rel = os.path.join(ROOT, "src", "release.asm")
    saved, src = open(rc, "rb").read(), open(rel, "rb").read()
    now = src[src.index(b'db "') + 4:].split(b'"')[0]     # (the release of the system as it is)
    if src.count(b'db "' + now + b'",0') != 1:
        sys.exit("kexec test: the release's line is not in src/release.asm")
    rel_a = now.decode()
    try:
        open(rc, "w").write(RC)
        open(rel, "wb").write(src.replace(b'db "' + now + b'",0', b'db "0.9.T",0'))   # system B: for the card
        quiet(["make", "build/LCLOW.BIN", "build/kexec/KEXEC", "build/cpk/CPK"])
        id_b = build_id()
        quiet([sys.executable, "tools/mkrepo.py", "--repo", os.path.join(sd, "repo", "0.9.0")])
        open(rel, "wb").write(src)                                             # system A: the boot disc
        quiet(["make", "dsk", "rom"])
        id_a = build_id()
        shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), os.path.join(work, "ST.DSK"))
        shutil.copytree(os.path.join(ROOT, "dist", "rom"), os.path.join(work, "lcrom"))
    finally:
        open(rc, "wb").write(saved)
        open(rel, "wb").write(src)
        subprocess.run(["make"], cwd=ROOT, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    print("system A (the disc) is %s, system B (the package) %s" % (id_a, id_b))
    check("two systems", id_a != id_b and len(id_a) == 8, (id_a, id_b))
    for f in os.listdir(emu):
        p = os.path.join(emu, f)
        (shutil.copytree if os.path.isdir(p) else shutil.copy)(p, os.path.join(work, f))
    exe = os.path.join(work, "1984.exe")
    os.chmod(exe, 0o755)
    os.makedirs(os.path.join(sd, "usr", "bin"))
    shutil.copy(os.path.join(ROOT, "build", "cpk", "CPK"), os.path.join(sd, "usr", "bin", "cpk"))
    win = subprocess.run(["wslpath", "-w", work], capture_output=True, text=True).stdout.strip()
    open(os.path.join(work, "t.conf"), "w").write(
        "[machine]\nmodel=6128\nmemory=4160\n[hardware]\nmx4=true\nrom_board=true\nm4=true\nm4_path=%s\\sd\nrtc=true\n" % win)

    def read(name):
        p = os.path.join(sd, name + ".TXT")
        return open(p, errors="replace").read().replace("\x1a", "") if os.path.exists(p) else None

    def boot(script, mark, secs=900, roms=False):
        open(os.path.join(sd, "T.SH"), "w").write(script)
        t0 = time.time()
        how = ["--paste=|disc\\nrun\"lincpc\\n"]
        if roms:                        # (LinCPC's five ROMs in slots 1-5, as dist/lincpc-1984 has them)
            how = ["--rom-slot=%d:%s\\lcrom\\%s.ROM" % (k + 1, win, n)
                   for k, n in enumerate(("LINCPC", "LCK1", "LCK2", "LCU1", "LCU2"))] + ["--paste=|lincpc\\n"]
        p = subprocess.Popen([exe, "--config=%s\\t.conf" % win, "--headless", "--disk-a=%s\\ST.DSK" % win,
                              "--exit-after=40000"] + how,
                             cwd=work, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            while time.time() - t0 < secs and read(mark) is None:
                time.sleep(1)
            time.sleep(2)
        finally:
            stop_1984(work)             # (the power off)
            p.kill()
            p.wait()
        print("  (%.0f s)" % (time.time() - t0))
        return read(mark) is not None

    def lines(name):                    # (uname's)
        return [l.strip() for l in (read(name) or "").split("\n") if l.strip().startswith("0.9.")]

    try:
        print("1. the disc's system, and cpk install base...")
        done = boot(T1, "A1")
        i, k1, rc1 = read("I"), read("K1"), read("RC")
        check("the script ran", done, lambda: (os.listdir(sd), i))
        check("cpk installed base", i is not None and "base 0.9." in i and " is installed" in i, i)
        there = os.path.join(sd, "boot")
        check("the six system files are in /mnt/boot on the card", os.path.isdir(there) and all(
            os.path.exists(os.path.join(there, f)) for f in
            ("LCLOW.BIN", "LCROOT.BIN", "LCK1.BIN", "LCK2.BIN", "LCU1.BIN", "LCU2.BIN")),
            lambda: os.listdir(there) if os.path.isdir(there) else os.listdir(sd))
        check("kexec: A runs, B is on the card and starts at the next boot", k1 is not None
              and "system %s runs; %s is on the SD card: it starts at the next boot" % (id_a, id_b) in k1, k1)
        check("/etc/rc has kexec's line after mount /usr, and fits", rc1 is not None
              and "mount /usr\n[ -f /usr/bin/kexec ] && kexec -b\n" in rc1 and len(rc1) < 256, rc1)
        check("uname: %s" % rel_a, lines("U") == [rel_a], lines("U"))
        print("2. a power cut; the disc boots, kexec starts the card's system...")
        done = boot(T2, "A2")
        k2 = read("K2")
        check("the script ran under the new system", done, lambda: os.listdir(sd))
        check("uname said 0.9.T, once: the card's kernel ran the script", lines("U") == [rel_a, "0.9.T"], lines("U"))
        check("kexec: B runs, the card's", k2 is not None and "system %s runs, the SD card's" % id_b in k2, k2)
        check("the mark of a system being tried is gone", not os.path.exists(os.path.join(there, "TRYING")),
              lambda: os.listdir(there))
        print("3. a system that did not come up last time is left alone...")
        open(os.path.join(there, "TRYING"), "w").close()
        done = boot(T3, "A3")
        k3, r3 = read("K3"), read("R3")
        check("the script ran", done, lambda: os.listdir(sd))
        check("the disc's system stayed: uname %s" % rel_a, lines("U") == [rel_a, "0.9.T", rel_a], lines("U"))
        check("kexec says the card's did not start", k3 is not None and "did not start: kexec -r" in k3, k3)
        check("kexec -r takes the mark away", r3 is not None and "starts at the next boot" in r3
              and not os.path.exists(os.path.join(there, "TRYING")), (r3, os.listdir(there)))
        print("4. booted from the ROMs: the same...")
        for f in ("U.TXT", "K2.TXT", "A2.TXT"):
            os.remove(os.path.join(sd, f))
        done = boot(T2, "A2", roms=True)
        k2 = read("K2")
        check("the script ran", done, lambda: os.listdir(sd))
        check("uname said 0.9.T, once", lines("U") == ["0.9.T"], lines("U"))
        check("kexec: B runs, the card's", k2 is not None and "system %s runs, the SD card's" % id_b in k2, k2)
    finally:
        if bad == 0:
            shutil.rmtree(work, ignore_errors=True)
        else:
            print("left in", work)
    print("kexec: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
