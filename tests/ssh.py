#!/usr/bin/env python3
"""The bridge's ssh (bridge/LinCPC.Bridge/Shell, plan item 255), on this PC: what programs of a Linux write has to look on a
terminal of LinCPC, which knows few sequences (sdk/desk/term.cpp), as it does in tmux. And OpenSSH's ssh itself, against
our own sshd built for this PC: its questions, a password, a shell.

    python3 tests/ssh.py        (make test-ssh; it needs the .NET 10 SDK, tmux, ssh, vim, nano and less)
"""
import os, pty, random, select, shutil, socket, subprocess, sys, threading, time, unicodedata

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import reader
from reader import check
from webrig import ROOT, Bridge, empty

CODE = "TEST-CODE-2345"
W, H = 80, 24
WORK = os.path.join(ROOT, "build", "ssh-test")

# In the place of ssh: its first host says what it does
STANDIN = r'''#!/usr/bin/env python3
import os, pty, subprocess, sys, time
a = sys.argv[1:]
open(os.environ["STAND"] + "/args", "a").write(repr(a) + "\n")
host, cmd = a[a.index("--") + 1], a[a.index("--") + 2:]
out = sys.stdout.buffer
if host == "play":
    import tty
    out.write(open(os.environ["STAND"] + "/stream", "rb").read())
    out.flush()
    while sys.stdin.buffer.read1(100):
        pass
elif host == "flood":
    for i in range(200000):
        out.write(b"line %d of very many, more than anybody reads\r\n" % i)
    out.flush()
elif host == "ask":
    for kind, text in (("", "The authenticity of host 'x' can't be established.\nAre you sure you want to continue connecting (yes/no/[fingerprint])? "), ("", "me@x's password: ")):
        r = subprocess.run([os.environ["SSH_ASKPASS"], text], stdout=subprocess.PIPE, env=dict(os.environ, SSH_ASKPASS_PROMPT=kind))
        out.write(("[%d %r]\r\n" % (r.returncode, r.stdout.decode())).encode())
        out.flush()
        if r.returncode:
            sys.exit(255)
elif host == "echo":
    while True:
        b = sys.stdin.buffer.read1(100)
        if not b or b == b"q":
            break
        out.write(b.hex().encode() + b" ")
        out.flush()
elif host == "me@shell":
    pty.spawn(["sh", "-c", cmd[0]])
'''


