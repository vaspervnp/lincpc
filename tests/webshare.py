#!/usr/bin/env python3
"""webshare (sdk/webshare, plan item 229): files from the PC and to it, with the PC's browser.

    python3 tests/webshare.py                   (make test-webshare) the program built for the PC, with the sanitizers
    EMU1984=/path/to/1984 ... webshare.py       and in 1984 with its M4 Board, files to and from the SD card

The script of its page is run by node, if there is one, with a small document made for it.
"""
import base64, http.client, os, re, shutil, socket, subprocess, sys, tempfile, threading, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tests"))
bad = 0


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what), flush=True)
    if not ok:
        bad += 1
        if show is not None:
            print("     ", str(show() if callable(show) else show)[:1500], flush=True)
    return ok


class Client:
    def __init__(self, port, code=None, host="127.0.0.1"):
        self.host, self.port, self.code = host, port, code

    def ask(self, verb, path, body=None, code=True, tries=20, **headers):
        """status, headers, body; again when the connection is cut off (the board's way with two at once)"""
        h = {k.replace("_", "-"): v for k, v in headers.items()}
        if code and self.code:
            h["Cookie"] = "other=1; code=" + self.code
        for n in range(tries):
            c = http.client.HTTPConnection(self.host, self.port, timeout=60)
            try:
                c.request(verb, path, body, h)
                r = c.getresponse()
                return r.status, r.headers, r.read()
            except (ConnectionError, http.client.BadStatusLine):
                if n == tries - 1:
                    raise
                time.sleep(.1)
            finally:
                c.close()


def listed(page):
    """the calls of the page's script: {name: (size, date, folder)}, and what g() was told"""
    t = page.decode("utf-8", "surrogateescape")
    un = lambda s: re.sub(r"\\x(..)", lambda m: chr(int(m[1], 16)), s)
    names = {un(m[1]): (int(m[2]), m[3], int(m[4])) for m in re.finditer(r"^f\('(.*)',(\d+),'(.*)',(\d)\)$", t, re.M)}
    m = re.search(r"^g\('(.*)',(\d),(\d+),(\d)\)</script>$", t, re.M)
    return names, m and (un(m[1]), int(m[2]), int(m[3]), int(m[4]))


class Server:
    def __init__(self, exe, folder, *args, **env):
        with socket.socket() as s:
            s.bind(("127.0.0.1", 0))
            self.port = s.getsockname()[1]
        self.err = tempfile.TemporaryFile("w+")
        self.p = subprocess.Popen([exe, "-p", str(self.port), *args, folder], stdout=subprocess.PIPE, stderr=self.err, text=True,
                                  env=dict(os.environ, WEBSHARE_PAGE=os.path.join(ROOT, "sdk", "webshare", "page.html"), **env))
        self.said = [self.p.stdout.readline() for _ in range(5)]
        threading.Thread(target=lambda: self.said.extend(self.p.stdout), daemon=True).start()
        self.code = self.said[2].split()[-1]
        self.c = Client(self.port, self.code)

    def __enter__(self):
        return self

    def __exit__(self, *_):
        alive = self.p.poll() is None
        self.p.kill()
        self.p.wait()
        self.err.seek(0)
        e = self.err.read()
        check("it lived to the end, and the sanitizers have nothing to say", alive and not e, e)


