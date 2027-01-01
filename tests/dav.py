#!/usr/bin/env python3
"""The calendar and the contacts by the bridge (bridge/LinCPC.Bridge/Dav, plan item 257) on this PC, with a CalDAV and CardDAV server
of the test's.

    python3 tests/dav.py        (make test-dav; it needs the .NET 10 SDK)
"""
import base64, datetime, http.server, os, random, re, sys, threading, uuid

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import reader
from reader import check
from webrig import ROOT, Bridge, empty

CODE, USER, PASSWORD = "TEST-CODE-2345", "me", "s3cret \u03b1"
TODAY = datetime.date.today()
day = lambda n: TODAY + datetime.timedelta(n)
D, C, B = "DAV:", "urn:ietf:params:xml:ns:caldav", "urn:ietf:params:xml:ns:carddav"
esc = lambda s: s.replace("&", "&amp;").replace("<", "&lt;")


class Dav:
    """a server with /dav/, a user there, two calendars and an address book"""
    def __init__(self):
        outer, self.things, self.n, self.asked, self.before = self, {}, 0, [], None

        class H(http.server.BaseHTTPRequestHandler):
            protocol_version = "HTTP/1.1"

            def log_message(self, *a):
                pass

            def answer(self, status, body="", **head):
                b = body.encode()
                self.send_response(status)
                for k, v in head.items():
                    self.send_header(k.replace("_", "-"), v)
                self.send_header("Content-Length", str(len(b)))
                self.end_headers()
                self.wfile.write(b)

            def many(self, of):
                self.answer(207, '<?xml version="1.0"?><d:multistatus xmlns:d="DAV:" xmlns:c="%s" xmlns:b="%s">%s</d:multistatus>' % (C, B, "".join(
                    "<d:response><d:href>%s</d:href><d:propstat><d:prop>%s</d:prop><d:status>HTTP/1.1 200 OK</d:status></d:propstat><d:propstat><d:prop><d:nothing/></d:prop><d:status>HTTP/1.1 404 Not Found</d:status></d:propstat></d:response>" % x for x in of)), Content_Type="application/xml")

            def handle_one(self):
                n = int(self.headers.get("Content-Length") or 0)
                body = self.rfile.read(n).decode()
                outer.asked.append((self.command, self.path, body))
                if self.path.startswith("/.well-known/"):
                    return self.answer(301, Location="/dav/")
                if self.headers.get("Authorization") != "Basic " + base64.b64encode((USER + ":" + PASSWORD).encode()).decode():
                    return self.answer(401)
                if self.path == "/away/":
                    return self.answer(302, Location="http://other.example/dav/")
                if self.command == "PROPFIND":
                    col = "<d:resourcetype><d:collection/>%s</d:resourcetype><d:displayname>%s</d:displayname>%s"
                    comp = '<c:supported-calendar-component-set><c:comp name="%s"/></c:supported-calendar-component-set>'
                    at = {"/dav/": [("/dav/", "<d:resourcetype><d:collection/></d:resourcetype><d:current-user-principal><d:href>/dav/who/me/</d:href></d:current-user-principal>")],
                          "/dav/who/me/": [("/dav/who/me/", "<c:calendar-home-set><d:href>/dav/cal/me/</d:href></c:calendar-home-set><b:addressbook-home-set><d:href>/dav/card/me/</d:href></b:addressbook-home-set>")],
                          "/dav/cal/me/": [("/dav/cal/me/", "<d:resourcetype><d:collection/></d:resourcetype>"), ("/dav/cal/me/tasks/", col % ("<c:calendar/>", "Tasks", comp % "VTODO")),
                                           ("/dav/cal/me/home/", col % ("<c:calendar/>", "Home", comp % "VEVENT")), ("/dav/cal/me/work/", col % ("<c:calendar/>", "Work", comp % "VEVENT"))],
                          "/dav/card/me/": [("/dav/card/me/people/", col % ("<b:addressbook/>", "People", ""))]}.get(self.path)
                    return self.many(at) if at else self.answer(404)
                if self.command == "REPORT":
                    tag = "b:address-data" if "/card/" in self.path else "c:calendar-data"
                    return self.many([(k, "<d:getetag>%s</d:getetag><%s>%s</%s>" % (e, tag, esc(t), tag)) for k, (e, t) in sorted(outer.things.items()) if k.startswith(self.path)])
                if outer.before:                            # (something happens between two requests)
                    outer.before()
                    outer.before = None
                there = outer.things.get(self.path)
                match, none = self.headers.get("If-Match"), self.headers.get("If-None-Match")
                if (match and (not there or there[0] != match)) or (none and there):
                    return self.answer(412)
                if self.command == "PUT":
                    outer.put(self.path, body)
                    return self.answer(204 if there else 201)
                if self.command == "DELETE" and there:
                    del outer.things[self.path]
                    return self.answer(204)
                self.answer(404)

            do_PROPFIND = do_REPORT = do_PUT = do_DELETE = handle_one

        self.server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H)
        self.url = "http://127.0.0.1:%d" % self.server.server_address[1]
        threading.Thread(target=self.server.serve_forever, daemon=True).start()

    def put(self, path, text):
        self.n += 1
        self.things[path] = ('"e%d"' % self.n, text)

    def event(self, name, *lines, at="home", alarm=None):
        l = ["BEGIN:VCALENDAR", "VERSION:2.0", "PRODID:-//x//EN", "BEGIN:VEVENT", "UID:" + name, "DTSTAMP:20260101T000000Z", *lines]
        if alarm:
            l += ["BEGIN:VALARM", "ACTION:DISPLAY", "TRIGGER:" + alarm, "DESCRIPTION:x", "END:VALARM"]
        self.put("/dav/cal/me/%s/%s.ics" % (at, name), "\r\n".join(l + ["X-KEEP:as it was", "END:VEVENT", "END:VCALENDAR", ""]))

    def card(self, name, *lines):
        self.put("/dav/card/me/people/%s.vcf" % name, "\r\n".join(["BEGIN:VCARD", "VERSION:3.0", "UID:" + name, *lines, "X-KEEP:as it was", "END:VCARD", ""]))

    def text(self, name):
        for k, (e, t) in self.things.items():
            if name in k or "\nSUMMARY:" + name in t or "\nFN:" + name in t:
                return t.replace("\r\n", "\n")
        return ""


