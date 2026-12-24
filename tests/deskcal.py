#!/usr/bin/env python3
"""Test Calendar and its reminders (sdk/desk: calendar.cpp, calwatch.cpp, cal.h; plan item 205).

    python3 tests/deskcal.py [SHOTS]   (or: make test-deskcal; the 1MB emulator)

The months as Python's calendar has them, days chosen with the mouse and the keys; entries typed, with a
time and without, in Greek, written anew, made to come again, taken away: after each the file is
what it must be, and the days that have something are marked as a model here says. Then the clock is set
to just before what is to be told: the window comes, puts off for ten minutes, comes again; what fell due
while the desktop was not there is told at its next start, once.
"""
import calendar, datetime, os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import deskrig
bad = 0
T = "Calendar"


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        bad += 1
        if show is not None:
            print(show() if callable(show) else show)
    return ok


def comes(e, day):                      # does an entry (its fields as in the file) fall on that day?
    first, rep = datetime.date.fromisoformat(e[0]), e[2]
    if day < first:
        return False
    last = calendar.monthrange(day.year, day.month)[1]
    there = day.day == first.day or day.day == last and first.day > last
    return day == first or rep == "d" or rep == "w" and (day - first).days % 7 == 0 or rep == "m" and there \
        or rep == "y" and there and day.month == first.month


