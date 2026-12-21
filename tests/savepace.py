#!/usr/bin/env python3
"""The whole image saved with a part of the Z80's time (plan item 153), in 1984 with its M4 Board.

    python3 tests/savepace.py /path/to/1984     (the 1985 fork's Windows build; EMU1984=...)

sync writes the root file system whole to LINCPC.SAV. With a RAM expansion the save sleeps between
its writes (k2/pace.asm): a third of the time unless `ram -p N` says otherwise, and what would
change the RAM file system meanwhile waits for its end. The SD card is a folder of the PC: the
test watches the marks the script writes there, and reads the image with tools/lcsav.py.

  1. `ram -p 100`: a save without pauses, timed; a loop that writes to the card gets nowhere
     meanwhile;
  2. `ram -p 33`: the same save some three times as long, the loop going on all the while; a
     write to /root that came in the middle is done when the save ends, and is not in the image,
     which is whole (its checksum, the 200K file in it as it was copied);
  3. `ram -p 25` and a power cut in the middle of the save: the next boot has the image of 2
     with the batch of the late write, the file whole.
"""
import os, random, shutil, subprocess, sys, tempfile, time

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


W20 = "1 2 3 4 5 6 7 8 9 0 a b c d e f g h i j"       # (the shell has no arithmetic: words count)
LOOP = "for a in " + W20 + "; do\nfor b in " + W20 + "; do\necho $a$b >> /mnt/%s.TXT\ndone\ndone\n"
T1 = """cp /mnt/RAM /tmp/ram
chmod 755 /tmp/ram
cp /mnt/BIG.BIN /root/big
/tmp/ram -p > /mnt/P0.TXT
/tmp/ram -p 100 > /mnt/P1.TXT
sync
echo a > /root/note
sh /tmp/l1.sh &
sleep 2
echo > /mnt/A0.TXT
sync
echo > /mnt/A1.TXT
/tmp/ram -p 33 > /mnt/P2.TXT
echo b >> /root/note
sh /tmp/l2.sh &
sh /tmp/w.sh &
sleep 2
echo > /mnt/A2.TXT
sync
echo > /mnt/A3.TXT
/tmp/ram -s > /mnt/P3.TXT
sleep 30
/tmp/ram -p 25 > /mnt/P4.TXT
echo c >> /root/note
echo > /mnt/A4.TXT
sync
echo > /mnt/A5.TXT
"""
W = "sleep 4\necho late > /root/late\necho > /mnt/G1.TXT\n"
T2 = "cp /root/big /mnt/BIG2.BIN\ncat /root/note > /mnt/NOTE.TXT\ncat /root/late > /mnt/LATE.TXT\necho > /mnt/B0.TXT\n"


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
        sys.exit("usage: tests/savepace.py /path/to/1984 (a folder with 1984.exe of the 1985 fork)")
    work = tempfile.mkdtemp(prefix="pace1984", dir=os.environ.get("TMPDIR"))
    rc = os.path.join(ROOT, "rootfs", "etc", "rc")
    saved = open(rc, "rb").read()
    try:                                # the boot disc, with an /etc/rc of the test's
        open(rc, "w").write("mount /mnt\ncp /mnt/L1.SH /tmp/l1.sh\ncp /mnt/L2.SH /tmp/l2.sh\n"
                            "cp /mnt/W.SH /tmp/w.sh\nsh /mnt/T.SH > /mnt/OUT.TXT\n")
        subprocess.run(["make", "dsk", "build/cpk/RAM"], cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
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
    os.makedirs(sd)
    big = random.Random(153).randbytes(200 * 1024)
    for name, data in (("T.SH", T1.encode()), ("L1.SH", (LOOP % "L1").encode()),
                       ("L2.SH", (LOOP % "L2").encode()), ("W.SH", W.encode()),
                       ("BIG.BIN", big), ("RAM", open(os.path.join(ROOT, "build", "cpk", "RAM"), "rb").read())):
        open(os.path.join(sd, name), "wb").write(data)
    win = subprocess.run(["wslpath", "-w", work], capture_output=True, text=True).stdout.strip()
    open(os.path.join(work, "t.conf"), "w").write(
        "[machine]\nmodel=6128\nmemory=4160\n[hardware]\nmx4=true\nm4=true\nm4_path=%s\\sd\nrtc=true\n" % win)
    sav, new = os.path.join(sd, "LINCPC.SAV"), os.path.join(sd, "LINCPC.NEW")

    def size(name):
        try:
            return os.path.getsize(os.path.join(sd, name))
        except OSError:
            return 0

    def read(name):
        p = os.path.join(sd, name + ".TXT")
        return open(p, errors="replace").read().replace("\x1a", "") if os.path.exists(p) else None

    def boot():
        return subprocess.Popen([exe, "--config=%s\\t.conf" % win, "--headless", "--disk-a=%s\\ST.DSK" % win,
                                 "--paste=|disc\\nrun\"lincpc\\n", "--exit-after=60000"],
                                cwd=work, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    def lcsav(out):
        r = subprocess.run([sys.executable, os.path.join(ROOT, "tools", "lcsav.py"), sav, "-x", out],
                           capture_output=True, text=True)
        return r.returncode, r.stdout + r.stderr

    print("booting in 1984...")
    p = boot()
    seen, at = {}, {}                   # a mark: when it was first seen, and the loops' sizes then
    try:
        t_end = time.time() + 1500
        cut = False
        while time.time() < t_end and "A5" not in seen and not cut:
            time.sleep(0.1)
            for m in ("A0", "A1", "A2", "A3", "A4", "A5", "G1"):
                if m not in seen and os.path.exists(os.path.join(sd, m + ".TXT")):
                    seen[m] = time.time()
                    at[m] = (size("L1.TXT"), size("L2.TXT"))
                    if m == "A3":       # the image of the paced save, as it is now
                        time.sleep(1)
                        shutil.copy(sav, os.path.join(work, "paced.sav"))
            if "A4" in seen and size("LINCPC.NEW") > 60000:
                cut = True              # the power cut, in the middle of the save at 25%
        d100 = seen.get("A1", 0) - seen.get("A0", 0)
        d33 = seen.get("A3", 0) - seen.get("A2", 0)
        print("  the save without pauses %.1f s, at 33%% %.1f s; the loops' files at the marks: %s" % (d100, d33, at))
        check("the script came to the save at 25%", "A4" in seen and cut, lambda: (seen, os.listdir(sd), read("OUT")))
        p0, p1, p2, p3, p4 = (read("P%d" % k) or "" for k in range(5))
        check("ram -p: a third of the time unless set", "takes 33% of" in p0, p0)
        check("ram -p 100, -p 33, -p 25 say what is in force, ram -s too", "takes 100% of" in p1 and
              "takes 33% of" in p2 and "takes 33% of" in p3 and "takes 25% of" in p4, (p1, p2, p3, p4))
        check("without pauses nothing else runs: the loop wrote next to nothing during the save",
              "A1" in at and at["A1"][0] - at["A0"][0] <= 15, at)
        grew = at["A3"][1] - at["A2"][1] if "A3" in at else 0
        check("at 33% the loop went on all the while", grew >= 90, (grew, at))
        check("the save at 33% took 2 to 4.5 times as long", d100 > 2 and 2 * d100 <= d33 <= 4.5 * d100, (d100, d33))
        check("a write to /root in the middle of it waited for its end",
              "G1" in seen and seen["G1"] >= seen["A3"] - 1.0 and seen["G1"] - seen["A2"] >= d33 - 1.5,
              lambda: {k: round(v - seen["A2"], 1) for k, v in seen.items()})
        rcode, out = lcsav(os.path.join(work, "x"))
        got = os.path.join(work, "x", "root", "big")
        check("the image written with pauses is whole (tools/lcsav.py), the 200K file in it as copied",
              rcode == 0 and os.path.exists(got) and open(got, "rb").read() == big, out[-600:])
        check("the late write is not in that image: it is one moment of the tree",
              not os.path.exists(os.path.join(work, "x", "root", "late")), out[-600:])
        note = os.path.join(work, "x", "root", "note")
        check("what was written before the save is", os.path.exists(note) and open(note).read() == "a\nb\n",
              lambda: open(note).read() if os.path.exists(note) else out[-300:])
    finally:
        stop_1984(work)                 # (the power off: no sync)
        p.kill()
        p.wait()
    print("  cut with LINCPC.NEW at %d bytes" % size("LINCPC.NEW"))
    open(os.path.join(sd, "T.SH"), "w").write(T2)
    print("booting again...")
    p = boot()
    try:
        t0 = time.time()
        while time.time() - t0 < 600 and not os.path.exists(os.path.join(sd, "B0.TXT")):
            time.sleep(0.5)
        time.sleep(2)
        check("the second boot ran its script", os.path.exists(os.path.join(sd, "B0.TXT")), lambda: os.listdir(sd))
        b2 = os.path.join(sd, "BIG2.BIN")
        check("after the power cut: the 200K file whole", os.path.exists(b2) and open(b2, "rb").read()[:len(big)] == big
              and size("BIG2.BIN") - len(big) < 128, lambda: size("BIG2.BIN"))
        note, late = read("NOTE"), read("LATE")
        check("what was saved before it is there (the note's two lines; the third was in the save cut short "
              "or in a batch)", note is not None and note.startswith("a\nb\n"), note)
        print("  the note: %r, the late write: %r" % (note, late))
    finally:
        stop_1984(work)
        p.kill()
        p.wait()
        if bad == 0:
            shutil.rmtree(work, ignore_errors=True)
        else:
            print("left in", work)
    print("savepace: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
