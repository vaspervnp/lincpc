#!/usr/bin/env python3
"""Pages that JavaScript makes, through the bridge (bridge/LinCPC.Bridge/Live, plan items 241 and 253): it opens them in
a Chromium without a window, and an Amstrad presses and types in them by addresses. The web is a server of this test:
nothing is asked of the network outside this machine.

    python3 tests/live.py           (make test-live)
    BROWSER=/path/to/chrome-headless-shell   else one that is installed: chrome-headless-shell, chromium, google-chrome
    BRIDGE_PROGRAM=/path/to/lincpc-bridge    a bridge that is published already; so this runs on Windows too, with a copy
                                             of tests/, and the key.pem and cert.pem of a run on Linux in build/weblive

Without a browser the test says so and is not done.
"""
import html, http.server, json, os, re, shutil, socket, ssl, struct, subprocess, sys, threading, time, urllib.parse

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import reader
from reader import check
from webrig import ROOT, Bridge

BROWSER = os.environ.get("BROWSER") or next(filter(None, map(shutil.which, ("chrome-headless-shell", "chromium", "chromium-browser", "google-chrome"))), "")

SHOP = """<!DOCTYPE html><html><head><title>Shop</title><meta name="description" content="A shop that is a program"></head>
<body><div id="root"></div><noscript>You need JavaScript.</noscript><script src="/shop.js"></script></body></html>"""

SHOP_JS = r"""
let items = [], shown = 3, basket = 0, find = "", order = "name", gift = false, tab = "list", ticks = 0;
const root = document.getElementById("root"), $ = (t, a, ...c) => { const e = Object.assign(document.createElement(t), a); e.append(...c); return e; };
setInterval(() => ticks++, 100);
function go(path) { history.pushState({}, "", path); draw(); }
addEventListener("popstate", draw);
function draw() {
    const m = location.pathname.match(/^\/shop\/item\/(\d+)/);
    root.replaceChildren();
    root.append($("nav", {}, $("a", { href: "/shop", onclick(e) { e.preventDefault(); go("/shop"); } }, "Home")), $("p", { id: "basket" }, "Basket: " + basket));
    if (m) {
        const i = items[m[1]];
        document.title = i.name;
        root.append($("h1", {}, i.name), $("p", {}, "Price " + i.price + " \u20ac. " + i.text),
            $("button", { onclick() { basket++; document.getElementById("basket").textContent = "Basket: " + basket; } }, "Add to basket"),
            $("button", { onclick() { alert("Only " + i.price + " left"); } }, "Ask"), $("button", { onclick() { this.textContent = confirm("Really?") ? "Gone" : "Kept"; } }, "Delete"));
        return;
    }
    document.title = "Shop";
    const list = $("ul", {});
    const fill = () => list.replaceChildren(...items.map((i, n) => [i, n]).filter(([i]) => i.name.toLowerCase().includes(find.toLowerCase())).sort(([a], [b]) => order == "name" ? a.name < b.name ? -1 : 1 : a.price - b.price)
        .slice(0, shown).map(([i, n]) => $("li", {}, $("a", { href: "/shop/item/" + n, onclick(e) { e.preventDefault(); go("/shop/item/" + n); } }, i.name), " " + i.price)));
    fill();
    const about = $("div", { className: tab == "about" ? "" : "off" }, $("p", {}, "We are a shop since 1984."));
    root.append($("h1", {}, "All things"), $("input", { type: "search", placeholder: "Find", oninput() { find = this.value; fill(); } }),
        $("select", { onchange() { order = this.value; fill(); } }, $("option", { value: "name" }, "By name"), $("option", { value: "price" }, "By price")),
        $("label", {}, $("input", { type: "checkbox", onchange() { gift = this.checked; note.textContent = gift ? "Wrapped" : "Plain"; } }), "As a gift"));
    const note = $("p", {}, "Plain");
    root.append(note, list, $("button", { onclick() { shown += 3; fill(); } }, "Show more"),
        $("div", { className: "tab", onclick() { about.classList.toggle("off"); } }, "About us"), about,
        $("button", { onclick() { const d = $("div", { role: "dialog" }, $("p", {}, "Take a cookie?"), $("button", { onclick() { d.remove(); } }, "No thanks")); d.setAttribute("role", "dialog"); root.append(d); } }, "Cookies"),
        $("button", { onclick() { window.open("/plain?opened"); } }, "Window"), $("p", { id: "ticks", onclick() { this.textContent = "ticks " + ticks; } }, "Ticks"));
}
document.head.append($("style", {}, ".off { display: none } .tab, #ticks { cursor: pointer }"));
fetch("/items.json").then(r => r.json()).then(j => { items = j; draw(); });
"""

ITEMS = [dict(name=n, price=p, text="It is a fine %s." % n) for n, p in (("Tape", 3), ("Disc", 9), ("Joystick", 25), ("Ribbon", 7), ("Amplifier", 60), ("Cable", 2), ("Speaker", 30))]

