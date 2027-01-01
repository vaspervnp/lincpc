#!/usr/bin/env python3
"""webscreen (sdk/webscreen, plan item 235): the Amstrad's screen in a browser, its keys and its mouse.

    python3 tests/webscreen.py              (make test-webscreen) on the PC, with the sanitizers and a WebSocket client of
                                            the test's; then the scan of the screen in LinCPC, which has no network there
    EMU1984=/path/to/1984 ... webscreen.py  and all of it in 1984 with its M4 Board
"""
import base64, hashlib, os, random, re, shutil, socket, struct, subprocess, sys, tempfile, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tests"))
sys.path.insert(0, os.path.join(ROOT, "tools"))
B = os.path.join(ROOT, "build", "webscreen")
bad = 0


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what), flush=True)
    if not ok:
        bad += 1
        if show is not None:
            print("     ", str(show() if callable(show) else show)[:1500], flush=True)
    return ok


def http(port, text, tries=40):
    for _ in range(tries):
        s = socket.socket()
        s.settimeout(30)
        try:
            s.connect(("127.0.0.1", port))
            s.sendall(text.encode())
            out = b""
            while True:
                b = s.recv(4096)
                if not b:
                    break
                out += b
            if out:
                return out.decode("utf-8", "replace")
        except OSError:
            pass
        finally:
            s.close()
        time.sleep(.2)
    return ""


