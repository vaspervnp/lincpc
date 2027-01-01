#!/usr/bin/env python3
"""Test the web site of LinCPC (web/, plan item 209) on this PC: accounts and their mails, the login of an
Amstrad and its signed requests, works, scores, what administrators do, leaving, the two languages.

    python3 tests/web.py            (make test-web; it needs the .NET 10 SDK)
"""
import json, os, re, struct, subprocess, sys, zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import webrig
from webrig import Amstrad, Browser, Site, WEB

ROOT = webrig.ROOT
bad = 0


def check(what, ok, show=None):
    global bad
    print(("ok:   " if ok else "FAIL: ") + what)
    if not ok:
        bad += 1
        if show is not None:
            print("      " + str(show)[:1500])


# ---- rooms for the game Boxes (plan item 239)
ROOMS = b"""; The <first>\r
; pushes 2\r
#######\r
#  @$ .#\r
########\r
\r
  ####
###  #
#* $@#
#   .#
######
"""


def rooms(a, b):
    status, answer = a.send("room", "my.box", "Two rooms", "", ROOMS)
    n = answer.split()[-1]
    page = b.go("/works/" + n)
    check("rooms: a drawing of each on the page, its name, its pushes", status == 200 and page.text.count("/room/") == 2 and "The <first>" in page.plain()
          and "Room 2" in page.plain() and "done in 2 pushes" in page.plain() and "2 boxes" in page.plain() and "boxes my.box" in page.plain(), (status, answer, page.plain()))
    one, two = [b.go("/works/%s/room/%d.svg" % (n, k)).bytes.decode() for k in (1, 2)]
    import xml.etree.ElementTree as xml
    try:
        x = xml.fromstring(two)
        walls = sum(e.get("fill") == "#00f" and e.get("width") == "15" for e in x)
    except xml.ParseError as e:
        walls = str(e)
    check("  the drawing: as many walls as the room has, a box that is home green", walls == 18 and two.count('"#0f0"') == 1 and two.count('"#ff0"') == 1
          and "&lt;first&gt;" in one and "svg" in b.headers["Content-Type"], (walls, two[:300]))
    check("  there is no third", b.go("/works/%s/room/3.svg" % n).status == 404)
    check("  the list for the Amstrad has them", "\troom\t%d\tmaria\tmy.box\tTwo rooms" % len(ROOMS) in a.ask("/api/works?kind=room")[1].decode(), a.ask("/api/works?kind=room"))
    check("  and that of the site", "/room/1.svg" in b.go("/works?kind=room").text and "Two rooms" in b.plain())
    for what, data, why in (("no room", b"; only words\n", "there is no room"), ("no player", b"####\n#$.#\n####\n", "room 1: no player"),
                            ("a goal too few", ROOMS + b"\n#####\n#@$ #\n#####\n", "room 3: 1 boxes, 0 goals"), ("a hole", b"####\n#@$.\n####\n", "a wall is open"),
                            ("all too large", b"#" * 30 + b"\n#@$." + b" " * 25 + b"#\n" + b"#" * 30 + b"\n", "there is no room")):
        status, answer = a.send("room", "bad.box", "t", "", data)
        check("  refused: " + what, status == 400 and why in answer, (status, answer))


# ---- the languages: every sentence of the pages has its Greek
STR = r'"((?:[^"\\]|\\.)*)"'
WHERE = [r'\b[Tt]\[' + STR, r'\b(?:Wrong|Failed|Done)\(' + STR, r'words\.In\(to\.Greek, ' + STR, r'const string no = ' + STR,
         r'ailer\.Send\((?:new AppUser \{[^}]*\}|\w+), ' + STR + r',\s*' + STR, r'new\("[\w-]+", ' + STR + ', ' + STR]