class Cpc:
    """an Amstrad: its two files, and its number"""
    def __init__(self, b):
        self.b, self.id, self.file, self.last = b, uuid.uuid4().hex[:12], {"calendar": "", "contacts": ""}, {"calendar": "-", "contacts": "-"}

    def sync(self, what="calendar", done=True, take=True, sure=False):
        s, d = self.b.ask("/api/dav/%s?id=%s&last=%s%s" % (what, self.id, self.last[what], "&sure=1" if sure else ""), self.file[what].encode(), {"Key": CODE})
        d = d.decode()
        if s != 200:
            return d.strip()
        head, note, file = d.split("\n", 2)
        n, *count = head.split()
        if take:
            self.file[what] = file
        if done:
            self.last[what] = n
        self.note = note
        return tuple(int(x) for x in count)

    def lines(self, what="calendar"):
        return [l for l in self.file[what].split("\n") if l]

    def edit(self, a, b, what="calendar"):
        assert a in self.file[what], (a, self.file[what])
        self.file[what] = self.file[what].replace(a, b, 1)


def main():
    work = os.path.join(ROOT, "build", "dav")
    os.makedirs(work, exist_ok=True)
    s = Dav()
    ymd = lambda d: d.strftime("%Y%m%d")
    env = dict(LINCPC_DAV_PASSWORD=PASSWORD, TZ="Europe/Athens")
    words = ["--calendar", s.url, "--contacts", s.url + "/dav/", "--dav-user", USER, "--code", CODE]
    monday = day(-TODAY.weekday() - 70)
    utc = datetime.datetime.combine(day(3), datetime.time(16, 30)) - (datetime.datetime(2027, 7 if 4 <= day(3).month <= 9 else 1, 1) - datetime.datetime(2027, 7 if 4 <= day(3).month <= 9 else 1, 1))
    s.event("dentist", "DTSTART;TZID=Europe/Athens:%sT183000" % ymd(day(3)), "DTEND;TZID=Europe/Athens:%sT191500" % ymd(day(3)), "SUMMARY:Dentist\\, the new one", alarm="-PT15M")
    s.event("london", "DTSTART;TZID=Europe/London:%sT100000" % ymd(day(4)), "DURATION:PT1H", "SUMMARY:Call")
    s.event("holiday", "DTSTART;VALUE=DATE:%s" % ymd(day(5)), "DTEND;VALUE=DATE:%s" % ymd(day(8)), "SUMMARY:\u0394\u03b9\u03b1\u03ba\u03bf\u03c0\u03ad\u03c2 \u03c3\u03c4\u03b7\u03bd \u039a\u03c1\u03ae\u03c4\u03b7", alarm="PT8H")
    s.event("weekly", "DTSTART;TZID=Europe/Athens:%sT090000" % ymd(monday), "RRULE:FREQ=WEEKLY;BYDAY=MO", "SUMMARY:Meeting")
    s.event("often", "DTSTART;TZID=Europe/Athens:%sT080000" % ymd(monday), "RRULE:FREQ=WEEKLY;INTERVAL=2;BYDAY=MO,WE", "EXDATE;TZID=Europe/Athens:%sT080000" % ymd(monday + datetime.timedelta(70)), "SUMMARY:Gym")
    s.event("old", "DTSTART:20200101T100000Z", "SUMMARY:Long ago")
    s.event("off", "DTSTART:%sT100000Z" % ymd(day(2)), "STATUS:CANCELLED", "SUMMARY:Not at all")
    s.event("elsewhere", "DTSTART:%sT100000Z" % ymd(day(2)), "SUMMARY:Of work", at="work")
    with Bridge(os.path.join(work, "bridge"), *words, env=env) as b:
        check("only with the code", b.ask("/api/dav/calendar?id=12345678", b"")[0] == 401)
        t = b.ask("/api/bridge")[1].decode().split("\n")
        check("the bridge says that it has them", "calendar" in t and "contacts" in t, t)
        a = Cpc(b)
        a.file["calendar"] = "# mine\n%s 12:00 - - Of the Amstrad\n" % day(1)
        r = a.sync()
        l = a.lines()
        check("the first time: both have all", r[1:] == (1, 0) and "Of the Amstrad" in s.text("Of the Amstrad"), (r, l))
        check("an event with its time here, its alarm", "%s 18:30 - 15 Dentist, the new one" % day(3) in l, l)
        check("one of another zone, by the clock here", "%s 12:00 - - Call" % day(4) in l, l)
        check("a whole day, told at nine less so much; Greek, cut where the line ends", "%s --:-- - 60 \u0394\u03b9\u03b1\u03ba\u03bf\u03c0\u03ad\u03c2 \u03c3\u03c4\u03b7\u03bd \u039a\u03c1\u03ae" % day(5) in l, l)
        check("one that comes every week is one line", "%s 09:00 w - Meeting" % monday in l and sum("Meeting" in x for x in l) == 1, l)
        gym = [x for x in l if x.endswith("Gym")]
        want = [d for d in (monday + datetime.timedelta(14 * k + e) for k in range(40) for e in (0, 2)) if d >= day(-31) and d != monday + datetime.timedelta(70)][:10]
        check("one that comes in another way: its next days, but for the one that is left out", [x[:10] for x in gym] == [str(d) for d in want], (gym, want))
        check("neither what was long ago, nor what was called off, nor another calendar's", not any(w in x for x in l for w in ("Long ago", "Not at all", "Of work")), l)
        check("the remark stays, and they lie by their dates", l[0] == "# mine" and l[1:] == sorted(l[1:]))
        new = s.text("Of the Amstrad")
        check("what went to the server", "\nBEGIN:VEVENT\n" in new and "DTSTART:%s" % ymd(day(1)) in new and "DTEND:" in new and "VALARM" not in new, new)
        check("once more: nothing to do", a.sync() == (0, 0, 0) and a.lines() == l)
        # ---- changed here
        a.edit("18:30 - 15 Dentist, the new one", "19:00 - 30 Dentist, the new one")
        r = a.sync()
        t = s.text("dentist")
        hour = (datetime.datetime.combine(day(3), datetime.time(19)).replace(tzinfo=__import__("zoneinfo").ZoneInfo("Europe/Athens"))).astimezone(datetime.timezone.utc)
        check("another time and another alarm: the event there is changed, and lasts as long as before", r == (0, 1, 0) and "DTSTART:" + hour.strftime("%Y%m%dT%H%M%SZ") in t
              and "DTEND:" + (hour + datetime.timedelta(minutes=45)).strftime("%Y%m%dT%H%M%SZ") in t and "TRIGGER:-PT30M" in t and t.count("VALARM") == 2, (r, t))
        check("   and all else of it stays", "X-KEEP:as it was" in t and "SUMMARY:Dentist\\, the new one" in t and "UID:dentist" in t, t)
        a.edit("w - Meeting", "m - Meeting of all; really")
        a.sync()
        t = s.text("weekly")
        check("another text, and how it comes again", "RRULE:FREQ=MONTHLY\n" in t and "SUMMARY:Meeting of all\\; really" in t, t)
        a.file["calendar"] += "%s --:-- y 120 \u0395\u03c0\u03ad\u03c4\u03b5\u03b9\u03bf\u03c2, \u03bd\u03b1\u03b9\n" % day(9)
        a.sync()
        t = s.text("\u0395\u03c0\u03ad\u03c4\u03b5\u03b9\u03bf\u03c2")
        check("a whole day that comes every year", "DTSTART;VALUE=DATE:" + ymd(day(9)) in t and "DTEND;VALUE=DATE:" + ymd(day(10)) in t and "RRULE:FREQ=YEARLY" in t and "TRIGGER:PT420M" in t, t)
        check("   and it comes back as it went", a.sync() == (0, 0, 0) and any("y 120 \u0395\u03c0" in x for x in a.lines()), a.lines())
        a.edit("%s 12:00 - - Call\n" % day(4), "")
        check("deleted here: gone there", a.sync() == (0, 0, 1) and not s.text("london"))
        a.edit(gym[0] + "\n", "")
        check("a day of what it cannot change comes back", a.sync() == (1, 0, 0) and gym[0] in a.lines() and s.text("often"))
        # ---- changed there
        s.event("dentist", "DTSTART;TZID=Europe/Athens:%sT183000" % ymd(day(6)), "SUMMARY:Dentist again")
        s.event("more", "DTSTART;TZID=Europe/Athens:%sT070000" % ymd(day(7)), "SUMMARY:Early")
        del s.things["/dav/cal/me/home/holiday.ics"]
        r = a.sync()
        check("changed, new and deleted there", r == (2, 0, 0) and "%s 18:30 - - Dentist again" % day(6) in a.lines() and "%s 07:00 - - Early" % day(7) in a.lines() and not any("\u0394\u03b9\u03b1" in x for x in a.lines()), (r, a.lines()))
        # ---- both
        a.edit("Early", "Late")
        s.event("more", "DTSTART;TZID=Europe/Athens:%sT073000" % ymd(day(7)), "SUMMARY:Earlier")
        check("changed on both sides: the server's is taken, and it is said", a.sync() and "%s 07:30 - - Earlier" % day(7) in a.lines() and not any("Late" in x for x in a.lines()) and "1 changed on both sides" in a.note, (a.note, a.lines()))
        a.edit("%s 07:30 - - Earlier\n" % day(7), "")
        s.event("more", "DTSTART;TZID=Europe/Athens:%sT074500" % ymd(day(7)), "SUMMARY:Earliest")
        a.sync()
        check("deleted here and changed there: it stays", "%s 07:45 - - Earliest" % day(7) in a.lines() and s.text("more"))
        a.edit("Earliest", "Mine")
        s.before = lambda: s.event("more", "DTSTART;TZID=Europe/Athens:%sT075000" % ymd(day(7)), "SUMMARY:In between")
        a.sync()
        check("changed there at the same moment: the same", "In between" in s.text("more"), s.text("more"))
        a.sync()
        # ---- answers that are lost
        a.file["calendar"] += "%s 10:00 - - New one\n" % day(11)
        a.edit("In between", "Changed one") if any("In between" in x for x in a.lines()) else None
        n = len(s.things)
        a.sync(done=False, take=False)
        check("the answer is lost: what went there is there", len(s.things) == n + 1)
        r = a.sync()
        check("   and nothing is twice after the next time", len(s.things) == n + 1 and r[1:] == (0, 0) and sum("New one" in x for x in a.lines()) == 1 and sum("Changed one" in x for x in a.lines()) == 1, (r, a.lines()))
        s.event("latest", "DTSTART;TZID=Europe/Athens:%sT110000" % ymd(day(12)), "SUMMARY:Latest")
        a.sync(done=False)
        check("only the word that it was written is lost: nothing is deleted", a.sync() == (0, 0, 0) and s.text("latest"))
        # ---- it was switched off before it had saved: an older file, and that one's number
        old = a.file["calendar"], a.last["calendar"]
        for k in range(3):
            s.event("later%d" % k, "DTSTART;TZID=Europe/Athens:%sT1%d0000" % (ymd(day(13)), k), "SUMMARY:Later %d" % k)
            a.sync()
        n = len(s.things)
        a.file["calendar"], a.last["calendar"] = old
        check("an Amstrad that comes back with what it had three times ago deletes nothing", a.sync() == (3, 0, 0) and len(s.things) == n and sum("Later" in x for x in a.lines()) == 3, a.lines())
        # ---- an empty file is none that somebody emptied
        was = a.file["calendar"]
        a.file["calendar"] = ""
        r = a.sync()
        check("all missing here: not deleted there without a question", isinstance(r, str) and "missing here" in r and "davsync -d" in r, r)
        o = Cpc(b)
        n = len(s.things)
        check("a second Amstrad gets all and deletes nothing", o.sync()[1:] == (0, 0) and len(s.things) == n and len(o.lines()) == len([x for x in was.split("\n") if x]) - 1, o.lines())
        a.file["calendar"] = was
        o.edit("Latest", "Latest of all")
        o.sync()
        a.sync()
        check("what one changes the other gets", any("Latest of all" in x for x in a.lines()))
        few = Cpc(b)
        few.sync()
        few.file["calendar"] = "\n".join(few.lines()[:1]) + "\n"
        r = few.sync(sure=True)
        check("with -d they are deleted", r[2] > 2, r)
        # ---- many
        for k in range(200):
            s.event("many%03d" % k, "DTSTART;VALUE=DATE:%s" % ymd(day(20 + k)), "SUMMARY:Number %d" % k)
        r = a.sync()
        have = [x for x in a.lines() if "Number" in x]
        check("more than there is room for: the nearest, and it is said", len([x for x in a.lines() if x[0] != "#"]) <= 110 and "Number 0" in have[0] and len(have) > 60 and "more there have no room" in a.note, (len(have), a.note))
        n = len(s.things)
        check("   and the others are not deleted for it", a.sync() == (0, 0, 0) and len(s.things) == n)
        # ---- contacts
        s.card("maria", "FN:Maria Papa", "N:Papa;Maria;;;", "item1.EMAIL;TYPE=HOME:maria@example.org", "EMAIL;TYPE=WORK:work@example.org", "TEL;TYPE=CELL:210 555 0101", "TEL:999", "BDAY:1980-05-17", "NOTE:Likes cats\\, and\\n dogs")
        s.card("nikos", "FN:\u039d\u03af\u03ba\u03bf\u03c2 \u0391\u03c3\u03c4\u03ad\u03c1\u03b7\u03c2", "BDAY:--0517")
        s.card("apple", "N:Jobs;Steve;;;", "BDAY;value=date:1604-02-24", "PHOTO;ENCODING=b:" + "QUJD" * 3000)
        s.card("list", "FN:A list", "X-ADDRESSBOOKSERVER-KIND:group")
        a.file["contacts"] = "# people\nAnna Out\tanna@example.org\t\t\tof the Amstrad\n"
        r = a.sync("contacts")
        l = a.lines("contacts")
        check("contacts: both have all", r == (3, 1, 0) and "Maria Papa\tmaria@example.org\t210 555 0101\t1980-05-17\tLikes cats, and  dogs" in l and "\u039d\u03af\u03ba\u03bf\u03c2 \u0391\u03c3\u03c4\u03ad\u03c1\u03b7\u03c2\t\t\t05-17" in l and "Steve Jobs\t\t\t02-24" in l and len(l) == 5, (r, l))
        t = s.text("Anna Out")
        check("one of ours there", "FN:Anna Out\n" in t and "N:Out;Anna;;;\n" in t and "EMAIL;TYPE=INTERNET:anna@example.org\n" in t and "NOTE:of the Amstrad" in t and "TEL" not in t, t)
        a.edit("maria@example.org\t210 555 0101", "maria@new.example\t210 555 0102", "contacts")
        a.sync("contacts")
        t = s.text("Maria Papa")
        check("changed: the first address and telephone, the others stay", "item1.EMAIL;TYPE=HOME:maria@new.example" in t and "TEL;TYPE=CELL:210 555 0102" in t and "work@example.org" in t and "TEL:999" in t and "X-KEEP" in t and "NOTE:Likes cats\\, and\\n dogs" in t, t)
        a.edit("Steve Jobs", "Steve P. Jobs", "contacts")
        a.sync("contacts")
        t = s.text("apple")
        check("a photograph in it goes back whole, in short lines", "QUJD" * 3000 in t.replace("\n ", "") and max(len(x) for x in t.split("\n")) <= 75 and "FN:Steve P. Jobs" in t, t[:300])
        a.edit("Anna Out\tanna@example.org\t\t\tof the Amstrad\n", "", "contacts")
        check("deleted", a.sync("contacts") == (0, 0, 1) and not s.text("Anna Out"))
        # ---- at random: two Amstrads and the server, until all are quiet
        rnd = random.Random(257)
        for k in [k for k in s.things if "/cal/" in k]:
            del s.things[k]
        two = [Cpc(b), Cpc(b)]
        count = 0
        for k in range(60):
            for c in two:
                for _ in range(rnd.randrange(3)):
                    l, x = c.lines(), rnd.random()
                    if x < .5 or not l:
                        l.append("%s %02d:%02d %s %s Thing %d" % (day(rnd.randrange(60)), rnd.randrange(24), rnd.randrange(60), rnd.choice("---dwmy"), rnd.choice(["-", "0", "15"]), count))
                        count += 1
                    elif x < .75:
                        l.remove(rnd.choice(l))
                    else:
                        i = rnd.randrange(len(l))
                        l[i] = l[i][:10] + " %02d:00" % rnd.randrange(24) + l[i][16:]
                    c.file["calendar"] = "".join(y + "\n" for y in sorted(l))
                take = rnd.random() < .9        # (it says so when it has written it, not before)
                r = c.sync(done=take and rnd.random() < .9, take=take, sure=True)
                assert not isinstance(r, str), r
        for c in two * 3:
            c.sync(sure=True)
        for k, (e, t) in s.things.items() if os.environ.get("SHOW") else ():
            m = re.search("SUMMARY:(.*?)\r", t)
            if m and sum(x.endswith(" " + m[1]) for x in two[0].lines()) != 1:
                print(k, t)
        print("\n".join(two[0].lines())) if os.environ.get("SHOW") else None
        names = lambda l: sorted(x[19:].split(" ", 1)[1] for x in l)
        check("sixty rounds of changes by two at random, one answer in ten lost: all have the same, nothing twice", two[0].lines() == two[1].lines() and len(set(names(two[0].lines()))) == len(two[0].lines()) == len([k for k in s.things if "/cal/me/home" in k])
              and len(two[0].lines()) > 10, (len(two[0].lines()), len(two[1].lines()), len(s.things)))
        log = b.said()
        check("nothing went wrong in the bridge, and it says nothing of what is in them", "fail:" not in log and "Exception" not in log and "Maria" not in log and "s3cret" not in log, log[-1500:])
    s.event("elsewhere", "DTSTART:%sT100000Z" % ymd(day(2)), "SUMMARY:Of work", at="work")
    with Bridge(os.path.join(work, "bridge"), *words, "--calendar-name", "work", env=env) as b:
        a = Cpc(b)
        a.sync()
        check("a calendar by its name", a.lines() == ["%s %02d:00 - - Of work" % (day(2), 13 if 4 <= day(2).month <= 9 else 12)], a.lines())
    for what, w, e, say in (("a wrong password", words, dict(LINCPC_DAV_PASSWORD="x"), "does not take the name and the password"), ("no such calendar", words + ["--calendar-name", "Nope"], env, 'no "Nope" there, but: Home, Work'),
                            ("sent to another server: the password stays", ["--calendar", s.url + "/away/"] + words[4:], env, "sends one to other.example"), ("nobody there", ["--calendar", "http://127.0.0.1:1/"] + words[4:], env, "cannot be reached")):
        with Bridge(os.path.join(work, "bridge"), *w, env=dict(env, **e)) as b:
            r = Cpc(b).sync()
            check(what, isinstance(r, str) and say in r, r)
    print("dav: " + ("all ok" if not reader.bad else "%d FAILED" % reader.bad))
    return 1 if reader.bad else 0


if __name__ == "__main__":
    sys.exit(main())