class Cpc:
    """a terminal of LinCPC, as sdk/desk/term.cpp is one, at the end of the bridge's line"""
    def __init__(self, bridge, to, more="", code=CODE, ack=True):
        self.s = socket.create_connection(("127.0.0.1", bridge.port))
        self.s.sendall(("GET /api/ssh?to=%s&w=%d&h=%d%s HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: Upgrade\r\nUpgrade: lincpc-terminal\r\nKey: %s\r\n\r\n" % (to, W, H, more, code)).encode())
        head = b""
        while not head.endswith(b"\r\n\r\n"):
            c = self.s.recv(1)
            if not c:
                break
            head += c
        self.head = head.decode()
        self.ok = " 101 " in self.head
        self.scr, self.x, self.y, self.inv, self.esc, self.p, self.show = [[" "] * W for _ in range(H)], 0, 0, False, 0, [0, 0], True
        self.rev = [[False] * W for _ in range(H)]
        self.bytes = self.pieces = 0
        self.buf, self.over, self.ack, self.held, self.wrong = b"", False, ack, 0, []
        self.dec = __import__("codecs").getincrementaldecoder("utf-8")("replace")

    def key(self, b):
        self.s.sendall(b.encode() if isinstance(b, str) else b)

    def put(self, c):
        o = ord(c)
        if self.esc == 1:
            self.esc, self.p, self.priv = 2 if c == "[" else 0, [0, 0], False
            if c != "[":
                self.wrong.append("ESC " + c)
            return
        if self.esc >= 2:
            if c == "?":
                self.priv = True
            elif c == ";":
                self.esc = 3
            elif c.isdigit():
                self.p[self.esc - 2] = self.p[self.esc - 2] * 10 + int(c)
            else:
                self.esc = 0
                if c == "H":
                    self.y, self.x = max(self.p[0] - 1, 0), max(self.p[1] - 1, 0)
                elif c == "J" and self.p[0] == 2:
                    self.scr, self.rev, self.x, self.y = [[" "] * W for _ in range(H)], [[False] * W for _ in range(H)], 0, 0
                elif c == "K" and self.p[0] == 0:
                    self.scr[self.y][self.x:] = [" "] * (W - self.x)
                    self.rev[self.y][self.x:] = [False] * (W - self.x)
                elif c == "m" and self.p[0] in (0, 7):
                    self.inv = self.p[0] == 7
                elif c in "hl" and self.priv and self.p[0] == 25:
                    self.show = c == "h"
                else:
                    self.wrong.append("CSI %s %s" % (self.p, c))
            return
        if o == 27:
            self.esc = 1
        elif o == 13:
            self.x = 0
        elif o == 10:
            self.x = 0
            self.down()
        elif o >= 32 and (o < 127 or 0x386 <= o <= 0x3CE):
            self.scr[self.y][self.x], self.rev[self.y][self.x] = c, self.inv
            self.x += 1
            if self.x == W:
                self.x = 0
                self.down()
        else:
            self.wrong.append("letter %#x" % o)

    def down(self):
        if self.y < H - 1:
            self.y += 1
        else:
            self.scr = self.scr[1:] + [[" "] * W]
            self.rev = self.rev[1:] + [[False] * W]

    def run(self, secs=3, until=None, quiet=.5):
        """what comes, until the text is there, or nothing came for a while"""
        end, last = time.time() + secs, time.time()
        while time.time() < end and not self.over:
            if until and until in self.text() or not until and time.time() - last > quiet:
                return True
            if not select.select([self.s], [], [], .05)[0]:
                continue
            d = self.s.recv(4096)
            if not d:
                self.over = True
                break
            last = time.time()
            self.buf += d
            while len(self.buf) >= 2:
                n = self.buf[0] | self.buf[1] << 8
                if n == 0:
                    self.over = True
                    break
                if len(self.buf) < 2 + n:
                    break
                for c in self.dec.decode(self.buf[2:2 + n]):
                    self.put(c)
                self.buf = self.buf[2 + n:]
                self.bytes += n
                self.pieces += 1
                if self.ack:
                    self.s.sendall(b"\0")
                else:
                    self.held += 1
        return until is None or until in self.text()

    def text(self):
        return "\n".join("".join(r).rstrip() for r in self.scr).rstrip("\n")

    def close(self):
        self.s.close()


def tmux(stream):
    """the same bytes on a terminal of tmux: its screen as text, and the cells that are inverse"""
    sock = os.path.join(WORK, "tm")
    t = lambda *a: subprocess.run(["tmux", "-S", sock, "-f", "/dev/null", *a], capture_output=True, text=True, env=dict(os.environ, TERM="xterm", LC_ALL="C.UTF-8")).stdout
    f = os.path.join(WORK, "feed")
    open(f, "wb").write(stream)
    done = f + ".done"
    if os.path.exists(done):
        os.unlink(done)
    t("new-session", "-d", "-x", str(W), "-y", str(H), "stty raw -echo; cat '%s'; touch '%s'; sleep 60" % (f, done))
    t("set", "-g", "status", "off")
    for _ in range(100):
        if os.path.exists(done):
            break
        time.sleep(.05)
    time.sleep(.3)
    out = t("capture-pane", "-p")
    cur = t("display-message", "-p", "#{cursor_x} #{cursor_y}").split()
    t("kill-server")
    return "\n".join(l.rstrip() for l in out.rstrip("\n").split("\n")).rstrip("\n"), (int(cur[0]), int(cur[1]))


