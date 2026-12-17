#!/usr/bin/env python3
"""init's automatic save of the root file system (plan item 113), in 1984 with its M4 Board.

    python3 tests/autosave.py /path/to/1984     (the 1985 fork's Windows build; EMU1984=...)

init saves the root file system to the SD card by itself, and the whole machine stands still while
it does: since plan item 114 only what changed, as a batch added to LINCPC.LOG after the image
LINCPC.SAV (sync writes the whole image).
It saves once the file system has stopped changing for one of its rounds (about ten seconds), not
in the middle of an install, but at the latest after six rounds of changes. LinCPC boots with an
/etc/rc of the test's that runs a script: a file changed every 4 seconds for 40 seconds (no save
may come), then nothing for 40 seconds (a save must come), then changes for 100 seconds (a save
must come all the same, after about a minute). The SD card is a folder of the PC: the test watches
LINCPC.SAV there, and the script's marks (files it writes to the card).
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


def script():
    # (a save now: where the test starts from; sync writes nothing when nothing changed)
    lines = ["echo s > /root/s", "sync", "echo > /mnt/A0.TXT"]
    for k in range(10):                             # changes for 40 s
        lines += ["echo %d > /root/x" % k, "sleep 4"]
    lines += ["echo > /mnt/A1.TXT", "sleep 40", "echo > /mnt/A2.TXT"]
    for k in range(25):                             # changes for 100 s
        lines += ["echo %d > /root/y" % k, "sleep 4"]
    lines += ["echo > /mnt/A3.TXT"]
    # a batch with what else a save must say: a file gone, one moved and added to, a mode
    lines += ["echo one > /root/f1", "mkdir /root/d", "echo two > /root/d/f2", "sleep 30",
              "rm /root/f1", "mv /root/d/f2 /root/f3", "echo three >> /root/f3", "chmod 600 /root/f3",
              "echo > /mnt/A4.TXT", "sleep 40", "echo > /mnt/A5.TXT"]
    return "\n".join(lines) + "\n"


AFTER = ("ls /root > /mnt/LS.TXT\nls /root/d > /mnt/LSD.TXT\ncat /root/f3 > /mnt/F3.TXT\n"
         "cat /root/x /root/y > /mnt/XY.TXT\nls -l /root/f3 > /mnt/M3.TXT\necho > /mnt/B0.TXT\n"
         "echo changed > /root/z\nsleep 40\necho > /mnt/B1.TXT\n")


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
        sys.exit("usage: tests/autosave.py /path/to/1984 (a folder with 1984.exe of the 1985 fork)")
    work = tempfile.mkdtemp(prefix="save1984", dir=os.environ.get("TMPDIR"))
    rc = os.path.join(ROOT, "rootfs", "etc", "rc")
    saved = open(rc, "rb").read()
    try:                                # the boot disc, with an /etc/rc of the test's
        open(rc, "w").write("mount /mnt\nsh /mnt/T.SH > /mnt/OUT.TXT\n")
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
    os.makedirs(sd)
    open(os.path.join(sd, "T.SH"), "w").write(script())
    win = subprocess.run(["wslpath", "-w", work], capture_output=True, text=True).stdout.strip()
    open(os.path.join(work, "t.conf"), "w").write(
        "[machine]\nmodel=6128\nmemory=4160\n[hardware]\nmx4=true\nm4=true\nm4_path=%s\\sd\nrtc=true\n" % win)
    sav, log = os.path.join(sd, "LINCPC.SAV"), os.path.join(sd, "LINCPC.LOG")

    def stamp(path):                    # (a whole save writes LINCPC.NEW and renames it)
        try:
            st = os.stat(path)
            return (st.st_mtime_ns, st.st_ino, st.st_size)
        except OSError:
            return None

    def mark(name):
        return os.path.exists(os.path.join(sd, name + ".TXT"))

    def read(name):
        p = os.path.join(sd, name + ".TXT")
        return open(p, errors="replace").read().replace("\x1a", "") if os.path.exists(p) else None

    def boot():
        return subprocess.Popen([exe, "--config=%s\\t.conf" % win, "--headless", "--disk-a=%s\\ST.DSK" % win,
                                 "--paste=|disc\\nrun\"lincpc\\n", "--exit-after=40000"],
                                cwd=work, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    print("booting in 1984...")
    emu_p = boot()
    saves = []                          # (the phase, seconds into it, which file) of every save seen
    try:
        phase, t_phase, last = -1, time.time(), None
        t_end = time.time() + 900
        while time.time() < t_end and phase < 5:
            time.sleep(0.5)
            for n in range(6):
                if phase < n and mark("A%d" % n):
                    phase, t_phase = n, time.time()
                    if n == 0:
                        time.sleep(2)   # (the sync of A0 may still be landing)
                        last = (stamp(sav), stamp(log))
                        sav0 = stamp(sav)
            if phase >= 0:
                now = (stamp(sav), stamp(log))
                if now != last:
                    saves.append((phase, round(time.time() - t_phase),
                                  "SAV" if now[0] != last[0] else "LOG"))
                    last = now
        print("  saves seen (phase, seconds into it, file): %s" % saves)
        check("the script ran: its six marks", phase == 5, lambda: os.listdir(sd))
        check("sync: the whole image, and no LINCPC.LOG", sav0 is not None and not
              [x for x in saves if x[0] == 0], saves)
        check("while a file changes every 4 s (40 s), no save", not [x for x in saves if x[0] == 0], saves)
        quiet = [x for x in saves if x[0] == 1]
        check("once the changes stop, a save within 25 s: a batch in LINCPC.LOG", quiet and quiet[0][1] <= 25
              and quiet[0][2] == "LOG", saves)
        busy = [x for x in saves if x[0] == 2]
        check("changes that go on (100 s): saved all the same, after about a minute",
              busy and 45 <= busy[0][1] <= 80, saves)
        check("init's saves were all batches: LINCPC.SAV as sync wrote it", stamp(sav) == sav0,
              (sav0, stamp(sav), saves))
        lsz = stamp(log)
        print("  LINCPC.LOG: %s bytes, LINCPC.SAV: %s" % (lsz and lsz[2], sav0 and sav0[2]))
    finally:
        stop_1984(work)                 # (the power off: no sync)
        emu_p.kill()
        emu_p.wait()
    # the second boot: the image, and the batches after it
    open(os.path.join(sd, "T.SH"), "w").write(AFTER)
    print("booting again, from the image and the batches...")
    emu_p = boot()
    try:
        t_end = time.time() + 600
        while time.time() < t_end and not mark("B0"):
            time.sleep(1)
        b0 = time.time()
        while time.time() < t_end and not mark("B1"):
            time.sleep(1)
        ls, lsd, f3, xy, m3 = read("LS"), read("LSD"), read("F3"), read("XY"), read("M3")
        check("back: f1 gone, d and f3 there", ls is not None and "f1" not in ls.split() and "d" in ls.split()
              and "f3" in ls.split(), ls)
        check("back: d empty (f2 moved out of it)", lsd is not None and lsd.strip() == "", lsd)
        check("back: f3 with its two lines", f3 is not None and f3.split() == ["two", "three"], f3)
        check("back: the last of the changes (x 9, y 24)", xy is not None and xy.split() == ["9", "24"], xy)
        check("back: f3's mode 600", m3 is not None and m3.startswith("-rw-------"), m3)
        check("after a boot with batches the first save is the whole image, and LINCPC.LOG goes",
              stamp(sav) != sav0 and stamp(log) is None, (stamp(sav), stamp(log)))
    finally:
        stop_1984(work)
        emu_p.kill()
        emu_p.wait()
        if bad == 0:
            shutil.rmtree(work, ignore_errors=True)
        else:
            print("left in", work)
    print("autosave: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
