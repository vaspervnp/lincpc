#!/usr/bin/env python3
"""Chess between two Amstrads over the site (plan item 231): the site's rules, its interface, the window.

    python3 tests/chessnet.py                   (make test-chessnet; the .NET 10 SDK, the 1MB emulator)
    EMU1984=/path/to/1984 ... chessnet.py       and in 1984 with its M4 Board, against an Amstrad in Python

1. Games of random moves by the CPC's engine (sdk/desk/chess.h, on the PC): the site allows the same moves in every
   position and ends the games where it does. 2. The site, asked by three Amstrads of a few lines (tests/webrig.py).
3. The window in the headless emulator, which has no network: in the place of chesswire a program that hands out answers
   from files. 4. All of it in 1984.
"""
import os, re, shutil, subprocess, sys, threading, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tests"))
sys.path.insert(0, os.path.join(ROOT, "tools"))
from webrig import DOTNET, Amstrad, Browser, Site
BUILD = os.path.join(ROOT, "build", "chessnet")
bad = 0


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what), flush=True)
    if not ok:
        bad += 1
        if show is not None:
            print("     ", str(show() if callable(show) else show)[:1500], flush=True)
    return ok


def rules():
    os.makedirs(BUILD, exist_ok=True)
    walk = os.path.join(BUILD, "walk")
    subprocess.run(["g++", "-std=c++11", "-O1", "-funsigned-char", "-w", "-o", walk, os.path.join(ROOT, "tests", "chess", "walk.cpp")], check=True)
    subprocess.run([DOTNET, "build", os.path.join(ROOT, "tests", "chess", "rules"), "-v", "q", "-nologo", "-o", os.path.join(BUILD, "bin")], check=True, stdout=subprocess.DEVNULL)
    games = subprocess.run([walk, "7", "500"], capture_output=True, check=True).stdout
    r = subprocess.run([DOTNET, os.path.join(BUILD, "bin", "rules.dll")], input=games, capture_output=True)
    check("the site and the CPC's engine have the same moves and ends: " + r.stdout.decode().strip().split("\n")[-1],
          r.returncode == 0 and all(w in r.stdout.decode() for w in ("mate", "stale", "three", "fifty", "bare")), r.stdout.decode())


class Player:
    def __init__(self, site, name):
        self.b = Browser(site)
        self.b.join(name, name + " password")
        self.a, self.name = Amstrad(site), name
        self.a.login(self.b.code())

    def ask(self, what, body=""):
        """status, the lines"""
        s, t = self.a.signed("/api/chess/" + what, body.encode())
        return s, t.rstrip("\n").split("\n")

    def game(self, what, body=""):
        """the game as a dictionary, or the site's words"""
        s, l = self.ask(what, body)
        return Player.read(l) if s == 200 else l[0]

    @staticmethod
    def read(l):
        f = l[0].split("\t")
        return dict(zip(("id", "colour", "vs", "state", "draw", "version", "key", "plies"), f), moves=" ".join(l[1:-1]).split(), whole=l[-1] == "end")

    def watch(self, g, version=None):
        s, t = self.a.ask("/api/chess/watch/%s/%s/%s" % (g["id"], g["key"], version or g["version"]))
        t = t.decode().rstrip("\n").split("\n")
        return Player.read(t) if s == 200 and len(t) > 1 else t[0]