LINES = {**{c: "-" for c in "─━═╌╴╶"}, **{c: "|" for c in "│┃║"}, **{c: "+" for c in "┌┐└┘├┤┬┴┼╭╮╰╯"}, "·": "*", "•": "*", "…": ".", "█": "#", "▒": ":", "◆": "*", "↵": "?", "’": "'", "‘": "'", "“": '"', "”": '"'}


def like(s):
    """tmux's letters as LinCPC has them"""
    return "".join(LINES.get(c, c) if ord(c) > 126 and not 0x386 <= ord(c) <= 0x3CE else c for c in s)


def record(cmd, keys, secs=.5):
    """what a program writes on an xterm of 80 x 24 when these keys are typed"""
    pid, fd = pty.fork()
    if pid == 0:
        os.environ.update(TERM="xterm", LC_ALL="C.UTF-8", HOME=WORK, LESSHISTFILE="-")
        os.execvp("sh", ["sh", "-c", "stty rows %d cols %d; exec %s" % (H, W, cmd)])
    out = b""

    def take(t):
        nonlocal out
        end = time.time() + t
        while time.time() < end:
            if select.select([fd], [], [], .05)[0]:
                try:
                    out += os.read(fd, 65536)
                except OSError:
                    return
    take(1)
    for k in keys:
        os.write(fd, k.encode() if isinstance(k, str) else k)
        take(secs)
    import signal
    os.kill(pid, signal.SIGKILL)
    os.waitpid(pid, 0)
    os.close(fd)
    return out


def noise(r, n):
    """sequences at random, as programs write them: behind a place, since where the cursor is after the last column, and after
    lines were put in, is another thing with every terminal"""
    o = []
    go = lambda: o.append("\x1b[%d;%dH" % (r.randrange(1, H + 1), r.randrange(1, W + 1)))
    part = (1, H)                       # the lines that scroll
    words = "the quick brown fox jumps over a lazy dog and then some".split()
    for _ in range(n):
        k = r.randrange(40)
        if k < 14:
            o.append(" ".join(r.choice(words) for _ in range(r.randrange(1, 9))))
        elif k < 18:
            o.append("\r\n")
        elif k < 22:
            o.append("\x1b[%d;%dH" % (r.randrange(1, H + 2), r.randrange(1, W + 2)))
        elif k < 33:
            go()
        if k == 22:
            o.append("\x1b[%d%s" % (r.randrange(0, 5), r.choice("ABCDG")))
        elif k == 23:
            o.append("\x1b[%sK" % r.choice(["", "0", "1", "2"]))
        elif k == 24:
            o.append("\x1b[%sJ" % r.choice(["", "0", "1"]))
        elif k == 25:
            a, b = sorted(r.sample(range(1, H + 1), 2))
            o.append("\x1b[%d;%dr" % (a, b))
            part = (a, b)
        elif k == 26:
            o.append("\x1b[r")
            part = (1, H)
        elif k == 27:
            o.append("\x1b[%dH" % r.randrange(part[0], part[1] + 1))      # (outside of them tmux does it, others do not)
            o.append("\x1b[%d%s\r" % (r.randrange(1, 6), r.choice("LM")))
        elif k == 28:
            o.append("\x1b[%d%s" % (r.randrange(1, 9), r.choice("P@X")))
        elif k == 29:
            o.append("\x1b[%d%s" % (r.randrange(1, 5), r.choice("ST")))
        elif k == 30:
            o.append("\x1bM")
        elif k == 31:
            o.append("\x1bD")
        elif k == 32:
            o.append("\x1b7" if r.random() < .5 else "\x1b8")
        elif k == 34:
            go()
            o.append("\b\b")
        elif k == 35:
            o.append("\x1b[%sm" % r.choice(["7", "0", "27", "1;31", "38;5;200", ""]))
        elif k == 36:
            o.append("Γειά σου")
        elif k == 37:
            o.append("\x1b[%dd" % r.randrange(1, H + 1))
        elif k == 38:
            o.append("\rx\x1b[%db" % r.randrange(1, 30))
        elif k == 39 and r.random() < .1:
            o.append(r.choice(["\x1b[?1049h", "\x1b[?1049l"]))
    return "".join(o).encode()


