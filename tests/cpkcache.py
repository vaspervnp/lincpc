#!/usr/bin/env python3
"""Where cpk keeps what it downloads (plan item 167), in 1984 with its M4 Board and 4MB of RAM.

    python3 tests/cpkcache.py /path/to/1984     (the 1985 fork's Windows build; EMU1984=...)

/etc/rc mounts the card's /usr, not /mnt. cpk to 1.7 made its cache, /mnt/cpk/cache, with mkdir:
on a /mnt with no card mounted that is a directory of the RAM file system, so the card was never
mounted and every package downloaded was written into LINCPC.LOG with the system: 856K of it
after forty packages, read back at every boot (minutes before the login).

The SD card is a folder of the PC; dist/repo is served over HTTP from this PC. The test's /etc/rc
runs a script on the card's /usr: it leaves in the RAM /mnt what such a cpk left there, then
installs two packages from the network. The cache must be on the card, the RAM /mnt empty again,
and nothing of the cache in LINCPC.SAV or LINCPC.LOG.

The list of packages in parts (plan item 252): the same repository with its INDEX cut in four is the
source then. The first part goes to /var/lib/cpk, the others to /usr/lib/cpk, which is the card's; a package of the last part is
installed; and of a source that has only one part nothing is left of the others.
"""
import functools, os, shutil, subprocess, sys, tempfile, threading, time
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer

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


RC = "mount /usr\nchmod 755 /usr/bin/cpk\nsh /usr/T.SH > /usr/OUT.TXT\n"


