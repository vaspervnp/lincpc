#!/usr/bin/env python3
"""The site's news and weather for an Amstrad (web/LinCPC.Web/News; plan item 237), on this PC.

    python3 tests/news.py       (make test-news)

The feeds and the weather service are a server of the test's: RSS 2.0 with HTML in it, Atom, RSS 1.0 in Greek letters of
ISO-8859-7, feeds with the usual mistakes, a page, one that does not answer; the numbers of a forecast.
"""
import http.server, json, os, sys, threading, time, urllib.error, urllib.parse, urllib.request
from email.utils import format_datetime
from datetime import datetime, timedelta, timezone

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from webrig import ROOT, Bridge, Site

bad = 0


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what), flush=True)
    if not ok:
        bad += 1
        if show is not None:
            print("     ", str(show() if callable(show) else show)[:1500], flush=True)
    return ok


def ago(**k):
    return datetime.now(timezone.utc) - timedelta(**k)


def rss(n=3):
    items = "".join("<item><title><![CDATA[News &amp; more %d – “quoted”]]></title><link>https://example.org/%d?a=1&amp;b=2</link><guid isPermaLink='false'>g%d</guid><pubDate>%s</pubDate>"
                    "<description>&lt;p&gt;First  paragraph &amp;amp; a &lt;b&gt;bold&lt;/b&gt; word.&lt;/p&gt;&lt;ul&gt;&lt;li&gt;one&lt;/li&gt;&lt;li&gt;two&lt;/li&gt;&lt;/ul&gt;&lt;script&gt;no()&lt;/script&gt;</description></item>"
                    % (k, k, k, format_datetime(ago(minutes=30 + 60 * (n - k)))) for k in range(1, n + 1))
    return "<?xml version='1.0' encoding='UTF-8'?><rss version='2.0'><channel><title>The Test's News</title><link>https://example.org/</link>%s</channel></rss>" % items


ATOM = """<?xml version="1.0"?><feed xmlns="http://www.w3.org/2005/Atom"><title type="html">Atom &amp;amp; co</title><id>x</id>
<entry><title>An entry</title><id>tag:1</id><link rel="self" href="/self"/><link href="/there"/><updated>%s</updated>
<content type="xhtml"><div xmlns="http://www.w3.org/1999/xhtml"><h2>Head</h2><p>Caf\u00e9, \u03ba\u03b1\u03bb\u03b7\u03bc\u03ad\u03c1\u03b1 \u2026 \u6f22</p></div></content></entry></feed>"""
RDF = """<?xml version="1.0" encoding="ISO-8859-7"?><rdf:RDF xmlns:rdf="http://www.w3.org/1999/02/22-rdf-syntax-ns#" xmlns="http://purl.org/rss/1.0/" xmlns:dc="http://purl.org/dc/elements/1.1/">
<channel rdf:about="x"><title>\u039d\u03ad\u03b1</title></channel><item rdf:about="1"><title>\u0395\u03af\u03b4\u03b7\u03c3\u03b7 \u03ad\u03bd\u03b1</title><link>http://example.gr/1</link><description>\u039a\u03b5\u03af\u03bc\u03b5\u03bd\u03bf</description></item></rdf:RDF>"""
BROKEN = "\n\n <?xml version='1.0' encoding='utf-8'?><rss version='0.91'><channel><title>Tom & Jerry&nbsp;news</title><item><title>R&D&eacute;</title><description>a&nbsp;b</description></item><item><description>No title here at all</description></item></channel></rss>"
WEATHER = {"current": {"temperature_2m": -0.6, "relative_humidity_2m": 93, "weather_code": 63, "wind_speed_10m": 23.5, "wind_direction_10m": 341},
           "hourly": {"time": ["2026-12-31T%02d:00" % h for h in range(7, 24)], "temperature_2m": [h / 2 - 5 for h in range(17)], "weather_code": [3] * 17, "precipitation_probability": [h * 5 for h in range(17)]},
           "daily": {"time": ["2026-12-31", "2027-01-01"], "weather_code": [63, 96], "temperature_2m_max": [6.5, 16.8], "temperature_2m_min": [-5.4, 6.4], "precipitation_probability_max": [80, None],
                     "wind_speed_10m_max": [30.2, 5.1], "sunrise": ["2026-12-31T07:40", "2027-01-01T07:41"], "sunset": ["2026-12-31T17:15", "2027-01-01T17:16"]}}
