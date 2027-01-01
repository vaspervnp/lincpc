#!/usr/bin/env python3
"""Community on the desktop (plan item 209): LinCPC in 1984 with its M4 Board, and the web site on this PC.
LinCPC's own MCP server (sdk/mcp) moves the mouse, types and takes the pictures; what came of it is
asked of the site and looked for on the SD card. The packages come with cpk, as a user installs them.

    python3 tests/deskcomm.py /path/to/1984      (the 1985 fork's Windows build; EMU1984=...)

The pictures of its steps: build/webdesk/desk-*.png.
"""
import base64, os, shutil, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mcp, web
from rig1984 import ROOT, Rig, address, check, done, emulator
from webrig import Amstrad, Browser, Site

SCRIPT = """cp /mnt/mcp.cnf /etc/mcp.conf
cpk -y -s /mnt/repo/0.9.0 install mcp desk community deskcommunity
cp /mnt/mcp.cnf /etc/mcp.conf
echo http://%s:%d >/etc/community
cp /mnt/ISLAND.MUS /root/island.mus
echo 77 >/root/.snake
service mcp start
"""
TITLES = [("source", "Queens on a board"), ("picture", "The harbour of Chania"), ("program", "A clock with hands"), ("music", "Dawn"),
          ("source", "Primes, the sieve"), ("program", "Tetris for two"), ("picture", "Ο Ψηλορείτης το χειμώνα"), ("source", "A mandelbrot in Mode 2"),
          ("program", "Hangman, 400 words"), ("source", "Word count"), ("picture", "Cat on a keyboard"), ("program", "Typing tutor"),
          ("music", "Waltz for three voices"), ("source", "Life, the game of cells"), ("program", "Phone book"), ("picture", "My desk, 1987")]
COL, LINE = 8, 2                        # Mode 1 on the 640 x 400 of a picture: a column of the desktop, a line


class Desk:
    """the window of Community: its places as sdk/community/deskcomm.cpp gives them"""
    def __init__(self, client, folder):
        self.c, self.folder, self.n = client, folder, 0
        self.ox, self.oy = 4, 4 + 10    # the window's place, and its title bar

    def shot(self, name):
        d = base64.b64decode(self.c.tool("screenshot")["content"][1]["data"])
        self.n += 1
        open(os.path.join(self.folder, "desk-%02d-%s.png" % (self.n, name)), "wb").write(d)
        return mcp.picture(d)

    def click(self, x, y, win=None):
        ox, oy = win or (self.ox, self.oy)
        self.c.tool("click", x=(ox + x) * COL + 4, y=(oy + y) * LINE + 2)

    def type(self, text):
        self.c.tool("type_text", text=text)

    def look(self):
        """the picture without the clock and the pointer's surroundings: what a step changes"""
        p = mcp.picture(base64.b64decode(self.c.tool("screenshot")["content"][1]["data"]))
        return [bytes(sum(l[:580], ())) if isinstance(l[0], tuple) else bytes(l[:580]) for l in p[:398]]

    def still(self, secs=60):
        """until the picture stays as it is (the pointer an hourglass, a list on its way)"""
        last, end = None, time.time() + secs
        while time.time() < end:
            p = self.look()
            if p == last:
                return p
            last = p
            time.sleep(1)
        return last

    def other(self, do, lines=20, secs=90):
        """do(), and wait until that many lines of the picture are not what they were, and stay so"""
        old, end = self.look(), time.time() + secs
        do()
        while time.time() < end:
            time.sleep(1)
            if sum(a != b for a, b in zip(old, self.look())) >= lines:
                self.still()
                return True
        return False