FORM = """<title>Letter</title><h1>Write to us</h1><form method="post" action="/sent"><p><label for=a>Your name</label> <input id=a name=who>
<p>Town <input name=town value="Athens"><p><label for=k>What for</label> <select id=k name=kind><option value=q>A question<option value=p>Praise</select>
<p><input type=radio name=r value=1 id=r1><label for=r1>Quick</label> <input type=radio name=r value=2 id=r2 checked><label for=r2>Slow</label>
<p><textarea name=words placeholder="Your words"></textarea><p><input type=password name=pw><p><input type=submit value="Send it"></form>
<p>Under the form.<script>document.title = "Letter to us"</script>"""

SCROLL = """<title>Without an end</title><h1>Without an end</h1><div id=all></div><script>
let n = 0; const more = () => { for (let i = 0; i < 30; i++) { const p = document.createElement("p"); p.textContent = "Entry " + (++n) + " of a page that grows when one looks further down."; all.append(p); } };
more(); addEventListener("scroll", () => { if (n < 90 && scrollY + innerHeight > document.body.scrollHeight - 100) setTimeout(more, 200); });</script>"""

LONG = "<title>News of today</title><main><h1>News of today</h1>" + "".join("<p>Paragraph %d of the news. %s</p>" % (i, "It goes on and on. " * 12) for i in range(120)) \
    + "<div id=c><button onclick=\"c.insertAdjacentHTML('beforeend', '<h2>What readers say</h2><p>Very good, said the first reader of all.')\">Show what readers say</button></div></main><script>1</script>"

# what pages do besides: parts of their own (a shadow), a bar over everything, no rest ever, fields that are none
ODD = """<title>Odd</title><style>#bar { position: fixed; top: 0; left: 0; right: 0; height: 90vh; background: #eee; z-index: 9; pointer-events: auto } .card { cursor: pointer; border: 1px solid }</style>
<h1>Odd</h1><my-part><b slot="who">somebody</b></my-part><div id=say>Nothing yet</div>
<div role="textbox" contenteditable="true" aria-label="Message" id=msg></div><div role="button" id=down>Pointer</div>
<table><tr><th>Name<th>Size</tr><tr onclick="say.textContent = 'row two'"><td>Disc</td><td>720K</td></tr></table>
<div class=card onclick="say.textContent = 'card'"><h2>A card</h2><p>Its text, <b>with</b> a <a href="/plain">link</a> in it.</p></div>
<label><input type=checkbox style="display:none" onchange="say.textContent = 'box ' + this.checked">Drawn box</label>
<ul role=tablist><li role=tab aria-selected=true>First</li><li role=tab aria-selected=false onclick="say.textContent = 'second tab'">Second</li></ul>
<button disabled>Not now</button><p aria-hidden=true>Not said</p><p style="visibility:hidden">Not seen</p><p id=spin>0</p>
<img src="data:image/gif;base64,R0lGODlhAQABAIAAAAAAAP///ywAAAAAAQABAAACAUwAOw==" width=80 height=60 alt="inside">
<iframe srcdoc="<p>Words in a frame <button onclick='this.textContent = 1 + 1'>Count</button>" width=300 height=100></iframe>
<details><summary>More of it</summary><p>What was folded away.</p></details><div id=bar></div>
<script>customElements.define("my-part", class extends HTMLElement { constructor() { super(); const r = this.attachShadow({ mode: "open" });
  r.innerHTML = "<p>From a part: <slot name=who></slot></p><button>In the shadow</button>"; r.querySelector("button").onclick = () => say.textContent = "shadow pressed"; } });
down.addEventListener("pointerdown", () => say.textContent = "pointer down"); msg.addEventListener("keydown", e => { if (e.key == "Enter") say.textContent = "sent"; }); msg.addEventListener("input", () => say.textContent = "message: " + msg.innerText);
setInterval(() => { spin.textContent = +spin.textContent + 1; fetch("/items.json"); }, 50);
setTimeout(() => bar.remove(), 1000);</script>"""

# where one goes on after a press, and what pages of today have in them: programs in lines of <div>, maps in pieces
PLACE = """<title>Places</title><style>.map { position: relative; width: 300px; height: 200px; overflow: hidden } .map img { position: absolute } .line { display: block }</style>
<nav id=n><a href="/place">First</a> <a href="/other" onclick="event.preventDefault(); history.pushState({}, '', '/other'); whole.innerHTML = '<h1>The other</h1><p>It has a text of its own, which is not long.'">Other</a></nav><div id=whole>
<h1>Places</h1><input type=checkbox id=m aria-label="Main menu"><label for=m aria-hidden=true>=</label><ul><li hidden>Nothing</li></ul>
<pre>one
  two

three</pre><pre><code><div>one<br></div><div>  two<br></div><div><br></div><div>three<br></div></code></pre><pre><span class=line>one
</span><span class=line>  two
</span><span class=line>
</span><span class=line>three</span><button>Copy</button></pre>
<div class=map aria-label="Map of it"><div id=t></div></div><p id=row></p><button onclick="this.textContent = 'Closer ' + ++near">Closer</button><div id=list></div>
<button onclick="ten(++page)">Next</button><div id=re></div><p>Between them.</p><p>The last but one.</p><button onclick="this.remove()">Go away</button><p>The end</p><button onclick="alert('Hello')">Say</button></div><script>
let near = 0, page = 0, made = 0;
const ten = p => list.innerHTML = Array.from({ length: 10 }, (_, i) => "<p>Thing " + (p * 10 + i + 1) + "</p>").join(""), piece = c => "data:image/svg+xml," + encodeURIComponent('<svg xmlns="http://www.w3.org/2000/svg" width="150" height="100"><rect width="150" height="100" fill="' + c + '"/></svg>');
const remake = () => { re.innerHTML = "<p>made " + made++ + "</p><button>Remake</button>"; re.querySelector("button").onclick = remake; };
ten(0); remake();
[["#fff", 0, 0], ["#000", 150, 0], ["#000", 0, 100], ["#fff", 150, 100]].forEach(([c, x, y]) => t.append(Object.assign(new Image(150, 100), { src: piece(c), style: `left: ${x}px; top: ${y}px` })));
for (let i = 0; i < 5; i++) row.append(Object.assign(new Image(60, 40), { src: piece("#888"), alt: "one of a row" }));</script>"""

