#!/usr/bin/env python3
"""Test News and Weather on the desktop (sdk/desk/news.cpp, weather.cpp; plan item 237).

    python3 tests/desknews.py [SHOTS]       (make test-desknews) their windows in the 1MB emulator, with files in the place
                                            of the site (SF_TEST in sitefile.h)
    EMU1984=/path/to/1984 ... desknews.py   and over the network: 1984 with its M4 Board, the site and the bridge on this PC and, for the
                                            feeds and the weather service, the server of tests/news.py
"""
import base64, os, re, shutil, subprocess, sys, tempfile, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
bad = 0
D = "build/desk/"


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what), flush=True)
    if not ok:
        bad += 1
        if show is not None:
            print("     ", str(show() if callable(show) else show)[:1500], flush=True)
    return ok


LONG = "This is a long line of the news, whose words go on and on until the window has no more room for them and another row begins. "
SITE = {
    "api_news": "1\tBBC News, world\n2\tΕιδήσεις\nend\n",
    "api_news_1": "BBC News\n" + "".join("%08x\t%d\tHeadline %d: %s\n" % (k, (5, 59, 60, 2879, 2880, -1)[k % 6], k, "a longer one that needs two rows of the window, really" if k % 3 == 0 else "short") for k in range(12)) + "end\n",
    "api_news_2": "Νέα\n0000000a\t130\tΗ είδηση με ελληνικά γράμματα που είναι πολύ μεγαλύτερη από μια σειρά του παραθύρου\nend\n",
    "ews_1_00000001": "Headline 1: short\n59\thttps://example.org/one/two?three=4\n" + LONG * 12 + "\n* one\n* two\nThe end.\n",
    "ews_1_00000002": "Headline 2: short\n60\t\nHardly anything.\n",
    "ews_2_0000000a": "Η είδηση\n130\thttps://example.gr/\nΚείμενο στα ελληνικά, " * 1 + "λέξεις και άλλες λέξεις " * 20 + "\n",
    "find_q_athens": "37.98\t23.73\tAthens, Attica, Greece\n33.96\t-83.38\tAthens, Georgia, United States\nend\n",
    "her_find_q_Xx": "end\n",
}
WEATHER = "now\t-3\t63\tRain\t93\t24\tN\nsun\t07:40\t17:15\n" + "".join("hour\t%02d\t%d\t3\t%d\n" % ((7 + 3 * k) % 24, k * 3 - 5, k * 13) for k in range(8)) + \
    "".join("day\t%s\t63\t%s\t%d\t%d\t%d\t9\n" % d for d in (("Thu 31/12", "Thunderstorm", -5, 7, 100), ("Fri 1/1", "Fog", 0, 15, 0), ("Sat 2/1", "Clear", 3, 4, 5), ("Sun 3/1", "Snow", -1, 11, 36),
                                                    ("Mon 4/1", "Rain", 6, 15, 50), ("Tue 5/1", "Cloudy", 3, 13, 49), ("Wed 6/1", "Cloudy", 7, 13, 28))) + "end\n"
SITE["r_37.98_23.73"] = WEATHER


