#!/usr/bin/env python3
"""Test browse, the web browser (sdk/examples/browse.cpp, plan item 75).

    python3 tests/browse.py                     on the PC and in the headless emulator
    python3 tests/browse.py /path/to/1984       and on the network, in 1984 with its M4 Board
                                                (or EMU1984=...; the folder with 1984.exe and roms/)

1. On the PC: the same source, built with g++ (tests/browse/pc.h stands in for LinCPC's calls),
   turns tests/browse/*.html into text, which must be tests/browse/*.txt: paragraphs, wrapping,
   entities, UTF-8 (what the CPC shows badly becomes ASCII), comments longer than a tag, scripts
   and styles left out, links numbered (an empty one taken back), lists, tables, <pre>, forms.
2. In the headless emulator cpk installs browse from the net disc (dist/lincpc-net.dsk), and
   browse -dump turns the same page into the same text there; without a network it says so.
3. In 1984 a server of this test plays FrogFind on the PC: a search form, results, an article in
   chunks, a redirect. browse runs over telnet (the terminal is read with a small VT100 of the
   test): the field filled in sends the form with its hidden key, DOWN chooses the result, RETURN
   follows it, SPACE pages, LEFT goes back, g goes to an address that redirects.
"""
import os, re, shutil, socket, subprocess, sys, tempfile, threading, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HERE = os.path.join(ROOT, "tests", "browse")
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
bad = 0
PAGES = ("page", "greek")


def check(what, ok, show=None):
    global bad
    print("%s %s" % ("ok:  " if ok else "FAIL:", what))
    if not ok:
        bad += 1
        if show is not None:
            print(show)
    return ok


