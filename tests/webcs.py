#!/usr/bin/env python3
"""C#'s HttpClient over a real network (plan item 221): tests/webcs/web.cs, by .NET on this PC and by LinCPC in 1984
with its M4 Board, against the same server, which speaks HTTP/1.1 (kept connections, chunks): the same lines.

    python3 tests/webcs.py /path/to/1984      (the 1985 fork's Windows build; EMU1984=...)
"""
import os, re, socket, subprocess, sys, threading, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rig1984 import ROOT, Rig, address, check, done, emulator


class Server:
    def __init__(self):
        self.s = socket.socket()
        self.s.bind(("0.0.0.0", 0))
        self.s.listen(8)
        self.port = self.s.getsockname()[1]
        self.lines = 0
        threading.Thread(target=self.loop, daemon=True).start()

    def loop(self):
        while True:
            c, _ = self.s.accept()
            c.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            self.lines += 1
            threading.Thread(target=self.serve, args=(c, self.lines), daemon=True).start()

    def serve(self, c, line):
        buf, asked = b"", 0
        body = lambda n: bytes((i * 7 + i // 256) & 255 for i in range(n))
        try:
            while True:
                while b"\r\n\r\n" not in buf:
                    more = c.recv(4096)
                    if not more:
                        return
                    buf += more
                head, buf = buf.split(b"\r\n\r\n", 1)
                m = re.search(rb"(?i)content-length: (\d+)", head)
                n = int(m.group(1)) if m else 0
                while len(buf) < n:
                    buf += c.recv(4096)
                sent, buf = buf[:n], buf[n:]
                asked += 1
                page, _, arg = head.split()[1].decode()[1:].partition("?")
                h = "X-Line: %d/%d\r\n" % (line, asked)
                shut = re.search(rb"(?i)connection: close", head) is not None
                if shut:
                    h += "Connection: close\r\n"
                say = lambda first, more, data: c.sendall(("HTTP/1.1 %s\r\n%s%s\r\n" % (first, h, more)).encode() + data)
                length = lambda d: "Content-Length: %d\r\n" % len(d)
                if page == "len":
                    say("200 OK", length(body(int(arg))), body(int(arg)))
                elif page == "chunks":
                    say("200 OK", "Transfer-Encoding: chunked\r\n", b"")
                    for k, part in enumerate(arg.split(",")):
                        d = body(int(part))
                        c.sendall(b"%X%s\r\n%s\r\n" % (len(d), b";x=1" if k % 2 else b"", d))
                    c.sendall(b"0\r\nX-After: yes\r\n\r\n" if "," in arg else b"0\r\n\r\n")
                elif page == "nothing":
                    say("204 No Content", "", b"")
                elif page == "moved":
                    say("302 Found", "Location: /len?77\r\nContent-Length: 14\r\n", b"look elsewhere")
                elif page == "continue":
                    c.sendall(b"HTTP/1.1 100 Continue\r\n\r\n")
                    say("200 OK", "Content-Length: 2\r\n", b"on")
                elif page == "text":
                    say("200 OK", "Content-Type: text/plain; charset=utf-8\r\nContent-Length: 9\r\n", "caf\u00e9 10%".encode())
                elif page == "echo":
                    say("200 OK", "Content-Type: text/plain; charset=utf-8\r\n" + length(sent), sent)
                elif page == "close":
                    say("200 OK", "Connection: close\r\n", b"until I close")
                    return
                elif page == "quiet":
                    say("200 OK", "Content-Length: 3\r\n", b"bye")
                    return
                elif page == "old":
                    c.sendall(("HTTP/1.0 200 OK\r\n%s\r\n" % h).encode() + b"an old server")
                    return
                elif page == "broken":
                    say("200 OK", "Transfer-Encoding: chunked\r\n", b"A\r\nhalf")
                    return
                if shut:
                    return
        except OSError:
            pass
        finally:
            c.close()


def main():
    emu = emulator("webcs")
    src = os.path.join(ROOT, "tests", "webcs", "web.cs")
    net = os.path.expanduser("~/.dotnet/dotnet")
    a = Server()
    r = subprocess.run([net, "run", src, "http://127.0.0.1:%d/" % a.port], capture_output=True, text=True, timeout=300)
    want = [l for l in r.stdout.splitlines() if not re.search(r"warning|\.cs\(", l)]
    if not check("the program runs under .NET", r.returncode == 0 and len(want) > 20, r.stdout + r.stderr):
        return done("webcs")
    with Rig(emu, "web", "mount /mnt\nsh /mnt/T.SH\n") as rig:
        prog = os.path.join(rig.work, "WEB")
        r = subprocess.run([sys.executable, os.path.join(ROOT, "tools", "lcs.py"), src, "-o", prog, "--pages", "64"],
                           capture_output=True, text=True)
        if not check("it builds for LinCPC", r.returncode == 0, r.stdout + r.stderr):
            return done("webcs")
        print("  " + r.stdout.strip().splitlines()[-1])
        files = [f for f in os.listdir(rig.work) if f in ("WEB", "WEB.1")]
        for f in files:
            rig.put(f, open(os.path.join(rig.work, f), "rb").read())
        b = Server()
        rig.put("T.SH", "".join("cp /mnt/%s /tmp/%s\nchmod 755 /tmp/%s\n" % (f, f.lower(), f.lower()) for f in files)
                + "/tmp/web http://%s:%d/ > /tmp/out\necho $? > /mnt/RC.TXT\ncp /tmp/out /mnt/OUT.TXT\n" % (address(), b.port))
        rig.boot()
        t = time.time()
        check("it ends", rig.wait("OUT", 600), os.listdir(rig.sd))
        got = open(rig.path("OUT.TXT"), "rb").read().rstrip(b"\x1a").decode("latin1").splitlines() if os.path.exists(rig.path("OUT.TXT")) else []
        print("  %.0f s; %d connections, %d with .NET" % (time.time() - t, b.lines, a.lines))
        for i in range(max(len(want), len(got))):
            w, g = (x[i] if i < len(x) else None for x in (want, got))
            check(w or "(nothing more)", w == g, "LinCPC: %s" % g)
    return done("webcs")


if __name__ == "__main__":
    sys.exit(main())