def main():
    rig = deskrig.Desk("calendar", [("build/desk/DESKCAL", "/usr/bin/deskcal"), ("build/desk/CALWATCH", "/usr/bin/calwatch"),
                                    ("sdk/desk/calendar.auto", "/usr/share/desk/auto/calendar")],
                       apps=[("sdk/desk/calendar.app", "calendar")], shots=next(iter(sys.argv[1:]), None),
                       dirs=["/usr/share/desk/auto"])
    s = rig.s
    check("installed: the desktop, Calendar, calwatch", not rig.failed, rig.failed)
    s.line("date 24/12/2026 12:00; clear", settle=60)
    s.line("echo '# my own line' > /root/.calendar", settle=60)
    rig.startx("1 0 2 1")
    check("calwatch starts with the desktop", rig.wait(lambda: rig.data("calwatch"), 40))
    check("Calendar from the start menu", rig.start(T) and rig.wait(lambda: rig.win(T)), rig.windows)
    rig.idle("deskcal")
    today, entries = datetime.date(2026, 12, 24), []

    def page():                         # the month's days: {day: (marked, today, chosen)}, and the lines below
        g = rig.grid(T)
        out = {}
        for r in range(1, 7):
            for c in range(7):
                cell = g[r][c * 5:c * 5 + 5]
                t = bytes(v & 127 for v in cell).decode()
                if t[1:3].strip():
                    out[int(t[1:3])] = (t[3] == "*", t[0] == "[" and t[4] == "]", bool(cell[1] & 128), (r - 1) * 7 + c)
        return out, [bytes(v & 127 for v in l).decode().rstrip() if max(l) < 128 or k == 0 else l for k, l in enumerate(g[7:16])]

    def right(what, day):               # the month of that day, that day chosen, everything marked as it must be
        p, l = page()
        n = calendar.monthrange(day.year, day.month)[1]
        first = datetime.date(day.year, day.month, 1).weekday()
        want = {d: (any(comes(e, datetime.date(day.year, day.month, d)) for e in entries),
                    datetime.date(day.year, day.month, d) == today, d == day.day, first + d - 1) for d in range(1, n + 1)}
        ok = p == want and rig.label(T).strip() == day.strftime("%B %Y") and l[0].split("  ")[0].strip() == "%s %d %s" % (
            day.strftime("%A"), day.day, day.strftime("%B"))
        return check(what, ok, lambda: (rig.label(T), l[0], {k: (p.get(k), want.get(k)) for k in set(p) | set(want) if p.get(k) != want.get(k)}))

    def click(day):
        k = datetime.date(day.year, day.month, 1).weekday() + day.day - 1
        rig.cell(T, 1 + k // 7, k % 7 * 5 + 2)
        rig.idle("deskcal")

    right("December 2026: the 24th is today", today)
    rig.shot("month")
    day = today
    for _ in range(3):
        rig.push(T, ">")
        rig.idle("deskcal")
    right(">: three months on", datetime.date(2027, 3, 24))
    for _ in range(15):
        rig.push(T, "<")
    rig.idle("deskcal")
    right("<: the December before", datetime.date(2025, 12, 24))
    click(datetime.date(2025, 12, 31))
    rig.push(T, ">")
    rig.push(T, ">")
    rig.idle("deskcal")
    right("a click on the 31st, and two months on: the 28th of February", datetime.date(2026, 2, 28))
    rig.push(T, "Today")
    rig.idle("deskcal")
    right("Today", today)

    def written():                      # the file's lines
        t = rig.shell("clear; cat /root/.calendar; echo .end")
        t = [l.rstrip() for l in t[1:]]
        return t[:t.index(".end")] if ".end" in t else t

    def file(what):
        want = ["# my own line"] + [" ".join(str(v) for v in e) for e in sorted(entries, key=lambda e: (e[0], e[1] if e[1] != "--:--" else "99"))]
        got = written()
        return check(what, got == want, lambda: (got, want))

    def lines():
        return [rig.text(T)[k].rstrip() for k in range(8, 16)]

    s.type("18:30 Dentist\n")
    rig.idle("deskcal")
    entries.append(["2026-12-24", "18:30", "-", "15", "Dentist"])
    check("typed: an entry with a time, told 15 minutes before", lines()[0].split() == ["18:30", "Dentist", "!"], lines)
    right("its day is marked", today)
    file("the file has it, the line with a # stays")
    s.type("Christmas is near\n")
    s.type("9:05 Post\n")
    rig.idle("deskcal")
    entries.append(["2026-12-24", "--:--", "-", "-", "Christmas is near"])
    entries.append(["2026-12-24", "09:05", "-", "15", "Post"])
    check("two more: one of the whole day, first; the others by their times", [l.split()[0] for l in lines()[:3]] == ["Christmas", "09:05", "18:30"], lines)
    file("and in the file")
    # ---- how it comes again
    rig.cell(T, 9, 8)                   # (Post)
    rig.idle("deskcal")
    b = lambda: [c[7] for c in rig.controls(T) if c[0] == 2]
    check("a click: its text in the field, its buttons", "Tell: 15 min" in b() and "Again: no" in b(), b)
    s.type("\x7f" * 10 + "10:15 Bank\n")
    rig.idle("deskcal")
    entries[2] = ["2026-12-24", "10:15", "-", "15", "Bank"]
    file("written anew")
    for k, (rep, name) in enumerate((("d", "day"), ("w", "week"), ("m", "month"), ("y", "year"), ("-", "no"), ("d", "day"), ("w", "week"))):
        rig.push(T, b()[3])
        rig.idle("deskcal")
        entries[2][2] = rep
        if k < 5 or k == 6:
            right("Again: %s: the days that have it" % name, today)
    for want, name in (("30", "30 min"), ("60", "1 hour"), ("1440", "1 day"), ("-", "no"), ("0", "then")):
        rig.push(T, b()[4])
        rig.idle("deskcal")
        entries[2][3] = want
        if not check("Tell: %s" % name, "Tell: " + name in b(), b):
            break
    file("both in the file")
    rig.push(T, ">")
    rig.idle("deskcal")
    right("January: every Thursday", datetime.date(2027, 1, 24))
    click(datetime.date(2027, 1, 31))
    s.type("Rent\n")
    rig.idle("deskcal")
    for _ in range(3):
        rig.push(T, b()[3])
    rig.idle("deskcal")
    entries.append(["2027-01-31", "--:--", "m", "-", "Rent"])
    rig.push(T, ">")
    rig.idle("deskcal")
    right("each 31st: in February on the 28th", datetime.date(2027, 2, 28))
    rig.shot("feb")
    rig.push(T, "Today")
    rig.idle("deskcal")
    rig.cell(T, 8, 8)
    rig.push(T, "Delete")
    rig.idle("deskcal")
    del entries[1]
    right("Delete", today)
    file("one line less")
    n = 9
    for k in range(n):
        s.type("%d:00 Thing %d\n" % (8 + k, k))
        rig.idle("deskcal")
        entries.append(["2026-12-24", "%02d:00" % (8 + k), "-", "15", "Thing %d" % k])
    rig.idle("deskcal")
    l = lines()
    rig.cell(T, 7, 33)
    rig.idle("deskcal")
    m = lines()
    check("more than fit: the rest with a click on v", len([x for x in l if x]) == 8 and l[0].split()[0] == "08:00" and m[-1].split()[:2] == ["18:30", "Dentist"], (l, m))
    file("all in the file")

    # ---- the reminders
    rig.close(T, 100)
    rig.wait(lambda: not rig.data("deskcal"), 40)
    rig.shell("clear; grep -v Thing .calendar > c; cp c .calendar; rm c; date 24/12/2026 18:14:30")
    s.fkey(1)
    entries = [e for e in entries if "Thing" not in e[4]]
    W = "Reminder"
    ok = rig.wait(lambda: rig.shown(W), 1000, 4)
    check("18:15: the dentist is at 18:30, a window says so", ok and rig.label(W, 0) == "18:30 Dentist", lambda: (rig.windows(), ok and rig.label(W, 0)))
    check("with a sound", rig.wait(lambda: any(v & 15 for v in s.cpc.psg_regs()[8:11]), 200, 1), lambda: s.cpc.psg_regs())
    rig.shot("remind")
    if ok:
        s.frames(150)
        rig.push(W, "Again in 10 minutes")
        rig.wait(lambda: not rig.win(W), 20)
        s.frames(3500)
        check("put off: it is gone", not rig.win(W))
        rig.shell("clear; date 24/12/2026 18:24:40")
        s.fkey(1)
        check("ten minutes later it is there again", rig.wait(lambda: rig.shown(W), 160) and rig.label(W, 0) == "18:30 Dentist")
        s.frames(100)
        rig.push(W, "OK")
        check("OK: it is gone", rig.wait(lambda: not rig.win(W), 40), rig.windows)
    # while the desktop is off
    s.fkey(1)
    s.frames(50)
    rig.click(5, 194, 60)
    left = rig.margin("calwatch", "CALWATCH", 14)
    print("      (calwatch's stack: %d bytes untouched)" % left)
    pid = rig.running("desk")[0][0]
    rig.shell("clear; kill -9 %d" % pid)
    s.frames(1200)
    check("the desktop has ended, and calwatch after it", rig.wait(lambda: not rig.data("calwatch"), 200), lambda: rig.running("calwatch"))
    s.line("clear; date 31/12/2026 11:00", settle=100)
    s.fkey(1)
    s.frames(100)
    s.line("startx", settle=0)
    ok = rig.wait(lambda: rig.data("desk") and rig.win(W), 400)
    check("the next start, a week later: what fell due within a day", ok and rig.label(W, 0) == "10:15 Bank", lambda: (rig.windows(), rig.label(W, 0)) if rig.data("desk") else s.text())
    if ok:
        s.frames(200)
        rig.push(W, "OK")
        s.frames(3300)
        check("once", not rig.win(W))
    print("calendar: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return bad


if __name__ == "__main__":
    sys.exit(1 if main() else 0)