def the_site():
    with Site(os.path.join(BUILD, "site")) as site:
        m, n, e = (Player(site, x) for x in ("maria", "nikos", "eleni"))
        check("signed, like everything that is somebody's", m.a.ask("/api/chess/list", b"")[0] == 401 and m.ask("list") == (200, ["end"]))
        g = m.game("new", "w")
        check("a game offered: white, nobody there yet", g["colour"] == "w" and g["vs"] == "-" and g["state"] == "offer" and g["whole"], g)
        check("the others see it, with the colour that is left; one's own is one's own", n.ask("list")[1] == ["open\t%s\tb\tmaria\t0\toffer" % g["id"], "end"]
              and m.ask("list")[1] == ["mine\t%s\tw\t-\t0\toffer" % g["id"], "end"], (n.ask("list"), m.ask("list")))
        check("nobody plays against oneself", "your own" in m.game("join", g["id"]))
        got = []
        t = threading.Thread(target=lambda: got.append((m.watch(g), time.time())))
        t.start()
        time.sleep(1)
        now = time.time()
        h = n.game("join", g["id"])
        t.join()
        check("who waits hears at once that somebody has come", got[0][0]["vs"] == "nikos" and got[0][0]["state"] == "play" and got[0][1] - now < 1, got)
        check("the other has black", h["colour"] == "b" and h["vs"] == "maria" and h["state"] == "play", h)
        check("a third is too late", "not offered any more" in e.game("join", g["id"]) and e.ask("list")[1] == ["end"])
        check("nor may they look at it, or move", "no such game" in e.game("open", g["id"]) and "no such game" in e.game("move", g["id"] + " 0 e2e4") and "no such game" in e.watch(dict(g, key="a" * 16)))
        check("black does not begin", "not your turn" in n.game("move", g["id"] + " 0 e7e5"))
        check("no move that the rules do not have", [m.game("move", g["id"] + " 0 " + x) for x in ("e2e5", "e1g1", "e2e4q", "xxxx", "e2", "a7a5")] == ["that is no move here"] * 6)
        a = m.game("move", g["id"] + " 0 e2e4")
        check("a move", a["moves"] == ["e2e4"] and a["plies"] == "1", a)
        check("the same one again, its answer was lost: it stands once", m.game("move", g["id"] + " 0 e2e4")["moves"] == ["e2e4"])
        check("the other sees it by the game's key, unsigned", n.watch(h)["moves"] == ["e2e4"])
        for p, who, mv in ((1, n, "e7e5"), (2, m, "f1c4"), (3, n, "b8c6"), (4, m, "d1h5"), (5, n, "g8f6")):
            last = who.game("move", "%s %d %s" % (g["id"], p, mv))
        check("turn by turn", last["moves"] == "e2e4 e7e5 f1c4 b8c6 d1h5 g8f6".split(), last)
        d = n.game("end", g["id"] + " draw")
        check("a draw is offered: the one sees m, the other y", d["draw"] == "m" and m.game("open", g["id"])["draw"] == "y" and d["state"] == "play", d)
        end = m.game("move", g["id"] + " 6 h5f7")
        check("not taken, but mate: the game is over", end["state"] == "mate" and end["draw"] == "-", end)
        check("and stays so", "over" in n.game("move", g["id"] + " 7 e8f7") and "over" in n.game("end", g["id"] + " resign"))
        g2 = e.game("new", "b nikos")
        check("offered to one: the others do not see it", m.ask("list")[1][0].startswith("game") and len(m.ask("list")[1]) == 2 and n.ask("list")[1][0] == "asked\t%s\tw\televi\t0\toffer".replace("elevi", "eleni") % g2["id"], n.ask("list"))
        check("and cannot take it", "not offered" in m.game("join", g2["id"]))
        check("offered to nobody, to oneself", "nobody of that name" in e.game("new", "w kostas") and "that is you" in e.game("new", "w Eleni"))
        n.game("join", g2["id"])
        n.game("end", g2["id"] + " draw")
        check("a draw agreed", e.game("end", g2["id"] + " draw")["state"] == "agreed")
        g3 = m.game("new", "-")
        n.game("join", g3["id"])
        r = m.game("end", g3["id"] + " resign")
        check("given up: m for who did it", r["state"] == "given" and r["draw"] == "m" and n.game("open", g3["id"])["draw"] == "y", r)
        g4 = m.game("new", "w")
        check("an offer taken back", m.ask("end", g4["id"] + " cancel")[0] == 200 and "not offered" in n.game("join", g4["id"]))
        offers = [m.game("new", "w") for _ in range(4)]
        check("three offers at a time, no more", isinstance(offers[2], dict) and "already" in offers[3], offers[3])
        two = []
        ts = [threading.Thread(target=lambda p=p: two.append(p.game("join", offers[0]["id"]))) for p in (n, e)]
        for t in ts:
            t.start()
        for t in ts:
            t.join()
        check("two who come at once: one gets it", sum(isinstance(x, dict) for x in two) == 1, two)
        t = time.time()
        check("nothing new: said after a while, so that nobody gives up", m.watch(offers[1]) == "nothing new" and 10 < time.time() - t < 18, time.time() - t)
        long = m.game("open", g["id"])
        check("nonsense", all(p.ask(w, x)[0] == 400 for p, w, x in ((m, "move", "1 2"), (m, "join", "x"), (m, "end", "1 burn"), (m, "open", "99999"), (m, "new", "w " + "x" * 90))), long)
        import json
        mine = json.loads(m.b.form("/mine/account", {}, "/mine/account?handler=Export").bytes)
        check("what the site knows of one has the games in it", len(mine["Chess"]) == 5 and mine["Chess"][0]["Moves"].startswith("e2e4 e7e5"), mine.get("Chess"))
        n.b.form("/mine/account", dict(Sure="nikos", Old="nikos password"), "/mine/account?handler=Delete")
        check("who leaves takes the games along", "no such game" in m.game("open", g["id"]) and m.ask("list")[0] == 200)
        log = open(os.path.join(BUILD, "site", "site.log")).read()
        check("nothing went wrong inside", "fail:" not in log and "Exception" not in log, log[-1500:])