def on_pc():
    work = tempfile.mkdtemp(prefix="webshare")
    exe = os.path.join(work, "webshare")
    r = subprocess.run(["g++", "-std=c++11", "-funsigned-char", "-Wall", "-Wno-unused-function", "-g", "-fsanitize=address,undefined",
                        "-fno-sanitize-recover=undefined", "-o", exe, os.path.join(ROOT, "sdk", "webshare", "webshare.cpp")], capture_output=True, text=True)
    if not check("it builds cleanly with g++", r.returncode == 0 and not r.stderr, r.stderr[:3000]):
        return
    top = os.path.join(work, "card")
    os.makedirs(os.path.join(top, "games", "old"))
    os.makedirs(os.path.join(top, "ram"))
    data = os.urandom(200000)
    open(os.path.join(top, "elite.dsk"), "wb").write(data)
    open(os.path.join(top, "readme.txt"), "w").write("Hello\n")
    open(os.path.join(top, "it's <b>&\\.x"), "w").write("odd")
    open(os.path.join(top, "games", "page.html"), "w").write("<script>alert(1)</script>")
    open(os.path.join(work, "secret"), "w").write("not for you")
    with Server(exe, top) as s:
        c = s.c
        check("it says where, and a code of six", "http://127.0.0.1:%d/" % s.port in s.said[1] and re.fullmatch("[a-z2-8]{6}", s.code), s.said)
        # ---- the code
        st, h, b = c.ask("GET", "/", code=False)
        check("without the code there is only the question for it", st == 401 and b"code" in b and b"elite" not in b and "WWW-Authenticate" not in h, (st, b))
        check("nor anything else", [c.ask(v, p, b"x", code=False)[0] for v, p in (("GET", "/readme.txt"), ("PUT", "/new"), ("DELETE", "/readme.txt"), ("MKCOL", "/d"), ("GET", "/no"))] == [401] * 5
              and not os.path.exists(os.path.join(top, "new")) and os.path.exists(os.path.join(top, "readme.txt")))
        form = dict(Content_Type="application/x-www-form-urlencoded")
        t = time.time()
        wrong = [c.ask("POST", "/?login", b"code=" + x, code=False, **form) for x in (b"aaaaaa", b"", s.code[:5].encode(), s.code.encode() + b"x")]
        check("a wrong one: no, and a second's wait for each", [x[0] for x in wrong] == [401] * 4 and time.time() - t > 4 and not any("Set-Cookie" in x[1] for x in wrong))
        st, h, b = c.ask("POST", "/?login", b"code=" + s.code.upper().encode(), code=False, **form)
        check("the right one, in capitals too: a cookie that no other site and no script gets at", st == 303 and h["Location"] == "/" and "code=%s;" % s.code in h["Set-Cookie"]
              and "SameSite=Strict" in h["Set-Cookie"] and "HttpOnly" in h["Set-Cookie"], (st, h.items()))
        auth = lambda x: "Basic " + base64.b64encode(x.encode()).decode()
        check("or as curl's password", c.ask("GET", "/readme.txt", code=False, Authorization=auth("me:" + s.code))[2] == b"Hello\n" and c.ask("GET", "/", code=False, Authorization=auth("me:x" + s.code))[0] == 401)
        # ---- lists and files
        st, h, b = c.ask("GET", "/")
        names, told = listed(b)
        check("the folder: every entry with its size and date", st == 200 and set(names) == {"elite.dsk", "readme.txt", "it's <b>&\\.x", "games", "ram"} and names["elite.dsk"][0] == 200000
              and names["games"][2] == 1 and names["readme.txt"][2] == 0 and re.fullmatch(r"\d{4}-\d\d-\d\d \d\d:\d\d", names["readme.txt"][1]) and told == ("/", 1, 523, 1), (names, told))
        check("a name is text for the script, whatever is in it", b"<b>" not in b and b"it\\x27s \\x3cb>&\\x5c.x" in b, b[-900:])
        check("a file, byte for byte", c.ask("GET", "/elite.dsk")[2] == data and c.ask("GET", "/it%27s%20%3Cb%3E%26%5C.x")[2] == b"odd")
        kinds = {p: c.ask("GET", p)[1]["Content-Type"] for p in ("/readme.txt", "/elite.dsk", "/games/page.html")}
        check("text to be read, a disc to be kept, a page as text", list(kinds.values()) == ["text/plain; charset=utf-8", "application/octet-stream", "text/plain; charset=utf-8"], kinds)
        st, h, b = c.ask("HEAD", "/elite.dsk")
        check("HEAD", st == 200 and h["Content-Length"] == "200000" and not b)
        st, h, _ = c.ask("GET", "/games")
        check("a folder without its /: sent there", st == 301 and h["Location"] == "/games/")
        check("a folder in it, with its path", listed(c.ask("GET", "/games/")[2])[1][0] == "/games" and "old" in listed(c.ask("GET", "/games/")[2])[0])
        check("what is not there", c.ask("GET", "/none")[0] == 404 and c.ask("GET", "/none/")[0] == 404)
        ways = ["/../secret", "/games/../../secret", "/%2e%2e/secret", "/games/%2E%2E/%2e%2e/secret", "/..%2fsecret", "/games//..//..//secret", "//../secret", "/%", "/%zz", "/a%00b", "/" + "x" * 150, "/" + "y" * 400, "secret", "http://x/"]
        out = [c.ask("GET", p) for p in ways]
        check("no way out of the folder, no nonsense", all(o[0] in (400, 404) and b"not for you" not in o[2] for o in out), [(p, o[0]) for p, o in zip(ways, out)])
        check("nor for writing", [c.ask(v, "/../new", b"x")[0] for v in ("PUT", "DELETE", "MKCOL")] == [400] * 3 and not os.path.exists(os.path.join(work, "new")))
        # ---- from the PC
        new = os.urandom(150001)
        st, _, b = c.ask("PUT", "/games/new.dsk", new)
        check("a file sent", st == 201 and open(os.path.join(top, "games", "new.dsk"), "rb").read() == new, (st, b))
        check("sizes of all kinds", all(c.ask("PUT", "/n", new[:n])[0] == 201 and open(os.path.join(top, "n"), "rb").read() == new[:n] for n in (0, 1, 127, 128, 129, 1023, 1024, 1025, 2048, 4096)))
        c.ask("PUT", "/n", b"LX\x02" + bytes(100))
        prog = os.stat(os.path.join(top, "n")).st_mode & 0o777
        c.ask("PUT", "/m", b"text")
        check("a program of LinCPC's can be run at once, another file not", prog == 0o755 and os.stat(os.path.join(top, "m")).st_mode & 0o777 == 0o644, oct(prog))
        r = subprocess.run(["curl", "-s", "-u", ":" + s.code, "-H", "Expect: 100-continue", "-T", os.path.join(top, "elite.dsk"), "http://127.0.0.1:%d/by_curl" % s.port, "-w", "%{http_code}"], capture_output=True, text=True)
        check("with curl -T, which waits to be asked for it", r.stdout == "201" and open(os.path.join(top, "by_curl"), "rb").read() == data, r)
        raw = socket.create_connection(("127.0.0.1", s.port))
        raw.sendall(b"PUT /readme.txt HTTP/1.1\r\nCookie: code=%s\r\nContent-Length: 90000\r\n\r\n" % s.code.encode() + b"z" * 5000)
        raw.close()
        time.sleep(.5)
        check("one that is cut off on its way: the old file is as it was, nothing is left", c.ask("GET", "/readme.txt")[2] == b"Hello\n" and "~webshare" not in os.listdir(top), os.listdir(top))
        check("a name of more than 14 letters, a folder's name, a length that is not said: told in words",
              [(lambda x: (x[0], bool(x[2])))(c.ask("PUT", p, d, **k)) for p, d, k in (("/a_name_too_long.txt", new, {}), ("/games", b"x", {}), ("/chunks", iter([b"ab"]), {}))] == [(400, True), (409, True), (411, True)])
        check("a folder made, twice no", c.ask("MKCOL", "/music")[0] == 201 and os.path.isdir(os.path.join(top, "music")) and c.ask("MKCOL", "/music")[0] == 409)
        check("deleted: a file, an empty folder; not a full one, not the first one, not what is not there", c.ask("DELETE", "/m")[0] == 200 and c.ask("DELETE", "/music/")[0] == 200 and not os.path.exists(os.path.join(top, "music"))
              and c.ask("DELETE", "/games")[0] == 409 and c.ask("DELETE", "/")[0] == 403 and c.ask("DELETE", "/none")[0] == 404 and os.path.isdir(os.path.join(top, "games", "old")))
        check("other verbs", c.ask("OPTIONS", "/", code=True)[0] == 405 and c.ask("PATCH", "/n", b"x")[0] == 405)
        time.sleep(.3)
        said = "".join(s.said[5:])
        check("what happens is told on the screen", "sent %s/elite.dsk, 200000 bytes" % top in said and "got %s/games/new.dsk, 150001 bytes" % top in said and "deleted %s/m" % top in said and "cut off: %s/readme.txt" % top in said, said)
        # ---- browsers' ways
        idle = [socket.create_connection(("127.0.0.1", s.port)) for _ in range(3)]
        t = time.time()
        ok = c.ask("GET", "/readme.txt")[2] == b"Hello\n"
        check("connections on which nothing comes keep nobody waiting for long", ok and time.time() - t < 4, time.time() - t)
        for i in idle:
            i.close()
        half = socket.create_connection(("127.0.0.1", s.port))
        half.sendall(b"GET / HT")
        t = time.time()
        ok = c.ask("GET", "/readme.txt")[2] == b"Hello\n"
        check("nor one that stops in the middle", ok and time.time() - t < 13, time.time() - t)
        half.close()
        for junk in (b"\r\n\r\n", b"GET\r\n\r\n", b"GET / HTTP/1.1\r\nCookie\r\n:\r\nContent-Length: 99999999999999999999\r\n\r\n", bytes(range(256)) * 8, b"A" * 5000 + b"\r\n\r\n"):
            x = socket.create_connection(("127.0.0.1", s.port))
            x.sendall(junk)
            x.close()
        check("nonsense does it no harm", c.ask("GET", "/readme.txt")[2] == b"Hello\n")
    with Server(exe, top, "-r") as s:
        check("-r: read and nothing else", s.c.ask("GET", "/readme.txt")[0] == 200 and listed(s.c.ask("GET", "/")[2])[1][3] == 0
              and [s.c.ask(v, p, b"x")[0] for v, p in (("PUT", "/n2"), ("DELETE", "/readme.txt"), ("MKCOL", "/d"))] == [403] * 3 and not os.path.exists(os.path.join(top, "n2")))
    with Server(exe, top, WEBSHARE_ROOM="20000") as s:
        st, _, b = s.c.ask("PUT", "/ram/big", new[:60000])
        check("no room: said, and nothing is left of it", st == 507 and b"No space" in b and os.listdir(os.path.join(top, "ram")) == [], (st, b, os.listdir(os.path.join(top, "ram"))))
        check("in memory, not on the card: the page knows", listed(s.c.ask("GET", "/ram/")[2])[1][1] == 0)
    with Server(exe, top, WEBSHARE_BOARD="1") as s:
        got, end = [], []

        def many(i):
            for k in range(6):
                got.append(s.c.ask("GET", "/elite.dsk")[2] == data if i else s.c.ask("PUT", "/turn%d" % k, new)[0] == 201)
        for i in range(3):
            end.append(threading.Thread(target=many, args=(i,)))
            end[-1].start()
        for t in end:
            t.join()
        check("as on the board, three at a time: everything whole", got == [True] * 18, got)
    script(exe, top)
    r = subprocess.run([exe, os.path.join(work, "no such")], capture_output=True, text=True)
    check("a folder that is not there: said", r.returncode == 1 and "no such directory" in r.stdout, r)
    if not bad:
        shutil.rmtree(work)