PLACES = {"results": [{"name": "Athens", "latitude": 37.98376, "longitude": 23.72784, "admin1": "Attica", "country": "Greece"}, {"name": "Αθήνα", "latitude": -33.96095, "longitude": -83.37794, "country": "Αθήνα"}]}


class World(http.server.ThreadingHTTPServer):
    """the feeds and the weather service"""
    daemon_threads = True

    def __init__(self, host="127.0.0.1"):
        self.asked, self.down, self.n = [], set(), 3
        world = self

        class H(http.server.BaseHTTPRequestHandler):
            def log_message(self, *a): pass

            def do_GET(self):
                p = urllib.parse.urlsplit(self.path)
                world.asked.append((self.path, dict(self.headers)))
                kind, code = "application/xml", 200
                if p.path in world.down:
                    code, b = 500, b""
                elif p.path == "/rss":
                    b = rss(world.n).encode()
                elif p.path == "/atom":
                    b = (ATOM % ago(hours=5).isoformat()).encode()
                elif p.path == "/rdf":
                    b = RDF.encode("iso-8859-7")
                elif p.path == "/broken":
                    b = BROKEN.encode()
                elif p.path == "/page":
                    kind, b = "text/html", b"<!doctype html><html><body>Hello</body></html>"
                elif p.path == "/home":
                    kind, b = "text/html", b"<!doctype html><html><head><link rel='alternate' type='application/rss+xml' href='rdf'></head><body>Hello</body></html>"
                elif p.path == "/forecast":
                    kind, b = "application/json", json.dumps(WEATHER).encode()
                elif p.path == "/search":
                    kind, b = "application/json", json.dumps(PLACES if "ath" in p.query.lower() else {"generationtime_ms": 1}).encode()
                else:
                    code, b = 404, b"nothing"
                self.send_response(code)
                self.send_header("Content-Type", kind)
                self.send_header("Content-Length", str(len(b)))
                self.end_headers()
                self.wfile.write(b)

        super().__init__((host, 0), H)
        self.url = "http://127.0.0.1:%d" % self.server_port
        threading.Thread(target=self.serve_forever, daemon=True).start()

    def settings(self, **more):
        feeds = ["The Test's %s/rss", "Atom %s/atom", "Greek %s/rdf", "Broken %s/broken", "A page %s/page", "Nothing %s/none"]
        e = {"News__Feeds__%d" % i: f % self.url for i, f in enumerate(feeds)}
        return dict(e, Fetch__Anywhere="true", Weather__Forecast=self.url + "/forecast", Weather__Search=self.url + "/search", **more)


def get(site, path):
    try:
        r = urllib.request.urlopen(site.url + path, timeout=40)
    except urllib.error.HTTPError as e:
        r = e
    return r.status, r.read().decode()