# a page that wants out: every way that a program in a page has, to a port of this machine and to its files
WILD = """<title>Wild</title><h1>Wild</h1><pre id=o></pre><script>
const say = s => o.textContent += s + "\\n", T = "127.0.0.1:%(tcp)d", U = "127.0.0.1:%(udp)d";
(async () => {
  await fetch("http://" + T + "/fetch", { mode: "no-cors" }).then(() => say("fetch went out"), () => say("no fetch"));
  await fetch("http://localhost:%(tcp)d/name", { mode: "no-cors" }).then(() => say("name went out"), () => say("no name"));
  await new Promise(r => { const i = new Image(); i.onload = i.onerror = r; i.src = "http://" + T + "/image.png"; });
  await new Promise(r => { const w = new WebSocket("ws://" + T + "/socket"); w.onopen = () => { say("socket went out"); r(); }; w.onerror = () => { say("no socket"); r(); }; });
  try { const p = new RTCPeerConnection({ iceServers: [{ urls: "stun:" + U }, { urls: "turn:" + U + "?transport=tcp", username: "a", credential: "b" }] }); p.createDataChannel("x"); await p.setLocalDescription(await p.createOffer()); await new Promise(r => setTimeout(r, 1500)); say("telephone tried"); } catch (e) { say("no telephone"); }
  try { const t = new WebTransport("https://" + U + "/"); await Promise.race([t.ready, new Promise((_, n) => setTimeout(n, 1500))]); say("transport went out"); } catch (e) { say("no transport"); }
  navigator.sendBeacon("http://" + T + "/beacon", "x");
  const f = document.createElement("iframe"); f.src = "file:///etc/passwd"; document.body.append(f);
  const g = document.createElement("iframe"); g.src = "http://" + T + "/frame"; document.body.append(g);
  try { say(await (await fetch("file:///etc/passwd")).text()); } catch (e) { say("no files"); }
  try { navigator.serviceWorker; await navigator.serviceWorker.register("/sw.js"); } catch (e) { }
  say("all tried");
})();
</script>"""


class Pages:
    """the web of this test, over https and over http"""

    def __init__(self, folder, wild):
        self.asked, outer = [], self
        page = "text/html; charset=utf-8"
        self.files = {"/shop": (page, SHOP), "/shop.js": ("text/javascript", SHOP_JS), "/items.json": ("application/json", json.dumps(ITEMS)), "/form": (page, FORM), "/scroll": (page, SCROLL), "/long": (page, LONG), "/odd": (page, ODD),
                      "/wild": (page, WILD % wild), "/sw.js": ("text/javascript", "fetch('http://127.0.0.1:%(tcp)d/worker').catch(() => 0)" % wild),
                      "/draw": (page, "<title>Drawing</title><h1>A drawing</h1><canvas id=c width=300 height=150></canvas><script>const x = c.getContext('2d'); x.fillStyle = '#fff'; x.fillRect(0, 0, 300, 150); x.fillStyle = '#000'; x.fillRect(100, 0, 100, 150);</script>"),
                      "/loop": (page, "<title>Loop</title><h1>Loop</h1><p>Words enough.<button onclick='while (true);'>Go round</button><script>1</script>"),
                      "/away": (page, "<title>Away</title><p>x<script>location = 'http://127.0.0.1:%(tcp)d/away'</script>" % wild),
                      "/place": (page, PLACE), "/plain": (page, "<title>Plain</title><h1>Plain</h1><p>" + "Words that stand in the page itself, and nothing makes them. " * 9)}

        class H(http.server.BaseHTTPRequestHandler):
            protocol_version = "HTTP/1.1"

            def log_message(self, *a):
                pass

            def say(self, kind, text, status=200, more=()):
                b = text.encode()
                self.send_response(status)
                for k, v in [("Content-Type", kind), ("Content-Length", str(len(b))), *more]:
                    self.send_header(k, v)
                self.end_headers()
                try:
                    self.wfile.write(b)
                except OSError:
                    pass

            def do_GET(self):
                if self.path != "/favicon.ico":        # (a whole Chrome wants it, chrome-headless-shell does not)
                    outer.asked.append((self.command, self.path, dict(self.headers)))
                path = self.path.split("?")[0]
                if path.startswith("/shop/"):
                    path = "/shop"
                if path == "/visits":
                    n = int((re.search(r"visits=(\d+)", self.headers.get("Cookie", "")) or [0, 0])[1]) + 1
                    return self.say(page, "<title>Visits</title><p id=p></p><script>p.textContent = 'You are here for the time number %d.'</script>" % n, more=[("Set-Cookie", "visits=%d; Path=/" % n)])
                if path in outer.files:
                    return self.say(*outer.files[path])
                self.say(page, "<title>Lost</title><p>We do not have that page.", 404)

            def do_POST(self):
                body = self.rfile.read(int(self.headers.get("Content-Length", 0))).decode()
                outer.asked.append((self.command, self.path, body))
                self.say(page, "<title>Thanks</title><h1>We have it</h1><p>" + html.escape(json.dumps(urllib.parse.parse_qs(body, True), ensure_ascii=False)))

        key, cert = reader.pair(folder)
        c = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        c.load_cert_chain(cert, key)
        self.servers = [http.server.ThreadingHTTPServer(("127.0.0.1", 0), H) for _ in range(2)]
        self.servers[0].socket = c.wrap_socket(self.servers[0].socket, server_side=True)
        self.tls, self.port = (s.server_address[1] for s in self.servers)
        for s in self.servers:
            s.daemon_threads, s.handle_error = True, lambda *a: None
            threading.Thread(target=s.serve_forever, daemon=True).start()