NODE = r"""
const http = require('http'), page = require('fs').readFileSync(0, 'utf8'), [port, code] = process.argv.slice(2);
const made = [], el = {}, asked = [];
function node(tag) { const n = {tag, kids: [], rows: [], append(k) { n.kids.push(k) }, insertRow() { const r = node('tr'); n.rows.push(r); return r },
  insertCell() { const c = node('td'); n.kids.push(c); return c }}; made.push(n); return n }
global.document = {getElementById: i => el[i] = el[i] || node(i), createElement: node, body: node('body')};
let said = {confirm: [], prompt: []}, answers = {confirm: [], prompt: []}, loads = 0;
global.confirm = t => { said.confirm.push(t); return answers.confirm.shift() };
global.prompt = (t, v) => { said.prompt.push([t, v]); return answers.prompt.shift() };
global.location = {reload() { loads++ }};
global.XMLHttpRequest = class { constructor() { this.upload = {} } open(m, u) { this.m = m; this.u = u }
  send(b) { asked.push([this.m, this.u]); if (b) this.upload.onprogress({loaded: 512, total: b.size});
    const q = http.request({port, method: this.m, path: '/' + this.u, headers: {Cookie: 'code=' + code, 'Content-Length': b ? b.size : 0}}, r => {
      let t = ''; r.on('data', d => t += d); r.on('end', () => { this.status = r.statusCode; this.responseText = t; this.onloadend() }) });
    q.end(b ? b.data : undefined) } };
const wait = ms => new Promise(k => setTimeout(k, ms));
(0, eval)([...page.matchAll(/<script>([^]*?)<\/script>/g)].map(m => m[1]).join('\n').replace(/^async function|^function/gm, m => m) + '\n;0');
(async () => {
  const f = (name, n) => ({name, size: n, data: Buffer.alloc(n, 65)}), out = {};
  out.rows = el.list.rows.map(r => r.kids.map(c => c.kids.length ? c.kids[0].textContent + (c.kids[0].href ? ' -> ' + c.kids[0].href : '') : c.textContent));
  answers.prompt = ['photo.jpg']; answers.confirm = [false, true];
  el.files.files = [f('plain.txt', 3000), f('My holiday photo.jpeg', 100), f('readme.txt', 5), f('n', 7)];
  el.files.onchange(); await wait(1500);
  out.sent = asked.splice(0); out.said = said; said = {confirm: [], prompt: []}; out.loads = loads;
  answers.prompt = ['tunes']; el.dir.onclick(); await wait(300);
  answers.confirm = [true]; el.list.rows.find(r => r.kids[0].kids[0].textContent == 'games/').kids[3].kids[0].onclick(); await wait(300);
  out.more = asked.splice(0); out.words = el.said.textContent;
  document.ondrop({preventDefault() {}, dataTransfer: {files: [f('dropped', 10)]}}); await wait(300);
  out.drop = asked.splice(0);
  console.log(JSON.stringify(out));
})();
"""