def main():
    w = World()
    with Site(os.path.join(ROOT, "build", "webnews"), env=w.settings(News__Minutes="0", Weather__PerDay="5")) as s:
        st, t = get(s, "/api/news")
        check("the feeds of the site", (st, t) == (200, "1\tThe Test's\n2\tAtom\n3\tGreek\n4\tBroken\n5\tA page\n6\tNothing\nend\n"), t)
        st, t = get(s, "/api/news/1")
        l = t.split("\n")
        rows = [x.split("\t") for x in l[1:-2]]
        check("RSS 2.0: its title, the newest first, how long ago, letters that the CPC has", st == 200 and l[0] == "The Test's News" and l[-2:] == ["end", ""]
              and [r[2] for r in rows] == ['News & more %d - "quoted"' % k for k in (3, 2, 1)] and [r[1] for r in rows] in (["30", "90", "150"], ["31", "91", "151"]), t)
        st, t = get(s, "/api/news/1/" + rows[0][0])
        check("one of them: the address, its text without HTML", st == 200 and t.split("\n")[1].split("\t")[1] == "https://example.org/3?a=1&b=2" and t.split("\n")[2:] == ["First paragraph & a bold word.", "* one", "* two", ""], t)
        st, t = get(s, "/api/news/2")
        k = t.split("\n")[1].split("\t")
        st2, t2 = get(s, "/api/news/2/" + k[0])
        check("Atom, its text as XHTML", t.startswith("Atom & co\n") and k[1] in ("300", "301") and t2.split("\n")[1].endswith("\t%s/there" % w.url) and t2.split("\n")[2:4] == ["Head", "Cafe, καλημέρα ... ?"], (t, t2))
        st, t = get(s, "/api/news/3")
        check("RSS 1.0 in ISO-8859-7, no time", st == 200 and t.startswith("Νέα\n") and t.split("\n")[1].split("\t")[1:] == ["-1", "Είδηση ένα"], t)
        st, t = get(s, "/api/news/4")
        check("mistakes that many have", st == 200 and t.startswith("Tom & Jerry news\n") and [x.split("\t")[2] for x in t.split("\n")[1:3]] == ["R&De", "No title here at all"], t)
        check("a page; nothing there; no such feed", get(s, "/api/news/5") == (502, "It is a page, and names no feed.\n") and get(s, "/api/news/6")[0] == 502 and get(s, "/api/news/7")[0] == 404 and get(s, "/api/news/1/00000000")[0] == 404,
              lambda: (get(s, "/api/news/5"), get(s, "/api/news/6")))
        w.down.add("/rss")
        st, t = get(s, "/api/news/1")
        check("one that does not answer: as it was", st == 200 and t.count("\n") == 5, (st, t))

        check("a feed of one's own is not the site's to fetch", get(s, "/api/news/at?u=%s/atom" % w.url)[0] == 404)

        st, t = get(s, "/api/weather/find?q=Athens")
        check("places by a name", (st, t) == (200, "37.98\t23.73\tAthens, Attica, Greece\n-33.96\t-83.38\tΑθήνα\nend\n"), t)
        check("none of that name; no name", get(s, "/api/weather/find?q=xyzzy") == (200, "end\n") and get(s, "/api/weather/find?q=x")[0] == 502)
        st, t = get(s, "/api/weather/37.98/23.73")
        l = [x.split("\t") for x in t.split("\n")]
        check("the weather: now, the sun, a day in steps of three hours, a week", st == 200 and l[0] == ["now", "-1", "63", "Rain", "93", "24", "N"] and l[1] == ["sun", "07:40", "17:15"]
              and [x[1:4] for x in l if x[0] == "hour"] == [["07", "-5", "3"], ["10", "-4", "3"], ["13", "-2", "3"], ["16", "-1", "3"], ["19", "1", "3"], ["22", "3", "3"]]
              and [x for x in l if x[0] == "day"] == [["day", "Thu 31/12", "63", "Rain", "-5", "7", "80", "30"], ["day", "Fri 1/1", "96", "Hailstorm", "6", "17", "0", "5"]], t)
        n = len(w.asked)
        get(s, "/api/weather/38.01/23.68")
        get(s, "/api/weather/find?q=ATHENS")
        check("near there, and the same name: they are not asked again", len(w.asked) == n, w.asked[n:])
        q = next(p for p, _ in w.asked if p.startswith("/forecast"))
        check("the place is told to a tenth of a degree", "latitude=38.0&longitude=23.7&" in q, q)
        check("nowhere", get(s, "/api/weather/91/0")[0] == 400)
        get(s, "/api/weather/10/10")
        get(s, "/api/weather/11/10")
        n = len(w.asked)
        st, t = get(s, "/api/weather/12/10")
        check("no more in a day than is allowed", st == 502 and "today" in t and len(w.asked) == n, (st, t))
        check("who asks says whose it is", all("LinCPC" in h.get("User-Agent", "") for _, h in w.asked), lambda: w.asked[-1])
        log = open(os.path.join(ROOT, "build", "webnews", "site.log")).read()
        check("nothing went wrong on the site", "fail:" not in log and "Exception" not in log, log[-1500:])
    with Bridge(os.path.join(ROOT, "build", "webnews"), env=dict(Reader__Anywhere="true", News__Minutes="0")) as s:
        st, t = get(s, "/api/news/at?u=%s/atom" % w.url)
        k = t.split("\n")[1].split("\t")[0]
        check("a feed of one's own, by the bridge: its things, and one of them", st == 200 and t.startswith("Atom") and get(s, "/api/news/at/" + k)[1].startswith("An entry\n") and get(s, "/api/news/at/" + "0" * 8 + k[8:])[0] == 404, t)
        st, t = get(s, "/api/news/at?u=%s/home" % w.url)
        check("a page that names its feed: that one", st == 200 and t.startswith("Νέα\n"), t)
        check("no address; a server that is not there", get(s, "/api/news/at?u=ftp://a.example/x")[0] == 400 and get(s, "/api/news/at?u=http://127.0.0.1:1/")[0] == 502)
        check("nothing went wrong in it", "fail:" not in s.said() and "Exception" not in s.said(), s.said()[-1500:])
    print("news: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