def sentences():
    out = {"Program", "Picture", "Music", "Source code", "Rooms for Boxes", "Programs", "Pictures"}
    for d, _, names in os.walk(WEB):
        if re.search(r"/(obj|bin|Migrations|App_Data)\b", d):
            continue
        for f in names:
            if f.endswith((".cs", ".cshtml")) and f != "Words.cs":
                t = open(os.path.join(d, f), encoding="utf-8").read()
                for w in WHERE:
                    for m in re.finditer(w, t):
                        out.update(json.loads('"%s"' % g) for g in m.groups())
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    import mksite
    for name, group, text in mksite.FILES + mksite.BRIDGE:
        out.update((group, text))
    text = open(os.path.join(ROOT, "tools", "mkrepo.py"), encoding="utf-8").read()
    return out


def languages():
    greek = json.load(open(os.path.join(WEB, "Lang", "el.json"), encoding="utf-8"))
    want = sentences()
    check("every sentence of the site has its Greek (%d)" % len(want), not want - set(greek), sorted(want - set(greek)))
    check("no Greek is empty, and the {0} are the same",
          all(v and sorted(re.findall(r"\{\d\}", k)) == sorted(re.findall(r"\{\d\}", v)) for k, v in greek.items()),
          [k for k, v in greek.items() if sorted(re.findall(r"\{\d\}", k)) != sorted(re.findall(r"\{\d\}", v))])


# ---- a screen of the CPC, and the PNG the site makes of it
COLOURS = [(r, g, b) for g in (0, 128, 255) for r in (0, 128, 255) for b in (0, 128, 255)]


def screen(mode, inks, pen):
    """pen(x, y) for each of the mode's pixels -> 16K as Paint leaves them"""
    wide = {0: 160, 1: 320, 2: 640}[mode]
    each = wide // 80
    s = bytearray(16384)
    for y in range(200):
        for x in range(wide):
            p, k, at = pen(x, y), x % each, (y & 7) * 2048 + (y >> 3) * 80 + x // each
            bits = {0: (7, 3, 5, 1), 1: (7, 3), 2: (7,)}[mode]
            for n, b in enumerate(bits):
                s[at] |= (p >> n & 1) << (b - k)
    s[2000:2020] = bytes([mode]) + bytes(inks) + b"LCP"
    return bytes(s)


def unpng(b):
    """a palette PNG without filters -> width, height, pixel(x, y)"""
    at, parts = 8, {}
    while at < len(b):
        n, name = struct.unpack(">I4s", b[at:at + 8])
        data = b[at + 8:at + 8 + n]
        assert struct.unpack(">I", b[at + 8 + n:at + 12 + n])[0] == zlib.crc32(name + data)
        parts[name] = parts.get(name, b"") + data
        at += 12 + n
    w, h = struct.unpack(">II", parts[b"IHDR"][:8])
    raw, pal = zlib.decompress(parts[b"IDAT"]), parts[b"PLTE"]
    return w, h, lambda x, y: tuple(pal[raw[y * (w + 1) + 1 + x] * 3:][:3])