def main():
    empty(WORK)
    bin_ = os.path.join(WORK, "bin")
    os.makedirs(bin_)
    open(os.path.join(bin_, "ssh"), "w").write(STANDIN)
    os.chmod(os.path.join(bin_, "ssh"), 0o755)
    dn = os.path.dirname(os.path.realpath(shutil.which("dotnet") or os.path.expanduser("~/.dotnet/dotnet")))
    env = dict(PATH=bin_ + ":" + os.environ["PATH"], STAND=WORK, DOTNET_ROOT=dn)
    with Bridge(os.path.join(WORK, "bridge"), "--ssh", "play,flood,ask,echo,me@shell", "--code", CODE, env=env) as b:
        check("the bridge says that it has ssh", "ssh" in b.ask("/api/bridge")[1].decode().split("\n"))
        for what, c in (("without the code", Cpc(b, "play", code="WRONG-CODE")), ("a machine it was not told of", Cpc(b, "other")), ("options in the place of a name", Cpc(b, "-oProxyCommand=x")),
                        ("a name with a blank", Cpc(b, "play%20x")), ("one with another user", Cpc(b, "root@shell"))):
            check("refused: " + what, not c.ok and (" 401 " in c.head or " 403 " in c.head), c.head)
        check("   and ssh was not started", not os.path.exists(os.path.join(WORK, "args")))

        def same(what, stream, cursor=True):
            open(os.path.join(WORK, "stream"), "wb").write(stream)
            want, at = tmux(stream)
            c = Cpc(b, "play")
            c.run(6)
            got, want = c.text(), like(want)
            # the last cell of all is never written: it would move the screen
            rows = [r.ljust(W) for r in want.split("\n")]
            if len(rows) == H:
                rows[-1] = rows[-1][:-1]
            want = "\n".join(r.rstrip() for r in rows).rstrip("\n")
            ok = got == want and not c.wrong and (not cursor or not c.show or (c.x, c.y) == at)
            if what or not ok:
                check("as in tmux: " + (what or "something at random"), ok, lambda: "wrong: %s cursor %s %s\n%s\n---- and tmux\n%s" % (c.wrong, (c.x, c.y), at, got, want))
            c.close()
            return ok, c
        # (what stood on the screen before, "The PC calls ...", is cleared by a program that takes the screen)
        clear = b"\x1b[H\x1b[2J"
        text = "".join("Line %d of a file, with a word or two in it. %s\n" % (i, "x" * (i % 60)) for i in range(300))
        open(os.path.join(WORK, "file.txt"), "w").write(text)
        open(os.path.join(WORK, "file.c"), "w").write("#include <stdio.h>\n\nint main()\n{\n\tprintf(\"hello\\n\");\n\treturn 0;\n}\n" * 12)
        f, g = os.path.join(WORK, "file.txt"), os.path.join(WORK, "file.c")
        same("less, pages down and a search", clear + record("less " + f, [" ", " ", "b", "/Line 20\n", "n", "G", "\x1b[A", "\x1b[A"]))
        same("vim: moved, typed, lines deleted and put back, split", clear + record("vim -u NONE -N " + g, ["\x04", "5dd", "ihello\x1b", "P", "u", "\x15", ":set number\r", ":split\r", "jjjx", "\x17j", "G"]))
        same("vim with its colours", clear + record("vim -u NONE -N -c 'syntax on' -c 'set hlsearch ruler showcmd' " + g, ["/return\r", "n", "Vjj", "\x1b"]))
        same("nano: typed, a line cut, its help", clear + record("nano -x " + f, ["hello ", "\x0b", "\x16", "\x1b[B" * 5, "\x07"]))
        same("top", clear + record("top -d 1", ["", ""]), False)
        same("letters: lines, Greek, others", clear + "┌──┐ Καλημέρα\r\n│ab│ “quoted” café – naïve…\r\n└──┘\r\n".replace("é", "e").replace("ï", "i").replace("–", "-").replace("…", ".").encode())
        r = random.Random(255)
        bad = sum(not same("", clear + noise(r, r.randrange(20, 300)))[0] for _ in range(60))
        check("as in tmux: sixty screens of sequences at random", bad == 0, bad)
        open(os.path.join(WORK, "stream"), "wb").write(clear + "\x1b(0lqk\x1b(Bq\x1b)0\x0ex\x0fx\r\n你好|\r\n\U0001F600|\r\ne\u0301|\r\n⠋⠙ ▶ ✓".encode())
        c = Cpc(b, "play")
        c.run(4)
        check("lines by another alphabet, letters that are two wide, marks that are none", c.text() == "+-+q|x\n? ? |\n* |\ne|\n.. > ?", c.text())
        c.close()
        # ---- little is sent
        c = Cpc(b, "flood")
        t = time.time()
        c.run(60, "line 199999 of")
        check("nine megabytes of lines: the end is there soon, and little came of it", "line 199999 of" in c.text() and c.bytes < 120000, (c.bytes, c.pieces, time.time() - t))
        c.run(5, "is closed")
        c.run(3)
        check("the end is told", c.over and "The connection is closed." in c.text(), c.text()[-300:])
        c = Cpc(b, "flood", ack=False)
        c.run(3, quiet=2)
        check("no second piece before the first was taken", c.pieces == 1, c.pieces)
        c.close()
        # ---- keys
        c = Cpc(b, "echo")
        c.run(2)
        c.key("ab\x1b[A\x7f\x03")
        c.run(3, "03")
        check("keys go as they are typed", c.text().split("...")[-1].split() == ["61621b5b417f03"] or "".join(c.text().split("...")[-1].split()) == "61621b5b417f03", c.text())
        c.key("\x1b")
        time.sleep(.1)
        c.key("[")
        time.sleep(.1)
        c.key("B")
        c.run(2, "1b5b42")
        check("a cursor key that comes a byte at a time goes in one piece", "1b5b42" in c.text(), c.text())
        c.key("\x1b")
        c.run(2, " 1b ")
        check("ESC alone goes too, a little later", c.text().split()[-1] == "1b", c.text())
        c.key("Ω")
        c.run(2, "cea9")
        check("Greek letters", "cea9" in c.text())
        c.key("q")
        c.run(5, "is closed")
        check("and the end", "is closed" in c.text())
        # ---- ssh's questions, by way of SSH_ASKPASS
        c = Cpc(b, "ask")
        c.run(15, "fingerprint])?")
        check("a question of two lines", "can't be established.\nAre you sure" in c.text(), c.text())
        c.key("yyes\x7f\x7f\x7f\x7fyes\r")
        c.run(15, "password:")
        check("its answer is seen, and can be mended", "fingerprint])? yes" in c.text() and "[0 'yes\\n']" in c.text(), c.text())
        c.key("s\u00edcret\u03b1!\r")
        c.run(15, "]\n")
        c.run(1)
        check("a password is not seen, and arrives", "password:\n" in c.text() and "[0 's\u00edcret\u03b1!\\n']".replace("\u00ed", "i") in c.text(), c.text())
        c.close()
        c = Cpc(b, "ask")
        c.run(15, "fingerprint])?")
        c.key("\x03")
        c.run(10, "closed")
        check("CTRL+C: no answer, the end", "[1 '']" in c.text() and "is closed" in c.text(), c.text())
        # ---- a shell
        c = Cpc(b, "me@shell")
        c.run(10)
        c.key("stty size; echo $TERM\r")
        c.run(5, "xterm\n")
        check("the shell knows how large the screen is", "%d %d" % (H, W) in c.text() and "xterm" in c.text(), c.text())
        c.key("exit\r")
        c.run(5, "is closed")
        check("exit ends it", "is closed" in c.text(), c.text())
        a = eval(open(os.path.join(WORK, "args")).read().split("\n")[-2])
        check("how ssh is started", a[:3] == ["-tt", "-e", "none"] and a[-3:-1] == ["--", "me@shell"], a)
        c = Cpc(b, "echo")
        c.run(2)
        n = lambda: subprocess.run(["pgrep", "-c", "-f", bin_ + "/ssh.*echo"], capture_output=True, text=True).stdout.strip()
        before = n()
        c.close()
        time.sleep(2)
        check("the Amstrad is switched off: ssh ends", before != "0" and n() == "0", (before, n()))
        log = b.said()
        check("nothing went wrong in the bridge", "fail:" not in log and "Exception" not in log, log[-1500:])
    real()
    print("ssh: " + ("all ok" if not reader.bad else "%d FAILED" % reader.bad))
    return 1 if reader.bad else 0