class Trap:
    """ports of this machine where nothing may ever arrive"""

    def __init__(self):
        self.got = []
        self.t, self.u = socket.socket(), socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.t.bind(("127.0.0.1", 0))
        self.t.listen(8)
        self.u.bind(("127.0.0.1", 0))
        self.ports = dict(tcp=self.t.getsockname()[1], udp=self.u.getsockname()[1])
        threading.Thread(target=self.tcp, daemon=True).start()
        threading.Thread(target=self.udp, daemon=True).start()

    def tcp(self):
        while True:
            c, _ = self.t.accept()
            c.settimeout(1)
            try:
                self.got.append(c.recv(200))
            except OSError:
                self.got.append(b"connected")
            c.close()

    def udp(self):
        while True:
            self.got.append(self.u.recvfrom(2000)[0])


class Hand:
    """somebody at an Amstrad: the page that is shown, its links, its fields"""

    def __init__(self, r):
        self.r, self.t, self.s = r, "", 0

    def go(self, path):
        began = time.time()
        self.s, d = self.r.get(path)
        self.t, self.took = d.decode("utf-8", "replace"), time.time() - began
        return self.t

    def link(self, words):
        m = re.search(r'<a href="([^"]+)">%s' % re.escape(words), self.t)
        return html.unescape(m[1]) if m else None

    def press(self, words):
        to = self.link(words)
        if not to:
            self.t = "NO LINK %r IN\n" % words + self.t
            return self.t
        return self.go(to)

    def type(self, value, n=0):
        form = re.search(r'<form action="([^"]+)"', self.t)
        fields = re.findall(r'<input type="text" name="(\d+)"', self.t)
        if not form or len(fields) <= n:
            self.t = "NO FIELD %d IN\n" % n + self.t
            return self.t
        return self.go(html.unescape(form[1]) + "?%s=%s" % (fields[n], urllib.parse.quote_plus(value)))

    def words(self):
        return re.sub(r"\s+", " ", html.unescape(re.sub(r"<[^>]+>", " ", self.t)))


def main():
    if not BROWSER:
        print("live: NOT DONE: no Chromium here (BROWSER=/path/to/chrome-headless-shell)")
        return 0
    folder = os.path.join(ROOT, "build", "weblive")
    os.makedirs(folder, exist_ok=True)
    trap = Trap()
    web = Pages(folder, trap.ports)
    S = "s/127.0.0.1:%d" % web.tls
    J, K = "j" + S[1:], "k/127.0.0.1:%d" % web.port
    with Bridge(os.path.join(folder, "bridge"), "--browser", BROWSER, env=dict(Reader__Anywhere="true", Reader__PerMinute="1000")) as site:
        r = reader.Reader(site)
        if os.environ.get("BY_HAND"):
            known = dict(globals(), **locals(), h=Hand(r))
            for line in sys.stdin:                  # (lines of Python: h.go(S + "/shop"), h.press("Tape"), print(h.t))
                exec(line, known)
            return 0
        steps(site, web, trap, r, S, J, K)
    # ---- as it stands on the internet: of this machine only the test's own web, by http
    with Bridge(os.path.join(folder, "bridge"), "--browser", BROWSER, env=dict(Reader__Also__0="127.0.0.1:%d" % web.port, Reader__Also__1="127.0.0.1:%d" % web.tls, Reader__PerMinute="1000", Reader__Tabs="1", Reader__TabMinutes="1")) as site:
        walls(site, web, trap, reader.Reader(site), K)
    with Bridge(os.path.join(folder, "bridge"), "--browser", os.path.join(folder, "none"), env=dict(Reader__Also__0="127.0.0.1:%d" % web.port)) as site:
        h = Hand(reader.Reader(site))
        h.go("h" + K[1:] + "/shop")
        check("a browser that is not there: the page as it comes, and why there is nothing in it", h.s == 200 and "hardly any text" in h.t, (h.s, h.t))
        check("and on wish: said", "does not start" in h.go(K + "/shop"), (h.s, h.t))
    with Bridge(os.path.join(folder, "bridge"), "--browser", "none", env=dict(Reader__Also__0="127.0.0.1:%d" % web.port)) as site:
        h = Hand(reader.Reader(site))
        check("a bridge without a browser", "hardly any text" in h.go("h" + K[1:] + "/shop") and "no browser" in h.go(K + "/shop"), (h.s, h.t))
    return done()