T = "Chess with others"


def window():
    """the window, with answers prepared for each time that it asks"""
    import deskrig
    game = lambda state="play", draw="-", ver=1, moves="", vs="nikos", id=7, colour="w": "ok\n%s\n%send\n" % (
        "\t".join(str(x) for x in (id, colour, vs, state, draw, ver, "k" * 16, len(moves.split()))),
        "".join(" ".join(moves.split()[i:i + 12]) + "\n" for i in range(0, len(moves.split()), 12)))
    one = "e2e4 e7e5 f1c4 b8c6"
    long = "e2e4 d7d5 e4d5 c7c5 d5c6 g8f6 c6b7 c8d7 b7a8r d8b6 g1f3 e7e6 f1b5 f8b4 e1g1 e8g8"
    listed = "ok\nmine\t7\tw\t-\t0\toffer\ngame\t9\tb\teleni\t16\tplay\nopen\t11\tb\tmaria\t0\toffer\nasked\t12\tw\tkostas\t0\toffer\nend\n"
    answers = [
        "aok\nend\n",                                            # list: nothing yet
        "a" + game("offer", vs="-", ver=0),                      # new w
        "w" + game(ver=1),                                       # nikos has come
        "a" + game(ver=2, moves="e2e4"),                         # move 7 0 e2e4
        "w" + game(ver=3, moves="e2e4 e7e5"),                    # the other's
        "a-- the network is down\n",                             # move 7 2 f1c4: not sent
        "a" + game(ver=4, moves="e2e4 e7e5 f1c4"),               # move again, ten seconds later
        "w" + game(ver=5, moves=one),
        "w" + game(ver=6, moves=one, draw="y"),                  # a draw is offered
        "ano that is no move here\n",                            # move 7 4 d1h5: the site does not take it
        "a" + game(ver=6, moves=one, draw="y"),                  # open: it is taken back
        "a" + listed,
        "a" + game(id=9, colour="b", vs="eleni", ver=30, moves=long),       # open 9
        "w" + game(id=9, colour="b", vs="eleni", ver=31, moves=long + " b1c3"),
        "w" + game(id=9, colour="b", vs="eleni", ver=32, moves=long + " b1c3", state="given", draw="y"),        # she gives up
        "aok\ngame\t13\tw\teleni\t0\tplay\nend\n",
        "a" + game(id=13, vs="eleni"),
        "wno there is no such game\n",                           # her account is gone
    ]
    os.makedirs(BUILD, exist_ok=True)
    files = [("build/desk/NETCHESS", "/usr/bin/netchess"), ("build/chessnet/WIRE", "/usr/bin/chesswire")]
    subprocess.run([sys.executable, "tools/lcc.py", "tests/chess/wire.cpp", "-o", "build/chessnet/WIRE", "--pages", "6"], cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
    for k, a in enumerate(answers):
        open(os.path.join(BUILD, "a%d.txt" % k), "w").write(a)
        files.append(("build/chessnet/a%d.txt" % k, "/tmp/w/a%d" % k))
    rig = deskrig.Desk("netchess", files, apps=[("sdk/desk/netchess.app", "netchess")], shots=os.path.join(BUILD, "shot"), dirs=["/tmp/w"])
    s, P = rig.s, "netchess"
    check("installed", not rig.failed, rig.failed)
    rig.startx("1 0 2 1")
    check("from the start menu: its games first", rig.start(T) and rig.wait(lambda: rig.win("Games") and "None yet" in rig.text("Games")[0], 200), lambda: rig.windows())
    rig.shot("games")
    rig.brim(P, "NETCHESS")
    rig.close("Games")
    says = lambda: (rig.label(T).strip(), rig.label(T, 1).strip())

    def names():
        t = [r for r in rig.text(T) if r.strip()]
        return " ".join(x for r in t for x in (r[3:9].strip(), r[10:16].strip()) if x)

    def until(want, label=None, n=300):
        ok = rig.wait(lambda: names() == want and (not label or says()[0] == label), n)
        s.frames(60)
        return ok
    seen = lambda: (names(), says(), rig.shell("cat /tmp/w/log"))
    check("no game: nothing to move", rig.wait(lambda: says()[0] == "No game", 40), says)
    s.type("e2e4")
    s.frames(100)
    check("really", names() == "", names)
    rig.menu(T, 0, 1)
    check("a game offered: nobody yet", rig.wait(lambda: says() == ("Nobody yet", "vs -"), 100), says)
    check("somebody has come: my move", rig.wait(lambda: says() == ("Your move", "vs nikos"), 300), says)
    s.type("e2e4")
    check("a move, sent; the other's comes, and is played on the board", until("e4 e5", "Your move"), seen)
    rig.shot("move")
    s.type("f1c4")
    check("the network is gone: the move stands, and is not sent yet", rig.wait(lambda: says()[0] == "Not sent yet" and names() == "e4 e5 Bc4", 80), seen)
    check("some seconds later it goes by itself, and the answer to it comes", until("e4 e5 Bc4 Nc6"), seen)
    check("a draw is offered: said", rig.wait(lambda: says()[0] == "A draw? (Play)", 300), seen)
    s.type("d1h5")
    check("the site does not take a move: it says why", rig.wait(lambda: rig.win("The site says") and rig.label("The site says") == "that is no move here", 200), seen)
    rig.shot("says")
    rig.push("The site says", "OK")
    check("a move that the site refuses is taken back", until("e4 e5 Bc4 Nc6", "A draw? (Play)"), seen)
    rig.push(T, "Games")
    rig.wait(lambda: rig.win("Games"), 200)
    s.frames(100)
    rows = [r.rstrip() for r in rig.text("Games") if r.strip()]
    check("the list: mine, played, offered, asked", rows == ["You offer           white take it back", rows[1],
          "maria offers        you: black play", "kostas asks you     you: white play"] and rows[1] == "eleni               you: black waits", rows)
    rig.shot("list")
    rig.cell("Games", 1, 3)
    check("another game, black, from its middle: all of its moves", until("e4 d5 exd5 c5 dxc6 Nf6 cxb7 Bd7 bxa8R Qb6 Nf3 e6 Bb5 Bb4 O-O O-O", "The other moves") and rig.var(P, "NETCHESS", "g_flip") == 1, seen)
    rig.shot("other")
    check("the other moves", until("e4 d5 exd5 c5 dxc6 Nf6 cxb7 Bd7 bxa8R Qb6 Nf3 e6 Bb5 Bb4 O-O O-O Nc3"), seen)
    check("and gives up", rig.wait(lambda: says() == ("Resigned", "You win"), 300), seen)
    log = [l.strip() for l in rig.shell("cat /tmp/w/log") if re.match(r"(list|new|move|open|watch|join|end)\b", l)]
    k = "k" * 16
    check("what the site was asked", log == ["list", "new w", "watch 7 %s 0" % k, "watch 7 %s 1" % k, "move 7 0 e2e4", "watch 7 %s 2" % k, "watch 7 %s 3" % k, "move 7 2 f1c4", "move 7 2 f1c4", "watch 7 %s 4" % k, "watch 7 %s 5" % k,
          "watch 7 %s 6" % k, "move 7 4 d1h5", "open 7", "watch 7 %s 6" % k, "list", "open 9", "watch 9 %s 30" % k, "watch 9 %s 31" % k], log)
    rig.push(T, "Games")
    rig.wait(lambda: rig.win("Games") and rig.text("Games")[0].strip(), 200)
    s.frames(100)
    rig.cell("Games", 0, 3)
    check("a game that the site has no more: said once, and left", rig.wait(lambda: rig.win("The site says"), 300) and rig.label("The site says") == "there is no such game", seen)
    rig.push("The site says", "OK")
    s.frames(600)
    check("no game", says()[0] == "No game" and rig.win("The site says") is None, says)
    left = rig.margin(P, "NETCHESS", 41)
    check("its stack never came near its data: %d bytes untouched" % left, left > 60)
    k = rig.col()
    rig.close(T, 100)
    check("closed", rig.wait(lambda: not rig.data(P), 60))
    ls = "\n".join(rig.shell("ls /tmp; ps"))
    check("nothing is left of it: no file, no chesswire", "ches" not in ls.replace("w/", ""), ls)


SCRIPT = """cp /mnt/mcp.cnf /etc/mcp.conf
cpk -y -s /mnt/repo/0.9.0 install mcp desk community netchess
cp /mnt/mcp.cnf /etc/mcp.conf
echo http://%s:%d >/etc/community
community login %s
service mcp start
"""


def in1984():
    """LinCPC in 1984 with its M4 Board plays at the site against an Amstrad in Python"""
    import mcp, rig1984
    from deskcomm import Desk, by_hand
    from rig1984 import Rig, address, emulator
    emu = emulator("chessnet")
    folder = os.path.join(ROOT, "build", "webchess")
    os.makedirs(folder, exist_ok=True)
    with Site(os.path.join(folder, "site"), host="0.0.0.0") as site, \
            Rig(emu, "chess", "mount /mnt\nmount /usr\nchmod 755 /usr/bin/cpk\nHOME=/root\nsh /mnt/T.SH >/tmp/out\ncp /tmp/out /mnt/OUT.TXT\n") as rig:
        n, b = Player(site, "nikos"), Browser(site)
        b.join("maria", "a long password")
        shutil.copytree(os.path.join(ROOT, "dist", "repo", "0.9.0"), rig.path("repo/0.9.0"))
        rig.put("usr/bin/cpk", open(os.path.join(ROOT, "build", "cpk", "CPK"), "rb").read())
        rig.put("mcp.cnf", "# the test's\ntoken %s\nport 8000\n" % mcp.TOKEN)
        rig.put("T.SH", SCRIPT % (address(), site.port, b.code()))
        rig.boot(more="symbiface_mouse=true\n", frames=200000)
        tun = mcp.Tunnel(rig.work, 8000)
        try:
            c = mcp.Client(tun.port, timeout=90)
            if not check("1984: the packages are installed, the login with a code", rig.wait("OUT", 900) and "Logged in as maria." in rig.read("OUT"), lambda: rig.read("OUT")[-1500:]):
                rig1984.bad[0] = 1
                return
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
                by_hand(d, site=site, n=n, rig=rig, mcp=mcp)
            else:
                steps(d, n)
        finally:
            tun.close()
            rig1984.bad[0] = bad        # (its folder stays when something went wrong)
        log = open(os.path.join(folder, "site", "site.log")).read()
        check("nothing went wrong on the site", "fail:" not in log and "Exception" not in log, log[-1500:])


def steps(d, n):
    c = d.c
    press = lambda x, y: lambda: c.tool("click", x=x, y=y)

    def menu(k, item):                  # of the window's: Game, Play
        d.other(press((8 + 2 + k * 6) * 8 + 4, 28))
        press((8 + 2 + k * 6 + 3) * 8, (19 + 2 + 10 * item + 4) * 2)()

    def hears(g, moves, state="play", secs=90, **more):
        """the other side waits until the site has that many moves, or that state: the game, and the seconds it took"""
        t = time.time()
        while time.time() - t < secs:
            h = n.watch(g)
            g = h if isinstance(h, dict) else g
            if len(g["moves"]) == moves and g["state"] == state and all(g[k] == v for k, v in more.items()):
                return g, time.time() - t
        return None, g
    n.game("new", "w")
    d.other(press(30, 390))
    d.other(press(60, 323), 10)
    d.other(press(280, 327), 60)
    time.sleep(8)
    d.still()
    d.shot("games")
    g = Player.read(n.ask("open", n.ask("list")[1][0].split("\t")[1])[1])
    press((14 + 1 + 5) * 8, (24 + 10 + 2 + 3) * 2)()
    g, took = hears(g, 0)
    check("1984: a click on an offer in the list: the game begins", g and g["vs"] == "maria", took)
    if not g:
        return
    line = "e2e4 e7e5 f1c4 b8c6 d1h5 g8f6 h5f7".split()
    times = []
    for k in range(0, 6, 2):
        g = n.game("move", "%s %d %s" % (g["id"], k, line[k]))
        time.sleep(9)                   # (until it stands on the CPC's board: before that no move of black's is taken)
        d.type(line[k + 1])
        g, took = hears(g, k + 2)
        if not check("move %d of the CPC's: %s" % (k // 2 + 1, line[k + 1]), g and g["moves"][-1] == line[k + 1], took):
            d.shot("lost")
            return
        times.append(took)
        d.shot("move")
    print("      (from the key to the other's Amstrad: %s s)" % ", ".join("%.1f" % t for t in times))
    g = n.game("move", "%s 6 %s" % (g["id"], line[6]))
    time.sleep(12)
    d.shot("mate")
    check("mate, by the site", g["state"] == "mate", g)
    h = n.game("new", "b maria")        # another, asked of maria alone; she takes white
    press((8 + 43 + 3) * 8, (19 + 117 + 5) * 2)()
    time.sleep(8)
    d.still()
    d.shot("asked")
    press((14 + 1 + 5) * 8, (24 + 10 + 2 + 3) * 2)()
    h, took = hears(h, 0)
    if not check("a game asked of one, played", h and h["vs"] == "maria", took):
        return
    time.sleep(3)
    d.type("d2d4")
    h, took = hears(h, 1)
    check("white's first move", h and h["moves"] == ["d2d4"], took)
    h = n.game("move", h["id"] + " 1 d7d5")
    time.sleep(9)
    menu(1, 0)
    h, took = hears(h, 2, draw="y")
    check("a draw offered from the menu", h, took)
    if h:
        h = n.game("end", h["id"] + " draw")
        check("agreed", h["state"] == "agreed", h)
        time.sleep(9)
        d.shot("draw")
    menu(0, 1)                          # Offer: I am white
    t = time.time()
    while time.time() - t < 40 and not any(l.startswith("open") for l in n.ask("list")[1]):
        time.sleep(1)
    o = [l.split("\t") for l in n.ask("list")[1] if l.startswith("open")]
    if check("a game offered from the menu", o and o[0][2] == "b" and o[0][3] == "maria", o):
        o = n.game("join", o[0][1])
        time.sleep(9)
        d.shot("come")
        menu(1, 1)
        o, took = hears(o, 0, "given")
        check("given up from the menu", o and o["draw"] == "y", took)
    d.still()
    d.shot("end")


def main():
    parts = [a for a in sys.argv[1:]] or ["rules", "site", "window"]
    if "rules" in parts:
        rules()
    if "site" in parts:
        the_site()
    if "window" in parts and os.environ.get("CPCEMU_DIR"):
        window()
    if "1984" in parts or os.environ.get("EMU1984"):
        sys.argv = sys.argv[:1] + [os.environ["EMU1984"]]
        in1984()
    print("chessnet: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
