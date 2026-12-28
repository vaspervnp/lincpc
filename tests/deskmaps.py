#!/usr/bin/env python3
"""Maps on the desktop (plan item 225): LinCPC in 1984 with its M4 Board, the web site on this PC, and in the place of
OpenStreetMap a server of the test (tests/maps.py) with tiles made for it. LinCPC's own MCP server (sdk/mcp) moves
the mouse, types and takes the pictures; what the window shows is laid beside what the site gives for that place.

    python3 tests/deskmaps.py /path/to/1984      (the 1985 fork's Windows build; EMU1984=...)
    LIVE=1 python3 tests/deskmaps.py ...         with the real map, for looking at it (AGENT="who asks")

The pictures of its steps: build/webmaps/desk-*.png.
"""
import base64, os, shutil, sys, threading, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import maps, mcp
from deskcomm import Desk, by_hand
from rig1984 import ROOT, Rig, address, check, done, emulator
from webrig import Site

SCRIPT = """cp /mnt/mcp.cnf /etc/mcp.conf
cpk -y -s /mnt/repo/0.9.0 install mcp desk deskmaps
cp /mnt/mcp.cnf /etc/mcp.conf
echo http://%s:%d >/etc/community
service mcp start
"""


def main():
    emu = emulator("deskmaps")
    folder = os.path.join(ROOT, "build", "webmaps")
    osm = maps.Osm()
    env = dict(Map__Agent=os.environ["AGENT"], Map__Search=osm.url + "/search") if os.environ.get("LIVE") else osm.settings()
    with osm, Site(folder, host="0.0.0.0", env=env) as site, \
            Rig(emu, "maps", "mount /mnt\nmount /usr\nchmod 755 /usr/bin/cpk\nsh /mnt/T.SH >/tmp/out\ncp /tmp/out /mnt/OUT.TXT\n") as rig:
        shutil.copytree(os.path.join(ROOT, "dist", "repo", "0.9.0"), rig.path("repo/0.9.0"))
        rig.put("usr/bin/cpk", open(os.path.join(ROOT, "build", "cpk", "CPK"), "rb").read())
        rig.put("mcp.cnf", "# the test's\ntoken %s\nport 8000\n" % mcp.TOKEN)
        rig.put("T.SH", SCRIPT % (address(), site.port))
        rig.boot(more="symbiface_mouse=true\n", frames=200000)
        tun = mcp.Tunnel(rig.work, 8000)
        try:
            c = mcp.Client(tun.port, timeout=90)
            if not check("the packages are installed", rig.wait("OUT", 900), os.listdir(rig.sd)):
                return done("deskmaps")
            print("  " + rig.read("OUT").strip().replace("\n", "\n  ")[-900:])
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
                by_hand(d, site=site, osm=osm, rig=rig, mcp=mcp)
            else:
                steps(d, site, osm, rig)
        finally:
            tun.close()
        log = open(os.path.join(folder, "site.log")).read()
        check("nothing went wrong on the site", "fail:" not in log and "Exception" not in log, log[-1500:])
    return done("deskmaps")


class Window:
    """Maps as sdk/desk/maps.cpp counts: the middle at zoom 19 (columns, lines), the zoom, how much it shows"""
    def __init__(self, d, site):
        self.d, self.m = d, maps.Map(site)
        self.x, self.y, self.z, self.mode, self.vw, self.vh, self.pin = 18175317, 53237344, 2, 1, 68, 146, None

    def step(self, cols, lines):
        self.x += cols << 19 - self.z
        self.y = min(max(self.y + (lines << 19 - self.z), 0), (1 << 27) - 1)

    def zoom(self, by):
        self.z = min(max(self.z + by, 1), 19)

    def pens(self):
        """the desktop's picture in the pixels of its mode"""
        p = mcp.picture(base64.b64decode(self.d.c.tool("screenshot")["content"][1]["data"]))
        n = {0: 4, 1: 2, 2: 1}[self.mode]
        return [l[::n] for l in p[::2]]

    def shows(self, secs=90):
        """until the window shows the site's map of this place, but for the mark: "" or what is wrong"""
        self.d.c.tool("move_mouse", x=430, y=2)     # (the pointer out of the way)
        fx, fy = (self.x >> 19 - self.z) - (self.vw >> 1), (self.y >> 19 - self.z) - (self.vh >> 1)
        if self.mode == 0:
            fx = (self.x >> 19 - self.z) - (self.vw >> 1 & -2)
        want = [maps.pens(r, self.mode) for r in self.m.part(self.mode, self.z, fx, fy, self.vw, self.vh)]
        per, best, end = {0: 2, 1: 4, 2: 8}[self.mode], None, time.time() + secs
        skip = set()
        if self.pin:
            px, py = ((self.pin[0] >> 19 - self.z) - fx) * per, (self.pin[1] >> 19 - self.z) - fy
            skip = {(px + i, py + k) for i in range(-5, 5) for k in range(-11, 1)}
        while time.time() < end:
            p = self.pens()
            for col in range(0, 12) if self.mode else range(0, 6):
                ink, wrong = {}, 0
                for k in range(self.vh):
                    row, w = p[29 + k][col * per:], want[k]
                    for i in range(0, len(w), 1 if k % 8 == 0 else 7):      # (every line, not every pixel of it)
                        if (i, k) not in skip and (i >= len(row) or ink.setdefault(w[i], row[i]) != row[i]):
                            wrong += 1
                    if wrong > 400:
                        break
                if best is None or wrong < best[0]:
                    best = (wrong, col, ink)
                if not wrong and len(set(ink.values())) == len(ink) > 1:
                    return ""
            time.sleep(2)
        return "%s wrong at best (column %s, %s), zoom %d %d %d" % (*best, self.z, self.x, self.y)


