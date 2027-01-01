#!/usr/bin/env python3
"""Test Contacts and who uses its file: Calendar, the reminders, Mail (plan item 236).

    python3 tests/deskcont.py [SHOTS]   (or: make test-deskcont; the 1MB emulator)

On the PC the files: ~/.contacts (people.h) and .vcf (vcf.h), as three kinds of programs write them, with the
sanitizers. On the desktop: people written, changed, taken away, looked for by typing; after each the file is what it must
be; a .vcf file brought in and written; the birthdays in Calendar and told on their day; TAB in Mail's To:.
"""
import os, re, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
bad = 0
T = "Contacts"
D = "build/desk/"


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what), flush=True)
    if not ok:
        bad += 1
        if show is not None:
            print("     ", str(show() if callable(show) else show)[:1500], flush=True)
    return ok


VCF = """BEGIN:VCARD\r
VERSION:3.0\r
N:Papa;Maria;;;\r
FN:Maria Papa\r
item1.EMAIL;type=INTERNET;type=HOME:maria@example.org\r
EMAIL;type=WORK:work@example.org\r
TEL;type=CELL:+30 210 555 0101\r
BDAY:1980-05-17T00:00:00Z\r
PHOTO;ENCODING=b;TYPE=JPEG:%s\r
NOTE:Likes chess\\, tea\\nand a very long note that goes on on the next li\r
 ne of the file\r
END:VCARD\r
BEGIN:VCARD
VERSION:2.1
N;CHARSET=UTF-8;ENCODING=QUOTED-PRINTABLE:=CE=A0=CE=B1=CF=80=CF=80=CE=\\B1=CF=82;=CE=9D=CE=AF=CE=BA=CE=BF=CF=82;;;
TEL;CELL:6900000000
BDAY:--0229
END:VCARD
BEGIN:VCARD
VERSION:4.0
FN;CHARSET=UTF-8;ENCODING=QUOTED-PRINTABLE:=CE=95=CE=BB=CE=AD=CE=BD=CE=B7 =
=CE=A7=2E
TEL;VALUE=uri:tel:+1-555-0100
BDAY:19991231
END:VCARD
BEGIN:VCARD
VERSION:3.0
EMAIL:only@example.org
BDAY:1604-01-02
END:VCARD
BEGIN:VCARD
VERSION:3.0
END:VCARD""".replace("\\B1", "B1") % "\r\n ".join(["QUJD" * 18] * 60)
WANT = ["Maria Papa\tmaria@example.org\t+30 210 555 0101\t1980-05-17\tLikes chess, tea and a very long note that goes on on the n",
        "Νίκος Παππας\t\t6900000000\t02-29", "Ελένη Χ.\t\t+1-555-0100\t1999-12-31", "only@example.org\tonly@example.org\t\t01-02"]


def on_pc():
    work = tempfile.mkdtemp(prefix="cont")
    exe = work + "/people"
    r = subprocess.run(["g++", "-std=c++11", "-funsigned-char", "-Wall", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined", "-o", exe,
                        os.path.join(ROOT, "tests/people/pc.cpp")], capture_output=True, text=True)
    if not check("people.h and vcf.h build cleanly with g++", r.returncode == 0 and not r.stderr, r.stderr[:2000]):
        return

    def run(*a):
        r = subprocess.run([exe, *a], capture_output=True)
        if r.returncode or r.stderr:
            check("runs", False, (a, r.stderr.decode()[:1500]))
        return r.stdout.decode("utf-8", "replace")
    f = work + "/f"
    open(f, "w", newline="").write(VCF)
    check("a .vcf file: vCard 3.0 with a photograph and folded lines, 2.1 in quoted-printable, 4.0", run("in", f).split("\n")[:-1] == WANT, lambda: run("in", f))
    open(f, "wb").write(bytes(i * 7 & 255 for i in range(5000)) + b"\nBEGIN:VCARD\nFN:x\nEND:VCARD" + b"BEGIN:VCARD\nN\nEMAIL\n;:\n:;")
    check("what is none", run("in", f) in ("", "x\n"), lambda: run("in", f))
    open(f, "w").write("# a line\n\nMaria Papa\tmaria@example.org\t210\t1980-05-17\tnote\r\nAb\nΝίκος Παππάς\t\t\t05-17\nX\ta@b\t\t5-5-5-5\nY\t" + "ω" * 300)
    l = run("lines", f).split("\n")
    check("the lines of ~/.contacts, their parts", l[:4] == ["Maria Papa|maria@examp|210|1980-05-17|note|17/5/1980", "Ab|||||0/0/0", "Νίκος |||05-17||17/5/0", "X|a@b||5-5-5-5||0/0/0"]
          and l[4] == "Y|" + "ω" * 5 + "||||0/0/0", l)
    open(f, "w").write("Maria Papa\tmaria@example.org\nMario Rossi\tmario@example.org\nNikos Papas\t\nEva\tE.Papa@example.org")
    for typed, times, want in (("mar", 1, "1 maria@example.org"), ("mar", 2, "1 1 mario@example.org"), ("mar", 3, "1 1 1 maria@example.org"), ("x@y, PAPA", 1, "1 x@y, maria@example.org"),
                               ("e.p", 1, "1 E.Papa@example.org"), ("nik", 1, "0 nik"), ("", 1, "0 "), ("a, ", 1, "0 a, "), ("rossi", 2, "1 1 mario@example.org"), ("x" * 90 + ",mar", 1, "0 " + "x" * 90 + ",mar")):
        check("TAB after %r, %d times" % (typed[-12:], times), run("tab", f, typed, str(times)) == want + "|1\n", lambda: run("tab", f, typed, str(times)))