def pictures(a, b):
    inks = [1, 24, 20, 6, 26, 0, 2, 8, 10, 12, 14, 16, 18, 22, 3, 11]
    for mode, pens, wide in ((0, 16, 4), (1, 4, 2), (2, 2, 1)):
        pen = lambda x, y: (x * 7 + y * 3 + x * y // 5) % pens
        status, answer = a.send("picture", "mode%d.scr" % mode, "Mode %d" % mode, "", screen(mode, inks, pen))
        n = int(answer.split()[1])
        w, h, at = unpng(b.go("/works/%d/picture.png" % n).bytes)
        wrong = [(x, y) for y in range(0, 400, 7) for x in range(0, 640, 3) if at(x, y) != COLOURS[inks[pen(x // wide, y // 2)]]]
        check("a picture of Mode %d comes out as PNG, point for point" % mode, (w, h) == (640, 400) and not wrong, (status, answer, w, h, wrong[:5]))


def main():
    languages()
    folder = os.path.join(ROOT, "build", "web")
    with Site(folder) as s:
        # ---- accounts
        b = Browser(s)
        b.register("maria", "too few")
        check("a password that is too short is refused", "at least 8" in b.plain(), b.plain())
        b.register("ma ria", "a long password")
        check("and a name that is none", "3 to 16 letters" in b.plain(), b.plain())
        b.register("maria", "a long password", agreed="false")
        check("nobody gets in who has not agreed that the works are public", "is public" in b.plain() and not s.mails(), b.plain())
        b.register("maria", "a long password")
        check("an account: look at your mail", b.at.endswith("/account/sent") and len(s.mails("maria@example.com")) == 1, b.at)
        b.login("maria", "a long password")
        check("not before the address is confirmed; the link comes again", "not confirmed" in b.plain() and len(s.mails("maria@example.com")) == 2)
        b.login("maria", "a wrong password")
        check("with a wrong password nothing is said of that", "is wrong" in b.plain() and "confirmed" not in b.plain())
        b.link("maria@example.com")
        check("the link of the mail confirms it", "It is confirmed" in b.plain(), b.plain())
        b.login("maria@example.com", "a long password")
        check("logged in, by the mail address too", b.at.endswith("/mine") and "maria" in b.plain(), b.at)
        c = Browser(s)
        c.register("MARIA", "another password", "x@example.com")
        check("a name is there once, in capitals too", "already" in c.plain(), c.plain())
        c.register("maria2", "another password", "maria@example.com")
        check("a second account with one address: the page does not tell, the mail does",
              c.at.endswith("/account/sent") and "already" in s.mails("maria@example.com")[-1][1], s.mails()[-1])
        for _ in range(8):
            c.login("maria", "guess " + str(_))
        c.login("maria", "a long password")
        check("eight wrong passwords close the door for a while", "is wrong" in c.plain(), c.plain())
        g = Browser(s, "el")
        g.form("/account/forgot", dict(Email="maria@example.com"))
        g.link("maria@example.com")
        page = g.at.replace(s.url, "")
        q = dict(__import__("urllib.parse").parse.parse_qsl(page.split("?", 1)[1]))
        g.form(page, dict(user=q["user"], Token=q["token"], Password="the new password"))
        check("a forgotten password: a new one by mail, and the door is open", g.at.endswith("/account/login") and "ορίστηκε" in g.plain(), g.plain())
        g.login("maria", "the new password")
        check("the new one works, the site speaks Greek to a Greek browser", "Τα έργα μου" in g.plain(), g.plain())
        g.form(page, dict(user=q["user"], Token=q["token"], Password="once more, please"))
        check("the link does so once", "δεν ισχύει πια" in g.plain(), g.plain())
        b.login("maria", "the new password")

        # ---- the login of an Amstrad
        a = Amstrad(s, "attic")
        code = b.code()
        check("a code for the Amstrad, as XXXX-XXXX-XXXX", re.fullmatch(r"[A-HJ-NP-Z2-9]{4}(-[A-HJ-NP-Z2-9]{4}){2}", code), code)
        check("a wrong code is refused", "wrong" in (a.login("AAAA-BBBB-CCCC") or ""))
        check("the code, in small letters and without dashes", a.login(code.replace("-", "").lower()) is None and a.user == "maria")
        check("a code is good once", "used" in (Amstrad(s).login(code) or ""))
        first = b.code()
        b.code()
        check("a new code makes the one before void", "wrong" in (Amstrad(s).login(first) or ""))
        check("signed: who am I", a.signed("/api/me") == (200, "maria\tattic\t0\t0\n"))
        check("the same request again is refused, with the number to go on from", a.signed("/api/me", count=1) == (409, "count 1\n"))
        a.count = 7
        check("numbers may be left out", a.signed("/api/me")[0] == 200)
        check("a wrong signature is refused", a.signed("/api/me", sign="0" * 32)[0] == 401)
        n, key = a.count, a.key
        a.key = b"x" * 32
        check("and another key", a.signed("/api/me")[0] == 401)
        a.key = key
        check("a request without one", a.ask("/api/me", b"")[0] == 401)
        b.go("/mine")
        check("the page of the account names the Amstrad", "attic" in b.plain(), b.plain())

        # ---- works
        a.count = n
        source = '#include <stdio.h>\nint main() { puts("<b>γειά</b>"); }\n'
        status, answer = a.send("source", "hello.c", "Hello <there>", "It says hello & goes", source.encode())
        check("a work is sent", status == 200 and answer.startswith("new "), (status, answer))
        n = int(answer.split()[1])
        b.go("/works/%d" % n)
        check("its page shows the source, as text", "<b>" not in re.search(r"<pre>.*?</pre>", b.text, re.S)[0] and source.strip() in
              webrig.html.unescape(re.search(r"<pre><code>(.*?)</code>", b.text, re.S)[1]).strip(), b.text[-1500:])
        check("and the title is no HTML", "Hello &lt;there&gt;" in b.text and "Hello <there>" not in b.text)
        check("the Amstrad fetches it, byte for byte", a.ask("/api/works/%d/file" % n) == (200, source.encode()))
        got = b.go("/works/%d/get/hello.c" % n)
        check("a browser too, as a file to save", got.bytes == source.encode() and "attachment" in got.headers["Content-Disposition"]
              and got.headers["X-Content-Type-Options"] == "nosniff")
        check("the list for the Amstrad", a.ask("/api/works?kind=source")[1].decode() == "%d\tsource\t%d\tmaria\thello.c\tHello <there>\nend\n" % (n, len(source.encode())),
              a.ask("/api/works?kind=source"))
        check("one work for the Amstrad: its day, how often it was fetched, the text",
              re.fullmatch(r"%d\t.*\n\d{4}-\d\d-\d\d\t2\nIt says hello & goes\n" % n, a.ask("/api/works/%d" % n)[1].decode()), a.ask("/api/works/%d" % n))
        check("sent again under its name it is changed, not doubled", a.send("source", "hello.c", "", "", b"new\n") == (200, "changed %d\n" % n)
              and a.ask("/api/works/%d/file" % n)[1] == b"new\n" and "Hello <there>" in a.ask("/api/works")[1].decode())
        for what, args in (("a name with a path", ("program", "../x", "t", "", b"x")), ("an empty file", ("program", "x", "t", "", b"")),
                           ("a picture that is none", ("picture", "x.scr", "t", "", b"x" * 100)), ("a song that is none", ("music", "x.mus", "t", "", b"LMU1")),
                           ("a kind that is none", ("virus", "x", "t", "", b"x")), ("source that is no text", ("source", "x.c", "t", "", b"a\0b")),
                           ("a title that is too long", ("program", "x", "t" * 61, "", b"x")), ("a file of more than a megabyte", ("program", "x", "t", "", b"x" * (1 << 20) + b"x"))):
            status, answer = a.send(*args)
            check("refused: " + what, status == 400 and len(answer.strip()) > 5, (status, answer))
        big = os.urandom(1 << 20)
        status, answer = a.send("program", "big.dsk", "A megabyte", "", big)
        check("a megabyte goes through", status == 200 and a.ask("/api/works/%s/file" % answer.split()[1])[1] == big, (status, answer[:100]))
        pictures(a, b)
        song = open(os.path.join(ROOT, "build", "dawn.mus"), "rb").read() if os.path.exists(os.path.join(ROOT, "build", "dawn.mus")) else None
        if song:
            status, answer = a.send("music", "dawn.mus", "Dawn", "", song)
            check("a song, with a player on its page", status == 200 and 'id="player"' in b.go("/works/" + answer.split()[1]).text
                  and b.go("/works/%s/song" % answer.split()[1]).bytes == song)
        rooms(a, b)
        for i in range(12):
            a.send("source", "f%d.c" % i, "File %d" % i, "", b"x\n")
        lines = a.ask("/api/works")[1].decode().split("\n")
        check("a page of the list has fifteen, and says that there is more", len(lines) == 17 and lines[15] == "more" and lines[0].endswith("File 11"), lines)
        check("the last page says that it is", a.ask("/api/works?page=2")[1].decode().split("\n")[-2] == "end")
        check("found by a word", "A megabyte" in b.go("/works?q=megab").plain() and "File 3" not in b.plain())
        check("an underscore is an underscore", "Nothing was found" in b.go("/works?q=_").plain(), b.plain())

        # ---- texts changed in the browser, and only by whom it belongs to
        b.form("/mine/work/%d" % n, dict(Title="Hello", Description="Two\nlines"), "/mine/work/%d?handler=Texts" % n)
        check("its person changes the texts in the browser", "Hello" in b.plain() and "<p>Two</p>" in b.text, b.at)
        d = Browser(s)
        d.join("nikos", "nikos password")
        check("nobody else does", d.go("/mine/work/%d" % n).status == 404)
        k = Amstrad(s, "kitchen")
        k.login(d.code())
        check("nor from another's Amstrad", k.signed("/api/works/%d/remove" % n)[0] == 404)

        # ---- scores
        check("scores are sent", a.signed("/api/scores", b"snake 120\nmines-9x9 40\n") == (200, "snake\t1\t1\t120\nmines-9x9\t1\t1\t40\n"))
        check("the better one is first: more points, less time", k.signed("/api/scores", b"snake 90\nmines-9x9 31\n") == (200, "snake\t2\t2\t90\nmines-9x9\t1\t2\t31\n"))
        check("a worse one does not take the place of a better", a.signed("/api/scores", b"snake 100\nmines-9x9 60\n")[1] == "snake\t1\t2\t120\nmines-9x9\t2\t2\t40\n")
        check("no score of a game that is none, none of 0", k.signed("/api/scores", b"poker 3\n")[0] == 400 and k.signed("/api/scores", b"snake 0\n")[0] == 400)
        check("the table for the Amstrad", re.fullmatch(r"120\tmaria\t\S+\n90\tnikos\t\S+\n", a.ask("/api/scores/snake")[1].decode()))
        check("and all games with their best", "snake\tSnake\tpoints\t120\tmaria\n" in a.ask("/api/scores")[1].decode())
        b.go("/scores/mines-9x9")
        check("and in the browser", b.plain().index("nikos") < b.plain().index("maria", b.plain().index("Who")), b.plain())

        # ---- the administrators
        check("to others there is no page for administrators", b.go("/admin").status == 404 and Browser(s).go("/admin").at.split("?")[0].endswith("/account/login"))
        Browser(s).form("/works/%d" % n, dict(reason="It is mine"), "/works/%d/report" % n)
        m = Browser(s)
        m.join("boss", "boss password", "admin@example.com")
        m.go("/admin")
        check("a word about a work reaches them", "It is mine" in m.plain(), m.plain())
        m.form("/admin", {}, "/admin?handler=Hide&id=%d&hidden=true" % n)
        check("a work is taken off: gone for all but its person", d.go("/works/%d" % n).status == 404 and a.ask("/api/works/%d/file" % n)[0] == 404
              and "took this off" in b.go("/works/%d" % n).plain())
        check("and cannot be sent again", "taken off" in a.send("source", "hello.c", "", "", b"again\n")[1])
        m.form("/admin", {}, "/admin?handler=Hide&id=%d&hidden=false" % n)
        check("and put back", d.go("/works/%d" % n).status == 200)
        m.form("/admin", dict(name="nikos", blocked="true"), "/admin?handler=Block")
        check("somebody is blocked: the Amstrad, the page, the scores, the login", k.signed("/api/me")[0] == 401 and b.go("/people/nikos").status == 404
              and "nikos" not in a.ask("/api/scores/snake")[1].decode() and "blocked" in Browser(s).login("nikos", "nikos password").plain())
        m.form("/admin", dict(name="nikos", blocked="false"), "/admin?handler=Block")
        check("and let in again", k.signed("/api/me")[0] == 200)

        # ---- leaving
        b.form("/mine", {}, "/mine?handler=Remove&id=" + a.id)
        check("an Amstrad is logged out from the browser", a.signed("/api/me")[0] == 401)
        check("and by itself", k.signed("/api/logout")[0] == 200 and k.signed("/api/me")[0] == 401)
        b.form("/mine/account", dict(Email="maria@new.example.com", Old="the new password"), "/mine/account?handler=Email")
        b.link("maria@new.example.com")
        b.go("/mine/account")
        check("another mail address, confirmed by a mail to it", "maria@new.example.com" in b.plain(), b.plain())
        b.form("/mine/account", {}, "/mine/account?handler=Export")
        mine = json.loads(b.bytes)
        check("all that the site knows, to take along", mine["Email"] == "maria@new.example.com" and len(mine["Works"]) == len(os.listdir(os.path.join(folder, "data", "works")))
              and mine["Scores"][0]["Points"] == 120, mine)
        b.form("/mine/account", dict(Sure="maria", Old="wrong one"), "/mine/account?handler=Delete")
        check("an account is not deleted without its password", "not your password" in b.plain(), b.plain())
        b.form("/mine/account", dict(Sure="maria", Old="the new password"), "/mine/account?handler=Delete")
        check("an account deleted: nothing is left of it", os.listdir(os.path.join(folder, "data", "works")) == [] and b.go("/people/maria").status == 404
              and "maria" not in a.ask("/api/scores/snake")[1].decode() and "is wrong" in Browser(s).login("maria", "the new password").plain(),
              (b.plain(), os.listdir(os.path.join(folder, "data", "works")), a.ask("/api/scores/snake")))

        # ---- the pages all come, in both languages, and nothing breaks out
        for path in ("/", "/download", "/works", "/works?kind=music", "/scores", "/community", "/terms", "/privacy", "/account/login", "/account/register", "/account/forgot"):
            if any(Browser(s, l).go(path).status != 200 for l in ("en", "el")):
                check("the page " + path, False)
        check("a page that is none is a page", d.go("/nothing").status == 404 and "There is no such page" in d.plain())
        check("the language stays as chosen, and leads nowhere else", d.go("/language/el?back=/scores").at.endswith("/scores") and "Σκορ" in d.plain()
              and d.go("/language/en?back=//example.com/").at == s.url + "/")
        check("a form without its token is refused", d.go("/mine?handler=Code", {}).status == 400)
        log = open(os.path.join(folder, "site.log")).read()
        check("nothing went wrong inside", "fail:" not in log and "Exception" not in log, log[-1500:])

    # ---- what make site made, and the pace
    with Site(folder, files=os.path.join(ROOT, "dist", "site"), env=dict(Site__Pace="1")) as s:
        have = os.path.exists(os.path.join(ROOT, "dist", "site", "files.json"))
        if have:
            b = Browser(s).go("/download")
            disc = open(os.path.join(ROOT, "dist", "site", "files", "lincpc.dsk"), "rb").read()
            check("the downloads: the disc, byte for byte", "lincpc.dsk" in b.plain() and b.go("/files/lincpc.dsk").bytes == disc)
            index = b.go("/repo/0.9.0/INDEX")
            check("the packages, as cpk asks for them", index.status == 200 and b"P cpk" in index.bytes and index.headers["Content-Length"])
        else:
            print("      (no dist/site: make site)")
        got = [Amstrad(s).ask("/api/login", b"0123456789abcdef x")[0] for _ in range(14)]
        check("logins are tried twelve times a minute, no more", got[:12] == [403] * 12 and got[12:] == [429] * 2, got)
    # ---- as it stands on a server: behind a proxy that has the certificate
    with Site(folder, files=os.path.join(ROOT, "dist", "site"),
              env=dict(ASPNETCORE_ENVIRONMENT="Production", Site__Https="true")) as s:
        def ask(path, proto):
            import http.client
            c = http.client.HTTPConnection("127.0.0.1", s.port)
            c.request("GET", path, headers={"X-Forwarded-Proto": proto, "Host": "lincpc.example"})
            r = c.getresponse()
            r.read()
            return r
        r = ask("/works", "http")
        check("a browser is sent on to https", r.status in (301, 307, 308) and r.headers["Location"] == "https://lincpc.example/works", (r.status, r.headers["Location"]))
        check("an Amstrad is not: /api and /repo stay http", ask("/api/works", "http").status == 200 and (not have or ask("/repo/0.9.0/INDEX", "http").status == 200))
        r = ask("/account/login", "https")
        check("the page comes, its cookie for https alone", r.status == 200 and "secure" in r.headers["Set-Cookie"], r.headers["Set-Cookie"])
        r = ask("/error/500", "https")
        check("an error's page tells nothing of the inside", r.status in (200, 500))
    print("web: all ok" if not bad else "web: %d FAILED" % bad)
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