def main():
    emu = emulator("deskcomm")
    folder = os.path.join(ROOT, "build", "webdesk")
    with Site(folder, host="0.0.0.0") as site, Rig(emu, "dcom", "mount /mnt\nmount /usr\nchmod 755 /usr/bin/cpk\nsh /mnt/T.SH >/tmp/out\ncp /tmp/out /mnt/OUT.TXT\n") as rig:
        b = Browser(site)
        b.join("maria", "a long password")
        k = Amstrad(site)
        other = Browser(site)
        other.join("nikos", "nikos password")
        k.login(other.code())
        third = Browser(site)
        third.join("eleni", "eleni password")
        m = Amstrad(site)
        m.login(third.code())
        inks = [25, 0, 15, 2] + [0] * 12
        k.send("picture", "sun.scr", "Sunset at Matala", "The sea is on fire, and nobody has called the fire brigade. Seen from the caves.",
               web.screen(1, inks, lambda x, y: (x // 9 + y // 7) % 4))
        k.send("source", "hello.c", "Γειά σου κόσμε", "Ένα πρώτο πρόγραμμα", b'int main() { return 0; }\n')
        for i, (kind, title) in enumerate(TITLES):
            data = dict(source=b"x\n" * 700 * (i + 1), program=b"\0" * 1500 * (i + 3), picture=web.screen(1, inks, lambda x, y: x * y % 4), music=
                        open(os.path.join(ROOT, "build", "dawn.mus"), "rb").read())[kind]
            (k if i % 3 else m).send(kind, "w%d%s" % (i, dict(source=".c", program="", picture=".scr", music=".mus")[kind]), title, "", data)
        k.signed("/api/scores", b"snake 510\nvrouves 9000\n")
        shutil.copytree(os.path.join(ROOT, "dist", "repo", "0.9.0"), rig.path("repo/0.9.0"))
        rig.put("usr/bin/cpk", open(os.path.join(ROOT, "build", "cpk", "CPK"), "rb").read())
        rig.put("mcp.cnf", "# the test's\ntoken %s\nport 8000\n" % mcp.TOKEN)
        rig.put("ISLAND.MUS", open(os.path.join(ROOT, "build", "island.mus"), "rb").read())
        rig.put("T.SH", SCRIPT % (address(), site.port))
        rig.boot(more="symbiface_mouse=true\n", frames=200000)
        tun = mcp.Tunnel(rig.work, 8000)
        try:
            c = mcp.Client(tun.port, timeout=90)
            if not check("the packages are installed", rig.wait("OUT", 900), os.listdir(rig.sd)):
                return done("deskcomm")
            print("  " + rig.read("OUT").strip().replace("\n", "\n  ")[-900:])
            for _ in range(60):
                try:
                    if "login:" in mcp.text(c.tool("read_screen")):
                        break
                except Exception:
                    pass
                time.sleep(3)
            c.tool("type_text", text="root\n")
            time.sleep(2)
            c.tool("type_text", text="lincpc\n")
            time.sleep(4)
            c.tool("type_text", text="startx\n")
            time.sleep(15)
            d = Desk(c, folder)
            d.still()
            d.shot("desktop")
            steps(d, site, b, k, rig)
        finally:
            tun.close()
        log = open(os.path.join(folder, "site.log")).read()
        check("nothing went wrong on the site", "fail:" not in log and "Exception" not in log, log[-1500:])
    return done("deskcomm")


def by_hand(d, **ns):
    """for whoever writes the steps: the rig waits, lines of Python come from build/webdesk/cmd"""
    ns.update(d=d, time=time, os=os)
    cmd = os.path.join(d.folder, "cmd")
    while True:
        if os.path.exists(cmd):
            t = open(cmd).read()
            os.unlink(cmd)
            if t.strip() == "end":
                return
            try:
                exec(t, ns)
                r = str(ns.get("r", ""))
            except Exception as e:
                r = repr(e)
            open(cmd + ".out", "w").write(r + "\n")
        time.sleep(.3)


def steps(d, site, b, k, rig):
    if os.environ.get("BY_HAND"):
        return by_hand(d, site=site, b=b, k=k, rig=rig)
    at = lambda x, y: d.c.tool("click", x=x, y=y)
    SHOW, FIND, GET, SEND, LOG, OLDER = (8, 4), (21, 4), (31, 4), (41, 4), (52, 4), (62, 4)
    row = lambda n: (20, 14 + 7 * n + 3)
    yes = lambda lines: ((20 + 9) * COL, (50 + 10 + 14 + 9 * lines) * LINE)     # a question's buttons
    no = lambda lines: ((20 + 29) * COL, (50 + 10 + 14 + 9 * lines) * LINE)

    def works():
        return [l.split("\t") for l in k.ask("/api/works?user=maria")[1].decode().split("\n")[:-2]]

    def until(f, secs=90):
        end = time.time() + secs
        while not f() and time.time() < end:
            time.sleep(1)
        d.still()

    click = lambda where: lambda: d.click(*where)
    press = lambda where: lambda: at(*where)
    typed = lambda s: lambda: d.type(s)
    d.other(press((30, 390)))               # LinCPC, Internet, Community
    d.other(press((60, 323)), 10)
    ok = d.other(press((280, 323)), 200)
    d.shot("list")
    check("it opens from the start menu, with mcpd (20 pages) and the desktop (86) there", ok)
    d.other(click(LOG))
    d.type(b.code().lower() + "\n")
    until(lambda: "last seen" in b.go("/mine").plain())
    d.shot("logged-in")
    check("logged in with the site's code", "last seen" in b.go("/mine").plain(), b.plain())
    d.other(click(OLDER), 60)
    d.other(click(row(2)), 7)
    d.shot("chosen")
    d.other(click(GET), 60)
    d.shot("save-as")
    d.type("\n")
    until(lambda: "\t1\n" in k.ask("/api/works/1")[1].decode())
    time.sleep(5)
    d.still()
    d.shot("it-is-here")
    check("a picture fetched", "\t1\n" in k.ask("/api/works/1")[1].decode(), k.ask("/api/works/1"))
    d.other(press(no(2)))
    d.other(click(SEND), 60)
    d.other(typed("island.mus\n"), 60)
    d.type("The island\n")
    time.sleep(8)                           # (the next question's window is as the one before)
    d.still()
    d.other(typed("Three voices\n"))
    d.shot("public")
    check("nothing is sent before the yes", works() == [], works())
    at(*yes(5))
    until(works)
    time.sleep(8)
    d.still()
    d.shot("sent")
    song = open(rig.path("ISLAND.MUS"), "rb").read()
    w = works()
    check("a song sent: its kind, title, text, bytes", len(w) == 1 and w[0][1] == "music" and w[0][4:] == ["island.mus", "The island"]
          and k.ask("/api/works/%s/file" % w[0][0])[1][:len(song)] == song and "Three voices" in k.ask("/api/works/" + w[0][0])[1].decode(), w)
    d.other(click(SEND), 60)                # the picture that was fetched goes back under another title: the bytes are the same
    d.other(typed("sun.scr\n"), 60)
    d.type("Again\n")
    time.sleep(8)
    d.still()
    d.other(typed("\n"))
    at(*yes(5))
    until(lambda: len(works()) == 2)
    time.sleep(8)
    d.still()
    w = works()
    check("the picture that was fetched, sent on: byte for byte", len(w) == 2 and k.ask("/api/works/%s/file" % w[0][0])[1][:16384] == k.ask("/api/works/1/file")[1], w)
    for _ in range(6):                      # (All, four kinds, the rooms, the scores)
        d.other(click(SHOW), 5)
    d.other(click(GET))                     # (it says Send mine now)
    at(*yes(3))
    until(lambda: "77\tmaria" in k.ask("/api/scores/snake")[1].decode())
    time.sleep(6)
    d.still()
    d.shot("scores")
    check("the games' best", "77\tmaria" in k.ask("/api/scores/snake")[1].decode(), k.ask("/api/scores/snake"))
    d.other(click(row(1)))
    d.shot("table")
    d.other(click(LOG))
    at(*yes(2))
    until(lambda: "last seen" not in b.go("/mine").plain())
    d.shot("logged-out")
    check("logged out, there too", "last seen" not in b.go("/mine").plain(), b.plain())
    d.c.tool("press_key", key="ctrl+f2")
    time.sleep(2)
    for t, wait in (("root\n", 3), ("lincpc\n", 5), ("clear; ls -a /root; ls -l /root/sun.scr\n", 5)):
        d.type(t)
        time.sleep(wait)
    said = mcp.text(d.c.tool("read_screen"))
    check("the picture is in the home directory, the login is not", "sun.scr" in said and ".community" not in said, said)


if __name__ == "__main__":
    sys.exit(main())
