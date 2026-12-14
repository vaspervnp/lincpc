#!/usr/bin/env python3
"""Test curl (sdk/examples/curl.cpp, plan item 70).

    python3 tests/curl.py                       the command line, in the headless emulator
    python3 tests/curl.py /path/to/1984         and the transfers, in 1984 with its M4 Board
                                                (or EMU1984=...; the folder with 1984.exe and roms/)

In the headless emulator linpk installs curl from the apps disc (dist/lincpc-apps.dsk). There is no
M4 Board there: what curl does without a network is checked there,
on the screen, where its messages are (LinCPC's shell has no 2>): no address, an option it does not
know or without its argument, --help, -V, https:// (curl's "(1) Protocol "https" not supported"),
and an http:// address with no network.

In 1984 the M4 Board's sockets are the PC's: a small HTTP server of this test runs on the PC, and
the boot disc's /etc/rc runs a script from the SD card, as root, whose curl commands write their
answers and exit codes to the card. The server keeps what it was sent, so the requests are checked
too: the method, the path and query, the headers (User-Agent, Accept, Referer, Authorization, -H
ones, removed and empty ones), the body of -d, --data-urlencode, -d @file and -T. And the answers:
a body by its length, in chunks, to the end of the connection; -o, -O, two addresses, an -o each;
-i, -I, -D; redirects with -L (absolute, relative, a POST that becomes a GET, too many: 47) and
without; -f and --fail-with-body (22); -w; -m with a server too slow (28); a port that refuses (7),
a host that is not there (6); -0.
"""
import os, shutil, socket, subprocess, sys, tempfile, threading, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
bad = 0
seen = []                               # what the server was sent: (method, path, headers, body)


def check(what, ok, show=None):
    global bad
    print("%s %s" % ("ok:  " if ok else "FAIL:", what))
    if not ok:
        bad += 1
        if show is not None:
            print(show)
    return ok


# ---- part 1: no network ----
def headless():
    import cpctest
    import cc as cctest
    apps = os.path.join(ROOT, "dist", "lincpc-apps.dsk")
    if not os.path.exists(apps):
        sys.exit("FAIL: no dist/lincpc-apps.dsk: run make apps first")
    s = cctest.login(os.path.join(ROOT, "dist", "lincpc.dsk"))
    ok = cctest.linpk(s, "curl", disc=apps)
    check("linpk installs curl from the apps disc", ok, "\n".join(s.screen()))

    def run(cmd):
        s.line("clear; %s; echo rc=$?" % cmd, settle=0)
        for _ in range(100):
            s.frames(30)
            r = s.screen()
            if any(l.startswith("rc=") for l in r):
                return "\n".join(r)
        return "\n".join(s.screen())
    out = run("curl")
    check("no address: curl's words, 2", "curl: no URL specified" in out and "curl: try 'curl --help'" in out
          and "rc=2" in out, out)
    out = run("curl -x http://a/")
    check("an option it does not know: 2", "curl: option -x: is unknown" in out and "rc=2" in out, out)
    out = run("curl --nosuch http://a/")
    check("a long one too", "curl: option --nosuch: is unknown" in out and "rc=2" in out, out)
    out = run("curl http://a/ -o")
    check("-o without its file", "curl: option -o: requires parameter" in out and "rc=2" in out, out)
    out = run("curl --help | head -n 3")
    check("--help", "Usage: curl [options...] <url>" in out and " -d, --data <data>" in out, out)
    out = run("curl -V")
    check("-V", "curl 8.5.0 (z80-amstrad-lincpc)" in out and "Protocols: http" in out and "rc=0" in out, out)
    out = run("curl https://example.com/")
    check("https://: curl's (1)", 'curl: (1) Protocol "https" not supported' in out and "rc=1" in out, out)
    out = run("curl -s https://example.com/")
    check("-s: not a word of it", "curl:" not in out and "rc=1" in out, out)
    out = run("curl -sS ftp://example.com/x")
    check("-sS: the error all the same", 'curl: (1) Protocol "ftp" not supported' in out and "rc=1" in out, out)
    out = run("curl http://example.com/")
    check("no M4 Board: (7), no network", "curl: (7)" in out and "no network" in out and "rc=7" in out, out)
    out = run("curl -s http://example.com/")
    check("and quietly with -s", "curl:" not in out and "rc=7" in out, out)