def on_desk():
    import deskrig
    work = tempfile.mkdtemp(prefix="dnews")
    files = []
    for n, (name, text) in enumerate(SITE.items()):
        open("%s/s%d.txt" % (work, n), "w").write(text)
        files.append(("%s/s%d.txt" % (work, n), "/root/" + name[-13:]))
    for src, out, pages in (("news", "DESKNEWS", 34), ("weather", "DESKWTHR", 26)):
        subprocess.run([sys.executable, "tools/lcc.py", "tests/desknews/%s.cpp" % src, "-o", "%s/%s" % (work, out), "--pages", str(pages)], cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
    rig = deskrig.Desk("news", [(work + "/DESKNEWS", "/usr/bin/desknews"), (work + "/DESKWTHR", "/usr/bin/deskwthr")] + files,
                       apps=[("sdk/desk/news.app", "news"), ("sdk/desk/weather.app", "weather")], shots=next(iter(sys.argv[1:]), None))
    s = rig.s
    check("installed", not rig.failed, rig.failed)
    rig.startx("1 0 2 1")
    T = "News"
    check("News from the start menu", rig.start(T) and rig.wait(lambda: rig.win(T)), rig.windows)
    rig.wait(lambda: rig.brim("desknews", work + "/DESKNEWS"), 60, 1)
    rig.idle("desknews")

    def text(t=T):
        return [r.rstrip() for r in rig.page(t)[0]]

    def chosen():
        return [k for k, st in enumerate(rig.page(T)[1]) if st[7] == 3]
    say = lambda t=T: rig.label(t, 1) + rig.label(t, 2)
    check("the feeds of the site", text()[:3] == ["     BBC News, world", "     Ειδήσεις", ""] and chosen() == [0] and rig.label(T) == "The feeds", lambda: (text(), chosen()))
    s.type("\n")
    rig.idle("desknews")
    t = text()
    check("what a feed has: how long ago, two rows for a long one", t[:6] == ["  5m Headline 0: a longer one that needs two rows of the", "     window, really", " 59m Headline 1: short", "  1h Headline 2: short",
          " 47h Headline 3: a longer one that needs two rows of the", "     window, really"] and t[6:8] == ["  2d Headline 4: short", "     Headline 5: short"] and chosen() == [0, 1] and rig.label(T) == "BBC News", lambda: (t, chosen()))
    rig.shot("list")
    s.press(deskrig.DOWN)
    rig.idle("desknews")
    a = chosen()
    for _ in range(9):
        s.press(deskrig.DOWN)
    rig.idle("desknews")
    b = chosen(), text()[-1]
    check("the cursor keys", a == [2] and len(b[0]) == 1 and "Headline 10" in text()[b[0][0]], (a, b))
    for _ in range(9):
        s.press(deskrig.UP)
    rig.idle("desknews")
    s.type("\n")
    rig.idle("desknews")
    t = text()
    words = " ".join(t[2:]).split()
    check("RETURN: its title, its text between words, all of it", t[0] == "Headline 1: short" and t[1] == "" and all(len(r) <= 62 for r in t) and words == (LONG * 12).split()[:len(words)] and rig.page(T)[1][0][0] == 4, t)
    rig.shot("item")
    s.type(" ")
    rig.idle("desknews")
    s.type(" ")
    rig.idle("desknews")
    t = text()
    check("SPACE: on to its end, the address last", t[-4:] == ["* one", "* two", "The end.", "https://example.org/one/two?three=4"], t)
    s.type("n")
    rig.idle("desknews")
    t = text()
    check("n: the next", t[:4] == ["Headline 2: short", "", "Hardly anything.", ""], t)
    s.type("w")
    rig.idle("desknews")
    check("one without an address", "no address" in say(), say)
    s.type("p")
    rig.idle("desknews")
    s.type("\x1b")
    rig.idle("desknews")
    check("p: the one before; ESC: the list, where it was", chosen() == [2] and rig.label(T) == "BBC News", chosen)
    s.type("\x1b")
    rig.idle("desknews")
    rig.cell(T, 1, 8)
    rig.idle("desknews")
    rig.cell(T, 1, 8)
    rig.idle("desknews")
    check("two clicks: another feed, in Greek", text()[:2] == ["  2h Η είδηση με ελληνικά γράμματα που είναι πολύ μεγαλύτερη", "     από μια σειρά του παραθύρου"], text)
    rig.cell(T, 0, 8)
    rig.idle("desknews")
    check("and its text", text()[0] == "Η είδηση" and "άλλες λέξεις" in " ".join(text()), text)
    s.type("\x1b\x1b")
    rig.idle("desknews")
    s.type("aexample.org/my.xml\n")
    rig.idle("desknews")
    check("a: a feed of one's own, chosen", text()[:4] == ["     BBC News, world", "     Ειδήσεις", "     example.org/my.xml", ""] and chosen() == [2], text)
    s.type("\n")
    rig.idle("desknews")
    check("it is for the bridge to fetch", "need a bridge" in say(), say)
    rig.menu(T, 0, 3)
    rig.idle("desknews")
    f = rig.shell("clear; wc /root/.news")
    s.fkey(1)
    s.frames(60)
    check("taken away", text()[2] == "" and any(re.match(r"\s*0\s+0\s+0", l) for l in f), (text(), f[:3]))
    left = rig.margin("desknews", work + "/DESKNEWS", 34)
    print("      (its stack: %d bytes untouched)" % left)
    check("room on its stack", left > 200)
    s.type("q")
    check("q", rig.wait(lambda: not rig.data("desknews"), 60))

    T2 = "Weather"
    check("Weather from the start menu", rig.start(T2) and rig.wait(lambda: rig.win(T2)), rig.windows)
    rig.wait(lambda: rig.brim("deskwthr", work + "/DESKWTHR"), 60, 1)
    rig.idle("deskwthr")
    check("the first time it asks for a place", "Type a place" in say(T2), lambda: say(T2))
    s.type("Xx\n")
    rig.idle("deskwthr")
    check("none of that name", "No place" in say(T2), lambda: say(T2))
    s.type("\x7f\x7fathens\n")
    rig.idle("deskwthr")
    check("places of a name", text(T2)[1:4] == [" Athens, Attica, Greece", "", " Athens, Georgia, United States"], lambda: (text(T2), say(T2)))
    s.press(deskrig.DOWN)
    s.press(deskrig.UP)
    s.type("\n")
    rig.idle("deskwthr")
    t, st = [r.rstrip() for r in rig.page(T2)[0]], rig.page(T2)[1]
    check("now, the sun", t[0] == " Athens, Attica, Greece" and t[2].split() == ["Now", "-3", "C", "Rain", "wind", "24", "km/h", "N", "humid.", "93%"] and t[3] == " Sun  07:40 to 17:15", t[:4])
    check("the next hours, each under its time", t[5].split() == ["07:00", "10:00", "13:00", "16:00", "19:00", "22:00", "01:00", "04:00"] and t[6].split() == [str(k * 3 - 5) for k in range(8)]
          and t[7].split() == ["Rain"] + ["%d%%" % (k * 13) for k in range(8)] and all(len(l) <= 60 for l in t), t[5:8])
    check("a week: the words, the degrees, the rain", [re.sub(" +", " ", l) for l in t[9:16]] == [" Thu 31/12 Thunderstorm -5 7 100%", " Fri 1/1 Fog 0 15 0%", " Sat 2/1 Clear 3 4 5%", " Sun 3/1 Snow -1 11 36%", " Mon 4/1 Rain 6 15 50%",
          " Tue 5/1 Cloudy 3 13 49%", " Wed 6/1 Cloudy 7 13 28%"] and "Open-Meteo.com" in t[17], t[9:])
    bars = [(st[r].index(3), st[r].count(3)) for r in range(9, 16)]
    check("its bars: from the coldest to the warmest", bars == [(27 + (a + 5) * 24 // 20, max(1, (b - a) * 24 // 20)) for a, b in ((-5, 7), (0, 15), (3, 4), (-1, 11), (6, 15), (3, 13), (7, 13))], bars)
    rig.shot("weather")
    rig.push(T2, "C / F")
    rig.idle("deskwthr")
    t = text(T2)
    check("Fahrenheit", t[2].split()[1:3] == ["27", "F"] and t[6].split() == [str(round((k * 3 - 5) * 1.8 + 32 + 1e-9)) for k in range(8)], (t[2], t[6]))
    left = rig.margin("deskwthr", work + "/DESKWTHR", 26)
    print("      (its stack: %d bytes untouched)" % left)
    check("room on its stack", left > 200)
    rig.close(T2)
    rig.wait(lambda: not rig.data("deskwthr"), 60)
    rig.start(T2)
    rig.wait(lambda: rig.win(T2))
    rig.idle("deskwthr")
    t = text(T2)
    check("the next time the place is known, and the degrees", t[0] == " Athens, Attica, Greece" and t[2].split()[1:3] == ["27", "F"], t[:3])
    shutil.rmtree(work)


SCRIPT = """cp /mnt/mcp.cnf /etc/mcp.conf
cpk -y -s /mnt/repo/0.9.0 install mcp desk bridge desknews
cp /mnt/mcp.cnf /etc/mcp.conf
echo http://%s:%d >/etc/community
bridge %s:%d
service mcp start
"""


def in_1984():
    import maps, mcp, news
    from deskcomm import Desk
    from rig1984 import Rig, address
    from webrig import Bridge, Site
    folder = os.path.join(ROOT, "build", "webdesknews")
    w = news.World()
    with Site(folder, host="0.0.0.0", env=w.settings()) as site, Bridge(folder + "-bridge", "--lan", env=dict(Reader__Anywhere="true")) as pc, \
            Rig(os.environ["EMU1984"], "dnws", "mount /mnt\nmount /usr\nchmod 755 /usr/bin/cpk\nHOME=/root\nsh /mnt/T.SH >/tmp/out\ncp /tmp/out /mnt/OUT.TXT\n") as rig:
        shutil.copytree(os.path.join(ROOT, "dist", "repo", "0.9.0"), rig.path("repo/0.9.0"))
        rig.put("usr/bin/cpk", open(os.path.join(ROOT, "build", "cpk", "CPK"), "rb").read())
        rig.put("mcp.cnf", "# the test's\ntoken %s\nport 8000\n" % mcp.TOKEN)
        rig.put("T.SH", SCRIPT % (address(), site.port, address(), pc.port))
        rig.boot(more="symbiface_mouse=true\n", frames=200000)
        tun = mcp.Tunnel(rig.work, 8000)
        try:
            c = mcp.Client(tun.port, timeout=90)
            if not check("1984: the packages are installed", rig.wait("OUT", 900), lambda: os.listdir(rig.sd)):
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
            press = lambda x, y: lambda: c.tool("click", x=x, y=y)

            def there(text, secs=60, y0=0, y1=190):
                """the text in the desktop's small letters, black or white on whatever"""
                end = time.time() + secs
                while time.time() < end:
                    p = [l[::2] for l in mcp.picture(base64.b64decode(c.tool("screenshot")["content"][1]["data"]))[::2]]
                    for ink in set(sum(p, [])):
                        if maps.found(p[y0:y1], text, maps.small, ink):
                            return True
                    time.sleep(1)
                return False

            def menu(y, y2):            # LinCPC, a group, a program
                d.other(press(30, 390))
                d.other(press(60, y), 10)
                d.shot("menu")
                d.other(press(280, y2), 60)

            tty(c, d, "desknews &")
            t = time.time()
            ok = there("The Test's")
            check("1984: the feeds of the site", ok and there("Broken", 5))
            d.shot("feeds")
            t = time.time()
            d.type("\n")
            ok = there("News & more 3")
            print("      a feed's list: %.1f s" % (time.time() - t))
            check("1984: what a feed has", ok)
            d.shot("list")
            t = time.time()
            d.type("\n")
            ok = there("First paragraph & a bold word.")
            print("      one of them: %.1f s" % (time.time() - t))
            check("1984: one of them, its address", ok and there("https://example.org/3?a=1&b=2", 5))
            d.shot("item")
            d.type("\x1b")
            there("News & more 1")
            d.type("\x1b")
            there("Nothing")
            d.type("a%s/home\n" % w.url[7:].replace("127.0.0.1", "http://127.0.0.1"))
            there("127.0.0.1")
            d.type("\n")
            ok = there("Νέα", 20) and any(p == "/home" for p, _ in w.asked)
            d.still()
            d.shot("own")
            check("1984: a feed of one's own, by the bridge: the feed that a page names", ok and [p for p, _ in w.asked][-2:] == ["/home", "/rdf"], [p for p, _ in w.asked])
            d.type("q")
            d.still()
            tty(c, d, "deskwthr &")
            there("Type a place's name")
            d.type("athens\n")
            ok = there("Athens, Attica, Greece")
            d.type("\n")
            t = time.time()
            ok = ok and there("Thu 31/12") and there("Hailstorm", 5)
            print("      the weather: %.1f s" % (time.time() - t))
            check("1984: the weather of a place", ok)
            d.shot("weather")
        finally:
            tun.close()
        log = open(os.path.join(folder, "site.log")).read()
        check("1984: nothing went wrong on the site, nor in the bridge", "fail:" not in log + pc.said() and "Exception" not in log + pc.said(), (log + pc.said())[-1500:])


def tty(c, d, line):                    # a command on the second console, and back to the desktop
    c.tool("press_key", key="ctrl+f2")
    time.sleep(2)
    if "login:" in "".join(l for l in str(c.tool("read_screen"))[-400:]):
        for s in ("root\n", "lincpc\n"):
            c.tool("type_text", text=s)
            time.sleep(3)
    c.tool("type_text", text=line + "\n")
    time.sleep(3)
    c.tool("press_key", key="ctrl+f1")
    d.still()


if __name__ == "__main__":
    if not os.environ.get("BOARD_ONLY"):
        on_desk()
    if os.environ.get("EMU1984"):
        in_1984()
    print("desknews: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    sys.exit(bad != 0)
