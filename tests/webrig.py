"""webrig - the web site of LinCPC (web/) for a test: started on a port of this PC with a directory of its
own, a browser of a few lines, and an Amstrad in Python (docs/COMMUNITY.md has its protocol).

The bridge of one's own PC (bridge/) as well: with Bridge(folder, "--lan") as b: b.ask("/api/bridge").

    with Site(folder) as s:                    # Mail:Host is not set: the mails are files, s.mails()
        b = Browser(s)
        b.join("maria", "a password")          # an account, its mail opened, logged in
        a = Amstrad(s); a.login(b.code())
        a.send("source", "x.c", "Title", "", b"int main;")
"""
import glob, hashlib, hmac, html, http.client, http.cookiejar, os, re, shutil, socket, subprocess, time
import urllib.error, urllib.parse, urllib.request, zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WEB = os.path.join(ROOT, "web", "LinCPC.Web")
BRIDGE = os.path.join(ROOT, "bridge", "LinCPC.Bridge")
DOTNET = next((p for p in (shutil.which("dotnet"), os.path.expanduser("~/.dotnet/dotnet")) if p and os.path.exists(p)), "dotnet")


def build(project, out):
    """(no server of the compiler's stays behind: it would hold on to this program's output)"""
    subprocess.run([DOTNET, "build", project, "-v", "q", "-nologo", "-nodeReuse:false", "-p:UseSharedCompilation=false", "-o", out], check=True,
                   stdout=subprocess.DEVNULL, env=dict(os.environ, DOTNET_CLI_TELEMETRY_OPTOUT="1"))


class Site:
    def __init__(self, folder, host="127.0.0.1", port=0, admins=("admin@example.com",), files="", env=()):
        self.folder, self.host = folder, host
        shutil.rmtree(folder, ignore_errors=True)
        os.makedirs(folder)
        if not port:
            with socket.socket() as s:
                s.bind(("127.0.0.1", 0))
                port = s.getsockname()[1]
        self.port, self.url = port, "http://127.0.0.1:%d" % port
        out = os.path.join(folder, "bin")
        build(WEB, out)
        e = dict(os.environ, ASPNETCORE_ENVIRONMENT="Development", DOTNET_CLI_TELEMETRY_OPTOUT="1", Site__Data=os.path.join(folder, "data"),
                 Site__Address=self.url, Site__Files=files, Site__Pace="100", Mail__Host="")
        for i, a in enumerate(admins):
            e["Site__Admins__%d" % i] = a
        e.update(env)
        self.log = open(os.path.join(folder, "site.log"), "w")
        self.p = subprocess.Popen([DOTNET, os.path.join(out, "LinCPC.Web.dll"), "--urls", "http://%s:%d" % (host, port), "--contentRoot", WEB],
                                  env=e, stdout=self.log, stderr=subprocess.STDOUT, cwd=WEB)
        for _ in range(150):
            try:
                urllib.request.urlopen(self.url + "/api/scores", timeout=5).read()
                return
            except (urllib.error.URLError, ConnectionError):
                if self.p.poll() is not None:
                    break
                time.sleep(.2)
        self.close()
        raise SystemExit("the site did not start:\n" + open(os.path.join(folder, "site.log")).read()[-3000:])

    def close(self):
        if self.p.poll() is None:
            self.p.terminate()
            self.p.wait(20)
        self.log.close()

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.close()

    def mails(self, to=None):
        """the mails so far, the newest last: (to, subject, text)"""
        out = []
        for f in sorted(glob.glob(os.path.join(self.folder, "data", "mail", "*.txt"))):
            head, text = open(f, encoding="utf-8").read().split("\n\n", 1)
            who, subject = (l.split(": ", 1)[1] for l in head.split("\n"))
            if to in (None, who):
                out.append((who, subject, text))
        return out


def empty(folder):
    """an empty directory (Windows: who ends holds its files for a moment yet)"""
    for _ in range(50):
        shutil.rmtree(folder, ignore_errors=True)
        if not os.path.exists(folder):
            break
        time.sleep(.2)
    os.makedirs(folder, exist_ok=True)


