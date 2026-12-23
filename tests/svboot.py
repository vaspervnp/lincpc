#!/usr/bin/env python3
"""A large saved system read back at the boot (plan item 188), in 1984 with its M4 Board.

    python3 tests/svboot.py /path/to/1984     (the 1985 fork's Windows build; EMU1984=...)

The first boot copies twelve files of 60,000 bytes into /root and syncs: LINCPC.SAV, 725K. The
second boot reads it back (src/k1/boot.asm: fs_restore, fs_unpack), and its /etc/rc says how
long the system has been up (tests/svboot/upt.cpp) and copies the first and the last of the files
out again. The image is read twice, once to check it; its data came in pieces of 64 bytes, each a
command of the board's and a call of rf_write, and such an image took 117 s. In pieces of 252
bytes it takes 70 s: the test allows 90.
"""
import os, random, shutil, subprocess, sys, tempfile, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tests"))
from ramusr import stop_1984
bad = 0
N = 12


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        bad += 1
        if show is not None:
            print(show() if callable(show) else show)
    return ok


def main():
    emu = sys.argv[1] if len(sys.argv) > 1 else os.environ.get("EMU1984")
    if not emu or not os.path.isfile(os.path.join(emu, "1984.exe")):
        sys.exit("usage: tests/svboot.py /path/to/1984 (a folder with 1984.exe of the 1985 fork)")
    work = tempfile.mkdtemp(prefix="svboot", dir=os.environ.get("TMPDIR"))
    rc = os.path.join(ROOT, "rootfs", "etc", "rc")
    saved = open(rc, "rb").read()
    try:                                # the boot disc, with an /etc/rc of the test's
        open(rc, "w").write("mount /mnt\nsh /mnt/T.SH > /mnt/OUT.TXT 2>&1\n")
        subprocess.run(["make", "dsk", "build/cpk/RAM"], cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
        shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), os.path.join(work, "SV.DSK"))
    finally:
        open(rc, "wb").write(saved)
        subprocess.run(["make", "dsk"], cwd=ROOT, stdout=subprocess.DEVNULL)
    try:
        for f in os.listdir(emu):
            p = os.path.join(emu, f)
            (shutil.copytree if os.path.isdir(p) else shutil.copy)(p, os.path.join(work, f))
        exe = os.path.join(work, "1984.exe")
        os.chmod(exe, 0o755)
        sd = os.path.join(work, "sd")
        os.makedirs(sd)
        subprocess.run([sys.executable, os.path.join(ROOT, "tools", "lcc.py"), os.path.join(ROOT, "tests", "svboot", "upt.cpp"),
                        "-o", os.path.join(sd, "upt")], check=True, cwd=ROOT, stdout=subprocess.DEVNULL)
        shutil.copy(os.path.join(ROOT, "build", "cpk", "RAM"), os.path.join(sd, "RAM"))
        rnd = random.Random(188)        # (a file of the RAM file system is under 64K)
        bigs = [rnd.randbytes(60000) for _ in range(N)]
        t1 = "cp /mnt/RAM /tmp/ram\nchmod 755 /tmp/ram /mnt/upt\n"
        for i, b in enumerate(bigs):
            open(os.path.join(sd, "B%d.BIN" % i), "wb").write(b)
            t1 += "cp /mnt/B%d.BIN /root/b%d\n" % (i, i)
        t1 += "/tmp/ram -p 100\nsync\necho > /mnt/A1.TXT\n"     # (a save without pauses)
        t2 = "/mnt/upt > /mnt/UP.TXT\ncp /root/b0 /mnt/C0.BIN\ncp /root/b%d /mnt/C1.BIN\necho > /mnt/A2.TXT\n" % (N - 1)
        win = subprocess.run(["wslpath", "-w", work], capture_output=True, text=True).stdout.strip()
        open(os.path.join(work, "t.conf"), "w").write(
            "[machine]\nmodel=6128\nmemory=4160\n[hardware]\nmx4=true\nm4=true\nm4_path=%s\\sd\nrtc=true\n" % win)

        def boot(script, mark, secs):
            open(os.path.join(sd, "T.SH"), "w").write(script)
            t0 = time.time()
            p = subprocess.Popen([exe, "--config=%s\\t.conf" % win, "--headless", "--disk-a=%s\\SV.DSK" % win,
                                  "--paste=|disc\\nrun\"lincpc\\n", "--exit-after=60000"],
                                 cwd=work, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            try:
                while time.time() - t0 < secs and not os.path.exists(os.path.join(sd, mark)):
                    time.sleep(1)
                time.sleep(2)
            finally:
                stop_1984(work)         # (the power off: only the 1984.exe of this folder)
                p.kill()
                p.wait()
                time.sleep(1)
            return os.path.exists(os.path.join(sd, mark))

        def read(name):
            f = os.path.join(sd, name)
            return open(f, "rb").read() if os.path.exists(f) else None

        print("booting in 1984: the files into /root, and a save (some 2 minutes)...")
        done = boot(t1, "A1.TXT", 900)
        size = len(read("LINCPC.SAV") or b"")
        check("the first boot: twelve files of 60,000 bytes saved, LINCPC.SAV has them",
              done and size > N * 60000, lambda: (done, size, (read("OUT.TXT") or b"")[-400:]))
        print("booting again: the saved system comes back (some 2 minutes)...")
        done = boot(t2, "A2.TXT", 900)
        w = (read("UP.TXT") or b"").decode(errors="replace").split()
        up = int(w[2]) * 60 + int(w[3]) if len(w) >= 4 and w[0] == "@" else -1
        check("the second boot ran its /etc/rc", done and up >= 0, lambda: (done, w, (read("OUT.TXT") or b"")[-400:]))
        print("  the system had been up for %d s when /etc/rc ran (LINCPC.SAV: %d bytes)" % (up, size))
        check("the saved system came back in 90 s at most", 0 <= up <= 90, up)
        check("the first and the last of the files are what was copied in",
              read("C0.BIN") == bigs[0] and read("C1.BIN") == bigs[-1],
              lambda: (len(read("C0.BIN") or b""), len(read("C1.BIN") or b"")))
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print("%d failed" % bad if bad else "all passed")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