# ---- 1. on the PC ----
def on_pc():
    work = tempfile.mkdtemp(prefix="browse")
    src = open(os.path.join(ROOT, "sdk", "examples", "browse.cpp")).read()
    src = re.sub(r"#include <(stdio|string|stdlib|unistd|fcntl)\.h>", "", src).replace("socket(SOCK_STREAM)", "socket(1)")
    open(os.path.join(work, "b.cpp"), "w").write(src)
    exe = os.path.join(work, "b")
    r = subprocess.run(["g++", "-std=c++11", "-funsigned-char", "-Wall", "-Wno-unused-function", "-g",
                        "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined",
                        "-include", os.path.join(HERE, "pc.h"), "-o", exe, os.path.join(work, "b.cpp")],
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if not check("browse.cpp builds cleanly with g++", r.returncode == 0 and "warning" not in r.stdout, r.stdout):
        return
    for p in PAGES:
        r = subprocess.run([exe, "-dump", p + ".html"], cwd=HERE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        want = open(os.path.join(HERE, p + ".txt"), "rb").read()
        check("on the PC, %s.html is %s.txt" % (p, p), r.returncode == 0 and r.stdout == want and not r.stderr,
              (r.stdout.decode("utf-8", "replace"), r.stderr.decode("utf-8", "replace")))
    # links as long as FrogFind's news has (Google News, 230 characters and more): the address of the
    # chosen one on the status line once overran its buffer, and on the CPC the program's stack
    long = os.path.join(work, "long.html")
    open(long, "w").write("<html><body>" + "".join(
        '<p><a href="/news?a=https%%3A%%2F%%2Fnews.google.com%%2Frss%%2Farticles%%2F%s&k=K%d">Story %d</a></p>'
        % ("CBMi" + "x" * (200 + 7 * i), i, i) for i in range(30)) + "</body></html>")
    r = subprocess.run([exe, long], input=b"\x1b[B\x1b[B   \x1b[Bq", stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                       timeout=60)
    check("on the PC, links of 230-400 characters: the status line shows the chosen one",
          r.returncode == 0 and not r.stderr and b"/news?a=" in r.stdout, r.stderr.decode("utf-8", "replace")[:2000])
    # a page used while it loads (plan item 83), and Back from the page kept (plan item 82): A is long,
    # its first link goes to B. DOWN and RETURN come while A loads: they choose the link and stop A;
    # LEFT comes back to A as far as it had come, from the files kept (A is not read again); END shows
    # that its end never came. With too little memory free A is read again.
    pa, pb = os.path.join(work, "a.html"), os.path.join(work, "b.html")
    open(pa, "w").write('<html><body><p><a href="b.html">To page B</a></p>' + "".join(
        "<p>Para P%04d of page A, with words enough to fill most of a line of the screen.</p>" % i
        for i in range(1, 400)) + "<p>THE END OF A</p></body></html>")
    open(pb, "w").write("<html><body><h1>Story B</h1><p>Page B is short.</p></body></html>")
    keys = b"\x1b[B\r\x1b[D\x1b[Fq"
    env = dict(os.environ, BROWSE_LOG="1", BROWSE_FREE_K="600")
    r = subprocess.run([exe, pa], input=keys, stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=60, env=env)
    err, out = r.stderr.decode(), r.stdout.decode("utf-8", "replace")
    opened = [l for l in err.splitlines() if l.startswith("open ")]
    check("on the PC, keys while a page loads: RETURN on its first link stops it and goes there",
          r.returncode == 0 and "Story B" in out and "AddressSanitizer" not in err and "P0001" in out
          and "THE END OF A" not in out, (err[:2000], out[-1500:]))
    check("Back with 600K free: the page left was kept, not read again",
          opened[-2:] == ["open " + pa, "open " + pb] and opened.count("open " + pa) == 2, opened)  # (main looks once)
    env["BROWSE_FREE_K"] = "300"
    r = subprocess.run([exe, pa], input=keys, stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=60, env=env)
    opened = [l for l in r.stderr.decode().splitlines() if l.startswith("open ")]
    check("with 300K free: read again", opened[-3:] == ["open " + pa, "open " + pb, "open " + pa], opened)
    shutil.rmtree(work)


# ---- 2. in the headless emulator ----
def headless():
    import cpctest
    import cc as cctest
    net = os.path.join(ROOT, "dist", "lincpc-net.dsk")
    if not os.path.exists(net):
        sys.exit("there is no dist/lincpc-net.dsk: make net")
    work = tempfile.mkdtemp(prefix="browse")
    dsk = os.path.join(work, "net.dsk")
    shutil.copy(net, dsk)
    cpctest.disc_remove(dsk, "MAIL.LPK")       # (room for the pages: the test installs browse alone)
    shutil.copy(os.path.join(HERE, "page.html"), os.path.join(work, "PAGE.HTM"))
    open(os.path.join(work, "A.HTM"), "w").write('<html><body><p><a href="b.htm">To page B</a></p>' + "".join(
        "<p>Para P%04d of page A, with words enough to fill most of a line.</p>" % i for i in range(1, 260))
        + "<p>THE END OF A</p></body></html>")
    open(os.path.join(work, "B.HTM"), "w").write("<html><body><h1>Story B</h1><p>Page B is short.</p></body></html>")
    for f in ("PAGE.HTM", "A.HTM", "B.HTM"):
        subprocess.run(["iDSK", dsk, "-i", os.path.join(work, f), "-t", "2"],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
    if cpctest.disc_free(dsk)[0] < 0:
        sys.exit("FAIL: the test disc is full")
    s = cctest.login(os.path.join(ROOT, "dist", "lincpc.dsk"))
    check("cpk installs browse from the net disc", cctest.cpk(s, "browse", disc=dsk))
    want = open(os.path.join(HERE, "page.txt")).read().replace("2. two.html", "2. /media/fd0/two.html")
    ok = cctest.until(s, "browse -dump /media/fd0/page.htm > /tmp/o", "dmp", 60000)
    cctest.until(s, "wc -c /tmp/o", "wc", 2000)
    size = [l for l in s.screen() if "/tmp/o" in l]
    check("browse -dump turns the page into text (%d bytes)" % len(want),
          ok and size and size[-1].split()[0] == str(len(want.encode())), (s.screen(), len(want)))
    for part, cmd in (("its start", "head -18 /tmp/o"), ("its end", "tail -14 /tmp/o")):
        cctest.until(s, cmd, "pr", 2000)
        scr = s.screen()[1:]            # (under the status bar; the screen was cleared first)
        end = [k for k, l in enumerate(scr) if l.startswith("pr=")]
        got = [l.rstrip() for l in scr[:end[0] if end else len(scr)]]
        lines = want.split("\n")[:-1]
        exp = lines[:18] if cmd.startswith("head") else lines[-14:]
        got = got[:len(exp)]
        exp = ["".join(c if ord(c) < 128 else "?" for c in l).rstrip() for l in exp]   # (no language pack)
        check("as on the PC: " + part, got == exp, "\n".join(got))
    cctest.until(s, "browse -dump http://example.com/", "nonet", 3000)
    check("without a network it says so", any("No network" in l for l in s.screen())
          and any(l.startswith("nonet=1") for l in s.screen()), "\n".join(s.screen()))
    cctest.until(s, "browse -h", "help", 3000)
    check("browse -h", any("FrogFind" in l for l in s.screen()), "\n".join(s.screen()))
    # a page used while it loads (plan item 83): A takes about 20 seconds; DOWN chooses its link
    # once the first screen is there, RETURN stops A and goes to B
    s.line("clear; browse /media/fd0/a.htm; echo bq=$?", settle=0)
    ok = s.wait_for("P0010", 3000)
    check("the first screen of a page while the rest loads", ok and not s.wait_for("THE END OF A", 1),
          "\n".join(s.screen()))
    s.press(cpctest.K_DOWN)
    s.frames(100)
    s.type("\r")
    t0 = 0
    ok = False
    for t0 in range(0, 500, 10):
        s.frames(10)
        if any("Story B" in l for l in s.screen()):
            ok = True
            break
    check("while it loads: DOWN, RETURN: page B in %.1f s (A would have taken ~20 s more)" % (t0 / 50), ok,
          "\n".join(s.screen()))
    s.type("q")
    cctest.until(s, "true", "after", 2000)


# ---- 3. in 1984, on the network ----
seen = []                               # (path) of the requests


def article():
    return ("<html><head><title>The article</title></head><body><h1>An article</h1>\n" +
            "".join("<p>Paragraph %d of the article, with words enough to fill a line of the screen "
                    "and a little more.</p>\n" % i for i in range(1, 41)) + "<p>THE END</p></body></html>")


class Frog(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *a):
        pass

    def answer(self, body, code=200, extra=(), chunked=False):
        b = body.encode()
        self.send_response(code)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        for k, v in extra:
            self.send_header(k, v)
        if chunked:
            self.send_header("Transfer-Encoding", "chunked")
            self.end_headers()
            for i in range(0, len(b), 300):
                c = b[i:i + 300]
                self.wfile.write(b"%x\r\n%s\r\n" % (len(c), c))
            self.wfile.write(b"0\r\n\r\n")
        else:
            self.send_header("Content-Length", str(len(b)))
            self.end_headers()
            self.wfile.write(b)

    def do_GET(self):
        seen.append(self.path)
        if self.path.startswith("/read"):
            self.answer(article(), chunked=True)
        elif self.path == "/old":
            self.answer("moved", 302, [("Location", "/read?a=http%3A%2F%2Fexample.com%2Fold&k=K1")])
        elif self.path.startswith("/?q="):
            self.answer('<html><body><form action="/" method="get">Leap again: <input type="text" name="q" '
                        'value="cpc"><input type="hidden" name="k" value="K1"></form><hr>'
                        '<p>Results for <b>cpc</b></p>'
                        '<a href="/read?a=http%3A%2F%2Fexample.com%2Fcpc&amp;k=K1">The CPC article</a><br>'
                        'About the CPC.</body></html>')
        else:
            self.answer('<html><body><center><h1>FrogFind!</h1><form action="/" method="get">Web search: '
                        '<input type="text" size="30" name="q"><input type="hidden" name="k" value="K1">'
                        '<input type="submit" value="Ribbbit!"></form></center></body></html>')


class VT:
    """Enough of a VT100 for what browse writes: cursor, clear, inverse."""
    def __init__(self, rows=25, cols=80):
        self.R, self.C = rows, cols
        self.g = [[" "] * cols for _ in range(rows)]
        self.inv = [[0] * cols for _ in range(rows)]
        self.r = self.c = self.a = 0
        self.buf = b""

    def feed(self, data):
        b = self.buf + data
        i = 0
        while i < len(b):
            ch = b[i]
            if ch == 27:
                m = re.match(rb"\x1b\[([0-9;?]*)([A-Za-z])", b[i:])
                if not m:
                    if len(b) - i < 12:
                        break
                    i += 1
                    continue
                self.esc(m.group(1).decode(), m.group(2).decode())
                i += m.end()
                continue
            if ch == 13:
                self.c = 0
            elif ch == 10:
                self.r = min(self.r + 1, self.R - 1)
            elif ch >= 32 and not 0x80 <= ch < 0xC0:
                if self.c < self.C:
                    self.g[self.r][self.c] = chr(ch) if ch < 128 else "#"
                    self.inv[self.r][self.c] = self.a
                self.c += 1
            i += 1
        self.buf = b[i:]

    def esc(self, p, f):
        n = [int(x) for x in p.replace("?", "").split(";") if x] or [0]
        if f == "H":
            self.r, self.c = max(0, (n[0] or 1) - 1), max(0, ((n[1] if len(n) > 1 else 1) or 1) - 1)
        elif f == "J":
            self.g = [[" "] * self.C for _ in range(self.R)]
            self.inv = [[0] * self.C for _ in range(self.R)]
        elif f == "K":
            for c in range(self.c, self.C):
                self.g[self.r][c] = " "
                self.inv[self.r][c] = 0
        elif f == "m":
            self.a = 1 if n[0] == 7 else 0

    def lines(self):
        return ["".join(r).rstrip() for r in self.g]

    def chosen(self):                   # the inverse text above the status row
        return [("".join(self.g[r][c] for c in range(self.C) if self.inv[r][c])) for r in range(self.R - 2)
                if any(self.inv[r])]


RELAY = """param($wsl, $port)
$a = $null
for ($i = 0; $i -lt 60 -and -not $a; $i++) {
  try { $a = [Net.Sockets.TcpClient]::new('127.0.0.1', 23) } catch { Start-Sleep 3 }
}
if (-not $a) { exit 1 }
$b = [Net.Sockets.TcpClient]::new($wsl, [int]$port)
$t1 = $a.GetStream().CopyToAsync($b.GetStream())
$t2 = $b.GetStream().CopyToAsync($a.GetStream())
[void][Threading.Tasks.Task]::WaitAny(@($t1, $t2))
"""


class Telnet:
    """A telnet session with LinCPC in 1984. PowerShell connects to 1984 on the PC's own loopback and
    to the test in WSL, and relays: a connection from WSL into Windows would need a firewall rule
    for every folder 1984.exe is started from."""
    def __init__(self, wsl_ip, work):
        ls = socket.socket()
        ls.bind(("0.0.0.0", 0))
        ls.listen(1)
        ls.settimeout(240)
        ps1 = os.path.join(work, "relay.ps1")
        open(ps1, "w").write(RELAY)
        win = subprocess.run(["wslpath", "-w", ps1], capture_output=True, text=True).stdout.strip()
        self.relay = subprocess.Popen(["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", win,
                                       wsl_ip, str(ls.getsockname()[1])],
                                      stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self.s, _ = ls.accept()
        ls.close()
        self.vt = VT()
        self.read(4)

    def read(self, secs):
        self.s.settimeout(0.3)
        t, got = time.time(), b""
        while time.time() - t < secs:
            try:
                d = self.s.recv(4096)
                if not d:
                    break
                got += d
            except socket.timeout:
                pass
        out, i = bytearray(), 0
        while i < len(got):             # telnet's own commands out
            if got[i] == 255 and i + 2 < len(got):
                i += 3
                continue
            out.append(got[i])
            i += 1
        self.vt.feed(bytes(out))

    def keys(self, k, secs=5):
        self.s.sendall(k.encode())
        self.read(secs)

    def until(self, what, secs):        # wait for text on the screen
        t = time.time()
        while time.time() - t < secs:
            if any(what in l for l in self.vt.lines()):
                return True
            self.read(2)
        return False


def in1984(emu):
    host = subprocess.run(["hostname", "-I"], capture_output=True, text=True).stdout.split()[0]
    server = ThreadingHTTPServer(("0.0.0.0", 0), Frog)
    at = "http://%s:%d" % (host, server.server_address[1])
    threading.Thread(target=server.serve_forever, daemon=True).start()
    work = tempfile.mkdtemp(prefix="browse", dir=os.environ.get("TMPDIR"))
    rc = os.path.join(ROOT, "rootfs", "etc", "rc")
    saved = open(rc, "rb").read()
    try:                                # the boot disc, with an /etc/rc of the test's
        open(rc, "w").write("mount /usr\nmount /mnt\nsh /mnt/T.SH > /mnt/OUT.TXT\n")
        subprocess.run(["make", "dsk"], cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
        shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), os.path.join(work, "BT.DSK"))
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
    shutil.copy(os.path.join(ROOT, "build", "BROWSE"), os.path.join(sd, "browse"))
    open(os.path.join(sd, "T.SH"), "w").write(
        "cp /mnt/browse /usr/bin/browse\nchmod 755 /usr/bin/browse\n"
        "browse -dump %s/old > /mnt/D1.TXT\necho d1=$?\ntelnetd\necho == ready\n" % at)
    win = subprocess.run(["wslpath", "-w", work], capture_output=True, text=True).stdout.strip()
    open(os.path.join(work, "t.conf"), "w").write(
        "[machine]\nmodel=6128\nmemory=4160\n[hardware]\nmx4=true\nm4=true\nm4_path=%s\\sd\nrtc=true\n" % win)
    print("booting in 1984 (some minutes)...")
    emu_p = subprocess.Popen([exe, "--config=%s\\t.conf" % win, "--headless", "--disk-a=%s\\BT.DSK" % win,
                              "--paste=|disc\\nrun\"lincpc\\n", "--exit-after=45000"],
                             cwd=work, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    out = os.path.join(sd, "OUT.TXT")
    t0 = time.time()
    while time.time() - t0 < 400 and not (os.path.exists(out) and "== ready" in open(out, errors="replace").read()):
        time.sleep(3)
    d1 = open(os.path.join(sd, "D1.TXT"), errors="replace").read() if os.path.exists(os.path.join(sd, "D1.TXT")) else ""
    check("-dump follows a redirect and reads a body in chunks",
          "d1=0" in open(out).read() and "Paragraph 40" in d1 and "THE END" in d1, d1[-300:])
    try:
        t = Telnet(host, work)
        t.keys("root\r", 3)
        t.keys("lincpc\r", 4)
        t.keys("browse %s/\r" % at, 20)
        check("browse shows the first page, the field chosen",
              t.until("FrogFind!", 30) and t.vt.chosen() and t.vt.chosen()[0].startswith("[1]___"),
              "\n".join(t.vt.lines()))
        t.keys("\r", 4)
        t.keys("amstrad cpc\r", 5)
        check("RETURN on the field: its text and the hidden key go with the form",
              t.until("The CPC article", 60) and any(p.startswith("/?q=amstrad+cpc&k=K1") for p in seen),
              (seen, "\n".join(t.vt.lines())))
        t.keys("\x1b[B", 6)
        check("DOWN chooses the next link", t.vt.chosen() and t.vt.chosen()[0].startswith("[2]The CPC article"),
              (t.vt.chosen(), "\n".join(t.vt.lines())))
        t.keys("\r", 10)
        check("RETURN follows the link (an article in chunks)",
              t.until("Paragraph 1 of", 120) and any(p.startswith("/read?a=http%3A%2F%2Fexample.com%2Fcpc") for p in seen),
              "\n".join(t.vt.lines()))
        t.until("%", 120)               # loaded: the status shows how far down the page is
        t.keys(" ", 8)
        shown = [int(m.group(1)) for l in t.vt.lines() for m in [re.search(r"Paragraph (\d+) of", l)] if m]
        check("SPACE: the next screen (paragraphs %s)" % shown, shown and min(shown) > 5, "\n".join(t.vt.lines()))
        t.keys("\x1b[D", 10)
        check("LEFT goes back to the results", t.until("The CPC article", 90), "\n".join(t.vt.lines()))
        t.keys("g", 3)
        t.keys("\x7f" * 80, 6)            # (the address shown, taken away)
        t.keys("%s/old\r" % at, 10)
        check("g: an address that redirects", t.until("An article", 120), "\n".join(t.vt.lines()))
        t.keys("q", 5)
        check("q leaves it", t.until("root@lincpc", 20), "\n".join(t.vt.lines()))
    finally:
        server.shutdown()
        stop_1984(work)
        emu_p.kill()
        emu_p.wait()


def stop_1984(work):
    """The Windows process itself (killing what WSL started leaves 1984.exe running), found by the
    test's folder in its command line."""
    tag = os.path.basename(work)
    r = subprocess.run(["powershell.exe", "-NoProfile", "-Command",
                        "Get-CimInstance Win32_Process -Filter \"Name='1984.exe'\" | "
                        "? { $_.CommandLine -like '*%s*' } | %% { $_.ProcessId }" % tag],
                       capture_output=True, text=True)
    for pid in r.stdout.split():
        subprocess.run(["taskkill.exe", "/PID", pid, "/F"], capture_output=True)


def main():
    on_pc()
    headless()
    emu = sys.argv[1] if len(sys.argv) > 1 else os.environ.get("EMU1984")
    if emu:
        in1984(emu)
    print("%s" % ("all browse tests passed" if not bad else "%d browse test(s) failed" % bad))
    sys.exit(1 if bad else 0)


main()