class Bridge:
    """the bridge (bridge/LinCPC.Bridge), started with these words; env as Map__Pause or Reader__Also__0"""
    def __init__(self, folder, *words, port=0, env=(), program=None):
        self.folder = folder
        empty(folder)
        if not port:
            with socket.socket() as s:
                s.bind(("127.0.0.1", 0))
                port = s.getsockname()[1]
        self.port, self.url = port, "http://127.0.0.1:%d" % port
        program = program or [p for p in [os.environ.get("BRIDGE_PROGRAM")] if p]
        if not program:
            out = os.path.join(ROOT, "build", "bridge-test")
            build(BRIDGE, out)
            program = [DOTNET, os.path.join(out, "lincpc-bridge.dll")]
        if "--browser" not in words:
            words += ("--browser", "none")                  # (not whatever this PC has)
        self.log = open(os.path.join(folder, "bridge.log"), "w")
        self.p = subprocess.Popen([*program, *words, "--port", str(port), "--data", os.path.join(folder, "data")], env=dict(os.environ, **dict(env)),
                                  stdout=self.log, stderr=subprocess.STDOUT, cwd=folder)
        for _ in range(150):
            try:
                urllib.request.urlopen(self.url + "/api/bridge", timeout=5).read()
                return
            except (urllib.error.URLError, ConnectionError):
                if self.p.poll() is not None:
                    break
                time.sleep(.1)
        self.close()
        raise SystemExit("the bridge did not start:\n" + self.said()[-3000:])

    def said(self):
        return open(os.path.join(self.folder, "bridge.log")).read()

    def ask(self, path, body=None, headers=(), source="127.0.0.1", timeout=30):
        """as an Amstrad does (source: a second one is at 127.0.0.2): the status and the bytes"""
        c = http.client.HTTPConnection("127.0.0.1", self.port, timeout=timeout, source_address=(source, 0))
        try:
            c.request("GET" if body is None else "POST", path, body, dict(headers))
            r = c.getresponse()
            self.headers = r.headers
            return r.status, r.read()
        finally:
            c.close()

    close, __enter__, __exit__ = Site.close, Site.__enter__, Site.__exit__


class Browser:
    def __init__(self, site, language="en"):
        self.site, self.status, self.text, self.at = site, 0, "", ""
        self.jar = http.cookiejar.CookieJar()
        self.open_ = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(self.jar))
        self.language = language

    def go(self, path, data=None):
        q = urllib.request.Request(self.site.url + path if path.startswith("/") else path, headers={"Accept-Language": self.language},
                                   data=None if data is None else urllib.parse.urlencode(data).encode())
        try:
            r = self.open_.open(q, timeout=30)
        except urllib.error.HTTPError as e:
            r = e
        self.status, self.headers, self.at, self.bytes = r.status, r.headers, r.url, r.read()
        self.text = self.bytes.decode("utf-8", "replace") if r.headers.get("Content-Type", "").startswith("text") else ""
        return self

    def plain(self):
        t = re.sub(r"<(script|style)\b.*?</\1>", "", self.text, flags=re.S)
        return re.sub(r"\s+", " ", html.unescape(re.sub(r"<[^>]+>", " ", t)))

    def form(self, path, data, action=None):
        """the page's form filled in: its hidden token goes along"""
        self.go(path)
        token = re.search(r'name="__RequestVerificationToken"[^>]*value="([^"]+)"', self.text)
        return self.go(action or path, dict(data, __RequestVerificationToken=token[1] if token else ""))

    def register(self, name, password, mail=None, agreed="true"):
        return self.form("/account/register", dict(UserName=name, Email=mail or name + "@example.com", Password=password, Agreed=agreed))

    def link(self, mail):
        """opens the link of the newest mail to that address"""
        return self.go(re.search(r"https?://\S+", self.site.mails(mail)[-1][2])[0])

    def login(self, who, password):
        return self.form("/account/login", dict(Who=who, Password=password))

    def join(self, name, password, mail=None):
        self.register(name, password, mail)
        self.link(mail or name + "@example.com")
        return self.login(name, password)

    def code(self):
        self.form("/mine", {}, "/mine?handler=Code")
        return re.search(r'class="code"[^>]*>([A-Z2-9-]{14})<', self.text)[1]


class Amstrad:
    def __init__(self, site, name="lincpc"):
        self.site, self.name, self.id, self.key, self.count, self.user = site, name, None, b"", 0, None

    def ask(self, path, body=None, headers=()):
        q = urllib.request.Request(self.site.url + path, data=body, headers=dict(headers))
        try:
            r = urllib.request.urlopen(q, timeout=30)
        except urllib.error.HTTPError as e:
            r = e
        return r.status, r.read()

    def login(self, code):
        code = code.replace("-", "").upper()
        find = hashlib.sha256(("LinCPC find " + code).encode()).hexdigest()[:16]
        status, answer = self.ask("/api/login", ("%s %s" % (find, self.name)).encode())
        if status != 200:
            return answer.decode().strip()
        ident, nonce, user, proof = answer.decode().split()
        key = hashlib.sha256(("LinCPC key %s %s" % (code, nonce)).encode()).digest()
        if hmac.new(key, ("%s %s %s" % (ident, nonce, user)).encode(), "sha256").hexdigest()[:32] != proof:
            return "that is not the site"
        self.id, self.key, self.user, self.count = ident, key, user, 0
        return None

    def signed(self, path, body=b"", count=None, sign=None):
        self.count = count or self.count + 1
        text = "POST %s %d %d %08x" % (path, self.count, len(body), zlib.crc32(body))
        sign = sign or hmac.new(self.key, text.encode(), "sha256").hexdigest()[:32]
        status, answer = self.ask(path, body, {"Device": "%s %d %s" % (self.id, self.count, sign)})
        return status, answer.decode()

    def send(self, kind, name, title, text, data):
        return self.signed("/api/works", ("\t".join((kind, name, title, text)) + "\n").encode() + data)