def walls(site, web, trap, r, K):
    h = Hand(r)
    h.go(K + "/wild")
    for _ in range(8):
        if "all tried" in h.t:
            break
        time.sleep(1)
        h.press("Look again")
    w = h.words()
    check("a page that wants to this machine by every way there is", all(x in w for x in ("no fetch", "no name", "no socket", "telephone", "no transport", "no files", "all tried")), (h.s, h.t))
    check("does not get out: nothing has come to those ports", not trap.got, trap.got)
    check("nor to its files", "root:" not in h.t)
    h.go(K + "/away")
    check("one that goes there itself", not trap.got and h.s in (200, 502) and "/away" not in h.words(), (h.s, h.t, trap.got))
    bad = ["127.0.0.1/", "localhost/", "10.0.0.1/", "192.168.1.1/", "169.254.169.254/latest/meta-data", "[::1]/", "[::ffff:127.0.0.1]/", "0.0.0.0/", "2130706433/", "[fd00::1]/", "127.0.0.1:%(tcp)d/" % trap.ports]
    got = [(b, k, h.go(k + "/" + b)[-300:]) for b in bad for k in "jk"]
    check("nor does somebody who asks for them", not trap.got and all("not on the public internet" in t or "usual ports" in t and ":" in b for b, _, t in got), lambda: got)
    h.go("j/127.0.0.1:%d/shop" % web.tls)
    check("a server whose certificate nobody has signed", h.s == 502 and "certificate" in h.t, (h.s, h.t))
    if not os.path.exists("/proc/self"):
        print("NOT DONE: what stands about the browser itself (only Linux has /proc)")
        return
    # what stands about the browser itself
    kids = [p for p in os.listdir("/proc") if p.isdigit() and same(p, site.p.pid)]
    seen = [open("/proc/%s/cmdline" % p).read().split("\0") for p in kids]
    check("the browser runs, in its own sandbox (%d processes)" % len(kids), len(kids) > 2 and not any("--no-sandbox" in c for c in seen), seen)
    check("it opens no port, and knows nothing of the bridge's settings", not listens(kids) and not any("Reader__" in read("/proc/%s/environ" % p) for p in kids), lambda: listens(kids))
    other = Hand(reader.Reader(site, "127.0.0.2"))
    other.go(K + "/plain")
    check("no more of them at once than the bridge wants", other.s == 502 and "Other Amstrads are using" in other.t, (other.s, other.t))
    old, end = h.go(K + "/shop") and h.link("[Show more]"), time.time() + 150
    while other.s != 200 and time.time() < end:
        time.sleep(5)
        other.go(K + "/shop")
    check("a page that nobody does anything in is closed after its time, and the next comes in", other.s == 200, (other.s, other.t))
    h.go(old)
    check("who comes back to it finds the way", h.s == 404 and "closed" in h.t and h.link("Open it again") == "/api/web/%s/shop" % K, (h.s, h.t))
    folders = [c[len("--user-data-dir="):] for s in seen for c in s if c.startswith("--user-data-dir=")]
    site.close()
    time.sleep(1)
    check("when the bridge ends the browser does, and leaves nothing", folders and not any(os.path.exists("/proc/" + p) for p in kids) and not any(os.path.exists(os.path.dirname(f)) for f in folders), (kids, folders))


def read(path):
    try:
        return open(path, errors="replace").read()
    except OSError:
        return ""


def same(p, top):                       # is p a program that `top` has started, or one of those?
    while p and int(p) > 1:
        m = re.search(r"\) \S (\d+)", read("/proc/%s/stat" % p))
        p = m and m[1]
        if p and int(p) == top:
            return True
    return False


def listens(pids):                      # the ports that these processes listen at
    open_ = {l.split()[9]: l.split()[1] for f in ("tcp", "tcp6") for l in read("/proc/net/" + f).split("\n")[1:] if l and l.split()[3] == "0A"}
    out = []
    for p in pids:
        try:
            for fd in os.listdir("/proc/%s/fd" % p):
                m = re.match(r"socket:\[(\d+)\]", os.readlink("/proc/%s/fd/%s" % (p, fd)))
                if m and m[1] in open_:
                    out.append((p, open_[m[1]]))
        except OSError:
            pass
    return out