def steps(d, site, osm, rig):
    c, w = d.c, Window(d, site)
    at = lambda x, y, **more: c.tool("click", x=x, y=y, **more)
    press = lambda x, y: lambda: at(x, y)

    def same(what):
        r = w.shows()
        d.shot(what.split(":")[0].replace(" ", "-"))
        check(what, not r, r)

    def menu(y, y2):                    # LinCPC, a group, a program
        d.other(press(30, 390))
        d.other(press(60, y), 10)
        d.other(press(280, y2), 60)

    def said(text, secs=60):            # in the labels, in the small letters
        end = time.time() + secs
        while time.time() < end:
            p = w.pens()[170:190]
            paper = max(set(sum(p, [])), key=sum(p, []).count)
            if maps.found([[v != paper for v in l] for l in p], text, maps.small, True):
                return True
            time.sleep(2)
        return False

    menu(323, 323)
    same("the world: at the first start")
    check("whose the map is stands under it", said("(c) OpenStreetMap contributors"))
    d.other(press(80, 42))
    d.type("all\n")
    time.sleep(8)
    d.still()
    d.shot("which-one")
    c.tool("press_key", key="down")
    time.sleep(1)
    d.type("\n")
    place = w.m.get("find?q=all&z=2&x=%d&y=%d" % (w.x, w.y))[1].decode().split("\n")[1].split("\t")
    w.x, w.y, w.z = (int(v) for v in place[:3])
    w.pin = (w.x, w.y)
    same("a village found: the second of three")
    n = len(osm.asked)
    at(200, 160, button="right")        # pixel 76 and line 51 of the map
    w.step((76 >> 2) - 34, 51 - 73)
    w.zoom(1)
    same("the right button: nearer there")
    c.tool("drag", from_x=300, from_y=250, to_x=380, to_y=200)
    w.step(-(40 >> 2), 25)
    same("a short drag: inside the picture")

    def others(row):                    # eighteen people who look at other towns: the site asks for one in a second
        for k in range(18):
            threading.Thread(target=w.m.get, args=("1/13/%d/%d/1x1" % ((40 + k) * 128, row * 512),)).start()
            time.sleep(.02)
        return ["/tiles/12/%d/%d.mvt" % (40 + k, row) for k in range(18)]
    before = others(700)
    d.type("---")                       # (one step is not enough: zooms 15 to 19 are drawn from one tile)
    w.zoom(-3)
    check("others came first: how long it may take is said", said("In the queue: about"))
    d.shot("in-the-queue")
    d.type("-")                         # (the window hears meanwhile)
    w.zoom(-1)
    same("a key while it waits: the zoom asked for last")
    asked = [p for p, _, _ in osm.asked]
    check("the others had theirs before", asked[asked.index(before[0]):][:18] == before, asked[-24:])
    d.other(press(80, 42))
    d.type("town")
    time.sleep(2)
    others(800)
    d.type("\n")
    check("a search stands in the same queue", said("In the queue: about"))
    place = w.m.ask("find?q=town&z=%d&x=%d&y=%d" % (w.z, w.x, w.y))[1].decode().split("\n")[0].split("\t")
    w.x, w.y, w.z = (int(v) for v in place[:3])
    w.pin = (w.x, w.y)
    same("the town found: after its turn")
    when = [t for _, _, t in osm.asked]
    check("the site never asked twice in a second", min(b - a for a, b in zip(when, when[1:])) > .95, sorted(b - a for a, b in zip(when, when[1:]))[:5])
    c.tool("drag", from_x=100, from_y=80, to_x=560, to_y=330)
    w.step(-(230 >> 2), -125)
    same("a long drag: beyond it")
    for key, dx, dy in (("right", 17, 0), ("down", 0, 36), ("down", 0, 36), ("left", -17, 0)):
        c.tool("press_key", key=key)
        w.step(dx, dy)
    same("the cursor keys: right, down, down, left")
    d.type("---")
    w.zoom(-3)
    same("three times minus: further away")
    osm.down = True
    d.type("------")
    w.zoom(-6)
    check("OpenStreetMap is down: it is said", said("OpenStreetMap does not answer"))
    osm.down = False
    time.sleep(16)                      # (so long the site does not ask again)
    d.type("+")
    w.zoom(1)
    same("and back: at the next key")
    at(512, 18)                         # the box in its title
    w.vw, w.vh, back = 78, 0, (w.vw, w.vh)
    time.sleep(8)
    d.still()
    d.shot("whole")
    at(552, 10)
    w.vw, w.vh = back
    same("as large as it was: after the whole desktop")
    at(584, 18)                         # closed, and opened again
    time.sleep(6)
    d.still()
    menu(323, 323)
    w.pin = None
    same("opened again: where it was")
    for mode, vw, button, save, shut in ((0, 76, (280, 215), (374, 271), (592, 42)), (2, 68, (320, 215), (520, 271), None)):
        menu(343, 323)                  # System, Settings
        time.sleep(6)
        d.still()
        d.shot("settings")
        at(*button)
        time.sleep(3)
        at(*save)
        time.sleep(8)
        d.still()
        d.shot("saved")
        w.mode, w.vw = mode, vw
        if shut:
            at(*shut)
        else:
            at(292, 42)
        same("mode %d: the same place" % mode)
        d.type("+")
        w.zoom(1)
        same("mode %d: and nearer" % mode)


if __name__ == "__main__":
    sys.exit(main())
