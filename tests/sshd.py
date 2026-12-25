#!/usr/bin/env python3
"""sshd, the SSH server (sdk/sshd, plan item 23), against OpenSSH's client.

    python3 tests/sshd.py                   on the PC: sshd built for Linux (make sshd-pc)
    python3 tests/sshd.py /path/to/1984     and on LinCPC, in 1984 with its M4 Board (EMU1984=...)

On the PC the same source runs with g++'s C (gcc -m32, so that a long has 32 bits as on the CPC)
in seconds: the key exchange (curve25519-sha256, ssh-ed25519, aes128-gcm@openssh.com, strict),
the host key's fingerprint as ssh shows it, a password login and a shell, a wrong password, a
large output through the channel's window, a client with nothing in common.

In 1984 (the 1985 fork at 4MB: memory=4160) LinCPC boots from the disc with an /etc/rc of the
test's, which runs sshd -1 from the SD card; the CPC makes its host key and prepares the
exchange (about 10 minutes of the CPC's time), then ssh logs in as root and types commands.
1984 listens on the PC's own loopback, which WSL cannot reach without a firewall rule for every
folder 1984.exe runs from, so ssh's ProxyCommand is this file, which has PowerShell relay.
"""
import os, pty, re, select, shutil, signal, socket, subprocess, sys, tempfile, threading, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
PC = os.path.join(ROOT, "build", "sshd-pc")
bad = 0


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        bad += 1
        if show is not None:
            print(show() if callable(show) else show)
    return ok


class Client:
    """ssh on a pseudo-terminal of its own, the password from SSH_ASKPASS."""
    def __init__(self, port, user, password, work, extra=(), proxy=None, verbose=True):
        ask = os.path.join(work, "ask.sh")
        open(ask, "w").write("#!/bin/sh\necho '%s'\n" % password)
        os.chmod(ask, 0o755)
        env = dict(os.environ, SSH_ASKPASS=ask, SSH_ASKPASS_REQUIRE="force")
        cmd = ["ssh", "-t", "-p", str(port), "-o", "StrictHostKeyChecking=no", "-o", "UserKnownHostsFile=/dev/null",
               "-o", "PubkeyAuthentication=no", "-o", "PreferredAuthentications=password",
               "-o", "NumberOfPasswordPrompts=1"] + (["-v"] if verbose else []) + list(extra)
        if proxy:
            cmd += ["-o", "ProxyCommand=" + proxy]
        cmd += ["%s@127.0.0.1" % user]
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            os.execvpe("ssh", cmd, env)
        self.out = b""

    def read(self, secs):
        end = time.time() + secs
        while time.time() < end:
            r, _, _ = select.select([self.fd], [], [], 0.2)
            if r:
                try:
                    d = os.read(self.fd, 65536)
                except OSError:
                    return False
                if not d:
                    return False
                self.out += d
        return True

    def until(self, what, secs):
        end = time.time() + secs
        while time.time() < end:
            if re.search(what, self.text()):
                return True
            if not self.read(1):
                return bool(re.search(what, self.text()))
        return False

    def send(self, s):
        os.write(self.fd, s.encode())

    def text(self):
        return self.out.decode("latin1")

    def end(self, secs=20):
        t = time.time()
        while time.time() - t < secs:
            pid, st = os.waitpid(self.pid, os.WNOHANG)
            if pid:
                return os.waitstatus_to_exitcode(st)
            self.read(0.5)
        os.kill(self.pid, signal.SIGKILL)
        os.waitpid(self.pid, 0)
        return None


BITVISE = os.environ.get("BITVISE", "/mnt/c/Program Files (x86)/Bitvise SSH Client")


