#!/usr/bin/env python3
"""The installed programs in RAM (plan item 117), in 1984 with its M4 Board and 4MB of RAM.

    python3 tests/ramusr.py /path/to/1984     (the 1985 fork's Windows build; EMU1984=...)

/etc/rc mounts the SD card's /usr and runs `ram -b`. The programs are on the card unless `ram`
said RAM (plan item 167: it was RAM above 1088K, and such a machine took minutes to boot with
many packages): then they are in the RAM file system's /usr (copied from the card the first time)
and the card's /usr is unmounted.
The SD card is a folder of the PC: its usr/bin holds ram, noram and hello. The test's /etc/rc runs
a script there. The first boot: on the card, nothing copied; `ram` copies them into RAM, hello runs
from there; `noram` puts them back on the card (and a file made in RAM goes with them), `ram`
brings them back; a power cut, and the second boot finds them in RAM at once, without copying.
Then /etc/ram is taken away, as on a machine that had them in RAM without having been asked, and
the card's ram is another file (an older ram, which would say RAM): `ram -i`, which cpk runs as
it installs a new ram, puts the new one on the card, and the third boot puts the programs on the
card again, with what was made in RAM.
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


RC = ("mount /mnt\nmount /usr\nchmod 755 /usr/bin/ram /usr/bin/noram /usr/bin/hello\n"
      "[ -f /usr/bin/ram ] && ram -b > /mnt/B.TXT\nsh /mnt/T.SH > /mnt/OUT.TXT\n")
FIRST = ("ram -s > /mnt/S1.TXT\nhello > /mnt/H1.TXT\nram > /mnt/R0.TXT\nram -s > /mnt/S0.TXT\nhello > /mnt/H0.TXT\n"
         "echo made > /usr/bin/made\nnoram > /mnt/N.TXT\nram -s > /mnt/S2.TXT\nhello > /mnt/H2.TXT\n"
         "ram > /mnt/R.TXT\nram -s > /mnt/S3.TXT\ncat /usr/bin/made > /mnt/M3.TXT\nsync\necho > /mnt/A1.TXT\n")
SECOND = ("ram -s > /mnt/S4.TXT\nhello > /mnt/H4.TXT\necho more > /usr/bin/more2\nrm /etc/ram\n"
          "cp /usr/bin/hello /mnt/usr/bin/ram\nram -i\nsync\necho > /mnt/A2.TXT\n")
THIRD = "ram -s > /mnt/S5.TXT\nhello > /mnt/H5.TXT\necho > /mnt/A3.TXT\n"


def stop_1984(work):
    tag = os.path.basename(work)
    r = subprocess.run(["powershell.exe", "-NoProfile", "-Command",
                        "Get-CimInstance Win32_Process -Filter \"Name='1984.exe'\" | "
                        "? { $_.CommandLine -like '*%s*' } | %% { $_.ProcessId }" % tag],
                       capture_output=True, text=True)
    for pid in r.stdout.split():
        subprocess.run(["taskkill.exe", "/PID", pid, "/F"], capture_output=True)


def main():
    emu = sys.argv[1] if len(sys.argv) > 1 else os.environ.get("EMU1984")
    if not emu or not os.path.isfile(os.path.join(emu, "1984.exe")):
        sys.exit("usage: tests/ramusr.py /path/to/1984 (a folder with 1984.exe of the 1985 fork)")
    work = tempfile.mkdtemp(prefix="ram1984", dir=os.environ.get("TMPDIR"))
    rc = os.path.join(ROOT, "rootfs", "etc", "rc")
    saved = open(rc, "rb").read()
    try:                                # the boot disc, with an /etc/rc of the test's
        open(rc, "w").write(RC)
        subprocess.run(["make", "dsk"], cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
        shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), os.path.join(work, "ST.DSK"))
    finally:
        open(rc, "wb").write(saved)
        subprocess.run(["make", "dsk"], cwd=ROOT, stdout=subprocess.DEVNULL)
    for f in os.listdir(emu):
        p = os.path.join(emu, f)
        (shutil.copytree if os.path.isdir(p) else shutil.copy)(p, os.path.join(work, f))
    exe = os.path.join(work, "1984.exe")
    os.chmod(exe, 0o755)
    sd = os.path.join(work, "sd")
    os.makedirs(os.path.join(sd, "usr", "bin"))
    for src, name in (("cpk/RAM", "ram"), ("cpk/NORAM", "noram"), ("HELLO", "hello")):
        shutil.copy(os.path.join(ROOT, "build", src), os.path.join(sd, "usr", "bin", name))
    open(os.path.join(sd, "T.SH"), "w").write(FIRST)
    win = subprocess.run(["wslpath", "-w", work], capture_output=True, text=True).stdout.strip()
    open(os.path.join(work, "t.conf"), "w").write(
        "[machine]\nmodel=6128\nmemory=4160\n[hardware]\nmx4=true\nm4=true\nm4_path=%s\\sd\nrtc=true\n" % win)

    def read(name):
        p = os.path.join(sd, name + ".TXT")
        return open(p, errors="replace").read().replace("\x1a", "") if os.path.exists(p) else None

    def boot():
        return subprocess.Popen([exe, "--config=%s\\t.conf" % win, "--headless", "--disk-a=%s\\ST.DSK" % win,
                                 "--paste=|disc\\nrun\"lincpc\\n", "--exit-after=40000"],
                                cwd=work, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    def wait_mark(name, secs):
        t_end = time.time() + secs
        while time.time() < t_end and read(name) is None:
            time.sleep(1)
        return read(name) is not None

    print("booting in 1984...")
    t0 = time.time()
    emu_p = boot()
    try:
        done = wait_mark("A1", 900)
        print("  (the first boot and its script: %.0f s)" % (time.time() - t0))
        b, s1, h1, n, s2, h2, r, s3, m3 = (read(x) for x in ("B", "S1", "H1", "N", "S2", "H2", "R", "S3", "M3"))
        r0, s0, h0 = read("R0"), read("S0"), read("H0")
        check("the script ran", done, lambda: os.listdir(sd))
        check("ram -b at boot, 4MB of RAM: nothing copied", b is not None and b.strip() == "", b)
        check("ram -s: on the SD card, where they are unless ram says RAM", s1 is not None and "on the SD card" in s1
              and "unless ram" in s1, s1)
        check("hello runs from the SD card", h1 is not None and h1.strip() != "", h1)
        check("ram: copied from the SD card into RAM, and that is the choice now", r0 is not None
              and "files in RAM" in r0 and s0 is not None and "in RAM" in s0 and "(ram)" in s0, (r0, s0))
        check("hello runs from RAM", h0 is not None and h0.strip() != "", h0)
        check("noram: back on the SD card, with the file made in RAM", n is not None and "on the SD card" in n
              and s2 is not None and "on the SD card" in s2 and "(noram)" in s2
              and os.path.exists(os.path.join(sd, "usr", "bin", "made")), (n, s2, os.listdir(os.path.join(sd, "usr", "bin"))))
        check("hello runs from the SD card", h2 is not None and h2.strip() != "", h2)
        check("ram: in RAM again, made there too", r is not None and s3 is not None and "in RAM" in s3
              and m3 is not None and m3.strip() == "made", (r, s3, m3))
        sav = os.path.join(sd, "LINCPC.SAV")
        size = os.path.getsize(sav) if os.path.exists(sav) else 0
        print("  LINCPC.SAV: %d bytes" % size)
        check("LINCPC.SAV holds the programs", size > os.path.getsize(os.path.join(ROOT, "build", "cpk", "RAM")), size)
    finally:
        stop_1984(work)                 # (the power off)
        emu_p.kill()
        emu_p.wait()
    open(os.path.join(sd, "T.SH"), "w").write(SECOND)
    os.remove(os.path.join(sd, "B.TXT"))
    print("booting again...")
    t0 = time.time()
    emu_p = boot()
    try:
        done = wait_mark("A2", 900)
        print("  (the second boot: %.0f s)" % (time.time() - t0))
        b, s4, h4 = read("B"), read("S4"), read("H4")
        check("the second boot: in RAM at once, nothing copied", done and s4 is not None and "in RAM" in s4
              and (b or "").strip() == "", (b, s4))
        check("hello runs from RAM", h4 is not None and h4.strip() != "", h4)
        new = open(os.path.join(ROOT, "build", "cpk", "RAM"), "rb").read()
        check("ram -i with the programs in RAM: the card's ram, which /etc/rc runs at boot, is the new one",
              open(os.path.join(sd, "usr", "bin", "ram"), "rb").read() == new,
              lambda: os.path.getsize(os.path.join(sd, "usr", "bin", "ram")))
    finally:
        stop_1984(work)
        emu_p.kill()
        emu_p.wait()
    open(os.path.join(sd, "T.SH"), "w").write(THIRD)
    os.remove(os.path.join(sd, "B.TXT"))
    print("booting a third time, /etc/ram gone...")
    t0 = time.time()
    emu_p = boot()
    try:
        done = wait_mark("A3", 900)
        print("  (the third boot: %.0f s)" % (time.time() - t0))
        b, s5, h5 = read("B"), read("S5"), read("H5")
        check("in RAM without ram having said so (as cpk 1.7 left a large machine): ram -b puts them on the card",
              done and b is not None and "on the SD card" in b and s5 is not None and "on the SD card" in s5, (b, s5))
        check("with what was made in RAM since", os.path.exists(os.path.join(sd, "usr", "bin", "more2")),
              lambda: os.listdir(os.path.join(sd, "usr", "bin")))
        check("hello runs from the SD card", h5 is not None and h5.strip() != "", h5)
    finally:
        stop_1984(work)
        emu_p.kill()
        emu_p.wait()
        if bad == 0:
            shutil.rmtree(work, ignore_errors=True)
        else:
            print("left in", work)
    print("ramusr: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