# ---- part 2: in 1984, against a server here ----
class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *a):
        pass

    def body_in(self):
        n = int(self.headers.get("Content-Length") or 0)
        return self.rfile.read(n) if n else b""

    def answer(self, code, body, ctype="text/plain", extra=()):
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        for k, v in extra:
            self.send_header(k, v)
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(body)

    def handle_any(self):
        body = self.body_in()
        seen.append((self.command, self.path, dict((k.lower(), v) for k, v in self.headers.items()),
                     body, self.request_version))
        p = self.path
        if p == "/hello":
            return self.answer(200, b"hello from the PC\n")
        if p == "/chunked":
            self.send_response(200)
            self.send_header("Transfer-Encoding", "chunked")
            self.end_headers()
            for piece in (b"one ", b"two ", b"three\n"):
                self.wfile.write(b"%x\r\n%s\r\n" % (len(piece), piece))
            self.wfile.write(b"0\r\n\r\n")
            return
        if p == "/close":                       # no length: the body ends with the connection
            self.wfile.write(b"HTTP/1.0 200 OK\r\nContent-Type: text/plain\r\n\r\n" + b"x" * 700 + b"\n")
            self.close_connection = True
            return
        if p == "/redir":
            return self.answer(302, b"moved\n", extra=[("Location", "/hello")])
        if p == "/abs":
            return self.answer(301, b"", extra=[("Location", "http://%s/hello" % self.headers["Host"])])
        if p == "/rel/a":
            return self.answer(302, b"", extra=[("Location", "b?x=1")])
        if p == "/rel/b?x=1":
            return self.answer(200, b"relative\n")
        if p == "/loop":
            return self.answer(302, b"", extra=[("Location", "/loop")])
        if p == "/post303":
            return self.answer(303, b"", extra=[("Location", "/echo")])
        if p.startswith("/status/"):
            return self.answer(int(p[8:]), b"nope\n")
        if p.startswith("/echo") or p.startswith("/up/") or p == "/headers":
            text = "%s %s %s|%s|%s" % (self.command, p, self.headers.get("Content-Type", "-"), body.decode(),
                                       len(body))
            return self.answer(201 if self.command == "PUT" else 200, (text + "\n").encode())
        if p.startswith("/files/"):
            return self.answer(200, b"the file " + p[7:].encode() + b"\n")
        if p == "/slow":
            time.sleep(4)
            return self.answer(200, b"late\n")
        return self.answer(404, b"no such page\n")

    do_GET = do_POST = do_PUT = do_DELETE = do_HEAD = handle_any


def script(at):
    """The commands curl is put through, and what each leaves on the card."""
    u = "http://" + at
    lines = """cd /mnt
chmod 755 /mnt/curl
U=%(u)s
curl -s $U/hello > c1.txt
echo c1=$?
curl -s -o c2.txt $U/chunked
echo c2=$?
curl -s $U/close > c3.txt
echo c3=$?
curl -sL $U/redir > c4.txt
echo c4=$?
curl -s $U/redir > c5.txt
echo c5=$?
curl -sL -w '%%{http_code} %%{num_redirects} %%{size_download}\\n' -o c6.txt $U/rel/a > w6.txt
echo c6=$?
curl -sL --max-redirs 3 $U/loop > c7.txt
echo c7=$?
curl -s -f $U/status/404 > c8.txt
echo c8=$?
curl -s $U/status/404 > c9.txt
echo c9=$?
curl -s -d 'name=cpc&x=1' $U/echo > c10.txt
echo c10=$?
curl -s --data-urlencode 'q=a b&c' -d z=1 $U/echo > c11.txt
curl -s -G -d a=1 -d b=2 $U/echo > c12.txt
curl -s -T form.txt $U/up/form.txt > c13.txt
echo c13=$?
curl -s -d @form.txt $U/echo > c14.txt
curl -s --data-binary @form.txt $U/echo > c14b.txt
curl -s -H 'X-Test: yes' -A cpc/1 -e http://ref/ -u user:pw $U/headers > c15.txt
curl -s -H 'User-Agent:' -H 'Accept;' $U/headers > c16.txt
curl -s -i $U/hello > c17.txt
curl -s -I $U/hello > c18.txt
curl -s -D h19.txt -o c19.txt $U/hello
curl -s -O $U/files/got.txt
echo c20=$?
curl -s -m 1 $U/slow > c21.txt
echo c21=$?
curl -s http://%(host)s:1/ > c22.txt
echo c22=$?
curl -s http://no-such-host.invalid/ > c23.txt
echo c23=$?
curl -s -X DELETE $U/echo/7 > c24.txt
curl -s -0 $U/headers > c25.txt
curl -s $U/hello $U/chunked > c26.txt
curl -s -o c27a.txt -o c27b.txt $U/hello $U/chunked
curl -s --fail-with-body $U/status/500 > c28.txt
echo c28=$?
curl -sL -d k=v $U/post303 > c29.txt
curl -s user:pw@%(at)s/headers > c30.txt
curl -sL $U/abs > c31.txt
echo == done
""" % {"u": u, "at": at, "host": at.split(":")[0]}
    return lines