def script(exe, top):
    """the page's own script, in node"""
    import json
    node = shutil.which("node")
    if not node:
        print("      (no node: the page's script is not tried)")
        return
    open(os.path.join(top, "b2"), "w").write("x")
    with Server(exe, top) as s:
        page = s.c.ask("GET", "/")[2]
        js = os.path.join(os.path.dirname(top), "t.js")
        open(js, "w").write(NODE)
        r = subprocess.run([node, js, str(s.port), s.code], input=page, capture_output=True)
        if not check("the page's script runs", r.returncode == 0 and r.stdout, r.stderr.decode()[-1500:]):
            return
        o = json.loads(r.stdout)
        first = [x[0] for x in o["rows"]]
        check("it lists folders first, then files, each with its link", first[:2] == ["games/ -> games/", "ram/ -> ram/"] and "elite.dsk -> elite.dsk" in first and "it's <b>&\\.x -> it's%20%3Cb%3E%26%5C.x" in first, first)
        check("files are sent under their names; one that LinCPC cannot have is asked about; what is there already too",
              o["sent"] == [["PUT", "plain.txt"], ["PUT", "photo.jpg"], ["PUT", "n"]] and o["said"]["prompt"][0][1] == "Myholidayp" and [x.split()[0] for x in o["said"]["confirm"]] == ["readme.txt", "n"] and o["loads"] == 1, o)
        check("and they are there", open(os.path.join(top, "plain.txt")).read() == "A" * 3000 and open(os.path.join(top, "readme.txt")).read() == "Hello\n" and open(os.path.join(top, "n")).read() == "A" * 7)
        check("a new folder; a full one is not deleted, and it says so", o["more"] == [["MKCOL", "tunes"], ["DELETE", "games"]] and "ot deleted" in o["words"] and os.path.isdir(os.path.join(top, "tunes")), o)
        check("what is dropped on the page is sent", o["drop"] == [["PUT", "dropped"]] and os.path.exists(os.path.join(top, "dropped")), o)


