#!/usr/bin/env python3
"""Web through the bridge (plan items 228 and 253): LinCPC in 1984 with its M4 Board, the bridge on this PC, and in the
place of the web the server of tests/reader.py, over https.

    python3 tests/deskweb.py /path/to/1984      (the 1985 fork's Windows build; EMU1984=...)
    BY_HAND=1 python3 tests/deskweb.py ...      the rig waits for lines of Python in build/webdeskweb/cmd
    BROWSER=/path/to/chrome-headless-shell      (or one that is installed) pages that JavaScript makes as well (item 241)

The pictures of its steps: build/webdeskweb/desk-*.png.
"""
import base64, os, shutil, struct, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import live, maps, mcp, reader
from deskcomm import Desk, by_hand
from rig1984 import ROOT, Rig, address, check, done, emulator
from webrig import Bridge

SCRIPT = """cp /mnt/mcp.cnf /etc/mcp.conf
cpk -y -s /mnt/repo/0.9.0 install mcp desk deskweb
cp /mnt/mcp.cnf /etc/mcp.conf
bridge
bridge 127.0.0.1:9
bridge %s:%d
cat /etc/bridge
echo == page
deskweb -dump https://127.0.0.1:%d/ https://127.0.0.1:%d/greek1
echo == end
rm /tmp/web/c0 /tmp/web/c1 /tmp/web/index
cp /mnt/web.app /usr/share/desk/apps/web
service mcp start
"""


def main():
    emu = emulator("deskweb")
    folder = os.path.join(ROOT, "build", "webdeskweb")
    os.makedirs(folder, exist_ok=True)
    web = reader.Web(folder)
    env = dict(Reader__Anywhere="true")
    js = live.SHOP_JS.replace("find = this.value;", "find = this.value; fetch('/did?find=' + find);").replace("shown += 3;", "shown += 3; fetch('/did?more');")
    assert js.count("/did?") == 2
    web.files.update({"/shop": ("text/html", live.SHOP.encode()), "/shop.js": ("text/javascript", js.encode()), "/items.json": ("application/json", live.json.dumps(live.ITEMS).encode()),
                      "/both": ("text/html", b"<title>Both</title><h1>Both</h1><p>" + b"Words of the page itself. " * 20 + b"<p id=p></p><script>p.textContent = 'And of its program.'; fetch('/did?ran')</script>"),
                      "/far": ("text/html", b"<title>Far down</title>" + b"".join(b"<p>Paragraph %d." % i for i in range(1, 31)) + b"<p><button onclick=\"this.textContent = 'Pressed ' + ++n; fetch('/did?n=' + n)\">Press</button>"
                               + b"".join(b"<p>Behind it %d." % i for i in range(1, 31)) + b"<script>let n = 0</script>")})
    if os.environ.get("AGENT"):
        env["Reader__Agent"] = os.environ["AGENT"]
    with Bridge(os.path.join(folder, "bridge"), "--lan", "--browser", live.BROWSER or "none", env=env) as site, \
            Rig(emu, "dweb", "mount /mnt\nmount /usr\nchmod 755 /usr/bin/cpk\nHOME=/root\nsh /mnt/T.SH >/tmp/out\ncp /tmp/out /mnt/OUT.TXT\n") as rig:
        shutil.copytree(os.path.join(ROOT, "dist", "repo", "0.9.0"), rig.path("repo/0.9.0"))
        rig.put("usr/bin/cpk", open(os.path.join(ROOT, "build", "cpk", "CPK"), "rb").read())
        rig.put("mcp.cnf", "# the test's\ntoken %s\nport 8000\n" % mcp.TOKEN)
        rig.put("web.app", "Web\n/usr/bin/deskweb https://127.0.0.1:%d/\nweb\nInternet\n" % web.tls)     # (nothing is asked of FrogFind)
        rig.put("T.SH", SCRIPT % (address(), site.port, web.tls, web.tls))
        rig.boot(more="symbiface_mouse=true\n", frames=200000)
        tun = mcp.Tunnel(rig.work, 8000)
        try:
            c = mcp.Client(tun.port, timeout=90)
            if not check("the packages are installed", rig.wait("OUT", 900), os.listdir(rig.sd)):
                return done("deskweb")
            out = rig.read("OUT")
            page = out.split("== page")[-1]
            check("bridge: none is set; one that nobody is at is not taken; the one that is there", "No bridge is set" in out and "Nobody answers at http://127.0.0.1:9" in out and "It is not set" in out
                  and "LinCPC Bridge 2.1 at http://%s:%d" % (address(), site.port) in out and "use it from now on" in out and "\nhttp://%s:%d\n" % (address(), site.port) in out, out[-1500:])
            check("a page over https, in Web's lines", "A headline" in page and "The first paragraph - with \"quotes\"" in page and "deskweb:" not in page, page)
            check("the web had one request for each page", [p for p, _ in web.asked] == ["/", "/greek1"], web.asked)
            for _ in range(60):
                try:
                    if "login:" in mcp.text(c.tool("read_screen")):
                        break
                except Exception:
                    pass
                time.sleep(3)
            for s, wait in (("root\n", 2), ("lincpc\n", 4), ("startx\n", 15)):
                c.tool("type_text", text=s)
                time.sleep(wait)
            d = Desk(c, folder)
            d.still()
            if os.environ.get("BY_HAND"):
                by_hand(d, site=site, web=web, rig=rig, mcp=mcp, reader=reader)
            else:
                steps(d, site, web, rig)
        finally:
            tun.close()
        log = site.said()
        check("nothing went wrong in the bridge", "fail:" not in log and "Exception" not in log, log[-1500:])
    return done("deskweb")