def parts(site):
    """site/p4: dist/repo with its INDEX in four parts; -> the last package of it that is small and needs nothing"""
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    import mkrepo
    real = os.path.join(ROOT, "dist", "repo")
    os.makedirs(os.path.join(site, "p4"))
    os.symlink(real, os.path.join(site, "repo"))
    os.symlink(os.path.join(real, "0.9.0", "pkgs"), os.path.join(site, "p4", "pkgs"))
    blocks, k = [], 1
    while os.path.exists(os.path.join(real, "0.9.0", "INDEX" + (".%d" % k if k > 1 else ""))):
        text = open(os.path.join(real, "0.9.0", "INDEX" + (".%d" % k if k > 1 else ""))).read()
        blocks += [b.strip("\n") + "\n" for b in text.split("\n\n") if b.strip()]
        k += 1
    mkrepo.IN_PART = -(-len(blocks) // 4)
    mkrepo.write_index(os.path.join(site, "p4"), blocks, "INDEX.sum")
    f = lambda b, c: next((l[2:] for l in b.split("\n") if l.startswith(c + " ")), "")
    last = [b for b in blocks[3 * mkrepo.IN_PART:] if not f(b, "N")]
    return len(blocks), f(min(last, key=lambda b: int(f(b, "S"))), "P")


def script(at, last):
    src = "http://%s/repo/0.9.0/" % at
    return ("mkdir /mnt/cpk\nmkdir /mnt/cpk/cache\necho old > /mnt/cpk/cache/dl0.lpk\nls /mnt/cpk/cache > /usr/L0.TXT\n"
            "cpk -y -s %s update > /usr/U.TXT\n"
            "cpk -y -s %s install hello snake > /usr/I.TXT\n"
            "ls /mnt/cpk/cache > /usr/L.TXT\nhello > /usr/H.TXT\n"
            "cpk source add http://%s/p4/\ncpk source del 1\ncpk update > /usr/P.TXT\n"
            "ls /var/lib/cpk > /usr/PL.TXT\nls /usr/lib/cpk > /usr/PM.TXT\n"
            "cpk -y install %s > /usr/PI.TXT\ncpk group > /usr/PG.TXT\n"
            "cpk source add %s\ncpk source del 1\ncpk update > /usr/Q.TXT\nls /usr/lib/cpk > /usr/QM.TXT\n"
            "umount /mnt\nls /mnt > /usr/M.TXT\nsync\necho > /usr/A1.TXT\n" % (src, src, at, last, src))


class Quiet(SimpleHTTPRequestHandler):
    def log_message(self, *a):
        pass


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
        sys.exit("usage: tests/cpkcache.py /path/to/1984 (a folder with 1984.exe of the 1985 fork)")
    repo = os.path.join(ROOT, "dist", "repo", "0.9.0")
    if not os.path.isfile(os.path.join(repo, "INDEX")):
        sys.exit("cpkcache test: no dist/repo (make repo)")
    host = subprocess.run(["hostname", "-I"], capture_output=True, text=True).stdout.split()[0]
    work = tempfile.mkdtemp(prefix="cache1984", dir=os.environ.get("TMPDIR"))
    many, last = parts(os.path.join(work, "site"))
    server = ThreadingHTTPServer(("0.0.0.0", 0), functools.partial(Quiet, directory=os.path.join(work, "site")))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    at = "%s:%d" % (host, server.server_address[1])
    print("the repository on %s" % at)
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
    usr = os.path.join(sd, "usr")
    os.makedirs(os.path.join(usr, "bin"))
    # (CPK=file: another cpk, to see what an older one does: cpk 1.7 fails three of these checks)
    shutil.copy(os.environ.get("CPK") or os.path.join(ROOT, "build", "cpk", "CPK"), os.path.join(usr, "bin", "cpk"))
    open(os.path.join(usr, "T.SH"), "w").write(script(at, last))
    win = subprocess.run(["wslpath", "-w", work], capture_output=True, text=True).stdout.strip()
    open(os.path.join(work, "t.conf"), "w").write(
        "[machine]\nmodel=6128\nmemory=4160\n[hardware]\nmx4=true\nm4=true\nm4_path=%s\\sd\nrtc=true\n" % win)

    def read(name):
        p = os.path.join(usr, name + ".TXT")
        return open(p, errors="replace").read().replace("\x1a", "") if os.path.exists(p) else None

    print("booting in 1984...")
    t0 = time.time()
    emu_p = subprocess.Popen([exe, "--config=%s\\t.conf" % win, "--headless", "--disk-a=%s\\ST.DSK" % win,
                              "--paste=|disc\\nrun\"lincpc\\n", "--exit-after=40000"],
                             cwd=work, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        t_end = time.time() + 900
        while time.time() < t_end and read("A1") is None:
            time.sleep(1)
        time.sleep(3)                   # (the mark is the script's last line: the card's files are whole)
        print("  (the boot and its script: %.0f s)" % (time.time() - t0))
        l0, u, i, l, h, m = (read(x) for x in ("L0", "U", "I", "L", "H", "M"))
        check("the script ran", read("A1") is not None, lambda: (os.listdir(usr), read("OUT")))
        check("before: a cache in the RAM file system's /mnt, as cpk 1.7 left one", l0 is not None and "dl0.lpk" in l0, l0)
        check("cpk update and install from the network: hello is installed and runs",
              os.path.exists(os.path.join(usr, "bin", "hello")) and h is not None and h.strip() != "", (u, i, h))
        cache = os.path.join(sd, "cpk", "cache")
        check("the cache is on the SD card", os.path.isdir(cache) and l is not None,
              lambda: (os.listdir(sd), l))
        check("the RAM file system's /mnt is empty again: the old cache is gone", m is not None and "cpk" not in m, m)
        p, pl, pm, pi, pg, q, qm = (read(x) or "" for x in ("P", "PL", "PM", "PI", "PG", "Q", "QM"))
        check("a list in four parts: %d packages, a Get for each" % many, "  %d packages" % many in p
              and all(" INDEX%s [" % x in p for x in ("", ".2", ".3", ".4")), p)
        check("the first part and the catalogue in /var/lib/cpk, the others on the card", "INDEX.0" in pl and "CATALOG" in pl and "INDEX0" not in pl
              and os.path.isdir(os.path.join(usr, "lib", "cpk")) and all("INDEX0.%d" % k in pm.upper() for k in (2, 3, 4)), (pl, pm))
        check("%s, of the last part, is installed" % last, "%s " % last in pi and "is installed" in pi, pi)
        check("the groups of all the parts", "@desktop" in pg and "1 installed" in pg, pg)
        check("a source with one part: nothing is left of the others", "  %d packages" % many in q and "INDEX0" not in qm.upper(), (q, qm))
        files = [f for f in ("LINCPC.SAV", "LINCPC.LOG") if os.path.exists(os.path.join(sd, f))]
        r = subprocess.run([sys.executable, os.path.join(ROOT, "tools", "lcsav.py")] + [os.path.join(sd, f) for f in files],
                           capture_output=True, text=True)
        size = sum(os.path.getsize(os.path.join(sd, f)) for f in files)
        print("  %s: %d bytes" % (" + ".join(files), size))
        check("the saved system holds nothing of the cache, and no package", "LINCPC.SAV" in files
              and "checksums good" in r.stdout and "/mnt/cpk" not in r.stdout and ".lpk" not in r.stdout
              and size < 40000, lambda: r.stdout[-1500:] + r.stderr)
    finally:
        stop_1984(work)                 # (the power off)
        emu_p.kill()
        emu_p.wait()
        server.shutdown()
        if bad == 0:
            shutil.rmtree(work, ignore_errors=True)
        else:
            print("left in", work)
    print("cpkcache: %s" % ("all ok" if bad == 0 else "%d FAILED" % bad))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