class Page:
    """what the page does: a copy of the screen's memory, kept up by the messages"""
    def __init__(self, port, code, origin=True):
        self.ram, self.state, self.buf, self.pieces, self.pings = bytearray(16384), None, b"", 0, 0
        for _ in range(40):
            self.s = s = socket.socket()
            s.settimeout(30)
            key = base64.b64encode(os.urandom(16)).decode()
            try:
                s.connect(("127.0.0.1", port))
                s.sendall(("GET /ws HTTP/1.1\r\nHost: cpc:8081\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n%sSec-WebSocket-Key: %s\r\nSec-WebSocket-Version: 13\r\nCookie: code=nothis; screen=%s\r\n\r\n"
                           % ("Origin: http://%s\r\n" % (origin if isinstance(origin, str) else "cpc:8081") if origin else "", key, code)).encode())
                while b"\r\n\r\n" not in self.buf:
                    b = s.recv(4096)
                    if not b:
                        break
                    self.buf += b
            except OSError:
                pass
            if self.buf:
                break
            time.sleep(.2)
        head, _, self.buf = self.buf.partition(b"\r\n\r\n")
        self.head = head.decode()
        want = base64.b64encode(hashlib.sha1((key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").encode()).digest()).decode()
        self.open = "101 Switching" in self.head and "Sec-WebSocket-Accept: " + want in self.head
        self.port = port

    def send(self, *data, mask=True, op=2):
        d, m = bytes(data), os.urandom(4) if mask else b""
        self.s.sendall(bytes([0x80 | op, len(d) | (0x80 if mask else 0)]) + m + (bytes(c ^ m[i & 3] for i, c in enumerate(d)) if mask else d))

    def take(self, secs=1.0, until=None):       # what comes in that time; False: the connection has ended
        end = time.time() + secs
        while time.time() < end:
            while len(self.buf) > 1:
                n, at = self.buf[1], 2
                assert self.buf[0] in (0x82, 0x89) and n < 127, self.buf[:8]
                if n == 126:
                    if len(self.buf) < 4:
                        break
                    n, at = self.buf[2] << 8 | self.buf[3], 4
                if len(self.buf) < at + n:
                    break
                d, op, self.buf = self.buf[at:at + n], self.buf[0] & 15, self.buf[at + n:]
                if op == 9:
                    self.pings += 1
                    self.send(op=10)
                else:
                    self.got(d)
                if until and until():
                    return True
            self.s.settimeout(max(.01, end - time.time()))
            try:
                b = self.s.recv(4096)
                if not b:
                    return False
                self.buf += b
            except (socket.timeout, TimeoutError):
                break
            except OSError:
                return False
        return True

    def got(self, d):
        if d[0] == 0:
            assert len(d) == 23
            self.state = d
            return
        assert d[0] == 1
        p = 1
        while p < len(d):
            at, bits, last, p = d[p] * 64, int.from_bytes(d[p + 1:p + 9], "big"), 0, p + 9
            self.pieces += 1
            for i in range(64):
                if bits >> (63 - i) & 1:
                    last = d[p]
                    p += 1
                self.ram[at + i] = last
        assert p == len(d)


class Server:
    def __init__(self, exe, work):
        self.ram, self.log = work + "/ram", work + "/log"
        s = socket.socket()
        s.bind(("127.0.0.1", 0))
        self.port = s.getsockname()[1]
        s.close()
        self.show(bytes(16384))
        open(self.log, "w").close()
        self.err = open(work + "/err", "w+")
        self.p = subprocess.Popen([exe, "-p", str(self.port)], stdout=subprocess.PIPE, stderr=self.err, text=True,
                                  env=dict(os.environ, WEBSCREEN_RAM=self.ram, WEBSCREEN_LOG=self.log, WEBSCREEN_PAGE=ROOT + "/sdk/webscreen/page.html", ASAN_OPTIONS="detect_leaks=0"))
        t = ""
        while "ends it" not in t:
            t += self.p.stdout.readline()
        self.code = re.search(r"The code: (\w{6})\n", t)[1]
        self.said = t

    def show(self, ram, drawn=0, mode=2, scroll=0, inks=bytes(range(0x40, 0x51))):
        self.now = bytes(ram)
        open(self.ram + "~", "wb").write(bytes([6 if drawn else 0, drawn, mode, scroll & 255, scroll >> 8]) + inks + self.now)
        os.replace(self.ram + "~", self.ram)

    def __enter__(self): return self
    def __exit__(self, *_):
        self.p.kill()
        self.p.wait()
        self.err.seek(0)
        e = self.err.read()
        check("no word from the sanitizers", not e, e[:1500])


def screens():
    rnd = random.Random(4)
    text = bytearray(16384)
    for i in range(0, 16384, 3):
        text[i] = rnd.choice((0, 0, 0x18, 0x3C, 0xFF))
    return [bytes(rnd.randrange(256) for _ in range(16384)), bytes(text), bytes([0xF0]) * 16384, bytes(i >> 6 & 255 for i in range(16384))]


def on_pc():
    work = tempfile.mkdtemp(prefix="wscr")
    exe = work + "/webscreen"
    r = subprocess.run(["g++", "-std=c++11", "-funsigned-char", "-Wall", "-Wno-unused-function", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined",
                        "-o", exe, os.path.join(ROOT, "sdk/webscreen/webscreen.cpp")], capture_output=True, text=True)
    if not check("webscreen builds cleanly with g++", r.returncode == 0 and not r.stderr, r.stderr[:3000]):
        return
    with Server(exe, work) as s:
        ck = "Cookie: screen=%s\r\n" % s.code
        t = http(s.port, "GET / HTTP/1.1\r\nHost: x\r\n\r\n")
        check("without the code: the question for it", t.startswith("HTTP/1.1 401") and "<form" in t and "WebSocket" not in t, t[:300])
        t = http(s.port, "POST /?login HTTP/1.1\r\nContent-Length: 11\r\n\r\ncode=wrong1")
        check("a wrong code", t.startswith("HTTP/1.1 401"), t[:200])
        t = http(s.port, "POST /?login HTTP/1.1\r\nContent-Length: 11\r\n\r\ncode=" + s.code)
        check("the right one: a cookie", t.startswith("HTTP/1.1 303") and "Set-Cookie: screen=%s; Path=/; HttpOnly; SameSite=Strict" % s.code in t, t[:300])
        t = http(s.port, "GET / HTTP/1.1\r\n%s\r\n" % ck)
        check("the page", t.startswith("HTTP/1.1 200") and t.split("\r\n\r\n", 1)[1] == open(ROOT + "/sdk/webscreen/page.html", encoding="utf-8").read(), t[:300])
        check("another path", http(s.port, "GET /etc/passwd HTTP/1.1\r\n%s\r\n" % ck).startswith("HTTP/1.1 404"))
        check("the screen without the code", "401" in Page(s.port, "xxxxxx").head and "403" in Page(s.port, s.code, origin="evil.example").head)
        p = Page(s.port, s.code)
        check("the handshake", p.open, p.head)
        for k, ram in enumerate(screens()):
            mode, scroll, inks = k % 3, k * 80, bytes(0x40 + (i * 7 + k) % 32 for i in range(17))
            s.show(ram, k & 1, mode, scroll, inks)
            ok = p.take(5, lambda: p.ram == ram and p.state and p.state[1:] == bytes([mode, k & 1, k & 1, scroll & 255, scroll >> 8]) + inks)
            check("a screen as it is, and what it is", p.ram == ram and ok and p.state[1] == mode, lambda: (sum(a != b for a, b in zip(p.ram, ram)), p.state))
        p.take(.6)
        a = bytearray(s.now)
        a[1000] ^= 1
        a[9000:9100] = bytes(100)
        p.pieces = 0
        s.show(a)
        p.take(1, lambda: p.ram == a)
        check("a few bytes changed: a few pieces come", p.ram == a and p.pieces < 40, p.pieces)
        def sums(m):
            x = y = 0
            for i, v in enumerate(m):
                x = x + v & 255
                x = x >> 1 | (x & 1) << 7
                y = y + x * (i & 3 == 3) & 255
            return x, y
        rnd = random.Random(8)                          # (other bytes in a piece, with the same sums)
        old = sums(a[4992:5056])
        while True:
            b = bytes(rnd.randrange(256) for _ in range(8))
            if sums(a[4992:5000] + b + a[5008:5056]) == old and b != a[5000:5008]:
                break
        a[5000:5008] = b
        s.show(a)
        p.take(.3)
        was = p.ram == a
        p.take(30, lambda: p.ram == a)
        check("a change that the sums do not show comes too, later", p.ram == a and not was, was)
        open(s.log, "w").close()
        p.send(1, 47, 2, 0, 0, 128, 0, 0, 128, 0, 0, 0, 0)
        p.send(1, 255, 0, *[0] * 10)
        p.send(2, *"αB\r".encode())
        p.take(.5)
        l = open(s.log).read().split("\n")
        check("keys and characters arrive", l == ["key 47 2 247", "key 255 0 0", "type 206 0 0", "type 177 0 0", "type 66 0 0", "type 13 0 0", ""], l)
        open(s.log, "w").close()
        s.show(a, 1, 1)
        p.take(.5)
        at = lambda x, y, b=0: (3, x & 255, x >> 8, y, b)
        data = b""
        for x, y, b in [(10 + i, 20, 0) for i in range(20)] + [(300, 150, 1), (300, 150, 0), (5, 6, 0), (7, 8, 0)]:
            d = bytes(at(x, y, b))
            data += bytes([0x82, 0x80 | len(d), 0, 0, 0, 0]) + d
        p.s.sendall(data)
        p.take(.5)
        l = [tuple(map(int, x.split()[1:])) for x in open(s.log).read().split("\n") if x.startswith("mouse")]
        x = y = 0
        for dx, dy, b in l[1:]:
            x, y = x + dx, y + dy
        check("the mouse: into the corner first; of many places the last, but every click", l[0] == (-340, -220, 0) and (x, y) == (7, 8) and [b for _, _, b in l].count(1) == 1 and len(l) < 12
              and any(b == 1 and sum(q[0] for q in l[1:i + 1]) == 300 for i, (_, _, b) in enumerate(l)), l)
        d = bytes([0x82, 0x81, 1, 2, 3, 4, 2 ^ 1])
        p.s.sendall(d[:4])
        p.take(.2)
        p.s.sendall(d[4:] + bytes([0x82, 0x82, 0, 0, 0, 0, 2]))
        p.take(.2)
        p.s.sendall(b"x")
        p.take(.3)
        check("a message in pieces", open(s.log).read().endswith("type 120 0 0\n"), open(s.log).read()[-60:])
        q = Page(s.port, s.code)
        ended = p.take(5) is False
        q.take(5, lambda: q.ram == a)
        check("another window takes the screen over", q.open and q.ram == a and ended, (q.head, ended))
        q.pieces = 0
        q.send(4)
        q.take(5, lambda: q.pieces >= 256)
        check("all of it once more, when it is asked for", q.pieces >= 256, q.pieces)
        q.take(8, lambda: q.pings > 0)
        check("with nothing to say it asks whether anybody is there", q.pings > 0)
        q.send(2, 65, mask=False)
        check("a message that is none ends it", q.take(3) is False)
        q = Page(s.port, s.code)
        q.send(op=8)
        check("closed, and open again", q.take(3) is False and Page(s.port, s.code).open)
    shutil.rmtree(work)


def in_lincpc():
    import cc
    from mcp import disc_file
    work = tempfile.mkdtemp(prefix="wscr")
    q = dict(check=True, cwd=work, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    subprocess.run([sys.executable, ROOT + "/tools/lcc.py", ROOT + "/tests/webscreen/look.cpp", "-o", work + "/LOOK", "-I", B, "--pages", "24"], **q)
    shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), work + "/boot.dsk")
    subprocess.run(["iDSK", "d.dsk", "-n"], **q)
    subprocess.run(["iDSK", "d.dsk", "-i", "LOOK", "-t", "2"], **q)
    s = cc.login(work + "/boot.dsk")
    cc.swap(s, work + "/d.dsk")
    cc.until(s, "cp /media/fd0/look /tmp/look", "a")
    cc.until(s, "chmod 755 /tmp/look", "b")
    s.line("ls -l /bin /etc; ls -l /bin", 300)          # (so much that it has scrolled)
    s.line("/tmp/look /media/fd0/o.bin", 0)
    before = s.screen_ram()
    s.wait_for("has changed", 3000)
    s.frames(100)
    t = s.text()
    d, looks, p = disc_file(s.cpc, "O.BIN"), [], Page.__new__(Page)
    p.ram, p.pieces, at, n = bytearray(16384), 0, 0, 0
    while len(looks) < 2:
        k = d[at] | d[at + 1] << 8
        at += 4
        if k == 0xFFFF:
            looks.append((bytes(p.ram), p.pieces))
            p.pieces = 0
            continue
        if k:
            p.got(b"\1" + d[at:at + k])
        at += k
    after = s.screen_ram()
    check("LinCPC: all 256 pieces, and then what has changed", looks[0][1] == 256 and 0 < looks[1][1] < 60, [x[1] for x in looks])
    # (what the program itself writes at the end came after the second look)
    diff = {i & 2047 for i in range(16384) if looks[1][0][i] != after[i]}
    check("LinCPC: they make the screen's memory", len(diff) < 200 and looks[0][0] != after, len(diff))
    m = re.search(r"all of it: (\d+) bytes; ten looks: (\d+) jiffies", t)
    print("      a console full of text: %s bytes; a look at the screen %.2f s" % (m[1], int(m[2]) / 500))
    check("LinCPC: a look takes less than a fifth of a second", int(m[2]) < 100, t)
    shutil.rmtree(work)


RC = """mount /mnt
mount /usr
chmod 755 /usr/bin/cpk
sh /mnt/T.SH >/tmp/out
cp /tmp/out /mnt/OUT.TXT
"""
SCRIPT = """cpk -y -s /mnt/repo/0.9.0 install webscreen
ls -l /etc/webscreen.conf
grep webscreen /etc/svctab
webscreen -k
echo code testing > /etc/webscreen.conf
service webscreen start
"""


def in_1984(emu):
    from mcp import Tunnel
    from rig1984 import Rig
    with Rig(emu, "wscr", RC) as rig:
        shutil.copytree(os.path.join(ROOT, "dist", "repo", "0.9.0"), rig.path("repo/0.9.0"))
        rig.put("usr/bin/cpk", open(os.path.join(ROOT, "build", "cpk", "CPK"), "rb").read())
        rig.put("T.SH", SCRIPT)
        rig.boot(frames=100000)
        tun = Tunnel(rig.work, 8081)
        try:
            if not check("1984: installed with cpk", rig.wait("OUT", 600), lambda: os.listdir(rig.sd)):
                return
            out = rig.read("OUT")
            check("1984: a line for service, and a code that root alone can read", "webscreen:/usr/bin/webscreen -d" in out and "-rw-------" in out and re.search(r"^[a-z2-8]{6}$", out, re.M), out)
            t = time.time()
            page = http(tun.port, "GET / HTTP/1.1\r\nCookie: screen=testing\r\n\r\n")
            print("      the page: %.1f s" % (time.time() - t))
            check("1984: the page", page.endswith("</script>\n") and "200 OK" in page, page[:200])
            t = time.time()
            p = Page(tun.port, "testing")
            p.take(20, lambda: p.pieces >= 256)
            print("      the first screen: %.1f s" % (time.time() - t))
            check("1984: the screen comes", p.open and p.pieces >= 256 and p.state[1] == 2 and p.state[2] == 0, (p.head, p.pieces, p.state))
            p.take(1)
            font = letters(p)
            for c in "root\r":
                p.send(2, ord(c))
            p.take(3)
            for c in "lincpc\r":
                p.send(2, ord(c))
            p.take(4)
            took = []
            for c, k in (("e", 58), ("c", 62), ("h", 44), ("o", 34), (" ", 47), ("x", 63)):
                p.take(.5)
                was, t = bytes(p.ram), time.time()
                m = [0] * 10
                m[k >> 3] = 1 << (k & 7)
                p.send(1, k, 0, *m)
                p.send(1, 255, 0, *[0] * 10)
                p.take(5, lambda: bytes(p.ram) != was)
                took.append(time.time() - t)
            print("      from a key to its letter: %s s" % " ".join("%.2f" % x for x in took))
            check("1984: keys, and what they write comes back", max(took) < 1.5, took)
            before = bytes(p.ram)
            p.send(1, 18, 0, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0)
            p.send(1, 255, 0, *[0] * 10)
            p.take(3)
            open(os.path.join(rig.work, "ram.bin"), "wb").write(p.ram)
            rows = text(p, font)
            check("1984: the shell has read them", any(r.rstrip().endswith("echo x") for r in rows) and any(r.strip() == "x" for r in rows), rows)
        finally:
            tun.close()


def letters(p):                         # the console's letters are the CPC's own, from its ROM
    f = open(os.path.expanduser(os.environ.get("CPCEMU_SRC", "~/cpcemu")) + "/roms/cpc6128_os.bin", "rb").read()[0x3800:0x3C00]
    return {f[i * 8:i * 8 + 8]: chr(i) for i in range(32, 127)}


def text(p, font):
    scroll, out = p.state[4] | p.state[5] << 8, []
    for r in range(25):
        l = ""
        for c in range(80):
            g = bytes(p.ram[y << 11 | (r * 80 + c + scroll & 2047)] for y in range(8))
            l += font.get(g, font.get(bytes(255 - v for v in g), "?"))
        out.append(l)
    return out


if __name__ == "__main__":
    if not os.environ.get("BOARD_ONLY"):
        on_pc()
        if os.environ.get("CPCEMU_DIR"):
            in_lincpc()
    if os.environ.get("EMU1984"):
        in_1984(os.environ["EMU1984"])
    print("webscreen: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    sys.exit(bad != 0)