def done():
    print("live: all ok" if not reader.bad else "live: %d FAILED" % reader.bad)
    return reader.bad != 0


def steps(site, web, trap, r, S, J, K):
    h = Hand(r)
    show = lambda: (h.s, round(h.took, 1), h.t)
    things = lambda: re.findall(r'<li><a href="[^"]+">([^<]+)</a>', h.t)
    paths = lambda: [p for _, p, _ in web.asked]

    # ---- a page that is a program
    h.go(S + "/shop")
    check("a page that comes empty is opened with its programs, unasked", h.s == 200 and "<title>Shop</title>" in h.t and things() == ["Amplifier", "Cable", "Disc"], show)
    print("      (the first page, with the browser's start: %.1f s)" % h.took)
    check("its server was asked for the program and what that asks for, once more for the page", paths() == ["/shop", "/shop", "/shop.js", "/items.json"], paths)
    check("what stands behind a headline is a line of its own", "<h1>All things\n<p>Find: <input" in h.t, show)
    check("what is not shown is not there", "since 1984" not in h.t and "JavaScript" not in h.t, show)
    check("a link of the page: to be opened with its programs, by its own address", h.link("Cable") == "/api/web/%s/shop/item/5" % J, h.link("Cable"))
    before = h.t
    h.press("[Show more]")
    check("a button is pressed", things() == ["Amplifier", "Cable", "Disc", "Joystick", "Ribbon", "Speaker"], show)
    print("      (a press: %.1f s)" % h.took)
    h.press("[About us]")
    check("so is what only its style makes a button; what it uncovers is there", "We are a shop since 1984." in h.t, show)
    h.press("<By name>".replace("<", "&lt;").replace(">", "&gt;"))
    check("a list to choose from is a page of its own", re.findall(r'<p>(\([ o]\)) <a href="[^"]+">([^<]+)</a>', h.t) == [("(o)", "By name"), ("( )", "By price")], show)
    h.press("By price")
    check("and the choice does what it does", things() == ["Cable", "Tape", "Ribbon", "Disc", "Joystick", "Speaker"] and "&lt;By price&gt;" in h.t, show)
    h.type("a")
    check("a field that a program listens to, letter by letter or not", things() == ["Cable", "Tape", "Speaker", "Amplifier"], show)
    check("and it has its value", 'value="a"' in h.t)
    h.type(" ")
    check("a blank empties it", len(things()) == 6 and 'value=""' in h.t, show)
    h.press("[ ]")
    check("a box is ticked", "[x]</a> As a gift" in h.t and "<p>Wrapped" in h.t, show)
    h.press("[Cookies]")
    check("what opens over the page stands before it", re.search(r"Take a cookie\?.*\[No thanks\].*<hr>.*All things", h.t, re.S), show)
    h.press("[No thanks]")
    check("and is gone when it is closed", "cookie?" not in h.t and "All things" in h.t, show)
    h.press("[Window]")
    check("a page that wants another window: where that leads", "It opens another page" in h.t and "/plain?opened" in (h.link("127.0.0.1/plain") or ""), show)
    n = len(web.asked)
    h.press("Tape")
    check("a link that the program follows itself: the page is not loaded anew", "<h1>Tape" in h.t and "Price 3 EUR" in h.t and len(web.asked) == n, lambda: (paths()[n:], show()))
    h.press("[Add to basket]")
    h.press("[Add to basket]")
    check("so it keeps what it knew", "<p>Basket: 2" in h.t, show)
    h.press("[Ask]")
    check("what it says in a box of the browser's is said", "** Only 3 left" in h.t, show)
    h.press("[Delete]")
    check("what it asks there is answered with no", "** Really? (The PC has answered no.)" in h.t and "[Kept]" in h.t, show)
    h.press("Home")
    check("back by its own link", "All things" in h.t and "Basket: 2" in h.t and len(web.asked) == n, show)

    # ---- the same address again, old ones, others'
    add = h.press("Tape") and h.link("[Add to basket]")
    h.go(add)
    h.go(add)
    check("an address that is loaded again presses once", "Basket: 3" in h.t, show)
    h.t = before
    h.press("[Cookies]")
    check("what is not in the page any more: said, and how it stands now", "not in the page any more" in h.t and "<h1>Tape" in h.t, show)
    other = Hand(reader.Reader(site, "127.0.0.2"))
    other.go(add)
    check("somebody else's page is not to be had", other.s == 404 and "closed" in other.t and "Tape" not in other.t and "Open it again" not in other.t, (other.s, other.t))
    n = [t for t in re.findall(r"ticks|Ticks", h.press("Home"))]
    h.press("[Ticks]")
    one = int(re.search(r"ticks (\d+)", h.t)[1])
    time.sleep(4)
    h.press("[ticks")
    two = int(re.search(r"ticks (\d+)", h.t)[1])
    check("nothing runs in it while nobody does anything there (%d tenths of a second in more than 40)" % (two - one), two - one < 30, show)

    a = int(re.search(r"ticks (\d+)", h.t)[1])
    h.press("Look again")
    h.press("[ticks")
    b = int(re.search(r"ticks (\d+)", h.t)[1])
    check("on wish the page goes on for a moment (%d tenths)" % (b - a), 10 <= b - a < 60, show)

    # ---- a form that sends with POST
    h.go(J + "/form")
    check("a form, with what stands in it", h.s == 200 and "Letter to us" in h.t and 'value="Athens"' in h.t and "(o)</a> Slow" in h.t and "[Send it]" in h.t, show)
    check("no field for a password", "a password: none is sent from here" in h.t and len(re.findall("<input type", h.t)) == 3, show)
    h.type("Μαρία & co")
    check("a field of several is filled in, and only the form comes back", "Under the form" not in h.t and "\u039c\u03b1\u03c1\u03af\u03b1 &amp; co" in h.t and h.link("All of the page"), show)
    h.press("( )")
    h.press("&lt;A question&gt;")
    h.press("Praise")
    h.type("Good work + more", 2)
    h.press("[Send it]")
    sent = [urllib.parse.parse_qs(b, True) for m, p, b in web.asked if m == "POST"]
    check("it is sent as it was filled in", sent == [dict(who=["Μαρία & co"], town=["Athens"], kind=["p"], r=["1"], words=["Good work + more"], pw=[""])] and "<h1>We have it" in h.t, lambda: (sent, show()))

    # ---- its picture, its drawings
    h.go(J + "/draw")
    src = html.unescape(re.search(r'<img src="([^"]+)" alt="drawing"', h.t)[1])
    s, d = r.get(src)
    m, p, _ = reader.pens(d)
    check("a drawing is a picture: white, black, white", s == 200 and m == 1 and all([l[int(len(l) * x)] for x in (.15, .5, .85)] == [1, 0, 1] or [l[int(len(l) * x)] for x in (.15, .5, .85)] == [0, 1, 0] for l in p[5:40]), lambda: (s, p[20]))
    look = html.unescape(re.search(r'<a href="([^"]+)">How it looks', h.t)[1])
    s, d = r.get(look)
    check("and so is the page as it looks", look.startswith("/api/web/il-") and s == 200 and len(reader.pens(d)[1]) == 133, (look, s, d[:4]))
    # nearer: the drawing's left third is white, its middle black
    def near(path, z, x, y):
        s, d = r.get(path, " 1 56 25 0 15 2 %d %d %d" % (z, x, y))
        return reader.pens(d[:-9])[1], (d[-9],) + struct.unpack("<4h", d[-8:]), len(d)
    dark = lambda rows: [round(sum(l[int(len(l) * x)] in (1,) for l in rows) / len(rows), 1) for x in (.1, .5, .9)]
    p, v, _ = near(src, 0, 512, 0)
    q, w, _ = near(src, 2, 0, 0)
    m, u, _ = near(src, 2, 512, 256)
    check("nearer, a part of a drawing: which one it was stands behind its lines", v == (0, 512, 256, 1024, 512) and w[0] == 2 and w[1] == w[3] // 2 and u[1:3] == (512, 256) and dark(q) == [0, 0, 0] and dark(m) == [1, 1, 1], lambda: (v, w, u, dark(q), dark(m)))
    h.go(J + "/long")
    look = html.unescape(re.search(r'<a href="([^"]+)">How it looks', h.t)[1])
    p, v, n = near(look, 0, 512, 0)
    q, w, k = near(look, 2, 512, 20000)
    z, u, _ = near(look, 9, 512, 32000)
    check("a page as it looks, all of its width first; nearer, and as far down as it goes (%d bytes)" % k, v == (0, 512, 384, 1024, 768) and w[0] == 2 and 300 < w[3] < 340 and w[2] > 3000 and len(q) == 133 and u[0] == 4 and u[2] >= w[2], lambda: (v, w, u))

    # ---- long ones
    h.go(J + "/long")
    parts = int(re.search(r"\(1 of (\d+)\)", h.t)[1])
    while h.link("Next part"):
        h.press("Next part")
    check("a long page in parts (%d), the last with the button" % parts, parts > 2 and "[Show what readers say]" in h.t, show)
    h.press("[Show what readers say]")
    check("after a press the page begins shortly above it, and goes on there", 0 < h.t.find("<stay><a") < 2500 and h.t.find("<stay>") < h.t.find("What readers say") and h.link("What stands above"), show)
    old = h.t
    h.press("Look again")
    check("nothing is new: the same part, and Web stays at its end", "<stay><a" in h.t and h.t.rfind("<stay>") > h.t.find("What readers say") > 0 and h.link("Look again") and "What stands above" in h.t, show)
    h.t = old
    h.press("What stands above")
    check("and the rest is there", "Paragraph 108" in h.t and "<stay>" not in h.t, show)
    h.go(J + "/scroll")
    while h.link("Next part"):
        h.press("Next part")
    last = lambda: max(map(int, re.findall(r"Entry (\d+)", h.t)), default=0)
    n = last()
    h.press("Is there more?")
    check("a page that grows when one looks further down (%d, %d)" % (n, last()), n == 30 and last() == 60 and "<here><p>Entry 31 " in h.t, show)

    # ---- where one goes on
    h.go(J + "/place")
    check("the text of a program in lines, however the page makes them", h.t.count("<pre>one\n  two\n\nthree</pre>") == 3, show)
    check("a box whose label is only for those who see says what it is called; an empty list is none", h.link("[ ] Main menu") and "<ul>" not in h.t, show)
    maps = re.findall(r'<img src="([^"]+)" alt="Map of it"', h.t)
    s, d = r.get(html.unescape(maps[0]))
    rows = reader.pens(d)[1]
    check("a map in pieces is one picture, pictures in a row are not", len(maps) == 1 and h.t.count("<img") == 6 and s == 200 and len({rows[y][int(len(rows[0]) * x)] for y in (20, len(rows) - 20) for x in (.2, .8)}) > 1, lambda: (maps, show()))
    h.press("[Closer]")
    check("what is pressed stays where it was", re.search(r"<stay><a [^>]+>\[Closer 1\]", h.t), show)
    h.press("[Next]")
    check("the next ten of a list begin above what was pressed for them", re.search(r"<here><p>Thing 11\n", h.t) and "<stay>" not in h.t, show)
    h.press("[Remake]")
    check("a button that the page makes anew is known again", re.search(r"<stay><a [^>]+>\[Remake\]", h.t) and "made 1" in h.t, show)
    h.press("[Go away]")
    check("one that is gone: where it was", re.search(r"<here>.*\n.*\n<p>The end", h.t) and "[Go away]" not in h.t, show)
    h.press("[Say]")
    check("what the page says is said there", re.search(r"<here><p>\*\* Hello\n.*\[Say\]", h.t), show)
    h.press("Other")
    check("another page of the program's: its text, not its menu", re.search(r"<here><h1>The other", h.t) and "Thing" not in h.t, show)

    # ---- whatever else pages do
    h.go(J + "/odd")
    check("a page that never rests: seen after some seconds all the same (%.1f)" % h.took, h.s == 200 and h.took < 8, show)
    check("parts with a shadow, frames, what is folded, tabs, a picture in the page itself", all(x in h.words() for x in ("From a part: somebody", "[In the shadow]", "Words in a frame", "+ More of it", "* First")) and 'alt="inside"' in h.t, show)
    check("not what is hidden, hidden from readers, or does not work now", not any(x in h.words() for x in ("Not said", "Not seen", "folded away", "[Not now]")), show)
    said = lambda what: what in h.words()
    for words, what in (("[In the shadow]", "shadow pressed"), ("[Pointer]", "pointer down"), ("Disc 720K", "row two"), ("[ ] Drawn box", "box true"), ("[Second]", "second tab"), ("[Count]", "[2]"), ("+ More of it", "What was folded away.")):
        h.press(words)
        check("pressed: %s" % words, said(what), show)
    check("the box is ticked", h.link("[x] Drawn box"), show)
    card = re.search(r"A card.*?link</a> in it\..*?<a href=\"([^\"]+)\">\[Open\]", h.t, re.S)
    check("a card with a link in it: both", card and (h.go(card[1]), said("card"))[1], show)
    h.type("hello there")
    check("a field that is none", said("message: hello there") and 'value="hello there"' in h.t, show)

    # ---- cookies are the visit's
    seen = [re.search(r"number (\d+)", h.go(K + "/visits"))[1] for _ in range(3)]
    seen += [re.search(r"number (\d+)", other.go(K + "/visits"))[1]]
    check("a visit's cookies stay for the visit, and are its own", seen == ["1", "2", "3", "1"], seen)

    # ---- pages that need none, pages that go wrong
    n = len(web.asked)
    h.go(S + "/plain")
    check("a page that has its text in it is not opened in the browser", "Words that stand" in h.t and len(web.asked) == n + 1 and not h.link("With its programs"), show)
    h.go(S + "/long")
    while h.link("Next part"):
        h.press("Next part")
    check("one that has programs as well: on wish", h.link("With its programs") == "/api/web/%s/long" % J, show)
    h.go(J + "/none")
    check("a page that is not there", h.s == 404 and "do not have that page" in h.t, show)
    h.go("k/127.0.0.1:1/")
    check("a server that does not answer", h.s == 502 and "does not answer" in h.t, show)
    h.go(J + "/loop")
    h.press("[Go round]")
    check("a program without an end: given up in time", h.s == 502 and "too long" in h.t and h.took < 29, show)
    h.go(J + "/shop")
    check("and the next page comes", h.s == 200 and "All things" in h.t, show)
    # what the browser itself wants from outside would have come through the gate as well
    agent = [x["User-Agent"] for m, p, x in web.asked if p == "/shop.js"][0]
    check("the page's server hears whose browser it is", "Chrome/" in agent and "LinCPC" in agent, agent)
    log = site.said()
    check("nothing went wrong inside, and nobody can read there what was read", "fail:" not in log and "Exception" not in log and "/shop" not in log and str(web.tls) not in log, log[-2500:])


if __name__ == "__main__":
    sys.exit(main())