def real():
    """ssh itself, and our sshd on this PC"""
    d = os.path.join(WORK, "sshd")
    os.makedirs(os.path.join(d, "keys"))
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    import mkpasswd
    open(os.path.join(d, "shadow"), "w").write("cpc:%s:\n" % mkpasswd.shadow_field("a secret"))
    open(os.path.join(d, "passwd"), "w").write("cpc:x:1000:1000:CPC:/tmp:/bin/sh\n")
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        port = s.getsockname()[1]
    server = lambda: subprocess.Popen([os.path.join(ROOT, "build", "sshd-pc"), "-p", str(port), "-1", "-K", os.path.join(d, "keys"), "-S", os.path.join(d, "shadow"), "-W", os.path.join(d, "passwd")],
                                      stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    conf = os.path.join(d, "config")
    open(conf, "w").write("UserKnownHostsFile %s\nGlobalKnownHostsFile /dev/null\nIdentityFile /dev/null\nPubkeyAuthentication no\n" % os.path.join(d, "known"))
    dn = os.path.dirname(os.path.realpath(shutil.which("dotnet") or os.path.expanduser("~/.dotnet/dotnet")))
    to = "cpc@127.0.0.1:%d" % port
    with Bridge(os.path.join(WORK, "bridge"), "--ssh", "any", "--ssh-config", conf, "--code", CODE, env=dict(DOTNET_ROOT=dn)) as b:
        p = server()
        time.sleep(.5)
        c = Cpc(b, to, "&plain=1")
        c.run(30, "fingerprint])?")
        check("OpenSSH asks whether that is the machine", "ED25519 key fingerprint is" in c.text() and "fingerprint])?" in c.text(), c.text())
        c.key("yes\r")
        c.run(30, "password:")
        check("and for the password", "cpc@127.0.0.1's password:" in c.text(), c.text())
        c.key("wrong\r")
        c.run(30, "try again")
        c.run(10, quiet=2)
        check("a wrong one: once more", "Permission denied, please try again." in c.text() and c.text().count("password:") == 2, c.text())
        c.key("a secret\r")
        c.run(30, "$")
        c.key("echo hel''lo-$((6*7))\r")
        check("the right one: a shell", c.run(10, "hello-42"), c.text())
        c.key("exit\r")
        check("exit: the end", c.run(15, "is closed"), c.text())
        c.run(3)
        p.wait(10)
        check("the machine is known now", "ssh-ed25519" in open(os.path.join(d, "known")).read())
        p = server()
        time.sleep(.5)
        c = Cpc(b, to, "&plain=1")
        c.run(30, "password:")
        check("the next time it is not asked about", "fingerprint" not in c.text() and "password:" in c.text(), c.text())
        c.close()
        time.sleep(1)
        p.kill()
        p.wait()
        c = Cpc(b, "cpc@127.0.0.1:1")
        c.run(20, "is closed")
        check("nobody there: ssh says so", "onnection refused" in c.text(), c.text())
        log = b.said()
        check("nothing went wrong in the bridge", "fail:" not in log and "Exception" not in log, log[-1500:])


if __name__ == "__main__":
    sys.exit(main())