RC = """mount /mnt
mount /usr
chmod 755 /usr/bin/cpk
sh /mnt/T.SH >/tmp/out
cp /tmp/out /mnt/OUT.TXT
"""
SCRIPT = """cpk -y -s /mnt/repo/0.9.0 install webshare
ls -l /etc/webshare.conf
grep webshare /etc/svctab
webshare -k
echo code testing > /etc/webshare.conf
echo dir / >> /etc/webshare.conf
service webshare start
"""


def in1984(emu):
    """the board's sockets, the SD card, cpk's install, the service"""
    from mcp import Tunnel
    from rig1984 import Rig
    with Rig(emu, "wshr", RC) as rig:
        shutil.copytree(os.path.join(ROOT, "dist", "repo", "0.9.0"), rig.path("repo/0.9.0"))
        rig.put("usr/bin/cpk", open(os.path.join(ROOT, "build", "cpk", "CPK"), "rb").read())
        rig.put("T.SH", SCRIPT)
        data = os.urandom(194816)
        rig.put("games/elite.dsk", data)
        rig.boot(frames=200000)
        tun = Tunnel(rig.work, 8080)
        try:
            if not check("1984: installed with cpk", rig.wait("OUT", 600), os.listdir(rig.sd)):
                return
            out = rig.read("OUT")
            check("1984: a line for service, and a code of its own that root alone can read", "webshare:/usr/bin/webshare -d" in out and "-rw-------" in out
                  and re.search(r"^[a-z2-8]{6}$", out, re.M), out)
            c = Client(tun.port, "testing")
            check("1984: the question for the code", c.ask("GET", "/", code=False)[0] == 401)
            t = time.time()
            names, told = listed(c.ask("GET", "/")[2])
            print("      the first page: %.1f s" % (time.time() - t))
            check("1984: LinCPC's own folders", told and {"etc", "mnt", "usr", "root"} <= set(names) and told[1] == 0, (names, told))
            names, told = listed(c.ask("GET", "/mnt/")[2])
            check("1984: the card's, which holds long files", told and told[1] == 1 and "games" in names, (names, told))
            t = time.time()
            got = c.ask("GET", "/mnt/games/elite.dsk")[2]
            print("      190K from the card: %.1f s" % (time.time() - t))
            check("1984: a disc image from the card, byte for byte", got == data, len(got))
            t = time.time()
            r = c.ask("PUT", "/mnt/games/new.dsk", data[::-1])
            print("      190K to the card: %.1f s" % (time.time() - t))
            check("1984: and one to it", r[0] == 201 and open(rig.path("games/new.dsk"), "rb").read() == data[::-1], r)
            small = os.urandom(30000)
            check("1984: a file into memory and back", c.ask("PUT", "/root/file", small)[0] == 201 and c.ask("GET", "/root/file")[2] == small)
            r = c.ask("PUT", "/root/large", data[:70000])
            names = listed(c.ask("GET", "/root/")[2])[0]
            check("1984: one of more than 64K, which memory does not hold: said, nothing left", r[0] in (409, 507) and r[2] and "file" in names and not {"large", "~webshare"} & set(names), (r, names))
            prog = open(os.path.join(ROOT, "build", "HELLO"), "rb").read()
            c.ask("PUT", "/root/hello", prog)
            check("1984: a folder made, a file and a folder deleted", c.ask("MKCOL", "/root/new")[0] == 201 and c.ask("DELETE", "/root/file")[0] == 200 and c.ask("DELETE", "/root/new")[0] == 200
                  and "hello" in listed(c.ask("GET", "/root/")[2])[0] and "file" not in listed(c.ask("GET", "/root/")[2])[0])
            got = []
            all_ = [threading.Thread(target=lambda: got.append(c.ask("GET", "/root/hello")[2] == prog)) for i in range(6)]
            for x in all_:
                x.start()
            for x in all_:
                x.join()
            check("1984: six at once, as a browser comes", got == [True] * 6, got)
        finally:
            tun.close()


if __name__ == "__main__":
    if not os.environ.get("BOARD_ONLY"):
        on_pc()
    if os.environ.get("EMU1984"):
        in1984(os.environ["EMU1984"])
    print("webshare: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    sys.exit(bad != 0)