class Bitvise:
    """Bitvise SSH Client's terminal on the command line (stermc, on Windows: the PC's own loopback
    reaches both WSL and 1984), its keys from a pipe; -noRegistry: the user's host keys and settings
    are left alone; the host key given by its fingerprint. Without -initialKexTimeout an unattended
    client gives up after 120 s, less than a CPC's key exchange: 0 waits for ever, as the window does;
    and its keep-alive gives up on a server that sends nothing for a while ("unresponsiveness
    timeout"), as a CPC does while it computes: -ka=n."""
    def __init__(self, port, user, password, fp):
        self.p = subprocess.Popen([os.path.join(BITVISE, "stermc.exe"), "%s@127.0.0.1:%d" % (user, port),
                                   "-noRegistry", "-unat=y", "-pw=" + password, "-hostKeyFp=Ed25519," + fp,
                                   "-initialKexTimeout=0", "-ka=n", "-renderMode=passthrough"],
                                  stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        self.out = b""
        self.t0 = time.time()
        self.lock = threading.Lock()
        threading.Thread(target=self._read, daemon=True).start()

    def _read(self):
        while True:
            d = self.p.stdout.read1(4096)
            if not d:
                break
            with self.lock:
                self.out += d

    def text(self):
        with self.lock:
            return self.out.decode("utf-8", "replace").replace("\r", "")

    def until(self, what, secs):
        end = time.time() + secs
        while time.time() < end:
            if re.search(what, self.text()):
                return True
            if self.p.poll() is not None:
                time.sleep(0.5)
                return bool(re.search(what, self.text()))
            time.sleep(0.2)
        return False

    def send(self, s):
        self.p.stdin.write(s.encode())
        self.p.stdin.flush()

    def end(self, secs=30):
        try:
            self.p.stdin.close()
        except OSError:
            pass
        try:
            return self.p.wait(secs)
        except subprocess.TimeoutExpired:
            self.p.kill()
            return None


def bitvise_ok():
    if not os.path.exists(os.path.join(BITVISE, "stermc.exe")):
        print("(no Bitvise SSH Client in %s: BITVISE=...; not tried)" % BITVISE)
        return False
    return True


def bitvise_checks(c, wait, settle):
    """Bitvise's view of the session: the algorithms, the login, a command, exit."""
    ok = c.until("Terminal channel opened.", wait)
    t = c.text()
    check("Bitvise: Curve25519 (strict), the Ed25519 host key, aes128-gcm, with its defaults",
          "First key exchange completed using Curve25519 (strict)" in t and "Algorithm: Ed25519" in t
          and "encryption and integrity: aes128-gcm" in t, t[-1500:])
    check("Bitvise: a password login and a terminal", ok and "Authentication completed." in t, t[-800:])
    time.sleep(settle)                  # (the shell's prompt first; stermc reads a pipe once: all of it)
    c.send("X=bitvise; echo hello-$X-42\rexit\r")     # (LinCPC's sh has no $((...)))
    rc = c.end(settle * 10 + 30)
    check("Bitvise: a command and its output, exit ends it (the shell's status 0)", "hello-bitvise-42" in c.text()
          and "Received exit code 0." in c.text() and rc == 0, (rc, c.text()[-600:]))


def fingerprint(text):
    m = re.search(r"Server host key: ssh-ed25519 (SHA256:\S+)", text)
    return m.group(1) if m else None


# ---- on the PC ----
def on_pc():
    r = subprocess.run(["make", "-s", "sshd-pc"], cwd=ROOT, capture_output=True, text=True)
    if not check("sshd builds for Linux (gcc -m32)", r.returncode == 0, r.stdout + r.stderr):
        return
    work = tempfile.mkdtemp(prefix="sshdtest")
    os.makedirs(os.path.join(work, "keys"))
    import mkpasswd
    open(os.path.join(work, "shadow"), "w").write("cpc:%s:\nlocked:!%s:\n" % (mkpasswd.shadow_field("secret1"),
                                                                            mkpasswd.shadow_field("x")))
    open(os.path.join(work, "passwd"), "w").write("cpc:x:1000:1000:CPC:/tmp:/bin/sh\nlocked:x:1001:1001::/tmp:/bin/sh\n")

    def server(*more):
        log = open(os.path.join(work, "log"), "w")
        p = subprocess.Popen([PC, "-p", "2222", "-1", "-K", os.path.join(work, "keys"), "-S", os.path.join(work, "shadow"),
                              "-W", os.path.join(work, "passwd")] + list(more), stdout=log, stderr=subprocess.STDOUT)
        time.sleep(0.5)
        return p

    def log():
        return open(os.path.join(work, "log")).read()

    try:
        p = server("-d")
        c = Client(2222, "cpc", "secret1", work)
        ok = c.until(r"\$ ", 20)
        c.send("echo hel''lo-from-$((6*7))\n")
        ok = ok and c.until("hello-from-42", 10)
        c.send("exit\n")
        rc = c.end()
        p.wait(10)
        t = c.text()
        check("the algorithms: curve25519-sha256, ssh-ed25519, aes128-gcm@openssh.com both ways",
              "kex: algorithm: curve25519-sha256" in t and "kex: host key algorithm: ssh-ed25519" in t
              and t.count("cipher: aes128-gcm@openssh.com MAC: <implicit>") == 2, t)
        fp = re.search(r"host key ED25519 (SHA256:\S+)", log())
        check("the host key's fingerprint in the log is the one ssh sees", fp and fingerprint(t) == fp.group(1),
              (fp and fp.group(1), fingerprint(t)))
        check("strict key exchange", ", strict" in log(), log())
        check("a password login, a shell, its output; exit ends ssh with status 0",
              ok and 'Authenticated to 127.0.0.1' in t and rc == 0, (rc, t[-600:]))

        p = server()
        c = Client(2222, "cpc", "wrong", work)
        ok = c.until("Permission denied", 30)
        c.end()
        p.kill()
        p.wait()
        check("a wrong password: Permission denied, and the log says so", ok and "wrong password for cpc" in log(), log())

        p = server()
        c = Client(2222, "locked", "x", work)
        ok = c.until("Permission denied", 30)
        c.end()
        p.kill()
        p.wait()
        check("a locked account (! before the hash) cannot log in", ok, c.text()[-300:])

        p = server()
        c = Client(2222, "cpc", "secret1", work, verbose=False)    # (-v would write into the output)
        c.until(r"\$ ", 20)
        c.send("seq 1 20000; exit\n")
        rc = c.end(60)
        p.wait(10)
        nums = [l for l in c.text().replace("\r", "").split("\n") if re.fullmatch(r"\$? ?\d+", l)]
        last = [int(l.split()[-1]) for l in nums]
        check("20000 lines of output through the window, in order (%d came)" % len(last),
              last == list(range(1, 20001)) and rc == 0, (rc, len(last), [(i + 1, v) for i, v in enumerate(last) if v != i + 1][:5]))

        p = server()
        c = Client(2222, "cpc", "secret1", work, extra=["-o", "Ciphers=aes256-ctr"])
        ok = c.until("no matching cipher", 20)
        c.end()
        p.kill()
        p.wait()
        check("a client with no cipher in common is told so", ok, c.text()[-300:])

        if bitvise_ok():                # Bitvise SSH Client, from Windows
            p = server("-d")
            fp = None
            for _ in range(20):
                fp = re.search(r"host key ED25519 SHA256:(\S+)", log())
                if fp:
                    break
                time.sleep(0.2)
            bitvise_checks(Bitvise(2222, "cpc", "secret1", fp.group(1)), 30, 2)
            p.wait(10)
            check("Bitvise: sshd's log names it", "Bitvise SSH Client" in log(), log())
    finally:
        shutil.rmtree(work, ignore_errors=True)


# ---- in 1984 ----
RELAY = """param($port, $wsl, $back)
$a = $null
for ($i = 0; $i -lt 500 -and -not $a; $i++) {
  try { $a = [Net.Sockets.TcpClient]::new('127.0.0.1', [int]$port) } catch { Start-Sleep 3 }
}
if (-not $a) { exit 1 }
$b = [Net.Sockets.TcpClient]::new($wsl, [int]$back)
$t1 = $a.GetStream().CopyToAsync($b.GetStream())
$t2 = $b.GetStream().CopyToAsync($a.GetStream())
[void][Threading.Tasks.Task]::WaitAny(@($t1, $t2))
"""


def proxy(port, ps1):
    """ssh's ProxyCommand: stdin and stdout to LinCPC's port in 1984, through PowerShell."""
    wsl = subprocess.run(["hostname", "-I"], capture_output=True, text=True).stdout.split()[0]
    ls = socket.socket()
    ls.bind(("0.0.0.0", 0))
    ls.listen(1)
    ls.settimeout(1600)
    subprocess.Popen(["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", ps1, str(port), wsl,
                      str(ls.getsockname()[1])], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                     stdin=subprocess.DEVNULL)
    s, _ = ls.accept()

    def up():
        while True:
            d = os.read(0, 4096)
            if not d:
                break
            s.sendall(d)
        s.shutdown(socket.SHUT_WR)
    threading.Thread(target=up, daemon=True).start()
    while True:
        d = s.recv(4096)
        if not d:
            break
        os.write(1, d)


def stop_1984(work):
    tag = os.path.basename(work)
    r = subprocess.run(["powershell.exe", "-NoProfile", "-Command",
                        "Get-CimInstance Win32_Process -Filter \"Name='1984.exe'\" | "
                        "? { $_.CommandLine -like '*%s*' } | %% { $_.ProcessId }" % tag],
                       capture_output=True, text=True)
    for pid in r.stdout.split():
        subprocess.run(["taskkill.exe", "/PID", pid, "/F"], capture_output=True)


def in1984(emu):
    r = subprocess.run(["make", "-s", "build/sshd/SSHD", "dsk"], cwd=ROOT, capture_output=True, text=True)
    if not check("sshd builds for LinCPC", r.returncode == 0, r.stdout + r.stderr):
        return
    work = tempfile.mkdtemp(prefix="sshd1984", dir=os.environ.get("TMPDIR"))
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
    for f in os.listdir(os.path.join(ROOT, "build", "sshd")):
        if f.startswith("SSHD") and not f.endswith(".map"):
            shutil.copy(os.path.join(ROOT, "build", "sshd", f), os.path.join(sd, f.lower()))
    big = "".join(("line %03d " % i + "abcdefghijklmnopqrstuvwxyz0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ")[:63] + "\n"
                  for i in range(128))  # 8K for the output's speed (plan item 211)
    open(os.path.join(sd, "big.txt"), "w").write(big)
    second = bitvise_ok()               # (a second sshd for Bitvise; without it nobody would call)
    open(os.path.join(sd, "T.SH"), "w").write(
        "cp /mnt/sshd /usr/bin/sshd\nchmod 755 /usr/bin/sshd\ncp /mnt/big.txt /root/big.txt\necho == start\n"
        "sshd -p 2222 -1 -d > /mnt/SSHD1.TXT\necho sshd=$?\nls -l /etc/ssh\necho == done\n" +
        ("free > /mnt/FREE.TXT\nsshd -p 2222 -1 -d > /mnt/SSHD2.TXT\necho sshd2=$?\necho == done2\n" if second else ""))
    ps1 = os.path.join(work, "relay.ps1")
    open(ps1, "w").write(RELAY)
    wps1 = subprocess.run(["wslpath", "-w", ps1], capture_output=True, text=True).stdout.strip()
    win = subprocess.run(["wslpath", "-w", work], capture_output=True, text=True).stdout.strip()
    open(os.path.join(work, "t.conf"), "w").write(
        "[machine]\nmodel=6128\nmemory=4160\n[hardware]\nmx4=true\nm4=true\nm4_path=%s\\sd\nrtc=true\n" % win)
    print("booting in 1984; sshd makes its host key and prepares (some minutes)...")
    emu_p = subprocess.Popen([exe, "--config=%s\\t.conf" % win, "--headless", "--disk-a=%s\\ST.DSK" % win,
                              "--paste=|disc\\nrun\"lincpc\\n", "--exit-after=180000"],
                             cwd=work, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    out = os.path.join(sd, "OUT.TXT")

    def text():
        return open(out, errors="replace").read() if os.path.exists(out) else ""
    try:
        # (1984 keeps OUT.TXT open while sshd runs, and from here it looks empty until it is
        # closed: so ssh starts at once, and the relay tries the port until sshd listens on it)
        t1 = time.time()
        import shlex                    # (ssh runs it through sh: the Windows path's backslashes quoted)
        c = Client(2222, "root", "lincpc", work, proxy="%s %s proxy 2222 %s" % (
            shlex.quote(sys.executable), shlex.quote(os.path.abspath(__file__)), shlex.quote(wps1)))
        ok = c.until(r"root@lincpc", 2400)
        print("  logged in after %d s" % (time.time() - t1))
        t = c.text()
        check("the key exchange with the CPC: curve25519-sha256, ssh-ed25519, aes128-gcm@openssh.com",
              "kex: algorithm: curve25519-sha256" in t and t.count("aes128-gcm@openssh.com MAC: <implicit>") == 2, t)
        check("root logs in with a password: the shell's prompt", ok, t[-800:])
        c.read(3)
        c.send("X=ssh; echo hello-$X; uname -a\r")
        ok = c.until("hello-ssh", 120)
        check("a command and its output", ok, c.text()[-600:])
        c.send("ls -l /etc\r")
        ok = c.until("shadow", 120)
        check("ls -l /etc: a screen of output", ok, c.text()[-1200:])
        n0, t2 = len(c.text()), time.time()
        c.send("Y=end; cat /root/big.txt; echo the-$Y\r")
        ok = c.until("the-end", 900)
        dt = time.time() - t2
        lines = re.findall(r"line \d\d\d \S+\r\n", c.text()[n0:])
        check("cat of 8K: its 128 lines, whole", ok and len(lines) == 128 and all(len(l) == 65 for l in lines),
              (len(lines), c.text()[n0:][-600:]))
        print("  8K of output in %.1f s: %d bytes a second" % (dt, len(big) / dt))
        c.send("exit\r")
        rc = c.end(300)
        check("exit ends the session, ssh's status 0", rc == 0, (rc, c.text()[-400:]))
        s1 = os.path.join(sd, "SSHD1.TXT")    # (1984 shows it once sshd has closed it: once it has ended)
        t2 = time.time()
        while time.time() - t2 < 180 and not (os.path.exists(s1) and os.path.getsize(s1)):
            time.sleep(2)
        log1 = open(s1, errors="replace").read() if os.path.exists(s1) else ""
        check("sshd -1 ends after its client (%d s after it)" % (time.time() - t2), "the client has gone" in log1, log1)
        fpc = fingerprint(t)            # (sshd's log is read at the end: 1984 shows OUT.TXT once closed)
        if second and fpc:              # again, with Bitvise: the second sshd prepares the next exchange first
            t1 = time.time()
            for _ in range(200):        # (until it listens)
                c = Bitvise(2222, "root", "lincpc", fpc.split(":", 1)[1])
                if c.until("Connection established.", 20):
                    break
                c.end(5)
                time.sleep(10)
            s2 = os.path.join(sd, "SSHD2.TXT")
            if not c.until("Connection established.", 1):
                print("  the second sshd: %r" % (open(s2, errors="replace").read() if os.path.exists(s2) else None))
            bitvise_checks(c, 2400, 20)
            print("  Bitvise logged in and out after %d s" % (time.time() - t1))
        t0 = time.time()
        while time.time() - t0 < 600 and ("== done2" if second else "== done") not in text():
            time.sleep(3)
        check("sshd made its host key, prepared and waited", "waiting for a client" in log1, log1)
        fp = re.search(r"host key ED25519 (SHA256:\S+)", log1)
        check("the fingerprint in sshd's log is the one ssh saw", fp and fpc == fp.group(1),
              (fp and fp.group(1), fpc))
        check("sshd -1 ends after its client; the key is root's alone",
              "sshd=0" in text() and re.search(r"-rw------- .*hostkey", text()), text)
        if second and fpc:
            s2 = os.path.join(sd, "SSHD2.TXT")
            log2 = open(s2, errors="replace").read() if os.path.exists(s2) else ""
            check("Bitvise: sshd's log names it, and the second sshd -1 ends after it",
                  "Bitvise SSH Client" in log2 and "sshd2=0" in text(), (log2, text()))
        print(log1 + text())
    finally:
        stop_1984(work)
        emu_p.kill()
        emu_p.wait()
        if bad == 0:
            shutil.rmtree(work, ignore_errors=True)
        else:
            print("left in", work)


def main():
    if len(sys.argv) > 1 and sys.argv[1] == "proxy":
        proxy(int(sys.argv[2]), sys.argv[3])
        return 0
    on_pc()
    emu = sys.argv[1] if len(sys.argv) > 1 else os.environ.get("EMU1984")
    if emu:
        if not os.path.isfile(os.path.join(emu, "1984.exe")):
            sys.exit("no 1984.exe in %s" % emu)
        in1984(emu)
    else:
        print("(no 1984: LinCPC itself is not tried; tests/sshd.py /path/to/1984)")
    print("sshd: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