def main():
    import deskrig
    shots = next(iter(sys.argv[1:]), None)
    work = tempfile.mkdtemp(prefix="cont")
    open(work + "/in.txt", "w", newline="").write(VCF)
    open(work + "/c.txt", "w").write("# mine\nZoe\tzoe@example.org\nAnna Karr\tanna@example.org\t210\t1990-12-24\n")
    rig = deskrig.Desk("contacts", [(D + "DESKCONT", "/usr/bin/deskcont"), (D + "DESKCAL", "/usr/bin/deskcal"), (D + "CALWATCH", "/usr/bin/calwatch"),
                                    (D + "DESKMAIL", "/usr/bin/deskmail"), (D + "DESKOPEN", "/usr/bin/deskopen"), ("build/MAIL", "/usr/bin/mail"),
                                    ("sdk/desk/calendar.auto", "/usr/share/desk/auto/calendar"), (work + "/in.txt", "/root/in.vcf"), (work + "/c.txt", "/root/.contacts")],
                       apps=[("sdk/desk/contacts.app", "contacts"), ("sdk/desk/calendar.app", "calendar")], shots=shots, dirs=["/usr/share/desk/auto"])
    s = rig.s
    check("installed", not rig.failed, rig.failed)
    s.line("date 24/12/2026 07:30; mail --setup; clear", settle=200)
    rig.startx("1 0 2 1")
    check("Contacts from the start menu", rig.start(T) and rig.wait(lambda: rig.win(T)), rig.windows)
    rig.wait(lambda: rig.brim("deskcont", "DESKCONT"), 60, 1)
    rig.idle("deskcont")

    def names():
        return [r[:21].rstrip() for r in rig.page(T)[0] if r[:21].strip()]

    def card():
        t = rig.page(T)[0]
        return [t[1 + k * 2][30:].rstrip() for k in range(5)]

    def file():
        t = [l.rstrip() for l in rig.shell("clear; cat /root/.contacts; echo .end")[1:]]
        s.fkey(1)
        s.frames(60)
        return t[:t.index(".end")] if ".end" in t else t

    say = lambda: rig.label(T)
    check("the people of the file, by their names; the first chosen", names() == ["Anna Karr", "Zoe"] and card() == ["Anna Karr", "anna@example.org", "210", "24/12/1990", ""] and say() == "2 people",
          lambda: (names(), card(), say()))
    s.press(deskrig.DOWN)
    rig.idle("deskcont")
    check("the cursor keys", card()[:2] == ["Zoe", "zoe@example.org"] and [r[:3] for r, a in zip(*rig.page(T)) if a[0] == 3] == ["Zoe"], card)
    rig.push(T, "New")
    rig.idle("deskcont")
    s.type("Maria Papa\nmaria@example.org\n210 555\n")
    rig.idle("deskcont")
    s.type("17.13.1980\n")
    rig.idle("deskcont")
    check("a birthday that is none: said, and nothing kept", "Like 17/5" in say() and card()[3].startswith("17.13.1980"), lambda: (say(), card()))
    s.type("\x7f" * 10 + "17/5/1980\nplays chess\n")
    rig.idle("deskcont")
    check("New: a person, a line after the other", names() == ["Anna Karr", "Maria Papa", "Zoe"] and card() == ["Maria Papa", "maria@example.org", "210 555", "17/5/1980", "plays chess"] and say() == "3 people",
          lambda: (names(), card(), say()))
    rig.shot("person")
    s.type("z")
    rig.idle("deskcont")
    a = card()[0]
    s.type("\x1b")
    rig.idle("deskcont")
    s.type("kar")
    rig.idle("deskcont")
    check("letters typed go to a name, the word within too", (a, card()[0]) == ("Zoe", "Anna Karr"), (a, card()))
    s.type("\x1b")
    rig.cell(T, 1, 2)
    rig.idle("deskcont")
    rig.cell(T, 1, 35)
    rig.idle("deskcont")
    s.type("\x7f" * 10 + "Xenia Papa\n\x1b")
    rig.idle("deskcont")
    check("another name: another place in the list", names() == ["Anna Karr", "Xenia Papa", "Zoe"] and card()[:2] == ["Xenia Papa", "maria@example.org"], lambda: (names(), card()))
    rig.push(T, "New")
    rig.idle("deskcont")
    s.type("Nobo\x1b")
    rig.idle("deskcont")
    check("ESC: a new person is not kept", names() == ["Anna Karr", "Xenia Papa", "Zoe"], names)
    s.type("\x1b")
    rig.idle("deskcont")
    s.type("zoe")
    rig.idle("deskcont")
    rig.push(T, "Delete")
    rig.idle("deskcont")
    rig.push(T, "Sure?")
    rig.idle("deskcont")
    check("Delete, twice", names() == ["Anna Karr", "Xenia Papa"], names)
    f = [re.sub(" +(?=[a-z0-9]+[@ -]|plays)", "|", l) if "@" in l else l for l in file()]     # (the console shows a TAB as blanks)
    check("the file, the line with a # first", f == ["# mine", "Anna Karr|anna@example.org|210|1990-12-24", "Xenia Papa|maria@example.org|210|555|1980-05-17|plays chess"], f)

    # ---- .vcf
    rig.menu(T, 0, 0)
    if check("Import: the file dialog", rig.wait(lambda: any(w[1] == "Open" for w in rig.windows()), 60), rig.windows):
        rig.dialog("in.vcf")
        rig.wait(lambda: len(names()) == 6, 80)
        rig.idle("deskcont")
        check("four people more", names() == ["Anna Karr", "Maria Papa", "only@example.org", "Xenia Papa", "Ελένη Χ.", "Νίκος Παππας"] and say() == "4 new", lambda: (names(), say()))
        rig.menu(T, 0, 0)
        rig.wait(lambda: any(w[1] == "Open" for w in rig.windows()), 60)
        rig.dialog("in.vcf")
        rig.idle("deskcont")
        check("once more: they are here", len(names()) == 6 and say() == "0 new, 4 were here", lambda: (names(), say()))
        rig.shot("import")
    rig.menu(T, 0, 1)
    if check("Export", rig.wait(lambda: any(w[1].startswith("Save") for w in rig.windows()), 60), rig.windows):
        rig.dialog("out.vcf")
        rig.idle("deskcont")
        ok = say() == "Written"
        t = "\n".join(l.rstrip() for l in rig.shell("clear; head -9 /root/out.vcf"))
        s.fkey(1)
        s.frames(60)
        check("a .vcf file with them", ok and "FN:Anna Karr\nN:Karr;Anna;;;\nEMAIL:anna@example.org\nTEL:210\nBDAY:1990-12-24\nEND:VCARD" in t, (say(), t))
    left = rig.margin("deskcont", "DESKCONT", 41)
    print("      (its stack: %d bytes untouched)" % left)
    check("room on its stack", left > 200)

    # ---- the calendar
    W = "Reminder"
    rig.shell("clear; date 24/12/2026 08:59:40")
    s.fkey(1)
    ok = rig.wait(lambda: rig.shown(W), 1000, 4)
    check("9:00 on the birthday: a window says so", ok and rig.label(W, 0) == "Birthday: Anna Karr, 36", lambda: (rig.windows(), ok and rig.label(W, 0)))
    if ok:
        s.frames(150)
        rig.push(W, "OK")
        rig.wait(lambda: not rig.win(W), 40)
    rig.close(T, 100)
    check("Calendar", rig.start("Calendar") and rig.wait(lambda: rig.win("Calendar")), rig.windows)
    rig.wait(lambda: rig.brim("deskcal", "DESKCAL"), 60, 1)
    rig.idle("deskcal")
    g = rig.page("Calendar")[0]
    check("the birthday is marked, and in its day", "24*" in " ".join(g[1:7]).replace(" ", " ") and g[8].startswith("B-day Anna Karr, 36") and "31*" in " ".join(g[1:7]), g)
    s.press(deskrig.DOWN)
    rig.idle("deskcal")
    g = rig.page("Calendar")
    check("Greek letters are shown", g[0][8].startswith("B-day Ελένη Χ., 27") and g[1][8][0] == 2, g[0][7:10])
    rig.shot("greek")
    s.press(deskrig.UP)
    rig.idle("deskcal")
    s.type("19:00 The cake\n")
    rig.idle("deskcal")
    g = rig.page("Calendar")[0]
    check("beside the user's own", g[8].startswith("B-day") and g[9].startswith("19:00 The cake"), g[8:10])
    rig.shot("birthday")
    rig.cell("Calendar", 8, 8)
    rig.idle("deskcal")
    rig.push("Calendar", "Delete")
    rig.idle("deskcal")
    check("a birthday is not the calendar's to delete", rig.win("Birthdays: in Contacts") and rig.page("Birthdays: in Contacts")[0][8].startswith("B-day"), rig.windows)
    t = [l.rstrip() for l in rig.shell("clear; cat /root/.calendar; echo .end")[1:]]
    s.fkey(1)
    s.frames(60)
    check("its file has none", t[:2] == ["2026-12-24 19:00 - 15 The cake", ".end"], t[:4])
    left = rig.margin("deskcal", "DESKCAL", 41)
    print("      (Calendar's stack: %d bytes untouched)" % left)
    check("room on its stack", left > 200)
    rig.close("Birthdays: in Contacts", 100)

    # ---- Mail
    rig.start(T)
    rig.wait(lambda: rig.win(T))
    rig.idle("deskcont")
    s.type("xen")
    rig.idle("deskcont")
    rig.push(T, "Write to")
    ok = rig.wait(lambda: rig.win("Mail"), 200)
    rig.idle("deskmail")
    t = rig.page("Mail")[0] if ok else []
    check("Write to: a message in Mail", ok and t[0].rstrip() == "To: maria@example.org" and t[1].startswith("Subject:"), t[:3])
    if ok:
        rig.wait(lambda: rig.brim("deskmail", "DESKMAIL"), 60, 1)
        s.type("Hello\x1b[A\x1b[A")
        s.type("\x1b[D" * 40)
        rig.idle("deskmail")
        s.type("\x1b[C" * 21 + ", ann\t")
        rig.idle("deskmail")
        t = rig.page("Mail")[0]
        check("TAB in To: the address of who begins so", t[0].rstrip() == "To: maria@example.org, anna@example.org" and t[1].startswith("Subject: Hello"), t[:3])
        rig.shot("mail")
        left = rig.margin("deskmail", "DESKMAIL", 35)
        print("      (Mail's stack: %d bytes untouched)" % left)
        check("room on its stack", left > 100)
    # ---- the console that is shown, asked for once more: the picture stays (it was wiped until base 0.9.13)
    rig.idle("deskmail")
    a = s.screen_ram()
    s.fkey(1)
    s.frames(120)
    b = s.screen_ram()
    check("CTRL+f1 on the desktop's own console: nothing goes", sum(x != y for x, y in zip(a, b)) < 300, sum(x != y for x, y in zip(a, b)))
    print("contacts: %s" % ("all ok" if not bad else "%d FAILED" % bad))


if __name__ == "__main__":
    on_pc()
    if os.environ.get("CPCEMU_DIR"):
        main()
    sys.exit(bad != 0)
