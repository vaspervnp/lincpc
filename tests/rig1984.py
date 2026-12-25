"""LinCPC in the 1984 emulator with its M4 Board, for the tests that need the board: a boot disc whose /etc/rc is the
test's, a folder of the PC as the SD card. (The 1985 fork's Windows build, started from WSL.)

    with Rig(emu, "net", "mount /mnt\\nsh /mnt/T.SH\\n") as r:
        r.put("T.SH", "echo > /mnt/DONE.TXT\\n")
        r.boot()
        r.wait("DONE", 300)
"""
import os, shutil, subprocess, sys, tempfile, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
bad = [0]


def check(what, ok, show=None):
    print("%s: %s" % ("ok  " if ok else "FAIL", what), flush=True)
    if not ok:
        bad[0] += 1
        if show is not None:
            print("     ", show() if callable(show) else show, flush=True)
    return ok


def emulator(name):
    """the emulator's folder: the script's argument, or EMU1984"""
    emu = sys.argv[1] if len(sys.argv) > 1 else os.environ.get("EMU1984")
    if not emu or not os.path.isfile(os.path.join(emu, "1984.exe")):
        sys.exit("usage: tests/%s.py /path/to/1984 (a folder with 1984.exe of the 1985 fork)" % name)
    return emu


def address():
    """this PC as the CPC finds it"""
    return subprocess.run(["hostname", "-I"], capture_output=True, text=True).stdout.split()[0]


class Rig:
    def __init__(self, emu, tag, rc, make=("dsk",)):
        self.work = tempfile.mkdtemp(prefix=tag + "1984", dir=os.environ.get("TMPDIR"))
        self.sd = os.path.join(self.work, "sd")
        os.makedirs(self.sd)
        path = os.path.join(ROOT, "rootfs", "etc", "rc")
        saved = open(path, "rb").read()
        quiet = dict(cwd=ROOT, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:                            # the boot disc, with an /etc/rc of the test's
            open(path, "w").write(rc)
            subprocess.run(["make", "-s"] + list(make), check=True, **quiet)
            shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), os.path.join(self.work, "T.DSK"))
        finally:
            open(path, "wb").write(saved)
            subprocess.run(["make", "-s", "dsk"], **quiet)
        for f in os.listdir(emu):
            p = os.path.join(emu, f)
            (shutil.copytree if os.path.isdir(p) else shutil.copy)(p, os.path.join(self.work, f))
        os.chmod(os.path.join(self.work, "1984.exe"), 0o755)
        self.win = subprocess.run(["wslpath", "-w", self.work], capture_output=True, text=True).stdout.strip()
        self.p = None

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.off()
        if bad[0] == 0:
            shutil.rmtree(self.work, ignore_errors=True)
        else:
            print("left in", self.work)

    def path(self, name):
        return os.path.join(self.sd, name)

    def put(self, name, data):
        os.makedirs(os.path.dirname(self.path(name)), exist_ok=True)
        open(self.path(name), "wb").write(data.encode() if isinstance(data, str) else data)

    def read(self, name):
        """a text file that LinCPC has written, or "" """
        p = self.path(name + ".TXT")
        return open(p, errors="replace").read().replace("\x1a", "") if os.path.exists(p) else ""

    def boot(self, memory=4160, more="", args=(), frames=90000, start="|disc\\nrun\"lincpc\\n"):
        open(os.path.join(self.work, "t.conf"), "w").write(
            "[machine]\nmodel=6128\nmemory=%d\n[hardware]\nmx4=true\nm4=true\nm4_path=%s\\sd\nrtc=true\n%s" % (memory, self.win, more))
        print("booting in 1984...", flush=True)
        self.p = subprocess.Popen([os.path.join(self.work, "1984.exe"), "--config=%s\\t.conf" % self.win, "--headless",
                                   "--disk-a=%s\\T.DSK" % self.win, "--exit-after=%d" % frames] +
                                  (["--paste=" + start] if start else []) + list(args),
                                  cwd=self.work, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    def wait(self, name, secs):
        """until the CPC has written that file"""
        end = time.time() + secs
        while time.time() < end and not os.path.exists(self.path(name + ".TXT")):
            time.sleep(0.5)
        time.sleep(1.5)
        return os.path.exists(self.path(name + ".TXT"))

    def off(self):
        """the power off (Popen.kill leaves the Windows process running)"""
        if self.p is None:
            return
        r = subprocess.run(["powershell.exe", "-NoProfile", "-Command",
                            "Get-CimInstance Win32_Process -Filter \"Name='1984.exe'\" | "
                            "? { $_.CommandLine -like '*%s*' } | %% { $_.ProcessId }" % os.path.basename(self.work)],
                           capture_output=True, text=True)
        for pid in r.stdout.split():
            subprocess.run(["taskkill.exe", "/PID", pid, "/F"], capture_output=True)
        self.p.kill()
        self.p.wait()
        self.p = None


def done(name):
    print("%s: %s" % (name, "all ok" if not bad[0] else "%d FAILED" % bad[0]))
    return 1 if bad[0] else 0