def in1984(emu):
    host = subprocess.run(["hostname", "-I"], capture_output=True, text=True).stdout.split()[0]
    server = ThreadingHTTPServer(("0.0.0.0", 0), Handler)
    port = server.server_address[1]
    threading.Thread(target=server.serve_forever, daemon=True).start()
    at = "%s:%d" % (host, port)
    print("a server on %s" % at)
    work = tempfile.mkdtemp(prefix="curl", dir=os.environ.get("TMPDIR"))
    rc = os.path.join(ROOT, "rootfs", "etc", "rc")
    saved = open(rc, "rb").read()
    try:                                # the boot disc, with an /etc/rc of the test's
        open(rc, "w").write("mount /mnt\nsh /mnt/T.SH > /mnt/OUT.TXT\n")
        subprocess.run(["make", "dsk"], cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
        shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), os.path.join(work, "CT.DSK"))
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
    shutil.copy(os.path.join(ROOT, "build", "CURL"), os.path.join(sd, "curl"))
    open(os.path.join(sd, "T.SH"), "w").write(script(at).replace("curl ", "/mnt/curl "))
    open(os.path.join(sd, "form.txt"), "w").write("line=one\nline=two\n")
    win = subprocess.run(["wslpath", "-w", work], capture_output=True, text=True).stdout.strip()
    open(os.path.join(work, "t.conf"), "w").write(
        "[machine]\nmodel=6128\nmemory=576\n[hardware]\nmx4=true\nm4=true\nm4_path=%s\\sd\n"
        "rtc=true\nsymbiface_mouse=true\n" % win)
    print("booting in 1984 (some minutes)...")
    subprocess.run([exe, "--config=%s\\t.conf" % win, "--headless", "--disk-a=%s\\CT.DSK" % win,
                    "--paste=|disc\\nrun\"lincpc\\n", "--screenshot-at=16000:%s\\end.ppm" % win],
                   cwd=work, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=1200)
    server.shutdown()

    def text(name):
        p = os.path.join(sd, name)
        return open(p, "rb").read().decode("latin1") if os.path.exists(p) else None
    out = text("OUT.TXT") or ""
    check("the script ran", "== done" in out, out)
    rcs = dict(l.split("=", 1) for l in out.splitlines() if "=" in l and l.startswith("c"))
    check("a body by its length", text("c1.txt") == "hello from the PC\n" and rcs.get("c1") == "0", (text("c1.txt"), rcs))
    check("in chunks, -o", text("c2.txt") == "one two three\n" and rcs.get("c2") == "0", text("c2.txt"))
    check("to the end of the connection", text("c3.txt") == "x" * 700 + "\n" and rcs.get("c3") == "0",
          repr((text("c3.txt") or "")[-20:]))
    check("-L follows a redirect", text("c4.txt") == "hello from the PC\n", text("c4.txt"))
    check("without -L the redirect's own body", text("c5.txt") == "moved\n" and rcs.get("c5") == "0", text("c5.txt"))
    check("a relative Location, -w", text("c6.txt") == "relative\n" and text("w6.txt") == "200 1 9\n",
          (text("c6.txt"), text("w6.txt")))
    check("too many redirects: 47", rcs.get("c7") == "47", rcs)
    check("-f and a 404: 22, no output", rcs.get("c8") == "22" and text("c8.txt") == "", (rcs, text("c8.txt")))
    check("without -f: the 404's body, 0", rcs.get("c9") == "0" and text("c9.txt") == "nope\n", text("c9.txt"))
    check("-d: a POST of a form", text("c10.txt") == "POST /echo application/x-www-form-urlencoded|name=cpc&x=1|12\n",
          text("c10.txt"))
    check("--data-urlencode and -d together", text("c11.txt") == "POST /echo application/x-www-form-urlencoded|"
          "q=a%20b%26c&z=1|15\n", text("c11.txt"))
    check("-G: the data in the address", text("c12.txt") == "GET /echo?a=1&b=2 -||0\n", text("c12.txt"))
    check("-T: a PUT of the file", text("c13.txt") == "PUT /up/form.txt -|line=one\nline=two\n|18\n"
          and rcs.get("c13") == "0", text("c13.txt"))
    check("-d @file: its line ends left out", text("c14.txt") ==
          "POST /echo application/x-www-form-urlencoded|line=oneline=two|16\n", text("c14.txt"))
    check("--data-binary @file: kept", text("c14b.txt") ==
          "POST /echo application/x-www-form-urlencoded|line=one\nline=two\n|18\n", text("c14b.txt"))
    req = {r[1]: r for r in seen}
    h15 = [r for r in seen if r[1] == "/headers"]
    def hdr(i):
        return h15[i][2] if i < len(h15) else {}
    a = hdr(0)
    check("-H -A -e -u", a.get("x-test") == "yes" and a.get("user-agent") == "cpc/1" and a.get("referer") == "http://ref/"
          and a.get("authorization") == "Basic dXNlcjpwdw==" and a.get("accept") == "*/*", a)
    b = hdr(1)
    check("-H 'Name:' removes a header, 'Name;' sends it empty", "user-agent" not in b and b.get("accept") == "", b)
    c = text("c17.txt") or ""
    check("-i: the head, then the body", c.startswith("HTTP/1.1 200 OK\r\n") and "Content-Length: 18\r\n" in c
          and c.endswith("\r\n\r\nhello from the PC\n"), repr(c))
    c = text("c18.txt") or ""
    check("-I: a HEAD, the head only", c.startswith("HTTP/1.1 200 OK\r\n") and c.endswith("\r\n\r\n")
          and any(r[0] == "HEAD" for r in seen), repr(c))
    c = text("h19.txt") or ""
    check("-D: the head to a file, the body to -o", c.startswith("HTTP/1.1 200 OK\r\n")
          and text("c19.txt") == "hello from the PC\n", repr(c))
    check("-O: the file named as the remote one", text("got.txt") == "the file got.txt\n" and rcs.get("c20") == "0",
          text("got.txt"))
    check("-m 1 and a slow server: 28", rcs.get("c21") == "28", rcs)
    check("a port that refuses: 7", rcs.get("c22") == "7", rcs)
    check("a host that is not there: 6", rcs.get("c23") == "6", rcs)
    check("-X DELETE", text("c24.txt") == "DELETE /echo/7 -||0\n", text("c24.txt"))
    check("-0: HTTP/1.0", any(r[1] == "/headers" and r[4] == "HTTP/1.0" for r in seen)
          and any(r[4] == "HTTP/1.1" for r in seen), [r[4] for r in seen])
    check("two addresses, one after the other", text("c26.txt") == "hello from the PC\none two three\n", text("c26.txt"))
    check("two addresses, an -o each", text("c27a.txt") == "hello from the PC\n" and text("c27b.txt") == "one two three\n",
          (text("c27a.txt"), text("c27b.txt")))
    check("--fail-with-body: the body, then 22", rcs.get("c28") == "22" and text("c28.txt") == "nope\n", rcs)
    check("-L after a 303: a GET without the data", text("c29.txt") == "GET /echo -||0\n", text("c29.txt"))
    check("user:pw@ in the address", hdr(3).get("authorization") == "Basic dXNlcjpwdw==" if len(h15) > 3 else False,
          [h.get("authorization") for h in [r[2] for r in h15]])
    check("an absolute Location", text("c31.txt") == "hello from the PC\n", text("c31.txt"))
    check("the default headers: Host, User-Agent curl/8.5.0, Accept */*", req.get("/hello") is not None
          and req["/hello"][2].get("host") == at and req["/hello"][2].get("user-agent") == "curl/8.5.0", req.get("/hello"))
    if bad == 0:
        shutil.rmtree(work, ignore_errors=True)
    else:
        print("left in", work)


def main():
    emu = sys.argv[1] if len(sys.argv) > 1 else os.environ.get("EMU1984")
    headless()
    if emu:
        if not os.path.isfile(os.path.join(emu, "1984.exe")):
            sys.exit("no 1984.exe in %s" % emu)
        in1984(emu)
    else:
        print("(no 1984: the transfers are not tried; tests/curl.py /path/to/1984)")
    print("%d failed" % bad if bad else "all passed")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