def steps(d, site, web, rig):
    c = d.c
    press = lambda x, y: lambda: c.tool("click", x=x, y=y)
    ours = reader.Reader(site)         # (the same pictures, asked for from here)

    def menu(y, y2):                    # LinCPC, a group, a program
        d.other(press(30, 390))
        d.other(press(60, y), 10)
        d.other(press(280, y2), 60)

    def part(z, x, y, mode=1, cols=56):
        """the bridge's picture, or that part of it, and which it was"""
        s, b = ours.get("is/127.0.0.1:%d/middle.png" % web.tls, " %d %d 25 0 15 2 %d %d %d" % (mode, cols, z, x, y))
        return b[:-9], struct.unpack("<B4h", b[-9:])

    def shows(mode, cols, secs=60, at=(0, 512, 0)):
        """the bridge's picture stands in the window, dot by dot: "" or what is wrong"""
        _, want, _ = reader.pens(part(*at, mode, cols)[0])
        n, per, end, best = {0: 4, 1: 2, 2: 1}[mode], {0: 2, 1: 4, 2: 8}[mode], time.time() + secs, (1 << 30,)
        while time.time() < end:
            p = [l[::n] for l in mcp.picture(base64.b64decode(c.tool("screenshot")["content"][1]["data"]))[::2]]
            for y in range(20, 80):
                for x in range(0, 24 * per, per):
                    ink, wrong = {}, 0
                    for k in range(0, len(want), 9):
                        for i in range(0, len(want[0]), 5):
                            wrong += p[y + k][x + i] != ink.setdefault(want[k][i], p[y + k][x + i]) if y + k < 157 else 0
                        if wrong > 20:
                            break
                    if wrong < best[0]:
                        best = (wrong, x, y)
                    if not wrong and len(ink) > 2:
                        high = min(len(want), 157 - y)          # (what the window has room for)
                        bad = sum(p[y + k][x + i] != ink.get(v, p[y + k][x + i]) for k in range(high) for i, v in enumerate(want[k]))
                        return "%d dots wrong at %d, %d" % (bad, x, y) if bad else ""
        return "not there: %r" % (best,)

    asked = lambda: [p for p, _ in web.asked]
    def goto(path):
        d.type("g")
        time.sleep(3)
        for _ in range(7):              # (http:// stands there)
            c.tool("press_key", key="del")
        d.type("https://127.0.0.1:%d%s\n" % (web.tls, path))
        time.sleep(6)
        d.still()

    del web.asked[:]
    menu(323, 327)
    d.still()
    d.shot("page")
    check("the page is fetched again, by the bridge", asked() == ["/"], asked)
    for key in ("space", "space", "-", "down", "down", "down", "down"):         # (its links: link, another, [A view], the field)
        c.tool("press_key", key=key)
        time.sleep(3)
        d.still()
    d.type("\n")
    time.sleep(3)
    d.type("a b\n")
    time.sleep(6)
    d.still()
    d.shot("form")
    check("a form of the page is sent through the bridge", "/find?q=a+b&h=7" in asked(), asked)
    if live.BROWSER:
        goto("/shop")
        d.shot("shop")
        check("a page that JavaScript makes: the bridge opens it with its programs", asked()[-2:] == ["/shop.js", "/items.json"], asked)
        keys = lambda n: [(c.tool("press_key", key="down"), time.sleep(1.5)) for _ in range(n)]
        keys(1)                         # (its links: Home, the field, the order, the box, three things, [Show more])
        d.type("\n")
        time.sleep(3)
        d.type("a\n")
        time.sleep(8)
        d.still()
        d.shot("typed")
        check("what is typed here is typed there", asked()[-1] == "/did?find=a", asked)
        keys(6)                         # (the field is still chosen)
        d.shot("chosen")
        d.type("\n")
        time.sleep(8)
        d.still()
        d.shot("pressed")
        check("and a button is pressed there", asked()[-1] == "/did?more", asked)
        goto("/both")
        check("a page with text of its own is not opened that way", asked()[-1] == "/both", asked)
        d.type("j")
        time.sleep(8)
        d.still()
        d.shot("both")
        check("on wish it is (j)", asked()[-1] == "/did?ran", asked)
        goto("/far")
        d.type("j")
        time.sleep(8)
        d.still()
        for n in range(20):             # (down the page until the button is chosen)
            keys(1)
            d.type("\n")
            time.sleep(4)
            d.still()
            if asked()[-1] == "/did?n=1":
                break
        d.shot("far1")
        d.type("\n")
        time.sleep(6)
        d.still()
        d.shot("far2")
        check("after a press Web stays where it was: RETURN presses the same button again", n > 1 and asked()[-1] == "/did?n=2", (n, asked()))
    else:
        print("NOT DONE: pages that JavaScript makes (BROWSER=)")
    goto("/view")
    d.type("\n")                        # (its first link: the picture)
    time.sleep(5)
    d.still()
    r = shows(1, 56)
    d.shot("picture")
    check("a PNG picture of an https page, dot by dot what the bridge makes of it for Mode 1", not r, r)
    d.type("+")                         # (plan item 242)
    time.sleep(5)
    d.still()
    at = part(1, *part(0, 512, 0)[1][1:3])[1]
    r = shows(1, 56, at=at[:3])
    d.shot("nearer")
    check("+: the middle of it, twice as near", not r and at[0] == 1, (r, at))
    c.tool("press_key", key="right")
    time.sleep(6)
    d.still()
    at = part(1, at[1] + at[3] // 2, at[2])[1]
    r = shows(1, 56, at=at[:3])
    d.shot("right")
    check("the cursor keys move about in it", not r and at[1] > 512, (r, at))
    d.type("--")
    time.sleep(6)
    d.still()
    r = shows(1, 56)
    check("- and it is all there again", not r, r)
    c.tool("press_key", key="esc")
    time.sleep(2)
    menu(343, 327)                      # System, Settings: Mode 0
    time.sleep(6)
    d.still()
    d.shot("settings")
    for x, y in ((280, 215), (374, 271), (592, 42)):
        press(x, y)()
        time.sleep(5)
    d.still()
    goto("/view")
    d.type("\n")
    time.sleep(5)
    d.still()
    r = shows(0, 35)
    d.shot("mode0")
    check("and for Mode 0, in sixteen colours", not r, r)


if __name__ == "__main__":
    sys.exit(main())
